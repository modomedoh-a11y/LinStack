/*
 * LinStack - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y) <httpsgithub.com/modomedoh-a11y/LinStack/modomedoh-a11y/LinStack>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "MainWindow.h"
#include "TitleBar.h"
#include "SideToolBar.h"
#include "AndroidCanvas.h"
#include "SettingsDialog.h"
#include "InitializationDialog.h"
#include "LinstackService.h"
#include "UInputTouchBridge.h"
#include "KeymapperOverlay.h"
#include "SelfHealingManager.h"
#include "Logger.h"
#include "Theme.h"
#include "AspectRatioWindow.h"
#include "PathResolver.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QCloseEvent>
#include <QFileDialog>
#include <QStandardPaths>
#include <QDir>
#include <QDateTime>
#include <QMessageBox>
#include <QPainter>
#include <QWindow>
#include <QScreen>
#include <QApplication>
#include <QSettings>
#include <QFileInfo>
#include <QUrl>
#include <QProcess>
#include <functional>
#include <unistd.h>

namespace {
QSize resolveConfiguredResolution(QScreen *scr) {
    QSize nativeScr(1920, 1080);
    if (scr && scr->size().width() > 0 && scr->size().height() > 0) {
        nativeScr = scr->size();
    }
    QSettings s("LinStack", "LinStack");
    QString res = s.value("display/resolution", "").toString().trimmed();
    if (res.isEmpty() || res.startsWith("Native (")) {
        return nativeScr;
    }
    if (res == "Custom") {
        int cw = s.value("display/custom_width", nativeScr.width()).toInt();
        int ch = s.value("display/custom_height", nativeScr.height()).toInt();
        if (cw >= 320 && ch >= 240) return QSize(cw, ch);
        return nativeScr;
    }
    QStringList parts = res.split(" x ", Qt::SkipEmptyParts);
    if (parts.size() >= 2) {
        bool okW = false, okH = false;
        int w = parts[0].trimmed().toInt(&okW);
        int h = parts[1].trimmed().section(' ', 0, 0).toInt(&okH);
        if (okW && okH && w > 0 && h > 0) {
            return QSize(w, h);
        }
    }
    return nativeScr;
}

int resolveConfiguredDpi() {
    QSettings s("LinStack", "LinStack");
    int d = s.value("display/dpi", 320).toInt();
    return qBound(120, d, 640);
}

void applyAndroidDpiProperties(int dpiVal) {
    QString dpiStr = QString::number(qBound(120, dpiVal, 640));
    qputenv("GRID_UNIT_PX", QByteArray::number(qMax(1, qRound(dpiVal / 20.0))));
    PathResolver::startDetachedLinstack(QStringList() << "prop" << "set" << "persist.linstack.lcd_density" << dpiStr);
    PathResolver::startDetachedLinstack(QStringList() << "prop" << "set" << "persist.waydroid.lcd_density" << dpiStr);
}
} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setMouseTracking(true);
    setAttribute(Qt::WA_Hover, true);

    setStyleSheet(Theme::cyberEmeraldStyleSheet());

    setupUi();
    qApp->installEventFilter(this);

    QSize scrSize(1440, 900);
    QRect availRect(0, 0, 1440, 900);
    if (QScreen *scr = screen() ? screen() : QGuiApplication::primaryScreen()) {
        if (scr->size().width() > 0 && scr->size().height() > 0) {
            scrSize = scr->size();
        }
        availRect = scr->availableGeometry();
    }

    // Read actual dimensions of side and top toolbars plus 2px outer border
    const int sideW = (m_sideToolBar && m_sideToolBar->width() > 0) ? m_sideToolBar->width() : 46;
    const int topH  = (m_titleBar && m_titleBar->height() > 0) ? m_titleBar->height() : 48;
    const int chromeW = sideW + 2;
    const int chromeH = topH + 2;
    QSize initTargetRes = resolveConfiguredResolution(screen() ? screen() : QGuiApplication::primaryScreen());
    const double scrAr = static_cast<double>(initTargetRes.width()) / static_cast<double>(initTargetRes.height());

    // 1. Minimum window size = half of user screen dimensions (1/2) for net viewport + toolbars
    int minNetW = scrSize.width() / 2;
    int minNetH = qRound(minNetW / scrAr);
    setMinimumSize(minNetW + chromeW, minNetH + chromeH);

    // 2. Initial startup size = two-thirds of user screen dimensions (2/3) matching target aspect ratio
    int targetNetW = (scrSize.width() * 2) / 3;
    int targetNetH = qRound(targetNetW / scrAr);

    // Ensure (net viewport + toolbars) fits within desktop available geometry to avoid WM clamping
    int maxAllowedNetW = availRect.width() - chromeW;
    int maxAllowedNetH = availRect.height() - chromeH;
    if (targetNetW > maxAllowedNetW) {
        targetNetW = maxAllowedNetW;
        targetNetH = qRound(targetNetW / scrAr);
    }
    if (targetNetH > maxAllowedNetH) {
        targetNetH = maxAllowedNetH;
        targetNetW = qRound(targetNetH * scrAr);
    }

    // Total window size = net Android dimensions + top and side toolbars
    int targetW = targetNetW + chromeW;
    int targetH = targetNetH + chromeH;

    resize(targetW, targetH);

    QTimer::singleShot(50, this, [this, scrSize, scrAr, availRect]() {
        if (!isFullScreen() && !isMaximized()) {
            // Re-read actual dimensions after layout pass for pixel-accurate geometry
            int realChromeW = (m_sideToolBar ? m_sideToolBar->width() : 46) + 2;
            int realChromeH = (m_titleBar ? m_titleBar->height() : 48) + 2;

            int minW = scrSize.width() / 2;
            int minH = qRound(minW / scrAr);
            setMinimumSize(minW + realChromeW, minH + realChromeH);

            QSettings s("LinStack", "LinStack");
            bool rememberGeom = s.value("preferences/remember_geometry", true).toBool();
            bool wasFullScreen = s.value("window/fullscreen", false).toBool();
            QRect savedRect = s.value("window/geometry").toRect();

            if (rememberGeom && wasFullScreen) {
                if (savedRect.isValid()) {
                    resize(savedRect.size());
                }
                if (m_titleBar) m_titleBar->hide();
                if (m_sideToolBar) m_sideToolBar->hide();
                showFullScreen();
                LOG_INFO("UI", "Restored saved fullscreen window state.");
                return;
            }

            if (rememberGeom && savedRect.isValid() &&
                savedRect.width() >= (minW + realChromeW) &&
                savedRect.height() >= (minH + realChromeH)) {
                QRect clampedRect = savedRect;
                if (clampedRect.width() > availRect.width()) clampedRect.setWidth(availRect.width());
                if (clampedRect.height() > availRect.height()) clampedRect.setHeight(availRect.height());

                // Enforce current configured aspect ratio on the net viewport to prevent black bars
                int netW = clampedRect.width() - realChromeW;
                int netH = qRound(netW / scrAr);
                if (netH + realChromeH > availRect.height()) {
                    netH = availRect.height() - realChromeH;
                    netW = qRound(netH * scrAr);
                }
                clampedRect.setWidth(netW + realChromeW);
                clampedRect.setHeight(netH + realChromeH);

                if (!availRect.intersects(clampedRect)) {
                    clampedRect.moveCenter(availRect.center());
                }
                setGeometry(clampedRect);
                LOG_INFO("UI", QString("Restored saved window geometry: %1x%2 at (%3,%4)")
                    .arg(clampedRect.width()).arg(clampedRect.height()).arg(clampedRect.x()).arg(clampedRect.y()));
                return;
            }

            int netW = (scrSize.width() * 2) / 3;
            int netH = qRound(netW / scrAr);

            int maxNetW = availRect.width() - realChromeW;
            int maxNetH = availRect.height() - realChromeH;
            if (netW > maxNetW) { netW = maxNetW; netH = qRound(netW / scrAr); }
            if (netH > maxNetH) { netH = maxNetH; netW = qRound(netH * scrAr); }

            int finalW = netW + realChromeW;
            int finalH = netH + realChromeH;

            resize(finalW, finalH);
            move(availRect.x() + (availRect.width() - finalW) / 2,
                 availRect.y() + (availRect.height() - finalH) / 2);
            LOG_INFO("UI", QString("Startup window size enforced: %1x%2 (Android Viewport: %3x%4 | Chrome: %5x%6)")
                .arg(finalW).arg(finalH).arg(netW).arg(netH).arg(realChromeW).arg(realChromeH));
        }
    });
}

MainWindow::~MainWindow()
{
    qApp->removeEventFilter(this);
    if (m_service) {
        delete m_service;
        m_service = nullptr;
    }
}

void MainWindow::adjustWindowToAspectRatio(int targetW, int targetH)
{
    if (targetW <= 0 || targetH <= 0) return;

    QScreen *scr = screen() ? screen() : QGuiApplication::primaryScreen();
    QSize scrSize = scr ? scr->size() : QSize(1440, 900);
    QRect availRect = scr ? scr->availableGeometry() : QRect(0, 0, 1440, 900);

    int chromeW = (m_sideToolBar ? m_sideToolBar->width() : 32) + 2;
    int chromeH = (m_titleBar ? m_titleBar->height() : 32) + 2;
    double ar = static_cast<double>(targetW) / static_cast<double>(targetH);

    int minNetW = scrSize.width() / 2;
    int minNetH = qRound(minNetW / ar);
    setMinimumSize(minNetW + chromeW, minNetH + chromeH);

    if (isFullScreen() || isMaximized()) return;

    int curNetW = qMax(minNetW, width() - chromeW);
    int newNetW = curNetW;
    int newNetH = qRound(newNetW / ar);

    int maxNetW = availRect.width() - chromeW;
    int maxNetH = availRect.height() - chromeH;
    if (newNetW > maxNetW) {
        newNetW = maxNetW;
        newNetH = qRound(newNetW / ar);
    }
    if (newNetH > maxNetH) {
        newNetH = maxNetH;
        newNetW = qRound(newNetH * ar);
    }

    int finalW = newNetW + chromeW;
    int finalH = newNetH + chromeH;
    QPoint center = geometry().center();
    QRect newGeom(0, 0, finalW, finalH);
    newGeom.moveCenter(center);
    if (newGeom.left() < availRect.left()) newGeom.moveLeft(availRect.left());
    if (newGeom.top() < availRect.top()) newGeom.moveTop(availRect.top());
    if (newGeom.right() > availRect.right()) newGeom.moveRight(availRect.right());
    if (newGeom.bottom() > availRect.bottom()) newGeom.moveBottom(availRect.bottom());
    setGeometry(newGeom);
}

QSize MainWindow::calculateNetViewportSize() const
{
    int topBarHeight = m_titleBar ? m_titleBar->height() : 48;
    int sideBarWidth = m_sideToolBar ? m_sideToolBar->width() : 46;
    // Account for central container border (1px on left/right/top/bottom)
    int netW = width() - sideBarWidth - 2;
    int netH = height() - topBarHeight - 2;
    if (netW <= 0) netW = 1280;
    if (netH <= 0) netH = 720;
    return QSize(netW, netH);
}

void MainWindow::setupUi()
{
    // Central container widget
    auto *centralContainer = new QWidget(this);
    centralContainer->setObjectName("centralContainer");
    centralContainer->setMouseTracking(true);
    centralContainer->setAttribute(Qt::WA_Hover, true);
    centralContainer->setStyleSheet(
        "#centralContainer {"
        "  background-color: #0B0F19;"
        "  border: 1px solid #1F2937;"
        "}"
    );

    auto *mainLayout = new QVBoxLayout(centralContainer);
    mainLayout->setContentsMargins(1, 1, 1, 1);
    mainLayout->setSpacing(0);

    // 1. Top Cyber TitleBar + Keymapper Top Dock Replacement
    m_titleBar = new TitleBar(centralContainer);
    mainLayout->addWidget(m_titleBar);

    m_keymapperTopDock = new QWidget(centralContainer);
    m_keymapperTopDock->setFixedHeight(36);
    m_keymapperTopDock->setStyleSheet("background-color: #111827; border-bottom: 1px solid #10B981;");
    auto *topDockLay = new QHBoxLayout(m_keymapperTopDock);
    topDockLay->setContentsMargins(8, 2, 8, 2);
    topDockLay->setSpacing(4);
    m_keymapperTopDock->hide();
    mainLayout->addWidget(m_keymapperTopDock);

    // 2. Middle Content Layout: Canvas + External Controls Panel + Side Toolbar
    auto *contentWidget = new QWidget(centralContainer);
    auto *contentLayout = new QHBoxLayout(contentWidget);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);

    // Center Android Canvas Container
    m_canvas = new AndroidCanvas(contentWidget);
    contentLayout->addWidget(m_canvas, 1);

    // External Keymapper Controls Panel (outside Android viewport)
    m_keymapperControlsPanel = new QWidget(contentWidget);
    m_keymapperControlsPanel->setFixedWidth(128);
    m_keymapperControlsPanel->setStyleSheet("background-color: #0D121D; border-left: 1px solid #1F2937;");
    auto *extCtrlLay = new QVBoxLayout(m_keymapperControlsPanel);
    extCtrlLay->setContentsMargins(6, 6, 6, 6);
    extCtrlLay->setSpacing(4);
    m_keymapperControlsPanel->hide();
    contentLayout->addWidget(m_keymapperControlsPanel);

    // Right Side Toolbar (MSI App Player layout)
    m_sideToolBar = new SideToolBar(contentWidget);
    contentLayout->addWidget(m_sideToolBar);

    mainLayout->addWidget(contentWidget, 1);

    setCentralWidget(centralContainer);

    // --- TitleBar Connections ---
    connect(m_titleBar, &TitleBar::minimizeRequested, this, &MainWindow::showMinimized);
    connect(m_titleBar, &TitleBar::maximizeRequested, this, &MainWindow::handleMaximizeToggle);
    connect(m_titleBar, &TitleBar::maximizeToggled, this, &MainWindow::handleMaximizeToggle);
    connect(m_titleBar, &TitleBar::closeRequested, this, &MainWindow::close);
    connect(m_titleBar, &TitleBar::windowDragged, this, &MainWindow::handleWindowDrag);
    connect(m_titleBar, &TitleBar::helpRequested, this, &MainWindow::handleHelp);
    connect(m_titleBar, &TitleBar::restartSessionRequested, this, [this]() {
        if (m_service) {
            m_canvas->showToast("🔄 Restarting LinStack session...", 3000);
            m_service->stopSession();
            QTimer::singleShot(1200, m_service, &LinstackService::startSession);
        }
    });
    connect(m_titleBar, &TitleBar::restartContainerRequested, this, [this]() {
        if (m_service) {
            m_canvas->showToast("⚡ Restarting Android container service...", 3500);
            m_service->stopSession();
            m_service->restartContainerService();
            QTimer::singleShot(3000, m_service, &LinstackService::startSession);
        }
    });

    // --- Side Toolbar Connections ---
    connect(m_sideToolBar, &SideToolBar::fullscreenClicked, this, &MainWindow::handleFullscreenToggle);
    connect(m_sideToolBar, &SideToolBar::volumeUpClicked, this, [this]() {
        m_canvas->sendWaylandSystemKey(115); // KEY_VOLUMEUP
        m_canvas->showToast("🔊 Volume Up");
    });
    connect(m_sideToolBar, &SideToolBar::volumeDownClicked, this, [this]() {
        m_canvas->sendWaylandSystemKey(114); // KEY_VOLUMEDOWN
        m_canvas->showToast("🔉 Volume Down");
    });
    connect(m_sideToolBar, &SideToolBar::keymapperToggled, this, &MainWindow::handleKeymapperToggle);
    connect(m_sideToolBar, &SideToolBar::keymapperEditRequested, this, &MainWindow::handleKeymapperEdit);
    connect(m_sideToolBar, &SideToolBar::ecoModeToggled, this, &MainWindow::handleEcoModeToggle);
    connect(m_sideToolBar, &SideToolBar::installApkClicked, this, &MainWindow::handleInstallApk);
    connect(m_sideToolBar, &SideToolBar::screenshotClicked, this, &MainWindow::handleScreenshot);
    connect(m_sideToolBar, &SideToolBar::fileManagerClicked, this, &MainWindow::handleSharedStorage);
    connect(m_sideToolBar, &SideToolBar::multiInstanceClicked, this, [this]() {
        m_canvas->showToast("📑 Multi-Instance Manager: Managing LXC LinStack clones...");
    });
    connect(m_sideToolBar, &SideToolBar::settingsClicked, this, &MainWindow::handleSettings);

    // Android navigation buttons - sending native Wayland wl_keyboard system keys directly to Android
    connect(m_sideToolBar, &SideToolBar::androidBackClicked, this, [this]() {
        m_canvas->sendWaylandSystemKey(158); // KEY_BACK
        m_canvas->showToast("◁ Android Back");
    });
    connect(m_sideToolBar, &SideToolBar::androidHomeClicked, this, [this]() {
        m_canvas->sendWaylandSystemKey(172); // KEY_HOMEPAGE
        m_canvas->showToast("◯ Android Home");
    });
    connect(m_sideToolBar, &SideToolBar::androidRecentsClicked, this, [this]() {
        m_canvas->sendWaylandRecents(); // Alt+Tab Android Overview
        m_canvas->showToast("▢ Android Recents");
    });

    // APK dropped directly onto canvas
    connect(m_canvas, &AndroidCanvas::apkDropped, this, [this](const QString &path) {
        if (m_service) {
            m_service->installApk(path);
        }
    });

    connect(m_canvas, &AndroidCanvas::androidFpsUpdated, this, [this](int fps) {
        if (m_titleBar) {
            m_titleBar->setFpsValue(fps, m_sideToolBar && m_sideToolBar->isEcoModeActive());
        }
    });

    connect(m_canvas, &AndroidCanvas::firstFrameRendered, this, [this]() {
        m_titleBar->setEngineStatus("Session Active", true);
        if (m_service) {
            m_service->setHasFirstFrame(true);
        }
        if (!m_pendingLaunchPackage.isEmpty()) {
            QString pkg = m_pendingLaunchPackage;
            m_pendingLaunchPackage.clear();
            m_canvas->launchAndEmbedApp(pkg, pkg);
        }
    });

    connect(m_canvas, &AndroidCanvas::waylandClientConnected, this, [this]() {
        LOG_INFO("MainWindow", "Wayland client connected -> applying Android display props & launching UI...");
        if (m_service) {
            QScreen *s = screen() ? screen() : QGuiApplication::primaryScreen();
            QSize scr = resolveConfiguredResolution(s);
            m_service->setDesiredResolution(scr.width(), scr.height());
            // Apply linstack prop set commands now that waydroidplatform is ready
            // Short delay (1.5s) for SurfaceFlinger to stabilize before updating properties via Binder
            QTimer::singleShot(1500, this, [this, scr]() {
                QString widthStr = QString::number(scr.width());
                QString heightStr = QString::number(scr.height());

                PathResolver::startDetachedLinstack(QStringList() << "prop" << "set" << "persist.linstack.width" << widthStr);
                PathResolver::startDetachedLinstack(QStringList() << "prop" << "set" << "persist.linstack.height" << heightStr);
                PathResolver::startDetachedLinstack(QStringList() << "prop" << "set" << "persist.waydroid.width" << widthStr);
                PathResolver::startDetachedLinstack(QStringList() << "prop" << "set" << "persist.waydroid.height" << heightStr);

                if (!m_pendingLaunchPackage.isEmpty()) {
                    QString pkg = m_pendingLaunchPackage;
                    m_pendingLaunchPackage.clear();
                    m_canvas->launchAndEmbedApp(pkg, pkg);
                }
            });
            m_service->launchFullUi();
        }
    });

    connect(m_canvas, &AndroidCanvas::appLaunchRequested, this, [this](const QString &pkg, const QString &name) {
        Q_UNUSED(pkg);
        Q_UNUSED(name);
        if (m_service) {
            m_service->startSession();
        }
    });

    // --- Background Service Initialization & Wiring ---
    m_service = new LinstackService(this);

    // Detect configured resolution & DPI before booting container session
    QSize androidRes = resolveConfiguredResolution(QGuiApplication::primaryScreen());

    // Primary input relies on decoupled linstack-compositor; uinput is secondary via Advanced settings
    bool useUInput = QSettings("LinStack", "LinStack").value("advanced/uinput_bridge_enabled", false).toBool();
    if (useUInput) {
        m_uinputBridge = new UInputTouchBridge(this);
        m_uinputBridge->initialize(androidRes.width(), androidRes.height());
        m_canvas->setBridge(m_uinputBridge);
    } else {
        m_uinputBridge = nullptr;
        m_canvas->setBridge(nullptr);
    }
    if (m_canvas->keymapperOverlay()) {
        m_canvas->keymapperOverlay()->attachExternalContainers(m_keymapperTopDock, m_keymapperControlsPanel, nullptr);
    }

    // Lock canvas aspect-ratio to match user screen resolution (e.g. 16:9 or 16:10)
    m_canvas->setBaseResolution(androidRes.width(), androidRes.height());
    m_service->setDesiredResolution(androidRes.width(), androidRes.height());

    connect(m_service, &LinstackService::containerStateChanged, this, [this](LinstackService::ContainerState state) {
        if (state == LinstackService::ContainerState::Running) {
            m_titleBar->setEngineStatus("LinStack Running", true);
        } else if (state == LinstackService::ContainerState::Starting) {
            m_titleBar->setEngineStatus("Container Starting...", false);
        } else {
            m_titleBar->setEngineStatus("Container Inactive", false);
        }
    });

    connect(m_service, &LinstackService::sessionStateChanged, this, [this](LinstackService::SessionState state) {
        if (state == LinstackService::SessionState::Active) {
            m_titleBar->setEngineStatus("Session Active", true);
            if (!m_service->wasAlreadyRunning()) {
                m_canvas->showToast("LinStack Android session is active and running.");
            }
        } else if (state == LinstackService::SessionState::Starting) {
            m_titleBar->setEngineStatus("Session Starting...", false);
            m_canvas->showToast("Spawning LinStack session process...");
        } else if (state == LinstackService::SessionState::Terminated) {
            m_titleBar->setEngineStatus("Session Stopped", false);
            m_canvas->showToast("LinStack session terminated.");
        }
    });

    connect(m_service, &LinstackService::adbConnectionStatusChanged, this, [this](bool connected) {
        if (connected) {
            m_canvas->showToast("ADB Bridge Active: Connected to 127.0.0.1:5555");
        }
    });

    connect(m_service, &LinstackService::waylandCompositorRestartRequested, this, [this]() {
        LOG_WARN("MainWindow", "Service requested Wayland compositor restart -> recycling compositor daemon...");
        if (m_canvas) {
            m_canvas->terminateCompositorDaemon();
            m_canvas->initWaylandCompositor();
        }
    });

    connect(m_service, &LinstackService::apkInstallStarted, this, [this](const QString &apkPath) {
        QFileInfo fi(apkPath);
        m_canvas->showToast(QString("Installing %1 via LinStack...").arg(fi.fileName()), 3000);
    });

    connect(m_service, &LinstackService::apkInstallProgress, this, [this](const QString &apkPath, int percent, const QString &status) {
        Q_UNUSED(apkPath);
        if (percent > 0 && percent < 100) {
            m_canvas->showToast(QString("Installing APK [%1%]: %2").arg(percent).arg(status), 2000);
        }
    });

    connect(m_service, &LinstackService::apkInstallFinished, this, [this](const QString &apkPath, bool success, const QString &msg) {
        Q_UNUSED(apkPath);
        m_canvas->showToast(success ? QString("✔ %1").arg(msg) : QString("❌ Install Failed: %1").arg(msg), 4000);
    });

    connect(m_service, &LinstackService::scriptOperationFinished, this, [this](const QString &op, bool success, const QString &details) {
        if (op.startsWith(QStringLiteral("Apply Device Profile:"))) return;
        if (m_canvas) {
            m_canvas->showToast(success ? QString("✔ %1").arg(details) : QString("⚠ %1").arg(details), 4500);
        }
    });

    connect(m_service, &LinstackService::errorOccurred, this, [this](LinstackService::ServiceError err, const QString &msg, const QStringList &remediation) {
        Q_UNUSED(err);
        QString tip = remediation.isEmpty() ? "" : QString("\nRemediation: %1").arg(remediation.first());
        m_canvas->showToast(QString("⚠️ Service Alert: %1 %2").arg(msg).arg(tip), 5000);
    });

    // Initialize proactive Diagnostic & Self-Healing Engine
    m_healer = new SelfHealingManager(this);
    connect(m_healer, &SelfHealingManager::diagnosticsFinished, this, [this](const HealthReport &report) {
        if (report.isHealthy) {
            if (!m_service || !m_service->isSessionActive()) {
                m_titleBar->setEngineStatus("LinStack Ready", true);
                m_canvas->showToast("✔ LinStack subsystems & kernel modules verified healthy.", 2500);
            }
            if (m_service && m_service->sessionState() == LinstackService::SessionState::Idle) {
                m_service->startSession();
            }
        } else if (!report.hasCriticalFailures) {
            m_titleBar->setEngineStatus("System Warnings", false);
            m_canvas->showToast(QString("Notice: %1").arg(report.summary), 4000);
            if (m_service && m_service->sessionState() == LinstackService::SessionState::Idle) {
                m_service->startSession();
            }
        } else {
            m_titleBar->setEngineStatus("Diagnostic Alert", false);
        }
    });

    // First-run container check: if container is not initialized, show native Qt wizard
    if (!isContainerInitialized()) {
        LOG_INFO("Core", "First-run: LinStack container is not initialized. Launching native Qt Initialization Wizard...");
        QTimer::singleShot(250, this, &MainWindow::promptFirstTimeInitialization);
    } else if (m_canvas && m_canvas->isReconnectedToActiveSession()) {
        if (m_service) {
            m_service->setHasFirstFrame(true);
            m_service->markReconnectedSession();
        }
        m_titleBar->setEngineStatus("Session Active", true);
        QTimer::singleShot(200, this, [this]() {
            if (m_canvas) {
                m_canvas->showToast("⚡ Reconnected to existing active Android session", 4000);
            }
        });
        QTimer::singleShot(3500, this, [this]() {
            LOG_INFO("Core", "Initiating background diagnostic check...");
            m_healer->startDiagnosticsAsync(true, this);
        });
    } else if (m_canvas && m_service && m_service->isSessionRunning()) {
        LOG_INFO("Core", "Session is running with no active surface -> waking UI via show-full-ui...");
        m_service->markReconnectedSession();
        m_service->launchFullUi();
        QTimer::singleShot(3500, this, [this]() {
            LOG_INFO("Core", "Initiating background diagnostic check...");
            m_healer->startDiagnosticsAsync(true, this);
        });
    } else {
        if (m_canvas && m_service) {
            LOG_INFO("Core", "Session is stopped with no active surface -> recycling compositor daemon before start...");
            m_canvas->terminateCompositorDaemon();
            m_canvas->initWaylandCompositor();
        }
        // Start Android container session immediately if already initialized
        if (m_service && m_service->sessionState() == LinstackService::SessionState::Idle) {
            m_service->startSession();
        }
        QTimer::singleShot(3500, this, [this]() {
            LOG_INFO("Core", "Initiating background diagnostic check...");
            m_healer->startDiagnosticsAsync(true, this);
        });
    }
}

bool MainWindow::isContainerInitialized() const
{
    // Container is initialized when /var/lib/linstack/linstack.cfg exists AND system.img & vendor.img exist
    if (!QFileInfo::exists("/var/lib/linstack/linstack.cfg")) {
        return false;
    }

    bool sysVar = QFileInfo::exists("/var/lib/linstack/images/system.img") && QFileInfo("/var/lib/linstack/images/system.img").size() > 0;
    bool vndVar = QFileInfo::exists("/var/lib/linstack/images/vendor.img") && QFileInfo("/var/lib/linstack/images/vendor.img").size() > 0;
    if (sysVar && vndVar) {
        return true;
    }

    QString resDir = PathResolver::resolveResourcesDir();
    bool sysRes = QFileInfo::exists(resDir + "/system.img") && QFileInfo(resDir + "/system.img").size() > 0;
    bool vndRes = QFileInfo::exists(resDir + "/vendor.img") && QFileInfo(resDir + "/vendor.img").size() > 0;
    return (sysRes && vndRes);
}

void MainWindow::promptFirstTimeInitialization()
{
    InitializationDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted) {
        LOG_INFO("Core", "First-run container initialization completed successfully. Booting Android session...");
        m_canvas->showToast("Initialization complete. Booting LinStack...", 3000);
        if (m_service && m_service->sessionState() == LinstackService::SessionState::Idle) {
            m_service->startSession();
        }
        QTimer::singleShot(4000, this, [this]() {
            if (m_healer) {
                m_healer->startDiagnosticsAsync(true, this);
            }
        });
    } else {
        m_canvas->showToast("Container not initialized. Android session cannot boot.", 5000);
        m_titleBar->setEngineStatus("Initialization Required", false);
    }
}

void MainWindow::handleWindowDrag(const QPoint &delta)
{
    if (isMaximized() || isFullScreen()) {
        return;
    }

    // Try modern Wayland/X11 system move if available
    if (windowHandle() && windowHandle()->startSystemMove()) {
        return;
    }

    // Fallback to manual window position update
    move(pos() + delta);
}

void MainWindow::handleMaximizeToggle()
{
    static bool s_customMax = false;
    static QRect s_restoreGeom;

    QScreen *scr = screen() ? screen() : QGuiApplication::primaryScreen();
    QRect avail = scr ? scr->availableGeometry() : QRect(0, 0, 1920, 1080);

    if (s_customMax || isMaximized()) {
        if (isMaximized()) showNormal();
        s_customMax = false;
        if (s_restoreGeom.isValid()) {
            setGeometry(s_restoreGeom);
        }
        m_titleBar->setMaximizedState(false);
    } else {
        s_restoreGeom = geometry();
        s_customMax = true;

        int chromeW = (m_sideToolBar ? m_sideToolBar->width() : 46) + 2;
        int chromeH = (m_titleBar ? m_titleBar->height() : 48) + 2;

        int maxNetW = avail.width() - chromeW;
        int maxNetH = avail.height() - chromeH;

        if (m_canvas && m_canvas->aspectRatioWindow()) {
            float targetAr = m_canvas->aspectRatioWindow()->getAspectRatio();
            if (maxNetW > maxNetH * targetAr) {
                maxNetW = qRound(maxNetH * targetAr);
            } else {
                maxNetH = qRound(maxNetW / targetAr);
            }
        }

        int finalW = maxNetW + chromeW;
        int finalH = maxNetH + chromeH;
        setGeometry(avail.x() + (avail.width() - finalW) / 2,
                    avail.y() + (avail.height() - finalH) / 2,
                    finalW, finalH);
        m_titleBar->setMaximizedState(true);
    }
}

void MainWindow::handleFullscreenToggle()
{
    if (isFullScreen()) {
        showNormal();
        m_titleBar->show();
        m_sideToolBar->show();
    } else {
        QSettings s("LinStack", "LinStack");
        if (s.value("preferences/remember_geometry", true).toBool() && !isMaximized()) {
            s.setValue("window/geometry", geometry());
        }
        m_titleBar->hide();
        m_sideToolBar->hide();
        showFullScreen();
        m_canvas->showToast("Entered Fullscreen mode. Press F11 or ESC to exit.");
    }
}

void MainWindow::handleEcoModeToggle(bool active)
{
    if (m_canvas) {
        m_canvas->setEcoMode(active);
        m_titleBar->setFpsValue(m_canvas->currentAndroidFps(), active);
    }
    if (active) {
        m_titleBar->setEngineStatus("Eco Mode (Throttled)", false);
        m_canvas->showToast("⚡ Eco Mode Active: Framerate clamped to 1 FPS");
    } else {
        m_titleBar->setEngineStatus("LinStack Ready", true);
        m_canvas->showToast("⚡ Eco Mode Disabled: Full performance restored");
    }
}

void MainWindow::handleKeymapperToggle(bool active)
{
    if (!active && m_canvas->isAimModeActive()) {
        m_canvas->setAimMode(false);
    }
    if (!active) {
        if (m_canvas->keymapperOverlay() && m_canvas->keymapperOverlay()->translator()) {
            auto *tr = m_canvas->keymapperOverlay()->translator();
            if (tr->isAimLockActive()) {
                tr->setAimLockActive(false, -1);
            }
        }
        if (m_keymapperTopDock) m_keymapperTopDock->hide();
        if (m_keymapperControlsPanel) m_keymapperControlsPanel->hide();
        if (m_titleBar) m_titleBar->show();
    }

    m_canvas->setKeymapperVisible(active);
    if (active && m_canvas->keymapperOverlay()) {
        m_canvas->keymapperOverlay()->setMode(KeymapperOverlay::Mode::Play);
        m_canvas->keymapperOverlay()->setKeymappingActive(true);
        m_canvas->showToast("⌨ Keymapping Enabled (Right-click icon or press Shortcut to edit)", 2500);
    } else {
        if (m_canvas->keymapperOverlay()) {
            m_canvas->keymapperOverlay()->setKeymappingActive(false);
        }
        m_canvas->setFocusPolicy(Qt::StrongFocus);
        m_canvas->setFocus(Qt::OtherFocusReason);
        m_canvas->showToast("⌨ Keymapping Disabled", 2000);
    }
}


void MainWindow::handleKeymapperEdit()
{
    if (!m_sideToolBar->isKeymapperActive() || !m_canvas->isKeymapperVisible()) {
        m_canvas->showToast("⚠️ Enable Keymapping from the sidebar button first before editing!", 3000);
        return;
    }

    if (auto *overlay = m_canvas->keymapperOverlay()) {
        auto nextMode = (overlay->mode() == KeymapperOverlay::Mode::Edit)
        ? KeymapperOverlay::Mode::Play
        : KeymapperOverlay::Mode::Edit;
        overlay->setMode(nextMode);
    }
}

void MainWindow::handleInstallApk()

{
    QString apkPath = QFileDialog::getOpenFileName(
        this,
        "Select Android Package (APK)",
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
        "Android Package Files (*.apk);;All Files (*)"
    );

    if (!apkPath.isEmpty() && m_service) {
        m_service->installApk(apkPath);
    }
}

void MainWindow::handleScreenshot()
{
    QString picDir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/LinStack";
    QDir().mkpath(picDir);

    QString fileName = QString("LinStack_%1.png").arg(QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss"));
    QString fullPath = picDir + "/" + fileName;

    QPixmap screenshot = m_canvas->grab();
    if (screenshot.save(fullPath)) {
        m_canvas->showToast(QString("📸 Screenshot saved to %1").arg(fileName), 3500);
    } else {
        m_canvas->showToast("Failed to save screenshot", 3000);
    }
}

namespace {
QString defaultSharedPath() {
    QString dl = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (dl.isEmpty()) dl = QDir::homePath() + "/Downloads";
    return dl + "/LinStack Shared";
}

QString androidSharedMountPoint() {
    return qEnvironmentVariable("XDG_DATA_HOME", QDir::homePath() + "/.local/share") + "/linstack/data/media/0/LinStack Shared";
}

void openInAndroidFiles() {
    QString cmd =
        "IP=$(linstack status 2>/dev/null | grep -oE \"([0-9]{1,3}\\.){3}[0-9]{1,3}\" | head -n1); "
        "T=\"${IP:-127.0.0.1}:5555\"; adb connect \"$T\" >/dev/null 2>&1; "
        "adb -s \"$T\" shell am broadcast -a android.intent.action.MEDIA_SCANNER_SCAN_FILE -d \"file:///sdcard/LinStack%20Shared\" >/dev/null 2>&1; "
        "adb -s \"$T\" shell am start -a android.intent.action.VIEW -d \"content://com.android.externalstorage.documents/document/primary%3ALinStack%20Shared\" -t \"vnd.android.document/directory\" >/dev/null 2>&1 || "
        "adb -s \"$T\" shell am start -n com.android.documentsui/.files.FilesActivity >/dev/null 2>&1";
    QProcess::startDetached("/bin/sh", QStringList() << "-c" << cmd);
}

bool isStorageHelperInstalled() {
    return QFile::exists("/usr/local/bin/linstack-storage-helper") &&
           QFile::exists("/usr/share/polkit-1/actions/org.linstack.storage.policy");
}

void runHelperOrBootstrap(const QStringList &helperArgs, std::function<void(int)> onDone = nullptr, bool synchronous = false) {
    if (isStorageHelperInstalled()) {
        if (synchronous) {
            QProcess p;
            p.start("pkexec", QStringList() << "/usr/local/bin/linstack-storage-helper" << helperArgs);
            p.waitForFinished(4000);
            if (onDone) onDone(p.exitCode());
        } else {
            auto *p = new QProcess();
            QObject::connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), [p, onDone](int code, QProcess::ExitStatus) {
                if (onDone) onDone(code);
                p->deleteLater();
            });
            p->start("pkexec", QStringList() << "/usr/local/bin/linstack-storage-helper" << helperArgs);
        }
        return;
    }

    // One-time installation of storage helper script and official Polkit policy file
    QString bootstrapScript =
        "cat << 'EOF' > /usr/local/bin/linstack-storage-helper\n"
        "#!/bin/bash\n"
        "ACTION=\"$1\"; DST=\"$2\"; SRC=\"$3\"; U=\"$4\"; G=\"$5\"\n"
        "case \"$DST\" in */.local/share/linstack/data/media/0/*) ;; *) exit 1 ;; esac\n"
        "while mountpoint -q \"$DST\"; do umount -lf \"$DST\" 2>/dev/null || break; done\n"
        "if [ \"$ACTION\" = \"unmount\" ]; then\n"
        "  rmdir \"$DST\" 2>/dev/null || true\n"
        "  exit 0\n"
        "fi\n"
        "mkdir -p \"$DST\" \"$SRC\" && mount --bind \"$SRC\" \"$DST\" && "
        "chown -R \"$U:$G\" \"$SRC\" && chmod -R 0777 \"$SRC\" \"$DST\" && "
        "setfacl -R -m u:\"$U\":rwx,d:u:\"$U\":rwx,o::rwx,d:o::rwx \"$SRC\" 2>/dev/null || true\n"
        "EOF\n"
        "chmod 0755 /usr/local/bin/linstack-storage-helper && "
        "mkdir -p /usr/share/polkit-1/actions && "
        "cat << 'EOF' > /usr/share/polkit-1/actions/org.linstack.storage.policy\n"
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<!DOCTYPE policyconfig PUBLIC \"-//freedesktop//DTD PolicyKit Policy Configuration 1.0//EN\"\n"
        " \"http://freedesktop.org\">\n"
        "<policyconfig>\n"
        "  <action id=\"org.linstack.storage.mount\">\n"
        "    <description>Manage LinStack Shared Storage</description>\n"
        "    <message>Authentication is required to configure LinStack Shared Storage</message>\n"
        "    <defaults>\n"
        "      <allow_any>yes</allow_any>\n"
        "      <allow_inactive>yes</allow_inactive>\n"
        "      <allow_active>yes</allow_active>\n"
        "    </defaults>\n"
        "    <annotate key=\"org.freedesktop.policykit.exec.path\">/usr/local/bin/linstack-storage-helper</annotate>\n"
        "  </action>\n"
        "</policyconfig>\n"
        "EOF\n"
        "chmod 0644 /usr/share/polkit-1/actions/org.linstack.storage.policy && "
        "rm -f /etc/polkit-1/rules.d/*linstack-storage.rules && "
        "/usr/local/bin/linstack-storage-helper \"$@\"";

    QStringList fullArgs = QStringList() << "bash" << "-c" << bootstrapScript << "bash" << helperArgs;
    if (synchronous) {
        QProcess p;
        p.start("pkexec", fullArgs);
        p.waitForFinished(5000);
        if (onDone) onDone(p.exitCode());
    } else {
        auto *p = new QProcess();
        QObject::connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), [p, onDone](int code, QProcess::ExitStatus) {
            if (onDone) onDone(code);
            p->deleteLater();
        });
        p->start("pkexec", fullArgs);
    }
}

void unmountShared(bool sync) {
    QString dst = androidSharedMountPoint();
    QProcess chk; chk.start("mountpoint", QStringList() << "-q" << dst); chk.waitForFinished(400);
    if (chk.exitCode() != 0) return;
    runHelperOrBootstrap(QStringList() << "unmount" << dst, nullptr, sync);
}

void mountShared(const QString &linuxDir, bool openAfter) {
    QSettings s("LinStack", "LinStack");
    QString src = linuxDir.trimmed().isEmpty() ? defaultSharedPath() : linuxDir.trimmed();
    s.setValue("storage/shared_linux_path", src);
    QDir().mkpath(src);

    QString dst = androidSharedMountPoint();

    // If already mounted and helper is installed, open folder immediately without invoking pkexec
    QProcess chk; chk.start("mountpoint", QStringList() << "-q" << dst); chk.waitForFinished(400);
    if (chk.exitCode() == 0 && openAfter && isStorageHelperInstalled()) {
        openInAndroidFiles();
        return;
    }

    QString uid = QString::number(getuid()), gid = QString::number(getgid());
    runHelperOrBootstrap(QStringList() << "mount" << dst << src << uid << gid, [openAfter](int code) {
        if (code == 0 && openAfter) openInAndroidFiles();
    }, false);
}
}
void MainWindow::handleSharedStorage() {
    QSettings s("LinStack", "LinStack");
    if (!s.value("storage/shared_enabled", false).toBool()) {
        m_canvas->showToast("⚠️ Shared Folder is disabled. Enable it in Settings -> Shared Storage.", 4500);
        return;
    }
    QString dir = s.value("storage/shared_linux_path", defaultSharedPath()).toString().trimmed();
    if (dir.isEmpty()) dir = defaultSharedPath();
    QDir().mkpath(dir);
    mountShared(dir, true);
    m_canvas->showToast("📂 Opening Android/LinStack Shared", 3500);
}

void MainWindow::handleSettings()
{
    if (!m_settingsDialog) {
        m_settingsDialog = new SettingsDialog(this);
        connect(m_settingsDialog, &SettingsDialog::settingsApplied, this, [this]() {
            if (m_service) {
                m_service->applyDeviceProfileByName(m_settingsDialog->deviceProfile());
                m_service->setAdbBridgeEnabled(m_settingsDialog->isAdbBridgeEnabled());
            }
            if (m_settingsDialog->isUInputBridgeEnabled()) {
                if (!m_uinputBridge) m_uinputBridge = new UInputTouchBridge(this);
                QSize res = m_settingsDialog->baseResolutionSize();
                m_uinputBridge->initialize(res.width(), res.height());
                m_canvas->setBridge(m_uinputBridge);
            } else {
                m_canvas->setBridge(nullptr);
                if (m_uinputBridge) m_uinputBridge->closeDevice();
            }
            if (m_settingsDialog->isSharedStorageEnabled()) mountShared(m_settingsDialog->sharedStoragePath(), false); else unmountShared(false);
            {
                QString swVal = m_settingsDialog->isSwiftShaderEnabled() ? "True" : "False";
                QString drmVal = m_settingsDialog->selectedDrmDevice();
                QString cmd = QString(
                    "mkdir -p /var/lib/linstack && touch /var/lib/linstack/linstack.cfg && "
                    "grep -q '^\\[linstack\\]' /var/lib/linstack/linstack.cfg || printf '\\n[linstack]\\n' >> /var/lib/linstack/linstack.cfg; "
                    "if grep -q '^force_swiftshader' /var/lib/linstack/linstack.cfg; then "
                    "sed -i 's/^force_swiftshader.*/force_swiftshader = %1/' /var/lib/linstack/linstack.cfg; "
                    "else sed -i '/^\\[linstack\\]/a force_swiftshader = %1' /var/lib/linstack/linstack.cfg; fi; "
                    "if grep -q '^drm_device' /var/lib/linstack/linstack.cfg; then "
                    "sed -i 's|^drm_device.*|drm_device = %2|' /var/lib/linstack/linstack.cfg; "
                    "else sed -i '/^\\[linstack\\]/a drm_device = %2' /var/lib/linstack/linstack.cfg; fi"
                ).arg(swVal, drmVal);
                QProcess::startDetached("pkexec", QStringList() << "bash" << "-c" << cmd);
            }
            if (m_canvas) {
                m_canvas->setVsyncEnabled(m_settingsDialog->isVsyncEnabled());
                m_canvas->setFpsOverlaySettings(m_settingsDialog->isShowFpsEnabled(), m_settingsDialog->fpsOverlayScale(), m_settingsDialog->fpsUpdateIntervalMs());
                QSize curRes = m_settingsDialog->baseResolutionSize();
                m_canvas->setBaseResolution(curRes.width(), curRes.height());
            }
            // Apply selected display resolution (Native, Preset, or Custom)
            QSize targetRes = m_settingsDialog->baseResolutionSize();
            if (targetRes.width() > 0 && targetRes.height() > 0) {
                m_canvas->setBaseResolution(targetRes.width(), targetRes.height());
                adjustWindowToAspectRatio(targetRes.width(), targetRes.height());
                if (m_uinputBridge) {
                    // uinput disabled temporarily
                }
                if (m_service) {
                    m_service->setDesiredResolution(targetRes.width(), targetRes.height());
                }
                QString wStr = QString::number(targetRes.width());
                QString hStr = QString::number(targetRes.height());
                PathResolver::startDetachedLinstack(QStringList() << "prop" << "set" << "persist.linstack.width" << wStr);
                PathResolver::startDetachedLinstack(QStringList() << "prop" << "set" << "persist.linstack.height" << hStr);
                PathResolver::startDetachedLinstack(QStringList() << "prop" << "set" << "persist.waydroid.width" << wStr);
                PathResolver::startDetachedLinstack(QStringList() << "prop" << "set" << "persist.waydroid.height" << hStr);
                int targetDpi = m_settingsDialog->dpi();
                if (m_settingsDialog->property("dpi_modified").toBool()) {
                    applyAndroidDpiProperties(targetDpi);
                    m_settingsDialog->setProperty("dpi_modified", false);
                }
                m_canvas->showToast(QString("🖥 Display set to %1x%2 @ %3 DPI").arg(wStr, hStr).arg(targetDpi), 4000);
            }
        });
    }
    m_settingsDialog->setService(m_service);
    m_settingsDialog->exec();
}

