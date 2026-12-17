/*
 * LinStack - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y) <httpsgithub.com/modomedoh-a11y/LinStack/modomedoh-a11y/LinStack>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include <QDir>
#include <QSettings>
#include <QTextStream>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QPainter>
#include <QPainterPath>
#include <QMimeData>
#include <QFileInfo>
#include <QDateTime>
#include <QElapsedTimer>
#include <QProcess>
#include <QRect>
#include <QStandardPaths>
#include <QSurfaceFormat>
#include <QTime>
#include <algorithm>
#include <vector>
#include <cstdint>

// EGL cross-context texture sharing (must come before wlroots headers)
#ifndef EGL_NO_X11
#define EGL_NO_X11
#endif
#ifndef EGL_NO_PLATFORM_SPECIFIC_TYPES
#define EGL_NO_PLATFORM_SPECIFIC_TYPES
#endif
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

// DRM fourcc format codes needed for wlr_texture_read_pixels
#include <drm_fourcc.h>

#include <QGuiApplication>
#include <QOpenGLContext>
#include <QScreen>
#include <QThread>
#include <QWindow>
#include <QtGui/qpa/qplatformwindow_p.h>
extern "C" {
    #include <wayland-client.h>
    #include "pointer-constraints-unstable-v1-client-protocol.h"
    #include "relative-pointer-unstable-v1-client-protocol.h"
    }
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <X11/Xlib.h>
#undef None
#undef Bool
#undef Status
#undef KeyPress
#undef KeyRelease
#undef FocusIn
#undef FocusOut
#undef FontChange
#undef CursorShape
#undef Unsorted

#include <cmath>
#include <sys/ioctl.h>
#include <linux/input.h>
#include "AndroidCanvas.h"
#include "KeymapperOverlay.h"
#include "InputTranslator.h"
#include "UInputTouchBridge.h"
#include "Theme.h"
#include "PathResolver.h"
#include "Logger.h"

#include "WaylandSurfaceRenderer.h"
#include "AspectRatioWindow.h"

void AndroidCanvas::PendingRemoteFrame::clear()
{
    for (int fd : fds) {
        if (fd >= 0) {
            ::close(fd);
        }
    }
    fds.clear();
    valid = false;
}

AndroidCanvas::AndroidCanvas(QWidget *parent)
    : QOpenGLWidget(parent)
{
    QSurfaceFormat fmt;
    fmt.setRenderableType(QSurfaceFormat::OpenGLES);
    fmt.setVersion(2, 0);
    fmt.setAlphaBufferSize(0); // Fully opaque, prevents transparent see-through buffer
    bool vsyncOn = QSettings("LinStack", "LinStack").value("perf/vsync", true).toBool();
    fmt.setSwapInterval(vsyncOn ? 1 : 0);
    setFormat(fmt);

    setAcceptDrops(true);
    setAttribute(Qt::WA_Hover, true);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAutoFillBackground(false);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);

    if (QScreen *scr = QGuiApplication::primaryScreen()) {
        QSize s = scr->size();
        if (s.width() > 0 && s.height() > 0) {
            m_baseWidth = s.width();
            m_baseHeight = s.height();
        }
    }
    {
        QSettings settings("LinStack", "LinStack");
        QString resStr = settings.value("display/resolution", "").toString().trimmed();
        if (resStr == "Custom") {
            int cw = settings.value("display/custom_width", m_baseWidth).toInt();
            int ch = settings.value("display/custom_height", m_baseHeight).toInt();
            if (cw >= 320 && ch >= 240) {
                m_baseWidth = cw;
                m_baseHeight = ch;
            }
        } else if (!resStr.isEmpty() && !resStr.startsWith("Native (")) {
            QStringList parts = resStr.split(" x ", Qt::SkipEmptyParts);
            if (parts.size() >= 2) {
                bool okW = false, okH = false;
                int w = parts[0].trimmed().toInt(&okW);
                int h = parts[1].trimmed().section(' ', 0, 0).toInt(&okH);
                if (okW && okH && w > 0 && h > 0) {
                    m_baseWidth = w;
                    m_baseHeight = h;
                }
            }
        }
    }
    m_aspectRatio = std::make_unique<AspectRatioWindow>(m_baseWidth, m_baseHeight);
    m_simulatedActive = true;

    {
        QSettings s("LinStack", "LinStack");
        m_showFpsOverlay = s.value("perf/show_fps", true).toBool();
        m_fpsOverlayScale = qBound(70, s.value("perf/fps_scale", 100).toInt(), 300);
        m_fpsUpdateIntervalMs = qBound(250, s.value("perf/fps_interval_ms", 500).toInt(), 2000);
    }
    setupUi();
    initWaylandCompositor();
    refreshInstalledApps();
}

AndroidCanvas::~AndroidCanvas()
{
    releaseEmbeddedWindow();
    if (isValid() && context() && context()->isValid()) {
        makeCurrent();
        cleanupGlResources();
        doneCurrent();
    } else {
        m_cachedEglImage = nullptr;
        m_cachedEglDpy = nullptr;
        m_surfaceRenderer.reset();
    }
    m_pendingFrame.clear();
    detachCompositorClient();
}

void AndroidCanvas::cleanupGlResources()
{
    if (m_cachedEglImage) {
        EGLDisplay dpy = m_cachedEglDpy ? static_cast<EGLDisplay>(m_cachedEglDpy) : eglGetCurrentDisplay();
        auto destroyFn = reinterpret_cast<PFNEGLDESTROYIMAGEKHRPROC>(eglGetProcAddress("eglDestroyImageKHR"));
        if (dpy != EGL_NO_DISPLAY && destroyFn) {
            destroyFn(dpy, static_cast<EGLImageKHR>(m_cachedEglImage));
        }
        m_cachedEglImage = nullptr;
        m_cachedEglDpy = nullptr;
    }
    m_cachedFrameMode = CachedFrameMode::None;
    m_renderedFrameSeq = 0;
    m_surfaceRenderer.reset();
}

void AndroidCanvas::setupUi()
{
    m_stack = new QStackedWidget(this);
    m_stack->setStyleSheet("background: transparent;");

    // Page 0: Clean Android Launcher (Installed Apps Grid - bypassed by default)
    m_homeWidget = createHomeScreen();
    m_stack->addWidget(m_homeWidget);
    m_stack->hide(); // Boot directly into live Android display viewport

    // Overlay: Keymapper HUD Layer (Active over app viewport)
    m_keymapperOverlay = new KeymapperOverlay(this);
    m_keymapperOverlay->hide();

    connect(m_keymapperOverlay, &KeymapperOverlay::toastRequested, this, [this](const QString &msg) {
        showToast(msg, 3500);
    });
    connect(m_keymapperOverlay, &KeymapperOverlay::aimLockAnchorChanged, this, [this](bool active, QPointF anchorNorm) {
        setAimMode(active, anchorNorm);
    });
    connect(m_keymapperOverlay, &KeymapperOverlay::profileNodesSynced, this, &AndroidCanvas::sendProfileToCompositor);

    // Floating Toast Notification
    m_toastLabel = new QLabel(this);
    m_toastLabel->setAlignment(Qt::AlignCenter);
    m_toastLabel->setStyleSheet(
        "QLabel {"
        "  background-color: #111827;"
        "  color: #00FF66;"
        "  border: 1px solid #10B981;"
        "  border-radius: 8px;"
        "  padding: 8px 18px;"
        "  font-size: 12px;"
        "  font-weight: 700;"
        "}"
    );
    m_toastLabel->hide();

    m_scrollSwipeTimer = new QTimer(this);
    m_scrollSwipeTimer->setInterval(10);
    connect(m_scrollSwipeTimer, &QTimer::timeout, this, [this]() {
        if (!m_scrollSwipeActive) {
            m_scrollSwipeTimer->stop();
            return;
        }
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        const qint64 elapsed = qMax<qint64>(0, now - m_scrollStartMs);
        const double t = qBound(0.0, static_cast<double>(elapsed) / static_cast<double>(m_scrollDurationMs), 1.0);
        // Smooth cubic ease-out curve
        const double ease = 1.0 - std::pow(1.0 - t, 3.0);

        m_scrollCurrentPos = m_scrollStartPos + (m_scrollTargetPos - m_scrollStartPos) * ease;
        const int curX = qRound(m_scrollCurrentPos.x());
        const int curY = qRound(m_scrollCurrentPos.y());

        if (m_ipcFd >= 0) {
            sendMouseEventToCompositor(linstack::ipc::MOUSE_MOVE, 0, curX, curY, 0.0f, 0.0f);
        }

        if (t >= 1.0) {
            m_scrollSwipeTimer->stop();
            m_scrollSwipeActive = false;
            if (m_ipcFd >= 0) {
                sendMouseEventToCompositor(linstack::ipc::MOUSE_UP, 1, curX, curY, 0.0f, 0.0f);
            }
        }
    });

    m_toastTimer = new QTimer(this);
    m_toastTimer->setSingleShot(true);
    connect(m_toastTimer, &QTimer::timeout, m_toastLabel, &QLabel::hide);
}

QWidget *AndroidCanvas::createHomeScreen()
{
    auto *home = new QWidget(this);
    home->setStyleSheet("background-color: #0B0F19;");

    auto *mainLayout = new QVBoxLayout(home);
    mainLayout->setContentsMargins(28, 16, 28, 20);
    mainLayout->setSpacing(16);

    // 1. Android Status Bar Simulation
    auto *statusBar = new QWidget(home);
    statusBar->setFixedHeight(24);
    statusBar->setStyleSheet("background: transparent;");
    auto *sbLayout = new QHBoxLayout(statusBar);
    sbLayout->setContentsMargins(4, 0, 4, 0);

    auto *osInfo = new QLabel("⚡ LinStack Android | Mesa DRI3 Zero-Copy (wlroots) | 120 FPS", statusBar);
    osInfo->setStyleSheet("color: #6B7280; font-size: 11px; font-weight: 600; font-family: monospace;");
    sbLayout->addWidget(osInfo);

    sbLayout->addStretch(1);

    auto *clockLabel = new QLabel(QTime::currentTime().toString("hh:mm AP"), statusBar);
    clockLabel->setStyleSheet("color: #9CA3AF; font-size: 11px; font-weight: 600; font-family: monospace;");
    sbLayout->addWidget(clockLabel);

    auto *batteryWifi = new QLabel("100% 🔋  5G 📶", statusBar);
    batteryWifi->setStyleSheet("color: #10B981; font-size: 11px; font-weight: 600;");
    sbLayout->addWidget(batteryWifi);

    mainLayout->addWidget(statusBar);

    // 2. Installed Apps Header & Refresh Action
    auto *headerRow = new QHBoxLayout();
    headerRow->setContentsMargins(4, 8, 4, 0);

    auto *titleLbl = new QLabel("INSTALLED ANDROID APPS", home);
    titleLbl->setStyleSheet("color: #00FF66; font-size: 12px; font-weight: 800; letter-spacing: 1.5px;");
    headerRow->addWidget(titleLbl);

    auto *countBadge = new QLabel(QString("%1 Apps").arg(m_installedApps.size()), home);
    countBadge->setStyleSheet("background-color: rgba(16, 185, 129, 0.15); color: #10B981; border: 1px solid rgba(16, 185, 129, 0.4); border-radius: 4px; padding: 2px 7px; font-size: 10px; font-weight: 700;");
    headerRow->addWidget(countBadge);

    headerRow->addStretch(1);

    auto *btnRefresh = new QPushButton("🔄 Refresh Apps", home);
    btnRefresh->setCursor(Qt::PointingHandCursor);
    btnRefresh->setStyleSheet(
        "QPushButton { background: #161F30; color: #9CA3AF; border: 1px solid #1F2937; border-radius: 4px; padding: 4px 10px; font-size: 11px; font-weight: 600; }"
        "QPushButton:hover { background: #1E293B; border-color: #10B981; color: #00FF66; }"
    );
    connect(btnRefresh, &QPushButton::clicked, this, &AndroidCanvas::refreshInstalledApps);
    headerRow->addWidget(btnRefresh);

    mainLayout->addLayout(headerRow);

    // 3. Grid Area for Dynamically Fetched Apps
    auto *scrollArea = new QScrollArea(home);
    scrollArea->setWidgetResizable(true);
    scrollArea->setStyleSheet("QScrollArea { border: none; background: transparent; }");

    m_appsGridContainer = new QWidget(scrollArea);
    m_appsGridContainer->setStyleSheet("background: transparent;");
    scrollArea->setWidget(m_appsGridContainer);

    mainLayout->addWidget(scrollArea, 1);

    return home;
}

void AndroidCanvas::refreshInstalledApps()
{
    m_installedApps.clear();

    QString appDir = QDir::homePath() + "/.local/share/applications";
    QDir dir(appDir);
    QStringList filters;
    filters << "linstack.*.desktop" << "waydroid.*.desktop";
    dir.setNameFilters(filters);

    QFileInfoList list = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
    for (const auto &fileInfo : list) {
        QFile file(fileInfo.absoluteFilePath());
        if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QTextStream in(&file);
            QString name;
            QString exec;
            QString pkg;

            while (!in.atEnd()) {
                QString line = in.readLine().trimmed();
                if (line.startsWith("Name=")) {
                    name = line.mid(5).trimmed();
                } else if (line.startsWith("Exec=")) {
                    exec = line.mid(5).trimmed();
                    if (exec.contains("app launch ")) {
                        QString p = exec.section("app launch ", 1, 1).section(" ", 0, 0);
                        if (!p.isEmpty()) pkg = p;
                    }
                }
            }

            if (name.isEmpty()) {
                name = fileInfo.baseName();
            }
            if (pkg.isEmpty()) {
                pkg = fileInfo.baseName().remove("linstack.").remove("waydroid.");
            }

            AndroidAppEntry entry;
            entry.displayName = name;
            entry.packageName = pkg;
            entry.iconType = Theme::IconType::AndroidRecent;
            entry.accentColor = Theme::ColorNeon;
            entry.isGame = true;
            m_installedApps.append(entry);
        }
    }

    if (m_installedApps.isEmpty()) {
        AndroidAppEntry defaultBrowser;
        defaultBrowser.displayName = "Chromium Browser";
        defaultBrowser.packageName = "org.chromium.webview_shell";
        defaultBrowser.iconType = Theme::IconType::AndroidHome;
        defaultBrowser.accentColor = Theme::ColorMint;
        defaultBrowser.isGame = false;
        m_installedApps.append(defaultBrowser);

        AndroidAppEntry defaultSettings;
        defaultSettings.displayName = "Android Settings";
        defaultSettings.packageName = "com.android.settings";
        defaultSettings.iconType = Theme::IconType::Settings;
        defaultSettings.accentColor = Theme::ColorEmerald;
        defaultSettings.isGame = false;
        m_installedApps.append(defaultSettings);
    }

    rebuildAppsGrid();
}

void AndroidCanvas::rebuildAppsGrid()
{
    if (!m_appsGridContainer) return;

    if (m_appsGridContainer->layout()) {
        QLayoutItem *child;
        while ((child = m_appsGridContainer->layout()->takeAt(0)) != nullptr) {
            delete child->widget();
            delete child;
        }
        delete m_appsGridContainer->layout();
    }

    auto *grid = new QGridLayout(m_appsGridContainer);
    grid->setContentsMargins(12, 12, 12, 12);
    grid->setHorizontalSpacing(18);
    grid->setVerticalSpacing(20);

    const int cols = 5;
    for (int i = 0; i < m_installedApps.size(); ++i) {
        QWidget *card = createAppCard(m_installedApps[i]);
        grid->addWidget(card, i / cols, i % cols);
    }

    for (int col = 0; col < cols; ++col) {
        grid->setColumnStretch(col, 1);
    }
}

QWidget *AndroidCanvas::createAppCard(const AndroidAppEntry &app)
{
    auto *card = new QWidget(m_appsGridContainer);
    card->setFixedSize(140, 150);
    card->setCursor(Qt::PointingHandCursor);
    card->setStyleSheet(
        "QWidget {"
        "  background-color: #111827;"
        "  border: 1px solid #1F2937;"
        "  border-radius: 12px;"
        "}"
        "QWidget:hover {"
        "  background-color: #161F30;"
        "  border-color: #10B981;"
        "}"
    );

    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(12, 16, 12, 12);
    cardLayout->setSpacing(8);
    cardLayout->setAlignment(Qt::AlignCenter);

    auto *iconLabel = new QLabel(card);
    iconLabel->setFixedSize(54, 54);
    iconLabel->setAlignment(Qt::AlignCenter);
    iconLabel->setPixmap(Theme::renderIconPixmap(app.iconType, app.accentColor, 36));
    iconLabel->setStyleSheet(
        QString("background-color: rgba(%1, %2, %3, 0.12); border-radius: 14px; border: 1px solid rgba(%1, %2, %3, 0.3);")
            .arg(app.accentColor.red())
            .arg(app.accentColor.green())
            .arg(app.accentColor.blue())
    );
    cardLayout->addWidget(iconLabel, 0, Qt::AlignCenter);

    auto *nameLabel = new QLabel(app.displayName, card);
    nameLabel->setAlignment(Qt::AlignCenter);
    nameLabel->setWordWrap(true);
    nameLabel->setStyleSheet("color: #F9FAFB; font-size: 11px; font-weight: 700; background: transparent; border: none;");
    cardLayout->addWidget(nameLabel);

    auto *pkgLabel = new QLabel(app.packageName.section('.', -1), card);
    pkgLabel->setAlignment(Qt::AlignCenter);
    pkgLabel->setStyleSheet("color: #6B7280; font-size: 9px; font-weight: 600; font-family: monospace; background: transparent; border: none;");
    cardLayout->addWidget(pkgLabel);

    auto *btnClick = new QPushButton(card);
    btnClick->setGeometry(0, 0, 140, 150);
    btnClick->setStyleSheet("background: transparent; border: none;");
    btnClick->setCursor(Qt::PointingHandCursor);
    connect(btnClick, &QPushButton::clicked, this, [this, app]() {
        handleAppCardClicked(app.packageName, app.displayName);
    });

    return card;
}

void AndroidCanvas::handleAppCardClicked(const QString &packageName, const QString &displayName)
{
    launchAndEmbedApp(packageName, displayName);
}

void AndroidCanvas::launchAndEmbedApp(const QString &packageName, const QString &displayName)
{
    m_activePackage = packageName;

    if (m_keymapperOverlay) {
        m_keymapperOverlay->setCurrentAppId(packageName);
    }

    emit appLaunchRequested(packageName, displayName);


    m_simulatedActive = true;
    if (m_stack) {
        m_stack->hide();
    }

    showToast(QString("Launching %1 inside LinStack native viewport (zero-copy DMA-BUF)...").arg(displayName), 3500);
    PathResolver::startDetachedLinstack(QStringList() << "app" << "launch" << packageName);
    update();
}

bool AndroidCanvas::embedWindow(WId winId)
{
    Q_UNUSED(winId);
    m_simulatedActive = true;
    if (m_stack) m_stack->hide();
    update();
    return true;
}

bool AndroidCanvas::embedWindow(QWindow *foreignWindow)
{
    Q_UNUSED(foreignWindow);
    m_simulatedActive = true;
    if (m_stack) m_stack->hide();
    update();
    return true;
}

void AndroidCanvas::releaseEmbeddedWindow()
{
    if (m_aimModeActive) {
        setAimMode(false);
    }

    m_simulatedActive = true;
    if (m_stack) {
        m_stack->hide();
    }
    setKeymapperVisible(false);
    emit windowReleased();
    update();
}

void AndroidCanvas::setOrientation(Orientation orientation)
{
    m_orientation = orientation;
    updateCanvasGeometry();
    showToast(orientation == Orientation::Landscape ? "Screen rotated to Landscape (16:9)"
                                                    : "Screen rotated to Portrait (9:16)");
}

void AndroidCanvas::setFpsOverlaySettings(bool show, int scalePercent, int intervalMs)
{
    m_showFpsOverlay = show;
    m_fpsOverlayScale = qBound(70, scalePercent, 300);
    m_fpsUpdateIntervalMs = qBound(250, intervalMs, 2000);
    if (m_ipcFd >= 0) {
        linstack::ipc::FpsIntervalPayload fp{};
        fp.intervalMs = static_cast<uint32_t>(m_fpsUpdateIntervalMs);
        linstack::ipc::sendIpcPacket(m_ipcFd, linstack::ipc::MsgType::SetFpsInterval, &fp, sizeof(fp));
    }
    update();
}

void AndroidCanvas::setVsyncEnabled(bool enabled)
{
    QSurfaceFormat fmt = format();
    fmt.setSwapInterval(enabled ? 1 : 0);
    setFormat(fmt);
    if (context() && context()->surface()) {
        makeCurrent();
        if (EGLDisplay dpy = eglGetCurrentDisplay(); dpy != EGL_NO_DISPLAY) {
            eglSwapInterval(dpy, enabled ? 1 : 0);
        }
        doneCurrent();
    }
}

void AndroidCanvas::setEcoMode(bool active)
{
    m_ecoModeActive = active;
    if (m_ipcFd >= 0) {
        linstack::ipc::EcoModePayload ep{};
        ep.active = active ? 1 : 0;
        linstack::ipc::sendIpcPacket(m_ipcFd, linstack::ipc::MsgType::SetEcoMode, &ep, sizeof(ep));
    }
    update();
}

void AndroidCanvas::setBaseResolution(int baseWidth, int baseHeight)
{
    m_baseWidth  = qMax(1, baseWidth);
    m_baseHeight = qMax(1, baseHeight);
    if (m_aspectRatio) {
        m_aspectRatio->setTargetResolution(m_baseWidth, m_baseHeight);
    }
    if (m_ipcFd >= 0) {
        linstack::ipc::ResolutionPayload r{};
        r.baseWidth = m_baseWidth;
        r.baseHeight = m_baseHeight;
        r.fps = qBound(15, QSettings("LinStack", "LinStack").value("perf/fps", 60).toInt(), 240);
        linstack::ipc::sendIpcPacket(m_ipcFd, linstack::ipc::MsgType::SetResolution, &r, sizeof(r));
    }
    updateCanvasGeometry();
    update();
}

void AndroidCanvas::updateCanvasGeometry()
{
    int arW = (m_orientation == Orientation::Landscape) ? m_baseWidth  : m_baseHeight;
    int arH = (m_orientation == Orientation::Landscape) ? m_baseHeight : m_baseWidth;

    if (m_aspectRatio) {
        m_aspectRatio->setTargetResolution(arW, arH);
        ViewportRect vp = m_aspectRatio->computeViewport(width(), height());
        m_viewportRect = QRect(vp.x, vp.y, vp.width, vp.height);
        sendGeometryToCompositor();
    }

    if (m_stack) {
        m_stack->setGeometry(m_viewportRect);
    }

    if (m_keymapperOverlay) {
        m_keymapperOverlay->setGeometry(m_viewportRect);
        if (m_keymapperOverlay->translator()) {
            m_keymapperOverlay->translator()->setScreenGeometry(m_baseWidth, m_baseHeight);
        }
    }

    if (m_toastLabel) {
        m_toastLabel->adjustSize();
        m_toastLabel->move(
            m_viewportRect.x() + (m_viewportRect.width()  - m_toastLabel->width())  / 2,
            m_viewportRect.y() +  m_viewportRect.height() - m_toastLabel->height() - 28
        );
    }
}

bool AndroidCanvas::event(QEvent *e)
{
    if (e->type() == QEvent::ScreenChangeInternal) {
        sendGeometryToCompositor();
    }
    return QOpenGLWidget::event(e);
}

void AndroidCanvas::initializeGL()
{
    LOG_INFO("AndroidCanvas", "Initializing OpenGL ES 2.0 / Cached DMA-BUF Client Renderer...");
    m_cachedEglImage = nullptr;
    m_cachedEglDpy = nullptr;
    m_cachedFrameMode = CachedFrameMode::None;
    m_renderedFrameSeq = 0;

    m_surfaceRenderer = std::make_unique<WaylandSurfaceRenderer>();
    if (!m_surfaceRenderer->initialize()) {
        LOG_CRITICAL("AndroidCanvas", "Failed to compile zero-copy GLES2 shader program");
    } else {
        LOG_INFO("AndroidCanvas", "Zero-copy Wayland Surface GLES2 Renderer initialized successfully.");
    }

    if (QOpenGLContext *ctx = context()) {
        if (m_glCtxDestroyConn) {
            disconnect(m_glCtxDestroyConn);
        }
        m_glCtxDestroyConn = connect(ctx, &QOpenGLContext::aboutToBeDestroyed, this, [this]() {
            cleanupGlResources();
        }, Qt::DirectConnection);
    }
}

void AndroidCanvas::paintGL()
{
    const qreal dpr = devicePixelRatioF();
    int w = qRound(width() * dpr);
    int h = qRound(height() * dpr);
    if (w <= 0 || h <= 0) return;

    glClearColor(0.05f, 0.05f, 0.07f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    ViewportRect vp;
    if (m_aspectRatio) {
        vp = m_aspectRatio->computeViewport(w, h);
        ViewportRect logicalVp = m_aspectRatio->computeViewport(width(), height());
        m_viewportRect = QRect(logicalVp.x, logicalVp.y, logicalVp.width, logicalVp.height);
    } else {
        vp = ViewportRect{0, 0, w, h};
        m_viewportRect = QRect(0, 0, width(), height());
    }

    if (!m_surfaceRenderer) return;
    if (vp.x > 0 || vp.y > 0) {
        m_surfaceRenderer->clearLetterboxBars(vp, w, h);
    }

    bool needAck = false;
    uint64_t ackSeq = 0;
    bool importFailed = false;

    if (m_pendingFrame.valid && m_pendingFrame.meta.frameSeq != m_renderedFrameSeq) {
        PendingRemoteFrame frame = std::move(m_pendingFrame);
        m_pendingFrame.valid = false;
        m_pendingFrame.fds.clear();

        ackSeq = frame.meta.frameSeq;
        needAck = true;

        if (frame.meta.kind == linstack::ipc::FRAME_KIND_DMABUF) {
            EGLDisplay qtDpy = eglGetCurrentDisplay();
            static auto s_eglCreateImageKHR = reinterpret_cast<PFNEGLCREATEIMAGEKHRPROC>(
                eglGetProcAddress("eglCreateImageKHR"));
            static auto s_eglDestroyImageKHR = reinterpret_cast<PFNEGLDESTROYIMAGEKHRPROC>(
                eglGetProcAddress("eglDestroyImageKHR"));

            if (qtDpy != EGL_NO_DISPLAY && s_eglCreateImageKHR && s_eglDestroyImageKHR &&
                frame.meta.nPlanes > 0 && frame.fds.size() >= frame.meta.nPlanes) {
                std::vector<EGLint> attribs = {
                    EGL_WIDTH, static_cast<EGLint>(frame.meta.width),
                    EGL_HEIGHT, static_cast<EGLint>(frame.meta.height),
                    EGL_LINUX_DRM_FOURCC_EXT, static_cast<EGLint>(frame.meta.format)
                };

                const EGLint planeFdKeys[]    = { EGL_DMA_BUF_PLANE0_FD_EXT, EGL_DMA_BUF_PLANE1_FD_EXT, EGL_DMA_BUF_PLANE2_FD_EXT, EGL_DMA_BUF_PLANE3_FD_EXT };
                const EGLint planeOffKeys[]   = { EGL_DMA_BUF_PLANE0_OFFSET_EXT, EGL_DMA_BUF_PLANE1_OFFSET_EXT, EGL_DMA_BUF_PLANE2_OFFSET_EXT, EGL_DMA_BUF_PLANE3_OFFSET_EXT };
                const EGLint planePitchKeys[] = { EGL_DMA_BUF_PLANE0_PITCH_EXT, EGL_DMA_BUF_PLANE1_PITCH_EXT, EGL_DMA_BUF_PLANE2_PITCH_EXT, EGL_DMA_BUF_PLANE3_PITCH_EXT };
                const EGLint planeModLoKeys[] = { EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE1_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE2_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE3_MODIFIER_LO_EXT };
                const EGLint planeModHiKeys[] = { EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT, EGL_DMA_BUF_PLANE1_MODIFIER_HI_EXT, EGL_DMA_BUF_PLANE2_MODIFIER_HI_EXT, EGL_DMA_BUF_PLANE3_MODIFIER_HI_EXT };

                for (uint32_t i = 0; i < frame.meta.nPlanes && i < 4; ++i) {
                    attribs.push_back(planeFdKeys[i]);
                    attribs.push_back(frame.fds[i]);
                    attribs.push_back(planeOffKeys[i]);
                    attribs.push_back(static_cast<EGLint>(frame.meta.offset[i]));
                    attribs.push_back(planePitchKeys[i]);
                    attribs.push_back(static_cast<EGLint>(frame.meta.stride[i]));

                    if (frame.meta.modifier != DRM_FORMAT_MOD_INVALID) {
                        attribs.push_back(planeModLoKeys[i]);
                        attribs.push_back(static_cast<EGLint>(frame.meta.modifier & 0xFFFFFFFFu));
                        attribs.push_back(planeModHiKeys[i]);
                        attribs.push_back(static_cast<EGLint>(frame.meta.modifier >> 32));
                    }
                }
                attribs.push_back(EGL_NONE);

                EGLImageKHR newImg = s_eglCreateImageKHR(
                    qtDpy, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, nullptr, attribs.data());
                frame.clear(); // Close received DMA-BUF FDs immediately after import

                if (newImg != EGL_NO_IMAGE_KHR && m_surfaceRenderer->uploadEglImage(newImg)) {
                    if (m_cachedEglImage && m_cachedEglDpy) {
                        s_eglDestroyImageKHR(static_cast<EGLDisplay>(m_cachedEglDpy),
                                             static_cast<EGLImageKHR>(m_cachedEglImage));
                    }
                    m_cachedEglImage = newImg;
                    m_cachedEglDpy = qtDpy;
                    m_cachedFrameMode = CachedFrameMode::DmaBufEgl;
                    m_renderedFrameSeq = frame.meta.frameSeq;
                    m_cachedFrameW = static_cast<int>(frame.meta.width);
                    m_cachedFrameH = static_cast<int>(frame.meta.height);
                } else {
                    if (newImg != EGL_NO_IMAGE_KHR) {
                        s_eglDestroyImageKHR(qtDpy, newImg);
                    }
                    importFailed = true;
                    static bool loggedOnce = false;
                    if (!loggedOnce) {
                        loggedOnce = true;
                        LOG_WARN("AndroidCanvas", QString("DMA-BUF EGLImage creation failed (err: 0x%1, planes: %2) - requesting memfd SHM fallback!")
                                                      .arg(eglGetError(), 0, 16).arg(frame.meta.nPlanes));
                    }
                }
            } else {
                frame.clear();
                importFailed = true;
            }
        } else if (frame.meta.kind == linstack::ipc::FRAME_KIND_SHM_MEMFD) {
            if (!frame.fds.empty() && frame.fds[0] >= 0 && frame.meta.bufferSize > 0) {
                void *mapped = ::mmap(nullptr, frame.meta.bufferSize, PROT_READ, MAP_SHARED, frame.fds[0], 0);
                if (mapped != MAP_FAILED) {
                    if (m_surfaceRenderer->uploadCpuPixels(
                            static_cast<const uint8_t *>(mapped),
                            static_cast<int>(frame.meta.width),
                            static_cast<int>(frame.meta.height))) {
                        if (m_cachedEglImage && m_cachedEglDpy) {
                            if (auto destroyFn = reinterpret_cast<PFNEGLDESTROYIMAGEKHRPROC>(
                                    eglGetProcAddress("eglDestroyImageKHR"))) {
                                destroyFn(static_cast<EGLDisplay>(m_cachedEglDpy),
                                          static_cast<EGLImageKHR>(m_cachedEglImage));
                            }
                            m_cachedEglImage = nullptr;
                            m_cachedEglDpy = nullptr;
                        }
                        m_cachedFrameMode = CachedFrameMode::CpuShm;
                        m_renderedFrameSeq = frame.meta.frameSeq;
                        m_cachedFrameW = static_cast<int>(frame.meta.width);
                        m_cachedFrameH = static_cast<int>(frame.meta.height);
                    }
                    ::munmap(mapped, frame.meta.bufferSize);
                }
            }
            frame.clear();
        } else {
            frame.clear();
        }
    }

    if (m_cachedFrameW > 0 && m_cachedFrameH > 0 &&
        (m_cachedFrameW != m_baseWidth || m_cachedFrameH != m_baseHeight)) {
        m_baseWidth = m_cachedFrameW;
        m_baseHeight = m_cachedFrameH;
        if (m_keymapperOverlay && m_keymapperOverlay->translator()) {
            m_keymapperOverlay->translator()->setScreenGeometry(m_baseWidth, m_baseHeight);
        }
        updateCanvasGeometry();
        if (m_aspectRatio) {
            m_aspectRatio->setTargetResolution(m_baseWidth, m_baseHeight);
            vp = m_aspectRatio->computeViewport(w, h);
            ViewportRect logicalVp = m_aspectRatio->computeViewport(width(), height());
            m_viewportRect = QRect(logicalVp.x, logicalVp.y, logicalVp.width, logicalVp.height);
        }
    }

    if (m_cachedFrameMode == CachedFrameMode::DmaBufEgl) {
        m_surfaceRenderer->drawEglImage(vp, w, h);
    } else if (m_cachedFrameMode == CachedFrameMode::CpuShm) {
        m_surfaceRenderer->drawCpuTexture(vp, w, h);
    }

    if (needAck) {
        sendFrameAckToCompositor(ackSeq, importFailed);
    }
}



void AndroidCanvas::resizeGL(int w, int h)
{
    Q_UNUSED(w);
    Q_UNUSED(h);
    updateCanvasGeometry();
}

void AndroidCanvas::resizeEvent(QResizeEvent *event)
{
    QOpenGLWidget::resizeEvent(event);
    updateCanvasGeometry();
}

void AndroidCanvas::paintEvent(QPaintEvent *event)
{
    QOpenGLWidget::paintEvent(event);

    const bool isFullscreenNow = (window() && window()->isFullScreen());
    if (m_hasFirstFrame && !m_isDragOver && (!m_showFpsOverlay || !isFullscreenNow)) return;

    if (!isValid()) return;


    QPainter p(this);
    if (!p.isActive()) return;
    p.setRenderHint(QPainter::Antialiasing, true);

    // If first Android frame has not arrived yet, display a clean "Booting Android..." splash screen
    if (!m_hasFirstFrame) {
        const qreal cx = width() / 2.0;
        const qreal cy = height() / 2.0;

        p.setPen(Theme::ColorNeon);
        QFont fTitle = p.font();
        fTitle.setPointSize(18);
        fTitle.setBold(true);
        p.setFont(fTitle);
        p.drawText(QRectF(cx - 250, cy - 45, 500, 36), Qt::AlignCenter, "⚡ Booting Android...");

        p.setPen(Theme::ColorMint);
        QFont fSub = p.font();
        fSub.setPointSize(11);
        fSub.setBold(false);
        p.setFont(fSub);
        p.drawText(QRectF(cx - 250, cy, 500, 24), Qt::AlignCenter, "Initializing Wayland DMA-BUF hardware session...");

        p.setPen(Theme::ColorTextDim);
        QFont fDetail = p.font();
        fDetail.setPointSize(9);
        fDetail.setFamily("monospace");
        p.setFont(fDetail);
        p.drawText(QRectF(cx - 250, cy + 30, 500, 20), Qt::AlignCenter, "Direct OpenGL ES 2.0 / Mesa DRI3 Viewport Active");
    }

    if (m_isDragOver) {
        p.fillRect(rect(), QColor(11, 15, 25, 230));

        QPen pen(Theme::ColorNeon, 3.0, Qt::DashLine);
        p.setPen(pen);
        p.drawRoundedRect(rect().adjusted(16, 16, -16, -16), 16, 16);

        const qreal cx = width() / 2.0;
        const qreal cy = height() / 2.0;

        p.setPen(Theme::ColorTextPrimary);
        QFont f = p.font();
        f.setPointSize(16);
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRectF(cx - 200, cy - 30, 400, 30), Qt::AlignCenter, "📦 Drop APK to Install");

        p.setPen(Theme::ColorMint);
        f.setPointSize(11);
        f.setBold(false);
        p.setFont(f);
        p.drawText(QRectF(cx - 200, cy + 5, 400, 24), Qt::AlignCenter, "Direct injection into LinStack container environment");
    }

    const bool isFullscreen = (window() && window()->isFullScreen());
    if (m_hasFirstFrame && m_showFpsOverlay && isFullscreen) {
        const qreal sc = qBound(0.7, m_fpsOverlayScale / 100.0, 3.0);
        const QRect &vp = m_viewportRect.isValid() ? m_viewportRect : rect();

        QFont f = p.font();
        f.setFamily("monospace");
        f.setPointSizeF(9.5 * sc);
        f.setBold(true);
        p.setFont(f);

        int displayFps = m_ecoModeActive ? 1 : m_currentAndroidFps;
        QString fpsStr = QString("%1 FPS").arg(displayFps);

        QFontMetricsF fm(f);
        const qreal padX = 5.0 * sc;
        const qreal padY = 2.0 * sc;
        const qreal badgeW = fm.horizontalAdvance(fpsStr) + padX * 2.0;
        const qreal badgeH = fm.height() + padY * 2.0;

        // Flush directly against the bottom-left corner (margin = 0)
        QRectF hudRect(vp.x(), vp.y() + vp.height() - badgeH, badgeW, badgeH);

        p.setBrush(QColor(11, 15, 25, 220));
        QColor borderColor = m_ecoModeActive ? Theme::ColorWarning : Theme::ColorEmerald;
        p.setPen(QPen(borderColor, 1.0));
        p.drawRect(hudRect);

        p.setPen(m_ecoModeActive ? Theme::ColorWarning : Theme::ColorNeon);
        p.drawText(hudRect, Qt::AlignCenter, fpsStr);
    }
}

bool AndroidCanvas::tryConnectCompositorSocket()
{
    if (m_ipcFd >= 0) {
        return true;
    }

    const std::string sockStd = m_compositorSocketPath.toStdString();
    int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return false;
    }

    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    if (sockStd.size() >= sizeof(addr.sun_path)) {
        ::close(fd);
        return false;
    }
    std::strncpy(addr.sun_path, sockStd.c_str(), sizeof(addr.sun_path) - 1);

    if (::connect(fd, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        return false;
    }

    int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags >= 0) {
        ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }

    m_ipcFd = fd;
    m_ipcReader.reset();
    m_ipcNotifier = new QSocketNotifier(m_ipcFd, QSocketNotifier::Read, this);
    connect(m_ipcNotifier, &QSocketNotifier::activated, this, &AndroidCanvas::processCompositorMessages);

    QSettings settings("LinStack", "LinStack");
    linstack::ipc::ClientHelloPayload hello{};
    hello.version = linstack::ipc::kIpcVersion;
    hello.targetWidth = static_cast<uint32_t>(m_baseWidth);
    hello.targetHeight = static_cast<uint32_t>(m_baseHeight);
    if (!settings.contains("perf/fps")) {
        int defaultFps = 60;
        if (QScreen *scr = QGuiApplication::primaryScreen()) {
            if (scr->refreshRate() >= 24.0) {
                defaultFps = qBound(30, qRound(scr->refreshRate()), 240);
            }
        }
        settings.setValue("perf/fps", defaultFps);
    }
    hello.targetFps = static_cast<uint32_t>(qBound(15, settings.value("perf/fps", 60).toInt(), 240));
    hello.densityDpi = 0;
    hello.keymapperVisible = isKeymapperVisible() ? 1 : 0;
    const bool forceSw = settings.value("advanced/swiftshader", false).toBool();
    const bool directDma = settings.value("advanced/direct_dmabuf", true).toBool();
    hello.preferShm = (forceSw || !directDma) ? 1 : 0;

    if (!linstack::ipc::sendIpcPacket(m_ipcFd, linstack::ipc::MsgType::ClientHello, &hello, sizeof(hello))) {
        detachCompositorClient();
        return false;
    }

    sendGeometryToCompositor();
    sendProfileToCompositor();
    setFpsOverlaySettings(m_showFpsOverlay, m_fpsOverlayScale, m_fpsUpdateIntervalMs);
    return true;
}

void AndroidCanvas::initWaylandCompositor()
{
    const std::string rawId = qEnvironmentVariable("LINSTACK_INSTANCE_ID", QStringLiteral("0")).trimmed().toStdString();
    const std::string sanitizedId = linstack::ipc::sanitizeInstanceId(rawId);
    m_instanceId = QString::fromStdString(sanitizedId);
    m_waylandSocketName = QString::fromStdString(linstack::ipc::waylandSocketNameForInstance(sanitizedId));
    m_compositorSocketPath = QString::fromStdString(linstack::ipc::compositorSocketPath(sanitizedId));
    qputenv("LINSTACK_INSTANCE_ID", m_instanceId.toUtf8());
    qputenv("LINSTACK_WAYLAND_DISPLAY", m_waylandSocketName.toUtf8());

    if (m_ipcFd >= 0) {
        return;
    }

    m_reconnectedActiveSession = false;
    bool connected = tryConnectCompositorSocket();

    if (!connected) {
        int fps = QSettings("LinStack", "LinStack").value("perf/fps", 0).toInt();
        if (fps <= 0) {
            fps = 60;
            if (QScreen *scr = this->screen() ? this->screen() : QGuiApplication::primaryScreen()) {
                if (scr->refreshRate() > 1.0) {
                    fps = qRound(scr->refreshRate());
                }
            }
        }
        fps = qBound(15, fps, 240);

        const QString compositorExe = PathResolver::resolveCompositorExecutable();
        const QString logPath = PathResolver::userStateDir() + QString("/compositor-%1.log").arg(m_instanceId);

        QProcess proc;
        QProcessEnvironment compEnv = QProcessEnvironment::systemEnvironment();
        QSettings uiSettings("LinStack", "LinStack");
        if (uiSettings.value("advanced/swiftshader", false).toBool()) {
            compEnv.insert("LINSTACK_FORCE_SW", "1");
            compEnv.insert("LIBGL_ALWAYS_SOFTWARE", "1");
        }
        QString customDrm = uiSettings.value("graphics/drm_device", "").toString();
        if (!customDrm.isEmpty() && !compEnv.contains("LINSTACK_DRM_DEVICE")) {
            compEnv.insert("LINSTACK_DRM_DEVICE", customDrm);
        }
        proc.setProcessEnvironment(compEnv);
        proc.setProgram(compositorExe);
        proc.setArguments(QStringList()
                          << "--instance" << m_instanceId
                          << "--width" << QString::number(m_baseWidth)
                          << "--height" << QString::number(m_baseHeight)
                          << "--fps" << QString::number(fps));
        proc.setStandardInputFile(QProcess::nullDevice());
        proc.setStandardOutputFile(logPath, QIODevice::Append);
        proc.setStandardErrorFile(logPath, QIODevice::Append);

        qint64 pid = 0;
        if (!proc.startDetached(&pid)) {
            LOG_CRITICAL("AndroidCanvas", QString("Failed to spawn linstack-compositor (%1)").arg(compositorExe));
            return;
        }
        m_compositorPid = pid;
        LOG_INFO("AndroidCanvas", QString("Spawned linstack-compositor daemon (PID %1, instance %2, log: %3)")
                                      .arg(pid).arg(m_instanceId, logPath));

        for (int attempt = 0; attempt < 160; ++attempt) {
            if (tryConnectCompositorSocket()) {
                connected = true;
                break;
            }
            QThread::msleep(15);
        }
    }

    if (!connected) {
        LOG_CRITICAL("AndroidCanvas", QString("Timed out connecting to linstack-compositor IPC socket: %1")
                                          .arg(m_compositorSocketPath));
        return;
    }

    for (int i = 0; i < 25 && m_ipcFd >= 0; ++i) {
        struct pollfd pfd{};
        pfd.fd = m_ipcFd;
        pfd.events = POLLIN;
        if (::poll(&pfd, 1, 10) > 0 && (pfd.revents & POLLIN)) {
            processCompositorMessages();
            if (m_compositorPid > 0) {
                break;
            }
        }
    }

    LOG_INFO("AndroidCanvas", QString("Connected to linstack-compositor IPC (%1 | socket: %2 | reconnected: %3)")
                                  .arg(m_compositorSocketPath,
                                       m_waylandSocketName,
                                       m_reconnectedActiveSession ? "yes" : "no"));
}

void AndroidCanvas::processCompositorMessages()
{
    if (m_ipcFd < 0) return;

    std::vector<linstack::ipc::IpcMessage> msgs;
    const bool ok = m_ipcReader.readAvailable(m_ipcFd, msgs);

    for (auto &msg : msgs) {
        switch (msg.type) {
            case linstack::ipc::MsgType::DaemonHello: {
                if (msg.payload.size() >= sizeof(linstack::ipc::DaemonHelloPayload)) {
                    linstack::ipc::DaemonHelloPayload hello{};
                    std::memcpy(&hello, msg.payload.data(), sizeof(hello));
                    if (hello.compositorPid > 0) {
                        m_compositorPid = static_cast<qint64>(hello.compositorPid);
                    }
                    m_remoteWaylandClientConnected = (hello.hasWaylandClient != 0);
                    m_remoteSmartCasting = (hello.smartCasting != 0);
                    if (hello.hasActiveSurface != 0) {
                        m_reconnectedActiveSession = true;
                    }
                    LOG_INFO("AndroidCanvas", QString("DaemonHello: pid=%1 waylandClient=%2 activeSurface=%3 (%4x%5 @ %6Hz)")
                                                  .arg(m_compositorPid)
                                                  .arg(hello.hasWaylandClient)
                                                  .arg(hello.hasActiveSurface)
                                                  .arg(hello.width)
                                                  .arg(hello.height)
                                                  .arg(hello.fps));
                }
                break;
            }
            case linstack::ipc::MsgType::SurfaceStatus: {
                if (msg.payload.size() >= sizeof(linstack::ipc::SurfaceStatusPayload)) {
                    linstack::ipc::SurfaceStatusPayload st{};
                    std::memcpy(&st, msg.payload.data(), sizeof(st));
                    if (st.clientConnected && !m_remoteWaylandClientConnected) {
                        m_remoteWaylandClientConnected = true;
                        emit waylandClientConnected();
                    } else if (!st.clientConnected && m_remoteWaylandClientConnected) {
                        m_remoteWaylandClientConnected = false;
                    }
                    if (!st.surfaceMapped && m_hasFirstFrame) {
                        m_hasFirstFrame = false;
                        m_cachedFrameMode = CachedFrameMode::None;
                        update();
                    }
                }
                break;
            }
            case linstack::ipc::MsgType::Frame: {
                if (msg.payload.size() >= sizeof(linstack::ipc::FramePayload)) {
                    linstack::ipc::FramePayload fp{};
                    std::memcpy(&fp, msg.payload.data(), sizeof(fp));
                    m_pendingFrame.clear();
                    m_pendingFrame.meta = fp;
                    m_pendingFrame.fds = std::move(msg.fds);
                    msg.fds.clear();
                    m_pendingFrame.valid = true;

                    if (!m_hasFirstFrame) {
                        m_hasFirstFrame = true;
                        if (m_stack) m_stack->hide();
                        emit firstFrameRendered();
                        if (!m_reconnectedActiveSession) {
                            showToast("LinStack Android — First Frame Received!", 3000);
                        }
                    }
                    if (!m_fpsTimer.isValid()) {
                        m_fpsTimer.start();
                        m_fpsFrameCounter = 0;
                    }
                    m_fpsFrameCounter++;
                    const qint64 elapsedMs = m_fpsTimer.elapsed();
                    if (elapsedMs >= m_fpsUpdateIntervalMs) {
                        const int realFps = qRound((m_fpsFrameCounter * 1000.0) / qMax<qint64>(1, elapsedMs));
                        m_fpsFrameCounter = 0;
                        m_fpsTimer.restart();
                        if (m_currentAndroidFps != realFps) {
                            m_currentAndroidFps = realFps;
                            emit androidFpsUpdated(m_currentAndroidFps);
                        }
                    }
                    update();
                }
                break;
            }
            case linstack::ipc::MsgType::InputState: {
                if (msg.payload.size() >= sizeof(linstack::ipc::InputStatePayload)) {
                    linstack::ipc::InputStatePayload is{};
                    std::memcpy(&is, msg.payload.data(), sizeof(is));
                    if (m_fpsTimer.isValid() && m_fpsTimer.elapsed() > (m_fpsUpdateIntervalMs + 250)) {
                        const int staleFps = qRound((m_fpsFrameCounter * 1000.0) / qMax<qint64>(1, m_fpsTimer.elapsed()));
                        m_fpsFrameCounter = 0;
                        m_fpsTimer.restart();
                        if (m_currentAndroidFps != staleFps) {
                            m_currentAndroidFps = staleFps;
                            emit androidFpsUpdated(m_currentAndroidFps);
                            if (m_showFpsOverlay) update();
                        }
                    }
                    m_remoteSmartCasting = (is.smartCasting != 0);
                    const bool nowLocked = (is.aimLocked != 0);
                    const QPointF anchor(is.anchorX, is.anchorY);
                    m_syncingAimFromDaemon = true;
                    if (isKeymapperVisible() &&
                        (nowLocked != m_aimModeActive || (nowLocked && anchor != m_aimAnchorNorm))) {
                        setAimMode(nowLocked, anchor);
                    } else if (!nowLocked && m_aimModeActive) {
                        setAimMode(false, anchor);
                    }
                    m_syncingAimFromDaemon = false;
                }
                break;
            }
            default:
                break;
        }
        msg.closeFds();
    }

    if (!ok) {
        LOG_WARN("AndroidCanvas", "Lost connection to linstack-compositor IPC socket.");
        detachCompositorClient();
    }
}

void AndroidCanvas::detachCompositorClient()
{
    if (m_aimModeActive) {
        setAimMode(false);
    }
    if (m_ipcNotifier) {
        m_ipcNotifier->setEnabled(false);
        m_ipcNotifier->deleteLater();
        m_ipcNotifier = nullptr;
    }
    if (m_ipcFd >= 0) {
        ::close(m_ipcFd);
        m_ipcFd = -1;
    }
    m_ipcReader.reset();
    m_pendingFrame.clear();
}

bool AndroidCanvas::terminateCompositorDaemon(int timeoutMs)
{
    qint64 pid = m_compositorPid;
    const QString pidPath = QString::fromStdString(
        linstack::ipc::compositorPidPath(m_instanceId.toStdString()));

    if (pid <= 1) {
        QFile pf(pidPath);
        if (pf.open(QIODevice::ReadOnly | QIODevice::Text)) {
            bool okPid = false;
            const qint64 parsed = QString::fromUtf8(pf.readAll()).trimmed().toLongLong(&okPid);
            if (okPid && parsed > 1) {
                pid = parsed;
            }
        }
    }

    if (m_ipcFd >= 0) {
        linstack::ipc::sendIpcPacket(m_ipcFd, linstack::ipc::MsgType::Shutdown);
    }
    detachCompositorClient();
    m_hasFirstFrame = false;
    m_remoteWaylandClientConnected = false;
    m_reconnectedActiveSession = false;
    m_cachedFrameMode = CachedFrameMode::None;
    update();

    auto isAliveCompositor = [](qint64 targetPid) -> bool {
        if (targetPid <= 1) return false;
        if (::kill(static_cast<pid_t>(targetPid), 0) != 0) {
            return false;
        }
        QFile comm(QString("/proc/%1/comm").arg(targetPid));
        if (comm.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QString name = QString::fromUtf8(comm.readAll()).trimmed();
            return name.startsWith(QStringLiteral("linstack-compos"));
        }
        return true;
    };

    if (!isAliveCompositor(pid)) {
        QFile::remove(m_compositorSocketPath);
        QFile::remove(pidPath);
        m_compositorPid = 0;
        return true;
    }

    const int stepMs = 25;
    int elapsed = 0;
    bool sentTerm = false;
    while (elapsed < timeoutMs && isAliveCompositor(pid)) {
        if (!sentTerm && elapsed >= 600) {
            sentTerm = true;
            ::kill(static_cast<pid_t>(pid), SIGTERM);
        }
        QThread::msleep(stepMs);
        elapsed += stepMs;
    }

    if (isAliveCompositor(pid)) {
        LOG_WARN("AndroidCanvas", QString("linstack-compositor PID %1 did not exit cleanly; sending SIGKILL.").arg(pid));
        ::kill(static_cast<pid_t>(pid), SIGKILL);
        QThread::msleep(50);
    }

    QFile::remove(m_compositorSocketPath);
    QFile::remove(pidPath);
    m_compositorPid = 0;
    return true;
}

void AndroidCanvas::sendGeometryToCompositor()
{
    if (m_ipcFd < 0) return;
    int arW = (m_orientation == Orientation::Landscape) ? m_baseWidth : m_baseHeight;
    int arH = (m_orientation == Orientation::Landscape) ? m_baseHeight : m_baseWidth;

    linstack::ipc::GeometryPayload g{};
    g.vpX = m_viewportRect.x();
    g.vpY = m_viewportRect.y();
    g.vpW = m_viewportRect.width();
    g.vpH = m_viewportRect.height();
    g.androidW = qMax(1, arW);
    g.androidH = qMax(1, arH);
    g.densityDpi = 0;
    QScreen *scr = (window() && window()->screen()) ? window()->screen() : QGuiApplication::primaryScreen();
    int physScreenH = (scr && scr->size().height() > 0) ? qRound(scr->size().height() * scr->devicePixelRatio()) : 1080;
    g.screenH = qMax(1, physScreenH);
    linstack::ipc::sendIpcPacket(m_ipcFd, linstack::ipc::MsgType::SetGeometry, &g, sizeof(g));
}

void AndroidCanvas::sendProfileToCompositor()
{
    if (m_ipcFd < 0 || !m_keymapperOverlay) return;

    const QList<KeyBindingNode> &nodes = m_keymapperOverlay->nodes();
    linstack::ipc::ProfileHeaderPayload hdr{};
    std::vector<uint8_t> buf(sizeof(hdr), 0);

    uint32_t serializedCount = 0;
    for (const KeyBindingNode &node : nodes) {
        if (node.type == KeyNodeType::Dpad) {
            hdr.dpadPresent = 1;
            hdr.dpadCenterX = static_cast<float>(node.relX);
            hdr.dpadCenterY = static_cast<float>(node.relY);
            hdr.dpadRadius = static_cast<float>(node.radius / 350.0);
            hdr.dpadScanUp = node.scanUp;
            hdr.dpadScanDown = node.scanDown;
            hdr.dpadScanLeft = node.scanLeft;
            hdr.dpadScanRight = node.scanRight;
            continue;
        }

        linstack::ipc::SerializedProfileNode sn{};
        if (node.type == KeyNodeType::Tap) sn.kind = static_cast<uint32_t>(linstack::ipc::ProfileNodeKind::Tap);
        else if (node.type == KeyNodeType::BurstTap) sn.kind = static_cast<uint32_t>(linstack::ipc::ProfileNodeKind::BurstTap);
        else if (node.type == KeyNodeType::AimShoot) sn.kind = static_cast<uint32_t>(linstack::ipc::ProfileNodeKind::AimLock);
        else if (node.type == KeyNodeType::FreeLook) sn.kind = static_cast<uint32_t>(linstack::ipc::ProfileNodeKind::FreeLook);
        else if (node.type == KeyNodeType::Swipe) sn.kind = static_cast<uint32_t>(linstack::ipc::ProfileNodeKind::Swipe);
        else if (node.type == KeyNodeType::SmartCast) sn.kind = static_cast<uint32_t>(linstack::ipc::ProfileNodeKind::SmartCast);
        else if (node.type == KeyNodeType::Macro) sn.kind = static_cast<uint32_t>(linstack::ipc::ProfileNodeKind::Macro);
        else continue;

        sn.scanCode = node.primaryScanCode;
        sn.mouseButton = node.primaryMouseButton;
        sn.relX = static_cast<float>(node.relX);
        sn.relY = static_cast<float>(node.relY);
        sn.endRelX = static_cast<float>(node.endRelX);
        sn.endRelY = static_cast<float>(node.endRelY);
        sn.fireRelX = static_cast<float>(node.fireRelX);
        sn.fireRelY = static_cast<float>(node.fireRelY);
        sn.sensitivityX = static_cast<float>(node.sensitivityX);
        sn.sensitivityY = static_cast<float>(node.sensitivityY);
        sn.castRadius = static_cast<float>(node.castRadius);
        sn.burstHz = node.burstHz;
        sn.durationMs = node.durationMs;
        sn.acceleration = node.acceleration ? 1 : 0;
        sn.tweak = node.tweak;
        sn.suspendScanCode = node.suspendScanCode;
        sn.suspendMouseButton = node.suspendMouseButton;
        sn.aimProfile = (node.type == KeyNodeType::FreeLook) ? node.freeLookProfile : node.aimProfile;
        sn.stopPressOnRelease = node.stopPressOnRelease ? 1 : 0;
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
        serializedCount++;
    }

    hdr.nodeCount = serializedCount;
    std::memcpy(buf.data(), &hdr, sizeof(hdr));
    linstack::ipc::sendIpcPacket(m_ipcFd, linstack::ipc::MsgType::SetProfile, buf.data(), static_cast<uint32_t>(buf.size()));
}

void AndroidCanvas::sendMouseEventToCompositor(uint8_t action, int button, int x, int y, float dx, float dy)
{
    if (m_ipcFd < 0) return;
    linstack::ipc::MouseEventPayload me{};
    me.action = action;
    me.keymapperVisible = isKeymapperVisible() ? 1 : 0;
    me.leftButtonDown = m_leftMouseDown ? 1 : 0;
    me.button = button;
    me.x = x;
    me.y = y;
    me.dx = dx;
    me.dy = dy;
    linstack::ipc::sendIpcPacket(m_ipcFd, linstack::ipc::MsgType::MouseEvent, &me, sizeof(me));
}

void AndroidCanvas::sendKeyEventToCompositor(uint32_t scanCode, bool pressed)
{
    if (m_ipcFd < 0) return;
    linstack::ipc::KeyEventPayload ke{};
    ke.scanCode = scanCode;
    ke.pressed = pressed ? 1 : 0;
    ke.keymapperVisible = isKeymapperVisible() ? 1 : 0;
    linstack::ipc::sendIpcPacket(m_ipcFd, linstack::ipc::MsgType::KeyEvent, &ke, sizeof(ke));
}

void AndroidCanvas::sendFrameAckToCompositor(uint64_t frameSeq, bool importFailed)
{
    if (m_ipcFd < 0) return;
    linstack::ipc::FrameAckPayload ack{};
    ack.frameSeq = frameSeq;
    ack.importFailed = importFailed ? 1 : 0;
    linstack::ipc::sendIpcPacket(m_ipcFd, linstack::ipc::MsgType::FrameAck, &ack, sizeof(ack));
}

void AndroidCanvas::sendWaylandRecents()
{
    if (m_ipcFd < 0) return;
    linstack::ipc::sendIpcPacket(m_ipcFd, linstack::ipc::MsgType::Recents);
}

void AndroidCanvas::sendWaylandSystemKey(uint32_t evdevKeyCode)
{
    if (m_ipcFd < 0) return;
    linstack::ipc::SystemKeyPayload sk{};
    sk.evdevKeyCode = evdevKeyCode;
    linstack::ipc::sendIpcPacket(m_ipcFd, linstack::ipc::MsgType::SystemKey, &sk, sizeof(sk));
}

void AndroidCanvas::showToast(const QString &message, int durationMs)
{
    if (!QSettings("LinStack", "LinStack").value("preferences/show_toasts", true).toBool()) {
        if (m_toastLabel) m_toastLabel->hide();
        return;
    }
    m_toastLabel->setText(message);
    m_toastLabel->adjustSize();

    const QRect &vp = m_viewportRect.isValid() ? m_viewportRect : rect();
    m_toastLabel->move(
        vp.x() + (vp.width()  - m_toastLabel->width())  / 2,
        vp.y() +  vp.height() - m_toastLabel->height() - 28
    );
    m_toastLabel->show();
    m_toastLabel->raise();
    m_toastTimer->start(durationMs);
}

void AndroidCanvas::setKeymapperVisible(bool visible)
{
    if (!visible && m_aimModeActive) {
        setAimMode(false);
    }
    if (m_keymapperOverlay) {
        m_keymapperOverlay->setKeymappingActive(visible);
    }
    if (m_ipcFd >= 0) {
        linstack::ipc::KeymapperStatePayload ks{};
        ks.visible = visible ? 1 : 0;
        ks.releaseAimLock = visible ? 0 : 1;
        linstack::ipc::sendIpcPacket(m_ipcFd, linstack::ipc::MsgType::SetKeymapperState, &ks, sizeof(ks));
    }
}

bool AndroidCanvas::isKeymapperVisible() const
{
    return m_keymapperOverlay ? m_keymapperOverlay->isVisible() : false;
}

void AndroidCanvas::setBridge(UInputTouchBridge *bridge)
{
    m_touchBridge = bridge;
    if (m_keymapperOverlay) {
        m_keymapperOverlay->setBridge(bridge);
        if (m_keymapperOverlay->translator()) {
            m_keymapperOverlay->translator()->setScreenGeometry(m_baseWidth, m_baseHeight);
        }
    }
}

void AndroidCanvas::setAimMode(bool active, QPointF anchorNorm)
{
    const bool wasActive = m_aimModeActive;
    m_aimModeActive = active;
    m_aimAnchorNorm = anchorNorm;

    if (!m_aimModeActive && wasActive && !m_syncingAimFromDaemon && m_ipcFd >= 0) {
        linstack::ipc::SetAimLockPayload sa{};
        sa.active = 0;
        sa.nodeIndex = -1;
        linstack::ipc::sendIpcPacket(m_ipcFd, linstack::ipc::MsgType::SetAimLock, &sa, sizeof(sa));
    }

    auto *wlApp = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();

    if (m_aimModeActive) {
        setCursor(Qt::BlankCursor);
        if (window()) window()->setCursor(Qt::BlankCursor);
        if (m_keymapperOverlay) m_keymapperOverlay->setCursor(Qt::BlankCursor);
        QGuiApplication::setOverrideCursor(Qt::BlankCursor);

        // 1. Lock host system pointer natively via Qt6 QWaylandWindow interface
        struct wl_surface *surf = nullptr;
        if (window() && window()->windowHandle()) {
            if (auto *wlWin = window()->windowHandle()->nativeInterface<QNativeInterface::Private::QWaylandWindow>()) {
                surf = wlWin->surface();
            }
        }

        if (wlApp) {
            if (surf && !m_wlLockedPointer) {
                struct wl_display *dpy = wlApp->display();
                struct wl_pointer *ptr = wlApp->pointer();

                if (dpy && ptr) {
                    if (!m_wlPointerConstraints || !m_wlRelPointerMgr) {
                        struct BindCtx { void **constraints; void **relMgr; };
                        BindCtx ctx{&m_wlPointerConstraints, &m_wlRelPointerMgr};
                        struct wl_registry *reg = wl_display_get_registry(dpy);
                        static struct wl_registry_listener regListener = {
                            [](void *data, struct wl_registry *r, uint32_t id, const char *iface, uint32_t ver) {
                                auto *c = static_cast<BindCtx *>(data);
                                if (std::string(iface) == zwp_pointer_constraints_v1_interface.name && !*c->constraints) {
                                    *c->constraints = wl_registry_bind(r, id, &zwp_pointer_constraints_v1_interface, std::min(ver, 1u));
                                } else if (std::string(iface) == zwp_relative_pointer_manager_v1_interface.name && !*c->relMgr) {
                                    *c->relMgr = wl_registry_bind(r, id, &zwp_relative_pointer_manager_v1_interface, std::min(ver, 1u));
                                }
                            },
                            [](void *, struct wl_registry *, uint32_t) {}
                        };
                        wl_registry_add_listener(reg, &regListener, &ctx);
                        wl_display_roundtrip(dpy);
                        wl_registry_destroy(reg);
                    }

                    if (m_wlPointerConstraints) {
                        m_wlLockedPointer = zwp_pointer_constraints_v1_lock_pointer(
                            static_cast<struct zwp_pointer_constraints_v1 *>(m_wlPointerConstraints),
                            surf, ptr, nullptr, ZWP_POINTER_CONSTRAINTS_V1_LIFETIME_PERSISTENT);
                    }
                    if (m_wlRelPointerMgr && !m_wlRelPointer) {
                        m_wlRelPointer = zwp_relative_pointer_manager_v1_get_relative_pointer(
                            static_cast<struct zwp_relative_pointer_manager_v1 *>(m_wlRelPointerMgr), ptr);
                        static const struct zwp_relative_pointer_v1_listener relListener = {
                            [](void *data, struct zwp_relative_pointer_v1 *, uint32_t, uint32_t,
                               wl_fixed_t dx, wl_fixed_t dy, wl_fixed_t dx_unaccel, wl_fixed_t dy_unaccel) {
                                Q_UNUSED(dx); Q_UNUSED(dy);
                                auto *self = static_cast<AndroidCanvas *>(data);
                                if (!self->m_aimModeActive) return;
                                const int mx = static_cast<int>(std::lround(wl_fixed_to_double(dx_unaccel)));
                                const int my = static_cast<int>(std::lround(wl_fixed_to_double(dy_unaccel)));
                                if (mx != 0 || my != 0) {
                                    self->sendMouseEventToCompositor(
                                        linstack::ipc::MOUSE_MOVE, 0, 0, 0,
                                        static_cast<float>(mx), static_cast<float>(my));
                                }
                            }
                        };
                        zwp_relative_pointer_v1_add_listener(
                            static_cast<struct zwp_relative_pointer_v1 *>(m_wlRelPointer), &relListener, this);
                    }
                    wl_display_flush(dpy);
                }
            }
        } else {
            QPoint globalCenter = mapToGlobal(rect().center());
            m_lastMousePos = globalCenter;
            m_ignoreNextMouseMove = true;
            QCursor::setPos(globalCenter);
        }

        showToast("🎯 Aim Lock Active (Press Aim Key or ESC to unlock)", 2000);

        // 2. Read raw hardware mouse deltas directly from /dev/input/event* (evdev EV_REL)
        if (!m_wlRelPointer && m_rawMouseFds.isEmpty()) {
            auto scanAndOpenEvdevMice = [&](bool &outPermissionDenied) {
                outPermissionDenied = false;
                for (int idx = 0; idx < 64; ++idx) {
                    QString devPath = QString("/dev/input/event%1").arg(idx);
                    int fd = ::open(devPath.toUtf8().constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
                    if (fd < 0) {
                        if (errno == EACCES) outPermissionDenied = true;
                        continue;
                    }
                    char devName[256] = {0};
                    ::ioctl(fd, EVIOCGNAME(sizeof(devName)), devName);
                    if (QString::fromUtf8(devName).contains("LinStack Virtual Multi-Touch")) {
                        ::close(fd);
                        continue;
                    }
                    unsigned long evBits[(EV_MAX + 7) / 8 / sizeof(unsigned long) + 1] = {0};
                    unsigned long relBits[(REL_MAX + 7) / 8 / sizeof(unsigned long) + 1] = {0};
                    auto testBit = [](int bit, const unsigned long *arr) {
                        return (arr[bit / (sizeof(unsigned long) * 8)] >> (bit % (sizeof(unsigned long) * 8))) & 1UL;
                    };
                    if (::ioctl(fd, EVIOCGBIT(0, sizeof(evBits)), evBits) >= 0 && testBit(EV_REL, evBits) &&
                        ::ioctl(fd, EVIOCGBIT(EV_REL, sizeof(relBits)), relBits) >= 0 &&
                        testBit(REL_X, relBits) && testBit(REL_Y, relBits)) {
                        m_rawMouseFds.append(fd);
                    } else {
                        ::close(fd);
                    }
                }
            };

            bool permDenied = false;
            scanAndOpenEvdevMice(permDenied);

            if (m_rawMouseFds.isEmpty() && permDenied) {
                showToast("🔑 Granting Raw Mouse (evdev) permission...", 3000);
                QProcess permProc;
                QString fixCmd = R"UDEV(chmod 0666 /dev/input/event* /dev/input/mice /dev/uinput 2>/dev/null; printf 'KERNEL=="event*", SUBSYSTEM=="input", MODE="0666"
KERNEL=="mice", SUBSYSTEM=="input", MODE="0666"
KERNEL=="uinput", SUBSYSTEM=="misc", MODE="0666"
' > /etc/udev/rules.d/99-linstack.rules && udevadm control --reload-rules && udevadm trigger)UDEV";
                permProc.start("pkexec", QStringList() << "bash" << "-c" << fixCmd);
                permProc.waitForFinished(15000);
                scanAndOpenEvdevMice(permDenied);
            }

            for (int fd : m_rawMouseFds) {
                auto *notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
                connect(notifier, &QSocketNotifier::activated, this, [this, fd]() {
                    if (!m_aimModeActive) return;
                    int dx = 0;
                    int dy = 0;
                    struct input_event ev;
                    while (::read(fd, &ev, sizeof(ev)) == sizeof(ev)) {
                        if (ev.type == EV_REL) {
                            if (ev.code == REL_X) dx += ev.value;
                            else if (ev.code == REL_Y) dy += ev.value;
                        }
                    }
                    if ((dx != 0 || dy != 0) && m_aimModeActive) {
                        sendMouseEventToCompositor(
                            linstack::ipc::MOUSE_MOVE, 0, 0, 0,
                            static_cast<float>(dx), static_cast<float>(dy));
                    }
                });
                m_rawMouseNotifiers.append(notifier);
            }
        }

            } else {
        if (m_wlRelPointer) {
            zwp_relative_pointer_v1_destroy(static_cast<struct zwp_relative_pointer_v1 *>(m_wlRelPointer));
            m_wlRelPointer = nullptr;
        }
        if (m_wlLockedPointer) {
            zwp_locked_pointer_v1_destroy(static_cast<struct zwp_locked_pointer_v1 *>(m_wlLockedPointer));
            m_wlLockedPointer = nullptr;
            if (wlApp && wlApp->display()) wl_display_flush(wlApp->display());
        } else if (!wlApp) {
            if (auto *x11App = qGuiApp->nativeInterface<QNativeInterface::QX11Application>()) {
                if (Display *xdpy = x11App->display()) {
                    XUngrabPointer(xdpy, CurrentTime);
                    XFlush(xdpy);
                }
            }
        }

        while (QGuiApplication::overrideCursor()) {
            QGuiApplication::restoreOverrideCursor();
        }
        for (QSocketNotifier *n : m_rawMouseNotifiers) {
            delete n;
        }
        m_rawMouseNotifiers.clear();
        for (int fd : m_rawMouseFds) {
            if (fd >= 0) ::close(fd);
        }
        m_rawMouseFds.clear();
        setCursor(Qt::ArrowCursor);
        if (window()) window()->setCursor(Qt::ArrowCursor);
        if (m_keymapperOverlay) m_keymapperOverlay->setCursor(Qt::ArrowCursor);

        // Move cursor to middle of left edge of the right half + 3px right
        QPoint rightHalfAnchor(
            m_viewportRect.x() + (m_viewportRect.width() / 2) + 3,
            m_viewportRect.y() + (m_viewportRect.height() / 2)
        );
        QCursor::setPos(mapToGlobal(rightHalfAnchor));

        showToast("Aim Lock Released", 1500);
    }

    emit aimModeChanged(m_aimModeActive);
}

void AndroidCanvas::mousePressEvent(QMouseEvent *event)
{
    int button = 0;
    if (event->button() == Qt::LeftButton) {
        button = 1;
        m_leftMouseDown = true;
    }
    else if (event->button() == Qt::RightButton) button = 3;
    else if (event->button() == Qt::MiddleButton) button = 2;
    else if (event->button() == Qt::BackButton || event->button() == Qt::XButton1) button = 4;
    else if (event->button() == Qt::ForwardButton || event->button() == Qt::XButton2) button = 5;

    if (m_ipcFd >= 0 && button > 0) {
        sendGeometryToCompositor();
        sendMouseEventToCompositor(
            linstack::ipc::MOUSE_DOWN, button,
            qRound(event->position().x()), qRound(event->position().y()), 0.0f, 0.0f);
        event->accept();
        return;
    }
    QOpenGLWidget::mousePressEvent(event);
}

void AndroidCanvas::mouseMoveEvent(QMouseEvent *event)
{
    if (isKeymapperVisible() && m_aimModeActive) {
        if (isRawMouseActive()) {
            QPoint globalCenter = mapToGlobal(rect().center());
            if (event->globalPosition().toPoint() != globalCenter) {
                QCursor::setPos(globalCenter);
            }
            event->accept();
            return;
        }

        QPoint currentGlobal = event->globalPosition().toPoint();
        if (m_ignoreNextMouseMove) {
            m_ignoreNextMouseMove = false;
            m_lastMousePos = currentGlobal;
            event->accept();
            return;
        }

        int dx = currentGlobal.x() - m_lastMousePos.x();
        int dy = currentGlobal.y() - m_lastMousePos.y();
        m_lastMousePos = currentGlobal;

        // Ignore only extreme nonsensical jumps (> 800px) to prevent aim stutter on fast flicks
        if (std::abs(dx) > 800 || std::abs(dy) > 800) {
            event->accept();
            return;
        }

        if (m_ipcFd >= 0 && (dx != 0 || dy != 0)) {
            sendMouseEventToCompositor(
                linstack::ipc::MOUSE_MOVE, 0,
                qRound(event->position().x()), qRound(event->position().y()),
                static_cast<float>(dx), static_cast<float>(dy));
        }

        QPoint globalCenter = mapToGlobal(rect().center());
        if (currentGlobal != globalCenter) {
            m_ignoreNextMouseMove = true;
            QCursor::setPos(globalCenter);
        }

        event->accept();
        return;
    }

    if (m_ipcFd >= 0 && ((isKeymapperVisible() && m_remoteSmartCasting) || (event->buttons() & Qt::LeftButton))) {
        sendMouseEventToCompositor(
            linstack::ipc::MOUSE_MOVE, 0,
            qRound(event->position().x()), qRound(event->position().y()), 0.0f, 0.0f);
        event->accept();
        return;
    }

    QOpenGLWidget::mouseMoveEvent(event);
}

void AndroidCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    int button = 0;
    if (event->button() == Qt::LeftButton) {
        button = 1;
        m_leftMouseDown = false;
    }
    else if (event->button() == Qt::RightButton) button = 3;
    else if (event->button() == Qt::MiddleButton) button = 2;
    else if (event->button() == Qt::BackButton || event->button() == Qt::XButton1) button = 4;
    else if (event->button() == Qt::ForwardButton || event->button() == Qt::XButton2) button = 5;

    if (m_ipcFd >= 0 && button > 0) {
        sendMouseEventToCompositor(
            linstack::ipc::MOUSE_UP, button,
            qRound(event->position().x()), qRound(event->position().y()), 0.0f, 0.0f);
        event->accept();
        return;
    }
    QOpenGLWidget::mouseReleaseEvent(event);
}

void AndroidCanvas::wheelEvent(QWheelEvent *event)
{
    if (m_ipcFd < 0 || m_leftMouseDown) {
        QOpenGLWidget::wheelEvent(event);
        return;
    }

    QPoint numDegrees = event->angleDelta();
    double dx = 0.0;
    double dy = 0.0;

    if (!numDegrees.isNull()) {
        dx = static_cast<double>(numDegrees.x()) / 120.0;
        dy = static_cast<double>(numDegrees.y()) / 120.0;
    } else if (!event->pixelDelta().isNull()) {
        dx = static_cast<double>(event->pixelDelta().x()) / 50.0;
        dy = static_cast<double>(event->pixelDelta().y()) / 50.0;
    }

    if (dx == 0.0 && dy == 0.0) {
        QOpenGLWidget::wheelEvent(event);
        return;
    }

    const QRect vp = m_viewportRect.isValid() ? m_viewportRect : rect();
    if (vp.width() <= 20 || vp.height() <= 20) {
        QOpenGLWidget::wheelEvent(event);
        return;
    }

    const int sensPct = qBound(20, QSettings("LinStack", "LinStack").value("preferences/scroll_swipe_sens", 100).toInt(), 400);
    const double sensitivity = static_cast<double>(sensPct) / 100.0;

    // 14% of viewport height per wheel notch scaled by sensitivity (gentle & natural)
    const double stepPxY = static_cast<double>(vp.height()) * 0.14 * sensitivity;
    const double stepPxX = static_cast<double>(vp.width()) * 0.14 * sensitivity;

    const double moveX = dx * stepPxX;
    const double moveY = dy * stepPxY;

    const double minX = static_cast<double>(vp.left() + 8);
    const double maxX = static_cast<double>(vp.right() - 8);
    const double minY = static_cast<double>(vp.top() + 8);
    const double maxY = static_cast<double>(vp.bottom() - 8);

    const double cursorX = qBound(minX + 12.0, event->position().x(), maxX - 12.0);
    const double cursorY = qBound(minY + 12.0, event->position().y(), maxY - 12.0);

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    m_scrollDurationMs = 260;

    if (!m_scrollSwipeActive) {
        sendGeometryToCompositor();
        m_scrollSwipeActive = true;
        m_scrollStartPos = QPointF(cursorX, cursorY);
        m_scrollTargetPos = QPointF(
            qBound(minX, cursorX + moveX, maxX),
            qBound(minY, cursorY + moveY, maxY)
        );
        // Initial small move (18%) so Android breaks TouchSlop immediately
        m_scrollCurrentPos = m_scrollStartPos + (m_scrollTargetPos - m_scrollStartPos) * 0.18;
        m_scrollStartMs = now;

        sendMouseEventToCompositor(linstack::ipc::MOUSE_DOWN, 1, qRound(cursorX), qRound(cursorY), 0.0f, 0.0f);
        sendMouseEventToCompositor(linstack::ipc::MOUSE_MOVE, 0, qRound(m_scrollCurrentPos.x()), qRound(m_scrollCurrentPos.y()), 0.0f, 0.0f);
        m_scrollSwipeTimer->start();
    } else {
        const double nextX = m_scrollTargetPos.x() + moveX;
        const double nextY = m_scrollTargetPos.y() + moveY;

        if (nextY <= minY || nextY >= maxY || nextX <= minX || nextX >= maxX) {
            // Reached viewport edge: lift cleanly and start a new swipe at cursor
            sendMouseEventToCompositor(linstack::ipc::MOUSE_UP, 1, qRound(m_scrollCurrentPos.x()), qRound(m_scrollCurrentPos.y()), 0.0f, 0.0f);

            m_scrollStartPos = QPointF(cursorX, cursorY);
            m_scrollTargetPos = QPointF(
                qBound(minX, cursorX + moveX, maxX),
                qBound(minY, cursorY + moveY, maxY)
            );
            m_scrollCurrentPos = m_scrollStartPos + (m_scrollTargetPos - m_scrollStartPos) * 0.18;
            m_scrollStartMs = now;

            sendMouseEventToCompositor(linstack::ipc::MOUSE_DOWN, 1, qRound(cursorX), qRound(cursorY), 0.0f, 0.0f);
            sendMouseEventToCompositor(linstack::ipc::MOUSE_MOVE, 0, qRound(m_scrollCurrentPos.x()), qRound(m_scrollCurrentPos.y()), 0.0f, 0.0f);
        } else {
            // Smoothly extend current swipe without lifting
            m_scrollStartPos = m_scrollCurrentPos;
            m_scrollTargetPos = QPointF(nextX, nextY);
            m_scrollStartMs = now;
        }
        if (!m_scrollSwipeTimer->isActive()) {
            m_scrollSwipeTimer->start();
        }
    }

    event->accept();
}

void AndroidCanvas::keyPressEvent(QKeyEvent *event)
{
    if (event->isAutoRepeat()) {
        event->accept();
        return;
    }

    if (!isKeymapperVisible()) {
        if ((event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) ||
            event->key() == Qt::Key_F11) {
            event->ignore();
            return;
        }
    }

    if (m_ipcFd >= 0) {
        sendKeyEventToCompositor(static_cast<uint32_t>(event->nativeScanCode()), true);
        event->accept();
        return;
    }
    QOpenGLWidget::keyPressEvent(event);
}

void AndroidCanvas::keyReleaseEvent(QKeyEvent *event)
{
    if (event->isAutoRepeat()) {
        event->accept();
        return;
    }

    if (!isKeymapperVisible()) {
        if ((event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) ||
            event->key() == Qt::Key_F11) {
            event->ignore();
            return;
        }
    }

    if (m_ipcFd >= 0) {
        sendKeyEventToCompositor(static_cast<uint32_t>(event->nativeScanCode()), false);
        event->accept();
        return;
    }
    QOpenGLWidget::keyReleaseEvent(event);
}

void AndroidCanvas::dragEnterEvent(QDragEnterEvent *event)

{
    if (event->mimeData()->hasUrls()) {
        const auto urls = event->mimeData()->urls();
        for (const auto &url : urls) {
            if (url.toLocalFile().endsWith(".apk", Qt::CaseInsensitive)) {
                event->acceptProposedAction();
                m_isDragOver = true;
                update();
                return;
            }
        }
    }
    event->ignore();
}

void AndroidCanvas::dragLeaveEvent(QDragLeaveEvent *event)
{
    Q_UNUSED(event);
    m_isDragOver = false;
    update();
}

void AndroidCanvas::dropEvent(QDropEvent *event)
{
    m_isDragOver = false;
    update();

    if (event->mimeData()->hasUrls()) {
        for (const auto &url : event->mimeData()->urls()) {
            QString path = url.toLocalFile();
            if (path.endsWith(".apk", Qt::CaseInsensitive)) {
                event->acceptProposedAction();
                QFileInfo fi(path);
                emit apkDropped(path);

                AndroidAppEntry newApp;
                newApp.packageName = "com.custom." + fi.baseName().toLower();
                newApp.displayName = fi.baseName();
                newApp.iconType = Theme::IconType::InstallApk;
                newApp.accentColor = Theme::ColorNeon;
                newApp.isGame = true;
                addInstalledApp(newApp);

                showToast(QString("Installing APK: %1 via ADB / container...").arg(fi.fileName()), 4000);
                return;
            }
        }
    }
}

void AndroidCanvas::setInstalledApps(const QList<AndroidAppEntry> &apps)
{
    m_installedApps = apps;
    rebuildAppsGrid();
}

void AndroidCanvas::addInstalledApp(const AndroidAppEntry &app)
{
    m_installedApps.append(app);
    rebuildAppsGrid();
}
