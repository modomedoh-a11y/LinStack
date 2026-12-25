/*
 * Tarsia - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y)
 * Licensed under GNU GPL v3.0
 */

#include "InitializationDialog.h"
#include "Theme.h"
#include "PathResolver.h"
#include "Logger.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QPainter>
#include <QMouseEvent>
#include <QFileInfo>
#include <QFile>
#include <QDir>
#include <QRegularExpression>
#include <QTimer>
#include <QStandardPaths>
#include <QScrollBar>
#include <QMessageBox>
#include <QCoreApplication>

static const QString A11_SYS_VANILLA =
    "https://sourceforge.net/projects/waydroid/files/images/system/lineage/waydroid_x86_64/lineage-18.1-20250628-VANILLA-waydroid_x86_64-system.zip/download";
static const QString A11_SYS_GAPPS =
    QString(A11_SYS_VANILLA).replace("VANILLA", "GAPPS");
static const QString A11_VENDOR =
    "https://sourceforge.net/projects/waydroid/files/images/vendor/waydroid_x86_64/lineage-18.1-20250628-MAINLINE-waydroid_x86_64-vendor.zip/download";

static const QString A13_OTA_SYSTEM = "https://ota.waydro.id/system";
static const QString A13_OTA_VENDOR = "https://ota.waydro.id/vendor";


InitializationDialog::InitializationDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, false);
    setStyleSheet(Theme::cyberEmeraldStyleSheet());

    QFile cpuFile("/proc/cpuinfo");
    if (cpuFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QByteArray cpuInfo = cpuFile.readAll();
        if (cpuInfo.contains("AuthenticAMD") && !cpuInfo.contains("GenuineIntel")) {
            m_recommendedArm = QStringLiteral("libndk");
        }
    }

    resize(780, 570);
    setupUi();
}

InitializationDialog::~InitializationDialog()
{
    if (m_process) {
        m_process->disconnect(this);
        if (m_process->state() != QProcess::NotRunning) {
            m_process->kill();
        }
    }
}

QString InitializationDialog::systemImageUrl() const
{
    return m_editSystemUrl ? m_editSystemUrl->text().trimmed() : A11_SYS_VANILLA;
}

QString InitializationDialog::vendorImageUrl() const
{
    return m_editVendorUrl ? m_editVendorUrl->text().trimmed() : A11_VENDOR;
}

void InitializationDialog::updateDefaultUrlsForSelection()
{
    if (!m_comboAndroidVer || !m_comboSystemType || !m_editSystemUrl || !m_editVendorUrl) return;
    const QString ver = m_comboAndroidVer->currentData().toString();
    const QString type = m_comboSystemType->currentData().toString();

    if (ver == "13") {
        m_editSystemUrl->setText(A13_OTA_SYSTEM);
        m_editVendorUrl->setText(A13_OTA_VENDOR);
    } else {
        m_editSystemUrl->setText(type == "GAPPS" ? A11_SYS_GAPPS : A11_SYS_VANILLA);
        m_editVendorUrl->setText(A11_VENDOR);
    }
}

QString InitializationDialog::resolveScriptsDir() const
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + "/Tarsia_Scripts",
        appDir + "/../Tarsia_Scripts",
        appDir + "/../../Tarsia_Scripts",
        QDir::currentPath() + "/Tarsia_Scripts",
        appDir + "/../share/tarsia/Tarsia_Scripts",
        "/usr/share/tarsia/Tarsia_Scripts",
        "/opt/tarsia/Tarsia_Scripts",
        PathResolver::userDataDir() + "/Tarsia_Scripts"
    };
    for (const QString &d : candidates) {
        if (QFileInfo::exists(d + "/main.py")) {
            return QDir::cleanPath(d);
        }
    }
    return "/opt/tarsia/Tarsia_Scripts";
}