void MainWindow::handleHelp()
{
    QMessageBox msg(this);
    msg.setWindowTitle("About LinStack 1.0");
    msg.setTextFormat(Qt::RichText);
    msg.setText(
        "<h3 style='color:#00FF66;'>LinStack 1.0 — Cyber Emerald Edition</h3>"
        "<p>High-performance Linux-native Android emulator.</p>"
        "<p><b>Architecture:</b></p>"
        "<ul>"
        "<li><b>Compositor:</b> Native Wayland & Mesa DRI3 Direct Rendering</li>"
        "<li><b>Container:</b> LinStack / LXC with unified Linux kernel</li>"
        "<li><b>Input Layer:</b> Direct touch injection via <code>libevdev</code> & <code>uinput</code></li>"
        "<li><b>Audio:</b> PipeWire low-latency native backend</li>"
        "<li><b>Display:</b> Hardware-accelerated OpenGL ES 3.2 / Vulkan</li>"
        "</ul>"
        "<hr style='border-color:#1F2937;'>"
        "<p style='color:#34D399;'><b>Developer &amp; Maintainer:</b> Muhammad (<a href='httpsgithub.com/modomedoh-a11y/LinStack/modomedoh-a11y' style='color:#00FF66;'>@modomedoh-a11y</a>)</p>"
        "<p style='color:#9CA3AF; font-size:11px;'>Repository: <a href='httpsgithub.com/modomedoh-a11y/LinStack/modomedoh-a11y' style='color:#10B981;'>github.com/modomedoh-a11y/LinStack</a><br>"
        "Copyright &copy; 2026 modomedoh-a11y. Licensed under GNU GPL v3.0.</p>"
    );
    msg.setStyleSheet(Theme::cyberEmeraldStyleSheet());
    msg.exec();
}

