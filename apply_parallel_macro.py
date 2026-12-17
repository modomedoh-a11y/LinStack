#!/usr/bin/env python3
import os
from pathlib import Path

def replace_exact(path_str, old_block, new_block, label):
    p = Path(path_str)
    assert p.exists(), f"File not found: {p}"
    content = p.read_text(encoding="utf-8")
    assert old_block in content, f"Anchor block not found in {p} [{label}]"
    assert content.count(old_block) == 1, f"Anchor block matched multiple times in {p} [{label}]"
    content = content.replace(old_block, new_block, 1)
    p.write_text(content, encoding="utf-8")
    print(f"[OK] Patched {p} -> {label}")

# ==============================================================================
# 1. wlroots_engine/include/CompositorIpcProtocol.h
# ==============================================================================
replace_exact(
    "wlroots_engine/include/CompositorIpcProtocol.h",
    """enum class ProfileNodeKind : uint32_t {
    Tap = 1,
    BurstTap = 2,
    AimLock = 3,
    FreeLook = 4,
    Swipe = 5,
    SmartCast = 6,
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
    uint8_t reserved[3];
    int32_t tweak;
    uint32_t suspendScanCode;
    int32_t suspendMouseButton;
    int32_t aimProfile;
    uint32_t pathPointCount;
    char id[64];
};""",
    """enum class ProfileNodeKind : uint32_t {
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
};""",
    "Macro IPC structures"
)

# ==============================================================================
# 2. wlroots_engine/include/InputMapper.h
# ==============================================================================
replace_exact(
    "wlroots_engine/include/InputMapper.h",
    """struct SmartCastConfig {
    std::string id;
    uint32_t scanCode = 0;
    int mouseButton = 0;
    float centerX = 0.75f;
    float centerY = 0.75f;
    float castRadius = 160.0f;
    float sensitivity = 1.5f;
};""",
    """struct SmartCastConfig {
    std::string id;
    uint32_t scanCode = 0;
    int mouseButton = 0;
    float centerX = 0.75f;
    float centerY = 0.75f;
    float castRadius = 160.0f;
    float sensitivity = 1.5f;
};

enum class MacroActionKind {
    Tap = 1,
    Swipe = 2,
};

struct MacroActionConfig {
    MacroActionKind kind = MacroActionKind::Tap;
    float relX = 0.5f;
    float relY = 0.5f;
    float endRelX = 0.5f;
    float endRelY = 0.3f;
    int durationMs = 60;
};

struct MacroStepConfig {
    int delayMs = 0;
    std::vector<MacroActionConfig> actions;
};

struct MacroNodeConfig {
    std::string id;
    uint32_t scanCode = 0;
    int mouseButton = 0;
    bool stopPressOnRelease = true;
    bool repeatWhileHeld = false;
    std::vector<MacroStepConfig> pressSteps;
    std::vector<MacroStepConfig> releaseSteps;
};""",
    "MacroNodeConfig structs"
)

replace_exact(
    "wlroots_engine/include/InputMapper.h",
    """    void clearExtraNodes() {
        m_burstNodes.clear();
        m_freeLookNodes.clear();
        m_swipeNodes.clear();
        m_smartCastNodes.clear();
    }
    void addBurstNode(const BurstTapConfig &b) { m_burstNodes.push_back(b); }
    void addFreeLookNode(const FreeLookConfig &fl) { m_freeLookNodes.push_back(fl); }
    void addSwipeNode(const SwipeConfig &sw) { m_swipeNodes.push_back(sw); }
    void addSmartCastNode(const SmartCastConfig &sc) { m_smartCastNodes.push_back(sc); }""",
    """    void clearExtraNodes() {
        m_burstNodes.clear();
        m_freeLookNodes.clear();
        m_swipeNodes.clear();
        m_smartCastNodes.clear();
        m_macroNodes.clear();
    }
    void addBurstNode(const BurstTapConfig &b) { m_burstNodes.push_back(b); }
    void addFreeLookNode(const FreeLookConfig &fl) { m_freeLookNodes.push_back(fl); }
    void addSwipeNode(const SwipeConfig &sw) { m_swipeNodes.push_back(sw); }
    void addSmartCastNode(const SmartCastConfig &sc) { m_smartCastNodes.push_back(sc); }
    void addMacroNode(const MacroNodeConfig &m) { m_macroNodes.push_back(m); }""",
    "addMacroNode method"
)

replace_exact(
    "wlroots_engine/include/InputMapper.h",
    """    std::vector<SwipeConfig> m_swipeNodes;
    std::vector<SmartCastConfig> m_smartCastNodes;""",
    """    std::vector<SwipeConfig> m_swipeNodes;
    std::vector<SmartCastConfig> m_smartCastNodes;
    std::vector<MacroNodeConfig> m_macroNodes;""",
    "m_macroNodes member"
)

replace_exact(
    "wlroots_engine/include/InputMapper.h",
    """    bool m_smartCasting = false;
    std::vector<ActiveSmartCast> m_activeSmartCasts;
};""",
    """    bool m_smartCasting = false;
    std::vector<ActiveSmartCast> m_activeSmartCasts;

    struct ActiveMacroAction {
        MacroActionConfig cfg;
        int32_t slot = -1;
        bool finished = false;
    };

    struct ActiveMacroRun {
        std::string nodeId;
        uint32_t triggerKey = 0; // scanCode or (0x10000 + mouseButton)
        bool isReleasePhase = false;
        bool repeatWhileHeld = false;
        std::vector<MacroStepConfig> steps;
        size_t stepIndex = 0;
        bool waitingDelay = true;
        uint32_t phaseStartMs = 0;
        std::vector<ActiveMacroAction> runningActions;
    };
    std::vector<ActiveMacroRun> m_activeMacros;

    void startMacroSequence(const MacroNodeConfig &cfg, uint32_t triggerKey, bool isReleasePhase, struct wlr_surface *surface);
    void cancelMacroPressSequences(const std::string &nodeId, uint32_t now);
};""",
    "ActiveMacroRun state"
)

# ==============================================================================
# 3. wlroots_engine/src/InputMapper.cpp
# ==============================================================================
replace_exact(
    "wlroots_engine/src/InputMapper.cpp",
    """        if (progress >= 1.0f) {
            wlr_bridge_seat_touch_notify_up(m_seat, now + 1, it->slot);
            wlr_bridge_seat_touch_notify_frame(m_seat);
            releaseSlot(it->slot);
            it = m_activeSwipes.erase(it);
        } else {
            ++it;
        }
    }
}""",
    """        if (progress >= 1.0f) {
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
}""",
    "Parallel step macro tick & helpers"
)

replace_exact(
    "wlroots_engine/src/InputMapper.cpp",
    """    // 5. Tap (trigger all Tap buttons bound to this key simultaneously)""",
    """    // 4.5 Macro On-Press
    for (const auto &mc : m_macroNodes) {
        if (mc.scanCode == scanCode) {
            cancelMacroPressSequences(mc.id, now);
            startMacroSequence(mc, scanCode, false, surface);
            handled = true;
        }
    }

    // 5. Tap (trigger all Tap buttons bound to this key simultaneously)""",
    "Macro scanCodeDown trigger"
)

