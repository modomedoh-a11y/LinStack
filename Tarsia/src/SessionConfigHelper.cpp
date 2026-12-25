/*
 * Tarsia - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y) <httpsgithub.com/modomedoh-a11y/Tarsia/modomedoh-a11y/Tarsia>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "SessionConfigHelper.h"

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace SessionConfigHelper {

IniData parsetarsiaCfg(const QString &cfgPath)
{
    IniData result;
    QFile f(cfgPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return result;
    }

    QString currentSection;
    const QStringList lines = QString::fromUtf8(f.readAll()).split('\n');
    for (const QString &rawLine : lines) {
        const QString trimmed = rawLine.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith('#') || trimmed.startsWith(';')) {
            continue;
        }
        if (trimmed.startsWith('[') && trimmed.endsWith(']') && trimmed.size() >= 3) {
            currentSection = trimmed.mid(1, trimmed.size() - 2).trimmed();
            if (!currentSection.isEmpty() && !result.contains(currentSection)) {
                result.insert(currentSection, {});
            }
            continue;
        }
        const int eqIdx = trimmed.indexOf('=');
        if (eqIdx <= 0) {
            continue;
        }
        const QString key = trimmed.left(eqIdx).trimmed();
        const QString val = trimmed.mid(eqIdx + 1).trimmed();
        if (!key.isEmpty()) {
            result[currentSection].insert(key, val);
        }
    }
    return result;
}

bool updatetarsiaCfgFile(const QString &cfgPath,
                           const QString &swVal,
                           const QString &drmVal,
                           QString *errOut,
                           bool createIfMissing)
{
    const bool exists = QFileInfo::exists(cfgPath);
    if (!exists && !createIfMissing) {
        if (errOut) {
            *errOut = QStringLiteral("Configuration file does not exist: %1").arg(cfgPath);
        }
        return false;
    }

    QStringList rawLines;
    if (exists) {
        QFile inFile(cfgPath);
        if (!inFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            if (errOut) {
                *errOut = QStringLiteral("Cannot read %1").arg(cfgPath);
            }
            return false;
        }
        QString content = QString::fromUtf8(inFile.readAll());
        content.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
        if (!content.isEmpty()) {
            rawLines = content.split('\n');
        }
        inFile.close();
    }

    QStringList outLines;
    bool intarsia = false;
    bool sawSection = false;
    bool wroteSw = false;
    bool wroteDrm = false;

    for (const QString &line : rawLines) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith('[') && trimmed.endsWith(']') && trimmed.size() >= 3) {
            if (intarsia) {
                if (!wroteSw) {
                    outLines << (QStringLiteral("force_swiftshader = ") + swVal);
                    wroteSw = true;
                }
                if (!wroteDrm) {
                    outLines << (QStringLiteral("drm_device = ") + drmVal);
                    wroteDrm = true;
                }
            }
            const QString secName = trimmed.mid(1, trimmed.size() - 2).trimmed();
            intarsia = (secName.compare(QStringLiteral("tarsia"), Qt::CaseSensitive) == 0);
            if (intarsia) {
                sawSection = true;
            }
            outLines << line;
            continue;
        }

        if (intarsia && !trimmed.isEmpty() && !trimmed.startsWith('#') && !trimmed.startsWith(';')) {
            const int eqIdx = trimmed.indexOf('=');
            if (eqIdx > 0) {
                const QString key = trimmed.left(eqIdx).trimmed();
                if (key == QStringLiteral("force_swiftshader")) {
                    outLines << (QStringLiteral("force_swiftshader = ") + swVal);
                    wroteSw = true;
                    continue;
                }
                if (key == QStringLiteral("drm_device")) {
                    outLines << (QStringLiteral("drm_device = ") + drmVal);
                    wroteDrm = true;
                    continue;
                }
            }
        }
        outLines << line;
    }

    if (!sawSection) {
        if (!outLines.isEmpty() && !outLines.last().isEmpty()) {
            outLines << QString();
        }
        outLines << QStringLiteral("[tarsia]");
        outLines << (QStringLiteral("force_swiftshader = ") + swVal);
        outLines << (QStringLiteral("drm_device = ") + drmVal);
    } else if (intarsia) {
        if (!wroteSw) {
            outLines << (QStringLiteral("force_swiftshader = ") + swVal);
        }
        if (!wroteDrm) {
            outLines << (QStringLiteral("drm_device = ") + drmVal);
        }
    }

    QSaveFile outFile(cfgPath);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (errOut) {
            *errOut = QStringLiteral("Cannot open %1 for writing").arg(cfgPath);
        }
        return false;
    }
    const QByteArray payload = outLines.join('\n').toUtf8();
    if (outFile.write(payload) != payload.size() || !outFile.commit()) {
        if (errOut) {
            *errOut = QStringLiteral("Failed to commit updated %1").arg(cfgPath);
        }
        return false;
    }
    return true;
}

SessionSettingsSnapshot captureSessionSettings(const QSettings &settings)
{
    SessionSettingsSnapshot snap;
    snap.resolution = settings.value(QStringLiteral("display/resolution"), QString()).toString().trimmed();
    snap.dpi = qBound(120, settings.value(QStringLiteral("display/dpi"), 320).toInt(), 640);
    snap.orientation = qBound(0, settings.value(QStringLiteral("display/orientation"), 0).toInt(), 1);
    snap.drmDevice = settings.value(QStringLiteral("graphics/drm_device"), QString()).toString().trimmed();
    snap.swiftShader = settings.value(QStringLiteral("advanced/swiftshader"), false).toBool();
    snap.directDmaBuf = settings.value(QStringLiteral("advanced/direct_dmabuf"), true).toBool();
    snap.renderer = qBound(0, settings.value(QStringLiteral("graphics/renderer"), 0).toInt(), 1);
    snap.astc = qBound(0, settings.value(QStringLiteral("graphics/astc"), 0).toInt(), 1);
    snap.audioBackend = qBound(0, settings.value(QStringLiteral("graphics/audio"), 0).toInt(), 1);
    snap.uinputEnabled = settings.value(QStringLiteral("advanced/uinput_bridge_enabled"), false).toBool();
    snap.adbBridgeEnabled = settings.value(QStringLiteral("advanced/adb_bridge_enabled"), false).toBool();
    snap.deviceProfile = settings.value(QStringLiteral("phone/profile"),
                                        QStringLiteral("ASUS ROG Phone 5 (144 FPS Profile - ASUS_I005D)")).toString().trimmed();
    snap.targetFps = qBound(30, settings.value(QStringLiteral("perf/fps"), 60).toInt(), 240);
    snap.sharedEnabled = settings.value(QStringLiteral("storage/shared_enabled"), false).toBool();
    snap.sharedPath = settings.value(QStringLiteral("storage/shared_linux_path"), QString()).toString().trimmed();
    snap.passthroughMode = qBound(0, settings.value(QStringLiteral("devices/passthrough_mode"), 0).toInt(), 1);
    snap.micDevice = qBound(0, settings.value(QStringLiteral("devices/mic_device"), 0).toInt(), 2);
    snap.camDevice = qBound(0, settings.value(QStringLiteral("devices/cam_device"), 0).toInt(), 2);
    return snap;
}

QStringList diffSessionSettings(const SessionSettingsSnapshot &active,
                                const SessionSettingsSnapshot &current)
{
    QStringList changed;
    if (active.resolution != current.resolution) changed << QStringLiteral("Display Resolution");
    if (active.dpi != current.dpi) changed << QStringLiteral("Pixel Density (DPI)");
    if (active.orientation != current.orientation) changed << QStringLiteral("Display Orientation");
    if (active.drmDevice != current.drmDevice) changed << QStringLiteral("GPU Render Node");
    if (active.swiftShader != current.swiftShader) changed << QStringLiteral("Software Rendering (SwiftShader)");
    if (active.directDmaBuf != current.directDmaBuf) changed << QStringLiteral("Zero-Copy DMA-BUF");
    if (active.renderer != current.renderer) changed << QStringLiteral("Graphics Renderer");
    if (active.astc != current.astc) changed << QStringLiteral("ASTC Texture Decoding");
    if (active.audioBackend != current.audioBackend) changed << QStringLiteral("Audio Subsystem");
    if (active.uinputEnabled != current.uinputEnabled) changed << QStringLiteral("uinput Virtual Input System");
    if (active.adbBridgeEnabled != current.adbBridgeEnabled) changed << QStringLiteral("ADB Debugging Bridge");
    if (active.deviceProfile != current.deviceProfile) changed << QStringLiteral("Phone Spoofing Profile");
    if (active.targetFps != current.targetFps) changed << QStringLiteral("Target Frame Rate (FPS)");
    if (active.sharedEnabled != current.sharedEnabled) changed << QStringLiteral("Shared Storage");
    if (active.sharedPath != current.sharedPath) changed << QStringLiteral("Shared Storage Path");
    if (active.passthroughMode != current.passthroughMode) changed << QStringLiteral("Input Passthrough Mode");
    if (active.micDevice != current.micDevice) changed << QStringLiteral("Microphone Device");
    if (active.camDevice != current.camDevice) changed << QStringLiteral("Camera Device");
    return changed;
}

ClosePromptAction evaluateClosePrompt(int closeBehavior,
                                      bool pendingSessionRestart,
                                      bool confirmExit,
                                      bool screenshotMode,
                                      bool alreadyClosing)
{
    if (alreadyClosing || screenshotMode) {
        return ClosePromptAction::None;
    }
    const int clamped = qBound(0, closeBehavior, 2);
    if (clamped == 0 && pendingSessionRestart) {
        return ClosePromptAction::PendingRestartWarning;
    }
    if (confirmExit) {
        return ClosePromptAction::ConfirmExit;
    }
    return ClosePromptAction::None;
}

CloseOutcome resolveCloseOutcome(int closeBehavior,
                                 bool userConfirmed,
                                 bool restartAppRequested)
{
    if (!userConfirmed) {
        return CloseOutcome::Ignore;
    }
    const int clamped = qBound(0, closeBehavior, 2);
    if (restartAppRequested && clamped == 0) {
        return CloseOutcome::RestartSessionAndRelaunch;
    }
    if (clamped == 0) {
        return CloseOutcome::CloseUiOnly;
    }
    if (clamped == 2) {
        return CloseOutcome::StopServiceAndClose;
    }
    return CloseOutcome::StopSessionAndClose;
}

} // namespace SessionConfigHelper