void MainWindow::handleDiagnostics()
{
    m_canvas->showToast("🔍 Running full system health diagnostics in background...", 3000);
    if (m_healer) {
        m_healer->startDiagnosticsAsync(true, this);
    }
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress && isActiveWindow()) {
        // Ignore global shortcuts while typing in a text field or inside a modal dialog
        if (!qobject_cast<QLineEdit*>(QApplication::focusWidget()) && !QApplication::activeModalWidget()) {
            auto *ke = static_cast<QKeyEvent*>(event);
            int key = ke->key();
            if (key != Qt::Key_Control && key != Qt::Key_Shift && key != Qt::Key_Alt && key != Qt::Key_Meta) {
                QKeySequence pressedSeq(QKeyCombination(ke->modifiers(), static_cast<Qt::Key>(key)));
                QSettings settings("LinStack", "LinStack");
                auto matchesShortcut = [&](const QString &id, const QString &defSeq) {
                    QString saved = settings.value("shortcuts/" + id, defSeq).toString();
                    return !saved.isEmpty() && QKeySequence::fromString(saved, QKeySequence::PortableText) == pressedSeq;
                };

                if (m_canvas && m_canvas->keymapperOverlay() &&
                    m_canvas->keymapperOverlay()->switchToProfileByShortcut(pressedSeq)) {
                    if (!m_sideToolBar->isKeymapperActive()) {
                        m_sideToolBar->setKeymapperActive(true);
                        handleKeymapperToggle(true);
                    }
                    return true;
                }

                if (m_canvas && m_canvas->keymapperOverlay() && m_canvas->keymapperOverlay()->switchToProfileByShortcut(pressedSeq)) {
                    if (!m_sideToolBar->isKeymapperActive()) { m_sideToolBar->setKeymapperActive(true); handleKeymapperToggle(true); }
                    return true;
                }
                if (matchesShortcut("keymapper_toggle", "Ctrl+Shift+M")) {
                    bool nextActive = !m_sideToolBar->isKeymapperActive();
                    m_sideToolBar->setKeymapperActive(nextActive);
                    handleKeymapperToggle(nextActive);
                    return true;
                }
                if (matchesShortcut("keymapper", "Ctrl+Shift+K")) {
                    handleKeymapperEdit();
                    return true;
                }
                if (matchesShortcut("eco_mode", "Ctrl+Shift+E")) {
                    bool eco = !m_sideToolBar->isEcoModeActive();
                    m_sideToolBar->setEcoModeActive(eco);
                    handleEcoModeToggle(eco);
                    return true;
                }
                if (matchesShortcut("screenshot", "Ctrl+Shift+S")) {
                    handleScreenshot();
                    return true;
                }
                if (matchesShortcut("boss_key", "Ctrl+Shift+H")) {
                    showMinimized();
                    return true;
                }
                if (matchesShortcut("fullscreen", "F11")) {
                    handleFullscreenToggle();
                    return true;
                }
                if (matchesShortcut("aim_lock", "Ctrl+Alt") ||
                    ((ke->modifiers() & Qt::ControlModifier) && (ke->modifiers() & Qt::AltModifier))) {
                    if (m_canvas->keymapperOverlay() && m_canvas->keymapperOverlay()->translator()) {
                        auto *tr = m_canvas->keymapperOverlay()->translator();
                        tr->setAimLockActive(!tr->isAimLockActive());
                    }
                    return true;
                }
                if ((ke->modifiers() & Qt::ControlModifier) && (ke->modifiers() & Qt::ShiftModifier) && key == Qt::Key_D) {
                    if (m_healer) {
                        HealthReport rep = m_healer->engine()->latestReport();
                        if (rep.checks.isEmpty()) {
                            m_healer->startDiagnosticsAsync(false, this);
                        } else {
                            m_healer->showRecoveryDialog(rep, this);
                        }
                    }
                    return true;
                }
                if (key == Qt::Key_Escape && isFullScreen()) {
                    showNormal();
                    m_titleBar->show();
                    m_sideToolBar->show();
                    return true;
                }
            }
        }
    }

    if (!isMaximized() && !isFullScreen() && watched && watched->isWidgetType()) {
        QWidget *w = static_cast<QWidget *>(watched);
        if ((w == this || w->window() == this) && w != m_canvas && (!m_canvas || !m_canvas->isAncestorOf(w))) {
            if (event->type() == QEvent::MouseButtonPress) {
                auto *me = static_cast<QMouseEvent *>(event);
                if (me->button() == Qt::LeftButton) {
                    QPoint localPos = mapFromGlobal(me->globalPosition().toPoint());
                    Qt::Edges edges = rect().contains(localPos) ? calculateEdges(localPos) : Qt::Edges();
                    if (edges != Qt::Edges()) {
                        m_resizeEdges = edges;
                        m_resizing = true;
                        m_dragStartGeometry = geometry();
                        m_dragStartMousePos = me->globalPosition().toPoint();
                        return true;
                    }
                }
            } else if (event->type() == QEvent::MouseMove) {
                if (m_resizing) {
                    auto *me = static_cast<QMouseEvent *>(event);
                    mouseMoveEvent(me);
                    return true;
                }
                QPoint localPos = mapFromGlobal(QCursor::pos());
                Qt::Edges edges = rect().contains(localPos) ? calculateEdges(localPos) : Qt::Edges();
                if (edges != Qt::Edges()) {
                    checkEdgeResize(localPos);
                    return true;
                } else if (cursor().shape() != Qt::ArrowCursor && (!m_canvas || !m_canvas->isAimModeActive())) {
                    setCursor(Qt::ArrowCursor);
                }
            } else if (event->type() == QEvent::MouseButtonRelease) {
                auto *me = static_cast<QMouseEvent *>(event);
                if (m_resizing && me->button() == Qt::LeftButton) {
                    mouseReleaseEvent(me);
                    return true;
                }
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

Qt::Edges MainWindow::calculateEdges(const QPoint &pos)
{
    Qt::Edges edges = Qt::Edges();
    if (pos.x() <= m_resizeBorderWidth) edges |= Qt::LeftEdge;
    if (pos.x() >= width() - m_resizeBorderWidth) edges |= Qt::RightEdge;
    if (pos.y() <= m_resizeBorderWidth) edges |= Qt::TopEdge;
    if (pos.y() >= height() - m_resizeBorderWidth) edges |= Qt::BottomEdge;
    return edges;
}

void MainWindow::checkEdgeResize(const QPoint &pos)
{
    if (isMaximized() || isFullScreen()) {
        setCursor(Qt::ArrowCursor);
        return;
    }

    Qt::Edges edges = calculateEdges(pos);

    if ((edges & Qt::LeftEdge && edges & Qt::TopEdge) || (edges & Qt::RightEdge && edges & Qt::BottomEdge)) {
        setCursor(Qt::SizeFDiagCursor);
    } else if ((edges & Qt::RightEdge && edges & Qt::TopEdge) || (edges & Qt::LeftEdge && edges & Qt::BottomEdge)) {
        setCursor(Qt::SizeBDiagCursor);
    } else if (edges & Qt::LeftEdge || edges & Qt::RightEdge) {
        setCursor(Qt::SizeHorCursor);
    } else if (edges & Qt::TopEdge || edges & Qt::BottomEdge) {
        setCursor(Qt::SizeVerCursor);
    } else {
        setCursor(Qt::ArrowCursor);
    }
}

void MainWindow::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && !isMaximized() && !isFullScreen()) {
        m_resizeEdges = calculateEdges(event->position().toPoint());
        if (m_resizeEdges != Qt::Edges()) {
            // Aspect-ratio locked resize enforced below

            m_resizing = true;
            m_dragStartGeometry = geometry();
            m_dragStartMousePos = event->globalPosition().toPoint();
            event->accept();
            return;
        }
    }
    QMainWindow::mousePressEvent(event);
}

void MainWindow::mouseMoveEvent(QMouseEvent *event)
{
    if (m_resizing && (event->buttons() & Qt::LeftButton)) {
        QPoint delta = event->globalPosition().toPoint() - m_dragStartMousePos;
        QRect newGeom = m_dragStartGeometry;

        if (m_resizeEdges & Qt::LeftEdge) {
            newGeom.setLeft(qMin(m_dragStartGeometry.left() + delta.x(), m_dragStartGeometry.right() - minimumWidth()));
        }
        if (m_resizeEdges & Qt::RightEdge) {
            newGeom.setRight(qMax(m_dragStartGeometry.right() + delta.x(), m_dragStartGeometry.left() + minimumWidth()));
        }
        if (m_resizeEdges & Qt::TopEdge) {
            newGeom.setTop(qMin(m_dragStartGeometry.top() + delta.y(), m_dragStartGeometry.bottom() - minimumHeight()));
        }
        if (m_resizeEdges & Qt::BottomEdge) {
            newGeom.setBottom(qMax(m_dragStartGeometry.bottom() + delta.y(), m_dragStartGeometry.top() + minimumHeight()));
        }

        // Strict Aspect Ratio constraint enforcement on net viewport
        int topBarH = m_titleBar ? m_titleBar->height() : 48;
        int sideBarW = m_sideToolBar ? m_sideToolBar->width() : 46;
        int chromeW = sideBarW + 2;
        int chromeH = topBarH + 2;

        int netW = newGeom.width() - chromeW;
        int netH = newGeom.height() - chromeH;

        if (m_canvas && m_canvas->aspectRatioWindow()) {
            bool anchorW = (m_resizeEdges & (Qt::LeftEdge | Qt::RightEdge)) != 0;
            m_canvas->aspectRatioWindow()->snapSizeToAspectRatio(netW, netH, anchorW);

            // Enforce minimum window size while preserving aspect ratio
            if (netW + chromeW < minimumWidth()) {
                netW = minimumWidth() - chromeW;
                m_canvas->aspectRatioWindow()->snapSizeToAspectRatio(netW, netH, true);
            }
            if (netH + chromeH < minimumHeight()) {
                netH = minimumHeight() - chromeH;
                m_canvas->aspectRatioWindow()->snapSizeToAspectRatio(netW, netH, false);
            }

            if (m_resizeEdges & Qt::LeftEdge) {
                newGeom.setLeft(newGeom.right() - (netW + chromeW) + 1);
            } else {
                newGeom.setWidth(netW + chromeW);
            }
            if (m_resizeEdges & Qt::TopEdge) {
                newGeom.setTop(newGeom.bottom() - (netH + chromeH) + 1);
            } else {
                newGeom.setHeight(netH + chromeH);
            }
        }

        setGeometry(newGeom);
        event->accept();
        return;
    }

    checkEdgeResize(event->position().toPoint());
    QMainWindow::mouseMoveEvent(event);
}

void MainWindow::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_resizing = false;
        m_resizeEdges = Qt::Edges();
    }
    QMainWindow::mouseReleaseEvent(event);
}