replace_exact(
    "wlroots_engine/src/InputMapper.cpp",
    """    // Tap release (release all Tap buttons bound to this key)""",
    """    // Macro On-Release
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

    // Tap release (release all Tap buttons bound to this key)""",
    "Macro scanCodeUp trigger"
)

replace_exact(
    "wlroots_engine/src/InputMapper.cpp",
    """    if (m_mouseBtnToSlots.find(button) == m_mouseBtnToSlots.end()) {""",
    """    for (const auto &mc : m_macroNodes) {
        if (mc.mouseButton == button) {
            cancelMacroPressSequences(mc.id, now);
            startMacroSequence(mc, pseudoKey, false, surface);
            handled = true;
        }
    }

    if (m_mouseBtnToSlots.find(button) == m_mouseBtnToSlots.end()) {""",
    "Macro mouseDown trigger"
)

replace_exact(
    "wlroots_engine/src/InputMapper.cpp",
    """    auto it = m_mouseBtnToSlots.find(button);""",
    """    for (const auto &mc : m_macroNodes) {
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

    auto it = m_mouseBtnToSlots.find(button);""",
    "Macro mouseUp trigger"
)
# ==============================================================================
# 4. wlroots_engine/src/compositor_daemon.cpp
# ==============================================================================
replace_exact(
    "wlroots_engine/src/compositor_daemon.cpp",
    """                case ProfileNodeKind::SmartCast: {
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
            }
            offset += pathBytes;""",
    """                case ProfileNodeKind::SmartCast: {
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
            offset += pathBytes;""",
    "Deserialize Macro steps in compositor_daemon"
)

# ==============================================================================
# 5. LinStack/src/InputTranslator.h
# ==============================================================================
replace_exact(
    "LinStack/src/InputTranslator.h",
    """    // For Macro (ScriptEngine sequence)
    QString macroScript;

    int touchSlot = -1;
};""",
    """    // Visual Parallel Step Macro (On Press & On Release)
    struct MacroActionItem {
        enum class Kind { Tap = 1, Swipe = 2 };
        Kind kind = Kind::Tap;
        qreal relX = 0.5;
        qreal relY = 0.5;
        qreal endRelX = 0.5;
        qreal endRelY = 0.35;
        int durationMs = 60;
    };

    struct MacroStepItem {
        int delayMs = 0;
        QVector<MacroActionItem> actions;
    };

    bool stopPressOnRelease = true;
    bool repeatWhileHeld = false;
    QVector<MacroStepItem> pressSteps;
    QVector<MacroStepItem> releaseSteps;
    QString macroScript;

    int touchSlot = -1;
};""",
    "MacroStepItem & MacroActionItem in KeyBindingNode"
)

# ==============================================================================
# 6. LinStack/src/AndroidCanvas.cpp (Serialize Macro steps to compositor IPC)
# ==============================================================================
replace_exact(
    "LinStack/src/AndroidCanvas.cpp",
    """        else if (node.type == KeyNodeType::Swipe) sn.kind = static_cast<uint32_t>(linstack::ipc::ProfileNodeKind::Swipe);
        else if (node.type == KeyNodeType::SmartCast) sn.kind = static_cast<uint32_t>(linstack::ipc::ProfileNodeKind::SmartCast);
        else continue;""",
    """        else if (node.type == KeyNodeType::Swipe) sn.kind = static_cast<uint32_t>(linstack::ipc::ProfileNodeKind::Swipe);
        else if (node.type == KeyNodeType::SmartCast) sn.kind = static_cast<uint32_t>(linstack::ipc::ProfileNodeKind::SmartCast);
        else if (node.type == KeyNodeType::Macro) sn.kind = static_cast<uint32_t>(linstack::ipc::ProfileNodeKind::Macro);
        else continue;""",
    "Macro ProfileNodeKind in AndroidCanvas"
)

replace_exact(
    "LinStack/src/AndroidCanvas.cpp",
    """        sn.pathPointCount = (node.type == KeyNodeType::Swipe)
                                ? static_cast<uint32_t>(qMin<qsizetype>(node.pathPoints.size(), 4096))
                                : 0u;

        const QByteArray idUtf8 = node.id.toUtf8();
        const size_t copyLen = qMin<size_t>(idUtf8.size(), sizeof(sn.id) - 1);
        if (copyLen > 0) {
            std::memcpy(sn.id, idUtf8.constData(), copyLen);
        }

        const size_t oldSize = buf.size();
        const size_t pathBytes = static_cast<size_t>(sn.pathPointCount) * 2u * sizeof(float);
        buf.resize(oldSize + sizeof(sn) + pathBytes);
        std::memcpy(buf.data() + oldSize, &sn, sizeof(sn));

        for (uint32_t p = 0; p < sn.pathPointCount; ++p) {
            float coords[2] = {
                static_cast<float>(node.pathPoints[p].x()),
                static_cast<float>(node.pathPoints[p].y())
            };
            std::memcpy(buf.data() + oldSize + sizeof(sn) + p * sizeof(coords), coords, sizeof(coords));
        }
        serializedCount++;""",
    """        sn.stopPressOnRelease = node.stopPressOnRelease ? 1 : 0;
        sn.repeatWhileHeld = node.repeatWhileHeld ? 1 : 0;
        sn.pathPointCount = (node.type == KeyNodeType::Swipe)
                                ? static_cast<uint32_t>(qMin<qsizetype>(node.pathPoints.size(), 4096))
                                : 0u;
        sn.pressStepCount = (node.type == KeyNodeType::Macro)
                                ? static_cast<uint32_t>(node.pressSteps.size())
                                : 0u;
        sn.releaseStepCount = (node.type == KeyNodeType::Macro)
                                  ? static_cast<uint32_t>(node.releaseSteps.size())
                                  : 0u;

        const QByteArray idUtf8 = node.id.toUtf8();
        const size_t copyLen = qMin<size_t>(idUtf8.size(), sizeof(sn.id) - 1);
        if (copyLen > 0) {
            std::memcpy(sn.id, idUtf8.constData(), copyLen);
        }

        const size_t oldSize = buf.size();
        const size_t pathBytes = static_cast<size_t>(sn.pathPointCount) * 2u * sizeof(float);
        buf.resize(oldSize + sizeof(sn) + pathBytes);
        std::memcpy(buf.data() + oldSize, &sn, sizeof(sn));

        for (uint32_t p = 0; p < sn.pathPointCount; ++p) {
            float coords[2] = {
                static_cast<float>(node.pathPoints[p].x()),
                static_cast<float>(node.pathPoints[p].y())
            };
            std::memcpy(buf.data() + oldSize + sizeof(sn) + p * sizeof(coords), coords, sizeof(coords));
        }

        if (node.type == KeyNodeType::Macro) {
            auto appendSteps = [&](const QVector<KeyBindingNode::MacroStepItem> &steps) {
                for (const auto &st : steps) {
                    linstack::ipc::SerializedMacroStep sms{};
                    sms.delayMs = st.delayMs;
                    sms.actionCount = static_cast<uint32_t>(st.actions.size());
                    size_t sOff = buf.size();
                    buf.resize(sOff + sizeof(sms));
                    std::memcpy(buf.data() + sOff, &sms, sizeof(sms));

                    for (const auto &act : st.actions) {
                        linstack::ipc::SerializedMacroAction sma{};
                        sma.kind = (act.kind == KeyBindingNode::MacroActionItem::Kind::Swipe)
                                       ? static_cast<uint32_t>(linstack::ipc::SerializedMacroActionKind::Swipe)
                                       : static_cast<uint32_t>(linstack::ipc::SerializedMacroActionKind::Tap);
                        sma.relX = static_cast<float>(act.relX);
                        sma.relY = static_cast<float>(act.relY);
                        sma.endRelX = static_cast<float>(act.endRelX);
                        sma.endRelY = static_cast<float>(act.endRelY);
                        sma.durationMs = act.durationMs;
                        size_t aOff = buf.size();
                        buf.resize(aOff + sizeof(sma));
                        std::memcpy(buf.data() + aOff, &sma, sizeof(sma));
                    }
                }
            };
            appendSteps(node.pressSteps);
            appendSteps(node.releaseSteps);
        }
        serializedCount++;""",
    "Serialize Macro press/release steps in AndroidCanvas"
)

