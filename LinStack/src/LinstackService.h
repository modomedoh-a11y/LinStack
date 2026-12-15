/*
 * LinStack - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y) <httpsgithub.com/modomedoh-a11y/LinStack/modomedoh-a11y/LinStack>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef LINSTACKSERVICE_H
#define LINSTACKSERVICE_H

#include <QObject>
#include <QProcess>
#include <QPointer>
#include <QTcpSocket>
#include <QTimer>
#include <QString>
#include <QStringList>
#include <QMap>

/**
 * @brief Diagnostic report for Linux kernel and subsystem readiness for Linstack.
 */
struct KernelDiagnostic {
    bool binderFound = false;
    bool binderfsMounted = false;
    bool vndbinderFound = false;
    bool hwbinderFound = false;
    bool ashmemOrMemfdFound = false;
    bool systemdActive = false;
    bool linstackInstalled = false;
    bool adbInstalled = false;

    QString summary;
    QStringList issues;
    QStringList remediationCommands;

    bool isReady() const {
        return (binderFound || binderfsMounted) && linstackInstalled;
    }
};

/**
 * @brief Predefined device spoofing profile for unlocking 90/120/144 FPS in games.
 */
struct DeviceProfileInfo {
    QString displayName;
    QString manufacturer;
    QString brand;
    QString model;
    QString device;
    QString fingerprint;
    int maxSupportedFps = 120;
};

/**
 * @brief High-performance background service managing Linstack, linstack-scripts, and ADB socket integration.
 */
class LinstackService : public QObject
{
    Q_OBJECT

public:
    enum class ContainerState {
        Stopped,
        Starting,
        Running,
        Stopping,
        Failed
    };
    Q_ENUM(ContainerState)

    enum class SessionState {
        Idle,
        Starting,
        Active,
        Stopping,
        Terminated,
        Failed
    };
    Q_ENUM(SessionState)

    enum class ServiceError {
        NoError,
        KernelBinderMissing,
        BinderfsNotMounted,
        SystemdServiceFailed,
        LinstackSessionFailed,
        LinstackScriptsNotFound,
        PythonScriptExecutionFailed,
        AdbConnectionRefused,
        AdbInstallFailed,
        PermissionDenied
    };
    Q_ENUM(ServiceError)

    explicit LinstackService(QObject *parent = nullptr);
    ~LinstackService() override;

    // --- Pre-flight Kernel & Environment Diagnostics ---
    KernelDiagnostic runKernelDiagnostics();

    // --- Container Lifecycle (systemctl / linstack container) ---
    void startContainerService();
    void stopContainerService();
    bool stopContainerServiceSync(int timeoutMs = 10000);
    void restartContainerService();
    ContainerState containerState() const { return m_containerState; }

    // --- Session Lifecycle (linstack session start/stop) ---
    void setDesiredResolution(int width, int height) { m_desiredWidth = width; m_desiredHeight = height; }
    int desiredWidth() const { return m_desiredWidth; }
    int desiredHeight() const { return m_desiredHeight; }
    void startSession();
    void stopSession();
    void prepareForUiOnlyExit();
    void markReconnectedSession();
    void launchFullUi();
    bool isSessionRunning() const;
    bool isSessionActive() const { return m_sessionState == SessionState::Active; }
    bool wasAlreadyRunning() const { return m_wasAlreadyRunning; }
    SessionState sessionState() const { return m_sessionState; }
    void setHasFirstFrame(bool hasFrame);
    bool hasFirstFrame() const { return m_hasFirstFrame; }

    // --- LinStack_Scripts Integration ---
    void setScriptsPath(const QString &path);
    QString scriptsPath() const { return m_scriptsPath; }
    bool isScriptsInstalled() const;
    bool isScriptsVenvReady() const;
    bool isScriptOperationRunning() const;
    QString activeScriptOperation() const { return m_activeScriptOp; }
    void installScriptsEnvironment();

    int detectAndroidSdk() const;
    QString detectAndroidVersion() const;
    QString scriptAndroidVersion() const;
    bool isScriptComponentInstalled(const QString &componentId) const;

    void installScriptComponent(const QString &id);
    void uninstallScriptComponent(const QString &id);
    void applyHackComponent(const QString &id);
    void fetchGoogleDeviceId();

    void installGApps();
    void installLibndk();
    void installLibhoudini();

