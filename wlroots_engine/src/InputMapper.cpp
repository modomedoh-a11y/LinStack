/*
 * Tarsia - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y) <httpsgithub.com/modomedoh-a11y/Tarsia/modomedoh-a11y/Tarsia>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "InputMapper.h"
#include <iostream>
#include <chrono>
#include <cmath>
#include <algorithm>

InputMapper::InputMapper(struct wlr_seat *seat, struct wlr_relative_pointer_manager_v1 *relPointerMgr)
: m_seat(seat)
, m_relPointerMgr(relPointerMgr)
{
    setupDefaultProfile();
}

InputMapper::~InputMapper() = default;

uint32_t InputMapper::getTimestampMs() const {
    auto now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

int32_t InputMapper::allocateSlot() {
    for (int32_t s = 0; s < 10; ++s) {
        if (m_activeSlots.find(s) == m_activeSlots.end()) {
            m_activeSlots.insert(s);
            return s;
        }
    }
    return 0;
}

void InputMapper::releaseSlot(int32_t slot) {
    if (slot >= 0) {
        m_activeSlots.erase(slot);
    }
}

void InputMapper::setGeometry(const ViewportRect &viewport, int androidWidth, int androidHeight, int screenHeight) {
    m_viewport = viewport;
    m_androidWidth = std::max(1, androidWidth);
    m_androidHeight = std::max(1, androidHeight);
    if (screenHeight > 0) m_screenHeight = screenHeight;
}

void InputMapper::windowToAndroid(int winX, int winY, double &outAndroidX, double &outAndroidY) const {
    if (m_viewport.width <= 0 || m_viewport.height <= 0) {
        outAndroidX = 0.0;
        outAndroidY = 0.0;
        return;
    }
    double relX = std::clamp(static_cast<double>(winX - m_viewport.x) / m_viewport.width, 0.0, 1.0);
    double relY = std::clamp(static_cast<double>(winY - m_viewport.y) / m_viewport.height, 0.0, 1.0);
    outAndroidX = relX * m_androidWidth;
    outAndroidY = relY * m_androidHeight;
}

void InputMapper::windowToNormalized(int winX, int winY, float &outNormX, float &outNormY) const {
    if (m_viewport.width <= 0 || m_viewport.height <= 0) {
        outNormX = 0.0f;
        outNormY = 0.0f;
        return;
    }
    outNormX = std::clamp(static_cast<float>(winX - m_viewport.x) / m_viewport.width, 0.0f, 1.0f);
    outNormY = std::clamp(static_cast<float>(winY - m_viewport.y) / m_viewport.height, 0.0f, 1.0f);
}

void InputMapper::setupDefaultProfile() {
    m_tapNodes.clear();
    m_tapNodes.push_back(KeyNode{"jump", WlrKeyNodeType::Tap, 65, 0.88f, 0.78f, 0});
    m_tapNodes.push_back(KeyNode{"reload", WlrKeyNodeType::Tap, 27, 0.88f, 0.52f, 0});
    m_tapNodes.push_back(KeyNode{"crouch", WlrKeyNodeType::Tap, 54, 0.82f, 0.86f, 0});
    m_tapNodes.push_back(KeyNode{"interact", WlrKeyNodeType::Tap, 26, 0.75f, 0.40f, 0});

    m_dpad.centerX = 0.18f;
    m_dpad.centerY = 0.70f;
    m_dpad.radius = 0.08f;
    m_dpad.scanUp = 0;
    m_dpad.scanLeft = 0;
    m_dpad.scanDown = 0;
    m_dpad.scanRight = 0;
    m_dpad.touchSlot = 0;

    m_aimNodes.clear();
    AimLockNodeConfig aim;
    aim.id = "aim_lock_1";
    aim.toggleScanCode = 67;
    aim.centerX = 0.50f;
    aim.centerY = 0.50f;
    aim.fireX = 0.82f;
    aim.fireY = 0.64f;
    aim.sensitivityX = 1.2f;
    aim.sensitivityY = 1.2f;
    aim.acceleration = false;
    aim.maxSweepRadius = 0.18f;
    aim.cameraTouchSlot = 0;
    aim.fireTouchSlot = 1;
    m_aimNodes.push_back(aim);
}

const AimLockNodeConfig* InputMapper::activeAimNode() const {
    if (m_aimLockActive && m_activeAimIndex >= 0 && m_activeAimIndex < static_cast<int>(m_aimNodes.size())) {
        return &m_aimNodes[m_activeAimIndex];
    }
    return nullptr;
}

const FreeLookConfig* InputMapper::activeFreeLookNode() const {
    if (m_freeLookActive && m_activeFreeLookIndex >= 0 && m_activeFreeLookIndex < static_cast<int>(m_freeLookNodes.size())) {
        return &m_freeLookNodes[m_activeFreeLookIndex];
    }
    return nullptr;
}

void InputMapper::setAimLockActive(bool active, int nodeIndex) {
    if (active && (nodeIndex < 0 || nodeIndex >= static_cast<int>(m_aimNodes.size()))) {
        return;
    }

    if (m_aimLockActive == active && (!active || m_activeAimIndex == nodeIndex)) {
        return;
    }

    uint32_t now = getTimestampMs();

    if (m_aimLockActive && m_seat) {
        if (m_pendingReleaseCameraSlot >= 0) {
            wlr_bridge_seat_touch_notify_up(m_seat, now, m_pendingReleaseCameraSlot);
            wlr_bridge_seat_touch_notify_frame(m_seat);
            releaseSlot(m_pendingReleaseCameraSlot);
            m_pendingReleaseCameraSlot = -1;
        }
        if (m_activeAimCameraSlot >= 0) {
            wlr_bridge_seat_touch_notify_up(m_seat, now + 1, m_activeAimCameraSlot);
            wlr_bridge_seat_touch_notify_frame(m_seat);
            releaseSlot(m_activeAimCameraSlot);
            m_activeAimCameraSlot = -1;
        }
        if (m_firing && m_activeAimFireSlot >= 0) {
            wlr_bridge_seat_touch_notify_up(m_seat, now + 2, m_activeAimFireSlot);
            wlr_bridge_seat_touch_notify_frame(m_seat);
            releaseSlot(m_activeAimFireSlot);
            m_activeAimFireSlot = -1;
            m_firing = false;
        }
    }

    m_aimLockActive = active;
    m_activeAimIndex = active ? nodeIndex : -1;
    m_accumAimX = 0.0;
    m_accumAimY = 0.0;
    m_subPixelRemX = 0.0;
    m_subPixelRemY = 0.0;
    m_lastAimMoveMs = 0;
    m_smoothAimDx = 0.0f;
    m_smoothAimDy = 0.0f;
    m_aimNeedsTouchDown = true;
    if (!active && !m_aimSuspendedByFreeLook) {
        m_suspendedAimIndex = -1;
    }
}

void InputMapper::tick(struct wlr_surface *surface) {
    if (!m_seat || !surface) return;
    struct wlr_surface *rootSurf = wlr_bridge_surface_get_root_surface(surface);
    if (!rootSurf) rootSurf = surface;
    uint32_t now = getTimestampMs();

    // BlueStacks Model: Keep camera slot anchored continuously without idle-timeout jitter

    // 1. Burst Tap (supports triggering multiple Burst buttons simultaneously)
    for (auto &kv : m_activeBursts) {
        for (ActiveBurst &b : kv.second) {
            uint32_t intervalMs = static_cast<uint32_t>(std::max(10, 1000 / std::clamp(b.cfg.burstHz, 1, 100)));
            if (b.isDown && (now - b.lastClickMs >= intervalMs / 2)) {
                wlr_bridge_seat_touch_notify_up(m_seat, now, b.slot);
                wlr_bridge_seat_touch_notify_frame(m_seat);
                b.isDown = false;
            } else if (!b.isDown && (now - b.lastClickMs >= intervalMs)) {
                double tx = b.cfg.relX * m_androidWidth;
                double ty = b.cfg.relY * m_androidHeight;
                wlr_bridge_seat_touch_notify_down(m_seat, rootSurf, now, b.slot, tx, ty);
                wlr_bridge_seat_touch_notify_frame(m_seat);
                b.isDown = true;
                b.lastClickMs = now;
            }
        }
    }

    // 2. Swipe
    for (auto it = m_activeSwipes.begin(); it != m_activeSwipes.end(); ) {
        uint32_t elapsed = now - it->startMs;
        float progress = std::clamp(static_cast<float>(elapsed) / std::max(1, it->cfg.durationMs), 0.0f, 1.0f);

        float rx = 0.0f, ry = 0.0f;
        if (it->cfg.pathPoints.size() >= 2) {
            float scaled = progress * (it->cfg.pathPoints.size() - 1);
            size_t idx0 = std::min(static_cast<size_t>(scaled), it->cfg.pathPoints.size() - 1);
            size_t idx1 = std::min(idx0 + 1, it->cfg.pathPoints.size() - 1);
            float localT = scaled - idx0;
            rx = it->cfg.pathPoints[idx0].first + (it->cfg.pathPoints[idx1].first - it->cfg.pathPoints[idx0].first) * localT;
            ry = it->cfg.pathPoints[idx0].second + (it->cfg.pathPoints[idx1].second - it->cfg.pathPoints[idx0].second) * localT;
        } else {
            rx = it->cfg.startX + (it->cfg.endX - it->cfg.startX) * progress;
            ry = it->cfg.startY + (it->cfg.endY - it->cfg.startY) * progress;
        }

        double ax = std::clamp(static_cast<double>(rx * m_androidWidth), 1.0, static_cast<double>(m_androidWidth - 2));
        double ay = std::clamp(static_cast<double>(ry * m_androidHeight), 1.0, static_cast<double>(m_androidHeight - 2));

        wlr_bridge_seat_touch_notify_motion(m_seat, now, it->slot, ax, ay);
        wlr_bridge_seat_touch_notify_frame(m_seat);

        if (progress >= 1.0f) {
            wlr_bridge_seat_touch_notify_up(m_seat, now + 1, it->slot);
            wlr_bridge_seat_touch_notify_frame(m_seat);
            releaseSlot(it->slot);
            it = m_activeSwipes.erase(it);
        } else {
            ++it;
        }
    }

    // 3. Parallel Step Macro Execution
    bool anyMacroTouch = false;
    for (auto mit = m_activeMacros.begin(); mit != m_activeMacros.end(); ) {
        if (mit->stepIndex >= mit->steps.size()) {
            if (mit->repeatWhileHeld && !mit->isReleasePhase &&
                ((mit->triggerKey < 0x10000 && m_heldScanCodes.count(mit->triggerKey) > 0))) {
                mit->stepIndex = 0;
                mit->waitingDelay = true;
                mit->phaseStartMs = now;
            } else {
                mit = m_activeMacros.erase(mit);
                continue;
            }
        }

        const MacroStepConfig &step = mit->steps[mit->stepIndex];

        if (mit->waitingDelay) {
            uint32_t delay = static_cast<uint32_t>(std::max(0, step.delayMs));
            if (now - mit->phaseStartMs < delay) {
                ++mit;
                continue;
            }
            // Delay elapsed -> launch ALL actions in this step simultaneously in parallel!
            mit->waitingDelay = false;
            mit->phaseStartMs = now;
            mit->runningActions.clear();

            for (const auto &act : step.actions) {
                ActiveMacroAction aa;
                aa.cfg = act;
                aa.slot = allocateSlot();
                aa.finished = false;
                double sx = std::clamp(static_cast<double>(act.relX * m_androidWidth), 1.0, static_cast<double>(m_androidWidth - 2));
                double sy = std::clamp(static_cast<double>(act.relY * m_androidHeight), 1.0, static_cast<double>(m_androidHeight - 2));
                wlr_bridge_seat_touch_notify_down(m_seat, rootSurf, now, aa.slot, sx, sy);
                anyMacroTouch = true;
                mit->runningActions.push_back(aa);
            }
            if (mit->runningActions.empty()) {
                mit->stepIndex++;
                mit->waitingDelay = true;
                mit->phaseStartMs = now;
            }
            ++mit;
            continue;
        }

        // Step is currently executing its parallel actions
        uint32_t elapsed = now - mit->phaseStartMs;
        bool allFinished = true;

        for (auto &aa : mit->runningActions) {
            if (aa.finished) continue;
            uint32_t dur = static_cast<uint32_t>(std::max(16, aa.cfg.durationMs));
            float prog = std::clamp(static_cast<float>(elapsed) / static_cast<float>(dur), 0.0f, 1.0f);

            if (aa.cfg.kind == MacroActionKind::Swipe) {
                float rx = aa.cfg.relX + (aa.cfg.endRelX - aa.cfg.relX) * prog;
                float ry = aa.cfg.relY + (aa.cfg.endRelY - aa.cfg.relY) * prog;
                double ax = std::clamp(static_cast<double>(rx * m_androidWidth), 1.0, static_cast<double>(m_androidWidth - 2));
                double ay = std::clamp(static_cast<double>(ry * m_androidHeight), 1.0, static_cast<double>(m_androidHeight - 2));
                wlr_bridge_seat_touch_notify_motion(m_seat, now, aa.slot, ax, ay);
                anyMacroTouch = true;
            }

            if (prog >= 1.0f) {
                wlr_bridge_seat_touch_notify_up(m_seat, now, aa.slot);
                releaseSlot(aa.slot);
                aa.slot = -1;
                aa.finished = true;
                anyMacroTouch = true;
            } else {
                allFinished = false;
            }
        }

        if (allFinished) {
            mit->runningActions.clear();
            mit->stepIndex++;
            mit->waitingDelay = true;
            mit->phaseStartMs = now;
        }
        ++mit;
    }

    if (anyMacroTouch) {
        wlr_bridge_seat_touch_notify_frame(m_seat);
    }
}

void InputMapper::startMacroSequence(const MacroNodeConfig &cfg, uint32_t triggerKey, bool isReleasePhase, struct wlr_surface *surface) {
    const auto &steps = isReleasePhase ? cfg.releaseSteps : cfg.pressSteps;
    if (steps.empty() || !m_seat || !surface) return;

    struct wlr_surface *rootSurf = wlr_bridge_surface_get_root_surface(surface);
    if (!rootSurf) rootSurf = surface;
    uint32_t now = getTimestampMs();

    ActiveMacroRun run;
    run.nodeId = cfg.id;
    run.triggerKey = triggerKey;
    run.isReleasePhase = isReleasePhase;
    run.repeatWhileHeld = (!isReleasePhase && cfg.repeatWhileHeld);
    run.steps = steps;
    run.stepIndex = 0;
    run.waitingDelay = true;
    run.phaseStartMs = now;

    // If first step has 0ms delay, start its parallel actions immediately with zero latency
    if (run.steps[0].delayMs <= 0) {
        run.waitingDelay = false;
        bool anyDown = false;
        for (const auto &act : run.steps[0].actions) {
            ActiveMacroAction aa;
            aa.cfg = act;
            aa.slot = allocateSlot();
            aa.finished = false;
            double sx = std::clamp(static_cast<double>(act.relX * m_androidWidth), 1.0, static_cast<double>(m_androidWidth - 2));
            double sy = std::clamp(static_cast<double>(act.relY * m_androidHeight), 1.0, static_cast<double>(m_androidHeight - 2));
            wlr_bridge_seat_touch_notify_down(m_seat, rootSurf, now, aa.slot, sx, sy);
            anyDown = true;
            run.runningActions.push_back(aa);
        }
        if (anyDown) {
            wlr_bridge_seat_touch_notify_frame(m_seat);
        }
        if (run.runningActions.empty()) {
            run.stepIndex = 1;
            run.waitingDelay = true;
        }
    }

    m_activeMacros.push_back(std::move(run));
}

void InputMapper::cancelMacroPressSequences(const std::string &nodeId, uint32_t now) {
    bool anyUp = false;
    for (auto it = m_activeMacros.begin(); it != m_activeMacros.end(); ) {
        if (!it->isReleasePhase && it->nodeId == nodeId) {
            for (auto &aa : it->runningActions) {
                if (!aa.finished && aa.slot >= 0) {
                    wlr_bridge_seat_touch_notify_up(m_seat, now, aa.slot);
                    releaseSlot(aa.slot);
                    aa.slot = -1;
                    aa.finished = true;
                    anyUp = true;
                }
            }
            it = m_activeMacros.erase(it);
        } else {
            ++it;
        }
    }
    if (anyUp && m_seat) {
        wlr_bridge_seat_touch_notify_frame(m_seat);
    }

}

void InputMapper::updateDpad(struct wlr_surface *surface) {
    if (!m_seat || !surface) return;
    struct wlr_surface *rootSurf = wlr_bridge_surface_get_root_surface(surface);
    if (!rootSurf) rootSurf = surface;

    bool up    = m_heldScanCodes.count(m_dpad.scanUp) > 0;
    bool down  = m_heldScanCodes.count(m_dpad.scanDown) > 0;
    bool left  = m_heldScanCodes.count(m_dpad.scanLeft) > 0;
    bool right = m_heldScanCodes.count(m_dpad.scanRight) > 0;

    float dx = 0.0f;
    float dy = 0.0f;

    if (up) dy -= 1.0f;
    if (down) dy += 1.0f;
    if (left) dx -= 1.0f;
    if (right) dx += 1.0f;

    uint32_t now = getTimestampMs();

    if (dx == 0.0f && dy == 0.0f) {
        if (m_dpadActive && m_activeDpadSlot >= 0) {
            m_dpadActive = false;
            wlr_bridge_seat_touch_notify_up(m_seat, now, m_activeDpadSlot);
            wlr_bridge_seat_touch_notify_frame(m_seat);
            releaseSlot(m_activeDpadSlot);
            m_activeDpadSlot = -1;
        }
        return;
    }

    float len = std::sqrt(dx * dx + dy * dy);
    dx /= len;
    dy /= len;

    double centerX = m_dpad.centerX * m_androidWidth;
    double centerY = m_dpad.centerY * m_androidHeight;
    double targetX = (m_dpad.centerX + dx * m_dpad.radius) * m_androidWidth;
    double targetY = (m_dpad.centerY + dy * m_dpad.radius) * m_androidHeight;

    if (!m_dpadActive) {
        m_dpadActive = true;
        m_activeDpadSlot = allocateSlot();
        wlr_bridge_seat_touch_notify_down(m_seat, rootSurf, now, m_activeDpadSlot, centerX, centerY);
        wlr_bridge_seat_touch_notify_frame(m_seat);
        wlr_bridge_seat_touch_notify_motion(m_seat, now + 1, m_activeDpadSlot, targetX, targetY);
        wlr_bridge_seat_touch_notify_frame(m_seat);
    } else if (m_activeDpadSlot >= 0) {
        wlr_bridge_seat_touch_notify_motion(m_seat, now, m_activeDpadSlot, targetX, targetY);
        wlr_bridge_seat_touch_notify_frame(m_seat);
    }
}


void InputMapper::sendRecentsCombo(struct wlr_surface *surface) {
    if (!m_seat || !surface) return;
    struct wlr_surface *rootSurf = wlr_bridge_surface_get_root_surface(surface);
    if (!rootSurf) rootSurf = surface;

    wlr_bridge_seat_keyboard_enter(m_seat, rootSurf);

    uint32_t now = getTimestampMs();
    wlr_bridge_seat_keyboard_notify_key(m_seat, now, 56, 1);
    wlr_bridge_seat_keyboard_notify_modifiers(m_seat);
    wlr_bridge_seat_keyboard_notify_key(m_seat, now + 10, 15, 1);
    wlr_bridge_seat_keyboard_notify_key(m_seat, now + 25, 15, 0);
    wlr_bridge_seat_keyboard_notify_key(m_seat, now + 35, 56, 0);
    wlr_bridge_seat_keyboard_notify_modifiers(m_seat);
}

void InputMapper::sendSystemKey(uint32_t evdevKeyCode, struct wlr_surface *surface) {
    if (!m_seat || !surface) return;
    struct wlr_surface *rootSurf = wlr_bridge_surface_get_root_surface(surface);
    if (!rootSurf) rootSurf = surface;

    wlr_bridge_seat_keyboard_enter(m_seat, rootSurf);

    uint32_t now = getTimestampMs();
    wlr_bridge_seat_keyboard_notify_key(m_seat, now, evdevKeyCode, 1);
    wlr_bridge_seat_keyboard_notify_key(m_seat, now + 15, evdevKeyCode, 0);
}

void InputMapper::forwardNativeKey(uint32_t scanCode, bool pressed, struct wlr_surface *surface) {
    if (!m_seat || !surface || scanCode == 0) return;
    struct wlr_surface *rootSurf = wlr_bridge_surface_get_root_surface(surface);
    if (!rootSurf) rootSurf = surface;

    wlr_bridge_seat_keyboard_enter(m_seat, rootSurf);

    uint32_t now = getTimestampMs();
    uint32_t evdevKey = (scanCode >= 8) ? (scanCode - 8) : scanCode;
    wlr_bridge_seat_keyboard_notify_key(m_seat, now, evdevKey, pressed ? 1 : 0);
    wlr_bridge_seat_keyboard_notify_modifiers(m_seat);
}

bool InputMapper::handleScanCodeDown(uint32_t scanCode, struct wlr_surface *surface) {
    if (scanCode == 0) return false;

    for (int i = 0; i < static_cast<int>(m_aimNodes.size()); ++i) {
        if (m_aimNodes[i].toggleScanCode == scanCode) {
            if (m_aimLockActive && m_activeAimIndex == i) {
                setAimLockActive(false, -1);
            } else {
                setAimLockActive(true, i);
            }
            return true;
        }
        if (m_aimNodes[i].suspendScanCode != 0 && m_aimNodes[i].suspendScanCode == scanCode) {
            if (m_aimLockActive && m_activeAimIndex == i && !m_aimSuspendedByHold) {
                m_aimSuspendedByHold = true;
                m_suspendedAimIndex = i;
                setAimLockActive(false, -1);
                m_aimSuspendedByHold = true;
                return true;
            }
        }
    }

    if (scanCode == 9) {
        bool handledEsc = false;
        if (m_aimLockActive) {
            setAimLockActive(false, -1);
            handledEsc = true;
        }
        if (m_freeLookActive && m_seat) {
            uint32_t now = getTimestampMs();
            m_freeLookActive = false;
            m_activeFreeLookIndex = -1;
            if (m_pendingReleaseFreeLookSlot >= 0) {
                wlr_bridge_seat_touch_notify_up(m_seat, now, m_pendingReleaseFreeLookSlot);
                releaseSlot(m_pendingReleaseFreeLookSlot);
                m_pendingReleaseFreeLookSlot = -1;
            }
            if (m_activeFreeLookSlot >= 0) {
                wlr_bridge_seat_touch_notify_up(m_seat, now + 1, m_activeFreeLookSlot);
                releaseSlot(m_activeFreeLookSlot);
                m_activeFreeLookSlot = -1;
            }
            wlr_bridge_seat_touch_notify_frame(m_seat);
            handledEsc = true;
        }
        if (handledEsc) return true;
    }

    m_heldScanCodes.insert(scanCode);
    bool handled = false;

    if (scanCode == m_dpad.scanUp || scanCode == m_dpad.scanDown ||
        scanCode == m_dpad.scanLeft || scanCode == m_dpad.scanRight) {
        updateDpad(surface);
        handled = true;
    }

    if (!m_seat || !surface) return handled;
    struct wlr_surface *rootSurf = wlr_bridge_surface_get_root_surface(surface);
    if (!rootSurf) rootSurf = surface;
    uint32_t now = getTimestampMs();

    // 1. Free Look
    for (int i = 0; i < static_cast<int>(m_freeLookNodes.size()); ++i) {
        if (m_freeLookNodes[i].holdScanCode == scanCode) {
            if (!m_freeLookActive) {
                if (m_aimLockActive) {
                    m_aimSuspendedByFreeLook = true;
                    m_suspendedAimIndex = m_activeAimIndex;
                    setAimLockActive(false, -1);
                    m_aimSuspendedByFreeLook = true;
                }
                m_freeLookActive = true;
                m_activeFreeLookIndex = i;
                m_accumFreeLookX = 0.0f;
                m_accumFreeLookY = 0.0f;
            }
            handled = true;
            break;
        }
    }

    // 2. Burst Tap (trigger all Burst buttons bound to this key simultaneously)
    if (m_activeBursts.find(scanCode) == m_activeBursts.end()) {
        std::vector<ActiveBurst> bursts;
        for (const auto &bn : m_burstNodes) {
            if (bn.scanCode == scanCode) {
                ActiveBurst ab;
                ab.cfg = bn;
                ab.slot = allocateSlot();
                ab.lastClickMs = now;
                ab.isDown = true;
                bursts.push_back(ab);

                double tx = bn.relX * m_androidWidth;
                double ty = bn.relY * m_androidHeight;
                wlr_bridge_seat_touch_notify_down(m_seat, rootSurf, now, ab.slot, tx, ty);
            }
        }
        if (!bursts.empty()) {
            wlr_bridge_seat_touch_notify_frame(m_seat);
            m_activeBursts[scanCode] = std::move(bursts);
            handled = true;
        }
    } else {
        handled = true;
    }

    // 3. Swipe (trigger all Swipe paths bound to this key simultaneously)
    bool anySwipe = false;
    for (const auto &sw : m_swipeNodes) {
        if (sw.scanCode == scanCode) {
            ActiveSwipe as;
            as.cfg = sw;
            as.slot = allocateSlot();
            as.startMs = now;
            m_activeSwipes.push_back(as);

            double sx = sw.startX * m_androidWidth;
            double sy = sw.startY * m_androidHeight;
            wlr_bridge_seat_touch_notify_down(m_seat, rootSurf, now, as.slot, sx, sy);
            anySwipe = true;
        }
    }
    if (anySwipe) {
        wlr_bridge_seat_touch_notify_frame(m_seat);
        handled = true;
    }

    // 4. Smart Cast (trigger all Smart Cast buttons bound to this key simultaneously)
    bool anySmartCast = false;
    for (const auto &sc : m_smartCastNodes) {
        if (sc.scanCode == scanCode) {
            bool alreadyActive = false;
            for (const auto &asc : m_activeSmartCasts) {
                if (asc.cfg.id == sc.id && asc.cfg.scanCode == scanCode) {
                    alreadyActive = true;
                    break;
                }
            }
            if (!alreadyActive) {
                ActiveSmartCast asc;
                asc.cfg = sc;
                asc.slot = allocateSlot();
                asc.accumX = 0.0f;
                asc.accumY = 0.0f;
                m_activeSmartCasts.push_back(asc);

                double cx = sc.centerX * m_androidWidth;
                double cy = sc.centerY * m_androidHeight;
                wlr_bridge_seat_touch_notify_down(m_seat, rootSurf, now, asc.slot, cx, cy);
                anySmartCast = true;
            }
            handled = true;
        }
    }
    if (anySmartCast) {
        m_smartCasting = true;
        wlr_bridge_seat_touch_notify_frame(m_seat);
    }

    // 4.5 Macro On-Press
    for (const auto &mc : m_macroNodes) {
        if (mc.scanCode == scanCode) {
            cancelMacroPressSequences(mc.id, now);
            startMacroSequence(mc, scanCode, false, surface);
            handled = true;
        }
    }

    // 5. Tap (trigger all Tap buttons bound to this key simultaneously)
    if (m_scanCodeToSlots.find(scanCode) == m_scanCodeToSlots.end()) {
        std::vector<int32_t> slots;
        for (const auto &node : m_tapNodes) {
            if (node.scanCode == scanCode) {
                int32_t slot = allocateSlot();
                slots.push_back(slot);

                double tx = node.relX * m_androidWidth;
                double ty = node.relY * m_androidHeight;
                wlr_bridge_seat_touch_notify_down(m_seat, rootSurf, now, slot, tx, ty);
            }
        }
        if (!slots.empty()) {
            wlr_bridge_seat_touch_notify_frame(m_seat);
            m_scanCodeToSlots[scanCode] = std::move(slots);
            handled = true;
        }
    } else {
        handled = true;
    }

    return handled;
}

bool InputMapper::handleScanCodeUp(uint32_t scanCode, struct wlr_surface *surface) {
    if (scanCode == 0) return false;
    m_heldScanCodes.erase(scanCode);

    if (m_aimSuspendedByHold && m_suspendedAimIndex >= 0 &&
        m_suspendedAimIndex < static_cast<int>(m_aimNodes.size()) &&
        m_aimNodes[m_suspendedAimIndex].suspendScanCode == scanCode) {
        int restoreIdx = m_suspendedAimIndex;
        m_aimSuspendedByHold = false;
        m_suspendedAimIndex = -1;
        setAimLockActive(true, restoreIdx);
        return true;
    }

    bool handled = false;
    if (scanCode == m_dpad.scanUp || scanCode == m_dpad.scanDown ||
        scanCode == m_dpad.scanLeft || scanCode == m_dpad.scanRight) {
        updateDpad(surface);
        handled = true;
    }

    if (!m_seat) return handled;
    uint32_t now = getTimestampMs();

    // Free Look release
    if (m_freeLookActive && m_activeFreeLookIndex >= 0 &&
        m_freeLookNodes[m_activeFreeLookIndex].holdScanCode == scanCode) {
        m_freeLookActive = false;
        m_activeFreeLookIndex = -1;
        if (m_pendingReleaseFreeLookSlot >= 0) {
            wlr_bridge_seat_touch_notify_up(m_seat, now, m_pendingReleaseFreeLookSlot);
            releaseSlot(m_pendingReleaseFreeLookSlot);
            m_pendingReleaseFreeLookSlot = -1;
        }
        if (m_activeFreeLookSlot >= 0) {
            wlr_bridge_seat_touch_notify_up(m_seat, now + 1, m_activeFreeLookSlot);
            releaseSlot(m_activeFreeLookSlot);
            m_activeFreeLookSlot = -1;
        }
        wlr_bridge_seat_touch_notify_frame(m_seat);
        if (m_aimSuspendedByFreeLook && m_suspendedAimIndex >= 0) {
            int restoreIdx = m_suspendedAimIndex;
            m_aimSuspendedByFreeLook = false;
            m_suspendedAimIndex = -1;
            setAimLockActive(true, restoreIdx);
        }
        handled = true;
    }

    // Burst Tap release (release all Burst buttons bound to this key)
    auto burstIt = m_activeBursts.find(scanCode);
    if (burstIt != m_activeBursts.end()) {
        bool anyUp = false;
        for (const auto &b : burstIt->second) {
            if (b.isDown) {
                wlr_bridge_seat_touch_notify_up(m_seat, now, b.slot);
                anyUp = true;
            }
            releaseSlot(b.slot);
        }
        if (anyUp) wlr_bridge_seat_touch_notify_frame(m_seat);
        m_activeBursts.erase(burstIt);
        handled = true;
    }

    // Smart Cast release (release all Smart Cast buttons bound to this key)
    bool anyScUp = false;
    for (auto it = m_activeSmartCasts.begin(); it != m_activeSmartCasts.end(); ) {
        if (it->cfg.scanCode == scanCode) {
            if (it->slot >= 0) {
                wlr_bridge_seat_touch_notify_up(m_seat, now, it->slot);
                releaseSlot(it->slot);
                anyScUp = true;
            }
            it = m_activeSmartCasts.erase(it);
            handled = true;
        } else {
            ++it;
        }
    }
    if (anyScUp) {
        wlr_bridge_seat_touch_notify_frame(m_seat);
    }
    m_smartCasting = !m_activeSmartCasts.empty();

    // Macro On-Release
    for (const auto &mc : m_macroNodes) {
        if (mc.scanCode == scanCode) {
            if (mc.stopPressOnRelease) {
                cancelMacroPressSequences(mc.id, now);
            }
            if (!mc.releaseSteps.empty() && surface) {
                startMacroSequence(mc, scanCode, true, surface);
            }
            handled = true;
        }
    }

    // Tap release (release all Tap buttons bound to this key)
    auto it = m_scanCodeToSlots.find(scanCode);
    if (it != m_scanCodeToSlots.end()) {
        for (int32_t slot : it->second) {
            wlr_bridge_seat_touch_notify_up(m_seat, now, slot);
            releaseSlot(slot);
        }
        wlr_bridge_seat_touch_notify_frame(m_seat);
        m_scanCodeToSlots.erase(it);
        handled = true;
    }

    return handled;
}

bool InputMapper::handleMappedMouseDown(int button, struct wlr_surface *surface) {
    if (button <= 1 || !m_seat || !surface) return false;
    struct wlr_surface *rootSurf = wlr_bridge_surface_get_root_surface(surface);
    if (!rootSurf) rootSurf = surface;
    uint32_t now = getTimestampMs();

    for (int i = 0; i < static_cast<int>(m_aimNodes.size()); ++i) {
        if (m_aimNodes[i].toggleMouseButton == button) {
            if (m_aimLockActive && m_activeAimIndex == i) setAimLockActive(false, -1);
            else setAimLockActive(true, i);
            return true;
        }
    }
    for (int i = 0; i < static_cast<int>(m_freeLookNodes.size()); ++i) {
        if (m_freeLookNodes[i].holdMouseButton == button) {
            if (!m_freeLookActive) {
                if (m_aimLockActive) {
                    m_aimSuspendedByFreeLook = true;
                    m_suspendedAimIndex = m_activeAimIndex;
                    setAimLockActive(false, -1);
                    m_aimSuspendedByFreeLook = true;
                }
                m_freeLookActive = true;
                m_activeFreeLookIndex = i;
                m_accumFreeLookX = 0.0f;
                m_accumFreeLookY = 0.0f;
            }
            return true;
        }
    }
    bool handled = false;
    uint32_t pseudoKey = 0x10000 + button;

    if (m_activeBursts.find(pseudoKey) == m_activeBursts.end()) {
        std::vector<ActiveBurst> bursts;
        for (const auto &bn : m_burstNodes) {
            if (bn.mouseButton == button) {
                ActiveBurst ab{bn, allocateSlot(), now, true};
                bursts.push_back(ab);
                wlr_bridge_seat_touch_notify_down(m_seat, rootSurf, now, ab.slot, bn.relX * m_androidWidth, bn.relY * m_androidHeight);
            }
        }
        if (!bursts.empty()) {
            wlr_bridge_seat_touch_notify_frame(m_seat);
            m_activeBursts[pseudoKey] = std::move(bursts);
            handled = true;
        }
    } else {
        handled = true;
    }

    bool anySwipe = false;
    for (const auto &sw : m_swipeNodes) {
        if (sw.mouseButton == button) {
            ActiveSwipe as{sw, allocateSlot(), now};
            m_activeSwipes.push_back(as);
            wlr_bridge_seat_touch_notify_down(m_seat, rootSurf, now, as.slot, sw.startX * m_androidWidth, sw.startY * m_androidHeight);
            anySwipe = true;
        }
    }
    if (anySwipe) {
        wlr_bridge_seat_touch_notify_frame(m_seat);
        handled = true;
    }

    bool anySc = false;
    for (const auto &sc : m_smartCastNodes) {
        if (sc.mouseButton == button) {
            bool alreadyActive = false;
            for (const auto &asc : m_activeSmartCasts) {
                if (asc.cfg.id == sc.id && asc.cfg.mouseButton == button) {
                    alreadyActive = true;
                    break;
                }
            }
            if (!alreadyActive) {
                ActiveSmartCast asc{sc, allocateSlot(), 0.0f, 0.0f};
                m_activeSmartCasts.push_back(asc);
                wlr_bridge_seat_touch_notify_down(m_seat, rootSurf, now, asc.slot, sc.centerX * m_androidWidth, sc.centerY * m_androidHeight);
                anySc = true;
            }
            handled = true;
        }
    }
    if (anySc) {
        m_smartCasting = true;
        wlr_bridge_seat_touch_notify_frame(m_seat);
    }

    for (const auto &mc : m_macroNodes) {
        if (mc.mouseButton == button) {
            cancelMacroPressSequences(mc.id, now);
            startMacroSequence(mc, pseudoKey, false, surface);
            handled = true;
        }
    }

    if (m_mouseBtnToSlots.find(button) == m_mouseBtnToSlots.end()) {
        std::vector<int32_t> slots;
        for (const auto &node : m_tapNodes) {
            if (node.mouseButton == button) {
                int32_t slot = allocateSlot();
                slots.push_back(slot);
                wlr_bridge_seat_touch_notify_down(m_seat, rootSurf, now, slot, node.relX * m_androidWidth, node.relY * m_androidHeight);
            }
        }
        if (!slots.empty()) {
            wlr_bridge_seat_touch_notify_frame(m_seat);
            m_mouseBtnToSlots[button] = std::move(slots);
            handled = true;
        }
    } else {
        handled = true;
    }

    return handled;
}

bool InputMapper::handleMappedMouseUp(int button, struct wlr_surface *surface) {
    (void)surface;
    if (button <= 1 || !m_seat) return false;
    uint32_t now = getTimestampMs();
    bool handled = false;

    if (m_freeLookActive && m_activeFreeLookIndex >= 0 &&
        m_freeLookNodes[m_activeFreeLookIndex].holdMouseButton == button) {
        m_freeLookActive = false;
        m_activeFreeLookIndex = -1;
        if (m_pendingReleaseFreeLookSlot >= 0) {
            wlr_bridge_seat_touch_notify_up(m_seat, now, m_pendingReleaseFreeLookSlot);
            releaseSlot(m_pendingReleaseFreeLookSlot);
            m_pendingReleaseFreeLookSlot = -1;
        }
        if (m_activeFreeLookSlot >= 0) {
            wlr_bridge_seat_touch_notify_up(m_seat, now + 1, m_activeFreeLookSlot);
            releaseSlot(m_activeFreeLookSlot);
            m_activeFreeLookSlot = -1;
        }
        wlr_bridge_seat_touch_notify_frame(m_seat);
        if (m_aimSuspendedByFreeLook && m_suspendedAimIndex >= 0) {
            int restoreIdx = m_suspendedAimIndex;
            m_aimSuspendedByFreeLook = false;
            m_suspendedAimIndex = -1;
            setAimLockActive(true, restoreIdx);
        }
        handled = true;
    }

    uint32_t pseudoKey = 0x10000 + button;
    auto burstIt = m_activeBursts.find(pseudoKey);
    if (burstIt != m_activeBursts.end()) {
        bool anyUp = false;
        for (const auto &b : burstIt->second) {
            if (b.isDown) {
                wlr_bridge_seat_touch_notify_up(m_seat, now, b.slot);
                anyUp = true;
            }
            releaseSlot(b.slot);
        }
        if (anyUp) wlr_bridge_seat_touch_notify_frame(m_seat);
        m_activeBursts.erase(burstIt);
        handled = true;
    }

    bool anyScUp = false;
    for (auto it = m_activeSmartCasts.begin(); it != m_activeSmartCasts.end(); ) {
        if (it->cfg.mouseButton == button) {
            if (it->slot >= 0) {
                wlr_bridge_seat_touch_notify_up(m_seat, now, it->slot);
                releaseSlot(it->slot);
                anyScUp = true;
            }
            it = m_activeSmartCasts.erase(it);
            handled = true;
        } else {
            ++it;
        }
    }
    if (anyScUp) wlr_bridge_seat_touch_notify_frame(m_seat);
    m_smartCasting = !m_activeSmartCasts.empty();

    for (const auto &mc : m_macroNodes) {
        if (mc.mouseButton == button) {
            if (mc.stopPressOnRelease) {
                cancelMacroPressSequences(mc.id, now);
            }
            if (!mc.releaseSteps.empty() && surface) {
                startMacroSequence(mc, pseudoKey, true, surface);
            }
            handled = true;
        }
    }

    auto it = m_mouseBtnToSlots.find(button);
    if (it != m_mouseBtnToSlots.end()) {
        for (int32_t slot : it->second) {
            wlr_bridge_seat_touch_notify_up(m_seat, now, slot);
            releaseSlot(slot);
        }
        wlr_bridge_seat_touch_notify_frame(m_seat);
        m_mouseBtnToSlots.erase(it);
        handled = true;
    }

    return handled;
}

bool InputMapper::handleMouseDown(int button, int winX, int winY, struct wlr_surface *surface, bool keymapperEnabled) {
    if (!m_seat || !surface) return false;
    struct wlr_surface *rootSurf = wlr_bridge_surface_get_root_surface(surface);
    if (!rootSurf) rootSurf = surface;
    uint32_t now = getTimestampMs();

    if (keymapperEnabled && button > 1 && handleMappedMouseDown(button, surface)) {
        return true;
    }

    const auto *aim = keymapperEnabled ? activeAimNode() : nullptr;
    if (aim) {
        if (button == 1 && !m_firing) {
            m_firing = true;
            m_activeAimFireSlot = allocateSlot();
            double fx = aim->fireX * m_androidWidth;
            double fy = aim->fireY * m_androidHeight;
            wlr_bridge_seat_touch_notify_down(m_seat, rootSurf, now, m_activeAimFireSlot, fx, fy);
            wlr_bridge_seat_touch_notify_frame(m_seat);
            return true;
        }
        return false;
    }

    if (button == 1 && !m_isTouching) {
        m_isTouching = true;
        m_activeMouseSlot = allocateSlot();
        double ax, ay;
        windowToAndroid(winX, winY, ax, ay);
        wlr_bridge_seat_touch_notify_down(m_seat, rootSurf, now, m_activeMouseSlot, ax, ay);
        wlr_bridge_seat_touch_notify_frame(m_seat);
        return true;
    }

    return false;
}

bool InputMapper::handleMouseUp(int button, int winX, int winY, struct wlr_surface *surface, bool keymapperEnabled) {
    (void)winX;
    (void)winY;
    (void)surface;

    if (!m_seat) return false;
    uint32_t now = getTimestampMs();

    if (keymapperEnabled && button > 1 && handleMappedMouseUp(button, surface)) {
        return true;
    }

    const auto *aim = activeAimNode();
    if (aim) {
        if (button == 1 && m_firing) {
            m_firing = false;
            if (m_activeAimFireSlot >= 0) {
                wlr_bridge_seat_touch_notify_up(m_seat, now, m_activeAimFireSlot);
                wlr_bridge_seat_touch_notify_frame(m_seat);
                releaseSlot(m_activeAimFireSlot);
                m_activeAimFireSlot = -1;
            }
            return true;
        }
        return false;
    }

    if (button == 1 && m_isTouching) {
        m_isTouching = false;
        if (m_activeMouseSlot >= 0) {
            wlr_bridge_seat_touch_notify_up(m_seat, now, m_activeMouseSlot);
            wlr_bridge_seat_touch_notify_frame(m_seat);
            releaseSlot(m_activeMouseSlot);
            m_activeMouseSlot = -1;
        }
        return true;
    }

    return false;
}

void InputMapper::releaseAllMappedInputs(struct wlr_surface *surface) {
    (void)surface;
    if (!m_seat) return;
    uint32_t now = getTimestampMs();
    bool anyUp = false;

    if (m_dpadActive && m_activeDpadSlot >= 0) {
        m_dpadActive = false;
        wlr_bridge_seat_touch_notify_up(m_seat, now, m_activeDpadSlot);
        releaseSlot(m_activeDpadSlot);
        m_activeDpadSlot = -1;
        anyUp = true;
    }
    for (auto &kv : m_scanCodeToSlots) {
        for (int32_t slot : kv.second) {
            wlr_bridge_seat_touch_notify_up(m_seat, now, slot);
            releaseSlot(slot);
            anyUp = true;
        }
    }
    m_scanCodeToSlots.clear();

    for (auto &kv : m_mouseBtnToSlots) {
        for (int32_t slot : kv.second) {
            wlr_bridge_seat_touch_notify_up(m_seat, now, slot);
            releaseSlot(slot);
            anyUp = true;
        }
    }
    m_mouseBtnToSlots.clear();

    for (auto &kv : m_activeBursts) {
        for (const auto &b : kv.second) {
            if (b.isDown) {
                wlr_bridge_seat_touch_notify_up(m_seat, now, b.slot);
                anyUp = true;
            }
            releaseSlot(b.slot);
        }
    }
    m_activeBursts.clear();

    for (const auto &sw : m_activeSwipes) {
        wlr_bridge_seat_touch_notify_up(m_seat, now, sw.slot);
        releaseSlot(sw.slot);
        anyUp = true;
    }
    m_activeSwipes.clear();

    for (const auto &asc : m_activeSmartCasts) {
        if (asc.slot >= 0) {
            wlr_bridge_seat_touch_notify_up(m_seat, now, asc.slot);
            releaseSlot(asc.slot);
            anyUp = true;
        }
    }
    m_activeSmartCasts.clear();
    m_smartCasting = false;

    for (auto &run : m_activeMacros) {
        for (auto &aa : run.runningActions) {
            if (!aa.finished && aa.slot >= 0) {
                wlr_bridge_seat_touch_notify_up(m_seat, now, aa.slot);
                releaseSlot(aa.slot);
                anyUp = true;
            }
        }
    }
    m_activeMacros.clear();

    if (m_freeLookActive || m_activeFreeLookSlot >= 0) {
        m_freeLookActive = false;
        m_activeFreeLookIndex = -1;
        if (m_activeFreeLookSlot >= 0) {
            wlr_bridge_seat_touch_notify_up(m_seat, now, m_activeFreeLookSlot);
            releaseSlot(m_activeFreeLookSlot);
            m_activeFreeLookSlot = -1;
            anyUp = true;
        }
    }
    m_aimSuspendedByFreeLook = false;
    m_aimSuspendedByHold = false;
    m_heldScanCodes.clear();

    if (anyUp) {
        wlr_bridge_seat_touch_notify_frame(m_seat);
    }
}

bool InputMapper::handleMouseMove(int winX, int winY, float deltaX, float deltaY, struct wlr_surface *surface) {
    if (!m_seat || !surface) return false;
    struct wlr_surface *rootSurf = wlr_bridge_surface_get_root_surface(surface);
    if (!rootSurf) rootSurf = surface;
    uint32_t now = getTimestampMs();

    // 1. Smart Cast (move all active Smart Cast nodes simultaneously)
    if (m_smartCasting && !m_activeSmartCasts.empty()) {
        for (auto &asc : m_activeSmartCasts) {
            if (asc.slot < 0) continue;
            double cx = asc.cfg.centerX * m_androidWidth;
            double cy = asc.cfg.centerY * m_androidHeight;

            float mx = 0.0f, my = 0.0f;
            if (m_aimLockActive && (deltaX != 0 || deltaY != 0)) {
                asc.accumX += deltaX * asc.cfg.sensitivity;
                asc.accumY += deltaY * asc.cfg.sensitivity;
                mx = asc.accumX;
                my = asc.accumY;
            } else {
                double ax, ay;
                windowToAndroid(winX, winY, ax, ay);
                mx = static_cast<float>(ax - cx) * asc.cfg.sensitivity;
                my = static_cast<float>(ay - cy) * asc.cfg.sensitivity;
            }

            float dist = std::sqrt(mx * mx + my * my);
            float maxR = asc.cfg.castRadius;
            if (dist > maxR && dist > 0.001f) {
                mx = (mx / dist) * maxR;
                my = (my / dist) * maxR;
                asc.accumX = mx;
                asc.accumY = my;
            }

            double tx = std::clamp(cx + mx, 2.0, static_cast<double>(m_androidWidth - 3));
            double ty = std::clamp(cy + my, 2.0, static_cast<double>(m_androidHeight - 3));
            wlr_bridge_seat_touch_notify_motion(m_seat, now, asc.slot, tx, ty);
        }
        wlr_bridge_seat_touch_notify_frame(m_seat);
        return true;
    }

    // 2. Unbounded Free Look with Per-Profile Hyperbolic Damping
    if (m_freeLookActive && m_activeFreeLookIndex >= 0 && m_activeFreeLookIndex < static_cast<int>(m_freeLookNodes.size())) {
        const auto &fl = m_freeLookNodes[m_activeFreeLookIndex];
        if (deltaX == 0.0f && deltaY == 0.0f) return true;

        const double startX = std::clamp(static_cast<double>(fl.centerX * m_androidWidth), m_androidWidth * 0.05, m_androidWidth * 0.95);
        const double startY = std::clamp(static_cast<double>(fl.centerY * m_androidHeight), m_androidHeight * 0.05, m_androidHeight * 0.95);

        if (m_activeFreeLookSlot < 0) {
            m_activeFreeLookSlot = allocateSlot();
            m_accumFreeLookX = static_cast<float>(startX);
            m_accumFreeLookY = static_cast<float>(startY);
            wlr_bridge_seat_touch_notify_down(m_seat, rootSurf, now, m_activeFreeLookSlot, startX, startY);
            wlr_bridge_seat_touch_notify_frame(m_seat);
        }

        double dampingK = 15.0;
        if (fl.profile == 1) {
            dampingK = 0.0;
        } else if (fl.profile == 2) {
            dampingK = 8.0;
        }

        double tweakScaleX = 1.0;
        if (dampingK > 0.0) {
            double distXFromStart = std::abs(static_cast<double>(m_accumFreeLookX) - startX);
            double normDistX = distXFromStart / static_cast<double>(std::max(1, m_androidWidth));
            tweakScaleX = 1.0 / (1.0 + (dampingK * normDistX));
        }

        const double refScale = static_cast<double>(std::max(1, m_screenHeight));
        const double scaleFactor = static_cast<double>(m_androidHeight) / refScale;
        float pixelDx = static_cast<float>(static_cast<double>(deltaX) * static_cast<double>(fl.sensitivityX) * scaleFactor * tweakScaleX);
        float pixelDy = static_cast<float>(static_cast<double>(deltaY) * static_cast<double>(fl.sensitivityY) * scaleFactor);

        if (pixelDx == 0.0f && pixelDy == 0.0f) return true;

        m_accumFreeLookX += pixelDx;
        m_accumFreeLookY += pixelDy;
        wlr_bridge_seat_touch_notify_motion(m_seat, now, m_activeFreeLookSlot, m_accumFreeLookX, m_accumFreeLookY);
        wlr_bridge_seat_touch_notify_frame(m_seat);
        return true;
    }

    // 3. Unbounded Wayland Compositor Aim Lock with Per-Profile + Hyperbolic Tweak Damping
    const auto *aim = activeAimNode();
    if (aim && !m_freeLookActive) {
        if (deltaX == 0.0f && deltaY == 0.0f) return true;

        m_lastAimMoveMs = now;

        auto resolveTweakDamping = [](int tweak) -> double {
            if (tweak <= 1) return 0.0;
            if (tweak == 16450) return 15.0;
            if (tweak == 21002) return 9.5;
            if (tweak == 88594) return 11.5;
            if (tweak % 100000 == 16450) return 14.2;
            return std::clamp((tweak & 0xFFFF) / 1096.0, 0.0, 30.0);
        };

        const double anchorX = std::clamp(static_cast<double>(aim->centerX) * m_androidWidth, m_androidWidth * 0.05, m_androidWidth * 0.95);
        const double anchorY = std::clamp(static_cast<double>(aim->centerY) * m_androidHeight, m_androidHeight * 0.05, m_androidHeight * 0.95);

        if (m_activeAimCameraSlot < 0) {
            m_activeAimCameraSlot = allocateSlot();
            m_accumAimX = anchorX;
            m_accumAimY = anchorY;
            wlr_bridge_seat_touch_notify_down(m_seat, rootSurf, now, m_activeAimCameraSlot, anchorX, anchorY);
            wlr_bridge_seat_touch_notify_frame(m_seat);
        }

        // 0: Free Fire (uses tweak damping, default 15.0 for 16450)
        // 1: PUBG Mobile / CODM (damping = 0.0 -> 1:1 linear)
        // 2: Standoff 2 (damping = 8.0)
        double dampingK = 0.0;
        if (aim->aimProfile == 1) {
            dampingK = 0.0;
        } else if (aim->aimProfile == 2) {
            dampingK = 8.0;
        } else {
            dampingK = resolveTweakDamping(aim->tweak);
        }

        double tweakScaleX = 1.0;
        if (dampingK > 0.0) {
            double distXFromStart = std::abs(m_accumAimX - anchorX);
            double normDistX = distXFromStart / static_cast<double>(std::max(1, m_androidWidth));
            tweakScaleX = 1.0 / (1.0 + (dampingK * normDistX));
        }

        const double refScale = static_cast<double>(std::max(1, m_screenHeight));
        const double scaleFactor = static_cast<double>(m_androidHeight) / refScale;
        double rawPixelDx = (static_cast<double>(deltaX) * static_cast<double>(aim->sensitivityX) * scaleFactor * tweakScaleX) + m_subPixelRemX;
        double rawPixelDy = (static_cast<double>(deltaY) * static_cast<double>(aim->sensitivityY) * scaleFactor) + m_subPixelRemY;

        double pixelDx = std::trunc(rawPixelDx * 4.0) / 4.0;
        double pixelDy = std::trunc(rawPixelDy * 4.0) / 4.0;
        m_subPixelRemX = rawPixelDx - pixelDx;
        m_subPixelRemY = rawPixelDy - pixelDy;

        if (pixelDx == 0.0 && pixelDy == 0.0) return true;

        // Unbounded Wayland touch coordinates (no screen edge clamping or re-anchoring)
        m_accumAimX += pixelDx;
        m_accumAimY += pixelDy;
        wlr_bridge_seat_touch_notify_motion(m_seat, now, m_activeAimCameraSlot, m_accumAimX, m_accumAimY);
        wlr_bridge_seat_touch_notify_frame(m_seat);
        return true;
    }

    if (!m_isTouching || m_activeMouseSlot < 0) return false;

    double ax, ay;
    windowToAndroid(winX, winY, ax, ay);
    wlr_bridge_seat_touch_notify_motion(m_seat, now, m_activeMouseSlot, ax, ay);
    wlr_bridge_seat_touch_notify_frame(m_seat);
    return true;
}