# ==============================================================================
# 7. LinStack/src/KeymapperOverlay.h
# ==============================================================================
replace_exact(
    "LinStack/src/KeymapperOverlay.h",
    """    // Drag-and-drop state in Edit mode
    int     m_selectedNodeIndex  = -1;
    bool    m_isDraggingNode     = false;
    bool    m_isDraggingSwipeEnd = false;
    bool    m_isDraggingFireBtn  = false;
    bool    m_isResizingDpad     = false;
    QPointF m_dragOffset;""",
    """    // Drag-and-drop state in Edit mode
    int     m_selectedNodeIndex  = -1;
    bool    m_isDraggingNode     = false;
    bool    m_isDraggingSwipeEnd = false;
    bool    m_isDraggingFireBtn  = false;
    bool    m_isResizingDpad     = false;
    bool    m_isDraggingMacroAction    = false;
    bool    m_isDraggingMacroSwipeEnd  = false;
    bool    m_dragMacroIsRelease       = false;
    int     m_dragMacroStepIdx         = -1;
    int     m_dragMacroActIdx          = -1;
    int     m_macroActiveTab           = 0; // 0: On Press, 1: On Release
    QPointF m_dragOffset;""",
    "Macro drag state in KeymapperOverlay.h"
)

# ==============================================================================
# 8. LinStack/src/KeymapperOverlay.cpp
# ==============================================================================
replace_exact(
    "LinStack/src/KeymapperOverlay.cpp",
    """#include <QMessageBox>
#include <QPlainTextEdit>
#include <QSettings>""",
    """#include <QMessageBox>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QSettings>""",
    "Include QScrollArea in KeymapperOverlay.cpp"
)

replace_exact(
    "LinStack/src/KeymapperOverlay.cpp",
    """        KeyBindingNode macro;
        macro.id              = QString("macro_%1").arg(m_nodes.size() + 1);
        macro.type            = KeyNodeType::Macro;
        macro.label           = "M";
        macro.action          = "Macro";
        macro.primaryKey      = Qt::Key_M;
        macro.primaryScanCode = 58;
        macro.relX            = 0.70;
        macro.relY            = 0.60;
        macro.radius          = 24.0;
        macro.macroScript     = QString("tap 540 960\\nwait 150\\ntap 540 960");
        addNode(macro);""",
    """        KeyBindingNode macro;
        macro.id                 = QString("macro_%1").arg(m_nodes.size() + 1);
        macro.type               = KeyNodeType::Macro;
        macro.label              = "M";
        macro.action             = "Macro";
        macro.primaryKey         = Qt::Key_M;
        macro.primaryScanCode    = 58;
        macro.relX               = 0.50;
        macro.relY               = 0.50;
        macro.radius             = 24.0;
        macro.stopPressOnRelease = true;
        macro.repeatWhileHeld    = false;
        KeyBindingNode::MacroStepItem st1;
        st1.delayMs = 0;
        KeyBindingNode::MacroActionItem act1;
        act1.kind = KeyBindingNode::MacroActionItem::Kind::Tap;
        act1.relX = 0.58;
        act1.relY = 0.55;
        act1.durationMs = 50;
        st1.actions.append(act1);
        macro.pressSteps.append(st1);
        addNode(macro);""",
    "Default Macro node initialization"
)

