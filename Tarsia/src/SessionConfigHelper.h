/*
 * Tarsia - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y) <httpsgithub.com/modomedoh-a11y/Tarsia/modomedoh-a11y/Tarsia>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef SESSIONCONFIGHELPER_H
#define SESSIONCONFIGHELPER_H

#include <QMap>
#include <QSettings>
#include <QString>
#include <QStringList>

namespace SessionConfigHelper {

using IniData = QMap<QString, QMap<QString, QString>>;

IniData parsetarsiaCfg(const QString &cfgPath);

bool updatetarsiaCfgFile(const QString &cfgPath,
                           const QString &swVal,
                           const QString &drmVal,
                           QString *errOut = nullptr,
                           bool createIfMissing = false);

struct SessionSettingsSnapshot {
    QString resolution;
    int dpi = 320;
    int orientation = 0; // 0 = landscape, 1 = portrait
    QString drmDevice;
    bool swiftShader = false;
    bool directDmaBuf = true;
    int renderer = 0;
    int astc = 0;
    int audioBackend = 0;
    bool uinputEnabled = false;
    bool adbBridgeEnabled = false;
    QString deviceProfile;
    int targetFps = 60;
    bool sharedEnabled = false;
    QString sharedPath;
    int passthroughMode = 0;
    int micDevice = 0;
    int camDevice = 0;

    bool operator==(const SessionSettingsSnapshot &other) const = default;
};

SessionSettingsSnapshot captureSessionSettings(const QSettings &settings);

QStringList diffSessionSettings(const SessionSettingsSnapshot &active,
                                const SessionSettingsSnapshot &current);

enum class ClosePromptAction {
    None,
    PendingRestartWarning,
    ConfirmExit
};

enum class CloseOutcome {
    Ignore,
    CloseUiOnly,
    StopSessionAndClose,
    StopServiceAndClose,
    RestartSessionAndRelaunch
};

ClosePromptAction evaluateClosePrompt(int closeBehavior,
                                      bool pendingSessionRestart,
                                      bool confirmExit,
                                      bool screenshotMode,
                                      bool alreadyClosing);

CloseOutcome resolveCloseOutcome(int closeBehavior,
                                 bool userConfirmed,
                                 bool restartAppRequested);

} // namespace SessionConfigHelper

#endif // SESSIONCONFIGHELPER_H