void InitializationDialog::setupUi()
{
    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(20, 20, 20, 20);
    rootLayout->setSpacing(12);

    // 1. Header Bar
    auto *headerLayout = new QHBoxLayout();
    headerLayout->setContentsMargins(0, 0, 0, 4);

    auto *lblTitle = new QLabel("Tarsia Setup Wizard", this);
    QFont titleFont = lblTitle->font();
    titleFont.setPointSize(14);
    titleFont.setBold(true);
    lblTitle->setFont(titleFont);
    lblTitle->setStyleSheet("color: #00FF66; font-weight: bold;");
    headerLayout->addWidget(lblTitle);

    m_lblStepBadge = new QLabel("Step 1 of 2: Android System Setup", this);
    m_lblStepBadge->setStyleSheet(
        "background-color: rgba(16, 185, 129, 0.16); color: #34D399; "
        "border: 1px solid #10B981; border-radius: 5px; padding: 3px 10px; "
        "font-size: 11px; font-weight: 700;"
    );
    headerLayout->addWidget(m_lblStepBadge);
    headerLayout->addStretch();

    // Unified close button matching Macro settings close button
    auto *btnClose = new QPushButton(this);
    btnClose->setFixedSize(24, 24);
    btnClose->setIcon(Theme::createIcon(Theme::IconType::WindowClose, QColor("#FFFFFF"), 12));
    btnClose->setIconSize(QSize(12, 12));
    btnClose->setToolTip("Close");
    btnClose->setCursor(Qt::PointingHandCursor);
    btnClose->setStyleSheet(
        "QPushButton { background-color: #DC2626; border: 1px solid #F87171; border-radius: 4px; padding: 0px; }"
        "QPushButton:hover { background-color: #EF4444; border-color: #FFFFFF; }"
    );
    connect(btnClose, &QPushButton::clicked, this, [this]() {
        if (m_isRunning) {
            handleCancelOrStopDownload();
            return;
        }
        if (m_currentStep == 2) {
            handleSkipTranslation();
        } else {
            reject();
        }
    });
    headerLayout->addWidget(btnClose);
    rootLayout->addLayout(headerLayout);

    // 2. Stacked Pages
    m_stepStack = new QStackedWidget(this);

    // --- PAGE 0: Step 1 ---
    auto *page1 = new QWidget(m_stepStack);
    auto *p1Layout = new QVBoxLayout(page1);
    p1Layout->setContentsMargins(0, 0, 0, 0);
    p1Layout->setSpacing(10);

    auto *groupVer = new QGroupBox("Android Image Configuration", page1);
    groupVer->setStyleSheet(
        "QGroupBox { color: #10B981; font-weight: bold; border: 1px solid #1F2937; "
        "border-radius: 6px; margin-top: 6px; padding-top: 12px; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 4px; }"
    );
    auto *verForm = new QFormLayout(groupVer);
    verForm->setContentsMargins(14, 14, 14, 12);
    verForm->setSpacing(10);

    auto *lblVer = new QLabel("Android Version:", groupVer);
    lblVer->setStyleSheet("color: #9CA3AF; font-size: 12px;");
    m_comboAndroidVer = new QComboBox(groupVer);
    m_comboAndroidVer->addItem("Android 11 (LineageOS 18.1 — Best Gaming Compatibility)", "11");
    m_comboAndroidVer->addItem("Android 13 (LineageOS 20.0 — Latest Waydroid OTA)", "13");
    m_comboAndroidVer->setStyleSheet(
        "QComboBox { background-color: #0B0F19; color: #00FF66; border: 1px solid #10B981; "
        "border-radius: 5px; padding: 6px 10px; font-weight: 700; }"
    );
    verForm->addRow(lblVer, m_comboAndroidVer);

    auto *lblType = new QLabel("System Type:", groupVer);
    lblType->setStyleSheet("color: #9CA3AF; font-size: 12px;");
    m_comboSystemType = new QComboBox(groupVer);
    m_comboSystemType->addItem("VANILLA (Minimal Android — No GApps, Lighter & Faster)", "VANILLA");
    m_comboSystemType->addItem("GAPPS (Includes Google Play Services & Play Store)", "GAPPS");
    m_comboSystemType->setStyleSheet(
        "QComboBox { background-color: #0B0F19; color: #F9FAFB; border: 1px solid #374151; "
        "border-radius: 5px; padding: 6px 10px; font-weight: 600; }"
    );
    verForm->addRow(lblType, m_comboSystemType);

    m_chkShowUrls = new QCheckBox("Show / Customize Image URLs (Advanced)", groupVer);
    m_chkShowUrls->setChecked(false);
    m_chkShowUrls->setStyleSheet("QCheckBox { color: #34D399; font-size: 11px; font-weight: 600; }");
    verForm->addRow(QString(), m_chkShowUrls);

    p1Layout->addWidget(groupVer);

    // Hidden by default URL fields
    m_groupUrls = new QGroupBox("System & Vendor URLs (Direct .zip / .img or Waydroid OTA)", page1);
    m_groupUrls->setStyleSheet(
        "QGroupBox { color: #10B981; font-weight: bold; border: 1px solid #1F2937; "
        "border-radius: 6px; margin-top: 4px; padding-top: 12px; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 4px; }"
    );
    auto *urlForm = new QFormLayout(m_groupUrls);
    urlForm->setContentsMargins(14, 12, 14, 12);
    urlForm->setSpacing(8);

    auto *lblSys = new QLabel("System URL:", m_groupUrls);
    lblSys->setStyleSheet("color: #9CA3AF; font-size: 12px;");
    m_editSystemUrl = new QLineEdit(m_groupUrls);
    m_editSystemUrl->setText(A11_SYS_VANILLA);
    m_editSystemUrl->setStyleSheet("QLineEdit { background-color: #0B0F19; color: #F9FAFB; border: 1px solid #1F2937; border-radius: 4px; padding: 6px; } QLineEdit:focus { border-color: #10B981; }");
    urlForm->addRow(lblSys, m_editSystemUrl);

    auto *lblVnd = new QLabel("Vendor URL:", m_groupUrls);
    lblVnd->setStyleSheet("color: #9CA3AF; font-size: 12px;");
    m_editVendorUrl = new QLineEdit(m_groupUrls);
    m_editVendorUrl->setText(A11_VENDOR);
    m_editVendorUrl->setStyleSheet("QLineEdit { background-color: #0B0F19; color: #F9FAFB; border: 1px solid #1F2937; border-radius: 4px; padding: 6px; } QLineEdit:focus { border-color: #10B981; }");
    urlForm->addRow(lblVnd, m_editVendorUrl);
    m_groupUrls->setVisible(false);
    p1Layout->addWidget(m_groupUrls);

    connect(m_chkShowUrls, &QCheckBox::toggled, m_groupUrls, &QGroupBox::setVisible);
    connect(m_comboAndroidVer, &QComboBox::currentIndexChanged, this, [this](int) { updateDefaultUrlsForSelection(); });
    connect(m_comboSystemType, &QComboBox::currentIndexChanged, this, [this](int) { updateDefaultUrlsForSelection(); });

    auto *p1Footer = new QHBoxLayout();
    m_btnCancel = new QPushButton("Cancel", page1);
    m_btnCancel->setFixedWidth(145);
    m_btnCancel->setCursor(Qt::PointingHandCursor);
    m_btnCancel->setStyleSheet("QPushButton { background-color: #1E293B; color: #F9FAFB; border: 1px solid #374151; border-radius: 6px; padding: 8px; font-weight: bold; } QPushButton:hover { background-color: #374151; }");
    connect(m_btnCancel, &QPushButton::clicked, this, &InitializationDialog::handleCancelOrStopDownload);
    p1Footer->addWidget(m_btnCancel);
    p1Footer->addStretch();

    m_btnInit = new QPushButton("Init & Next →", page1);
    m_btnInit->setFixedWidth(160);
    m_btnInit->setCursor(Qt::PointingHandCursor);
    m_btnInit->setStyleSheet("QPushButton { background-color: #10B981; color: #0B0F19; border: none; border-radius: 6px; padding: 8px; font-weight: bold; } QPushButton:hover { background-color: #00FF66; } QPushButton:disabled { background-color: #374151; color: #6B7280; }");
    connect(m_btnInit, &QPushButton::clicked, this, &InitializationDialog::handleStartInitialization);
    p1Footer->addWidget(m_btnInit);
    p1Layout->addLayout(p1Footer);

    m_stepStack->addWidget(page1);

    // --- PAGE 1: Step 2 (ARM Translation Layer) ---
    auto *page2 = new QWidget(m_stepStack);
    auto *p2Layout = new QVBoxLayout(page2);
    p2Layout->setContentsMargins(0, 0, 0, 0);
    p2Layout->setSpacing(10);

    auto *armBanner = new QLabel(
        "<b>ARM Binary Translation Layer (Recommended for Gaming &amp; Apps):</b><br>"
        "Most Android games (Free Fire, PUBG, etc.) are compiled for ARM CPUs. Installing a translation bridge enables them to run smoothly on x86_64 Linux.",
        page2
    );
    armBanner->setWordWrap(true);
    armBanner->setStyleSheet(
        "QLabel { background-color: #161F30; color: #F9FAFB; border-left: 4px solid #00FF66; "
        "border-radius: 4px; padding: 10px 14px; font-size: 12px; line-height: 1.4; }"
    );
    p2Layout->addWidget(armBanner);

    auto *groupArm = new QGroupBox("Select ARM Translation Bridge", page2);
    groupArm->setStyleSheet(
        "QGroupBox { color: #10B981; font-weight: bold; border: 1px solid #1F2937; "
        "border-radius: 6px; margin-top: 8px; padding-top: 12px; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 4px; }"
    );
    auto *armForm = new QVBoxLayout(groupArm);
    armForm->setContentsMargins(14, 14, 14, 14);
    armForm->setSpacing(8);

    m_comboArmLayer = new QComboBox(groupArm);
    m_comboArmLayer->addItem("libhoudini (Intel Houdini Bridge — Best for Intel CPUs)", "libhoudini");
    m_comboArmLayer->addItem("libndk (Google NDK Translation — Best for AMD Ryzen CPUs)", "libndk");
    int defIdx = m_comboArmLayer->findData(m_recommendedArm);
    m_comboArmLayer->setCurrentIndex(defIdx >= 0 ? defIdx : 0);
    m_comboArmLayer->setStyleSheet(
        "QComboBox { background-color: #0B0F19; color: #00FF66; border: 1px solid #10B981; "
        "border-radius: 5px; padding: 7px 10px; font-weight: 700; }"
    );
    armForm->addWidget(m_comboArmLayer);

    m_lblArmHint = new QLabel(groupArm);
    m_lblArmHint->setWordWrap(true);
    m_lblArmHint->setStyleSheet("color: #34D399; font-size: 11px;");
    auto updateArmHint = [this]() {
        const QString sel = m_comboArmLayer->currentData().toString();
        if (m_recommendedArm == "libhoudini" && sel == "libndk") {
            m_lblArmHint->setStyleSheet("color: #F59E0B; font-size: 11px; font-weight: 600;");
            m_lblArmHint->setText("⚠️ Note: Intel CPU detected — libhoudini is generally more stable on Intel hardware.");
        } else {
            m_lblArmHint->setStyleSheet("color: #34D399; font-size: 11px;");
            m_lblArmHint->setText(QString("✔ Auto-selected %1 based on your host CPU architecture.").arg(m_recommendedArm));
        }
    };
    updateArmHint();
    connect(m_comboArmLayer, &QComboBox::currentIndexChanged, this, [updateArmHint](int) { updateArmHint(); });
    armForm->addWidget(m_lblArmHint);

    p2Layout->addWidget(groupArm);

    auto *p2Footer = new QHBoxLayout();
    m_btnSkipArm = new QPushButton("Skip", page2);
    m_btnSkipArm->setFixedWidth(110);
    m_btnSkipArm->setCursor(Qt::PointingHandCursor);
    m_btnSkipArm->setStyleSheet("QPushButton { background-color: #1E293B; color: #F59E0B; border: 1px solid #F59E0B; border-radius: 6px; padding: 8px; font-weight: bold; } QPushButton:hover { background-color: rgba(245, 158, 11, 0.2); }");
    connect(m_btnSkipArm, &QPushButton::clicked, this, &InitializationDialog::handleSkipTranslation);
    p2Footer->addWidget(m_btnSkipArm);
    p2Footer->addStretch();

    m_btnInstallArm = new QPushButton("Install & Finish ✔", page2);
    m_btnInstallArm->setFixedWidth(175);
    m_btnInstallArm->setCursor(Qt::PointingHandCursor);
    m_btnInstallArm->setStyleSheet("QPushButton { background-color: #10B981; color: #0B0F19; border: none; border-radius: 6px; padding: 8px; font-weight: bold; } QPushButton:hover { background-color: #00FF66; } QPushButton:disabled { background-color: #374151; color: #6B7280; }");
    connect(m_btnInstallArm, &QPushButton::clicked, this, &InitializationDialog::handleInstallTranslation);
    p2Footer->addWidget(m_btnInstallArm);
    p2Layout->addLayout(p2Footer);

    m_stepStack->addWidget(page2);
    rootLayout->addWidget(m_stepStack);

    // 3. Shared Progress and Live Log Console
    m_lblStatus = new QLabel("Ready to initialize container.", this);
    m_lblStatus->setStyleSheet("color: #34D399; font-weight: bold; font-size: 12px;");
    rootLayout->addWidget(m_lblStatus);

    m_progressBar = new QProgressBar(this);
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    m_progressBar->setTextVisible(true);
    m_progressBar->setFixedHeight(16);
    m_progressBar->setStyleSheet(
        "QProgressBar { background-color: #0B0F19; border: 1px solid #1F2937; border-radius: 8px; text-align: center; color: #F9FAFB; font-size: 10px; }"
        "QProgressBar::chunk { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #059669, stop:1 #00FF66); border-radius: 7px; }"
    );
    rootLayout->addWidget(m_progressBar);

    m_logConsole = new QTextEdit(this);
    m_logConsole->setReadOnly(true);
    m_logConsole->setStyleSheet(
        "QTextEdit { background-color: #0D121D; color: #10B981; font-family: monospace; font-size: 11px; border: 1px solid #1F2937; border-radius: 6px; padding: 8px; }"
    );
    rootLayout->addWidget(m_logConsole, 1);
}