replace_exact(
    "LinStack/src/KeymapperOverlay.cpp",
    """    } else if (node.type == KeyNodeType::Macro) {
        m_settingsTitle->setText("⏺ Macro Script Settings");

        auto *lblHelp = new QLabel("Macro commands: tap X Y, swipe X1 Y1 X2 Y2 Dur, wait Ms, loop N ... loopEnd", m_nodeSettingsPanel);
        lblHelp->setStyleSheet("color: #9CA3AF; font-size: 9px;");
        lblHelp->setWordWrap(true);
        m_settingsBody->addWidget(lblHelp);
        auto *scriptEdit = new QPlainTextEdit(m_nodeSettingsPanel);
        scriptEdit->setFixedHeight(120);
        scriptEdit->setStyleSheet(
            "QPlainTextEdit {"
            "  background-color: #0D121D;"
            "  color: #00FF66;"
            "  font-family: monospace;"
            "  font-size: 11px;"
            "  border: 1px solid #1F2937;"
            "  border-radius: 4px;"
            "  padding: 4px;"
            "}"
            "QPlainTextEdit:focus { border: 1px solid #10B981; }"
        );
        scriptEdit->setPlainText(node.macroScript);
        connect(scriptEdit, &QPlainTextEdit::textChanged, this, [this, scriptEdit]() {
            if (m_selectedNodeIndex >= 0 && m_selectedNodeIndex < m_nodes.size()) {
                m_nodes[m_selectedNodeIndex].macroScript = scriptEdit->toPlainText();
                syncTranslatorNodes();
            }
        });
        m_settingsBody->addWidget(scriptEdit);

        auto *btnTemplate = new QPushButton("Insert Default Template", m_nodeSettingsPanel);
        btnTemplate->setStyleSheet(
            "QPushButton {"
            "  background: #161F30;"
            "  color: #10B981;"
            "  border: 1px solid #10B981;"
            "  border-radius: 4px;"
            "  padding: 4px;"
            "  font-size: 10px;"
            "  font-weight: 600;"
            "}"
            "QPushButton:hover { background: rgba(16, 185, 129, 0.2); }"
        );
        connect(btnTemplate, &QPushButton::clicked, this, [this, scriptEdit]() {
            QString tpl = "tap 540 960\\nwait 200\\nswipe 200 800 200 400 300\\nloop 2\\n  tap 540 960\\n  wait 100\\nloopEnd";
            scriptEdit->setPlainText(tpl);
        });
        m_settingsBody->addWidget(btnTemplate);
    }

    m_nodeSettingsPanel->setMinimumSize(0, 0);
    m_nodeSettingsPanel->setMaximumSize(16777215, 16777215);
    m_settingsBody->invalidate();
    m_settingsBody->activate();
    if (m_nodeSettingsPanel->layout()) {
        m_nodeSettingsPanel->layout()->invalidate();
        m_nodeSettingsPanel->layout()->activate();
    }
    int minH = (node.type == KeyNodeType::AimShoot) ? 220 : 155;
    int targetH = qMax(minH, m_nodeSettingsPanel->sizeHint().height() + 16);
    m_nodeSettingsPanel->setFixedSize(295, targetH);""",
    """    } else if (node.type == KeyNodeType::Macro) {
        m_settingsTitle->setText("⏺ Visual Parallel Macro");

        // Section Switcher: On Press vs On Release
        auto *tabRow = new QHBoxLayout();
        tabRow->setSpacing(6);
        auto *btnPressTab = new QPushButton(QString("▼ On Press (%1)").arg(node.pressSteps.size()), m_nodeSettingsPanel);
        auto *btnReleaseTab = new QPushButton(QString("▲ On Release (%1)").arg(node.releaseSteps.size()), m_nodeSettingsPanel);

        const QString activeTabSS = "QPushButton { background: #10B981; color: #0B0F19; border: 1px solid #00FF66; border-radius: 6px; padding: 5px; font-size: 10px; font-weight: 800; }";
        const QString inactiveTabSS = "QPushButton { background: #161F30; color: #9CA3AF; border: 1px solid #1F2937; border-radius: 6px; padding: 5px; font-size: 10px; font-weight: 700; } QPushButton:hover { color: #F9FAFB; border-color: #10B981; }";

        btnPressTab->setStyleSheet(m_macroActiveTab == 0 ? activeTabSS : inactiveTabSS);
        btnReleaseTab->setStyleSheet(m_macroActiveTab == 1 ? activeTabSS : inactiveTabSS);

        connect(btnPressTab, &QPushButton::clicked, this, [this]() {
            m_macroActiveTab = 0;
            updateNodeSettingsPanel();
            update();
        });
        connect(btnReleaseTab, &QPushButton::clicked, this, [this]() {
            m_macroActiveTab = 1;
            updateNodeSettingsPanel();
            update();
        });
        tabRow->addWidget(btnPressTab);
        tabRow->addWidget(btnReleaseTab);
        m_settingsBody->addLayout(tabRow);

        const bool isRelease = (m_macroActiveTab == 1);

        if (!isRelease) {
            auto *chkRepeat = new QCheckBox("Loop continuously while held", m_nodeSettingsPanel);
            chkRepeat->setChecked(node.repeatWhileHeld);
            connect(chkRepeat, &QCheckBox::toggled, this, [this](bool checked) {
                if (m_selectedNodeIndex >= 0 && m_selectedNodeIndex < m_nodes.size()) {
                    m_nodes[m_selectedNodeIndex].repeatWhileHeld = checked;
                    syncTranslatorNodes();
                }
            });
            m_settingsBody->addWidget(chkRepeat);
        } else {
            auto *chkStopPress = new QCheckBox("Stop On-Press macro immediately on release", m_nodeSettingsPanel);
            chkStopPress->setChecked(node.stopPressOnRelease);
            chkStopPress->setStyleSheet("QCheckBox { color: #FBBF24; font-size: 10px; font-weight: 700; }");
            connect(chkStopPress, &QCheckBox::toggled, this, [this](bool checked) {
                if (m_selectedNodeIndex >= 0 && m_selectedNodeIndex < m_nodes.size()) {
                    m_nodes[m_selectedNodeIndex].stopPressOnRelease = checked;
                    syncTranslatorNodes();
                }
            });
            m_settingsBody->addWidget(chkStopPress);
        }

        // Add Step Button
        auto *btnAddStep = new QPushButton(isRelease ? "+ Add Release Step" : "+ Add Press Step", m_nodeSettingsPanel);
        btnAddStep->setStyleSheet(
            "QPushButton { background: rgba(16, 185, 129, 0.2); color: #00FF66; border: 1px solid #00FF66; "
            "border-radius: 6px; padding: 5px; font-size: 10px; font-weight: 800; }"
            "QPushButton:hover { background: #10B981; color: #0B0F19; }"
        );
        connect(btnAddStep, &QPushButton::clicked, this, [this, isRelease]() {
            if (m_selectedNodeIndex < 0 || m_selectedNodeIndex >= m_nodes.size()) return;
            auto &n = m_nodes[m_selectedNodeIndex];
            auto &steps = isRelease ? n.releaseSteps : n.pressSteps;
            KeyBindingNode::MacroStepItem st;
            st.delayMs = steps.isEmpty() ? 0 : 120;
            KeyBindingNode::MacroActionItem act;
            act.kind = KeyBindingNode::MacroActionItem::Kind::Tap;
            act.relX = qBound(0.15, n.relX + 0.08 + (steps.size() * 0.03), 0.85);
            act.relY = qBound(0.15, n.relY + 0.06, 0.85);
            act.durationMs = 50;
            st.actions.append(act);
            steps.append(st);
            syncTranslatorNodes();
            updateNodeSettingsPanel();
            update();
        });
        m_settingsBody->addWidget(btnAddStep);

        // Scrollable Steps List
        auto *scroll = new QScrollArea(m_nodeSettingsPanel);
        scroll->setWidgetResizable(true);
        scroll->setFixedHeight(225);
        scroll->setStyleSheet("QScrollArea { background: transparent; border: none; }");

        auto *stepsContainer = new QWidget();
        stepsContainer->setStyleSheet("background: transparent; border: none;");
        auto *stepsLay = new QVBoxLayout(stepsContainer);
        stepsLay->setContentsMargins(0, 2, 4, 2);
        stepsLay->setSpacing(6);

        auto &stepsList = isRelease ? node.releaseSteps : node.pressSteps;
        if (stepsList.isEmpty()) {
            auto *emptyLbl = new QLabel("No steps yet. Click '+ Add Step' above.", stepsContainer);
            emptyLbl->setStyleSheet("color: #6B7280; font-size: 10px; padding: 12px;");
            emptyLbl->setAlignment(Qt::AlignCenter);
            stepsLay->addWidget(emptyLbl);
        }

        for (int sIdx = 0; sIdx < stepsList.size(); ++sIdx) {
            auto &st = stepsList[sIdx];
            auto *card = new QFrame(stepsContainer);
            card->setStyleSheet(
                QString("QFrame { background: #161F30; border: 1px solid %1; border-radius: 6px; padding: 4px; }")
                    .arg(isRelease ? "#F59E0B" : "#10B981")
            );
            auto *cardLay = new QVBoxLayout(card);
            cardLay->setContentsMargins(6, 4, 6, 4);
            cardLay->setSpacing(4);

            // Step Header: Step # + Delay ms + Delete Step
            auto *hdr = new QHBoxLayout();
            hdr->setSpacing(4);
            auto *lblStep = new QLabel(QString("Step %1").arg(sIdx + 1), card);
            lblStep->setStyleSheet(QString("color: %1; font-weight: 800; font-size: 10px; border: none;").arg(isRelease ? "#FBBF24" : "#00FF66"));
            hdr->addWidget(lblStep);

            auto *lblDelay = new QLabel("Delay:", card);
            lblDelay->setStyleSheet("color: #9CA3AF; font-size: 9px; border: none;");
            hdr->addWidget(lblDelay);

            auto *spinDelay = new QSpinBox(card);
            spinDelay->setRange(0, 10000);
            spinDelay->setSingleStep(10);
            spinDelay->setSuffix(" ms");
            spinDelay->setValue(st.delayMs);
            spinDelay->setFixedWidth(74);
            connect(spinDelay, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, isRelease, sIdx](int val) {
                if (m_selectedNodeIndex >= 0 && m_selectedNodeIndex < m_nodes.size()) {
                    auto &sList = isRelease ? m_nodes[m_selectedNodeIndex].releaseSteps : m_nodes[m_selectedNodeIndex].pressSteps;
                    if (sIdx >= 0 && sIdx < sList.size()) {
                        sList[sIdx].delayMs = val;
                        syncTranslatorNodes();
                    }
                }
            });
            hdr->addWidget(spinDelay);
            hdr->addStretch(1);

            auto *btnDelStep = new QPushButton("✕", card);
            btnDelStep->setFixedSize(18, 18);
            btnDelStep->setStyleSheet("QPushButton { background: transparent; color: #EF4444; border: none; font-weight: 800; } QPushButton:hover { background: rgba(239,68,68,0.2); border-radius: 3px; }");
            connect(btnDelStep, &QPushButton::clicked, this, [this, isRelease, sIdx]() {
                if (m_selectedNodeIndex >= 0 && m_selectedNodeIndex < m_nodes.size()) {
                    auto &sList = isRelease ? m_nodes[m_selectedNodeIndex].releaseSteps : m_nodes[m_selectedNodeIndex].pressSteps;
                    if (sIdx >= 0 && sIdx < sList.size()) {
                        sList.removeAt(sIdx);
                        syncTranslatorNodes();
                        updateNodeSettingsPanel();
                        update();
                    }
                }
            });
            hdr->addWidget(btnDelStep);
            cardLay->addLayout(hdr);

            // Parallel Actions inside this Step
            for (int aIdx = 0; aIdx < st.actions.size(); ++aIdx) {
                const auto &act = st.actions[aIdx];
                auto *actRow = new QHBoxLayout();
                actRow->setSpacing(4);
                bool isSw = (act.kind == KeyBindingNode::MacroActionItem::Kind::Swipe);
                QString tag = QString("%1%2-%3 %4")
                                  .arg(isRelease ? "R" : "P")
                                  .arg(sIdx + 1)
                                  .arg(aIdx + 1)
                                  .arg(isSw ? "💨 Swipe" : "👆 Tap");
                auto *lblAct = new QLabel(tag, card);
                lblAct->setStyleSheet("color: #E5E7EB; font-size: 9px; font-weight: 700; border: none;");
                actRow->addWidget(lblAct);

                auto *spinDur = new QSpinBox(card);
                spinDur->setRange(20, 5000);
                spinDur->setSingleStep(10);
                spinDur->setSuffix("ms");
                spinDur->setValue(act.durationMs);
                spinDur->setFixedWidth(68);
                spinDur->setToolTip(isSw ? "Swipe duration (ms)" : "Tap hold duration (ms)");
                connect(spinDur, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, isRelease, sIdx, aIdx](int val) {
                    if (m_selectedNodeIndex >= 0 && m_selectedNodeIndex < m_nodes.size()) {
                        auto &sList = isRelease ? m_nodes[m_selectedNodeIndex].releaseSteps : m_nodes[m_selectedNodeIndex].pressSteps;
                        if (sIdx >= 0 && sIdx < sList.size() && aIdx >= 0 && aIdx < sList[sIdx].actions.size()) {
                            sList[sIdx].actions[aIdx].durationMs = val;
                            syncTranslatorNodes();
                        }
                    }
                });
                actRow->addWidget(spinDur);
                actRow->addStretch(1);

                auto *btnDelAct = new QPushButton("−", card);
                btnDelAct->setFixedSize(16, 16);
                btnDelAct->setStyleSheet("QPushButton { background: #1F2937; color: #FCA5A5; border: none; border-radius: 3px; font-weight: 800; } QPushButton:hover { background: #EF4444; color: #FFF; }");
                connect(btnDelAct, &QPushButton::clicked, this, [this, isRelease, sIdx, aIdx]() {
                    if (m_selectedNodeIndex >= 0 && m_selectedNodeIndex < m_nodes.size()) {
                        auto &sList = isRelease ? m_nodes[m_selectedNodeIndex].releaseSteps : m_nodes[m_selectedNodeIndex].pressSteps;
                        if (sIdx >= 0 && sIdx < sList.size() && aIdx >= 0 && aIdx < sList[sIdx].actions.size()) {
                            sList[sIdx].actions.removeAt(aIdx);
                            syncTranslatorNodes();
                            updateNodeSettingsPanel();
                            update();
                        }
                    }
                });
                actRow->addWidget(btnDelAct);
                cardLay->addLayout(actRow);
            }

            // Add Parallel Tap / Swipe buttons inside this step
            auto *addActRow = new QHBoxLayout();
            addActRow->setSpacing(4);
            auto *btnStepTap = new QPushButton("+ Tap", card);
            btnStepTap->setStyleSheet("QPushButton { background: #0D121D; color: #34D399; border: 1px solid #10B981; border-radius: 4px; padding: 2px 6px; font-size: 9px; font-weight: 700; } QPushButton:hover { background: #10B981; color: #0B0F19; }");
            connect(btnStepTap, &QPushButton::clicked, this, [this, isRelease, sIdx]() {
                if (m_selectedNodeIndex < 0 || m_selectedNodeIndex >= m_nodes.size()) return;
                auto &n = m_nodes[m_selectedNodeIndex];
                auto &sList = isRelease ? n.releaseSteps : n.pressSteps;
                if (sIdx < 0 || sIdx >= sList.size()) return;
                KeyBindingNode::MacroActionItem act;
                act.kind = KeyBindingNode::MacroActionItem::Kind::Tap;
                act.relX = qBound(0.15, n.relX + 0.06 + (sList[sIdx].actions.size() * 0.04), 0.85);
                act.relY = qBound(0.15, n.relY + 0.05, 0.85);
                act.durationMs = 50;
                sList[sIdx].actions.append(act);
                syncTranslatorNodes();
                updateNodeSettingsPanel();
                update();
            });
            auto *btnStepSwipe = new QPushButton("+ Swipe", card);
            btnStepSwipe->setStyleSheet("QPushButton { background: #0D121D; color: #FBBF24; border: 1px solid #F59E0B; border-radius: 4px; padding: 2px 6px; font-size: 9px; font-weight: 700; } QPushButton:hover { background: #F59E0B; color: #0B0F19; }");
            connect(btnStepSwipe, &QPushButton::clicked, this, [this, isRelease, sIdx]() {
                if (m_selectedNodeIndex < 0 || m_selectedNodeIndex >= m_nodes.size()) return;
                auto &n = m_nodes[m_selectedNodeIndex];
                auto &sList = isRelease ? n.releaseSteps : n.pressSteps;
                if (sIdx < 0 || sIdx >= sList.size()) return;
                KeyBindingNode::MacroActionItem act;
                act.kind = KeyBindingNode::MacroActionItem::Kind::Swipe;
                act.relX = qBound(0.15, n.relX + 0.06, 0.80);
                act.relY = qBound(0.25, n.relY + 0.08, 0.85);
                act.endRelX = act.relX;
                act.endRelY = qBound(0.10, act.relY - 0.18, 0.80);
                act.durationMs = 150;
                sList[sIdx].actions.append(act);
                syncTranslatorNodes();
                updateNodeSettingsPanel();
                update();
            });

            addActRow->addWidget(btnStepTap);
            addActRow->addWidget(btnStepSwipe);
            addActRow->addStretch(1);
            cardLay->addLayout(addActRow);

            stepsLay->addWidget(card);
        }

        stepsLay->addStretch(1);
        scroll->setWidget(stepsContainer);
        m_settingsBody->addWidget(scroll);
    }

    m_nodeSettingsPanel->setMinimumSize(0, 0);
    m_nodeSettingsPanel->setMaximumSize(16777215, 16777215);
    m_settingsBody->invalidate();
    m_settingsBody->activate();
    if (m_nodeSettingsPanel->layout()) {
        m_nodeSettingsPanel->layout()->invalidate();
        m_nodeSettingsPanel->layout()->activate();
    }
    int minH = (node.type == KeyNodeType::Macro) ? 385 : ((node.type == KeyNodeType::AimShoot) ? 220 : 155);
    int targetH = qMax(minH, m_nodeSettingsPanel->sizeHint().height() + 16);
    m_nodeSettingsPanel->setFixedSize(315, targetH);""",
    "Visual Parallel Macro UI in updateNodeSettingsPanel"
)

