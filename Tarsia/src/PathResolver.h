/*
 * Tarsia - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y) <httpsgithub.com/modomedoh-a11y/Tarsia/modomedoh-a11y/Tarsia>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef PATHRESOLVER_H
#define PATHRESOLVER_H

#include <QString>
#include <QStringList>
#include <QProcess>

class PathResolver
{
public:
    // Resolves a resource file path (e.g., "system.img", "vendor.img", or "resources/system.img").
    // Priority order:
    //   1. Relative to executable / project root (appDirPath, appDirPath/.., etc.)
    //   2. Relative to current working directory
    //   3. Standard system installation directories (/usr/share/tarsia/resources, etc.)
    static QString resolveResource(const QString &fileName);

    // Returns the directory where system.img / vendor.img reside
    static QString resolveResourcesDir();

    // Resolves the tarsia executable or script path:
    // Priority order:
    //   1. Local project/portable script: Tarsia_core/tarsia.py, ../Tarsia_core/tarsia.py, ./tarsia
    //   2. Standard system install: /usr/bin/tarsia, /usr/local/bin/tarsia, PATH
    static QString resolvetarsiaExecutable();

    // Resolves the standalone tarsia-compositor daemon binary path
    static QString resolveCompositorExecutable();

    // Resolves python3 executable
    static QString resolvePython3();

    // Resolves command & arguments for executing tarsia (handles python3 invocation for .py scripts)
    static QString resolvetarsiaCommand(QStringList &args);

    // Configures a QProcess instance to run tarsia with proper executable, args, and PYTHONPATH
    static void configureProcess(QProcess *proc, const QStringList &args);

    // Helper to synchronously execute tarsia
    static int executetarsia(const QStringList &args, int timeoutMs = 1500);

    // Helper to start detached tarsia
    static bool startDetachedtarsia(const QStringList &args);

    // Resolves tools directory
    static QString resolveToolsDir();

    // Resolves core source directory (where Tarsia_core/Makefile lives)
    static QString resolveCoreDir();

    // Standard XDG directories
    static QString userDataDir();
    static QString userStateDir();
};

#endif // PATHRESOLVER_H