void MainWindow::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::WindowStateChange) {
        if (m_titleBar) {
            m_titleBar->setMaximizedState(isMaximized());
        }
    }
    QMainWindow::changeEvent(event);
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    static bool s_forwardingPress = false;
    if (!s_forwardingPress && m_canvas && !m_sideToolBar->isKeymapperActive()) {
        s_forwardingPress = true;
        QCoreApplication::sendEvent(m_canvas, event);
        s_forwardingPress = false;
        if (event->isAccepted()) {
            return;
        }
    }
    QMainWindow::keyPressEvent(event);
}

void MainWindow::keyReleaseEvent(QKeyEvent *event)
{
    static bool s_forwardingRelease = false;
    if (!s_forwardingRelease && m_canvas && !m_sideToolBar->isKeymapperActive()) {
        s_forwardingRelease = true;
        QCoreApplication::sendEvent(m_canvas, event);
        s_forwardingRelease = false;
        if (event->isAccepted()) {
            return;
        }
    }
    QMainWindow::keyReleaseEvent(event);
}

void MainWindow::installApkFile(const QString &apkPath)
{
    if (apkPath.isEmpty()) return;
    bringToFront();
    if (!isContainerInitialized()) {
        promptFirstTimeInitialization();
        return;
    }
    if (m_service) {
        if (!m_service->isSessionActive()) {
            m_service->startSession();
        }
        m_service->installApk(apkPath);
    }
}