void InitializationDialog::appendLog(const QString &text, const QString &color)
{
    if (!m_logConsole) return;
    if (!color.isEmpty()) {
        m_logConsole->append(QString("<span style=\"color:%1;\">%2</span>").arg(color, text.toHtmlEscaped()));
    } else {
        m_logConsole->append(text);
    }
    m_logConsole->verticalScrollBar()->setValue(m_logConsole->verticalScrollBar()->maximum());
}

void InitializationDialog::handleStartInitialization()
{
    if (m_isRunning) return;

    m_currentStep = 1;
    m_isRunning = true;
    m_userCancelled = false;
    m_selectedAndroidVer = m_comboAndroidVer->currentData().toString();
    const QString sysType = m_comboSystemType->currentData().toString();

    m_btnInit->setEnabled(false);
    m_btnCancel->setEnabled(true);
    m_btnCancel->setText("Cancel Download");
    m_btnCancel->setStyleSheet("QPushButton { background-color: rgba(239, 68, 68, 0.2); color: #FCA5A5; border: 1px solid #EF4444; border-radius: 6px; padding: 8px; font-weight: bold; } QPushButton:hover { background-color: #EF4444; color: #FFFFFF; }");

    m_comboAndroidVer->setEnabled(false);
    m_comboSystemType->setEnabled(false);
    m_chkShowUrls->setEnabled(false);
    m_editSystemUrl->setEnabled(false);
    m_editVendorUrl->setEnabled(false);
    m_progressBar->setValue(5);

    QString resDir = PathResolver::resolveResourcesDir();
    QDir().mkpath(resDir);

    m_lblStatus->setText(QString("Initializing Android %1 (%2) container...").arg(m_selectedAndroidVer, sysType));
    appendLog(QString("[Step 1] Target: Android %1 (%2) | Resources: %3").arg(m_selectedAndroidVer, sysType, resDir), "#34D399");
    QStringList initArgs = {
        "init",
        "-f",
        "-i", resDir,
        "-s", sysType,
        "-c", systemImageUrl(),
        "-v", vendorImageUrl()
    };

    QString exeProg = PathResolver::resolvetarsiaCommand(initArgs);
    QString runnerProg = "pkexec";
    QStringList runnerArgs;

    if (QStandardPaths::findExecutable("pkexec").isEmpty()) {
        runnerProg = exeProg;
        runnerArgs = initArgs;
    } else {
        runnerArgs << exeProg << initArgs;
    }

    if (m_process) m_process->deleteLater();
    m_process = new QProcess(this);
    PathResolver::configureProcess(m_process, initArgs);

    connect(m_process, &QProcess::readyReadStandardOutput, this, &InitializationDialog::handleProcessOutput);
    connect(m_process, &QProcess::readyReadStandardError, this, &InitializationDialog::handleProcessError);
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &InitializationDialog::handleProcessFinished);

    appendLog(QString("Executing: %1 %2").arg(runnerProg, runnerArgs.join(" ")), "#9CA3AF");
    m_process->start(runnerProg, runnerArgs);
}

