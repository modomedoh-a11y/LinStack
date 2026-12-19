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
#include <QProgressBar>
#include <QGroupBox>
#include <QMap>
#include <QSize>

class LinstackService;

class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget *parent = nullptr);

    void setService(LinstackService *service);

    int     targetFps()          const;
    bool    isShowFpsEnabled()   const;
    int     fpsOverlayScale()    const;
    int     fpsUpdateIntervalMs() const;
    QString resolution()         const;
    QSize   baseResolutionSize() const; // Parsed QSize from the resolution combo
    int     dpi()                const;
    QString deviceProfile()      const;
    QString selectedDrmDevice()  const;
    bool    isAdbBridgeEnabled() const;
    bool    isUInputBridgeEnabled() const;
    bool    isVsyncEnabled()     const;
    bool    isSharedStorageEnabled() const;
    QString sharedStoragePath()  const;
    bool    isSwiftShaderEnabled() const;
    bool    confirmExitEnabled() const;
    int     closeBehavior()      const;
    int     scrollSwipeSensitivity() const;

signals:
    void settingsApplied();

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void setupUi();
    void refreshDpiFromAndroid();
    void refreshScriptStates();
    void updateActionButtonStyle(QPushButton *btn, bool installed, bool isHack);

    // 10 Exact Sidebar Sections
    QWidget *createPerformanceTab();
    QWidget *createDisplayTab();
    QWidget *createGraphicsAudioTab();
    QWidget *createDevicesTab();
    QWidget *createPreferencesTab();
    QWidget *createPhoneProfileTab();
    QWidget *createLinStackScriptsTab();
    QWidget *createShortcutsTab();
    QWidget *createSharedStorageTab();
    QWidget *createAdvancedTab();

    LinstackService *m_service = nullptr;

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
    QComboBox *m_comboGpuDevice    = nullptr;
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
    QSlider   *m_sliderScrollSens      = nullptr;
    QLabel    *m_lblScrollSensVal      = nullptr;

    // 6. Phone Profile
    QComboBox *m_comboPhoneProfile = nullptr;

    // 7. LinStack Scripts (index 6)
    QLabel       *m_lblDetectedAndroid = nullptr;
    QPushButton  *m_btnSetupVenv       = nullptr;
    QGroupBox    *m_hackGroup          = nullptr;
    QComboBox    *m_comboArmBridge     = nullptr;
    QPushButton  *m_btnArmBridgeAction = nullptr;
    QLabel       *m_lblArmBridgeHint   = nullptr;
    QString       m_recommendedArmBridge = QStringLiteral("libhoudini");
    QString       m_lastUninstalledArmChoice;
    QLabel       *m_lblScriptsStatus   = nullptr;
    QProgressBar *m_progressScripts    = nullptr;
    QMap<QString, QPushButton*> m_scriptActionButtons;
    QMap<QString, QString>      m_scriptTooltips;
    bool          m_scriptBusy         = false;

    // 8. Shortcuts (index 7)
    QTableWidget *m_tableShortcuts = nullptr;

    // 9. Shared Storage (index 8)
    QCheckBox *m_checkSharedEnabled = nullptr;
    QLineEdit *m_editSharedPath     = nullptr;

    // 10. Advanced (index 9)
    QCheckBox   *m_checkAdbBridge    = nullptr;
    QCheckBox   *m_checkUInputBridge = nullptr;
    QCheckBox   *m_checkSwiftShader  = nullptr;
    QCheckBox   *m_checkDirectDmaBuf = nullptr;
    QPushButton *m_btnGetDeviceId    = nullptr;
    QLineEdit   *m_editDeviceId      = nullptr;
    QPushButton *m_btnCopyDeviceId   = nullptr;
    QPushButton *m_btnOpenLogs       = nullptr;
    QPushButton *m_btnOpenLogDir     = nullptr;
};

#endif // SETTINGSDIALOG_H