void MainWindow::bringToFront()
{
    setWindowState((windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
    show();
    raise();
    activateWindow();
}

void MainWindow::launchApp(const QString &packageName)
{
    if (packageName.isEmpty()) return;

    bringToFront();

    if (!isContainerInitialized()) {
        m_pendingLaunchPackage = packageName;
        promptFirstTimeInitialization();
        return;
    }

    if (m_canvas && m_service && m_service->isSessionActive()) {
        m_canvas->launchAndEmbedApp(packageName, packageName);
    } else {
        m_pendingLaunchPackage = packageName;
        if (m_service && !m_service->isSessionActive()) {
            m_service->startSession();
        }
    }
}

void MainWindow::paintEvent(QPaintEvent *event)
{
    QMainWindow::paintEvent(event);

    // Subtle outer border
    if (!isMaximized() && !isFullScreen()) {
        QPainter p(this);
        p.setPen(Theme::ColorBorder);
        p.drawRect(rect().adjusted(0, 0, -1, -1));
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_isClosing) {
        event->accept();
        return;
    }

    QSettings s("LinStack", "LinStack");
    const int closeBehavior = qBound(0, s.value("preferences/close_behavior", 1).toInt(), 2);

    if (s.value("preferences/confirm_exit", true).toBool()) {
        QMessageBox confirmBox(this);
        confirmBox.setWindowTitle("Exit LinStack");
        confirmBox.setText("Are you sure you want to close LinStack?");
        if (closeBehavior == 0) {
            confirmBox.setInformativeText(
                "Only the LinStack UI will be closed. The compositor, running Android session, and background service will remain active.");
        } else if (closeBehavior == 2) {
            confirmBox.setInformativeText(
                "The running Android session, compositor, and container service (linstack-container.service) will be stopped.");
        } else {
            confirmBox.setInformativeText("The running Android session and compositor will be stopped.");
        }
        confirmBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
        confirmBox.setDefaultButton(QMessageBox::No);
        confirmBox.setStyleSheet(Theme::cyberEmeraldStyleSheet());

        if (confirmBox.exec() != QMessageBox::Yes) {
            event->ignore();
            return;
        }
    }

    m_isClosing = true;
    qApp->removeEventFilter(this);

    if (s.value("preferences/remember_geometry", true).toBool()) {
        s.setValue("window/fullscreen", isFullScreen());
        if (!isFullScreen() && !isMaximized()) {
            s.setValue("window/geometry", geometry());
        }
    }
    s.sync();

    if (m_canvas && m_canvas->keymapperOverlay() && m_canvas->keymapperOverlay()->translator()) {
        auto *tr = m_canvas->keymapperOverlay()->translator();
        if (tr->isAimLockActive()) {
            tr->setAimLockActive(false, -1);
        }
    }

    // Hide UI immediately for responsive user feedback
    hide();
    QApplication::processEvents();

    if (closeBehavior == 0) {
        LOG_INFO("Core", "Closing LinStack UI only (keeping linstack-compositor, Android session, and container service active)...");
        if (m_canvas) {
            m_canvas->detachCompositorClient();
        }
        if (m_service) {
            m_service->prepareForUiOnlyExit();
        }
    } else if (closeBehavior == 2) {
        unmountShared(true);
        if (m_service) {
            LOG_INFO("Core", "Stopping LinStack session, compositor, and linstack-container.service before exit...");
            m_service->stopSession();
        }
        if (m_canvas) {
            m_canvas->terminateCompositorDaemon();
        }
        if (m_service) {
            m_service->stopContainerServiceSync();
        }
    } else {
        // Gracefully stop Android session & compositor to protect user data integrity
        unmountShared(true);
        if (m_service) {
            LOG_INFO("Core", "Gracefully stopping LinStack session and compositor before exit...");
            m_service->stopSession();
        }
        if (m_canvas) {
            m_canvas->terminateCompositorDaemon();
        }
    }

    event->accept();
}

void MainWindow::syncDpiFromAndroid()
{
    auto *proc = new QProcess(this);
    PathResolver::configureProcess(proc, QStringList() << "prop" << "get" << "persist.linstack.lcd_density");
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, proc](int code, QProcess::ExitStatus) {
        QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        proc->deleteLater();
        bool ok = false;
        int androidDpi = out.toInt(&ok);
        if (code == 0 && ok && androidDpi >= 120 && androidDpi <= 640) {
            QSettings s("LinStack", "LinStack");
            int savedDpi = s.value("display/dpi", 320).toInt();
            if (androidDpi != savedDpi) {
                s.setValue("display/dpi", androidDpi);
                bool isPreset = (androidDpi == 160 || androidDpi == 240 || androidDpi == 320 || androidDpi == 480);
                s.setValue("display/dpi_is_custom", !isPreset);
                if (!isPreset) {
                    s.setValue("display/custom_dpi", androidDpi);
                }
                s.sync();
                qputenv("GRID_UNIT_PX", QByteArray::number(qMax(1, qRound(androidDpi / 20.0))));
                if (m_canvas) {
                    m_canvas->sendGeometryToCompositor();
                }
            }
        }
    });
    proc->start();
}
