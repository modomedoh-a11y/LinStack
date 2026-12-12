/*
 * LinStack - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y) <httpsgithub.com/modomedoh-a11y/LinStack/modomedoh-a11y/LinStack>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

#include <QDialog>
#include <QListWidget>
#include <QStackedWidget>
#include <QComboBox>
#include <QSpinBox>
#include <QSlider>
#include <QCheckBox>
#include <QLineEdit>
#include <QRadioButton>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QSize>

class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget *parent = nullptr);

    int     targetFps()          const;
    bool    isShowFpsEnabled()   const;
    int     fpsOverlayScale()    const;
    int     fpsUpdateIntervalMs() const;
    QString resolution()         const;
    QSize   baseResolutionSize() const; // Parsed QSize from the resolution combo
    int     dpi()                const;
    QString deviceProfile()      const;
    bool    isAdbBridgeEnabled() const;
    bool    isUInputBridgeEnabled() const;
    bool    isVsyncEnabled()     const;
    bool    isSharedStorageEnabled() const;
    QString sharedStoragePath()  const;
    bool    isSwiftShaderEnabled() const;
    bool    confirmExitEnabled() const;
    int     closeBehavior()      const;

signals:
    void settingsApplied();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void setupUi();

    // 9 Exact Sidebar Sections
    QWidget *createPerformanceTab();
    QWidget *createDisplayTab();
    QWidget *createGraphicsAudioTab();
    QWidget *createDevicesTab();
    QWidget *createPreferencesTab();
    QWidget *createPhoneProfileTab();
    QWidget *createShortcutsTab();
    QWidget *createSharedStorageTab();
    QWidget *createAdvancedTab();

    // Navigation Widgets
    QListWidget    *m_sidebar = nullptr;
    QStackedWidget *m_stack   = nullptr;

    // 1. Performance
    QComboBox *m_comboPerfMode = nullptr;
    QSlider   *m_sliderFps     = nullptr;
    QLabel    *m_lblFpsValue   = nullptr;
    QLabel    *m_lblFpsWarn    = nullptr;
    QCheckBox *m_checkVsync     = nullptr;
    QCheckBox *m_checkShowFps   = nullptr;
    QSlider   *m_sliderFpsScale = nullptr;
    QLabel    *m_lblFpsScaleVal = nullptr;
    QSlider   *m_sliderFpsInterval = nullptr;
    QLabel    *m_lblFpsIntervalVal = nullptr;

    // 2. Display
    QRadioButton *m_radioLandscape  = nullptr;
    QRadioButton *m_radioPortrait   = nullptr;
    QComboBox    *m_comboResolution = nullptr;
    QWidget      *m_customResWidget = nullptr;
    QSpinBox     *m_spinCustomWidth = nullptr;
    QSpinBox     *m_spinCustomHeight= nullptr;
    QComboBox    *m_comboDpi        = nullptr;
    QWidget      *m_customDpiWidget = nullptr;
    QSpinBox     *m_spinCustomDpi   = nullptr;

    // 3. Graphics & Audio
    QComboBox *m_comboRenderer     = nullptr;
    QComboBox *m_comboAstc         = nullptr;
    QComboBox *m_comboAudioBackend = nullptr;

    // 4. Devices
    QComboBox *m_comboPassthrough  = nullptr;
    QCheckBox *m_checkGamepadAuto  = nullptr;
    QComboBox *m_comboMicDevice    = nullptr;
    QComboBox *m_comboCameraDevice = nullptr;

    // 5. Preferences
    QCheckBox *m_checkConfirmExit      = nullptr;
    QCheckBox *m_checkShowToasts       = nullptr;
    QCheckBox *m_checkRememberGeometry = nullptr;
    QComboBox *m_comboCloseBehavior    = nullptr;

    // 6. Phone Profile
    QComboBox *m_comboPhoneProfile = nullptr;

    // 7. Shortcuts
    QTableWidget *m_tableShortcuts = nullptr;

    // 8. Shared Storage
    QCheckBox *m_checkSharedEnabled = nullptr;
    QLineEdit *m_editSharedPath     = nullptr;

    // 9. Advanced
    QCheckBox   *m_checkAdbBridge    = nullptr;
    QCheckBox   *m_checkUInputBridge = nullptr;
    QCheckBox   *m_checkSwiftShader  = nullptr;
    QCheckBox   *m_checkDirectDmaBuf = nullptr;
    QPushButton *m_btnOpenLogs       = nullptr;
    QPushButton *m_btnOpenLogDir     = nullptr;
};

#endif // SETTINGSDIALOG_H
