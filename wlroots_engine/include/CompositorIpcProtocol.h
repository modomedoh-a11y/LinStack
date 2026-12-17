/*
 * LinStack - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y) <httpsgithub.com/modomedoh-a11y/LinStack/modomedoh-a11y/LinStack>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef COMPOSITOR_IPC_PROTOCOL_H
#define COMPOSITOR_IPC_PROTOCOL_H

#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <poll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

namespace linstack::ipc {

inline constexpr uint32_t kIpcMagic = 0x4C534950u; // "LSIP"
inline constexpr uint32_t kIpcVersion = 1u;
inline constexpr uint32_t kMaxIpcPayload = 4u * 1024u * 1024u;
inline constexpr uint32_t kMaxIpcFds = 4u;

enum class MsgType : uint32_t {
    // Client -> Daemon
    ClientHello = 1,
    FrameAck = 2,
    SetGeometry = 3,
    SetResolution = 4,
    SetKeymapperState = 5,
    SetAimLock = 6,
    MouseEvent = 7,
    KeyEvent = 8,
    SystemKey = 9,
    Recents = 10,
    SetProfile = 11,
    Shutdown = 12,
    SetEcoMode = 13,
    SetFpsInterval = 14,
    ScrollEvent = 15,

    // Daemon -> Client
    DaemonHello = 101,
    SurfaceStatus = 102,
    Frame = 103,
    InputState = 104,
};

enum FrameKind : uint32_t {
    FRAME_KIND_DMABUF = 1,
    FRAME_KIND_SHM_MEMFD = 2,
};

enum MouseAction : uint8_t {
    MOUSE_DOWN = 1,
    MOUSE_UP = 2,
    MOUSE_MOVE = 3,
};

#pragma pack(push, 1)

struct PacketHeader {
    uint32_t magic;
    uint32_t type;
    uint32_t payloadSize;
    uint32_t fdCount;
};

struct ClientHelloPayload {
    uint32_t version;
    uint32_t targetWidth;
    uint32_t targetHeight;
    uint32_t targetFps;
    uint32_t densityDpi;
    uint8_t keymapperVisible;
    uint8_t preferShm;
    uint8_t reserved[2];
};

struct DaemonHelloPayload {
    uint32_t version;
    uint32_t compositorPid;
    uint32_t width;
    uint32_t height;
    uint32_t fps;
    uint8_t hasWaylandClient;
    uint8_t hasActiveSurface;
    uint8_t aimLocked;
    uint8_t smartCasting;
    float aimAnchorX;
    float aimAnchorY;
};

struct SurfaceStatusPayload {
    uint8_t clientConnected;
    uint8_t surfaceMapped;
    uint8_t reserved[2];
    uint32_t surfaceWidth;
    uint32_t surfaceHeight;
};

struct FramePayload {
    uint64_t frameSeq;
    uint32_t kind;
    uint32_t width;
    uint32_t height;
    uint32_t format;
    uint32_t nPlanes;
    uint64_t modifier;
    uint32_t offset[4];
    uint32_t stride[4];
    uint32_t bufferSize;
    uint32_t reserved;
};

struct FrameAckPayload {
    uint64_t frameSeq;
    uint8_t importFailed;
    uint8_t reserved[3];
};

struct GeometryPayload {
    int32_t vpX;
    int32_t vpY;
    int32_t vpW;
    int32_t vpH;
    int32_t androidW;
    int32_t androidH;
    int32_t densityDpi;
    int32_t screenH;
};

struct ResolutionPayload {
    int32_t baseWidth;
    int32_t baseHeight;
    int32_t fps;
};

struct KeymapperStatePayload {
    uint8_t visible;
    uint8_t releaseAimLock;
    uint8_t reserved[2];
};

struct SetAimLockPayload {
    uint8_t active;
    uint8_t reserved[3];
    int32_t nodeIndex;
};

struct MouseEventPayload {
    uint8_t action;
    uint8_t keymapperVisible;
    uint8_t leftButtonDown;
    uint8_t reserved;
    int32_t button;
    int32_t x;
    int32_t y;
    float dx;
    float dy;
};

struct KeyEventPayload {
    uint32_t scanCode;
    uint8_t pressed;
    uint8_t keymapperVisible;
    uint8_t reserved[2];
};

struct SystemKeyPayload {
    uint32_t evdevKeyCode;
};

struct InputStatePayload {
    uint8_t aimLocked;
    uint8_t smartCasting;
    uint16_t androidFps;
    float anchorX;
    float anchorY;
};

struct EcoModePayload {
    uint8_t active;
    uint8_t reserved[3];
};

struct FpsIntervalPayload {
    uint32_t intervalMs;
};

struct ScrollEventPayload {
    int32_t x;
    int32_t y;
    float deltaX;
    float deltaY;
    float sensitivity;
};

struct ProfileHeaderPayload {
    uint32_t nodeCount;
    uint32_t dpadPresent;
    float dpadCenterX;
    float dpadCenterY;
    float dpadRadius;
    uint32_t dpadScanUp;
    uint32_t dpadScanDown;
    uint32_t dpadScanLeft;
    uint32_t dpadScanRight;
};

enum class ProfileNodeKind : uint32_t {
    Tap = 1,
    BurstTap = 2,
    AimLock = 3,
    FreeLook = 4,
    Swipe = 5,
    SmartCast = 6,
    Macro = 7,
};

enum class SerializedMacroActionKind : uint32_t {
    Tap = 1,
    Swipe = 2,
};

struct SerializedMacroAction {
    uint32_t kind;
    float relX;
    float relY;
    float endRelX;
    float endRelY;
    int32_t durationMs;
};

struct SerializedMacroStep {
    int32_t delayMs;
    uint32_t actionCount;
};

struct SerializedProfileNode {
    uint32_t kind;
    uint32_t scanCode;
    int32_t mouseButton;
    float relX;
    float relY;
    float endRelX;
    float endRelY;
    float fireRelX;
    float fireRelY;
    float sensitivityX;
    float sensitivityY;
    float castRadius;
    int32_t burstHz;
    int32_t durationMs;
    uint8_t acceleration;
    uint8_t stopPressOnRelease;
    uint8_t repeatWhileHeld;
    uint8_t reserved;
    int32_t tweak;
    uint32_t suspendScanCode;
    int32_t suspendMouseButton;
    int32_t aimProfile;
    uint32_t pathPointCount;
    uint32_t pressStepCount;
    uint32_t releaseStepCount;
    char id[64];
};

#pragma pack(pop)

inline std::string runtimeBaseDir() {
    const char *xdg = std::getenv("XDG_RUNTIME_DIR");
    if (xdg && xdg[0] != '\0') {
        return std::string(xdg);
    }
    return "/tmp";
}

inline std::string sanitizeInstanceId(const std::string &id) {
    std::string out;
    out.reserve(id.size());
    for (char c : id) {
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
            (c >= 'A' && c <= 'Z') || c == '-' || c == '_') {
            out.push_back(c);
        }
    }
    return out.empty() ? std::string("0") : out;
}

inline std::string waylandSocketNameForInstance(const std::string &id) {
    return "wayland-linstack-" + sanitizeInstanceId(id);
}

inline std::string compositorSocketPath(const std::string &id) {
    return runtimeBaseDir() + "/linstack-compositor-" + sanitizeInstanceId(id) + ".sock";
}

inline std::string compositorPidPath(const std::string &id) {
    return runtimeBaseDir() + "/linstack-compositor-" + sanitizeInstanceId(id) + ".pid";
}

inline bool sendIpcPacket(int sockFd,
                          MsgType type,
                          const void *payload = nullptr,
                          uint32_t payloadSize = 0,
                          const int *fds = nullptr,
                          uint32_t fdCount = 0) {
    if (sockFd < 0 || fdCount > kMaxIpcFds || payloadSize > kMaxIpcPayload) {
        return false;
    }

    PacketHeader hdr{};
    hdr.magic = kIpcMagic;
    hdr.type = static_cast<uint32_t>(type);
    hdr.payloadSize = payloadSize;
    hdr.fdCount = fdCount;

    std::vector<uint8_t> packet(sizeof(PacketHeader) + payloadSize);
    std::memcpy(packet.data(), &hdr, sizeof(PacketHeader));
    if (payload && payloadSize > 0) {
        std::memcpy(packet.data() + sizeof(PacketHeader), payload, payloadSize);
    }

    size_t sentTotal = 0;
    bool sentControl = (fdCount == 0);
    while (sentTotal < packet.size()) {
        struct iovec iov{};
        iov.iov_base = packet.data() + sentTotal;
        iov.iov_len = packet.size() - sentTotal;

        alignas(struct cmsghdr) char cmsgBuf[CMSG_SPACE(sizeof(int) * kMaxIpcFds)];
        struct msghdr msg{};
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;

        if (!sentControl && fds && fdCount > 0) {
            std::memset(cmsgBuf, 0, sizeof(cmsgBuf));
            msg.msg_control = cmsgBuf;
            msg.msg_controllen = CMSG_SPACE(sizeof(int) * fdCount);
            struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg);
            cmsg->cmsg_level = SOL_SOCKET;
            cmsg->cmsg_type = SCM_RIGHTS;
            cmsg->cmsg_len = CMSG_LEN(sizeof(int) * fdCount);
            std::memcpy(CMSG_DATA(cmsg), fds, sizeof(int) * fdCount);
        }

        ssize_t n = ::sendmsg(sockFd, &msg, MSG_NOSIGNAL);
        if (n > 0) {
            sentTotal += static_cast<size_t>(n);
            sentControl = true;
            continue;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            struct pollfd pfd{};
            pfd.fd = sockFd;
            pfd.events = POLLOUT;
            int pr = ::poll(&pfd, 1, 200);
            if (pr > 0) {
                continue;
            }
        }
        return false;
    }
    return true;
}

struct IpcMessage {
    MsgType type = MsgType::ClientHello;
    std::vector<uint8_t> payload;
    std::vector<int> fds;

    void closeFds() {
        for (int fd : fds) {
            if (fd >= 0) {
                ::close(fd);
            }
        }
        fds.clear();
    }
};

class IpcStreamReader {
public:
    IpcStreamReader() = default;
    ~IpcStreamReader() { reset(); }

    IpcStreamReader(const IpcStreamReader &) = delete;
    IpcStreamReader &operator=(const IpcStreamReader &) = delete;

    void reset() {
        m_hdrBytes = 0;
        m_payloadBytes = 0;
        m_hasHeader = false;
        m_payload.clear();
        for (int fd : m_pendingFds) {
            if (fd >= 0) {
                ::close(fd);
            }
        }
        m_pendingFds.clear();
    }

    // Reads all currently available packets without blocking.
    // Returns false if EOF or fatal socket error occurred.
    bool readAvailable(int sockFd, std::vector<IpcMessage> &outMessages) {
        while (sockFd >= 0) {
            if (!m_hasHeader) {
                size_t want = sizeof(PacketHeader) - m_hdrBytes;
                uint8_t *dst = reinterpret_cast<uint8_t *>(&m_hdr) + m_hdrBytes;
                int status = recvChunk(sockFd, dst, want);
                if (status == 0) {
                    return false; // EOF / closed
                }
                if (status < 0) {
                    if (errno == EAGAIN || errno == EWOULDBLOCK) {
                        return true;
                    }
                    return false;
                }
                m_hdrBytes += static_cast<size_t>(status);
                if (m_hdrBytes < sizeof(PacketHeader)) {
                    continue;
                }
                if (m_hdr.magic != kIpcMagic || m_hdr.payloadSize > kMaxIpcPayload || m_hdr.fdCount > kMaxIpcFds) {
                    reset();
                    return false;
                }
                m_hasHeader = true;
                m_payloadBytes = 0;
                m_payload.resize(m_hdr.payloadSize);
            }

            if (m_payloadBytes < m_hdr.payloadSize) {
                size_t want = m_hdr.payloadSize - m_payloadBytes;
                uint8_t *dst = m_payload.data() + m_payloadBytes;
                int status = recvChunk(sockFd, dst, want);
                if (status == 0) {
                    return false;
                }
                if (status < 0) {
                    if (errno == EAGAIN || errno == EWOULDBLOCK) {
                        return true;
                    }
                    return false;
                }
                m_payloadBytes += static_cast<size_t>(status);
                if (m_payloadBytes < m_hdr.payloadSize) {
                    continue;
                }
            }

            IpcMessage msg;
            msg.type = static_cast<MsgType>(m_hdr.type);
            msg.payload = std::move(m_payload);
            msg.fds = std::move(m_pendingFds);
            outMessages.push_back(std::move(msg));

            m_hasHeader = false;
            m_hdrBytes = 0;
            m_payloadBytes = 0;
            m_payload.clear();
            m_pendingFds.clear();
        }
        return false;
    }

private:
    int recvChunk(int sockFd, uint8_t *dst, size_t want) {
        struct iovec iov{};
        iov.iov_base = dst;
        iov.iov_len = want;

        alignas(struct cmsghdr) char cmsgBuf[CMSG_SPACE(sizeof(int) * 16)];
        struct msghdr msg{};
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        msg.msg_control = cmsgBuf;
        msg.msg_controllen = sizeof(cmsgBuf);

        ssize_t n = 0;
        do {
            n = ::recvmsg(sockFd, &msg, MSG_CMSG_CLOEXEC);
        } while (n < 0 && errno == EINTR);

        if (n > 0) {
            for (struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg); cmsg != nullptr; cmsg = CMSG_NXTHDR(&msg, cmsg)) {
                if (cmsg->cmsg_level == SOL_SOCKET && cmsg->cmsg_type == SCM_RIGHTS) {
                    size_t bytes = cmsg->cmsg_len - CMSG_LEN(0);
                    size_t count = bytes / sizeof(int);
                    const int *receivedFds = reinterpret_cast<const int *>(CMSG_DATA(cmsg));
                    for (size_t i = 0; i < count; ++i) {
                        m_pendingFds.push_back(receivedFds[i]);
                    }
                }
            }
            return static_cast<int>(n);
        }
        return static_cast<int>(n);
    }

    PacketHeader m_hdr{};
    size_t m_hdrBytes = 0;
    bool m_hasHeader = false;
    size_t m_payloadBytes = 0;
    std::vector<uint8_t> m_payload;
    std::vector<int> m_pendingFds;
};

} // namespace linstack::ipc

#endif // COMPOSITOR_IPC_PROTOCOL_H
