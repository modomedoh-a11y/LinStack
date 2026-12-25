/*
 * Tarsia - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y) <httpsgithub.com/modomedoh-a11y/Tarsia/modomedoh-a11y/Tarsia>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "EmbeddedCompositor.h"
#include "InputMapper.h"
#include "CompositorIpcProtocol.h"

#include <drm_fourcc.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace tarsia::ipc;

namespace {

std::atomic<bool> g_running{true};
int g_sigPipe[2] = {-1, -1};

void handleSignal(int) {
    g_running.store(false, std::memory_order_relaxed);
    if (g_sigPipe[1] >= 0) {
        const char b = 1;
        const ssize_t ignored = ::write(g_sigPipe[1], &b, 1);
        (void)ignored;
    }
}

int64_t nowMonotonicUs() {
    auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::microseconds>(now).count();
}

void setNonBlockingCloexec(int fd) {
    if (fd < 0) return;
    int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags >= 0) {
        ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }
    int fdFlags = ::fcntl(fd, F_GETFD, 0);
    if (fdFlags >= 0) {
        ::fcntl(fd, F_SETFD, fdFlags | FD_CLOEXEC);
    }
}

bool isSocketActive(const std::string &sockPath) {
    int testFd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (testFd < 0) return false;
    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (sockPath.size() >= sizeof(addr.sun_path)) {
        ::close(testFd);
        return false;
    }
    std::strncpy(addr.sun_path, sockPath.c_str(), sizeof(addr.sun_path) - 1);
    const bool connected = (::connect(testFd, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr)) == 0);
    ::close(testFd);
    return connected;
}

class CompositorDaemon {
public:
    CompositorDaemon(std::string instanceId, int width, int height, int fps)
        : m_instanceId(sanitizeInstanceId(std::move(instanceId))),
          m_width(std::max(1, width)),
          m_height(std::max(1, height)),
          m_requestedFps(std::clamp(fps, 15, 240)),
          m_effectiveFps(std::clamp(fps, 15, 240)) {
        m_minFrameIntervalUs = 1000000LL / std::max(1, m_effectiveFps);
        m_viewport = ViewportRect{0, 0, m_width, m_height};
    }

    ~CompositorDaemon() {
        cleanup();
    }

    int run() {
        m_sockPath = compositorSocketPath(m_instanceId);
        m_pidPath = compositorPidPath(m_instanceId);

        if (isSocketActive(m_sockPath)) {
            std::cerr << "[tarsia-compositor] Compositor socket already active: " << m_sockPath << std::endl;
            return 1;
        }
        ::unlink(m_sockPath.c_str());

        EmbeddedCompositorConfig config;
        config.socketName = waylandSocketNameForInstance(m_instanceId);
        config.defaultWidth = m_width;
        config.defaultHeight = m_height;
        config.refreshRate = m_requestedFps;

        m_compositor = std::make_unique<EmbeddedCompositor>(config);
        if (!m_compositor->initialize()) {
            std::cerr << "[tarsia-compositor] Failed to initialize EmbeddedCompositor." << std::endl;
            return 1;
        }
        if (!m_compositor->start()) {
            std::cerr << "[tarsia-compositor] Failed to start wlroots headless backend." << std::endl;
            return 1;
        }

        m_inputMapper = std::make_unique<InputMapper>(
            m_compositor->getSeat(),
            m_compositor->getRelativePointerManager()
        );
        m_inputMapper->setGeometry(m_viewport, m_width, m_height);

        setupCallbacks();

        if (!bindIpcSocket()) {
            std::cerr << "[tarsia-compositor] Failed to bind IPC socket: " << m_sockPath << std::endl;
            return 1;
        }

        writePidFile();

        std::cout << "[tarsia-compositor] Ready (instance=" << m_instanceId
                  << ", wayland=" << config.socketName
                  << ", ipc=" << m_sockPath
                  << ", res=" << m_width << "x" << m_height
                  << ", maxExportHz=" << m_effectiveFps << ")" << std::endl;

        eventLoop();
        return 0;
    }

private:
    void setupCallbacks() {
        m_compositor->onClientConnected = [this](struct wl_client *) {
            m_hasWaylandClient = true;
            sendSurfaceStatus();
        };

        m_compositor->onSurfaceMapped = [this](struct wlr_surface *surface) {
            m_hasActiveSurface = surface && wlr_bridge_surface_has_buffer(surface);
            sendSurfaceStatus();
        };

        m_compositor->onSurfaceUnmapped = [this](struct wlr_surface *) {
            struct wlr_surface *rs = m_compositor ? m_compositor->getRenderableSurface() : nullptr;
            m_hasActiveSurface = (rs != nullptr && wlr_bridge_surface_has_buffer(rs));
            sendSurfaceStatus();
        };

        m_compositor->onSurfaceCommit = [this](struct wlr_surface *surface) {
            struct wlr_surface *renderSurf = m_compositor ? m_compositor->getRenderableSurface() : nullptr;
            if (!renderSurf || surface != renderSurf) {
                return;
            }
            if (!wlr_bridge_surface_has_buffer(renderSurf)) {
                return;
            }

            const bool becameActive = !m_hasActiveSurface;
            m_hasActiveSurface = true;
            if (becameActive) {
                sendSurfaceStatus();
            }

            if (m_clientFd >= 0) {
                m_pendingCommit = true;
            } else {
                // Idle (no UI client): answer frame callback immediately with 0% GPU/copy overhead
                // so Android SurfaceFlinger/hwcomposer never blocks waiting on wl_surface.frame.
                wlr_bridge_surface_send_frame_done(renderSurf);
                m_compositor->flush();
            }
        };
    }

    bool bindIpcSocket() {
        m_listenFd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (m_listenFd < 0) {
            return false;
        }
        setNonBlockingCloexec(m_listenFd);

        struct sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        if (m_sockPath.size() >= sizeof(addr.sun_path)) {
            return false;
        }
        std::strncpy(addr.sun_path, m_sockPath.c_str(), sizeof(addr.sun_path) - 1);

        if (::bind(m_listenFd, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr)) != 0) {
            return false;
        }
        ::chmod(m_sockPath.c_str(), 0600);
        if (::listen(m_listenFd, 4) != 0) {
            return false;
        }
        return true;
    }

    void writePidFile() {
        std::ofstream out(m_pidPath, std::ios::trunc);
        if (out.is_open()) {
            out << ::getpid() << "\n";
        }
    }

    void currentInputState(bool &locked, bool &smartCast, float &anchorX, float &anchorY) const {
        locked = false;
        smartCast = false;
        anchorX = 0.5f;
        anchorY = 0.5f;
        if (!m_inputMapper) return;
        locked = m_inputMapper->isAimLockActive() || m_inputMapper->isFreeLookActive();
        smartCast = m_inputMapper->isSmartCasting();
        if (const auto *aim = m_inputMapper->activeAimNode()) {
            anchorX = aim->centerX;
            anchorY = aim->centerY;
        } else if (const auto *fl = m_inputMapper->activeFreeLookNode()) {
            anchorX = fl->centerX;
            anchorY = fl->centerY;
        }
    }
    void closeClient() {
        if (m_clientFd >= 0) {
            ::close(m_clientFd);
            m_clientFd = -1;
        }
        m_reader.reset();
        m_clientCreditAvailable = false;
        m_clientForceShm = false;
        m_pendingCommit = false;

        if (m_inputMapper && m_inputMapper->isAimLockActive()) {
            m_inputMapper->setAimLockActive(false, -1);
            if (m_compositor) m_compositor->flush();
        }
        std::cout << "[tarsia-compositor] UI client disconnected; entering idle keepalive mode." << std::endl;
    }

    void acceptClient() {
        while (true) {
            int fd = ::accept4(m_listenFd, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
            if (fd < 0) {
                if (errno == EINTR) continue;
                break;
            }
            if (m_clientFd >= 0) {
                std::cout << "[tarsia-compositor] Replacing existing UI client connection." << std::endl;
                closeClient();
            }
            m_clientFd = fd;
            m_reader.reset();
            m_clientCreditAvailable = true;
            m_clientForceShm = false;
            m_pendingCommit = false;
            m_lastSentAimLocked = false;
            m_lastSentSmartCasting = false;
            m_lastSentAnchorX = 0.5f;
            m_lastSentAnchorY = 0.5f;
            std::cout << "[tarsia-compositor] UI client connected (fd=" << fd << ")." << std::endl;
        }
    }

    void sendSurfaceStatus() {
        if (m_clientFd < 0) return;
        SurfaceStatusPayload p{};
        p.clientConnected = m_hasWaylandClient ? 1 : 0;
        p.surfaceMapped = m_hasActiveSurface ? 1 : 0;
        struct wlr_surface *rs = m_compositor ? m_compositor->getRenderableSurface() : nullptr;
        int sw = 0, sh = 0;
        if (rs) {
            wlr_bridge_surface_get_size(rs, &sw, &sh);
        }
        p.surfaceWidth = static_cast<uint32_t>(std::max(0, sw));
        p.surfaceHeight = static_cast<uint32_t>(std::max(0, sh));
        if (!sendIpcPacket(m_clientFd, MsgType::SurfaceStatus, &p, sizeof(p))) {
            closeClient();
        }
    }

    void sendInputStateIfChanged(bool force = false) {
        if (m_clientFd < 0 || !m_inputMapper) return;
        bool locked = false;
        bool smartCast = false;
        float anchorX = 0.5f;
        float anchorY = 0.5f;
        currentInputState(locked, smartCast, anchorX, anchorY);

        if (!force &&
            locked == m_lastSentAimLocked &&
            smartCast == m_lastSentSmartCasting &&
            anchorX == m_lastSentAnchorX &&
            anchorY == m_lastSentAnchorY) {
            return;
        }

        m_lastSentAimLocked = locked;
        m_lastSentSmartCasting = smartCast;
        m_lastSentAnchorX = anchorX;
        m_lastSentAnchorY = anchorY;

        InputStatePayload st{};
        st.aimLocked = locked ? 1 : 0;
        st.smartCasting = smartCast ? 1 : 0;
        st.androidFps = m_currentAndroidFps;
        st.anchorX = anchorX;
        st.anchorY = anchorY;
        if (!sendIpcPacket(m_clientFd, MsgType::InputState, &st, sizeof(st))) {
            closeClient();
        }
    }

    int ensureShmMemfd(int slot, size_t byteSize) {
        if (slot < 0 || slot > 1) slot = 0;
        if (m_shmFd[slot] < 0) {
            m_shmFd[slot] = ::memfd_create("tarsia-shm-frame", MFD_CLOEXEC);
            m_shmSize[slot] = 0;
            if (m_shmFd[slot] < 0) return -1;
        }
        if (m_shmSize[slot] != byteSize) {
            if (::ftruncate(m_shmFd[slot], static_cast<off_t>(byteSize)) != 0) {
                return -1;
            }
            m_shmSize[slot] = byteSize;
        }
        return m_shmFd[slot];
    }

    void tryExportFrame() {
        if (m_clientFd < 0 || !m_clientCreditAvailable || !m_pendingCommit) {
            return;
        }

        const int64_t nowUs = nowMonotonicUs();
        if (m_lastExportUs > 0 && (nowUs - m_lastExportUs) < m_minFrameIntervalUs) {
            return;
        }

        struct wlr_surface *renderSurf = m_compositor ? m_compositor->getRenderableSurface() : nullptr;
        if (!renderSurf || !wlr_bridge_surface_has_buffer(renderSurf)) {
            m_pendingCommit = false;
            return;
        }

        bool exported = false;

        // 1. Zero-copy DMA-BUF export
        if (!m_clientForceShm) {
            struct wlr_bridge_dmabuf_attribs dmabuf = {};
            if (wlr_bridge_surface_get_dmabuf(renderSurf, &dmabuf) &&
                dmabuf.n_planes > 0 && dmabuf.n_planes <= static_cast<int>(kMaxIpcFds)) {
                bool validFds = true;
                for (int i = 0; i < dmabuf.n_planes; ++i) {
                    if (dmabuf.fd[i] < 0) {
                        validFds = false;
                        break;
                    }
                }
                if (validFds) {
                    FramePayload fp{};
                    fp.frameSeq = ++m_frameSeq;
                    fp.kind = FRAME_KIND_DMABUF;
                    fp.width = static_cast<uint32_t>(std::max(0, dmabuf.width));
                    fp.height = static_cast<uint32_t>(std::max(0, dmabuf.height));
                    fp.format = dmabuf.format;
                    fp.nPlanes = static_cast<uint32_t>(dmabuf.n_planes);
                    fp.modifier = dmabuf.modifier;
                    for (int i = 0; i < dmabuf.n_planes; ++i) {
                        fp.offset[i] = static_cast<uint32_t>(std::max(0, dmabuf.offset[i]));
                        fp.stride[i] = static_cast<uint32_t>(std::max(0, dmabuf.stride[i]));
                    }

                    if (!sendIpcPacket(m_clientFd, MsgType::Frame, &fp, sizeof(fp),
                                       dmabuf.fd, static_cast<uint32_t>(dmabuf.n_planes))) {
                        closeClient();
                        return;
                    }
                    exported = true;
                }
            }
        }

        // 2. SHM memfd pixel fallback (works on both GLES2 with EGL context and Pixman software renderer)
        if (!exported) {
            m_compositor->makeCurrent();
            struct wlr_texture *wlrTex = wlr_bridge_surface_get_texture(renderSurf);
            int texW = 0, texH = 0;
            wlr_bridge_texture_get_size(wlrTex, &texW, &texH);
            if (wlrTex && texW > 0 && texH > 0) {
                const uint32_t stride = static_cast<uint32_t>(texW) * 4u;
                const size_t byteSize = static_cast<size_t>(stride) * static_cast<size_t>(texH);
                const int slot = m_shmSlot;
                const int memfd = ensureShmMemfd(slot, byteSize);
                if (memfd >= 0) {
                    void *mapped = ::mmap(nullptr, byteSize, PROT_READ | PROT_WRITE, MAP_SHARED, memfd, 0);
                    if (mapped != MAP_FAILED) {
                        const bool readOk = wlr_bridge_texture_read_pixels(wlrTex, DRM_FORMAT_ABGR8888, stride, mapped);
                        ::munmap(mapped, byteSize);

                        EGLDisplay wlrDpy = m_compositor->getEglDisplay();
                        if (wlrDpy != EGL_NO_DISPLAY) {
                            eglMakeCurrent(wlrDpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
                        }

                        if (readOk) {
                            FramePayload fp{};
                            fp.frameSeq = ++m_frameSeq;
                            fp.kind = FRAME_KIND_SHM_MEMFD;
                            fp.width = static_cast<uint32_t>(texW);
                            fp.height = static_cast<uint32_t>(texH);
                            fp.format = DRM_FORMAT_ABGR8888;
                            fp.nPlanes = 1;
                            fp.modifier = DRM_FORMAT_MOD_INVALID;
                            fp.offset[0] = 0;
                            fp.stride[0] = stride;
                            fp.bufferSize = static_cast<uint32_t>(byteSize);

                            if (!sendIpcPacket(m_clientFd, MsgType::Frame, &fp, sizeof(fp), &memfd, 1)) {
                                closeClient();
                                return;
                            }
                            m_shmSlot ^= 1;
                            exported = true;
                        }
                    }
                }
            }
            EGLDisplay wlrDpy = m_compositor->getEglDisplay();
            if (wlrDpy != EGL_NO_DISPLAY) {
                eglMakeCurrent(wlrDpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            }
        }

        if (exported) {
            m_androidFrameCount++;
            m_clientCreditAvailable = false;
            m_pendingCommit = false;
            m_lastExportUs = nowUs;
            wlr_bridge_surface_send_frame_done(renderSurf);
            m_compositor->flush();
        } else if (m_clientFd >= 0) {
            // Avoid spinning poll(..., 0) when surface temporarily lacks exportable texture.
            m_pendingCommit = false;
            wlr_bridge_surface_send_frame_done(renderSurf);
            m_compositor->flush();
        }
    }

    void handleProfilePacket(const std::vector<uint8_t> &payload) {
        if (!m_inputMapper || payload.size() < sizeof(ProfileHeaderPayload)) {
            return;
        }

        ProfileHeaderPayload hdr{};
        std::memcpy(&hdr, payload.data(), sizeof(hdr));

        m_inputMapper->clearTapNodes();
        m_inputMapper->clearAimNodes();
        m_inputMapper->clearExtraNodes();

        DpadConfig dp{};
        dp.scanUp = 0;
        dp.scanDown = 0;
        dp.scanLeft = 0;
        dp.scanRight = 0;
        if (hdr.dpadPresent) {
            dp.centerX = hdr.dpadCenterX;
            dp.centerY = hdr.dpadCenterY;
            dp.radius = hdr.dpadRadius;
            dp.scanUp = hdr.dpadScanUp;
            dp.scanDown = hdr.dpadScanDown;
            dp.scanLeft = hdr.dpadScanLeft;
            dp.scanRight = hdr.dpadScanRight;
        }
        m_inputMapper->setDpad(dp);

        size_t offset = sizeof(ProfileHeaderPayload);
        for (uint32_t i = 0; i < hdr.nodeCount; ++i) {
            if (offset + sizeof(SerializedProfileNode) > payload.size()) {
                break;
            }
            SerializedProfileNode sn{};
            std::memcpy(&sn, payload.data() + offset, sizeof(sn));
            offset += sizeof(SerializedProfileNode);
            sn.id[sizeof(sn.id) - 1] = '\0';

            const size_t pathBytes = static_cast<size_t>(sn.pathPointCount) * 2u * sizeof(float);
            if (sn.pathPointCount > 4096 || offset + pathBytes > payload.size()) {
                break;
            }

            switch (static_cast<ProfileNodeKind>(sn.kind)) {
                case ProfileNodeKind::Tap: {
                    KeyNode kn;
                    kn.id = sn.id;
                    kn.type = WlrKeyNodeType::Tap;
                    kn.scanCode = sn.scanCode;
                    kn.mouseButton = sn.mouseButton;
                    kn.relX = sn.relX;
                    kn.relY = sn.relY;
                    m_inputMapper->addTapNode(kn);
                    break;
                }
                case ProfileNodeKind::BurstTap: {
                    BurstTapConfig bt;
                    bt.id = sn.id;
                    bt.scanCode = sn.scanCode;
                    bt.mouseButton = sn.mouseButton;
                    bt.relX = sn.relX;
                    bt.relY = sn.relY;
                    bt.burstHz = sn.burstHz;
                    m_inputMapper->addBurstNode(bt);
                    break;
                }
                case ProfileNodeKind::AimLock: {
                    AimLockNodeConfig aim;
                    aim.id = sn.id;
                    aim.toggleScanCode = sn.scanCode;
                    aim.toggleMouseButton = sn.mouseButton;
                    aim.suspendScanCode = sn.suspendScanCode;
                    aim.suspendMouseButton = sn.suspendMouseButton;
                    aim.aimProfile = sn.aimProfile;
                    aim.centerX = sn.relX;
                    aim.centerY = sn.relY;
                    aim.fireX = sn.fireRelX;
                    aim.fireY = sn.fireRelY;
                    aim.sensitivityX = sn.sensitivityX;
                    aim.sensitivityY = sn.sensitivityY;
                    aim.acceleration = (sn.acceleration != 0);
                    aim.tweak = sn.tweak;
                    m_inputMapper->addAimNode(aim);
                    break;
                }
                case ProfileNodeKind::FreeLook: {
                    FreeLookConfig fl;
                    fl.id = sn.id;
                    fl.holdScanCode = sn.scanCode;
                    fl.holdMouseButton = sn.mouseButton;
                    fl.centerX = sn.relX;
                    fl.centerY = sn.relY;
                    fl.sensitivityX = sn.sensitivityX;
                    fl.sensitivityY = sn.sensitivityY;
                    fl.acceleration = (sn.acceleration != 0);
                    fl.profile = sn.aimProfile;
                    m_inputMapper->addFreeLookNode(fl);
                    break;
                }
                case ProfileNodeKind::Swipe: {
                    SwipeConfig sw;
                    sw.id = sn.id;
                    sw.scanCode = sn.scanCode;
                    sw.mouseButton = sn.mouseButton;
                    sw.startX = sn.relX;
                    sw.startY = sn.relY;
                    sw.endX = sn.endRelX;
                    sw.endY = sn.endRelY;
                    sw.durationMs = sn.durationMs;
                    for (uint32_t p = 0; p < sn.pathPointCount; ++p) {
                        float coords[2] = {0.0f, 0.0f};
                        std::memcpy(coords, payload.data() + offset + p * sizeof(coords), sizeof(coords));
                        sw.pathPoints.emplace_back(coords[0], coords[1]);
                    }
                    m_inputMapper->addSwipeNode(sw);
                    break;
                }
                case ProfileNodeKind::SmartCast: {
                    SmartCastConfig sc;
                    sc.id = sn.id;
                    sc.scanCode = sn.scanCode;
                    sc.mouseButton = sn.mouseButton;
                    sc.centerX = sn.relX;
                    sc.centerY = sn.relY;
                    sc.castRadius = sn.castRadius;
                    sc.sensitivity = (sn.sensitivityX > 0.01f) ? sn.sensitivityX : 1.5f;
                    m_inputMapper->addSmartCastNode(sc);
                    break;
                }
                case ProfileNodeKind::Macro: {
                    MacroNodeConfig mc;
                    mc.id = sn.id;
                    mc.scanCode = sn.scanCode;
                    mc.mouseButton = sn.mouseButton;
                    mc.stopPressOnRelease = (sn.stopPressOnRelease != 0);
                    mc.repeatWhileHeld = (sn.repeatWhileHeld != 0);

                    size_t mOff = offset + pathBytes;
                    auto parseSteps = [&](uint32_t stepCount, std::vector<MacroStepConfig> &outSteps) -> bool {
                        for (uint32_t s = 0; s < stepCount; ++s) {
                            if (mOff + sizeof(SerializedMacroStep) > payload.size()) return false;
                            SerializedMacroStep sms{};
                            std::memcpy(&sms, payload.data() + mOff, sizeof(sms));
                            mOff += sizeof(SerializedMacroStep);

                            MacroStepConfig stepCfg;
                            stepCfg.delayMs = sms.delayMs;
                            for (uint32_t a = 0; a < sms.actionCount; ++a) {
                                if (mOff + sizeof(SerializedMacroAction) > payload.size()) return false;
                                SerializedMacroAction sma{};
                                std::memcpy(&sma, payload.data() + mOff, sizeof(sma));
                                mOff += sizeof(SerializedMacroAction);

                                MacroActionConfig actCfg;
                                actCfg.kind = (sma.kind == static_cast<uint32_t>(SerializedMacroActionKind::Swipe))
                                                  ? MacroActionKind::Swipe
                                                  : MacroActionKind::Tap;
                                actCfg.relX = sma.relX;
                                actCfg.relY = sma.relY;
                                actCfg.endRelX = sma.endRelX;
                                actCfg.endRelY = sma.endRelY;
                                actCfg.durationMs = sma.durationMs;
                                stepCfg.actions.push_back(actCfg);
                            }
                            outSteps.push_back(std::move(stepCfg));
                        }
                        return true;
                    };

                    if (parseSteps(sn.pressStepCount, mc.pressSteps) &&
                        parseSteps(sn.releaseStepCount, mc.releaseSteps)) {
                        m_inputMapper->addMacroNode(mc);
                    }
                    offset = mOff - pathBytes;
                    break;
                }
            }
            offset += pathBytes;
        }
    }

    void processClientMessages() {
        std::vector<IpcMessage> msgs;
        const bool ok = m_reader.readAvailable(m_clientFd, msgs);
        struct wlr_surface *renderSurf = m_compositor ? m_compositor->getRenderableSurface() : nullptr;

        for (auto &msg : msgs) {
            switch (msg.type) {
                case MsgType::ClientHello: {
                    if (msg.payload.size() >= sizeof(ClientHelloPayload)) {
                        ClientHelloPayload hello{};
                        std::memcpy(&hello, msg.payload.data(), sizeof(hello));
                        m_clientForceShm = (hello.preferShm != 0);
                        m_clientCreditAvailable = true;
                        m_lastExportUs = 0;

                        if (hello.targetFps >= 15) {
                            m_requestedFps = std::clamp<int>(hello.targetFps, 15, 240);
                            int maxAllowed = m_clientForceShm ? 75 : 240;
                            m_effectiveFps = m_ecoMode ? 1 : std::min(m_requestedFps, maxAllowed);
                            m_minFrameIntervalUs = 1000000LL / std::max(1, m_effectiveFps);
                        }
                        if (hello.densityDpi >= 120 && m_inputMapper) {
                            m_inputMapper->setDensityDpi(static_cast<int>(hello.densityDpi));
                        }
                        if (hello.targetWidth > 0 && hello.targetHeight > 0 &&
                            (static_cast<int>(hello.targetWidth) != m_width ||
                             static_cast<int>(hello.targetHeight) != m_height)) {
                            m_width = static_cast<int>(hello.targetWidth);
                            m_height = static_cast<int>(hello.targetHeight);
                            m_compositor->setResolution(m_width, m_height);
                        }

                        renderSurf = m_compositor ? m_compositor->getRenderableSurface() : nullptr;
                        m_hasActiveSurface = (renderSurf != nullptr && wlr_bridge_surface_has_buffer(renderSurf));

                        bool locked = false;
                        bool smartCast = false;
                        float anchorX = 0.5f;
                        float anchorY = 0.5f;
                        currentInputState(locked, smartCast, anchorX, anchorY);

                        DaemonHelloPayload reply{};
                        reply.version = kIpcVersion;
                        reply.compositorPid = static_cast<uint32_t>(::getpid());
                        reply.width = static_cast<uint32_t>(m_width);
                        reply.height = static_cast<uint32_t>(m_height);
                        reply.fps = static_cast<uint32_t>(m_effectiveFps);
                        reply.hasWaylandClient = m_hasWaylandClient ? 1 : 0;
                        reply.hasActiveSurface = m_hasActiveSurface ? 1 : 0;
                        reply.aimLocked = locked ? 1 : 0;
                        reply.smartCasting = smartCast ? 1 : 0;
                        reply.aimAnchorX = anchorX;
                        reply.aimAnchorY = anchorY;
                        std::cout << "[tarsia-compositor] Transport mode: "
                                  << (m_clientForceShm ? "SHM memfd (NVIDIA/Software safe mode, cap 75Hz)" : "DMA-BUF Zero-Copy (up to 240Hz)")
                                  << std::endl;
                        sendIpcPacket(m_clientFd, MsgType::DaemonHello, &reply, sizeof(reply));

                        if (m_hasActiveSurface) {
                            // Push current live frame immediately on reconnect so static screens appear at once
                            m_pendingCommit = true;
                            tryExportFrame();
                        }
                    }
                    break;
                }
                case MsgType::FrameAck: {
                    if (msg.payload.size() >= sizeof(FrameAckPayload)) {
                        FrameAckPayload ack{};
                        std::memcpy(&ack, msg.payload.data(), sizeof(ack));
                        if (ack.importFailed) {
                            if (!m_clientForceShm) {
                                std::cerr << "[tarsia-compositor] Client reported DMA-BUF import failure; switching to memfd SHM fallback." << std::endl;
                            }
                            m_clientForceShm = true;
                            m_effectiveFps = m_ecoMode ? 1 : std::min(m_requestedFps, 75);
                            m_minFrameIntervalUs = 1000000LL / std::max(1, m_effectiveFps);
                            m_pendingCommit = true;
                            m_lastExportUs = 0;
                        }
                        m_clientCreditAvailable = true;
                    }
                    break;
                }
                case MsgType::SetGeometry: {
                    if (msg.payload.size() >= sizeof(GeometryPayload) && m_inputMapper) {
                        GeometryPayload g{};
                        std::memcpy(&g, msg.payload.data(), sizeof(g));
                        m_viewport = ViewportRect{g.vpX, g.vpY, g.vpW, g.vpH};
                        m_inputMapper->setGeometry(m_viewport, g.androidW, g.androidH, g.screenH);
                        if (g.densityDpi >= 120) {
                            m_inputMapper->setDensityDpi(g.densityDpi);
                        }
                    }
                    break;
                }
                case MsgType::SetResolution: {
                    if (msg.payload.size() >= sizeof(ResolutionPayload)) {
                        ResolutionPayload r{};
                        std::memcpy(&r, msg.payload.data(), sizeof(r));
                        if (r.fps >= 15) {
                            m_requestedFps = std::clamp(r.fps, 15, 240);
                            int maxAllowed = m_clientForceShm ? 75 : 240;
                            m_effectiveFps = m_ecoMode ? 1 : std::min(m_requestedFps, maxAllowed);
                            m_minFrameIntervalUs = 1000000LL / std::max(1, m_effectiveFps);
                        }
                        if (r.baseWidth > 0 && r.baseHeight > 0 && m_compositor) {
                            m_width = r.baseWidth;
                            m_height = r.baseHeight;
                            m_compositor->setResolution(m_width, m_height);
                        }
                    }
                    break;
                }
                case MsgType::SetKeymapperState: {
                    if (msg.payload.size() >= sizeof(KeymapperStatePayload) && m_inputMapper) {
                        KeymapperStatePayload ks{};
                        std::memcpy(&ks, msg.payload.data(), sizeof(ks));
                        if (!ks.visible) {
                            m_inputMapper->releaseAllMappedInputs(renderSurf);
                            if (ks.releaseAimLock && m_inputMapper->isAimLockActive()) {
                                m_inputMapper->setAimLockActive(false, -1);
                            }
                            if (m_compositor) m_compositor->flush();
                            sendInputStateIfChanged();
                        }
                    }
                    break;
                }
                case MsgType::SetAimLock: {
                    if (msg.payload.size() >= sizeof(SetAimLockPayload) && m_inputMapper) {
                        SetAimLockPayload sa{};
                        std::memcpy(&sa, msg.payload.data(), sizeof(sa));
                        m_inputMapper->setAimLockActive(sa.active != 0, sa.nodeIndex);
                        if (m_compositor) m_compositor->flush();
                        sendInputStateIfChanged();
                    }
                    break;
                }
                case MsgType::MouseEvent: {
                    if (msg.payload.size() >= sizeof(MouseEventPayload) && m_inputMapper && renderSurf) {
                        MouseEventPayload me{};
                        std::memcpy(&me, msg.payload.data(), sizeof(me));
                        const bool kmActive = (me.keymapperVisible != 0);
                        if (me.action == MOUSE_DOWN) {
                            if (!kmActive && m_inputMapper->isAimLockActive()) {
                                m_inputMapper->setAimLockActive(false, -1);
                            }
                            m_inputMapper->handleMouseDown(me.button, me.x, me.y, renderSurf, kmActive);
                        } else if (me.action == MOUSE_UP) {
                            m_inputMapper->handleMouseUp(me.button, me.x, me.y, renderSurf, kmActive);
                        } else if (me.action == MOUSE_MOVE) {
                            m_inputMapper->handleMouseMove(me.x, me.y, me.dx, me.dy, renderSurf);
                        }
                        if (m_compositor) m_compositor->flush();
                        sendInputStateIfChanged();
                    }
                    break;
                }
                case MsgType::KeyEvent: {
                    if (msg.payload.size() >= sizeof(KeyEventPayload) && m_inputMapper && renderSurf) {
                        KeyEventPayload ke{};
                        std::memcpy(&ke, msg.payload.data(), sizeof(ke));
                        if (ke.keymapperVisible) {
                            if (ke.pressed) {
                                m_inputMapper->handleScanCodeDown(ke.scanCode, renderSurf);
                            } else {
                                m_inputMapper->handleScanCodeUp(ke.scanCode, renderSurf);
                            }
                        } else {
                            m_inputMapper->forwardNativeKey(ke.scanCode, ke.pressed != 0, renderSurf);
                        }
                        if (m_compositor) m_compositor->flush();
                        sendInputStateIfChanged();
                    }
                    break;
                }
                case MsgType::SystemKey: {
                    if (msg.payload.size() >= sizeof(SystemKeyPayload) && m_inputMapper && renderSurf) {
                        SystemKeyPayload sk{};
                        std::memcpy(&sk, msg.payload.data(), sizeof(sk));
                        m_inputMapper->sendSystemKey(sk.evdevKeyCode, renderSurf);
                        if (m_compositor) m_compositor->flush();
                    }
                    break;
                }
                case MsgType::Recents: {
                    if (m_inputMapper && renderSurf) {
                        m_inputMapper->sendRecentsCombo(renderSurf);
                        if (m_compositor) m_compositor->flush();
                    }
                    break;
                }
                case MsgType::SetProfile: {
                    handleProfilePacket(msg.payload);
                    break;
                }
                case MsgType::SetFpsInterval: {
                    if (msg.payload.size() >= sizeof(FpsIntervalPayload)) {
                        FpsIntervalPayload fp{};
                        std::memcpy(&fp, msg.payload.data(), sizeof(fp));
                        uint32_t clampedMs = std::clamp<uint32_t>(fp.intervalMs, 250u, 2000u);
                        m_fpsCalcIntervalUs = static_cast<int64_t>(clampedMs) * 1000LL;
                    }
                    break;
                }
                case MsgType::SetEcoMode: {
                    if (msg.payload.size() >= sizeof(EcoModePayload)) {
                        EcoModePayload ep{};
                        std::memcpy(&ep, msg.payload.data(), sizeof(ep));
                        m_ecoMode = (ep.active != 0);
                        int maxAllowed = m_clientForceShm ? 75 : 240;
                        m_effectiveFps = m_ecoMode ? 1 : std::min(m_requestedFps, maxAllowed);
                        m_minFrameIntervalUs = 1000000LL / std::max(1, m_effectiveFps);
                    }
                    break;
                }
                case MsgType::Shutdown: {
                    std::cout << "[tarsia-compositor] Received clean shutdown command." << std::endl;
                    g_running.store(false, std::memory_order_relaxed);
                    break;
                }
                default:
                    break;
            }
            msg.closeFds();
        }

        if (!ok) {
            closeClient();
        }
    }

    void eventLoop() {
        const int wlFd = m_compositor->getEventLoopFd();
        int64_t lastTickUs = nowMonotonicUs();

        while (g_running.load(std::memory_order_relaxed)) {
            struct pollfd pfds[4];
            nfds_t nfds = 0;

            const int sigIdx = (g_sigPipe[0] >= 0) ? static_cast<int>(nfds) : -1;
            if (g_sigPipe[0] >= 0) {
                pfds[nfds++] = {g_sigPipe[0], POLLIN, 0};
            }

            const int wlIdx = (wlFd >= 0) ? static_cast<int>(nfds) : -1;
            if (wlFd >= 0) {
                pfds[nfds++] = {wlFd, POLLIN, 0};
            }

            const int listenIdx = (m_listenFd >= 0) ? static_cast<int>(nfds) : -1;
            if (m_listenFd >= 0) {
                pfds[nfds++] = {m_listenFd, POLLIN, 0};
            }

            const int clientIdx = (m_clientFd >= 0) ? static_cast<int>(nfds) : -1;
            if (m_clientFd >= 0) {
                pfds[nfds++] = {m_clientFd, POLLIN, 0};
            }

            int timeoutMs = 250;
            if (m_clientFd >= 0) {
                timeoutMs = 10;
                if (m_clientCreditAvailable && m_pendingCommit) {
                    const int64_t remainingUs = m_minFrameIntervalUs - (nowMonotonicUs() - m_lastExportUs);
                    if (remainingUs <= 0) {
                        timeoutMs = 0;
                    } else {
                        timeoutMs = std::min(timeoutMs, static_cast<int>((remainingUs + 999) / 1000));
                    }
                }
            }

            int pr = ::poll(pfds, nfds, timeoutMs);
            if (pr < 0 && errno == EINTR) {
                continue;
            }

            if (sigIdx >= 0 && (pfds[sigIdx].revents & POLLIN)) {
                char drain[16];
                while (::read(g_sigPipe[0], drain, sizeof(drain)) > 0) {}
                if (!g_running.load(std::memory_order_relaxed)) {
                    break;
                }
            }

            if (listenIdx >= 0 && (pfds[listenIdx].revents & POLLIN)) {
                acceptClient();
            }

            if (clientIdx >= 0 && (pfds[clientIdx].revents & (POLLIN | POLLERR | POLLHUP))) {
                processClientMessages();
            }

            m_compositor->dispatch(0);
            if (wlIdx >= 0 && (pfds[wlIdx].revents & (POLLERR | POLLHUP))) {
                break;
            }

            // InputMapper periodic tick & Android FPS calculation
            const int64_t nowUs = nowMonotonicUs();
            if (m_lastFpsCalcUs == 0) {
                m_lastFpsCalcUs = nowUs;
            } else if ((nowUs - m_lastFpsCalcUs) >= m_fpsCalcIntervalUs) {
                const double elapsedSec = static_cast<double>(nowUs - m_lastFpsCalcUs) / 1000000.0;
                m_currentAndroidFps = static_cast<uint16_t>(std::lround(m_androidFrameCount / elapsedSec));
                m_androidFrameCount = 0;
                m_lastFpsCalcUs = nowUs;
                sendInputStateIfChanged(true);
            }
            if ((nowUs - lastTickUs) >= 8000) {
                lastTickUs = nowUs;
                struct wlr_surface *renderSurf = m_compositor->getRenderableSurface();
                if (m_inputMapper && renderSurf) {
                    m_inputMapper->tick(renderSurf);
                    m_compositor->flush();
                    sendInputStateIfChanged();
                }
            }

            tryExportFrame();
        }
    }

    void cleanup() {
        closeClient();
        if (m_listenFd >= 0) {
            ::close(m_listenFd);
            m_listenFd = -1;
        }
        for (int i = 0; i < 2; ++i) {
            if (m_shmFd[i] >= 0) {
                ::close(m_shmFd[i]);
                m_shmFd[i] = -1;
                m_shmSize[i] = 0;
            }
        }
        m_inputMapper.reset();
        if (m_compositor) {
            m_compositor->shutdown();
            m_compositor.reset();
        }
        if (!m_sockPath.empty()) {
            ::unlink(m_sockPath.c_str());
        }
        if (!m_pidPath.empty()) {
            ::unlink(m_pidPath.c_str());
        }
    }

    std::string m_instanceId;
    int m_width = 1920;
    int m_height = 1080;
    int m_requestedFps = 60;
    int m_effectiveFps = 60;
    int64_t m_minFrameIntervalUs = 16666;
    ViewportRect m_viewport;

    std::string m_sockPath;
    std::string m_pidPath;

    std::unique_ptr<EmbeddedCompositor> m_compositor;
    std::unique_ptr<InputMapper> m_inputMapper;

    int m_listenFd = -1;
    int m_clientFd = -1;
    IpcStreamReader m_reader;

    bool m_hasWaylandClient = false;
    bool m_hasActiveSurface = false;
    bool m_clientCreditAvailable = false;
    bool m_clientForceShm = false;
    bool m_pendingCommit = false;
    uint64_t m_frameSeq = 0;
    int64_t m_lastExportUs = 0;

    int m_shmFd[2] = {-1, -1};
    size_t m_shmSize[2] = {0, 0};
    int m_shmSlot = 0;

    bool m_ecoMode = false;
    uint32_t m_androidFrameCount = 0;
    uint16_t m_currentAndroidFps = 0;
    int64_t m_lastFpsCalcUs = 0;
    int64_t m_fpsCalcIntervalUs = 500000;
    bool m_lastSentAimLocked = false;
    bool m_lastSentSmartCasting = false;
    float m_lastSentAnchorX = 0.5f;
    float m_lastSentAnchorY = 0.5f;
};

} // namespace

int main(int argc, char *argv[]) {
    if (::pipe2(g_sigPipe, O_NONBLOCK | O_CLOEXEC) == 0) {
        struct sigaction sa{};
        sa.sa_handler = handleSignal;
        sigemptyset(&sa.sa_mask);
        ::sigaction(SIGINT, &sa, nullptr);
        ::sigaction(SIGTERM, &sa, nullptr);
    }
    std::signal(SIGPIPE, SIG_IGN);

    std::string instanceId = "0";
    int width = 1920;
    int height = 1080;
    int fps = 60;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--instance" && i + 1 < argc) {
            instanceId = argv[++i];
        } else if (arg.rfind("--instance=", 0) == 0) {
            instanceId = arg.substr(11);
        } else if (arg == "--width" && i + 1 < argc) {
            width = std::max(1, std::atoi(argv[++i]));
        } else if (arg == "--height" && i + 1 < argc) {
            height = std::max(1, std::atoi(argv[++i]));
        } else if (arg == "--fps" && i + 1 < argc) {
            fps = std::max(1, std::atoi(argv[++i]));
        }
    }

    CompositorDaemon daemon(instanceId, width, height, fps);
    int rc = daemon.run();

    for (int i = 0; i < 2; ++i) {
        if (g_sigPipe[i] >= 0) {
            ::close(g_sigPipe[i]);
            g_sigPipe[i] = -1;
        }
    }
    return rc;
}