void InitializationDialog::handleCancelOrStopDownload()
{
    if (m_isRunning && m_process) {
        m_userCancelled = true;
        m_btnCancel->setEnabled(false);
        m_lblStatus->setText("Cancelling download...");
        appendLog("[Cancelled] Stopping active download and cleaning temporary files...", "#F59E0B");

        m_process->disconnect(this);
        if (m_process->state() != QProcess::NotRunning) {
            m_process->kill();
        }
        QString resDir = PathResolver::resolveResourcesDir();
        QFile::remove(resDir + "/temp_system_download.zip");
        QFile::remove(resDir + "/temp_vendor_download.zip");
        QProcess::startDetached("pkexec", QStringList() << "bash" << "-c"
            << QString("pkill -f 'tarsia.*init'; rm -f '%1'/temp_*_download.zip").arg(resDir));

        m_isRunning = false;
        if (m_progressBar) m_progressBar->setValue(0);
        if (m_lblStatus) m_lblStatus->setText("Download cancelled. Ready to initialize.");

        m_btnInit->setEnabled(true);
        m_comboAndroidVer->setEnabled(true);
        m_comboSystemType->setEnabled(true);
        m_chkShowUrls->setEnabled(true);
        m_editSystemUrl->setEnabled(true);
        m_editVendorUrl->setEnabled(true);

        m_btnCancel->setEnabled(true);
        m_btnCancel->setText("Cancel");
        m_btnCancel->setStyleSheet("QPushButton { background-color: #1E293B; color: #F9FAFB; border: 1px solid #374151; border-radius: 6px; padding: 8px; font-weight: bold; } QPushButton:hover { background-color: #374151; }");
        return;
    }
    reject();
}

