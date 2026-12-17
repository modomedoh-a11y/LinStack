/*
 * LinStack - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y) <httpsgithub.com/modomedoh-a11y/LinStack/modomedoh-a11y/LinStack>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QPoint>
#include <QRect>

class TitleBar;
class SideToolBar;
class AndroidCanvas;
class SettingsDialog;
class LinstackService;
class UInputTouchBridge;
class SelfHealingManager;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    void launchApp(const QString &packageName);
    void installApkFile(const QString &apkPath);
    void bringToFront();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void changeEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void handleWindowDrag(const QPoint &delta);
    void handleMaximizeToggle();
    void handleFullscreenToggle();
    void handleEcoModeToggle(bool active);
    void handleKeymapperToggle(bool active);
    void handleKeymapperEdit();
    void handleInstallApk();
    void handleScreenshot();
    void handleSettings();
    void handleHelp();
    void handleDiagnostics();
    void handleSharedStorage();

private:
    void setupUi();
    void syncDpiFromAndroid();
    bool isContainerInitialized() const;
    void promptFirstTimeInitialization();
    QSize calculateNetViewportSize() const;
    void adjustWindowToAspectRatio(int targetW, int targetH);
    void checkEdgeResize(const QPoint &pos);
    Qt::Edges calculateEdges(const QPoint &pos);

    TitleBar *m_titleBar = nullptr;
    QWidget *m_keymapperTopDock = nullptr;
    QWidget *m_keymapperControlsPanel = nullptr;
    AndroidCanvas *m_canvas = nullptr;
    SideToolBar *m_sideToolBar = nullptr;
    SettingsDialog *m_settingsDialog = nullptr;
    LinstackService *m_service = nullptr;
    UInputTouchBridge *m_uinputBridge = nullptr;
    SelfHealingManager *m_healer = nullptr;

    // Resize state
    bool m_resizing = false;
    bool m_isClosing = false;
    Qt::Edges m_resizeEdges = Qt::Edges();
    QRect m_dragStartGeometry;
    QPoint m_dragStartMousePos;
    const int m_resizeBorderWidth = 8;

    QString m_pendingLaunchPackage;
};

#endif // MAINWINDOW_H
