/*
 * Tarsia - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y)
 * Licensed under GNU GPL v3.0
 */

#ifndef INITIALIZATIONDIALOG_H
#define INITIALIZATIONDIALOG_H

#include <QDialog>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QProgressBar>
#include <QTextEdit>
#include <QComboBox>
#include <QCheckBox>
#include <QGroupBox>
#include <QStackedWidget>
#include <QProcess>
#include <QPoint>

class InitializationDialog : public QDialog
{
    Q_OBJECT

public:
    explicit InitializationDialog(QWidget *parent = nullptr);
    ~InitializationDialog() override;

    QString systemImageUrl() const;
    QString vendorImageUrl() const;

signals:
    void initializationSucceeded();
    void initializationFailed(const QString &errorMessage);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private slots:
    void handleStartInitialization();
    void handleCancelOrStopDownload();
    void handleInstallTranslation();
    void handleSkipTranslation();
    void handleProcessOutput();
    void handleProcessError();
    void handleProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);

private:
    void setupUi();
    void updateDefaultUrlsForSelection();
    void switchToStep2();
    void appendLog(const QString &text, const QString &color = QString());
    QString resolveScriptsDir() const;

    QLabel         *m_lblStepBadge = nullptr;
    QStackedWidget *m_stepStack = nullptr;

    // Step 1: Android Version, Variant (VANILLA/GAPPS) & Collapsible URLs
    QComboBox    *m_comboAndroidVer = nullptr;
    QComboBox    *m_comboSystemType = nullptr;
    QCheckBox    *m_chkShowUrls = nullptr;
    QGroupBox    *m_groupUrls = nullptr;
    QLineEdit    *m_editSystemUrl = nullptr;
    QLineEdit    *m_editVendorUrl = nullptr;
    QPushButton  *m_btnInit = nullptr;
    QPushButton  *m_btnCancel = nullptr;

    // Step 2: ARM Translation Layer
    QComboBox    *m_comboArmLayer = nullptr;
    QLabel       *m_lblArmHint = nullptr;
    QPushButton  *m_btnSkipArm = nullptr;
    QPushButton  *m_btnInstallArm = nullptr;

    // Shared Progress & Console
    QLabel       *m_lblStatus = nullptr;
    QProgressBar *m_progressBar = nullptr;
    QTextEdit    *m_logConsole = nullptr;

    QProcess     *m_process = nullptr;
    QPoint        m_dragPosition;
    bool          m_isRunning = false;
    bool          m_userCancelled = false;
    int           m_currentStep = 1;
    QString       m_recommendedArm = QStringLiteral("libhoudini");
    QString       m_selectedAndroidVer = QStringLiteral("11");
};

#endif // INITIALIZATIONDIALOG_H