void InitializationDialog::switchToStep2()
{
    m_currentStep = 2;
    m_stepStack->setCurrentIndex(1);
    m_lblStepBadge->setText("Step 2 of 2: ARM Translation");
    if (m_progressBar) m_progressBar->setValue(0);
    if (m_lblStatus) m_lblStatus->setText("Step 1 complete! Choose an ARM translation layer or click Skip.");
    appendLog("------------------------------------------------------------", "#1F2937");
    appendLog("[Step 2] Ready to install ARM translation layer (libhoudini / libndk).", "#00FF66");
}

void InitializationDialog::handleInstallTranslation()
{
    if (m_isRunning) return;

    const QString layer = m_comboArmLayer->currentData().toString();
    const QString scriptsDir = resolveScriptsDir();

    if (!QFileInfo::exists(scriptsDir + "/main.py")) {
        QMessageBox::warning(this, "Scripts Missing",
                             QString("Tarsia_Scripts was not found at %1.\nYou can install it later from Settings -> Tarsia Scripts.").arg(scriptsDir));
        emit initializationSucceeded();
        accept();
        return;
    }

    m_isRunning = true;
    m_btnInstallArm->setEnabled(false);
    m_btnSkipArm->setEnabled(false);
    m_comboArmLayer->setEnabled(false);
    if (m_progressBar) m_progressBar->setValue(10);
    if (m_lblStatus) m_lblStatus->setText(QString("Installing %1 translation layer...").arg(layer));
    appendLog(QString("[Step 2] Installing %1 for Android %2...").arg(layer, m_selectedAndroidVer), "#00FF66");

    QString cmd = QString(
        "cd \"%1\" && "
        "if [ ! -f venv/bin/python3 ]; then python3 -m venv venv && ./venv/bin/pip install -r requirements.txt; fi && "
        "./venv/bin/python3 main.py -a %2 install %3"
    ).arg(scriptsDir, m_selectedAndroidVer, layer);

    QString runnerProg = QStandardPaths::findExecutable("pkexec").isEmpty() ? "/bin/bash" : "pkexec";
    QStringList runnerArgs = (runnerProg == "pkexec")
        ? QStringList{"/bin/bash", "-c", cmd}
        : QStringList{"-c", cmd};

    if (m_process) m_process->deleteLater();
    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &InitializationDialog::handleProcessOutput);
    connect(m_process, &QProcess::readyReadStandardError, this, &InitializationDialog::handleProcessError);
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &InitializationDialog::handleProcessFinished);

    m_process->start(runnerProg, runnerArgs);
}