replace_exact(
    "LinStack/src/KeymapperOverlay.cpp",
    """            } else if (node.type == KeyNodeType::SmartCast) {
                SmartCastConfig sc;
                sc.id = node.id.toStdString();
                sc.scanCode = node.primaryScanCode;
                sc.mouseButton = node.primaryMouseButton;
                sc.centerX = static_cast<float>(node.relX);
                sc.centerY = static_cast<float>(node.relY);
                sc.castRadius = static_cast<float>(node.castRadius);
                sc.sensitivity = static_cast<float>(node.sensitivity > 0.01 ? node.sensitivity : 1.5);
                m_inputMapper->addSmartCastNode(sc);
            }""",
    """            } else if (node.type == KeyNodeType::SmartCast) {
                SmartCastConfig sc;
                sc.id = node.id.toStdString();
                sc.scanCode = node.primaryScanCode;
                sc.mouseButton = node.primaryMouseButton;
                sc.centerX = static_cast<float>(node.relX);
                sc.centerY = static_cast<float>(node.relY);
                sc.castRadius = static_cast<float>(node.castRadius);
                sc.sensitivity = static_cast<float>(node.sensitivity > 0.01 ? node.sensitivity : 1.5);
                m_inputMapper->addSmartCastNode(sc);
            } else if (node.type == KeyNodeType::Macro) {
                MacroNodeConfig mc;
                mc.id = node.id.toStdString();
                mc.scanCode = node.primaryScanCode;
                mc.mouseButton = node.primaryMouseButton;
                mc.stopPressOnRelease = node.stopPressOnRelease;
                mc.repeatWhileHeld = node.repeatWhileHeld;
                auto convertSteps = [](const QVector<KeyBindingNode::MacroStepItem> &src, std::vector<MacroStepConfig> &dst) {
                    for (const auto &st : src) {
                        MacroStepConfig msc;
                        msc.delayMs = st.delayMs;
                        for (const auto &act : st.actions) {
                            MacroActionConfig mac;
                            mac.kind = (act.kind == KeyBindingNode::MacroActionItem::Kind::Swipe)
                                           ? MacroActionKind::Swipe
                                           : MacroActionKind::Tap;
                            mac.relX = static_cast<float>(act.relX);
                            mac.relY = static_cast<float>(act.relY);
                            mac.endRelX = static_cast<float>(act.endRelX);
                            mac.endRelY = static_cast<float>(act.endRelY);
                            mac.durationMs = act.durationMs;
                            msc.actions.push_back(mac);
                        }
                        dst.push_back(std::move(msc));
                    }
                };
                convertSteps(node.pressSteps, mc.pressSteps);
                convertSteps(node.releaseSteps, mc.releaseSteps);
                m_inputMapper->addMacroNode(mc);
            }""",
    "Sync MacroNodeConfig in syncTranslatorNodes"
)

