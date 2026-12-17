/*
 * LinStack - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y) <httpsgithub.com/modomedoh-a11y/LinStack/modomedoh-a11y/LinStack>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef ANDROIDCANVAS_H
#define ANDROIDCANVAS_H

#include <QOpenGLWidget>
#include <QStackedWidget>
#include <QLabel>
#include <QScrollArea>
#include <QPushButton>
#include <QWindow>
#include <QTimer>
#include <QElapsedTimer>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMap>
#include <QRect>
#include <QPointF>
#include <QSocketNotifier>
#include <memory>
#include <vector>
#include <cstdint>

#include "Theme.h"
#include "CompositorIpcProtocol.h"

class KeymapperOverlay;
class UInputTouchBridge;
class WaylandSurfaceRenderer;
class AspectRatioWindow;
struct ViewportRect;

struct AndroidAppEntry {
    QString packageName;
    QString displayName;
    Theme::IconType iconType = Theme::IconType::AndroidRecent;
    QColor accentColor = QColor(16, 185, 129);
    bool isGame = false;
};

class AndroidCanvas : public QOpenGLWidget
{
    Q_OBJECT

public:
    enum class Orientation {
        Landscape,
        Portrait
    };

    explicit AndroidCanvas(QWidget *parent = nullptr);
    ~AndroidCanvas() override;

    bool embedWindow(WId winId);
    bool embedWindow(QWindow *foreignWindow);
    void releaseEmbeddedWindow();
    bool isWindowEmbedded() const { return m_simulatedActive; }

    void setInstalledApps(const QList<AndroidAppEntry> &apps);
    void addInstalledApp(const AndroidAppEntry &app);
    void refreshInstalledApps();

    void setOrientation(Orientation orientation);
    Orientation orientation() const { return m_orientation; }

    void setBaseResolution(int baseWidth, int baseHeight);
    int  baseWidth()  const { return m_baseWidth; }
    int  baseHeight() const { return m_baseHeight; }
    QRect viewportRect() const { return m_viewportRect; }

    void showToast(const QString &message, int durationMs = 3000);
    void setKeymapperVisible(bool visible);
    bool isKeymapperVisible() const;
    KeymapperOverlay *keymapperOverlay() const { return m_keymapperOverlay; }
    void setBridge(UInputTouchBridge *bridge);

    QString activeAppPackage() const { return m_activePackage; }
    void launchAndEmbedApp(const QString &packageName, const QString &displayName);

    void initWaylandCompositor();
    void detachCompositorClient();
    bool terminateCompositorDaemon(int timeoutMs = 2000);
    bool isReconnectedToActiveSession() const { return m_reconnectedActiveSession; }
    bool isCompositorConnected() const { return m_ipcFd >= 0; }
    void sendWaylandSystemKey(uint32_t evdevKeyCode);
    void sendWaylandRecents();
    void sendGeometryToCompositor();
    QString waylandSocketName() const { return m_waylandSocketName; }
    AspectRatioWindow *aspectRatioWindow() const { return m_aspectRatio.get(); }

    // Aim Lock Mode (anchored at the AimLock node position, no right-click toggle)
    bool isAimModeActive() const { return m_aimModeActive; }
    bool isRawMouseActive() const { return !m_rawMouseFds.isEmpty() || m_wlRelPointer != nullptr; }
    void setAimMode(bool active, QPointF anchorNorm = QPointF(0.5, 0.5));
    void setFpsOverlaySettings(bool show, int scalePercent, int intervalMs = 500);
    void setEcoMode(bool active);
    void setVsyncEnabled(bool enabled);
    int currentAndroidFps() const { return m_currentAndroidFps; }

signals:
    void windowEmbedded(WId winId);
    void windowReleased();
    void appLaunchRequested(const QString &packageName, const QString &displayName);
    void apkDropped(const QString &filePath);
    void searchStoreRequested(const QString &query);
    void aimModeChanged(bool active);
    void firstFrameRendered();
    void waylandClientConnected();
    void androidFpsUpdated(int fps);

protected:
    bool event(QEvent *e) override;
    void initializeGL() override;
    void paintGL() override;
    void resizeGL(int w, int h) override;

    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;

private slots:
    void handleAppCardClicked(const QString &packageName, const QString &displayName);

private:
    enum class CachedFrameMode {
        None,
        DmaBufEgl,
        CpuShm
    };

    struct PendingRemoteFrame {
        linstack::ipc::FramePayload meta{};
        std::vector<int> fds;
        bool valid = false;

        PendingRemoteFrame() = default;
        PendingRemoteFrame(const PendingRemoteFrame &) = delete;
        PendingRemoteFrame &operator=(const PendingRemoteFrame &) = delete;
        PendingRemoteFrame(PendingRemoteFrame &&other) noexcept
            : meta(other.meta), fds(std::move(other.fds)), valid(other.valid) {
            other.fds.clear();
            other.valid = false;
        }
        PendingRemoteFrame &operator=(PendingRemoteFrame &&other) noexcept {
            if (this != &other) {
                clear();
                meta = other.meta;
                fds = std::move(other.fds);
                valid = other.valid;
                other.fds.clear();
                other.valid = false;
            }
            return *this;
        }

        void clear();
        ~PendingRemoteFrame() { clear(); }
    };

    void setupUi();
    QWidget *createHomeScreen();
    void rebuildAppsGrid();
    QWidget *createAppCard(const AndroidAppEntry &app);
    void updateCanvasGeometry();
    void cleanupGlResources();
    bool tryConnectCompositorSocket();
    void processCompositorMessages();
    void sendProfileToCompositor();
    void sendMouseEventToCompositor(uint8_t action, int button, int x, int y, float dx, float dy);
    void sendKeyEventToCompositor(uint32_t scanCode, bool pressed);
    void sendFrameAckToCompositor(uint64_t frameSeq, bool importFailed);

    std::unique_ptr<WaylandSurfaceRenderer> m_surfaceRenderer;
    std::unique_ptr<AspectRatioWindow> m_aspectRatio;

    int m_ipcFd = -1;
    qint64 m_compositorPid = 0;
    QString m_instanceId = QStringLiteral("0");
    QString m_compositorSocketPath;
    QSocketNotifier *m_ipcNotifier = nullptr;
    linstack::ipc::IpcStreamReader m_ipcReader;

    PendingRemoteFrame m_pendingFrame;
    uint64_t m_renderedFrameSeq = 0;
    CachedFrameMode m_cachedFrameMode = CachedFrameMode::None;
    void *m_cachedEglImage = nullptr;
    void *m_cachedEglDpy = nullptr;
    QMetaObject::Connection m_glCtxDestroyConn;
    int m_cachedFrameW = 0;
    int m_cachedFrameH = 0;

    bool m_reconnectedActiveSession = false;
    bool m_remoteWaylandClientConnected = false;
    bool m_remoteSmartCasting = false;
    bool m_leftMouseDown = false;

    // Smooth Wheel Scroll-to-Swipe state
    QTimer *m_scrollSwipeTimer = nullptr;
    bool    m_scrollSwipeActive = false;
    QPointF m_scrollStartPos;
    QPointF m_scrollCurrentPos;
    QPointF m_scrollTargetPos;
    qint64  m_scrollStartMs = 0;
    int     m_scrollDurationMs = 260;

    QStackedWidget *m_stack = nullptr;
    QWidget *m_homeWidget = nullptr;
    QWidget *m_appsGridContainer = nullptr;

    // Aim Lock State (anchored at AimLock node position)
    bool m_aimModeActive = false;
    bool m_syncingAimFromDaemon = false;
    bool m_ignoreNextMouseMove = false;
    QPoint m_lastMousePos;
    QPointF m_aimAnchorNorm = QPointF(0.5, 0.5);
    QList<int> m_rawMouseFds;
    QList<QSocketNotifier*> m_rawMouseNotifiers;
    void *m_wlPointerConstraints = nullptr;
    void *m_wlLockedPointer = nullptr;
    void *m_wlRelPointerMgr = nullptr;
    void *m_wlRelPointer = nullptr;

    bool m_simulatedActive = true;
    bool m_hasFirstFrame = false;
    int m_currentAndroidFps = 0;
    QElapsedTimer m_fpsTimer;
    int m_fpsFrameCounter = 0;
    bool m_showFpsOverlay = true;
    int m_fpsOverlayScale = 100;
    int m_fpsUpdateIntervalMs = 500;
    bool m_ecoModeActive = false;
    QString m_activePackage;

    KeymapperOverlay *m_keymapperOverlay = nullptr;
    UInputTouchBridge *m_touchBridge = nullptr;
    QString m_waylandSocketName = "wayland-linstack-0";
    QLabel *m_toastLabel = nullptr;
    QTimer *m_toastTimer = nullptr;

    bool m_isDragOver = false;
    Orientation m_orientation = Orientation::Landscape;

    int   m_baseWidth    = 1920;
    int   m_baseHeight   = 1080;
    QRect m_viewportRect;

    QList<AndroidAppEntry> m_installedApps;
};

#endif // ANDROIDCANVAS_H