void InitializationDialog::handleSkipTranslation()
{
    if (m_isRunning) return;

    QMessageBox warnBox(this);
    warnBox.setWindowTitle("Skip ARM Translation Layer?");
    warnBox.setIcon(QMessageBox::Warning);
    warnBox.setText("⚠️ Warning: Most Android games and apps require an ARM translation layer (libhoudini or libndk) to run on x86_64 PCs.");
    warnBox.setInformativeText("Without it, ARM-only games (like Free Fire or PUBG) will crash or fail to install.\n\nAre you sure you want to skip this step? (You can install it later from Settings → Tarsia Scripts)");
    warnBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
    warnBox.setDefaultButton(QMessageBox::No);
    warnBox.setStyleSheet(Theme::cyberEmeraldStyleSheet());

    if (warnBox.exec() == QMessageBox::Yes) {
        appendLog("[Step 2] User skipped ARM translation layer installation.", "#F59E0B");
        emit initializationSucceeded();
        accept();
    }
}

void InitializationDialog::handleProcessOutput()
{
    if (!m_process || !m_progressBar || !m_lblStatus) return;
    QString text = QString::fromUtf8(m_process->readAllStandardOutput());

    static QRegularExpression pctRegex("(\\d{1,3}(?:\\.\\d+)?)%");
    QRegularExpressionMatch match = pctRegex.match(text);
    if (match.hasMatch()) {
        double pct = match.captured(1).toDouble();
        if (pct >= 0.0 && pct <= 100.0) {
            m_progressBar->setValue(static_cast<int>(pct));
        }
    }

    if (m_currentStep == 1) {
        if (text.contains("Fetching latest", Qt::CaseInsensitive))
            m_lblStatus->setText("Fetching latest build link from OTA...");
        else if (text.contains("Downloading system image", Qt::CaseInsensitive))
            m_lblStatus->setText("Downloading Android system image archive...");
        else if (text.contains("Downloading vendor image", Qt::CaseInsensitive))
            m_lblStatus->setText("Downloading Android vendor image archive...");
        else if (text.contains("Extracting", Qt::CaseInsensitive)) {
            m_lblStatus->setText("Extracting Android partition images...");
            m_progressBar->setValue(qMax(m_progressBar->value(), 85));
        } else if (text.contains("Configured Tarsia", Qt::CaseInsensitive)) {
            m_lblStatus->setText("Configuring container runtime & binder...");
            m_progressBar->setValue(95);
        }
    } else {
        if (text.contains("Downloading", Qt::CaseInsensitive)) {
            m_lblStatus->setText("Downloading translation layer archive...");
            m_progressBar->setValue(qMax(m_progressBar->value(), 45));
        } else if (text.contains("Extracting", Qt::CaseInsensitive) || text.contains("Copying", Qt::CaseInsensitive)) {
            m_lblStatus->setText("Applying translation libraries to system overlay...");
            m_progressBar->setValue(qMax(m_progressBar->value(), 80));
        }
    }

    for (const QString &line : text.split(QRegularExpression("[\r\n]+"), Qt::SkipEmptyParts)) {
        if (!line.trimmed().isEmpty()) appendLog(line.trimmed());
    }
}