replace_exact(
    "LinStack/src/KeymapperOverlay.cpp",
    """            case KeyNodeType::Macro:
                c["type"]         = "macro";
                c["macro_script"] = node.macroScript;
                break;""",
    """            case KeyNodeType::Macro: {
                c["type"]                  = "macro";
                c["macro_script"]          = node.macroScript;
                c["stop_press_on_release"] = node.stopPressOnRelease;
                c["repeat_while_held"]     = node.repeatWhileHeld;
                auto serializeSteps = [](const QVector<KeyBindingNode::MacroStepItem> &steps) -> QJsonArray {
                    QJsonArray arr;
                    for (const auto &st : steps) {
                        QJsonObject so;
                        so["delay_ms"] = st.delayMs;
                        QJsonArray actArr;
                        for (const auto &act : st.actions) {
                            QJsonObject ao;
                            ao["kind"]        = (act.kind == KeyBindingNode::MacroActionItem::Kind::Swipe) ? "swipe" : "tap";
                            ao["rel_x"]       = act.relX;
                            ao["rel_y"]       = act.relY;
                            ao["end_rel_x"]   = act.endRelX;
                            ao["end_rel_y"]   = act.endRelY;
                            ao["duration_ms"] = act.durationMs;
                            actArr.append(ao);
                        }
                        so["actions"] = actArr;
                        arr.append(so);
                    }
                    return arr;
                };
                c["press_steps"]   = serializeSteps(node.pressSteps);
                c["release_steps"] = serializeSteps(node.releaseSteps);
                break;
            }""",
    "Save Macro steps to profile JSON"
)

