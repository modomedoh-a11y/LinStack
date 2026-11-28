/*
 * LinStack - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y) <httpsgithub.com/modomedoh-a11y/LinStack/modomedoh-a11y/LinStack>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "AspectRatioWindow.h"
#include <algorithm>
#include <cmath>

AspectRatioWindow::AspectRatioWindow(int targetWidth, int targetHeight) {
    setTargetResolution(targetWidth, targetHeight);
}

AspectRatioWindow::~AspectRatioWindow() = default;

void AspectRatioWindow::setTargetResolution(int width, int height) {
    m_targetWidth = std::max(1, width);
    m_targetHeight = std::max(1, height);
    m_aspectRatio = static_cast<float>(m_targetWidth) / static_cast<float>(m_targetHeight);
}

ViewportRect AspectRatioWindow::computeViewport(int windowWidth, int windowHeight) const {
    if (windowWidth <= 0 || windowHeight <= 0) {
        return ViewportRect{0, 0, m_targetWidth, m_targetHeight};
    }

    int vpW = 0;
    int vpH = 0;

    // Compare aspect ratio of window against target aspect ratio
    if (windowWidth * m_targetHeight > windowHeight * m_targetWidth) {
        // Window is wider than target ratio -> Pillarbox (vertical bars on sides)
        vpH = windowHeight;
        vpW = static_cast<int>(std::round(vpH * (static_cast<float>(m_targetWidth) / m_targetHeight)));
    } else {
        // Window is taller than target ratio -> Letterbox (horizontal bars top & bottom)
        vpW = windowWidth;
        vpH = static_cast<int>(std::round(vpW * (static_cast<float>(m_targetHeight) / m_targetWidth)));
    }

    int vpX = (windowWidth - vpW) / 2;
    int vpY = (windowHeight - vpH) / 2;

    return ViewportRect{vpX, vpY, vpW, vpH};
}

void AspectRatioWindow::snapSizeToAspectRatio(int &inOutWidth, int &inOutHeight, bool anchorWidth) const {
    if (anchorWidth) {
        inOutHeight = static_cast<int>(std::round(inOutWidth / m_aspectRatio));
    } else {
        inOutWidth = static_cast<int>(std::round(inOutHeight * m_aspectRatio));
    }
}