void InitializationDialog::handleProcessError()
{
    if (!m_process || !m_logConsole) return;
    QString text = QString::fromUtf8(m_process->readAllStandardError());
    for (const QString &line : text.split(QRegularExpression("[\r\n]+"), Qt::SkipEmptyParts)) {
        if (!line.trimmed().isEmpty()) appendLog(line.trimmed(), "#EF4444");
    }
}

void InitializationDialog::handleProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    m_isRunning = false;

    if (m_currentStep == 1) {
        m_btnInit->setEnabled(true);
        m_btnCancel->setEnabled(true);
        m_btnCancel->setText("Cancel");
        m_btnCancel->setStyleSheet("QPushButton { background-color: #1E293B; color: #F9FAFB; border: 1px solid #374151; border-radius: 6px; padding: 8px; font-weight: bold; } QPushButton:hover { background-color: #374151; }");
        m_comboAndroidVer->setEnabled(true);
        m_comboSystemType->setEnabled(true);
        m_chkShowUrls->setEnabled(true);
        m_editSystemUrl->setEnabled(true);
        m_editVendorUrl->setEnabled(true);

        if (m_userCancelled) {
            m_userCancelled = false;
            return;
        }

        if (exitStatus == QProcess::NormalExit && exitCode == 0) {
            m_progressBar->setValue(100);
            appendLog("✔ Step 1 completed: Container initialized successfully.", "#00FF66");
            QTimer::singleShot(500, this, &InitializationDialog::switchToStep2);
        } else {
            m_lblStatus->setText("Initialization failed. Check logs.");
            QString err = QString("Step 1 failed with error code %1.").arg(exitCode);
            appendLog(err, "#EF4444");
            emit initializationFailed(err);
        }
    } else {
        m_btnInstallArm->setEnabled(true);
        m_btnSkipArm->setEnabled(true);
        m_comboArmLayer->setEnabled(true);

        if (exitStatus == QProcess::NormalExit && exitCode == 0) {
            m_progressBar->setValue(100);
            m_lblStatus->setText("Setup complete! Launching Tarsia...");
            appendLog("✔ ARM translation layer installed successfully.", "#00FF66");
            emit initializationSucceeded();
            QTimer::singleShot(800, this, &QDialog::accept);
        } else {
            m_lblStatus->setText("Translation installation failed. You can retry or click Skip.");
            appendLog(QString("Step 2 failed with exit code %1.").arg(exitCode), "#EF4444");
        }
    }
}

void InitializationDialog::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragPosition = event->globalPosition().toPoint() - frameGeometry().topLeft();
        event->accept();
    }
}

void InitializationDialog::mouseMoveEvent(QMouseEvent *event)
{
    if (event->buttons() & Qt::LeftButton) {
        move(event->globalPosition().toPoint() - m_dragPosition);
        event->accept();
    }
}

void InitializationDialog::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), Theme::ColorBgPanel);
    QPen borderPen(Theme::ColorBorder);
    borderPen.setWidth(1);
    p.setPen(borderPen);
    p.drawRect(rect().adjusted(0, 0, -1, -1));
    p.setPen(Qt::NoPen);
    p.setBrush(Theme::ColorEmerald);
    p.drawRect(0, 0, width(), 2);
}