replace_exact(
    "LinStack/src/KeymapperOverlay.cpp",
    """        } else if (typeStr == "macro") {
            node.type        = KeyNodeType::Macro;
            node.macroScript = c["macro_script"].toString();
        } else {""",
    """        } else if (typeStr == "macro") {
            node.type               = KeyNodeType::Macro;
            node.macroScript        = c["macro_script"].toString();
            node.stopPressOnRelease = c["stop_press_on_release"].toBool(true);
            node.repeatWhileHeld    = c["repeat_while_held"].toBool(false);
            auto loadSteps = [](const QJsonArray &arr) -> QVector<KeyBindingNode::MacroStepItem> {
                QVector<KeyBindingNode::MacroStepItem> out;
                for (const auto &sv : arr) {
                    QJsonObject so = sv.toObject();
                    KeyBindingNode::MacroStepItem st;
                    st.delayMs = so["delay_ms"].toInt(0);
                    QJsonArray actArr = so["actions"].toArray();
                    for (const auto &av : actArr) {
                        QJsonObject ao = av.toObject();
                        KeyBindingNode::MacroActionItem act;
                        act.kind = (ao["kind"].toString() == "swipe")
                                       ? KeyBindingNode::MacroActionItem::Kind::Swipe
                                       : KeyBindingNode::MacroActionItem::Kind::Tap;
                        act.relX       = ao["rel_x"].toDouble(0.5);
                        act.relY       = ao["rel_y"].toDouble(0.5);
                        act.endRelX    = ao["end_rel_x"].toDouble(0.5);
                        act.endRelY    = ao["end_rel_y"].toDouble(0.35);
                        act.durationMs = ao["duration_ms"].toInt(60);
                        st.actions.append(act);
                    }
                    out.append(st);
                }
                return out;
            };
            if (c.contains("press_steps") && c["press_steps"].isArray()) {
                node.pressSteps = loadSteps(c["press_steps"].toArray());
            }
            if (c.contains("release_steps") && c["release_steps"].isArray()) {
                node.releaseSteps = loadSteps(c["release_steps"].toArray());
            }
        } else {""",
    "Load Macro steps from profile JSON"
)
replace_exact(
    "LinStack/src/KeymapperOverlay.cpp",
    """        if (m_nodes[i].type == KeyNodeType::Swipe) {
            qreal ex = m_nodes[i].endRelX * width();
            qreal ey = m_nodes[i].endRelY * height();
            if ((pos.x() - ex) * (pos.x() - ex) + (pos.y() - ey) * (pos.y() - ey) <= 16.0 * 16.0) {
                return i;
            }
        }""",
    """        if (m_nodes[i].type == KeyNodeType::Swipe) {
            qreal ex = m_nodes[i].endRelX * width();
            qreal ey = m_nodes[i].endRelY * height();
            if ((pos.x() - ex) * (pos.x() - ex) + (pos.y() - ey) * (pos.y() - ey) <= 16.0 * 16.0) {
                return i;
            }
        }

        if (m_nodes[i].type == KeyNodeType::Macro && m_selectedNodeIndex == i) {
            auto hitsMacroList = [&](const QVector<KeyBindingNode::MacroStepItem> &steps) -> bool {
                for (const auto &st : steps) {
                    for (const auto &act : st.actions) {
                        qreal ax = act.relX * width();
                        qreal ay = act.relY * height();
                        if ((pos.x() - ax) * (pos.x() - ax) + (pos.y() - ay) * (pos.y() - ay) <= 18.0 * 18.0) {
                            return true;
                        }
                        if (act.kind == KeyBindingNode::MacroActionItem::Kind::Swipe) {
                            qreal ex = act.endRelX * width();
                            qreal ey = act.endRelY * height();
                            if ((pos.x() - ex) * (pos.x() - ex) + (pos.y() - ey) * (pos.y() - ey) <= 16.0 * 16.0) {
                                return true;
                            }
                        }
                    }
                }
                return false;
            };
            if (hitsMacroList(m_nodes[i].pressSteps) || hitsMacroList(m_nodes[i].releaseSteps)) {
                return i;
            }
        }""",
    "findNodeAt hit test for Macro actions"
)

replace_exact(
    "LinStack/src/KeymapperOverlay.cpp",
    """                m_isDraggingNode = true;
                m_isDraggingSwipeEnd = false;
                m_isDraggingFireBtn = false;
                m_isResizingDpad = false;""",
    """                m_isDraggingNode = true;
                m_isDraggingSwipeEnd = false;
                m_isDraggingFireBtn = false;
                m_isResizingDpad = false;
                m_isDraggingMacroAction = false;
                m_isDraggingMacroSwipeEnd = false;
                m_dragMacroStepIdx = -1;
                m_dragMacroActIdx = -1;

                if (m_nodes[idx].type == KeyNodeType::Macro) {
                    auto checkMacroHit = [&](QVector<KeyBindingNode::MacroStepItem> &steps, bool isRel) -> bool {
                        for (int sIdx = 0; sIdx < steps.size(); ++sIdx) {
                            for (int aIdx = 0; aIdx < steps[sIdx].actions.size(); ++aIdx) {
                                auto &act = steps[sIdx].actions[aIdx];
                                if (act.kind == KeyBindingNode::MacroActionItem::Kind::Swipe) {
                                    qreal ex = act.endRelX * width();
                                    qreal ey = act.endRelY * height();
                                    if ((event->position().x() - ex) * (event->position().x() - ex) +
                                        (event->position().y() - ey) * (event->position().y() - ey) <= 16.0 * 16.0) {
                                        m_isDraggingMacroSwipeEnd = true;
                                        m_dragMacroIsRelease = isRel;
                                        m_dragMacroStepIdx = sIdx;
                                        m_dragMacroActIdx = aIdx;
                                        m_dragOffset = event->position() - QPointF(ex, ey);
                                        return true;
                                    }
                                }
                                qreal ax = act.relX * width();
                                qreal ay = act.relY * height();
                                if ((event->position().x() - ax) * (event->position().x() - ax) +
                                    (event->position().y() - ay) * (event->position().y() - ay) <= 18.0 * 18.0) {
                                    m_isDraggingMacroAction = true;
                                    m_dragMacroIsRelease = isRel;
                                    m_dragMacroStepIdx = sIdx;
                                    m_dragMacroActIdx = aIdx;
                                    m_dragOffset = event->position() - QPointF(ax, ay);
                                    return true;
                                }
                            }
                        }
                        return false;
                    };
                    if (checkMacroHit(m_nodes[idx].pressSteps, false) ||
                        checkMacroHit(m_nodes[idx].releaseSteps, true)) {
                        setCursor(Qt::ClosedHandCursor);
                        update();
                        event->accept();
                        return;
                    }
                }""",
    "mousePressEvent grab Macro action/swipe endpoint"
)

