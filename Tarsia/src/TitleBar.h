/*
 * Tarsia - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y) <httpsgithub.com/modomedoh-a11y/Tarsia/modomedoh-a11y/Tarsia>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef TITLEBAR_H
#define TITLEBAR_H

#include <QWidget>
#include <QPushButton>
#include <QLabel>
#include <QHBoxLayout>
#include <QPoint>

class TitleBar : public QWidget
{
    Q_OBJECT

public:
    explicit TitleBar(QWidget *parent = nullptr);

    void setMaximizedState(bool maximized);
    void setEngineStatus(const QString &text, bool active = true);
    void setFpsValue(int fps, bool ecoMode = false);
    QWidget *editorSlot() const { return m_editorSlot; }

signals:
    void minimizeRequested();
    void maximizeRequested();
    void closeRequested();
    void helpRequested();
    void windowDragged(const QPoint &globalDelta);
    void maximizeToggled();
    void restartSessionRequested();
    void restartContainerRequested();
    void initializationRequested();


protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void setupUi();
    void updateButtonIcons();

    QLabel *m_logoIconLabel = nullptr;
    QLabel *m_titleLabel = nullptr;
    QLabel *m_versionBadge = nullptr;
    QLabel *m_statusDot = nullptr;
    QLabel *m_statusText = nullptr;
    QLabel *m_fpsBadge = nullptr;
    QWidget *m_editorSlot = nullptr;

    QPushButton *m_helpBtn = nullptr;
    QPushButton *m_minBtn = nullptr;
    QPushButton *m_maxBtn = nullptr;
    QPushButton *m_closeBtn = nullptr;

    bool m_isMaximized = false;
    bool m_isDragging = false;
    QPoint m_dragStartPos;
};

#endif // TITLEBAR_H
