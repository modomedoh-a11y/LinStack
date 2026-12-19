/*
 * LinStack - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y) <httpsgithub.com/modomedoh-a11y/LinStack/modomedoh-a11y/LinStack>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "SettingsDialog.h"
#include "LinstackService.h"
#include "Theme.h"
#include "Logger.h"
#include "PathResolver.h"
#include <QProcess>
#include <QShowEvent>
#include "KeymapperOverlay.h"
#include "KeymapperOverlay.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QPainter>
#include <QSize>
#include <QGuiApplication>
#include <QScreen>
#include <QKeyEvent>
#include <QKeySequence>
#include <QShowEvent>
#include <QSettings>
#include <QFileDialog>
#include <QFileInfo>
#include <QStandardPaths>
#include <QDir>
#include <QFileInfo>
#include <QDesktopServices>
#include <QUrl>
#include <QMessageBox>
#include <QScrollArea>
#include <QFrame>
#include <QClipboard>
#include <QApplication>
#include <QTimer>

// ============================================================================
// Interactive Hotkey KeyCaptureButton
// ============================================================================
class KeyCaptureButton : public QPushButton {
public:
    KeyCaptureButton(const QString &id, const QString &initialSeq, QWidget *parent = nullptr)
        : QPushButton(initialSeq, parent), m_id(id), m_savedSeq(initialSeq) {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        applyNormalStyle();
        connect(this, &QPushButton::clicked, this, &KeyCaptureButton::startListening);
    }

    QString keyId() const { return m_id; }
    QString sequence() const { return m_savedSeq; }
    void clearShortcut() { m_savedSeq.clear(); setText("None"); }

protected:
    void keyPressEvent(QKeyEvent *e) override {
        if (!m_listening) {
            QPushButton::keyPressEvent(e);
            return;
        }
        e->accept();
        int key = e->key();

        if (key == Qt::Key_Control || key == Qt::Key_Shift || key == Qt::Key_Alt ||
            key == Qt::Key_AltGr || key == Qt::Key_Meta) {
            return;
        }

        if (key == Qt::Key_Escape) {
            stopListening(m_savedSeq);
            return;
        }

        QKeyCombination combo(e->modifiers(), static_cast<Qt::Key>(key));
        QKeySequence newSeq(combo);
        QString seqStr = newSeq.toString(QKeySequence::PortableText);
        if (!seqStr.isEmpty()) {
            QSettings s("LinStack", "LinStack");
            QString conflictDesc;
            QString conflictProfile;

            struct ShortcutMeta { const char *id; const char *label; const char *def; };
            const ShortcutMeta allMeta[] = {
                {"fullscreen",       "Toggle Fullscreen",          "F11"},
                {"keymapper_toggle", "Enable / Disable Keymapper", "Ctrl+Shift+M"},
                {"keymapper",        "Keymapper Editor Mode",      "Ctrl+Shift+K"},
                {"aim_lock",         "Lock / Free Mouse Cursor",   "Ctrl+Alt"},
                {"eco_mode",         "Toggle Eco Mode (1 FPS)",    "Ctrl+Shift+E"},
                {"screenshot",       "Take Screenshot",            "Ctrl+Shift+S"},
                {"volume",           "Volume Up / Down",           "Ctrl+Up"},
                {"boss_key",         "Boss Key (Minimize/Hide)",   "Ctrl+Shift+H"}
            };

            for (const auto &meta : allMeta) {
                if (QString::fromUtf8(meta.id) == m_id) continue;
                QString existing = s.value(QString("shortcuts/%1").arg(meta.id), meta.def).toString().trimmed();
                if (!existing.isEmpty() && QKeySequence::fromString(existing, QKeySequence::PortableText) == newSeq) {
                    conflictDesc = QString("App Shortcut: '%1'").arg(meta.label);
                    break;
                }
            }

            if (conflictDesc.isEmpty()) {
                QMap<QString, QString> profs = KeymapperOverlay::allProfileShortcuts();
                for (auto it = profs.constBegin(); it != profs.constEnd(); ++it) {
                    if (QKeySequence::fromString(it.value(), QKeySequence::PortableText) == newSeq) {
                        conflictDesc = QString("Keymap Profile: '%1'").arg(it.key());
                        conflictProfile = it.key();
                        break;
                    }
                }
            }

            if (!conflictDesc.isEmpty()) {
                m_listening = false;
                QMessageBox warnBox(this);
                warnBox.setWindowTitle("Duplicate Shortcut Warning");
                warnBox.setIcon(QMessageBox::Warning);
                warnBox.setText(QString("⚠️ Shortcut '%1' is already assigned to:\n%2").arg(seqStr, conflictDesc));
                warnBox.setInformativeText("Do you want to assign it here and remove it from the previous action?");
                warnBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
                warnBox.setDefaultButton(QMessageBox::No);
                warnBox.setStyleSheet(Theme::cyberEmeraldStyleSheet());
                if (warnBox.exec() != QMessageBox::Yes) {
                    stopListening(m_savedSeq);
                    return;
                }
                if (!conflictProfile.isEmpty()) {
                    KeymapperOverlay::clearProfileShortcut(conflictProfile);
                } else {
                    for (const auto &meta : allMeta) {
                        if (QString::fromUtf8(meta.id) != m_id) {
                            QString existing = s.value(QString("shortcuts/%1").arg(meta.id), meta.def).toString().trimmed();
                            if (!existing.isEmpty() && QKeySequence::fromString(existing, QKeySequence::PortableText) == newSeq) {
                                s.setValue(QString("shortcuts/%1").arg(meta.id), "");
                                if (QWidget *tbl = parentWidget() ? parentWidget()->parentWidget() : nullptr) {
                                    for (QPushButton *pb : tbl->findChildren<QPushButton*>()) {
                                        KeyCaptureButton *btn = dynamic_cast<KeyCaptureButton*>(pb);
                                        if (!btn) continue;
                                        if (btn != this && btn->keyId() == QString::fromUtf8(meta.id)) {
                                            btn->clearShortcut();
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            m_savedSeq = seqStr;
            s.setValue("shortcuts/" + m_id, m_savedSeq);
        }
        stopListening(m_savedSeq);
    }

    void focusOutEvent(QFocusEvent *e) override {
        if (m_listening) {
            stopListening(m_savedSeq);
        }
        QPushButton::focusOutEvent(e);
    }

private:
    void startListening() {
        m_listening = true;
        setText("⌨ Press keys...");
        setStyleSheet(
            "QPushButton { background-color: rgba(0, 255, 102, 0.15); color: #00FF66; "
            "border: 1px solid #00FF66; border-radius: 5px; font-weight: 700; padding: 4px 10px; }"
        );
    }

    void stopListening(const QString &display) {
        m_listening = false;
        setText(display);
        applyNormalStyle();
        clearFocus();
    }

    void applyNormalStyle() {
        setStyleSheet(
            "QPushButton { background-color: #161F30; color: #00FF66; border: 1px solid #1F2937; "
            "border-radius: 5px; font-weight: 700; font-family: monospace; padding: 4px 10px; }"
            "QPushButton:hover { border-color: #10B981; background-color: #1E293B; }"
        );
    }

    QString m_id;
    QString m_savedSeq;
    bool m_listening = false;
};

// ============================================================================
// SettingsDialog Implementation
// ============================================================================

SettingsDialog::SettingsDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("LinStack 1.0 - Settings");
    setFixedSize(780, 580);
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, false);
    setStyleSheet(Theme::cyberEmeraldStyleSheet());

    setupUi();
}

void SettingsDialog::setService(LinstackService *service)
{
    if (m_service == service) {
        refreshScriptStates();
        return;
    }

    if (m_service) {
        disconnect(m_service, nullptr, this, nullptr);
    }

    m_service = service;

    if (m_service) {
        connect(m_service, &LinstackService::scriptOperationStarted, this, [this](const QString &op) {
            if (op.startsWith(QStringLiteral("Apply Device Profile:")) && m_service && m_service->isScriptOperationRunning()) {
                return;
            }
            if (op.startsWith(QStringLiteral("Apply Device Profile:"))) {
                return;
            }
            m_scriptBusy = true;
            if (m_lblScriptsStatus) {
                m_lblScriptsStatus->setStyleSheet("color: #00FF66; font-size: 11px; font-weight: 600; border: none; background: transparent;");
                m_lblScriptsStatus->setText(QString("Running: %1...").arg(op));
            }
            if (m_progressScripts) {
                m_progressScripts->setValue(5);
            }
            refreshScriptStates();
        });

        connect(m_service, &LinstackService::scriptOperationProgress, this, [this](const QString &op, int percent, const QString &statusText) {
            if (op.startsWith(QStringLiteral("Apply Device Profile:"))) {
                return;
            }
            if (m_progressScripts) {
                m_progressScripts->setValue(qBound(0, percent, 100));
            }
            if (m_lblScriptsStatus && !statusText.isEmpty()) {
                m_lblScriptsStatus->setText(statusText);
            }
        });

        connect(m_service, &LinstackService::scriptOperationFinished, this, [this](const QString &op, bool success, const QString &details) {
            if (op.startsWith(QStringLiteral("Apply Device Profile:"))) {
                return;
            }
            m_scriptBusy = m_service ? m_service->isScriptOperationRunning() : false;
            if (m_progressScripts) {
                m_progressScripts->setValue(success ? 100 : 0);
            }
            if (m_lblScriptsStatus) {
                m_lblScriptsStatus->setStyleSheet(success
                    ? "color: #00FF66; font-size: 11px; font-weight: 600; border: none; background: transparent;"
                    : "color: #EF4444; font-size: 11px; font-weight: 600; border: none; background: transparent;");
                m_lblScriptsStatus->setText(details);
            }
            refreshScriptStates();
        });

        connect(m_service, &LinstackService::sessionStateChanged, this, [this](LinstackService::SessionState state) {
            if (isVisible() && (state == LinstackService::SessionState::Active ||
                                state == LinstackService::SessionState::Idle ||
                                state == LinstackService::SessionState::Terminated)) {
                QTimer::singleShot(250, this, [this]() {
                    if (isVisible()) {
                        refreshScriptStates();
                    }
                });
            }
        });

        connect(m_service, &LinstackService::googleDeviceIdFetched, this, [this](bool success, const QString &deviceIdOrError) {
            if (m_btnGetDeviceId) {
                m_btnGetDeviceId->setEnabled(true);
                m_btnGetDeviceId->setText("Get Google Device ID");
            }
            if (success) {
                if (m_editDeviceId) {
                    m_editDeviceId->setText(deviceIdOrError);
                }
                if (m_btnCopyDeviceId) {
                    m_btnCopyDeviceId->setEnabled(true);
                }
            } else {
                if (m_editDeviceId) {
                    m_editDeviceId->clear();
                    m_editDeviceId->setPlaceholderText("Unable to fetch ID — check session & GApps");
                }
                if (m_btnCopyDeviceId) {
                    m_btnCopyDeviceId->setEnabled(false);
                }
                QMessageBox::warning(this, "Google Device ID", deviceIdOrError);
            }
        });
    }

    refreshScriptStates();
}

void SettingsDialog::showEvent(QShowEvent *event)
{
    refreshDpiFromAndroid();
    QDialog::showEvent(event);
    refreshScriptStates();
}

void SettingsDialog::setupUi()
{
    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 16, 16, 16);
    rootLayout->setSpacing(12);

    // Titlebar row
    auto *titleRow = new QHBoxLayout();
    auto *titleIcon = new QLabel(this);
    titleIcon->setPixmap(Theme::renderIconPixmap(Theme::IconType::Settings, Theme::ColorNeon, 22));
    titleRow->addWidget(titleIcon);

    auto *titleText = new QLabel("⚙ LinStack Configuration & Engine Settings", this);
    titleText->setStyleSheet("color: #F9FAFB; font-size: 15px; font-weight: 700;");
    titleRow->addWidget(titleText);

    titleRow->addStretch(1);

    auto *btnClose = new QPushButton(this);
    btnClose->setFixedSize(28, 28);
    btnClose->setIcon(Theme::createIcon(Theme::IconType::WindowClose, Theme::ColorTextMuted, 14));
    btnClose->setStyleSheet("QPushButton { background: transparent; border: none; } QPushButton:hover { background: #EF4444; border-radius: 4px; }");
    connect(btnClose, &QPushButton::clicked, this, &QDialog::reject);
    titleRow->addWidget(btnClose);

    rootLayout->addLayout(titleRow);

    // Horizontal Split Layout: Left Sidebar + Right Stacked Widget
    auto *mainSplit = new QHBoxLayout();
    mainSplit->setSpacing(12);

    // Left Sidebar Navigation
    m_sidebar = new QListWidget(this);
    m_sidebar->setFixedWidth(188);
    m_sidebar->setFocusPolicy(Qt::NoFocus);
    m_sidebar->setStyleSheet(
        "QListWidget {"
        "  background-color: #0D121D;"
        "  border: 1px solid #1F2937;"
        "  border-radius: 8px;"
        "  outline: none;"
        "  padding: 6px 4px;"
        "}"
        "QListWidget::item {"
        "  height: 36px;"
        "  color: #9CA3AF;"
        "  font-size: 12px;"
        "  font-weight: 600;"
        "  padding-left: 10px;"
        "  margin: 2px 2px;"
        "  border-radius: 6px;"
        "}"
        "QListWidget::item:hover {"
        "  background-color: #161F30;"
        "  color: #10B981;"
        "}"
        "QListWidget::item:selected {"
        "  background-color: rgba(16, 185, 129, 0.16);"
        "  color: #00FF66;"
        "  border-left: 3px solid #00FF66;"
        "  font-weight: 700;"
        "}"
    );

    const QStringList navLabels = {
        "⚡  Performance",
        "🖥  Display",
        "🎮  Graphics & Audio",
        "🖱  Devices",
        "⚙  Preferences",
        "📱  Phone Profile",
        "🧩  LinStack Scripts",
        "⌨  Shortcuts",
        "📁  Shared Storage",
        "🛠  Advanced"
    };

    for (const auto &text : navLabels) {
        auto *item = new QListWidgetItem(text, m_sidebar);
        item->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    }

    mainSplit->addWidget(m_sidebar);

    // Right Stacked Widget
    m_stack = new QStackedWidget(this);
    m_stack->setStyleSheet(
        "QStackedWidget {"
        "  background-color: #0B0F19;"
        "  border: 1px solid #1F2937;"
        "  border-radius: 8px;"
        "}"
    );

    // 10 Sections in Exact Order
    m_stack->addWidget(createPerformanceTab());     // 0
    m_stack->addWidget(createDisplayTab());         // 1
    m_stack->addWidget(createGraphicsAudioTab());   // 2
    m_stack->addWidget(createDevicesTab());         // 3
    m_stack->addWidget(createPreferencesTab());     // 4
    m_stack->addWidget(createPhoneProfileTab());    // 5
    m_stack->addWidget(createLinStackScriptsTab()); // 6
    m_stack->addWidget(createShortcutsTab());       // 7
    m_stack->addWidget(createSharedStorageTab());   // 8
    m_stack->addWidget(createAdvancedTab());        // 9

    connect(m_sidebar, &QListWidget::currentRowChanged, m_stack, &QStackedWidget::setCurrentIndex);
    m_sidebar->setCurrentRow(0);

    mainSplit->addWidget(m_stack, 1);
    rootLayout->addLayout(mainSplit, 1);

    // Bottom Action Buttons
    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch(1);

    auto *btnCancel = new QPushButton("Cancel", this);
    btnCancel->setFixedWidth(100);
    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
    btnRow->addWidget(btnCancel);

    auto *btnSave = new QPushButton("Save Changes", this);
    btnSave->setProperty("primary", true);
    btnSave->setFixedWidth(130);
    connect(btnSave, &QPushButton::clicked, this, [this]() {
        QSettings s("LinStack", "LinStack");

        // 1. Performance
        s.setValue("perf/mode", m_comboPerfMode->currentIndex());
        s.setValue("perf/fps", m_sliderFps->value());
        s.setValue("perf/vsync", isVsyncEnabled());
        s.setValue("perf/show_fps", isShowFpsEnabled());
        s.setValue("perf/fps_scale", fpsOverlayScale());
        s.setValue("perf/fps_interval_ms", fpsUpdateIntervalMs());

        // 2. Display
        s.setValue("display/orientation", m_radioPortrait->isChecked() ? 1 : 0);
        s.setValue("display/resolution", m_comboResolution->currentText());
        s.setValue("display/custom_width", m_spinCustomWidth->value());
        s.setValue("display/custom_height", m_spinCustomHeight->value());
        s.setValue("display/dpi", dpi());
        s.setValue("display/dpi_is_custom", m_comboDpi->currentText() == "Custom");
        if (m_spinCustomDpi) {
            s.setValue("display/custom_dpi", m_spinCustomDpi->value());
        }

        // 3. Graphics & Audio
        s.setValue("graphics/drm_device", selectedDrmDevice());
        s.setValue("graphics/renderer", m_comboRenderer->currentIndex());
        s.setValue("graphics/astc", m_comboAstc->currentIndex());
        s.setValue("graphics/audio", m_comboAudioBackend->currentIndex());

        // 4. Devices
        s.setValue("devices/passthrough_mode", m_comboPassthrough->currentIndex());
        s.setValue("devices/gamepad_autodetect", m_checkGamepadAuto->isChecked());
        s.setValue("devices/mic_device", m_comboMicDevice->currentIndex());
        s.setValue("devices/cam_device", m_comboCameraDevice->currentIndex());

        // 5. Preferences
        s.setValue("preferences/confirm_exit", confirmExitEnabled());
        s.setValue("preferences/show_toasts", m_checkShowToasts->isChecked());
        s.setValue("preferences/remember_geometry", m_checkRememberGeometry->isChecked());
        s.setValue("preferences/close_behavior", closeBehavior());
        s.setValue("preferences/scroll_swipe_sens", scrollSwipeSensitivity());

        // 6. Phone Profile
        s.setValue("phone/profile", deviceProfile());

        // 8. Shared Storage
        s.setValue("storage/shared_enabled", isSharedStorageEnabled());
        s.setValue("storage/shared_linux_path", sharedStoragePath());

        // 9. Advanced
        s.setValue("advanced/adb_bridge_enabled", isAdbBridgeEnabled());
        s.setValue("advanced/uinput_bridge_enabled", isUInputBridgeEnabled());
        s.setValue("advanced/swiftshader", isSwiftShaderEnabled());
        s.setValue("advanced/direct_dmabuf", m_checkDirectDmaBuf->isChecked());

        emit settingsApplied();
        accept();
    });
    btnRow->addWidget(btnSave);

    rootLayout->addLayout(btnRow);
}

// ----------------------------------------------------------------------------
// 1. Performance
// ----------------------------------------------------------------------------
QWidget *SettingsDialog::createPerformanceTab()
{
    auto *tab = new QWidget(this);
    auto *layout = new QVBoxLayout(tab);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(14);

    QSettings s("LinStack", "LinStack");

    // Engine Performance Mode
    auto *perfGroup = new QGroupBox("Engine Performance Mode", tab);
    perfGroup->setStyleSheet("QGroupBox { color: #10B981; font-weight: 700; border: 1px solid #1F2937; border-radius: 6px; margin-top: 6px; padding-top: 14px; }");
    auto *perfLayout = new QVBoxLayout(perfGroup);

    m_comboPerfMode = new QComboBox(perfGroup);
    m_comboPerfMode->addItem("High Performance Mode (Direct Mesa DRI3 Passthrough)");
    m_comboPerfMode->addItem("Compatibility Mode (Safe Render Fallback)");
    m_comboPerfMode->setCurrentIndex(s.value("perf/mode", 0).toInt());
    perfLayout->addWidget(m_comboPerfMode);
    layout->addWidget(perfGroup);

    // High Frame Rate Slider (60 to 240 FPS)
    auto *fpsGroup = new QGroupBox("Frame Rate (High FPS & Wayland V-Sync)", tab);
    fpsGroup->setStyleSheet("QGroupBox { color: #10B981; font-weight: 700; border: 1px solid #1F2937; border-radius: 6px; margin-top: 6px; padding-top: 14px; }");
    auto *fpsLayout = new QVBoxLayout(fpsGroup);
    auto *fpsH = new QHBoxLayout();

    auto detectCurrentMonitorHz = []() -> int {
        if (QScreen *scr = QGuiApplication::primaryScreen()) {
            if (scr->refreshRate() >= 24.0) {
                return qBound(30, qRound(scr->refreshRate()), 240);
            }
        }
        return 60;
    };
    int monitorHz = detectCurrentMonitorHz();
    if (!s.contains("perf/fps")) {
        s.setValue("perf/fps", monitorHz);
    }
    int savedFps = qBound(30, s.value("perf/fps", monitorHz).toInt(), 240);
    m_sliderFps = new QSlider(Qt::Horizontal, fpsGroup);
    m_sliderFps->setRange(30, 240);
    m_sliderFps->setSingleStep(15);
    m_sliderFps->setValue(savedFps);

    m_lblFpsValue = new QLabel(QString("%1 FPS").arg(savedFps), fpsGroup);
    m_lblFpsValue->setStyleSheet("color: #00FF66; font-weight: 700; font-family: monospace; min-width: 70px;");

    m_lblFpsWarn = new QLabel(fpsGroup);
    m_lblFpsWarn->setWordWrap(true);
    m_lblFpsWarn->setStyleSheet("color: #F59E0B; font-size: 11px; font-weight: 600; padding-top: 2px;");
    auto updateFpsWarning = [this, detectCurrentMonitorHz](int val) {
        int monitorHz = detectCurrentMonitorHz();
        if (val > monitorHz) {
            m_lblFpsWarn->setText(
                QString("⚠️ Notice: Your display refresh rate is %1 Hz. You will not visually see more than %1 FPS.")
                    .arg(monitorHz)
            );
            m_lblFpsWarn->show();
        } else {
            m_lblFpsWarn->hide();
        }
    };
    updateFpsWarning(savedFps);

    connect(m_sliderFps, &QSlider::valueChanged, this, [this, updateFpsWarning](int val) {
        m_lblFpsValue->setText(QString("%1 FPS").arg(val));
        updateFpsWarning(val);
    });
    fpsH->addWidget(m_sliderFps);
    fpsH->addWidget(m_lblFpsValue);
    fpsLayout->addLayout(fpsH);
    fpsLayout->addWidget(m_lblFpsWarn);

    // Wayland V-Sync toggle
    m_checkVsync = new QCheckBox("Synchronize with Wayland Compositor V-Sync", fpsGroup);
    m_checkVsync->setChecked(s.value("perf/vsync", true).toBool());
    fpsLayout->addWidget(m_checkVsync);

    layout->addWidget(fpsGroup);

    // FPS Counter HUD Group
    auto *hudGroup = new QGroupBox("On-Screen FPS Counter (Fullscreen Bottom-Left HUD)", tab);
    hudGroup->setStyleSheet("QGroupBox { color: #10B981; font-weight: 700; border: 1px solid #1F2937; border-radius: 6px; margin-top: 6px; padding-top: 14px; }");
    auto *hudLayout = new QVBoxLayout(hudGroup);
    hudLayout->setSpacing(10);

    m_checkShowFps = new QCheckBox("Show FPS counter on screen", hudGroup);
    m_checkShowFps->setChecked(s.value("perf/show_fps", true).toBool());
    hudLayout->addWidget(m_checkShowFps);

    auto *scaleRow = new QHBoxLayout();
    auto *lblScale = new QLabel("HUD Size:", hudGroup);
    lblScale->setStyleSheet("color: #9CA3AF; font-size: 12px;");
    int savedScale = qBound(70, s.value("perf/fps_scale", 100).toInt(), 300);
    m_sliderFpsScale = new QSlider(Qt::Horizontal, hudGroup);
    m_sliderFpsScale->setRange(70, 300);
    m_sliderFpsScale->setSingleStep(5);
    m_sliderFpsScale->setValue(savedScale);
    m_sliderFpsScale->setEnabled(m_checkShowFps->isChecked());

    m_lblFpsScaleVal = new QLabel(QString("%1%").arg(savedScale), hudGroup);
    m_lblFpsScaleVal->setStyleSheet("color: #00FF66; font-weight: 700; font-family: monospace; min-width: 50px;");
    connect(m_sliderFpsScale, &QSlider::valueChanged, this, [this](int val) {
        m_lblFpsScaleVal->setText(QString("%1%").arg(val));
    });
    connect(m_checkShowFps, &QCheckBox::toggled, m_sliderFpsScale, &QSlider::setEnabled);

    scaleRow->addWidget(lblScale);
    scaleRow->addWidget(m_sliderFpsScale);
    scaleRow->addWidget(m_lblFpsScaleVal);
    hudLayout->addLayout(scaleRow);

    auto *intervalRow = new QHBoxLayout();
    auto *lblInterval = new QLabel("Update Rate:", hudGroup);
    lblInterval->setStyleSheet("color: #9CA3AF; font-size: 12px;");
    int savedInterval = qBound(250, s.value("perf/fps_interval_ms", 500).toInt(), 2000);
    m_sliderFpsInterval = new QSlider(Qt::Horizontal, hudGroup);
    m_sliderFpsInterval->setRange(250, 2000);
    m_sliderFpsInterval->setSingleStep(50);
    m_sliderFpsInterval->setPageStep(250);
    m_sliderFpsInterval->setValue(savedInterval);

    auto formatInterval = [](int ms) -> QString {
        if (ms >= 1000) {
            return QString("%1 s").arg(ms / 1000.0, 0, 'f', (ms % 1000 == 0) ? 0 : 2);
        }
        return QString("%1 ms").arg(ms);
    };
    m_lblFpsIntervalVal = new QLabel(formatInterval(savedInterval), hudGroup);
    m_lblFpsIntervalVal->setStyleSheet("color: #00FF66; font-weight: 700; font-family: monospace; min-width: 55px;");
    connect(m_sliderFpsInterval, &QSlider::valueChanged, this, [this, formatInterval](int val) {
        m_lblFpsIntervalVal->setText(formatInterval(val));
    });

    intervalRow->addWidget(lblInterval);
    intervalRow->addWidget(m_sliderFpsInterval);
    intervalRow->addWidget(m_lblFpsIntervalVal);
    hudLayout->addLayout(intervalRow);

    layout->addWidget(hudGroup);
    layout->addStretch(1);
    return tab;
}

// ----------------------------------------------------------------------------
// 2. Display
// ----------------------------------------------------------------------------
QWidget *SettingsDialog::createDisplayTab()
{
    auto *tab = new QWidget(this);
    auto *layout = new QVBoxLayout(tab);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(14);

    QSettings s("LinStack", "LinStack");

    // Display Orientation
    auto *oriGroup = new QGroupBox("Display Orientation", tab);
    oriGroup->setStyleSheet("QGroupBox { color: #10B981; font-weight: 700; border: 1px solid #1F2937; border-radius: 6px; margin-top: 6px; padding-top: 14px; }");
    auto *oriLayout = new QHBoxLayout(oriGroup);

    m_radioLandscape = new QRadioButton("Landscape (Tablet Mode - 16:9)", oriGroup);
    m_radioPortrait = new QRadioButton("Portrait (Phone Mode - 9:16)", oriGroup);
    int savedOri = s.value("display/orientation", 0).toInt();
    if (savedOri == 1) {
        m_radioPortrait->setChecked(true);
    } else {
        m_radioLandscape->setChecked(true);
    }
    oriLayout->addWidget(m_radioLandscape);
    oriLayout->addWidget(m_radioPortrait);
    layout->addWidget(oriGroup);

    // Resolution Presets
    QSize nativeScr(1920, 1080);
    if (QScreen *scr = QGuiApplication::primaryScreen()) {
        if (scr->size().width() > 0 && scr->size().height() > 0) {
            nativeScr = scr->size();
        }
    }
    const QString nativeLabel = QString("Native (%1 x %2)").arg(nativeScr.width()).arg(nativeScr.height());

    auto *resGroup = new QGroupBox("Display Resolution", tab);
    resGroup->setStyleSheet("QGroupBox { color: #10B981; font-weight: 700; border: 1px solid #1F2937; border-radius: 6px; margin-top: 6px; padding-top: 14px; }");
    auto *resLayout = new QVBoxLayout(resGroup);
    resLayout->setSpacing(10);

    m_comboResolution = new QComboBox(resGroup);
    m_comboResolution->addItem(nativeLabel);
    const QStringList presets = {
        "1920 x 1080 (FHD)",
        "1600 x 900 (HD+)",
        "1280 x 720 (HD)",
        "960 x 540 (qHD)",
        "2560 x 1440 (2K QHD)",
        "3840 x 2160 (4K UHD)"
    };
    for (const QString &p : presets) {
        if (!p.startsWith(QString("%1 x %2").arg(nativeScr.width()).arg(nativeScr.height()))) {
            m_comboResolution->addItem(p);
        }
    }
    m_comboResolution->addItem("Custom");

    QString savedRes = s.value("display/resolution", nativeLabel).toString();
    int resIdx = m_comboResolution->findText(savedRes);
    if (resIdx >= 0) {
        m_comboResolution->setCurrentIndex(resIdx);
    } else if (savedRes.startsWith("Native (")) {
        m_comboResolution->setCurrentIndex(0);
    } else {
        m_comboResolution->setCurrentIndex(0);
    }
    resLayout->addWidget(m_comboResolution);

    // Custom Width & Height Inputs (shown only when "Custom" is selected)
    m_customResWidget = new QWidget(resGroup);
    auto *customLayout = new QHBoxLayout(m_customResWidget);
    customLayout->setContentsMargins(0, 2, 0, 2);
    customLayout->setSpacing(10);

    const QString spinStyle =
        "QSpinBox { background-color: #0D121D; color: #00FF66; border: 1px solid #1F2937; "
        "border-radius: 5px; padding: 5px 8px; font-weight: 700; font-family: monospace; }"
        "QSpinBox:focus { border-color: #10B981; }";

    auto *lblW = new QLabel("Width:", m_customResWidget);
    lblW->setStyleSheet("color: #9CA3AF; font-size: 12px;");
    m_spinCustomWidth = new QSpinBox(m_customResWidget);
    m_spinCustomWidth->setRange(320, 7680);
    m_spinCustomWidth->setSingleStep(10);
    m_spinCustomWidth->setSuffix(" px");
    m_spinCustomWidth->setStyleSheet(spinStyle);
    m_spinCustomWidth->setValue(s.value("display/custom_width", nativeScr.width()).toInt());

    auto *lblH = new QLabel("Height:", m_customResWidget);
    lblH->setStyleSheet("color: #9CA3AF; font-size: 12px;");
    m_spinCustomHeight = new QSpinBox(m_customResWidget);
    m_spinCustomHeight->setRange(240, 4320);
    m_spinCustomHeight->setSingleStep(10);
    m_spinCustomHeight->setSuffix(" px");
    m_spinCustomHeight->setStyleSheet(spinStyle);
    m_spinCustomHeight->setValue(s.value("display/custom_height", nativeScr.height()).toInt());

    customLayout->addWidget(lblW);
    customLayout->addWidget(m_spinCustomWidth, 1);
    customLayout->addWidget(lblH);
    customLayout->addWidget(m_spinCustomHeight, 1);
    resLayout->addWidget(m_customResWidget);

    m_customResWidget->setVisible(m_comboResolution->currentText() == "Custom");
    connect(m_comboResolution, &QComboBox::currentTextChanged, this, [this](const QString &text) {
        if (m_customResWidget) {
            m_customResWidget->setVisible(text == "Custom");
        }
    });

    layout->addWidget(resGroup);

    // Pixel Density (DPI)
    auto *dpiGroup = new QGroupBox("Pixel Density (DPI)", tab);
    dpiGroup->setStyleSheet("QGroupBox { color: #10B981; font-weight: 700; border: 1px solid #1F2937; border-radius: 6px; margin-top: 6px; padding-top: 14px; }");
    auto *dpiLayout = new QVBoxLayout(dpiGroup);
    dpiLayout->setSpacing(10);

    m_comboDpi = new QComboBox(dpiGroup);
    m_comboDpi->addItem("Ultra High DPI (480 DPI)", 480);
    m_comboDpi->addItem("High DPI (320 DPI) - Crisp fonts && gaming HUD", 320);
    m_comboDpi->addItem("Medium DPI (240 DPI) - Standard Android layout", 240);
    m_comboDpi->addItem("Low DPI (160 DPI) - Maximum screen space", 160);
    m_comboDpi->addItem("Custom", -1);

    int savedDpi = s.value("display/dpi", 320).toInt();
    bool isCustomDpi = s.value("display/dpi_is_custom", false).toBool();
    if (isCustomDpi) {
        m_comboDpi->setCurrentIndex(m_comboDpi->count() - 1);
    } else {
        int dpiIdx = m_comboDpi->findData(savedDpi);
        if (dpiIdx >= 0) {
            m_comboDpi->setCurrentIndex(dpiIdx);
        } else {
            m_comboDpi->setCurrentIndex(m_comboDpi->count() - 1);
            isCustomDpi = true;
        }
    }
    dpiLayout->addWidget(m_comboDpi);

    // Custom DPI Input (shown only when "Custom" is selected)
    m_customDpiWidget = new QWidget(dpiGroup);
    auto *customDpiLayout = new QHBoxLayout(m_customDpiWidget);
    customDpiLayout->setContentsMargins(0, 2, 0, 2);
    customDpiLayout->setSpacing(10);

    auto *lblDpiVal = new QLabel("Custom DPI:", m_customDpiWidget);
    lblDpiVal->setStyleSheet("color: #9CA3AF; font-size: 12px;");
    m_spinCustomDpi = new QSpinBox(m_customDpiWidget);
    m_spinCustomDpi->setRange(120, 640);
    m_spinCustomDpi->setSingleStep(10);
    m_spinCustomDpi->setSuffix(" DPI");
    m_spinCustomDpi->setStyleSheet(spinStyle);
    m_spinCustomDpi->setValue(s.value("display/custom_dpi", savedDpi).toInt());

    customDpiLayout->addWidget(lblDpiVal);
    customDpiLayout->addWidget(m_spinCustomDpi, 1);
    dpiLayout->addWidget(m_customDpiWidget);

    m_customDpiWidget->setVisible(m_comboDpi->currentText() == "Custom");
    connect(m_comboDpi, &QComboBox::currentTextChanged, this, [this](const QString &text) {
        setProperty("dpi_modified", true);
        if (m_customDpiWidget) {
            m_customDpiWidget->setVisible(text == "Custom");
        }
    });
    connect(m_spinCustomDpi, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
        setProperty("dpi_modified", true);
    });

    layout->addWidget(dpiGroup);

    layout->addStretch(1);
    return tab;
}

// ----------------------------------------------------------------------------
// 3. Graphics & Audio
// ----------------------------------------------------------------------------
QWidget *SettingsDialog::createGraphicsAudioTab()
{
    auto *tab = new QWidget(this);
    auto *layout = new QVBoxLayout(tab);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(14);

    QSettings s("LinStack", "LinStack");

    auto *gpuGroup = new QGroupBox("Graphics Subsystem & Renderer", tab);
    gpuGroup->setStyleSheet("QGroupBox { color: #10B981; font-weight: 700; border: 1px solid #1F2937; border-radius: 6px; margin-top: 6px; padding-top: 14px; }");
    auto *gpuLayout = new QFormLayout(gpuGroup);

    m_comboGpuDevice = new QComboBox(gpuGroup);
    m_comboGpuDevice->addItem("Auto-Detect (Recommended)", "");
    QDir driDir("/dev/dri");
    for (const QString &node : driDir.entryList(QStringList() << "renderD*", QDir::System | QDir::Files, QDir::Name)) {
        QString devPath = "/dev/dri/" + node;
        QString drvName = "GPU";
        QString pciSlot;
        QFile uevent(QString("/sys/class/drm/%1/device/uevent").arg(node));
        if (uevent.open(QIODevice::ReadOnly | QIODevice::Text)) {
            for (const QByteArray &line : uevent.readAll().split('\n')) {
                if (line.startsWith("DRIVER=")) {
                    drvName = QString::fromUtf8(line.mid(7)).trimmed();
                } else if (line.startsWith("PCI_SLOT_NAME=")) {
                    pciSlot = QString::fromUtf8(line.mid(14)).trimmed();
                }
            }
        }

        QString friendlyName;
        if (!pciSlot.isEmpty()) {
            QProcess lspci;
            lspci.start("lspci", QStringList() << "-s" << pciSlot);
            if (lspci.waitForFinished(500)) {
                QString out = QString::fromUtf8(lspci.readAllStandardOutput()).trimmed();
                int colonIdx = out.indexOf(": ");
                if (colonIdx != -1) {
                    friendlyName = out.mid(colonIdx + 2).trimmed();
                    int revIdx = friendlyName.indexOf(" (rev ");
                    if (revIdx != -1) friendlyName = friendlyName.left(revIdx).trimmed();
                }
            }
        }
        if (friendlyName.isEmpty()) {
            if (drvName == "vgem") friendlyName = "Virtual GEM Software GPU";
            else if (drvName == "i915" || drvName == "xe") friendlyName = "Intel Integrated Graphics";
            else if (drvName == "amdgpu") friendlyName = "AMD Radeon Graphics";
            else if (drvName == "nvidia" || drvName == "nouveau") friendlyName = "NVIDIA Graphics";
            else friendlyName = QString("Graphics Adapter (%1)").arg(drvName);
        }
        m_comboGpuDevice->addItem(friendlyName, devPath);
    }
    QString savedDrm = s.value("graphics/drm_device", "").toString();
    int drmIdx = m_comboGpuDevice->findData(savedDrm);
    if (drmIdx >= 0) m_comboGpuDevice->setCurrentIndex(drmIdx);
    gpuLayout->addRow("GPU Render Node:", m_comboGpuDevice);

    m_comboRenderer = new QComboBox(gpuGroup);
    m_comboRenderer->addItem("OpenGL ES 3.2 (Mesa DRI3 Direct Rendering)");
    m_comboRenderer->addItem("Vulkan Mesa Open-Source Drivers (RADV / ANV / NVK)");
    m_comboRenderer->setCurrentIndex(s.value("graphics/renderer", 0).toInt());
    gpuLayout->addRow("Graphics Renderer:", m_comboRenderer);

    m_comboAstc = new QComboBox(gpuGroup);
    m_comboAstc->addItem("Hardware Decoding (Direct GPU)");
    m_comboAstc->addItem("Software Decoding (CPU Emulated)");
    m_comboAstc->setCurrentIndex(s.value("graphics/astc", 0).toInt());
    gpuLayout->addRow("ASTC Textures:", m_comboAstc);

    m_comboAudioBackend = new QComboBox(gpuGroup);
    m_comboAudioBackend->addItem("PipeWire Low-Latency Native Client");
    m_comboAudioBackend->addItem("PulseAudio Compatibility Layer");
    m_comboAudioBackend->setCurrentIndex(s.value("graphics/audio", 0).toInt());
    gpuLayout->addRow("Audio Subsystem:", m_comboAudioBackend);

    layout->addWidget(gpuGroup);
    layout->addStretch(1);
    return tab;
}

// ----------------------------------------------------------------------------
// 4. Devices
// ----------------------------------------------------------------------------
QWidget *SettingsDialog::createDevicesTab()
{
    auto *tab = new QWidget(this);
    auto *layout = new QVBoxLayout(tab);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(14);

    QSettings s("LinStack", "LinStack");

    // Input Peripherals
    auto *inputGroup = new QGroupBox("Input & Peripherals Configuration", tab);
    inputGroup->setStyleSheet("QGroupBox { color: #10B981; font-weight: 700; border: 1px solid #1F2937; border-radius: 6px; margin-top: 6px; padding-top: 14px; }");
    auto *inputLayout = new QFormLayout(inputGroup);

    m_comboPassthrough = new QComboBox(inputGroup);
    m_comboPassthrough->addItem("Raw Input (Direct libevdev & Wayland Seat Capture)");
    m_comboPassthrough->addItem("Standard Desktop Pointer (Qt Synthesized Events)");
    m_comboPassthrough->setCurrentIndex(s.value("devices/passthrough_mode", 0).toInt());
    inputLayout->addRow("Passthrough Mode:", m_comboPassthrough);

    m_checkGamepadAuto = new QCheckBox("Enable Gamepad / Controller Auto-Detection (Xbox / DualShock / Generic)", inputGroup);
    m_checkGamepadAuto->setChecked(s.value("devices/gamepad_autodetect", true).toBool());
    inputLayout->addRow("", m_checkGamepadAuto);

    layout->addWidget(inputGroup);

    // Audio & Camera Devices
    auto *mediaGroup = new QGroupBox("Audio Input & Camera Devices", tab);
    mediaGroup->setStyleSheet("QGroupBox { color: #10B981; font-weight: 700; border: 1px solid #1F2937; border-radius: 6px; margin-top: 6px; padding-top: 14px; }");
    auto *mediaLayout = new QFormLayout(mediaGroup);

    m_comboMicDevice = new QComboBox(mediaGroup);
    m_comboMicDevice->addItem("Default System Microphone (PipeWire / ALSA)");
    m_comboMicDevice->addItem("Virtual PulseAudio Stream");
    m_comboMicDevice->addItem("Disabled");
    m_comboMicDevice->setCurrentIndex(s.value("devices/mic_device", 0).toInt());
    mediaLayout->addRow("Microphone Device:", m_comboMicDevice);

    m_comboCameraDevice = new QComboBox(mediaGroup);
    m_comboCameraDevice->addItem("Virtual Video Loopback (/dev/video0)");
    m_comboCameraDevice->addItem("Integrated Webcam (V4L2 Direct)");
    m_comboCameraDevice->addItem("Disabled");
    m_comboCameraDevice->setCurrentIndex(s.value("devices/cam_device", 0).toInt());
    mediaLayout->addRow("Camera Device:", m_comboCameraDevice);

    layout->addWidget(mediaGroup);
    layout->addStretch(1);
    return tab;
}

// ----------------------------------------------------------------------------
// 5. Preferences
// ----------------------------------------------------------------------------
QWidget *SettingsDialog::createPreferencesTab()
{
    auto *tab = new QWidget(this);
    auto *layout = new QVBoxLayout(tab);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(14);

    QSettings s("LinStack", "LinStack");

    auto *prefGroup = new QGroupBox("General Application Preferences", tab);
    prefGroup->setStyleSheet("QGroupBox { color: #10B981; font-weight: 700; border: 1px solid #1F2937; border-radius: 6px; margin-top: 6px; padding-top: 14px; }");
    auto *prefLayout = new QVBoxLayout(prefGroup);
    prefLayout->setSpacing(10);

    m_checkConfirmExit = new QCheckBox("Confirm before closing LinStack", prefGroup);
    m_checkConfirmExit->setChecked(s.value("preferences/confirm_exit", true).toBool());
    prefLayout->addWidget(m_checkConfirmExit);

    m_checkShowToasts = new QCheckBox("Show toast notifications for container events", prefGroup);
    m_checkShowToasts->setChecked(s.value("preferences/show_toasts", true).toBool());
    prefLayout->addWidget(m_checkShowToasts);

    m_checkRememberGeometry = new QCheckBox("Remember window size and position on exit", prefGroup);
    m_checkRememberGeometry->setChecked(s.value("preferences/remember_geometry", true).toBool());
    prefLayout->addWidget(m_checkRememberGeometry);

    layout->addWidget(prefGroup);

    auto *closeGroup = new QGroupBox("Close Button Behavior", tab);
    closeGroup->setStyleSheet("QGroupBox { color: #10B981; font-weight: 700; border: 1px solid #1F2937; border-radius: 6px; margin-top: 6px; padding-top: 14px; }");
    auto *closeLayout = new QFormLayout(closeGroup);

    m_comboCloseBehavior = new QComboBox(closeGroup);
    m_comboCloseBehavior->addItem("Close program only (Close UI)");
    m_comboCloseBehavior->addItem("Close program and Session");
    m_comboCloseBehavior->addItem("Close program and Service");
    const int savedCloseBehavior = qBound(0, s.value("preferences/close_behavior", 1).toInt(), 2);
    m_comboCloseBehavior->setCurrentIndex(savedCloseBehavior);
    closeLayout->addRow("When closing LinStack:", m_comboCloseBehavior);

    auto *closeDesc = new QLabel(
        "• Close program only (Close UI): Exits the UI cleanly while keeping the compositor, Android session, and service running.\n"
        "• Close program and Session: Stops the Android session and compositor while keeping the background service active.\n"
        "• Close program and Service: Stops the Android session, compositor, and linstack-container.service.",
        closeGroup
    );
    closeDesc->setWordWrap(true);
    closeDesc->setStyleSheet("color: #9CA3AF; font-size: 11px;");
    closeLayout->addRow(closeDesc);

    layout->addWidget(closeGroup);

    auto *scrollGroup = new QGroupBox("Mouse Wheel Scroll-to-Swipe", tab);
    scrollGroup->setStyleSheet("QGroupBox { color: #10B981; font-weight: 700; border: 1px solid #1F2937; border-radius: 6px; margin-top: 6px; padding-top: 14px; }");
    auto *scrollLayout = new QVBoxLayout(scrollGroup);
    scrollLayout->setSpacing(8);

    auto *scrollDesc = new QLabel("Converts mouse wheel scrolling into a smooth touch swipe at the cursor position.", scrollGroup);
    scrollDesc->setWordWrap(true);
    scrollDesc->setStyleSheet("color: #9CA3AF; font-size: 11px;");
    scrollLayout->addWidget(scrollDesc);

    auto *scrollRow = new QHBoxLayout();
    auto *lblScroll = new QLabel("Swipe Distance Sensitivity:", scrollGroup);
    lblScroll->setStyleSheet("color: #E5E7EB; font-size: 12px;");

    int savedScrollSens = qBound(20, s.value("preferences/scroll_swipe_sens", 100).toInt(), 400);
    m_sliderScrollSens = new QSlider(Qt::Horizontal, scrollGroup);
    m_sliderScrollSens->setRange(20, 400);
    m_sliderScrollSens->setSingleStep(10);
    m_sliderScrollSens->setValue(savedScrollSens);

    m_lblScrollSensVal = new QLabel(QString("%1%").arg(savedScrollSens), scrollGroup);
    m_lblScrollSensVal->setStyleSheet("color: #00FF66; font-weight: 700; font-family: monospace; min-width: 50px;");
    connect(m_sliderScrollSens, &QSlider::valueChanged, this, [this](int val) {
        m_lblScrollSensVal->setText(QString("%1%").arg(val));
    });

    scrollRow->addWidget(lblScroll);
    scrollRow->addWidget(m_sliderScrollSens);
    scrollRow->addWidget(m_lblScrollSensVal);
    scrollLayout->addLayout(scrollRow);

    layout->addWidget(scrollGroup);
    layout->addStretch(1);
    return tab;
}

// ----------------------------------------------------------------------------
// 6. Phone Profile
// ----------------------------------------------------------------------------
QWidget *SettingsDialog::createPhoneProfileTab()
{
    auto *tab = new QWidget(this);
    auto *layout = new QVBoxLayout(tab);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(14);

    QSettings s("LinStack", "LinStack");

    auto *phoneGroup = new QGroupBox("Device Spoofing (linstack-scripts)", tab);
    phoneGroup->setStyleSheet("QGroupBox { color: #10B981; font-weight: 700; border: 1px solid #1F2937; border-radius: 6px; margin-top: 6px; padding-top: 14px; }");
    auto *phoneLayout = new QVBoxLayout(phoneGroup);

    auto *phoneDesc = new QLabel("Select a high-end mobile fingerprint to unlock 90/120/144 FPS in PUBG Mobile, Free Fire, etc.", phoneGroup);
    phoneDesc->setStyleSheet("color: #9CA3AF; font-size: 11px;");
    phoneLayout->addWidget(phoneDesc);

    m_comboPhoneProfile = new QComboBox(phoneGroup);
    m_comboPhoneProfile->addItem("ASUS ROG Phone 5 (144 FPS Profile - ASUS_I005D)");
    m_comboPhoneProfile->addItem("OnePlus 9 Pro (90 FPS Profile - LE2123)");
    m_comboPhoneProfile->addItem("Samsung Galaxy S21 Ultra (120 FPS Profile - SM-G998B)");

    QString savedProfile = s.value("phone/profile", "ASUS ROG Phone 5 (144 FPS Profile - ASUS_I005D)").toString();
    int profIdx = m_comboPhoneProfile->findText(savedProfile);
    if (profIdx >= 0) m_comboPhoneProfile->setCurrentIndex(profIdx);

    phoneLayout->addWidget(m_comboPhoneProfile);
    layout->addWidget(phoneGroup);

    layout->addStretch(1);
    return tab;
}

// ----------------------------------------------------------------------------
// 6. LinStack Scripts (Index 6, right after Phone Profile)
// ----------------------------------------------------------------------------
QWidget *SettingsDialog::createLinStackScriptsTab()
{
    auto *tab = new QWidget(this);
    auto *layout = new QVBoxLayout(tab);
    layout->setContentsMargins(14, 14, 14, 12);
    layout->setSpacing(10);

    // Top Status Header: Detected Android Version Badge + Optional Venv Setup Button
    auto *headerRow = new QHBoxLayout();
    headerRow->setSpacing(8);

    m_lblDetectedAndroid = new QLabel("Detected Target: Android 11 (Default)", tab);
    m_lblDetectedAndroid->setStyleSheet(
        "background-color: rgba(16, 185, 129, 0.14);"
        "color: #00FF66;"
        "border: 1px solid #10B981;"
        "border-radius: 5px;"
        "padding: 5px 10px;"
        "font-size: 11px;"
        "font-weight: 700;"
    );
    m_lblDetectedAndroid->setToolTip("Automatically detected from the LinStack container rootfs / props / config.");
    headerRow->addWidget(m_lblDetectedAndroid);
    headerRow->addStretch(1);

    m_btnSetupVenv = new QPushButton("⚙ Setup Scripts Environment", tab);
    m_btnSetupVenv->setCursor(Qt::PointingHandCursor);
    m_btnSetupVenv->setToolTip("Creates the Python virtual environment and installs required packages for LinStack_Scripts.");
    m_btnSetupVenv->setStyleSheet(
        "QPushButton { background: #161F30; border: 1px solid #F59E0B; color: #FBBF24; "
        "font-weight: 700; font-size: 11px; padding: 5px 10px; border-radius: 5px; }"
        "QPushButton:hover { background: rgba(245, 158, 11, 0.2); }"
        "QPushButton:disabled { background-color: #111827; border-color: #1F2937; color: #4B5563; }"
    );
    connect(m_btnSetupVenv, &QPushButton::clicked, this, [this]() {
        if (m_service) m_service->installScriptsEnvironment();
    });
    headerRow->addWidget(m_btnSetupVenv);

    layout->addLayout(headerRow);

    // Scrollable Container for Standard Packages + Bottom Hack Section
    auto *scroll = new QScrollArea(tab);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollBar:vertical { background: #0D121D; width: 8px; border-radius: 4px; }"
        "QScrollBar::handle:vertical { background: #1F2937; min-height: 24px; border-radius: 4px; }"
        "QScrollBar::handle:vertical:hover { background: #10B981; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }"
    );

    auto *scrollContent = new QWidget(scroll);
    scrollContent->setStyleSheet("background: transparent;");
    auto *scrollLayout = new QVBoxLayout(scrollContent);
    scrollLayout->setContentsMargins(0, 2, 6, 4);
    scrollLayout->setSpacing(8);

    struct ScriptItemSpec {
        QString id;
        QString title;
        QString tooltip;
    };

    const QList<ScriptItemSpec> standardPackages = {
        {
            "gapps",
            "Google Play Services (GApps)",
            "Installs Google Play Store, Google Play Services, and Google Services Framework (OpenGApps for Android 11 / MindTheGapps for Android 13)."
        },
        {
            "microg",
            "microG Services",
            "Lightweight open-source replacement for Google Play Services with lower RAM/CPU usage, plus Aurora Store and Aurora Droid."
        },
        {
            "magisk",
            "Magisk Root (Magisk Delta)",
            "Installs Magisk Delta into the LinStack system overlay for root access, Zygisk modules, and root hiding."
        },
        {
            "widevine",
            "Widevine DRM (L3)",
            "Installs Widevine DRM L3 libraries required for protected streaming playback in apps like Netflix, Disney+, and Prime Video."
        },
        {
            "smartdock",
            "SmartDock Desktop Launcher",
            "Installs SmartDock — a desktop-mode launcher and taskbar tailored for windowed Android and mouse/keyboard navigation."
        },
        {
            "fdroidpriv",
            "F-Droid Privileged Extension",
            "Installs F-Droid and the F-Droid Privileged Extension for silent background app installations and updates."
        }
    };

    auto createItemRow = [this](QWidget *parentWidget, const ScriptItemSpec &spec, bool isHack) -> QFrame* {
        auto *row = new QFrame(parentWidget);
        row->setToolTip(spec.tooltip);
        row->setStyleSheet(
            "QFrame { background-color: #0D121D; border: 1px solid #1F2937; border-radius: 6px; }"
            "QFrame:hover { border-color: #10B981; background-color: #111827; }"
        );
        auto *rowLay = new QHBoxLayout(row);
        rowLay->setContentsMargins(12, 8, 10, 8);
        rowLay->setSpacing(10);

        auto *textCol = new QVBoxLayout();
        textCol->setSpacing(2);

        auto *lblTitle = new QLabel(spec.title, row);
        lblTitle->setStyleSheet("color: #F9FAFB; font-size: 12px; font-weight: 700; border: none; background: transparent;");
        lblTitle->setToolTip(spec.tooltip);
        textCol->addWidget(lblTitle);

        auto *lblSub = new QLabel(spec.id, row);
        lblSub->setStyleSheet("color: #6B7280; font-size: 10px; font-family: monospace; border: none; background: transparent;");
        lblSub->setToolTip(spec.tooltip);
        textCol->addWidget(lblSub);

        rowLay->addLayout(textCol, 1);

        auto *btn = new QPushButton(isHack ? "Hack" : "Install", row);
        btn->setFixedSize(94, 28);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setToolTip(spec.tooltip);
        updateActionButtonStyle(btn, false, isHack);

        const QString itemId = spec.id;
        connect(btn, &QPushButton::clicked, this, [this, itemId, isHack]() {
            if (!m_service || m_scriptBusy) return;
            if (m_service->isScriptComponentInstalled(itemId)) {
                m_service->uninstallScriptComponent(itemId);
            } else if (isHack) {
                m_service->applyHackComponent(itemId);
            } else {
                m_service->installScriptComponent(itemId);
            }
        });

        rowLay->addWidget(btn);
        m_scriptActionButtons.insert(spec.id, btn);
        m_scriptTooltips.insert(spec.id, spec.tooltip);
        return row;
    };

    for (const auto &spec : standardPackages) {
        scrollLayout->addWidget(createItemRow(scrollContent, spec, false));
    }

    {
        QFile cpuFile(QStringLiteral("/proc/cpuinfo"));
        if (cpuFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QByteArray cpuInfo = cpuFile.readAll();
            if (cpuInfo.contains("AuthenticAMD") && !cpuInfo.contains("GenuineIntel")) {
                m_recommendedArmBridge = QStringLiteral("libndk");
            }
        }
        m_lastUninstalledArmChoice = m_recommendedArmBridge;

        auto *armRow = new QFrame(scrollContent);
        armRow->setStyleSheet(
            "QFrame { background-color: #0D121D; border: 1px solid #1F2937; border-radius: 6px; }"
            "QFrame:hover { border-color: #10B981; background-color: #111827; }"
        );
        auto *armOuter = new QVBoxLayout(armRow);
        armOuter->setContentsMargins(12, 8, 10, 8);
        armOuter->setSpacing(5);

        auto *armTop = new QHBoxLayout();
        armTop->setSpacing(10);

        auto *lblArmTitle = new QLabel(QStringLiteral("ARM Translation Layer"), armRow);
        lblArmTitle->setStyleSheet("color: #F9FAFB; font-size: 12px; font-weight: 700; border: none; background: transparent;");
        armTop->addWidget(lblArmTitle, 1);

        m_comboArmBridge = new QComboBox(armRow);
        m_comboArmBridge->addItem(QStringLiteral("libhoudini"), QStringLiteral("libhoudini"));
        m_comboArmBridge->addItem(QStringLiteral("libndk"), QStringLiteral("libndk"));
        const int defIdx = m_comboArmBridge->findData(m_recommendedArmBridge);
        m_comboArmBridge->setCurrentIndex(defIdx >= 0 ? defIdx : 0);
        m_comboArmBridge->setStyleSheet(
            "QComboBox { background-color: #161F30; color: #F9FAFB; border: 1px solid #1F2937; border-radius: 5px; padding: 3px 8px; min-width: 118px; }"
            "QComboBox:disabled { background-color: #111827; color: #6B7280; border-color: #1F2937; }"
        );
        armTop->addWidget(m_comboArmBridge);

        m_btnArmBridgeAction = new QPushButton(QStringLiteral("Install"), armRow);
        m_btnArmBridgeAction->setFixedSize(94, 28);
        m_btnArmBridgeAction->setCursor(Qt::PointingHandCursor);
        updateActionButtonStyle(m_btnArmBridgeAction, false, false);
        armTop->addWidget(m_btnArmBridgeAction);

        armOuter->addLayout(armTop);

        m_lblArmBridgeHint = new QLabel(armRow);
        m_lblArmBridgeHint->setWordWrap(true);
        m_lblArmBridgeHint->setStyleSheet("color: #F59E0B; font-size: 10px; border: none; background: transparent;");
        m_lblArmBridgeHint->hide();
        armOuter->addWidget(m_lblArmBridgeHint);

        auto updateHint = [this]() {
            if (!m_comboArmBridge || !m_lblArmBridgeHint) return;
            const QString chosen = m_comboArmBridge->currentData().toString();
            if (m_comboArmBridge->isEnabled() &&
                m_recommendedArmBridge == QStringLiteral("libhoudini") &&
                chosen == QStringLiteral("libndk")) {
                m_lblArmBridgeHint->setText(QStringLiteral("Hint: libhoudini is preferred for Intel processors."));
                m_lblArmBridgeHint->show();
            } else {
                m_lblArmBridgeHint->hide();
            }
        };

        connect(m_comboArmBridge, &QComboBox::currentIndexChanged, this, [this, updateHint](int) {
            if (m_comboArmBridge && m_comboArmBridge->isEnabled()) {
                m_lastUninstalledArmChoice = m_comboArmBridge->currentData().toString();
            }
            updateHint();
        });

        connect(m_btnArmBridgeAction, &QPushButton::clicked, this, [this]() {
            if (!m_service || m_scriptBusy || !m_comboArmBridge) return;
            const bool houdiniInstalled = m_service->isScriptComponentInstalled(QStringLiteral("libhoudini"));
            const bool ndkInstalled = m_service->isScriptComponentInstalled(QStringLiteral("libndk"));
            if (houdiniInstalled) {
                m_service->uninstallScriptComponent(QStringLiteral("libhoudini"));
            } else if (ndkInstalled) {
                m_service->uninstallScriptComponent(QStringLiteral("libndk"));
            } else {
                const QString selected = m_comboArmBridge->currentData().toString();
                m_lastUninstalledArmChoice = selected;
                m_service->installScriptComponent(selected);
            }
        });

        scrollLayout->addWidget(armRow);
    }

    // Bottom Dedicated Hack Section (below standard packages)
    m_hackGroup = new QGroupBox("Hack", scrollContent);
    m_hackGroup->setStyleSheet("QGroupBox { color: #F59E0B; font-weight: 700; border: 1px solid #374151; border-radius: 6px; margin-top: 8px; padding-top: 14px; }");
    auto *hackLayout = new QVBoxLayout(m_hackGroup);
    hackLayout->setContentsMargins(10, 10, 10, 10);
    hackLayout->setSpacing(8);

    const QList<ScriptItemSpec> hackOptions = {
        {
            "nodataperm",
            "No Data Permission (nodataperm)",
            "Hack: Grants full read/write permissions to /sdcard/Android/data & obb on Android 11"
        },
        {
            "hidestatusbar",
            "Hide Status Bar (hidestatusbar)",
            "Hack: Hides the top Android status bar for fullscreen gaming"
        }
    };

    for (const auto &spec : hackOptions) {
        hackLayout->addWidget(createItemRow(m_hackGroup, spec, true));
    }

    scrollLayout->addWidget(m_hackGroup);
    scrollLayout->addStretch(1);
    scroll->setWidget(scrollContent);
    layout->addWidget(scroll, 1);

    // Live Inline Progress Bar & Status Label
    auto *statusFrame = new QFrame(tab);
    statusFrame->setStyleSheet("QFrame { background-color: #0D121D; border: 1px solid #1F2937; border-radius: 6px; }");
    auto *statusLay = new QVBoxLayout(statusFrame);
    statusLay->setContentsMargins(10, 8, 10, 8);
    statusLay->setSpacing(5);

    m_lblScriptsStatus = new QLabel("Ready — hover over any item for details, then click Install / Uninstall.", statusFrame);
    m_lblScriptsStatus->setStyleSheet("color: #9CA3AF; font-size: 11px; border: none; background: transparent;");
    statusLay->addWidget(m_lblScriptsStatus);

    m_progressScripts = new QProgressBar(statusFrame);
    m_progressScripts->setRange(0, 100);
    m_progressScripts->setValue(0);
    m_progressScripts->setTextVisible(false);
    m_progressScripts->setFixedHeight(8);
    m_progressScripts->setStyleSheet(
        "QProgressBar { background-color: #161F30; border: 1px solid #1F2937; border-radius: 4px; }"
        "QProgressBar::chunk { background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #10B981, stop:1 #00FF66); border-radius: 3px; }"
    );
    statusLay->addWidget(m_progressScripts);

    layout->addWidget(statusFrame);
    return tab;
}

void SettingsDialog::updateActionButtonStyle(QPushButton *btn, bool installed, bool isHack)
{
    if (!btn) return;
    if (installed) {
        btn->setText("Uninstall");
        btn->setStyleSheet(
            "QPushButton { background-color: rgba(239, 68, 68, 0.18); border: 1px solid #EF4444; "
            "color: #FCA5A5; font-weight: 700; font-size: 11px; border-radius: 5px; }"
            "QPushButton:hover { background-color: rgba(239, 68, 68, 0.35); color: #FFFFFF; }"
            "QPushButton:disabled { background-color: #111827; border-color: #1F2937; color: #4B5563; }"
        );
    } else {
        btn->setText(isHack ? "Hack" : "Install");
        btn->setStyleSheet(
            "QPushButton { background-color: rgba(16, 185, 129, 0.18); border: 1px solid #10B981; "
            "color: #00FF66; font-weight: 700; font-size: 11px; border-radius: 5px; }"
            "QPushButton:hover { background-color: rgba(0, 255, 102, 0.28); color: #FFFFFF; }"
            "QPushButton:disabled { background-color: #111827; border-color: #1F2937; color: #4B5563; }"
        );
    }
}

void SettingsDialog::refreshScriptStates()
{
    if (!m_lblDetectedAndroid) return;

    int sdk = 0;
    QString ver = "11";
    QString scriptVer = "11";
    bool scriptsInstalled = false;
    bool venvReady = false;

    if (m_service) {
        m_scriptBusy = m_service->isScriptOperationRunning();
        scriptsInstalled = m_service->isScriptsInstalled();
        venvReady = m_service->isScriptsVenvReady();
        sdk = m_service->detectAndroidSdk();
        ver = m_service->detectAndroidVersion();
        scriptVer = m_service->scriptAndroidVersion();

        if (m_scriptBusy && m_lblScriptsStatus && !m_service->activeScriptOperation().isEmpty()) {
            m_lblScriptsStatus->setStyleSheet("color: #00FF66; font-size: 11px; font-weight: 600; border: none; background: transparent;");
            m_lblScriptsStatus->setText(QString("Running: %1...").arg(m_service->activeScriptOperation()));
        } else if (!scriptsInstalled && m_lblScriptsStatus) {
            m_lblScriptsStatus->setStyleSheet("color: #F59E0B; font-size: 11px; font-weight: 600; border: none; background: transparent;");
            m_lblScriptsStatus->setText(QString("LinStack_Scripts not found (checked %1).").arg(m_service->scriptsPath()));
        }
    } else {
        m_scriptBusy = false;
    }

    if (sdk > 0) {
        if (scriptVer != ver.section('.', 0, 0)) {
            m_lblDetectedAndroid->setText(
                QString("Detected Target: Android %1 (SDK %2 • Scripts: %3)").arg(ver).arg(sdk).arg(scriptVer));
        } else {
            m_lblDetectedAndroid->setText(
                QString("Detected Target: Android %1 (SDK %2)").arg(ver).arg(sdk));
        }
    } else {
        m_lblDetectedAndroid->setText(QString("Detected Target: Android %1 (Default)").arg(ver));
    }

    if (m_btnSetupVenv) {
        m_btnSetupVenv->setVisible(m_service && scriptsInstalled && !venvReady);
        m_btnSetupVenv->setEnabled(!m_scriptBusy);
    }

    const bool isAndroid11 = (scriptVer == "11");
    if (m_hackGroup) {
        m_hackGroup->setTitle(isAndroid11 ? "Hack (Android 11)" : "Hack (Android 11 Only)");
        m_hackGroup->setToolTip(isAndroid11
            ? "System framework hacks compatible with Android 11."
            : QString("Hacks require Android 11 (currently detected Android %1 / Scripts target %2).").arg(ver, scriptVer));
    }

    for (auto it = m_scriptActionButtons.constBegin(); it != m_scriptActionButtons.constEnd(); ++it) {
        const QString &id = it.key();
        QPushButton *btn = it.value();
        const bool isHack = (id == "nodataperm" || id == "hidestatusbar");
        const bool installed = m_service ? m_service->isScriptComponentInstalled(id) : false;

        updateActionButtonStyle(btn, installed, isHack);

        if (m_scriptBusy || !m_service || !scriptsInstalled) {
            btn->setEnabled(false);
            btn->setToolTip(m_scriptTooltips.value(id));
        } else if (isHack && !isAndroid11 && !installed) {
            btn->setEnabled(false);
            btn->setToolTip(QString("Requires Android 11 target (detected Android %1).").arg(ver));
        } else {
            btn->setEnabled(true);
            btn->setToolTip(m_scriptTooltips.value(id));
        }
    }

    if (m_comboArmBridge && m_btnArmBridgeAction) {
        const bool houdiniInstalled = m_service && m_service->isScriptComponentInstalled(QStringLiteral("libhoudini"));
        const bool ndkInstalled = m_service && m_service->isScriptComponentInstalled(QStringLiteral("libndk"));
        const bool anyInstalled = houdiniInstalled || ndkInstalled;

        m_comboArmBridge->blockSignals(true);
        if (anyInstalled) {
            const int activeIdx = m_comboArmBridge->findData(
                houdiniInstalled ? QStringLiteral("libhoudini") : QStringLiteral("libndk"));
            if (activeIdx >= 0) m_comboArmBridge->setCurrentIndex(activeIdx);
        } else {
            const QString restoreId = m_lastUninstalledArmChoice.isEmpty()
                ? m_recommendedArmBridge
                : m_lastUninstalledArmChoice;
            const int restoreIdx = m_comboArmBridge->findData(restoreId);
            if (restoreIdx >= 0) m_comboArmBridge->setCurrentIndex(restoreIdx);
        }
        m_comboArmBridge->blockSignals(false);

        const bool canInteract = !m_scriptBusy && m_service && scriptsInstalled;
        m_comboArmBridge->setEnabled(canInteract && !anyInstalled);
        m_btnArmBridgeAction->setEnabled(canInteract);
        updateActionButtonStyle(m_btnArmBridgeAction, anyInstalled, false);

        if (m_lblArmBridgeHint) {
            const QString chosen = m_comboArmBridge->currentData().toString();
            if (!anyInstalled &&
                m_recommendedArmBridge == QStringLiteral("libhoudini") &&
                chosen == QStringLiteral("libndk")) {
                m_lblArmBridgeHint->setText(QStringLiteral("Hint: libhoudini is preferred for Intel processors."));
                m_lblArmBridgeHint->show();
            } else {
                m_lblArmBridgeHint->hide();
            }
        }
    }
}

// ----------------------------------------------------------------------------
// 7. Shortcuts
// ----------------------------------------------------------------------------
QWidget *SettingsDialog::createShortcutsTab()
{
    auto *tab = new QWidget(this);
    auto *layout = new QVBoxLayout(tab);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);

    auto *desc = new QLabel("Click any shortcut button below and press your desired key combination (ESC to cancel).", tab);
    desc->setStyleSheet("color: #9CA3AF; font-size: 11px;");
    layout->addWidget(desc);

    m_tableShortcuts = new QTableWidget(8, 2, tab);
    m_tableShortcuts->setHorizontalHeaderLabels(QStringList() << "Action" << "Hotkey (Click to Record)");
    m_tableShortcuts->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tableShortcuts->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    m_tableShortcuts->setColumnWidth(1, 210);
    m_tableShortcuts->verticalHeader()->setVisible(false);
    m_tableShortcuts->verticalHeader()->setDefaultSectionSize(36);
    m_tableShortcuts->setSelectionMode(QAbstractItemView::NoSelection);
    m_tableShortcuts->setFocusPolicy(Qt::NoFocus);
    m_tableShortcuts->setStyleSheet(
        "QTableWidget { background-color: #0D121D; border: 1px solid #1F2937; border-radius: 6px; color: #F9FAFB; gridline-color: #1F2937; }"
        "QHeaderView::section { background-color: #161F30; color: #10B981; border: none; padding: 6px; font-weight: 700; }"
    );

    struct ShortcutEntry { QString keyId; QString action; QString defaultHotkey; };
    ShortcutEntry entries[] = {
        {"fullscreen",       "Toggle Fullscreen",          "F11"},
        {"keymapper_toggle", "Enable / Disable Keymapper", "Ctrl+Shift+M"},
        {"keymapper",        "Keymapper Editor Mode",      "Ctrl+Shift+K"},
        {"aim_lock",         "Lock / Free Mouse Cursor",   "Ctrl+Alt"},
        {"eco_mode",         "Toggle Eco Mode (1 FPS)",    "Ctrl+Shift+E"},
        {"screenshot",       "Take Screenshot",            "Ctrl+Shift+S"},
        {"volume",           "Volume Up / Down",           "Ctrl+Up"},
        {"boss_key",         "Boss Key (Minimize/Hide)",   "Ctrl+Shift+H"}
    };

    QSettings settings("LinStack", "LinStack");

    for (int i = 0; i < 8; ++i) {
        auto *itAction = new QTableWidgetItem(entries[i].action);
        itAction->setFlags(itAction->flags() & ~Qt::ItemIsEditable);
        m_tableShortcuts->setItem(i, 0, itAction);

        QString currentSeq = settings.value("shortcuts/" + entries[i].keyId, entries[i].defaultHotkey).toString();
        auto *captureBtn = new KeyCaptureButton(entries[i].keyId, currentSeq, m_tableShortcuts);

        auto *cellWidget = new QWidget(m_tableShortcuts);
        auto *cellLayout = new QHBoxLayout(cellWidget);
        cellLayout->setContentsMargins(6, 3, 6, 3);
        cellLayout->addWidget(captureBtn);
        m_tableShortcuts->setCellWidget(i, 1, cellWidget);
    }

    layout->addWidget(m_tableShortcuts);
    return tab;
}

// ----------------------------------------------------------------------------
// 8. Shared Storage
// ----------------------------------------------------------------------------
QWidget *SettingsDialog::createSharedStorageTab()
{
    auto *tab = new QWidget(this);
    auto *layout = new QVBoxLayout(tab);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(14);

    auto *group = new QGroupBox("Linux <-> Android Shared Folder", tab);
    group->setStyleSheet("QGroupBox { color: #10B981; font-weight: 700; border: 1px solid #1F2937; border-radius: 6px; margin-top: 6px; padding-top: 14px; }");
    auto *gLayout = new QVBoxLayout(group);
    gLayout->setSpacing(10);

    QSettings settings("LinStack", "LinStack");
    bool enabled = settings.value("storage/shared_enabled", false).toBool();
    m_checkSharedEnabled = new QCheckBox("Enable Shared Folder between Linux and Android", group);
    m_checkSharedEnabled->setChecked(enabled);
    m_checkSharedEnabled->setStyleSheet("QCheckBox { color: #F9FAFB; font-weight: 700; font-size: 12px; }");
    gLayout->addWidget(m_checkSharedEnabled);

    auto *desc = new QLabel("Shares the selected Linux folder with Android (/sdcard/<FolderName>). Default path is created automatically when enabled.", group);
    desc->setWordWrap(true);
    desc->setStyleSheet("color: #9CA3AF; font-size: 11px;");
    gLayout->addWidget(desc);

    QString defDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (defDir.isEmpty()) defDir = QDir::homePath() + "/Downloads";
    defDir += "/LinStack Shared";
    QString savedPath = settings.value("storage/shared_linux_path", defDir).toString().trimmed();
    if (savedPath.isEmpty()) savedPath = defDir;

    auto *row = new QHBoxLayout();
    m_editSharedPath = new QLineEdit(savedPath, group);
    m_editSharedPath->setReadOnly(true);
    m_editSharedPath->setEnabled(enabled);
    m_editSharedPath->setStyleSheet("QLineEdit { background: #0D121D; border: 1px solid #1F2937; border-radius: 5px; color: #F9FAFB; padding: 6px 10px; }");
    row->addWidget(m_editSharedPath, 1);

    auto *btnBrowse = new QPushButton("Choose Folder...", group);
    btnBrowse->setEnabled(enabled);
    btnBrowse->setStyleSheet("QPushButton { background: #161F30; border: 1px solid #10B981; color: #00FF66; font-weight: 600; padding: 6px 12px; border-radius: 5px; }");
    connect(btnBrowse, &QPushButton::clicked, this, [this]() {
        QString dir = QFileDialog::getExistingDirectory(this, "Select Linux Shared Folder", m_editSharedPath->text());
        if (!dir.isEmpty()) m_editSharedPath->setText(dir);
    });
    row->addWidget(btnBrowse);
    gLayout->addLayout(row);

    connect(m_checkSharedEnabled, &QCheckBox::toggled, this, [this, btnBrowse](bool checked) {
        m_editSharedPath->setEnabled(checked);
        btnBrowse->setEnabled(checked);
    });

    layout->addWidget(group);
    layout->addStretch(1);
    return tab;
}

// ----------------------------------------------------------------------------
// 9. Advanced
// ----------------------------------------------------------------------------
QWidget *SettingsDialog::createAdvancedTab()
{
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollBar:vertical { background: #0D121D; width: 8px; border-radius: 4px; }"
        "QScrollBar::handle:vertical { background: #1F2937; min-height: 24px; border-radius: 4px; }"
        "QScrollBar::handle:vertical:hover { background: #10B981; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }"
    );

    auto *tab = new QWidget(scroll);
    tab->setStyleSheet("background: transparent;");
    auto *layout = new QVBoxLayout(tab);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);

    QSettings s("LinStack", "LinStack");

    // ADB Network Bridge (Unchecked / false by default)
    auto *adbGroup = new QGroupBox("Android Debug Bridge (ADB)", tab);
    adbGroup->setStyleSheet("QGroupBox { color: #10B981; font-weight: 700; border: 1px solid #1F2937; border-radius: 6px; margin-top: 6px; padding-top: 14px; }");
    auto *adbLayout = new QVBoxLayout(adbGroup);
    adbLayout->setSpacing(6);

    m_checkAdbBridge = new QCheckBox("Enable ADB Debugging (127.0.0.1:5555)", adbGroup);
    bool adbDefault = s.value("advanced/adb_bridge_enabled", false).toBool();
    m_checkAdbBridge->setChecked(adbDefault);
    m_checkAdbBridge->setStyleSheet("QCheckBox { color: #F9FAFB; font-weight: 700; font-size: 12px; }");
    adbLayout->addWidget(m_checkAdbBridge);

    auto *adbDesc = new QLabel("Starts the localhost ADB socket daemon to allow adb shell, apk installation, and external developer debugging. Disabled by default for security.", adbGroup);
    adbDesc->setWordWrap(true);
    adbDesc->setStyleSheet("color: #9CA3AF; font-size: 11px;");
    adbLayout->addWidget(adbDesc);

    layout->addWidget(adbGroup);

    // Advanced Container & Rendering Options
    auto *containerGroup = new QGroupBox("Advanced Container && Rendering Pipeline", tab);
    containerGroup->setStyleSheet("QGroupBox { color: #10B981; font-weight: 700; border: 1px solid #1F2937; border-radius: 6px; margin-top: 6px; padding-top: 14px; }");
    auto *containerLayout = new QVBoxLayout(containerGroup);
    containerLayout->setSpacing(8);

    m_checkSwiftShader = new QCheckBox("Force Software Rendering fallback (SwiftShader / llvmpipe)", containerGroup);
    m_checkSwiftShader->setChecked(s.value("advanced/swiftshader", false).toBool());
    containerLayout->addWidget(m_checkSwiftShader);

    m_checkDirectDmaBuf = new QCheckBox("Enable Zero-Copy DMA-BUF Direct Texture Streaming", containerGroup);
    m_checkDirectDmaBuf->setChecked(s.value("advanced/direct_dmabuf", true).toBool());
    containerLayout->addWidget(m_checkDirectDmaBuf);

    m_checkUInputBridge = new QCheckBox("Enable Kernel uinput Virtual Touch Bridge (Secondary / Fallback Input)", containerGroup);
    m_checkUInputBridge->setChecked(s.value("advanced/uinput_bridge_enabled", false).toBool());
    m_checkUInputBridge->setToolTip("Primary input uses native wlroots Wayland seat. Enable this only as a secondary fallback.");
    containerLayout->addWidget(m_checkUInputBridge);

    layout->addWidget(containerGroup);

    // Google Play Certification (Device ID)
    auto *certGroup = new QGroupBox("Google Play Certification (Device ID)", tab);
    certGroup->setStyleSheet("QGroupBox { color: #10B981; font-weight: 700; border: 1px solid #1F2937; border-radius: 6px; margin-top: 6px; padding-top: 14px; }");
    auto *certLayout = new QVBoxLayout(certGroup);
    certLayout->setSpacing(8);

    auto *certDesc = new QLabel("Retrieve your Google Services Framework (GSF) Android ID while the container is running to certify your device at google.com/android/uncertified.", certGroup);
    certDesc->setWordWrap(true);
    certDesc->setStyleSheet("color: #9CA3AF; font-size: 11px;");
    certLayout->addWidget(certDesc);

    auto *certRow = new QHBoxLayout();
    certRow->setSpacing(8);

    m_editDeviceId = new QLineEdit(certGroup);
    m_editDeviceId->setReadOnly(true);
    m_editDeviceId->setPlaceholderText("GSF ID (active session)");
    m_editDeviceId->setStyleSheet("QLineEdit { background: #0D121D; border: 1px solid #1F2937; border-radius: 5px; color: #00FF66; font-family: monospace; font-weight: 700; padding: 6px 10px; }");
    certRow->addWidget(m_editDeviceId, 1);

    m_btnGetDeviceId = new QPushButton("Get Google Device ID", certGroup);
    m_btnGetDeviceId->setCursor(Qt::PointingHandCursor);
    m_btnGetDeviceId->setToolTip("Retrieves the container's Google Services Framework (GSF) ID via LinStack_Scripts (requires active container & GApps) for Play Store device certification.");
    m_btnGetDeviceId->setStyleSheet("QPushButton { background: #161F30; border: 1px solid #10B981; color: #00FF66; font-weight: 600; padding: 6px 12px; border-radius: 5px; } QPushButton:hover { background: rgba(16, 185, 129, 0.2); } QPushButton:disabled { color: #4B5563; border-color: #1F2937; }");
    connect(m_btnGetDeviceId, &QPushButton::clicked, this, [this]() {
        if (!m_service) {
            QMessageBox::warning(this, "Google Device ID", "LinstackService is not connected.");
            return;
        }
        m_btnGetDeviceId->setEnabled(false);
        m_btnGetDeviceId->setText("Fetching...");
        m_editDeviceId->setPlaceholderText("Querying Google Services database via pkexec...");
        m_service->fetchGoogleDeviceId();
    });
    certRow->addWidget(m_btnGetDeviceId);

    m_btnCopyDeviceId = new QPushButton("Copy ID", certGroup);
    m_btnCopyDeviceId->setEnabled(false);
    m_btnCopyDeviceId->setCursor(Qt::PointingHandCursor);
    m_btnCopyDeviceId->setStyleSheet("QPushButton { background: #111827; border: 1px solid #1F2937; color: #9CA3AF; font-weight: 600; padding: 6px 12px; border-radius: 5px; } QPushButton:hover { color: #F9FAFB; border-color: #10B981; } QPushButton:disabled { color: #374151; }");
    connect(m_btnCopyDeviceId, &QPushButton::clicked, this, [this]() {
        if (m_editDeviceId && !m_editDeviceId->text().isEmpty()) {
            QApplication::clipboard()->setText(m_editDeviceId->text());
            m_btnCopyDeviceId->setText("✓ Copied");
            QTimer::singleShot(1500, m_btnCopyDeviceId, [this]() {
                if (m_btnCopyDeviceId) m_btnCopyDeviceId->setText("Copy ID");
            });
        }
    });
    certRow->addWidget(m_btnCopyDeviceId);

    certLayout->addLayout(certRow);
    layout->addWidget(certGroup);

    // Diagnostics & Runtime Logs
    auto *logsGroup = new QGroupBox("Diagnostics && Runtime Logs", tab);
    logsGroup->setStyleSheet("QGroupBox { color: #10B981; font-weight: 700; border: 1px solid #1F2937; border-radius: 6px; margin-top: 6px; padding-top: 14px; }");
    auto *logsLayout = new QVBoxLayout(logsGroup);
    logsLayout->setSpacing(10);

    auto *logsDesc = new QLabel("Inspect diagnostic reports, container initialization events, and Wayland compositor traces.", logsGroup);
    logsDesc->setStyleSheet("color: #9CA3AF; font-size: 11px;");
    logsLayout->addWidget(logsDesc);

    auto *logBtnRow = new QHBoxLayout();
    m_btnOpenLogs = new QPushButton("📄 Show / Open Runtime Logs", logsGroup);
    m_btnOpenLogs->setStyleSheet("QPushButton { background: #161F30; border: 1px solid #10B981; color: #00FF66; font-weight: 600; padding: 6px 14px; border-radius: 5px; } QPushButton:hover { background: rgba(16, 185, 129, 0.2); }");
    connect(m_btnOpenLogs, &QPushButton::clicked, this, [this]() {
        QString logPath = Logger::instance().logFilePath();
        if (QFile::exists(logPath)) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(logPath));
        } else {
            QMessageBox::information(this, "Runtime Logs", QString("Log file not found at:\n%1").arg(logPath));
        }
    });
    logBtnRow->addWidget(m_btnOpenLogs);

    m_btnOpenLogDir = new QPushButton("📁 Open Log Directory", logsGroup);
    m_btnOpenLogDir->setStyleSheet("QPushButton { background: #111827; border: 1px solid #1F2937; color: #9CA3AF; font-weight: 600; padding: 6px 14px; border-radius: 5px; } QPushButton:hover { color: #F9FAFB; border-color: #374151; }");
    connect(m_btnOpenLogDir, &QPushButton::clicked, this, []() {
        QString logPath = Logger::instance().logFilePath();
        QString logDir = QFileInfo(logPath).absolutePath();
        QDesktopServices::openUrl(QUrl::fromLocalFile(logDir));
    });
    logBtnRow->addWidget(m_btnOpenLogDir);
    logBtnRow->addStretch(1);

    logsLayout->addLayout(logBtnRow);
    layout->addWidget(logsGroup);

    layout->addStretch(1);
    scroll->setWidget(tab);
    return scroll;
}

// ----------------------------------------------------------------------------
// Getters
// ----------------------------------------------------------------------------
int SettingsDialog::targetFps() const
{
    return m_sliderFps ? m_sliderFps->value() : 120;
}

bool SettingsDialog::isShowFpsEnabled() const
{
    return m_checkShowFps ? m_checkShowFps->isChecked() : true;
}

int SettingsDialog::fpsOverlayScale() const
{
    return m_sliderFpsScale ? m_sliderFpsScale->value() : 100;
}

int SettingsDialog::fpsUpdateIntervalMs() const
{
    return m_sliderFpsInterval ? m_sliderFpsInterval->value() : 500;
}

QString SettingsDialog::resolution() const
{
    return m_comboResolution ? m_comboResolution->currentText() : QString("1920 x 1080 (FHD - Recommended)");
}

QSize SettingsDialog::baseResolutionSize() const
{
    QSize nativeScr(1920, 1080);
    if (QScreen *scr = QGuiApplication::primaryScreen()) {
        if (scr->size().width() > 0 && scr->size().height() > 0) {
            nativeScr = scr->size();
        }
    }
    if (!m_comboResolution) return nativeScr;

    QString text = m_comboResolution->currentText().trimmed();
    if (text == "Custom" && m_spinCustomWidth && m_spinCustomHeight) {
        return QSize(m_spinCustomWidth->value(), m_spinCustomHeight->value());
    }
    if (text.startsWith("Native (")) {
        QString inner = text.mid(8);
        inner.chop(1);
        QStringList parts = inner.split(" x ", Qt::SkipEmptyParts);
        if (parts.size() >= 2) {
            bool okW = false, okH = false;
            int w = parts[0].trimmed().toInt(&okW);
            int h = parts[1].trimmed().toInt(&okH);
            if (okW && okH && w > 0 && h > 0) return QSize(w, h);
        }
        return nativeScr;
    }

    QStringList parts = text.split(" x ", Qt::SkipEmptyParts);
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

int SettingsDialog::dpi() const
{
    if (!m_comboDpi) return 320;
    if (m_comboDpi->currentText() == "Custom" && m_spinCustomDpi) {
        return m_spinCustomDpi->value();
    }
    int val = m_comboDpi->currentData().toInt();
    return val > 0 ? val : 320;
}

QString SettingsDialog::deviceProfile() const
{
    return m_comboPhoneProfile ? m_comboPhoneProfile->currentText() : QString();
}

QString SettingsDialog::selectedDrmDevice() const
{
    return m_comboGpuDevice ? m_comboGpuDevice->currentData().toString() : QString();
}

bool SettingsDialog::isAdbBridgeEnabled() const
{
    return m_checkAdbBridge ? m_checkAdbBridge->isChecked() : false;
}

bool SettingsDialog::isUInputBridgeEnabled() const
{
    return m_checkUInputBridge ? m_checkUInputBridge->isChecked() : false;
}

bool SettingsDialog::isVsyncEnabled() const
{
    return m_checkVsync ? m_checkVsync->isChecked() : true;
}

bool SettingsDialog::isSharedStorageEnabled() const
{
    return m_checkSharedEnabled ? m_checkSharedEnabled->isChecked() : false;
}

QString SettingsDialog::sharedStoragePath() const
{
    return m_editSharedPath ? m_editSharedPath->text().trimmed() : QString();
}

bool SettingsDialog::isSwiftShaderEnabled() const
{
    return m_checkSwiftShader ? m_checkSwiftShader->isChecked() : false;
}

bool SettingsDialog::confirmExitEnabled() const
{
    return m_checkConfirmExit ? m_checkConfirmExit->isChecked() : true;
}

int SettingsDialog::closeBehavior() const
{
    return m_comboCloseBehavior ? qBound(0, m_comboCloseBehavior->currentIndex(), 2) : 1;
}

int SettingsDialog::scrollSwipeSensitivity() const
{
    return m_sliderScrollSens ? m_sliderScrollSens->value() : 100;
}

void SettingsDialog::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    p.setBrush(Theme::ColorBgPanel);
    p.setPen(QPen(Theme::ColorBorder, 1.5));
    p.drawRoundedRect(rect().adjusted(1, 1, -1, -1), 8, 8);

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(Theme::ColorEmerald, 1.0));
    p.drawRoundedRect(rect().adjusted(2, 2, -2, -2), 7, 7);
}

void SettingsDialog::refreshDpiFromAndroid()
{
    auto *proc = new QProcess(this);
    PathResolver::configureProcess(proc, QStringList() << "prop" << "get" << "persist.linstack.lcd_density");
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, proc](int code, QProcess::ExitStatus) {
        QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        proc->deleteLater();
        bool ok = false;
        int androidDpi = out.toInt(&ok);
        if (code == 0 && ok && androidDpi >= 120 && androidDpi <= 640 && m_comboDpi) {
            QSettings s("LinStack", "LinStack");
            s.setValue("display/dpi", androidDpi);
            int idx = m_comboDpi->findData(androidDpi);
            if (idx >= 0) {
                s.setValue("display/dpi_is_custom", false);
                m_comboDpi->setCurrentIndex(idx);
            } else {
                s.setValue("display/dpi_is_custom", true);
                s.setValue("display/custom_dpi", androidDpi);
                m_comboDpi->setCurrentIndex(m_comboDpi->count() - 1);
                if (m_spinCustomDpi) {
                    m_spinCustomDpi->setValue(androidDpi);
                }
            }
        }
    });
    proc->start();
}