replace_exact(
    "LinStack/src/KeymapperOverlay.cpp",
    """            } else if (m_isDraggingSwipeEnd) {
                m_nodes[m_selectedNodeIndex].endRelX = relX;
                m_nodes[m_selectedNodeIndex].endRelY = relY;
                m_nodes[m_selectedNodeIndex].pathPoints.clear();
            } else {""",
    """            } else if (m_isDraggingMacroAction && m_nodes[m_selectedNodeIndex].type == KeyNodeType::Macro) {
                auto &sList = m_dragMacroIsRelease ? m_nodes[m_selectedNodeIndex].releaseSteps
                                                   : m_nodes[m_selectedNodeIndex].pressSteps;
                if (m_dragMacroStepIdx >= 0 && m_dragMacroStepIdx < sList.size() &&
                    m_dragMacroActIdx >= 0 && m_dragMacroActIdx < sList[m_dragMacroStepIdx].actions.size()) {
                    auto &act = sList[m_dragMacroStepIdx].actions[m_dragMacroActIdx];
                    qreal dx = relX - act.relX;
                    qreal dy = relY - act.relY;
                    act.relX = relX;
                    act.relY = relY;
                    if (act.kind == KeyBindingNode::MacroActionItem::Kind::Swipe) {
                        act.endRelX = qBound(0.02, act.endRelX + dx, 0.98);
                        act.endRelY = qBound(0.02, act.endRelY + dy, 0.98);
                    }
                }
            } else if (m_isDraggingMacroSwipeEnd && m_nodes[m_selectedNodeIndex].type == KeyNodeType::Macro) {
                auto &sList = m_dragMacroIsRelease ? m_nodes[m_selectedNodeIndex].releaseSteps
                                                   : m_nodes[m_selectedNodeIndex].pressSteps;
                if (m_dragMacroStepIdx >= 0 && m_dragMacroStepIdx < sList.size() &&
                    m_dragMacroActIdx >= 0 && m_dragMacroActIdx < sList[m_dragMacroStepIdx].actions.size()) {
                    auto &act = sList[m_dragMacroStepIdx].actions[m_dragMacroActIdx];
                    act.endRelX = relX;
                    act.endRelY = relY;
                }
            } else if (m_isDraggingSwipeEnd) {
                m_nodes[m_selectedNodeIndex].endRelX = relX;
                m_nodes[m_selectedNodeIndex].endRelY = relY;
                m_nodes[m_selectedNodeIndex].pathPoints.clear();
            } else {""",
    "mouseMoveEvent drag Macro action/swipe endpoint"
)

replace_exact(
    "LinStack/src/KeymapperOverlay.cpp",
    """            if (m_isDraggingNode) {
                m_isDraggingNode = false;
                m_isDraggingSwipeEnd = false;
                m_isDraggingFireBtn = false;
                m_isResizingDpad = false;
                setCursor(Qt::OpenHandCursor);
                update();
                event->accept();
                return;
            }""",
    """            if (m_isDraggingNode) {
                m_isDraggingNode = false;
                m_isDraggingSwipeEnd = false;
                m_isDraggingFireBtn = false;
                m_isResizingDpad = false;
                m_isDraggingMacroAction = false;
                m_isDraggingMacroSwipeEnd = false;
                setCursor(Qt::OpenHandCursor);
                update();
                event->accept();
                return;
            }""",
    "mouseReleaseEvent reset Macro drag flags"
)

replace_exact(
    "LinStack/src/KeymapperOverlay.cpp",
    """            case KeyNodeType::Macro: {
                QRectF nodeRect(cx - node.radius, cy - node.radius, node.radius * 2, node.radius * 2);
                p.setBrush(QColor(17, 24, 39, isSelected ? 230 : 190));
                p.setPen(QPen(QColor("#EC4899"), isSelected ? 2.5 : 1.5));
                p.drawEllipse(nodeRect);

                p.setPen(Theme::ColorTextPrimary);
                QFont lf = p.font(); lf.setPointSize(node.radius > 24 ? 9 : 8); lf.setBold(true); p.setFont(lf);
                p.drawText(nodeRect, Qt::AlignCenter, node.label);

                QRectF subRect(cx - 45, cy + node.radius + 2, 90, 14);
                p.setPen(QColor("#F472B6"));
                QFont sf = p.font(); sf.setPointSize(7); sf.setBold(false); p.setFont(sf);
                p.drawText(subRect, Qt::AlignCenter, "⏺ Macro");
                break;
            }""",
    """            case KeyNodeType::Macro: {
                QRectF nodeRect(cx - node.radius, cy - node.radius, node.radius * 2, node.radius * 2);
                p.setBrush(QColor(17, 24, 39, isSelected ? 230 : 190));
                p.setPen(QPen(QColor("#EC4899"), isSelected ? 2.5 : 1.5));
                p.drawEllipse(nodeRect);

                p.setPen(Theme::ColorTextPrimary);
                QFont lf = p.font(); lf.setPointSize(node.radius > 24 ? 9 : 8); lf.setBold(true); p.setFont(lf);
                p.drawText(nodeRect, Qt::AlignCenter, node.label);

                QRectF subRect(cx - 45, cy + node.radius + 2, 90, 14);
                p.setPen(QColor("#F472B6"));
                QFont sf = p.font(); sf.setPointSize(7); sf.setBold(false); p.setFont(sf);
                p.drawText(subRect, Qt::AlignCenter, "⏺ Macro");

                if (isSelected) {
                    auto drawMacroActions = [&](const QVector<KeyBindingNode::MacroStepItem> &steps, bool isRel) {
                        QColor col = isRel ? QColor("#F59E0B") : QColor("#00FF66");
                        QString prefix = isRel ? "R" : "P";
                        for (int sIdx = 0; sIdx < steps.size(); ++sIdx) {
                            for (int aIdx = 0; aIdx < steps[sIdx].actions.size(); ++aIdx) {
                                const auto &act = steps[sIdx].actions[aIdx];
                                qreal ax = act.relX * w;
                                qreal ay = act.relY * h;

                                // Dashed guide line from Macro center to action
                                p.setPen(QPen(QColor(col.red(), col.green(), col.blue(), 80), 1.0, Qt::DashLine));
                                p.drawLine(QPointF(cx, cy), QPointF(ax, ay));

                                if (act.kind == KeyBindingNode::MacroActionItem::Kind::Swipe) {
                                    qreal ex = act.endRelX * w;
                                    qreal ey = act.endRelY * h;
                                    p.setPen(QPen(col, 2.5, Qt::SolidLine, Qt::RoundCap));
                                    p.drawLine(QPointF(ax, ay), QPointF(ex, ey));

                                    p.setBrush(col);
                                    p.setPen(QPen(Theme::ColorTextPrimary, 1.2));
                                    p.drawEllipse(QPointF(ex, ey), 8, 8);
                                }

                                p.setBrush(QColor(17, 24, 39, 235));
                                p.setPen(QPen(col, 1.8));
                                p.drawEllipse(QPointF(ax, ay), 15, 15);

                                p.setPen(col);
                                QFont af = p.font(); af.setPointSize(7); af.setBold(true); p.setFont(af);
                                p.drawText(QRectF(ax - 15, ay - 15, 30, 30), Qt::AlignCenter,
                                           QString("%1%2-%3").arg(prefix).arg(sIdx + 1).arg(aIdx + 1));
                            }
                        }
                    };
                    drawMacroActions(node.pressSteps, false);
                    drawMacroActions(node.releaseSteps, true);
                }
                break;
            }""",
    "Paint Macro steps & parallel actions on screen"
)

print("\n✅ All Visual Parallel Step Macro modifications applied cleanly!")
