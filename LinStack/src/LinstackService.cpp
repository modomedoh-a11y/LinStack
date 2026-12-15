/*
 * LinStack - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y) <httpsgithub.com/modomedoh-a11y/LinStack/modomedoh-a11y/LinStack>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "LinstackService.h"
#include "PathResolver.h"
#include "Logger.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QDateTime>
#include <QThread>
#include <QCoreApplication>
#include <QSettings>
#include <QFile>
#include <QTextStream>
#include <QEventLoop>

namespace {

QString readPropFromBuildProp(const QString &filePath, const QStringList &keys)
{
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    QTextStream in(&f);
    while (!in.atEnd()) {
        QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith('#')) continue;
        int eqIdx = line.indexOf('=');
        if (eqIdx <= 0) continue;
        QString k = line.left(eqIdx).trimmed();
        QString v = line.mid(eqIdx + 1).trimmed();
        if (keys.contains(k) && !v.isEmpty()) {
            return v;
        }
    }
    return QString();
}

QMap<QString, QString> readLinstackCfgSection(const QString &targetSection)
{
    QMap<QString, QString> result;
    const QString cfgPath = qEnvironmentVariable("LINSTACK_CONFIG", "/var/lib/linstack/linstack.cfg");
    QFile f(cfgPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return result;
    }
    QTextStream in(&f);
    QString currentSection;
    while (!in.atEnd()) {
        QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith('#') || line.startsWith(';')) continue;
        if (line.startsWith('[') && line.endsWith(']')) {
            currentSection = line.mid(1, line.length() - 2).trimmed();
            continue;
        }
        if (currentSection == targetSection) {
            int eqIdx = line.indexOf('=');
            if (eqIdx > 0) {
                QString k = line.left(eqIdx).trimmed();
                QString v = line.mid(eqIdx + 1).trimmed();
                result.insert(k, v);
            }
        }
    }
    return result;
}

int sdkFromReleaseString(const QString &rel)
{
    int major = rel.section('.', 0, 0).toInt();
    switch (major) {
        case 11: return 30;
        case 12: return 31;
        case 13: return 33;
        case 14: return 34;
        case 15: return 35;
        case 16: return 36;
        case 17: return 37;
        default: return 0;
    }
}

QString releaseStringFromSdk(int sdk)
{
    switch (sdk) {
        case 30: return "11";
        case 31:
        case 32: return "12";
        case 33: return "13";
        case 34: return "14";
        case 35: return "15";
        case 36: return "16";
        case 37: return "17";
        default:
            if (sdk > 33) return QString::number(sdk - 20);
            return QString();
    }
}

} // namespace

LinstackService::LinstackService(QObject *parent)
    : QObject(parent)
{
    // User data location follows XDG via PathResolver, prioritizing app-relative/repo scripts first
    QString appDir = QCoreApplication::applicationDirPath();
    QStringList candidateScriptDirs = {
        appDir + "/LinStack_Scripts",
        appDir + "/../LinStack_Scripts",
        appDir + "/../../LinStack_Scripts",
        QDir::currentPath() + "/LinStack_Scripts",
        "/opt/linstack/LinStack_Scripts",
        PathResolver::userDataDir() + "/LinStack_Scripts"
    };
    for (const QString &d : candidateScriptDirs) {
        if (QFileInfo::exists(d + "/main.py")) {
            m_scriptsPath = QDir::cleanPath(d);
            break;
        }
    }
    if (m_scriptsPath.isEmpty()) {
        m_scriptsPath = "/opt/linstack/LinStack_Scripts";
    }

    // Initialize predefined gaming profiles for unlocking high refresh rates
    m_profiles.insert("ROG Phone 5", DeviceProfileInfo{
        "ASUS ROG Phone 5 (144 FPS)",
        "asus",
        "asus",
        "ASUS_I005D",
        "ASUS_I005D",
        "asus/WW_I005D/ASUS_I005D:11/RKQ1.201022.002/18.0840.2201.226:user/release-keys",
        144
    });

    m_profiles.insert("Galaxy S21 Ultra", DeviceProfileInfo{
        "Samsung Galaxy S21 Ultra (120 FPS)",
        "samsung",
        "samsung",
        "SM-G998B",
        "p3s",
        "samsung/p3sxxx/p3s:12/SP1A.210812.016/G998BXXU4BVE9:user/release-keys",
        120
    });

    m_profiles.insert("OnePlus 9 Pro", DeviceProfileInfo{
        "OnePlus 9 Pro (90 FPS)",
        "OnePlus",
        "OnePlus",
        "LE2123",
        "OnePlus9Pro",
        "OnePlus/OnePlus9Pro_EEA/OnePlus9Pro:11/RKQ1.201112.002/2107082109:user/release-keys",
        90
    });

    // ADB Socket client setup
    m_adbSocket = new QTcpSocket(this);
    connect(m_adbSocket, &QTcpSocket::connected, this, &LinstackService::handleAdbSocketConnected);
    connect(m_adbSocket, &QTcpSocket::errorOccurred, this, &LinstackService::handleAdbSocketError);

    // Periodic ADB probe timer (every 8 seconds) - only runs when ADB debugging is explicitly enabled
    m_adbPollTimer = new QTimer(this);
    m_adbPollTimer->setInterval(8000);
    connect(m_adbPollTimer, &QTimer::timeout, this, &LinstackService::checkAdbConnection);

    m_adbBridgeEnabled = QSettings("LinStack", "LinStack").value("advanced/adb_bridge_enabled", false).toBool();
    if (m_adbBridgeEnabled) {
        m_adbPollTimer->start();
    }

    // Periodic container/session status poller
    m_statusPollTimer = new QTimer(this);
    m_statusPollTimer->setInterval(3000);
    connect(m_statusPollTimer, &QTimer::timeout, this, &LinstackService::refreshStatus);
    m_statusPollTimer->start();
}

void LinstackService::stopBackgroundTimers()
{
    if (m_adbPollTimer) m_adbPollTimer->stop();
    if (m_statusPollTimer) m_statusPollTimer->stop();
    if (m_sessionPollTimer) m_sessionPollTimer->stop();
    if (m_uiRetryTimer) m_uiRetryTimer->stop();
    if (m_bootWatchdogTimer) m_bootWatchdogTimer->stop();
}

void LinstackService::terminateTransientProcesses(bool includeScripts)
{
    if (m_uiProcess && m_uiProcess->state() != QProcess::NotRunning) {
        m_uiProcess->terminate();
        if (!m_uiProcess->waitForFinished(1000)) {
            m_uiProcess->kill();
            m_uiProcess->waitForFinished(500);
        }
    }

    const QList<QProcess*> childProcs = findChildren<QProcess*>(QString(), Qt::FindDirectChildrenOnly);
    for (QProcess *proc : childProcs) {
        if (!proc || proc == m_sessionProcess || proc == m_uiProcess) {
            continue;
        }
        if (!includeScripts && proc == m_scriptProcess) {
            continue;
        }
        proc->disconnect(this);
        if (proc->state() != QProcess::NotRunning) {
            proc->terminate();
            if (!proc->waitForFinished(500)) {
                proc->kill();
                proc->waitForFinished(300);
            }
        }
    }
}

QString LinstackService::waylandDisplayName() const
{
    const QString envDisplay = qEnvironmentVariable("LINSTACK_WAYLAND_DISPLAY").trimmed();
    if (!envDisplay.isEmpty()) {
        return envDisplay;
    }
    const QString instanceId = qEnvironmentVariable("LINSTACK_INSTANCE_ID", QStringLiteral("0")).trimmed();
    return QStringLiteral("wayland-linstack-%1").arg(instanceId.isEmpty() ? QStringLiteral("0") : instanceId);
}

LinstackService::~LinstackService()
{
    m_isStopping = true;
    stopBackgroundTimers();
    terminateTransientProcesses(true);

    if (m_sessionProcess && m_sessionProcess->state() != QProcess::NotRunning) {
        m_sessionProcess->terminate();
        if (!m_sessionProcess->waitForFinished(1500)) {
            m_sessionProcess->kill();
            m_sessionProcess->waitForFinished(500);
        }
    }

    // Terminate any currently running script / venv / device-id process
    for (QProcess *p : {m_scriptProcess, m_venvProcess, m_deviceIdProcess}) {
        if (p && p->state() != QProcess::NotRunning) {
            p->terminate();
            if (!p->waitForFinished(1000)) {
                p->kill();
                p->waitForFinished(500);
            }
        }
    }
}


KernelDiagnostic LinstackService::runKernelDiagnostics()
{
    KernelDiagnostic diag;

    // 1. Check for binder nodes
    diag.binderFound = QFileInfo::exists("/dev/binder") || QFileInfo::exists("/dev/binderfs/binder");
    diag.binderfsMounted = QFileInfo::exists("/dev/binderfs");
    diag.vndbinderFound = QFileInfo::exists("/dev/vndbinder") || QFileInfo::exists("/dev/binderfs/vndbinder");
    diag.hwbinderFound = QFileInfo::exists("/dev/hwbinder") || QFileInfo::exists("/dev/binderfs/hwbinder");

    // 2. Check for ashmem or memfd
    diag.ashmemOrMemfdFound = QFileInfo::exists("/dev/ashmem") || QFileInfo::exists("/proc/sys/vm");

    // 3. Check for systemd
    diag.systemdActive = QFileInfo::exists("/run/systemd/system");

    // 4. Check for installed binaries via portable path resolver
    diag.linstackInstalled = !PathResolver::resolveLinstackExecutable().isEmpty();
    diag.adbInstalled = !QStandardPaths::findExecutable("adb").isEmpty();

    // Evaluate issues and construct remediation instructions
    if (!diag.binderFound) {
        diag.issues.append("Missing Linux kernel binder driver (/dev/binder or /dev/binderfs/binder).");
        diag.remediationCommands.append("sudo modprobe binder_linux");
        diag.remediationCommands.append("sudo mkdir -p /dev/binderfs && sudo mount -t binder binder /dev/binderfs");
    }

    if (!diag.vndbinderFound || !diag.hwbinderFound) {
        diag.issues.append("VND/HW binder nodes not found in /dev/binderfs.");
        diag.remediationCommands.append("sudo mount -o remount,devices=\"binder,hwbinder,vndbinder\" /dev/binderfs");
    }

    if (!diag.linstackInstalled) {
        diag.issues.append("LinStack binary not found in system PATH.");
        diag.remediationCommands.append("linstack --help");
    }

    if (!diag.adbInstalled) {
        diag.issues.append("Android Debug Bridge (adb) binary not found.");
        diag.remediationCommands.append("sudo apt install adb  # (or sudo dnf install android-tools)");
    }

    if (diag.isReady()) {
        diag.summary = "All Linux kernel binders, binderfs nodes, and LinStack subsystems are verified.";
    } else {
        diag.summary = QString("Kernel diagnostics detected %1 potential blocker(s).").arg(diag.issues.size());
    }

    emit diagnosticFinished(diag);
    emit logMessage("Diagnostics", diag.summary);

    return diag;
}

void LinstackService::setContainerState(ContainerState state)
{
    if (m_containerState != state) {
        m_containerState = state;
        emit containerStateChanged(m_containerState);
    }
}

void LinstackService::setSessionState(SessionState state)
{
    if (m_sessionState != state) {
        m_sessionState = state;
        if (m_sessionState == SessionState::Active) {
            m_cachedDetectedSdk = 0;
            m_cachedDetectedVersion.clear();
            QTimer::singleShot(1500, this, [this]() {
                if (m_sessionState == SessionState::Active) {
                    detectAndroidSdk();
                    detectAndroidVersion();
                }
            });
        }
        emit sessionStateChanged(m_sessionState);
    }
}

void LinstackService::startContainerService()
{
    emit logMessage("Container", "Starting linstack-container service...");
    setContainerState(ContainerState::Starting);

    auto *proc = new QProcess(this);

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, proc](int exitCode, QProcess::ExitStatus status) {
        Q_UNUSED(status);
        if (exitCode == 0) {
            emit logMessage("Container", "linstack-container service started successfully.");
            setContainerState(ContainerState::Running);
        } else {
            QString err = proc->readAllStandardError();
            if (err.isEmpty()) err = proc->readAllStandardOutput();
            emit logMessage("Container", QString("Failed to start container (exit %1): %2").arg(exitCode).arg(err));
            setContainerState(ContainerState::Failed);

            QStringList remediation;
            remediation << "sudo systemctl start linstack-container.service"
                        << "sudo systemctl status linstack-container.service"
                        << "journalctl -u linstack-container.service -e";

            emit errorOccurred(ServiceError::SystemdServiceFailed,
                               QString("Container service failed to start: %1").arg(err.trimmed()),
                               remediation);
        }
        proc->deleteLater();
    });

    if (QFileInfo::exists("/run/systemd/system")) {
        proc->start("systemctl", QStringList() << "start" << "linstack-container.service");
    } else {
        PathResolver::configureProcess(proc, QStringList() << "container" << "start");
        proc->start();
    }
}

void LinstackService::stopContainerService()
{
    emit logMessage("Container", "Stopping linstack-container service...");
    setContainerState(ContainerState::Stopping);

    auto *proc = new QProcess(this);

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, proc](int exitCode, QProcess::ExitStatus status) {
        Q_UNUSED(exitCode);
        Q_UNUSED(status);
        setContainerState(ContainerState::Stopped);
        emit logMessage("Container", "linstack-container service stopped.");
        proc->deleteLater();
    });

    if (QFileInfo::exists("/run/systemd/system")) {
        proc->start("systemctl", QStringList() << "stop" << "linstack-container.service");
    } else {
        PathResolver::configureProcess(proc, QStringList() << "container" << "stop");
        proc->start();
    }
}

bool LinstackService::stopContainerServiceSync(int timeoutMs)
{
    emit logMessage("Container", "Stopping linstack-container service synchronously...");
    LOG_INFO("Container", "Stopping linstack-container.service synchronously...");
    setContainerState(ContainerState::Stopping);

    QProcess proc;
    if (QFileInfo::exists("/run/systemd/system")) {
        proc.start("systemctl", QStringList() << "stop" << "linstack-container.service");
    } else {
        PathResolver::configureProcess(&proc, QStringList() << "container" << "stop");
        proc.start();
    }

    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        proc.waitForFinished(500);
        LOG_WARN("Container", "Timed out waiting for linstack-container.service to stop.");
        setContainerState(ContainerState::Failed);
        return false;
    }

    if (proc.exitCode() == 0) {
        setContainerState(ContainerState::Stopped);
        emit logMessage("Container", "linstack-container.service stopped.");
        LOG_INFO("Container", "linstack-container.service stopped cleanly.");
        return true;
    }

    QString err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
    if (err.isEmpty()) {
        err = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    }
    LOG_WARN("Container", QString("Failed to stop linstack-container.service (exit %1): %2")
                              .arg(proc.exitCode()).arg(err));
    setContainerState(ContainerState::Failed);
    return false;
}

void LinstackService::restartContainerService()
{
    emit logMessage("Container", "Restarting linstack-container service...");
    stopContainerService();
    QTimer::singleShot(1500, this, &LinstackService::startContainerService);
}

bool LinstackService::isSessionRunning() const
{
    // Avoid waking up a stopped linstack-container.service when querying status
    if (QFileInfo::exists("/run/systemd/system")) {
        QProcess sysChk;
        sysChk.start("systemctl", QStringList() << "is-active" << "--quiet" << "linstack-container.service");
        sysChk.waitForFinished(1000);
        if (sysChk.exitCode() != 0) {
            return false;
        }
    }

    QProcess proc;
    PathResolver::configureProcess(&proc, QStringList() << "status");
    proc.start();
    if (!proc.waitForFinished(2500)) {
        proc.kill();
        proc.waitForFinished(300);
        return false;
    }
    QString output = proc.readAllStandardOutput() + proc.readAllStandardError();
    return (output.contains("RUNNING", Qt::CaseInsensitive) ||
            output.contains("FROZEN", Qt::CaseInsensitive)) &&
           !output.contains("STOPPED", Qt::CaseInsensitive);
}

void LinstackService::markReconnectedSession()
{
    m_isStopping = false;
    m_wasAlreadyRunning = true;
    if (m_sessionPollTimer) m_sessionPollTimer->stop();
    if (m_uiRetryTimer) m_uiRetryTimer->stop();
    if (m_bootWatchdogTimer) m_bootWatchdogTimer->stop();
    setContainerState(ContainerState::Running);
    setSessionState(SessionState::Active);
    LOG_INFO("Session", "Attached to already-running Android session via linstack-compositor.");

    // Verify within 8 seconds that session is genuinely running and rendering frames; otherwise restart it
    QTimer::singleShot(8000, this, [this]() {
        if (m_isStopping) return;
        if (!isSessionRunning() || !m_hasFirstFrame) {
            LOG_WARN("Session", "Reconnected session failed to verify active display -> stopping and restarting session...");
            emit logMessage("Session", "Session unresponsive after reconnect. Restarting Android session...");
            m_wasAlreadyRunning = false;
            m_hasFirstFrame = false;
            stopSession();
            emit waylandCompositorRestartRequested();
            QTimer::singleShot(1200, this, &LinstackService::startSession);
        }
    });

    // If the container auto-froze in background while the UI was closed, unfreeze asynchronously.
    QProcess *chk = new QProcess(this);
    PathResolver::configureProcess(chk, QStringList() << "status");
    connect(chk, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, chk](int, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(chk->readAllStandardOutput() + chk->readAllStandardError());
        chk->deleteLater();
        if (out.contains("FROZEN", Qt::CaseInsensitive) && !m_isStopping) {
            LOG_INFO("Session", "Reconnected container is FROZEN -> unfreezing via show-full-ui...");
            QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
            if (runtimeDir.isEmpty()) runtimeDir = "/tmp";
            const QString waylandDisplay = waylandDisplayName();

            QProcess *wake = new QProcess(this);
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert("XDG_RUNTIME_DIR", runtimeDir);
            env.insert("WAYLAND_DISPLAY", waylandDisplay);
            env.insert("LINSTACK_WAYLAND_DISPLAY", waylandDisplay);
            wake->setProcessEnvironment(env);
            PathResolver::configureProcess(wake, QStringList() << "show-full-ui");
            connect(wake, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                    wake, &QProcess::deleteLater);
            wake->start();
        }
    });
    chk->start();
}

void LinstackService::prepareForUiOnlyExit()
{
    m_isStopping = true;
    stopBackgroundTimers();
    terminateTransientProcesses(false);
    LOG_INFO("Session", "UI-only exit prepared: kept linstack-compositor, Android session, and linstack-container.service alive.");
}

void LinstackService::setHasFirstFrame(bool hasFrame)
{
    m_hasFirstFrame = hasFrame;
    if (m_hasFirstFrame) {
        if (m_uiRetryTimer) {
            m_uiRetryTimer->stop();
        }
        if (m_bootWatchdogTimer) {
            m_bootWatchdogTimer->stop();
        }
        LOG_INFO("Session", "First Android surface frame committed! Stopping show-full-ui retries & boot watchdog.");
    }
}

void LinstackService::startSession()
{
    m_isStopping = false;
    if (m_sessionState == SessionState::Starting || m_sessionState == SessionState::Active) {
        emit logMessage("Session", "LinStack session is already starting or active.");
        return;
    }

    if (m_statusPollTimer && !m_statusPollTimer->isActive()) {
        m_statusPollTimer->start();
    }
    if (m_adbBridgeEnabled && m_adbPollTimer && !m_adbPollTimer->isActive()) {
        m_adbPollTimer->start();
    }

    if (m_hasFirstFrame) {
        markReconnectedSession();
        return;
    }

    QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtimeDir.isEmpty()) runtimeDir = "/tmp";
    const QString waylandDisplay = waylandDisplayName();

    // Configure PipeWire / PulseAudio runtime path and SELinux socket access for container audio
    qputenv("WAYLAND_DISPLAY", waylandDisplay.toUtf8());
    qputenv("LINSTACK_WAYLAND_DISPLAY", waylandDisplay.toUtf8());
    qputenv("XDG_RUNTIME_DIR", runtimeDir.toUtf8());
    qputenv("PULSE_RUNTIME_PATH", (runtimeDir + "/pulse").toUtf8());
    QProcess::execute("systemctl", QStringList() << "--user" << "start" << "pipewire-pulse.socket" << "pipewire-pulse.service");
    if (QFile::exists("/usr/local/bin/linstack-audio-helper") && QFile::exists("/usr/share/polkit-1/actions/org.linstack.audio.policy")) {
        QProcess audioHelperProc;
        audioHelperProc.start("pkexec", QStringList() << "/usr/local/bin/linstack-audio-helper" << runtimeDir << PathResolver::resolveCoreDir());
        audioHelperProc.waitForFinished(3000);
    }

    // 1. Ensure container service (linstack-container) is active before setting properties and starting session
    if (QFileInfo::exists("/run/systemd/system")) {
        QProcess sysChk;
        sysChk.start("systemctl", QStringList() << "is-active" << "--quiet" << "linstack-container.service");
        sysChk.waitForFinished(1000);
        if (sysChk.exitCode() != 0) {
            LOG_INFO("Container", "Starting linstack-container.service before configuring display resolution...");
            emit logMessage("Container", "Starting linstack-container.service...");
            setContainerState(ContainerState::Starting);
            QProcess sysStart;
            sysStart.start("systemctl", QStringList() << "start" << "linstack-container.service");
            if (!sysStart.waitForFinished(10000)) {
                LOG_WARN("Container", "Timed out waiting for linstack-container.service to start.");
                sysStart.kill();
                sysStart.waitForFinished(500);
                setContainerState(ContainerState::Failed);
            } else if (sysStart.exitCode() == 0) {
                LOG_INFO("Container", "linstack-container.service started successfully.");
                setContainerState(ContainerState::Running);
            } else {
                const QString err = QString::fromUtf8(sysStart.readAllStandardError()).trimmed();
                LOG_WARN("Container", QString("Failed to start linstack-container.service (exit %1): %2")
                                          .arg(sysStart.exitCode()).arg(err));
                setContainerState(ContainerState::Failed);
            }
        } else {
            setContainerState(ContainerState::Running);
        }
    }

    // Pre-flight check
    KernelDiagnostic diag = runKernelDiagnostics();
    if (!diag.binderFound) {
        emit errorOccurred(ServiceError::KernelBinderMissing,
                           "Cannot start LinStack session: Linux kernel binder driver is not loaded.",
                           diag.remediationCommands);
        setSessionState(SessionState::Failed);
        return;
    }

    // If session is already running: mark active and display cleanly
    m_wasAlreadyRunning = isSessionRunning();
    if (m_wasAlreadyRunning) {
        LOG_INFO("Session", "Active LinStack container session detected (RUNNING).");
        emit logMessage("Session", "Active session running. Connecting to existing Android display...");
        setSessionState(SessionState::Active);
        if (!m_hasFirstFrame) {
            launchFullUi();
        }
        return;
    }

    // 2. Synchronously configure Android display dimensions (width & height) prior to session boot
    if (m_desiredWidth > 0 && m_desiredHeight > 0) {
        // Update display-manager-state.xml so DisplayManager does not enforce stale dimensions (e.g. 1080)
        QString dmStateFile = PathResolver::userDataDir() + "/data/system/display-manager-state.xml";
        if (QFile::exists(dmStateFile)) {
            QFile f(dmStateFile);
            if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                QString xml = QString::fromUtf8(f.readAll());
                f.close();
                xml.replace(QRegularExpression("<stable-display-width>[0-9]+</stable-display-width>"),
                            QString("<stable-display-width>%1</stable-display-width>").arg(m_desiredWidth));
                xml.replace(QRegularExpression("<stable-display-height>[0-9]+</stable-display-height>"),
                            QString("<stable-display-height>%1</stable-display-height>").arg(m_desiredHeight));
                if (f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
                    f.write(xml.toUtf8());
                    f.close();
                }
            }
        }
        LOG_INFO("Session", QString("Setting container resolution properties: %1x%2").arg(m_desiredWidth).arg(m_desiredHeight));
        PathResolver::startDetachedLinstack(QStringList() << "prop" << "set" << "persist.waydroid.width" << QString::number(m_desiredWidth));
        PathResolver::startDetachedLinstack(QStringList() << "prop" << "set" << "persist.waydroid.height" << QString::number(m_desiredHeight));
        PathResolver::startDetachedLinstack(QStringList() << "prop" << "set" << "persist.linstack.width" << QString::number(m_desiredWidth));
        PathResolver::startDetachedLinstack(QStringList() << "prop" << "set" << "persist.linstack.height" << QString::number(m_desiredHeight));
    }

    // Start 150-second boot watchdog timer (cold LXC Android boot takes ~45-90s; stops once UI frame appears)
    if (!m_bootWatchdogTimer) {
        m_bootWatchdogTimer = new QTimer(this);
        m_bootWatchdogTimer->setSingleShot(true);
        connect(m_bootWatchdogTimer, &QTimer::timeout, this, &LinstackService::handleBootWatchdogTimeout);
    }
    if (!m_hasFirstFrame) {
        m_bootWatchdogTimer->start(150000);
    }

    emit logMessage("Session", "Spawning detached LinStack session (linstack session start)...");
    LOG_INFO("Session", QString("Spawning detached LinStack session (linstack session start) on %1...").arg(waylandDisplay));
    setSessionState(SessionState::Starting);

    if (m_sessionProcess) {
        if (m_sessionProcess->state() != QProcess::NotRunning) {
            m_sessionProcess->kill();
            m_sessionProcess->waitForFinished(500);
        }
        m_sessionProcess->deleteLater();
        m_sessionProcess = nullptr;
    }

    const QString sessionLogPath = PathResolver::userStateDir() + "/session_daemon.log";
    {
        QFile logFile(sessionLogPath);
        if (logFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            const QString header = QString("=== LinStack session start (%1 | display: %2) ===\n")
                                       .arg(QDateTime::currentDateTime().toString(Qt::ISODate), waylandDisplay);
            logFile.write(header.toUtf8());
            logFile.close();
        }
    }

    QProcess sessionProc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("XDG_RUNTIME_DIR", runtimeDir);
    env.insert("PULSE_RUNTIME_PATH", runtimeDir + "/pulse");
    env.insert("WAYLAND_DISPLAY", waylandDisplay);
    env.insert("LINSTACK_WAYLAND_DISPLAY", waylandDisplay);
    sessionProc.setProcessEnvironment(env);
    PathResolver::configureProcess(&sessionProc, QStringList() << "session" << "start");
    sessionProc.setStandardInputFile(QProcess::nullDevice());
    sessionProc.setStandardOutputFile(sessionLogPath, QIODevice::Append);
    sessionProc.setStandardErrorFile(sessionLogPath, QIODevice::Append);

    qint64 detachedPid = 0;
    if (!sessionProc.startDetached(&detachedPid)) {
        LOG_WARN("Session", "Failed to start detached LinStack session process.");
        setSessionState(SessionState::Failed);
        emit errorOccurred(ServiceError::LinstackSessionFailed,
                           "Failed to launch LinStack session process.",
                           QStringList{"linstack log", "systemctl status linstack-container", "linstack session stop"});
        return;
    }
    LOG_INFO("Session", QString("Started detached LinStack session process (PID %1, log: %2)")
                            .arg(detachedPid).arg(sessionLogPath));

    // Start poll timer to wait for session RUNNING state before launching show-full-ui
    if (!m_sessionPollTimer) {
        m_sessionPollTimer = new QTimer(this);
        connect(m_sessionPollTimer, &QTimer::timeout, this, &LinstackService::checkSessionStartupStatus);
    }
    m_sessionPollCount = 0;
    m_sessionPollTimer->start(1000);
}

void LinstackService::checkSessionStartupStatus()
{
    m_sessionPollCount++;
    if (isSessionRunning()) {
        if (m_sessionPollTimer) m_sessionPollTimer->stop();
        setSessionState(SessionState::Active);
        emit logMessage("Session", "LinStack session is confirmed RUNNING. Launching UI...");
        LOG_INFO("Session", "LinStack session is confirmed RUNNING. Launching UI...");
        launchFullUi();
    } else if (m_sessionPollCount == 15 && !m_isStopping) {
        LOG_WARN("Session", "Session did not reach RUNNING state after 15s (possible stale session) -> resetting session...");
        if (m_sessionPollTimer) m_sessionPollTimer->stop();
        stopSession();
        emit waylandCompositorRestartRequested();
        QTimer::singleShot(1200, this, &LinstackService::startSession);
    }
}

void LinstackService::launchFullUi()
{
    if (m_isStopping || m_hasFirstFrame) return;
    QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtimeDir.isEmpty()) runtimeDir = "/tmp";
    const QString waylandDisplay = waylandDisplayName();

    if (!m_uiProcess) {
        m_uiProcess = new QProcess(this);
        connect(m_uiProcess, &QProcess::readyReadStandardOutput, this, [this]() {
            const QString out = QString::fromUtf8(m_uiProcess->readAllStandardOutput()).trimmed();
            if (!out.isEmpty()) {
                emit logMessage("UI", out);
                LOG_INFO("UI[STDOUT]", out);
            }
        });
        connect(m_uiProcess, &QProcess::readyReadStandardError, this, [this, runtimeDir]() {
            const QString err = QString::fromUtf8(m_uiProcess->readAllStandardError()).trimmed();
            if (!err.isEmpty()) {
                emit logMessage("UI_ERR", err);
                LOG_WARN("UI[STDERR]", err);

                // If session is already tracked/running, wake Android display surface by launching Settings
                if (err.contains("Already tracking a session", Qt::CaseInsensitive) && !m_hasFirstFrame) {
                    LOG_INFO("UI", "Session already tracked -> waking Android display surface via app launch...");
                    const QString wakeWaylandDisplay = waylandDisplayName();
                    QProcess *wakeProc = new QProcess(this);
                    QProcessEnvironment wakeEnv = QProcessEnvironment::systemEnvironment();
                    wakeEnv.insert("XDG_RUNTIME_DIR", runtimeDir);
                    wakeEnv.insert("WAYLAND_DISPLAY", wakeWaylandDisplay);
                    wakeEnv.insert("LINSTACK_WAYLAND_DISPLAY", wakeWaylandDisplay);
                    wakeProc->setProcessEnvironment(wakeEnv);
                    PathResolver::configureProcess(wakeProc, QStringList() << "app" << "launch" << "com.android.settings");
                    connect(wakeProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), wakeProc, &QProcess::deleteLater);
                    wakeProc->start();
                }
            }
        });
        connect(m_uiProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this](int code, QProcess::ExitStatus status) {
            Q_UNUSED(status);
            emit logMessage("UI", QString("UI process exited (code %1)").arg(code));
            LOG_INFO("UI", QString("UI process exited (code %1)").arg(code));
        });
    }

    if (m_uiProcess->state() != QProcess::NotRunning) {
        LOG_INFO("UI", "show-full-ui process is already running.");
    } else {
        LOG_INFO("UI", QString("Spawning linstack show-full-ui with WAYLAND_DISPLAY=%1...").arg(waylandDisplay));
        QProcessEnvironment uiEnv = QProcessEnvironment::systemEnvironment();
        uiEnv.insert("XDG_RUNTIME_DIR", runtimeDir);
        uiEnv.insert("WAYLAND_DISPLAY", waylandDisplay);
        uiEnv.insert("LINSTACK_WAYLAND_DISPLAY", waylandDisplay);
        m_uiProcess->setProcessEnvironment(uiEnv);
        PathResolver::configureProcess(m_uiProcess, QStringList() << "show-full-ui");
        m_uiProcess->start();
    }

    // Start 4-second retry timer if not already active and first frame not yet committed
    if (!m_hasFirstFrame) {
        if (!m_uiRetryTimer) {
            m_uiRetryTimer = new QTimer(this);
            connect(m_uiRetryTimer, &QTimer::timeout, this, &LinstackService::retryFullUi);
        }
        if (!m_uiRetryTimer->isActive()) {
            m_uiRetryTimer->start(4000);
        }
    }
}

void LinstackService::retryFullUi()
{
    if (m_hasFirstFrame) {
        m_uiRetryCount = 0;
        if (m_uiRetryTimer) m_uiRetryTimer->stop();
        if (m_bootWatchdogTimer) m_bootWatchdogTimer->stop();
        return;
    }

    if (m_sessionState != SessionState::Active && !isSessionRunning()) {
        return;
    }

    m_uiRetryCount++;
    if (!m_uiProcess || m_uiProcess->state() == QProcess::NotRunning) {
        LOG_INFO("UI", QString("Waiting for Android first surface frame (attempt %1)...").arg(m_uiRetryCount));
        launchFullUi();
    }
}

void LinstackService::handleBootWatchdogTimeout()
{
    if (m_hasFirstFrame || m_isStopping) {
        return;
    }
    LOG_WARN("Session", "150-second boot watchdog expired without Android UI frame (hung/already tracking session). Restarting session...");
    emit logMessage("Session", "Session hung for 150s without display. Restarting Android session...");
    m_wasAlreadyRunning = false;
    stopSession();
    QTimer::singleShot(1500, this, &LinstackService::startSession);
}

void LinstackService::stopSession()
{
    m_isStopping = true;
    m_wasAlreadyRunning = false;
    emit logMessage("Session", "Stopping LinStack session...");
    LOG_INFO("Session", "Stopping LinStack session...");
    setSessionState(SessionState::Stopping);

    stopBackgroundTimers();
    m_hasFirstFrame = false;

    terminateTransientProcesses(false);

    if (m_sessionProcess && m_sessionProcess->state() != QProcess::NotRunning) {
        m_sessionProcess->terminate();
        if (!m_sessionProcess->waitForFinished(1500)) {
            m_sessionProcess->kill();
            m_sessionProcess->waitForFinished(500);
        }
    }

    // Execute session stop synchronously to ensure Android session closes cleanly before app exit
    QProcess stopProc;
    PathResolver::configureProcess(&stopProc, QStringList() << "session" << "stop");
    stopProc.start();
    if (!stopProc.waitForFinished(5000)) {
        stopProc.kill();
        stopProc.waitForFinished(500);
    }

    setSessionState(SessionState::Idle);
    m_isStopping = false;
    emit logMessage("Session", "LinStack session stopped.");
    LOG_INFO("Session", "LinStack session stopped.");
}


void LinstackService::handleSessionProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    Q_UNUSED(exitStatus);
    if (m_isStopping || m_sessionState == SessionState::Stopping) return;
    emit logMessage("Session", QString("LinStack session process exited (code %1).").arg(exitCode));
    LOG_INFO("Session", QString("LinStack session process exited (code %1).").arg(exitCode));
    if (exitCode == 0 || isSessionRunning()) {
        LOG_INFO("Session", "Session process finished normally or session is active -> launching full UI.");
        setSessionState(SessionState::Active);
        launchFullUi();
    } else {
        setSessionState(SessionState::Terminated);
    }
}

void LinstackService::handleSessionProcessError(QProcess::ProcessError error)
{
    emit logMessage("Session", QString("LinStack process error: %1").arg(error));
    LOG_WARN("Session", QString("LinStack process error: %1").arg(error));
    setSessionState(SessionState::Failed);
    emit errorOccurred(ServiceError::LinstackSessionFailed,
                       "LinStack session process encountered an execution error.",
                       QStringList{"linstack log", "systemctl status linstack-container", "linstack session stop"});
}

void LinstackService::handleSessionStdout()
{
    if (!m_sessionProcess) return;
    const QString output = QString::fromUtf8(m_sessionProcess->readAllStandardOutput()).trimmed();
    if (!output.isEmpty()) {
        emit logMessage("LinStack [STDOUT]", output);
        LOG_INFO("Session[STDOUT]", output);
        if (output.contains("Android with user 0 is ready", Qt::CaseInsensitive) ||
            output.contains("Session started", Qt::CaseInsensitive) ||
            output.contains("Session is already running", Qt::CaseInsensitive)) {
            setSessionState(SessionState::Active);
            launchFullUi();
        }
    }
}

void LinstackService::handleSessionStderr()
{
    if (!m_sessionProcess) return;
    const QString err = QString::fromUtf8(m_sessionProcess->readAllStandardError()).trimmed();
    if (!err.isEmpty()) {
        emit logMessage("LinStack [STDERR]", err);
        LOG_WARN("Session[STDERR]", err);
        if (err.contains("Session is already running", Qt::CaseInsensitive) ||
            err.contains("Already tracking a session", Qt::CaseInsensitive)) {
            LOG_INFO("Session", "Session already running reported on stderr -> activating and launching full UI.");
            setSessionState(SessionState::Active);
            launchFullUi();
        }
    }
}

void LinstackService::refreshStatus()
{
    if (m_isStopping || m_sessionState == SessionState::Starting || m_sessionState == SessionState::Stopping) return;
    if (m_statusProcess && m_statusProcess->state() != QProcess::NotRunning) return;

    if (QFileInfo::exists("/run/systemd/system")) {
        QProcess sysChk;
        sysChk.start("systemctl", QStringList() << "is-active" << "--quiet" << "linstack-container.service");
        sysChk.waitForFinished(800);
        if (sysChk.exitCode() != 0) {
            setContainerState(ContainerState::Stopped);
            if (m_sessionState == SessionState::Active) {
                m_hasFirstFrame = false;
                setSessionState(SessionState::Idle);
            }
            return;
        }
    }

    // Check linstack status non-blocking
    auto *statusProc = new QProcess(this);
    m_statusProcess = statusProc;
    connect(statusProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, statusProc](int exitCode, QProcess::ExitStatus) {
        if (exitCode == 0) {
            const QString out = QString::fromUtf8(statusProc->readAllStandardOutput());
            static const QRegularExpression rxSessionRunning(QStringLiteral("Session:\\s+RUNNING"), QRegularExpression::CaseInsensitiveOption);
            static const QRegularExpression rxSessionStopped(QStringLiteral("Session:\\s+STOPPED"), QRegularExpression::CaseInsensitiveOption);
            static const QRegularExpression rxContainerRunning(QStringLiteral("Container:\\s+(RUNNING|FROZEN)"), QRegularExpression::CaseInsensitiveOption);
            static const QRegularExpression rxContainerStopped(QStringLiteral("Container:\\s+STOPPED"), QRegularExpression::CaseInsensitiveOption);

            if (rxSessionRunning.match(out).hasMatch()) {
                setSessionState(SessionState::Active);
            } else if (rxSessionStopped.match(out).hasMatch() && m_sessionState == SessionState::Active) {
                m_hasFirstFrame = false;
                setSessionState(SessionState::Idle);
            }

            if (rxContainerRunning.match(out).hasMatch()) {
                setContainerState(ContainerState::Running);
            } else if (rxContainerStopped.match(out).hasMatch()) {
                setContainerState(ContainerState::Stopped);
            }
        }
        statusProc->deleteLater();
    });
    PathResolver::configureProcess(statusProc, QStringList() << "status");
    statusProc->start();
}

// =========================================================================
// LinStack_Scripts Integration
// =========================================================================

void LinstackService::setScriptsPath(const QString &path)
{
    m_scriptsPath = path;
}

bool LinstackService::isScriptsInstalled() const
{
    return QFileInfo::exists(m_scriptsPath + "/main.py");
}

bool LinstackService::isScriptsVenvReady() const
{
    return isScriptsInstalled() && QFileInfo::exists(m_scriptsPath + "/venv/bin/python3");
}

bool LinstackService::isScriptOperationRunning() const
{
    return !m_activeScriptOp.isEmpty() ||
           (m_scriptProcess && m_scriptProcess->state() != QProcess::NotRunning) ||
           (m_venvProcess && m_venvProcess->state() != QProcess::NotRunning);
}

int LinstackService::detectAndroidSdk() const
{
    // 1. Check mounted rootfs build.prop (fast file read)
    const QStringList buildProps = {
        "/var/lib/linstack/rootfs/system/build.prop",
        "/var/lib/linstack/rootfs/system/system/build.prop"
    };
    for (const QString &bp : buildProps) {
        if (QFileInfo::exists(bp)) {
            QString sdkStr = readPropFromBuildProp(bp, {"ro.build.version.sdk", "ro.system.build.version.sdk"});
            bool ok = false;
            int sdk = sdkStr.toInt(&ok);
            if (ok && sdk > 0) {
                m_cachedDetectedSdk = sdk;
                QSettings("LinStack", "LinStack").setValue("container/detected_sdk", sdk);
                return sdk;
            }
            QString relStr = readPropFromBuildProp(bp, {"ro.build.version.release", "ro.system.build.version.release"});
            if (!relStr.isEmpty()) {
                int mapped = sdkFromReleaseString(relStr);
                if (mapped > 0) {
                    m_cachedDetectedSdk = mapped;
                    QSettings("LinStack", "LinStack").setValue("container/detected_sdk", mapped);
                    return mapped;
                }
            }
        }
    }

    // 2. If already cached in memory during this run (and session isn't freshly active without cache), return fast
    if (m_cachedDetectedSdk > 0) {
        return m_cachedDetectedSdk;
    }

    // 3. Query active container via linstack prop get (only when active to avoid blocking when stopped)
    if (m_sessionState == SessionState::Active) {
        QProcess proc;
        PathResolver::configureProcess(&proc, QStringList() << "prop" << "get" << "ro.build.version.sdk");
        proc.start();
        if (proc.waitForFinished(1200) && proc.exitCode() == 0) {
            QString out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
            bool ok = false;
            int sdk = out.toInt(&ok);
            if (ok && sdk > 0) {
                m_cachedDetectedSdk = sdk;
                QSettings("LinStack", "LinStack").setValue("container/detected_sdk", sdk);
                return sdk;
            }
        }
    }

    // 4. Inspect linstack.cfg (system_ota)
    QMap<QString, QString> cfg = readLinstackCfgSection("linstack");
    QString ota = cfg.value("system_ota").toLower();
    if (!ota.isEmpty() && ota != "none") {
        int otaSdk = 0;
        if (ota.contains("lineage-18") || ota.contains("android-11") || ota.contains("11.0")) otaSdk = 30;
        else if (ota.contains("lineage-19") || ota.contains("android-12") || ota.contains("12.0")) otaSdk = 32;
        else if (ota.contains("lineage-20") || ota.contains("android-13") || ota.contains("13.0")) otaSdk = 33;
        else if (ota.contains("lineage-21") || ota.contains("android-14") || ota.contains("14.0")) otaSdk = 34;
        else if (ota.contains("lineage-22") || ota.contains("android-15") || ota.contains("15.0")) otaSdk = 35;
        else if (ota.contains("lineage-23") || ota.contains("android-16") || ota.contains("16.0")) otaSdk = 36;
        else if (ota.contains("lineage-24") || ota.contains("android-17") || ota.contains("17.0")) otaSdk = 37;
        if (otaSdk > 0) {
            m_cachedDetectedSdk = otaSdk;
            return otaSdk;
        }
    }

    // 5. Cached value from last active session
    int cachedSdk = QSettings("LinStack", "LinStack").value("container/detected_sdk", 0).toInt();
    if (cachedSdk > 0) {
        m_cachedDetectedSdk = cachedSdk;
        return cachedSdk;
    }

    return 0;
}

QString LinstackService::detectAndroidVersion() const
{
    // 1. Check mounted rootfs build.prop
    const QStringList buildProps = {
        "/var/lib/linstack/rootfs/system/build.prop",
        "/var/lib/linstack/rootfs/system/system/build.prop"
    };
    for (const QString &bp : buildProps) {
        if (QFileInfo::exists(bp)) {
            QString rel = readPropFromBuildProp(bp, {"ro.build.version.release", "ro.system.build.version.release"});
            if (!rel.isEmpty()) {
                m_cachedDetectedVersion = rel;
                QSettings("LinStack", "LinStack").setValue("container/detected_version", rel);
                return rel;
            }
        }
    }

    if (!m_cachedDetectedVersion.isEmpty()) {
        return m_cachedDetectedVersion;
    }

    // 2. Query active container via linstack prop get
    if (m_sessionState == SessionState::Active) {
        QProcess proc;
        PathResolver::configureProcess(&proc, QStringList() << "prop" << "get" << "ro.build.version.release");
        proc.start();
        if (proc.waitForFinished(1200) && proc.exitCode() == 0) {
            QString out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
            if (!out.isEmpty() && out[0].isDigit()) {
                m_cachedDetectedVersion = out;
                QSettings("LinStack", "LinStack").setValue("container/detected_version", out);
                return out;
            }
        }
    }

    // 3. Map from detected SDK
    int sdk = detectAndroidSdk();
    if (sdk > 0) {
        QString mapped = releaseStringFromSdk(sdk);
        if (!mapped.isEmpty()) {
            m_cachedDetectedVersion = mapped;
            return mapped;
        }
    }

    // 4. Cached version from last active session
    QString cachedVer = QSettings("LinStack", "LinStack").value("container/detected_version").toString().trimmed();
    if (!cachedVer.isEmpty()) {
        m_cachedDetectedVersion = cachedVer;
        return cachedVer;
    }

    // 5. Default to Android 11 if indeterminate
    return "11";
}

QString LinstackService::scriptAndroidVersion() const
{
    int sdk = detectAndroidSdk();
    if (sdk >= 33) {
        return "13";
    }
    if (sdk >= 30 && sdk < 33) {
        return "11";
    }
    QString ver = detectAndroidVersion();
    bool ok = false;
    int major = ver.section('.', 0, 0).toInt(&ok);
    if (ok && major >= 13) {
        return "13";
    }
    return "11";
}

bool LinstackService::isScriptComponentInstalled(const QString &componentId) const
{
    const QString id = componentId.trimmed().toLower();
    const QString ovSys = "/var/lib/linstack/overlay/system";
    const QString ovVen = "/var/lib/linstack/overlay/vendor";
    const QMap<QString, QString> props = readLinstackCfgSection("properties");

    if (id == "gapps") {
        return QFileInfo::exists(ovSys + "/priv-app/Phonesky") ||
               QFileInfo::exists(ovSys + "/priv-app/PrebuiltGmsCore") ||
               QFileInfo::exists(ovSys + "/priv-app/GoogleServicesFramework") ||
               QFileInfo::exists(ovSys + "/product/priv-app/Phonesky") ||
               QFileInfo::exists(ovSys + "/product/priv-app/GmsCore") ||
               QFileInfo::exists(ovSys + "/system_ext/priv-app/GoogleServicesFramework");
    }
    if (id == "microg") {
        return QFileInfo::exists(ovSys + "/priv-app/MicroGGMSCore") ||
               QFileInfo::exists(ovSys + "/etc/init/microg.rc") ||
               QFileInfo::exists(ovSys + "/bin/npem");
    }
    if (id == "libndk") {
        return QFileInfo::exists(ovSys + "/etc/init/ndk_translation.rc") ||
               QFileInfo::exists(ovSys + "/lib64/libndk_translation.so") ||
               QFileInfo::exists(ovSys + "/lib/libndk_translation.so") ||
               props.value("ro.dalvik.vm.native.bridge").contains("libndk_translation");
    }
    if (id == "libhoudini") {
        return QFileInfo::exists(ovSys + "/etc/init/houdini.rc") ||
               QFileInfo::exists(ovSys + "/lib64/libhoudini.so") ||
               QFileInfo::exists(ovSys + "/lib/libhoudini.so") ||
               props.value("ro.dalvik.vm.native.bridge").contains("libhoudini");
    }
    if (id == "magisk") {
        return QFileInfo::exists(ovSys + "/etc/init/magisk");
    }
    if (id == "widevine") {
        return QFileInfo::exists(ovVen + "/lib64/libwvhidl.so") ||
               QFileInfo::exists(ovVen + "/lib/libwvhidl.so") ||
               QFileInfo::exists(ovVen + "/lib64/libwvaidl.so") ||
               QFileInfo::exists(ovVen + "/lib/libwvaidl.so") ||
               QFileInfo::exists(ovVen + "/bin/move_widevine_data.sh");
    }
    if (id == "smartdock") {
        return QFileInfo::exists(ovSys + "/priv-app/SmartDock") ||
               QFileInfo::exists(ovSys + "/etc/init/smartdock.rc") ||
               props.value("qemu.hw.mainkeys") == "1";
    }
    if (id == "fdroidpriv") {
        return QFileInfo::exists(ovSys + "/priv-app/F-DroidPrivilegedExtension/F-DroidPrivilegedExtension.apk") ||
               QFileInfo::exists(ovSys + "/priv-app/F-DroidPrivilegedExtension.apk") ||
               QFileInfo::exists(ovSys + "/app/F-Droid/F-Droid.apk") ||
               QFileInfo::exists(ovSys + "/etc/permissions/permissions_org.fdroid.fdroid.privileged.xml");
    }
    if (id == "nodataperm") {
        return QFileInfo::exists(ovSys + "/etc/nodataperm.sh") ||
               QFileInfo::exists(ovSys + "/etc/init/nodataperm.rc");
    }
    if (id == "hidestatusbar") {
        return QFileInfo::exists(ovSys + "/product/overlay/hidestatusbar.apk");
    }
    return false;
}

QString LinstackService::findPythonInterpreter() const
{
    // Check for virtualenv python first
    QString venvPython = m_scriptsPath + "/venv/bin/python3";
    if (QFileInfo::exists(venvPython)) {
        return venvPython;
    }
    return PathResolver::resolvePython3();
}

void LinstackService::installScriptsEnvironment()
{
    const QString opName = QStringLiteral("Setup LinStack Scripts Environment");
    if (isScriptOperationRunning()) {
        emit scriptOperationFinished(opName, false, "Another script operation is already active.");
        return;
    }

    m_activeScriptOp = opName;
    emit scriptOperationStarted(opName);
    emit scriptOperationProgress(opName, 10, "Locating bundled LinStack_Scripts...");

    // Re-resolve candidate script dirs if current path is invalid
    if (!isScriptsInstalled()) {
        QString appDir = QCoreApplication::applicationDirPath();
        QStringList candidateDirs = {
            appDir + "/LinStack_Scripts",
            appDir + "/../LinStack_Scripts",
            appDir + "/../../LinStack_Scripts",
            QDir::currentPath() + "/LinStack_Scripts",
            "/opt/linstack/LinStack_Scripts",
            PathResolver::userDataDir() + "/LinStack_Scripts"
        };
        for (const QString &d : candidateDirs) {
            if (QFileInfo::exists(d + "/main.py")) {
                m_scriptsPath = QDir::cleanPath(d);
                break;
            }
        }
    }

    if (!isScriptsInstalled()) {
        m_activeScriptOp.clear();
        emit scriptOperationFinished(opName, false,
            QString("Bundled LinStack_Scripts directory not found (checked relative paths and /opt/linstack/LinStack_Scripts)."));
        return;
    }

    emit scriptOperationProgress(opName, 30, "Configuring Python virtualenv & dependencies...");

    m_venvProcess = new QProcess(this);
    m_venvProcess->setWorkingDirectory(m_scriptsPath);

    bool needsRoot = !QFileInfo(m_scriptsPath).isWritable();
    QString pkexec = QStandardPaths::findExecutable("pkexec");

    QString setupCmd = QString("cd \"%1\" && python3 -m venv venv && ./venv/bin/pip install -r requirements.txt")
                       .arg(m_scriptsPath);

    connect(m_venvProcess, &QProcess::errorOccurred, this, [this, opName](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart && m_venvProcess) {
            QProcess *proc = m_venvProcess;
            m_venvProcess = nullptr;
            m_activeScriptOp.clear();
            emit scriptOperationProgress(opName, 0, "Failed to start setup");
            emit scriptOperationFinished(opName, false, "Failed to launch Python virtualenv setup process.");
            proc->deleteLater();
        }
    });

    connect(m_venvProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, opName](int venvExit, QProcess::ExitStatus) {
        QProcess *proc = m_venvProcess;
        m_venvProcess = nullptr;
        m_activeScriptOp.clear();
        if (venvExit == 0) {
            emit scriptOperationProgress(opName, 100, "Ready");
            emit scriptOperationFinished(opName, true, "LinStack_Scripts environment configured successfully.");
        } else if (venvExit == 126 || venvExit == 127) {
            emit scriptOperationFinished(opName, false, "Privilege authorization was cancelled or failed.");
        } else {
            emit scriptOperationFinished(opName, false, "Failed to initialize Python virtualenv or install requirements.");
        }
        if (proc) proc->deleteLater();
    });

    if (needsRoot && !pkexec.isEmpty()) {
        m_venvProcess->start(pkexec, QStringList() << "sh" << "-c" << setupCmd);
    } else {
        m_venvProcess->start("/bin/bash", QStringList() << "-c" << setupCmd);
    }
}

void LinstackService::executeScriptCommand(const QString &operationName, const QStringList &scriptArgs)
{
    if (isScriptOperationRunning()) {
        emit scriptOperationFinished(operationName, false, "Another script operation is already active.");
        return;
    }

    if (!isScriptsInstalled()) {
        emit errorOccurred(ServiceError::LinstackScriptsNotFound,
                           "LinStack_Scripts not found.",
                           QStringList{QString("Ensure LinStack_Scripts is present at %1 or /opt/linstack/LinStack_Scripts").arg(m_scriptsPath)});
        emit scriptOperationFinished(operationName, false, "LinStack_Scripts directory not found.");
        return;
    }

    m_activeScriptOp = operationName;
    emit scriptOperationStarted(operationName);

    QStringList finalScriptArgs = scriptArgs;
    if (!finalScriptArgs.contains("-a") && !finalScriptArgs.contains("--android-version")) {
        finalScriptArgs.prepend(scriptAndroidVersion());
        finalScriptArgs.prepend("-a");
    }

    const bool modifiesOverlay = scriptArgs.contains("install") ||
                                 scriptArgs.contains("remove") ||
                                 scriptArgs.contains("uninstall") ||
                                 scriptArgs.contains("hack");

    m_restartSessionAfterScript = false;
    if (modifiesOverlay &&
        (m_sessionState == SessionState::Active ||
         m_sessionState == SessionState::Starting ||
         isSessionRunning())) {
        emit scriptOperationProgress(operationName, 5, "Stopping active container session for clean overlay modification...");
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        LOG_INFO("Scripts", QString("Stopping active session before %1").arg(operationName));
        m_restartSessionAfterScript = true;
        stopSession();
        if (isSessionRunning()) {
            stopContainerServiceSync(5000);
        }
    }

    emit scriptOperationProgress(operationName, 12, "Starting privileged script execution...");

    m_scriptProcess = new QProcess(this);
    m_scriptProcess->setWorkingDirectory(m_scriptsPath);

    QString pythonBin = findPythonInterpreter();
    QString scriptMain = m_scriptsPath + "/main.py";
    QString pkexec = QStandardPaths::findExecutable("pkexec");

    QString executable;
    QStringList fullArgs;

    if (!pkexec.isEmpty()) {
        executable = pkexec;
        fullArgs << pythonBin << scriptMain << finalScriptArgs;
    } else {
        executable = pythonBin;
        fullArgs << scriptMain << finalScriptArgs;
    }

    connect(m_scriptProcess, &QProcess::readyReadStandardOutput, this, [this]() {
        if (!m_scriptProcess) return;
        QString text = QString::fromUtf8(m_scriptProcess->readAllStandardOutput()).trimmed();
        if (text.isEmpty()) return;
        emit logMessage(m_activeScriptOp, text);

        int percent = 35;
        if (text.contains("Downloading", Qt::CaseInsensitive)) percent = 45;
        if (text.contains("Extracting", Qt::CaseInsensitive)) percent = 70;
        if (text.contains("Installing", Qt::CaseInsensitive) || text.contains("Copying", Qt::CaseInsensitive) || text.contains("Patching", Qt::CaseInsensitive)) percent = 85;
        if (text.contains("finished", Qt::CaseInsensitive) || text.contains("Done", Qt::CaseInsensitive)) percent = 98;

        emit scriptOperationProgress(m_activeScriptOp, percent, text.section('\n', -1).left(70));
    });

    connect(m_scriptProcess, &QProcess::readyReadStandardError, this, [this]() {
        if (!m_scriptProcess) return;
        QString err = QString::fromUtf8(m_scriptProcess->readAllStandardError()).trimmed();
        if (!err.isEmpty()) {
            emit logMessage(m_activeScriptOp + " [Error]", err);
        }
    });

    connect(m_scriptProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart && m_scriptProcess) {
            QProcess *proc = m_scriptProcess;
            QString op = m_activeScriptOp;
            m_scriptProcess = nullptr;
            m_activeScriptOp.clear();
            if (m_statusPollTimer && !m_statusPollTimer->isActive()) m_statusPollTimer->start();
            if (m_adbBridgeEnabled && m_adbPollTimer && !m_adbPollTimer->isActive()) m_adbPollTimer->start();

            emit scriptOperationProgress(op, 0, "Failed to start");
            emit scriptOperationFinished(op, false, QString("%1 failed to start privileged script process.").arg(op));

            if (m_restartSessionAfterScript) {
                m_restartSessionAfterScript = false;
                emit waylandCompositorRestartRequested();
                QTimer::singleShot(1200, this, &LinstackService::startSession);
            }
            proc->deleteLater();
        }
    });

    connect(m_scriptProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this](int exitCode, QProcess::ExitStatus) {
        QProcess *proc = m_scriptProcess;
        QString op = m_activeScriptOp;
        m_scriptProcess = nullptr;
        m_activeScriptOp.clear();

        bool success = (exitCode == 0);
        if (m_statusPollTimer && !m_statusPollTimer->isActive()) {
            m_statusPollTimer->start();
        }
        if (m_adbBridgeEnabled && m_adbPollTimer && !m_adbPollTimer->isActive()) {
            m_adbPollTimer->start();
        }

        QString details;
        if (success) {
            details = QString("%1 finished successfully.").arg(op);
        } else if (exitCode == 126 || exitCode == 127) {
            details = QString("%1 cancelled: privilege authorization was dismissed or failed.").arg(op);
        } else {
            details = QString("%1 exited with error code %2.").arg(op).arg(exitCode);
        }

        emit scriptOperationProgress(op, success ? 100 : 0, success ? "Completed" : "Failed");
        emit scriptOperationFinished(op, success, details);

        if (m_restartSessionAfterScript) {
            m_restartSessionAfterScript = false;
            emit waylandCompositorRestartRequested();
            QTimer::singleShot(1200, this, &LinstackService::startSession);
        }

        if (proc) proc->deleteLater();
    });

    m_scriptProcess->start(executable, fullArgs);
}

void LinstackService::installScriptComponent(const QString &id)
{
    executeScriptCommand(QString("Install %1").arg(id), QStringList() << "install" << id);
}

void LinstackService::uninstallScriptComponent(const QString &id)
{
    executeScriptCommand(QString("Uninstall %1").arg(id), QStringList() << "remove" << id);
}

void LinstackService::applyHackComponent(const QString &id)
{
    executeScriptCommand(QString("Apply Hack: %1").arg(id), QStringList() << "hack" << id);
}

void LinstackService::fetchGoogleDeviceId()
{
    if (m_deviceIdProcess && m_deviceIdProcess->state() != QProcess::NotRunning) {
        emit googleDeviceIdFetched(false, "Device ID fetch is already in progress.");
        return;
    }

    if (!isScriptsInstalled()) {
        emit googleDeviceIdFetched(false, "LinStack_Scripts directory not found.");
        return;
    }

    if (m_sessionState != SessionState::Active && !isSessionRunning()) {
        emit googleDeviceIdFetched(false, "LinStack session is currently stopped. Please start the Android session (with GApps installed) before fetching Google Device ID.");
        return;
    }

    m_deviceIdProcess = new QProcess(this);
    m_deviceIdProcess->setWorkingDirectory(m_scriptsPath);

    QString pythonBin = findPythonInterpreter();
    QString scriptMain = m_scriptsPath + "/main.py";
    QString pkexec = QStandardPaths::findExecutable("pkexec");

    QString executable;
    QStringList fullArgs;
    if (!pkexec.isEmpty()) {
        executable = pkexec;
        fullArgs << pythonBin << scriptMain << "certified";
    } else {
        executable = pythonBin;
        fullArgs << scriptMain << "certified";
    }

    connect(m_deviceIdProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart && m_deviceIdProcess) {
            QProcess *proc = m_deviceIdProcess;
            m_deviceIdProcess = nullptr;
            emit googleDeviceIdFetched(false, "Failed to start Device ID lookup process.");
            proc->deleteLater();
        }
    });

    connect(m_deviceIdProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this](int exitCode, QProcess::ExitStatus) {
        QProcess *proc = m_deviceIdProcess;
        QString out = proc ? QString::fromUtf8(proc->readAllStandardOutput()).trimmed() : QString();
        QString err = proc ? QString::fromUtf8(proc->readAllStandardError()).trimmed() : QString();

        m_deviceIdProcess = nullptr;
        if (proc) proc->deleteLater();

        if (exitCode == 0) {
            QString parsedId;
            const QStringList lines = out.split('\n', Qt::SkipEmptyParts);
            for (const QString &rawLine : lines) {
                QString line = rawLine.trimmed();
                if (line.startsWith("^") || line.contains("google.com/android/uncertified") || line.startsWith("Login")) {
                    continue;
                }
                bool validHexOrNum = (line.length() >= 8);
                for (QChar ch : line) {
                    if (!ch.isDigit() && !(ch >= 'a' && ch <= 'f') && !(ch >= 'A' && ch <= 'F')) {
                        validHexOrNum = false;
                        break;
                    }
                }
                if (validHexOrNum) {
                    parsedId = line;
                    break;
                }
            }
            if (!parsedId.isEmpty()) {
                emit googleDeviceIdFetched(true, parsedId);
            } else {
                emit googleDeviceIdFetched(false, out.isEmpty() ? "Could not parse Google Device ID. Ensure GApps is installed and container is running." : out);
            }
        } else if (exitCode == 126 || exitCode == 127) {
            emit googleDeviceIdFetched(false, "Privilege authorization was cancelled or failed.");
        } else {
            QString msg = err.isEmpty() ? out : err;
            if (msg.isEmpty()) {
                msg = QString("Failed to retrieve Device ID (exit code %1). Ensure LinStack is running and GApps is installed.").arg(exitCode);
            }
            emit googleDeviceIdFetched(false, msg);
        }
    });

    m_deviceIdProcess->start(executable, fullArgs);
}

void LinstackService::installGApps()
{
    installScriptComponent("gapps");
}

void LinstackService::installLibndk()
{
    installScriptComponent("libndk");
}

void LinstackService::installLibhoudini()
{
    installScriptComponent("libhoudini");
}

QList<DeviceProfileInfo> LinstackService::predefinedProfiles() const
{
    return m_profiles.values();
}

void LinstackService::applyDeviceProfileByName(const QString &profileName)
{
    for (const auto &prof : m_profiles) {
        if (prof.displayName.contains(profileName, Qt::CaseInsensitive) ||
            prof.model.compare(profileName, Qt::CaseInsensitive) == 0) {
            applyDeviceProfile(prof);
            return;
        }
    }
    emit logMessage("DeviceProfile", QString("Profile '%1' not found, applying default ROG Phone 5 profile.").arg(profileName));
    applyDeviceProfile(m_profiles.value("ROG Phone 5"));
}

void LinstackService::applyDeviceProfile(const DeviceProfileInfo &profile)
{
    emit scriptOperationStarted(QString("Apply Device Profile: %1").arg(profile.displayName));
    emit logMessage("DeviceProfile", QString("Configuring device fingerprint for %1 (%2 FPS unlocked)").arg(profile.displayName).arg(profile.maxSupportedFps));

    // Execute linstack prop set commands
    struct PropEntry { QString key; QString val; };
    QList<PropEntry> props = {
        {"ro.product.manufacturer", profile.manufacturer},
        {"ro.product.brand", profile.brand},
        {"ro.product.model", profile.model},
        {"ro.product.device", profile.device},
        {"ro.build.fingerprint", profile.fingerprint}
    };

    for (const auto &p : props) {
        PathResolver::startDetachedLinstack(QStringList() << "prop" << "set" << p.key << p.val);
    }

    emit scriptOperationFinished(QString("Apply Device Profile: %1").arg(profile.displayName),
                                 true,
                                 QString("Spoofed device properties to %1. Restart container to apply.").arg(profile.model));
}

// =========================================================================
// ADB Socket Connection Handler & APK Installation (127.0.0.1:5555)
// =========================================================================

void LinstackService::setAdbBridgeEnabled(bool enabled)
{
    m_adbBridgeEnabled = enabled;
    if (enabled) {
        if (!m_adbPollTimer->isActive()) {
            m_adbPollTimer->start();
            checkAdbConnection();
        }
    } else {
        if (m_adbPollTimer->isActive()) {
            m_adbPollTimer->stop();
        }
        if (m_adbSocket && m_adbSocket->state() != QAbstractSocket::UnconnectedState) {
            m_adbSocket->abort();
        }
        if (m_adbConnected) {
            m_adbConnected = false;
            emit adbConnectionStatusChanged(false);
            emit logMessage("ADB", "ADB debugging bridge stopped.");
        }
    }
}

void LinstackService::checkAdbConnection()
{
    QString targetIp = "192.168.245.2";
    QFile leaseFile("/var/lib/misc/dnsmasq.linstack0.leases");
    if (leaseFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QString content = QString::fromUtf8(leaseFile.readAll());
        QRegularExpression rx("(\\d{1,3}\\.\\d{1,3}\\.\\d{1,3}\\.\\d{1,3})");
        auto match = rx.match(content);
        if (match.hasMatch()) {
            targetIp = match.captured(1);
        }
    }
    if (m_adbSocket->state() == QAbstractSocket::UnconnectedState) {
        m_adbSocket->connectToHost(targetIp, 5555);
    }
}

void LinstackService::handleAdbSocketConnected()
{
    QString peerIp = m_adbSocket->peerAddress().toString();
    if (peerIp.isEmpty()) peerIp = "192.168.245.2";
    if (!m_adbConnected) {
        m_adbConnected = true;
        emit adbConnectionStatusChanged(true);
        emit logMessage("ADB", QString("Established ADB connection to %1:5555").arg(peerIp));

        auto *proc = new QProcess(this);
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                proc, &QProcess::deleteLater);
        proc->start("adb", QStringList() << "connect" << (peerIp + ":5555"));
    }
    m_adbSocket->disconnectFromHost();
}

void LinstackService::handleAdbSocketError()
{
    if (m_adbConnected) {
        m_adbConnected = false;
        emit adbConnectionStatusChanged(false);
        emit logMessage("ADB", "ADB socket connection to 127.0.0.1:5555 disconnected.");
    }
}

void LinstackService::sendAndroidKeyEvent(int androidKeyCode)
{
    auto *proc = new QProcess(this);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            proc, &QProcess::deleteLater);

    QString cmd = QString("adb connect 127.0.0.1:5555 >/dev/null 2>&1; adb -s 127.0.0.1:5555 shell input keyevent %1").arg(androidKeyCode);
    proc->start("/bin/sh", QStringList() << "-c" << cmd);
}

void LinstackService::installApk(const QString &apkFilePath)
{
    QFileInfo fi(apkFilePath);
    if (!fi.exists() || !fi.isReadable()) {
        emit apkInstallFinished(apkFilePath, false, "APK file does not exist or cannot be read.");
        return;
    }

    if (!apkFilePath.endsWith(".apk", Qt::CaseInsensitive)) {
        emit apkInstallFinished(apkFilePath, false, "Selected file is not an Android Package (.apk).");
        return;
    }

    emit apkInstallStarted(apkFilePath);
    emit logMessage("LinStack Install", QString("Preparing installation for: %1 (%2 MB)")
                    .arg(fi.fileName()).arg(fi.size() / (1024.0 * 1024.0), 0, 'f', 1));

    executeInstallProcess(apkFilePath);
}

void LinstackService::executeInstallProcess(const QString &apkPath)
{
    auto *proc = new QProcess(this);
    QString fileName = QFileInfo(apkPath).fileName();

    connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc, apkPath, fileName]() {
        QString text = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        if (!text.isEmpty()) {
            emit logMessage("LinStack Install", text);
            emit apkInstallProgress(apkPath, 60, text.left(60));
        }
    });

    connect(proc, &QProcess::readyReadStandardError, this, [this, proc, fileName]() {
        QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
        if (!err.isEmpty()) {
            emit logMessage("LinStack Install [STDERR]", QString("[%1]: %2").arg(fileName).arg(err));
        }
    });

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, proc, apkPath, fileName](int exitCode, QProcess::ExitStatus) {
        QString fullOutput = (proc->readAllStandardOutput() + " " + proc->readAllStandardError()).trimmed();
        bool success = (exitCode == 0) && !fullOutput.contains("ERROR", Qt::CaseInsensitive) && !fullOutput.contains("Failed", Qt::CaseInsensitive);

        if (success) {
            emit apkInstallProgress(apkPath, 100, "Installed Successfully");
            emit apkInstallFinished(apkPath, true, QString("Package %1 installed successfully via LinStack.").arg(fileName));
            emit logMessage("LinStack Install", QString("Successfully installed %1 via native linstack app install.").arg(fileName));
        } else {
            QString errorMsg = fullOutput.isEmpty() ? QString("Process exited with code %1").arg(exitCode) : fullOutput;
            emit apkInstallFinished(apkPath, false, errorMsg);
            emit errorOccurred(ServiceError::AdbInstallFailed,
                               QString("Failed to install %1: %2").arg(fileName).arg(errorMsg),
                               QStringList{ QString("linstack app install \"%1\"").arg(apkPath) });
        }
        proc->deleteLater();
    });

    // Native installation via linstack app install resolved through PathResolver
    // Passing arguments as QStringList safely preserves filepaths containing spaces
    PathResolver::configureProcess(proc, QStringList() << "app" << "install" << apkPath);

    // Ensure session environment variables (XDG_RUNTIME_DIR, WAYLAND_DISPLAY) are active
    QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtimeDir.isEmpty()) runtimeDir = "/tmp";
    const QString waylandDisplay = waylandDisplayName();
    QProcessEnvironment env = proc->processEnvironment();
    env.insert("XDG_RUNTIME_DIR", runtimeDir);
    env.insert("WAYLAND_DISPLAY", waylandDisplay);
    env.insert("LINSTACK_WAYLAND_DISPLAY", waylandDisplay);
    proc->setProcessEnvironment(env);

    proc->start();
}