    QList<DeviceProfileInfo> predefinedProfiles() const;
    void applyDeviceProfile(const DeviceProfileInfo &profile);
    void applyDeviceProfileByName(const QString &profileName);

    // --- ADB Socket Connection & APK Installation (127.0.0.1:5555) ---
    bool isAdbConnected() const { return m_adbConnected; }
    bool isAdbBridgeEnabled() const { return m_adbBridgeEnabled; }
    void setAdbBridgeEnabled(bool enabled);
    void checkAdbConnection();
    void installApk(const QString &apkFilePath);
    void sendAndroidKeyEvent(int androidKeyCode);

    // --- Status Query ---
    void refreshStatus();

signals:
    // Status signals
    void containerStateChanged(LinstackService::ContainerState state);
    void sessionStateChanged(LinstackService::SessionState state);
    void adbConnectionStatusChanged(bool connected);
    void waylandCompositorRestartRequested();

    // Error & Diagnostics
    void errorOccurred(LinstackService::ServiceError error, const QString &message, const QStringList &remediation);
    void diagnosticFinished(const KernelDiagnostic &diagnostic);

    // Logging & Console Output
    void logMessage(const QString &category, const QString &message);

    // Script Operations
    void scriptOperationStarted(const QString &operation);
    void scriptOperationProgress(const QString &operation, int percent, const QString &statusText);
    void scriptOperationFinished(const QString &operation, bool success, const QString &details);
    void googleDeviceIdFetched(bool success, const QString &deviceIdOrError);

    // APK Installation
    void apkInstallStarted(const QString &apkPath);
    void apkInstallProgress(const QString &apkPath, int percent, const QString &status);
    void apkInstallFinished(const QString &apkPath, bool success, const QString &message);

private slots:
    void handleSessionProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void handleSessionProcessError(QProcess::ProcessError error);
    void handleSessionStdout();
    void handleSessionStderr();
    void checkSessionStartupStatus();
    void retryFullUi();
    void handleBootWatchdogTimeout();

    void handleAdbSocketConnected();
    void handleAdbSocketError();

private:
    void setContainerState(ContainerState state);
    void setSessionState(SessionState state);
    void stopBackgroundTimers();
    void terminateTransientProcesses(bool includeScripts);
    QString waylandDisplayName() const;
    void executeScriptCommand(const QString &operationName, const QStringList &scriptArgs);
    void executeInstallProcess(const QString &apkPath);
    void executeAdbInstallProcess(const QString &apkPath) { executeInstallProcess(apkPath); }
    QString findPythonInterpreter() const;

    ContainerState m_containerState = ContainerState::Stopped;
    SessionState m_sessionState = SessionState::Idle;

    // Active long-running session process
    QProcess *m_sessionProcess = nullptr;
    QProcess *m_uiProcess = nullptr;
    QPointer<QProcess> m_statusProcess;
    QTimer *m_sessionPollTimer = nullptr;
    QTimer *m_uiRetryTimer = nullptr;
    QTimer *m_bootWatchdogTimer = nullptr;
    int m_sessionPollCount = 0;
    int m_uiRetryCount = 0;
    bool m_hasFirstFrame = false;
    bool m_isStopping = false;
    bool m_wasAlreadyRunning = false;

    // Active script operation process
    QProcess *m_scriptProcess = nullptr;
    QProcess *m_venvProcess = nullptr;
    QProcess *m_deviceIdProcess = nullptr;
    QString m_activeScriptOp;
    bool m_restartSessionAfterScript = false;
    mutable int m_cachedDetectedSdk = 0;
    mutable QString m_cachedDetectedVersion;

    // ADB Socket client & poller
    QTcpSocket *m_adbSocket = nullptr;
    QTimer *m_adbPollTimer = nullptr;
    QTimer *m_statusPollTimer = nullptr;
    bool m_adbConnected = false;
    bool m_adbBridgeEnabled = false;

    // Active APK install processes queue
    struct ApkInstallJob {
        QString apkPath;
        QProcess *process;
    };
    QList<ApkInstallJob> m_activeInstalls;

    QString m_scriptsPath;
    QMap<QString, DeviceProfileInfo> m_profiles;

    int m_desiredWidth = 1920;
    int m_desiredHeight = 1080;
};

#endif // LINSTACKSERVICE_H
