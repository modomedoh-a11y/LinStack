/*
 * Tarsia - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y) <httpsgithub.com/modomedoh-a11y/Tarsia/modomedoh-a11y/Tarsia>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "PathResolver.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QProcessEnvironment>

#ifndef LIN_STACK_INSTALL_PREFIX
#define LIN_STACK_INSTALL_PREFIX "/usr"
#endif

#ifndef LIN_STACK_DATADIR
#define LIN_STACK_DATADIR LIN_STACK_INSTALL_PREFIX "/share/tarsia"
#endif

QString PathResolver::resolveResourcesDir()
{
    QString appDir = QCoreApplication::applicationDirPath();
    QStringList candidates = {
        // 1. Candidate resources directories (post-install or local project paths)
        "/opt/tarsia/resources",
        appDir + "/resources",
        appDir + "/../resources",
        appDir + "/../../resources",
        appDir + "/../Tarsia/resources",
        appDir + "/../../Tarsia/resources",
        QDir::currentPath() + "/resources",
        QDir::currentPath() + "/Tarsia/resources",
        QDir::currentPath() + "/../resources",
        QDir::homePath() + "/Tarsia/Tarsia/resources",
        QDir::homePath() + "/Tarsia/resources",
        // 2. System Android images directory
        "/var/lib/tarsia/images",
        QString(LIN_STACK_DATADIR) + "/resources",
        "/usr/share/tarsia/resources",
        "/usr/local/share/tarsia/resources"
    };

    // Prioritize any directory containing valid non-empty system.img and vendor.img
    for (const QString &dir : candidates) {
        QFileInfo sysFi(dir + "/system.img");
        QFileInfo vndFi(dir + "/vendor.img");
        if (sysFi.exists() && sysFi.size() > 0 && vndFi.exists() && vndFi.size() > 0) {
            return QDir::cleanPath(dir);
        }
    }

    // Fallback to default install resources directory if images are not found yet
    if (QFileInfo::exists("/opt/tarsia/resources") && QFileInfo("/opt/tarsia/resources").isDir()) {
        return "/opt/tarsia/resources";
    }
    for (const QString &dir : candidates) {
        if (QFileInfo::exists(dir) && QFileInfo(dir).isDir()) {
            return QDir::cleanPath(dir);
        }
    }
    return QDir::cleanPath(appDir + "/resources");
}

QString PathResolver::resolveResource(const QString &fileName)
{
    if (QFileInfo::exists(fileName) && QFileInfo(fileName).isAbsolute()) {
        return QDir::cleanPath(fileName);
    }

    QString cleanName = fileName;
    if (cleanName.startsWith("resources/")) {
        cleanName = cleanName.mid(10);
    }

    QString dir = resolveResourcesDir();
    QString fullPath = dir + "/" + cleanName;
    if (QFileInfo::exists(fullPath)) {
        return QDir::cleanPath(fullPath);
    }

    // Also check direct candidates relative to app and cwd
    QString appDir = QCoreApplication::applicationDirPath();
    QStringList directCandidates = {
        appDir + "/" + fileName,
        appDir + "/../" + fileName,
        appDir + "/resources/" + cleanName,
        appDir + "/../resources/" + cleanName,
        QDir::currentPath() + "/" + fileName,
        QDir::currentPath() + "/resources/" + cleanName,
        QString(LIN_STACK_DATADIR) + "/resources/" + cleanName,
        "/usr/share/tarsia/resources/" + cleanName,
        "/usr/local/share/tarsia/resources/" + cleanName
    };

    for (const QString &path : directCandidates) {
        if (QFileInfo::exists(path)) {
            return QDir::cleanPath(path);
        }
    }

    return fullPath;
}

QString PathResolver::resolvePython3()
{
    QString py = QStandardPaths::findExecutable("python3");
    if (!py.isEmpty()) {
        return py;
    }
    return "python3";
}

QString PathResolver::resolvetarsiaExecutable()
{
    QString appDir = QCoreApplication::applicationDirPath();
    QStringList candidatePaths = {
        // 1. Local project / portable builds (Tarsia_core/tarsia.py or wrapper)
        appDir + "/tarsia",
        appDir + "/../tarsia",
        appDir + "/Tarsia_core/tarsia.py",
        appDir + "/../Tarsia_core/tarsia.py",
        appDir + "/../../Tarsia_core/tarsia.py",
        appDir + "/../tarsia.py",
        QDir::currentPath() + "/tarsia",
        QDir::currentPath() + "/Tarsia_core/tarsia.py",
        QDir::currentPath() + "/../Tarsia_core/tarsia.py",
        // 2. Standard system installation directories
        "/opt/tarsia/Tarsia_core/tarsia.py",
        "/usr/local/bin/tarsia",
        QString(LIN_STACK_INSTALL_PREFIX) + "/bin/tarsia",
        "/usr/bin/tarsia"
    };

    for (const QString &p : candidatePaths) {
        if (QFileInfo::exists(p)) {
            return QDir::cleanPath(p);
        }
    }

    QString systemExe = QStandardPaths::findExecutable("tarsia");
    if (!systemExe.isEmpty()) {
        return systemExe;
    }

    return "tarsia";
}

QString PathResolver::resolveCompositorExecutable()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidatePaths = {
        appDir + "/tarsia-compositor",
        appDir + "/../bin/tarsia-compositor",
        QDir::currentPath() + "/Tarsia/build/tarsia-compositor",
        QDir::currentPath() + "/tarsia-compositor",
        "/opt/tarsia/bin/tarsia-compositor",
        "/usr/local/bin/tarsia-compositor",
        QString(LIN_STACK_INSTALL_PREFIX) + "/bin/tarsia-compositor",
        "/usr/bin/tarsia-compositor"
    };

    for (const QString &p : candidatePaths) {
        QFileInfo fi(p);
        if (fi.exists() && fi.isExecutable()) {
            return QDir::cleanPath(p);
        }
    }

    const QString inPath = QStandardPaths::findExecutable("tarsia-compositor");
    if (!inPath.isEmpty()) {
        return inPath;
    }
    return "tarsia-compositor";
}

QString PathResolver::resolveToolsDir()
{
    QString appDir = QCoreApplication::applicationDirPath();
    QStringList candidates = {
        appDir + "/tools",
        appDir + "/../tools",
        appDir + "/Tarsia_core/tools",
        appDir + "/../Tarsia_core/tools",
        appDir + "/../../Tarsia_core/tools",
        QDir::currentPath() + "/tools",
        QDir::currentPath() + "/Tarsia_core/tools",
        QString(LIN_STACK_DATADIR) + "/tools",
        "/opt/tarsia/Tarsia_core/tools",
        "/opt/tarsia/tools",
        "/usr/lib/tarsia/tools",
        "/usr/share/tarsia/tools"
    };

    for (const QString &d : candidates) {
        if (QFileInfo::exists(d) && QFileInfo(d).isDir()) {
            return QDir::cleanPath(d);
        }
    }
    return QString();
}

QString PathResolver::resolveCoreDir()
{
    QString appDir = QCoreApplication::applicationDirPath();
    QStringList candidates = {
        appDir + "/Tarsia_core",
        appDir + "/../Tarsia_core",
        appDir + "/../../Tarsia_core",
        "/opt/tarsia/Tarsia_core",
        QDir::currentPath() + "/Tarsia_core",
        QDir::currentPath() + "/../Tarsia_core",
    };
    for (const QString &d : candidates) {
        if (QFileInfo::exists(d + "/Makefile") || QFileInfo::exists(d + "/tarsia.py")) {
            return QDir::cleanPath(d);
        }
    }
    return QString();
}

QString PathResolver::resolvetarsiaCommand(QStringList &args)
{
    QString exe = resolvetarsiaExecutable();
    if (exe.endsWith(".py")) {
        args.prepend(exe);
        return resolvePython3();
    }
    return exe;
}

void PathResolver::configureProcess(QProcess *proc, const QStringList &args)
{
    if (!proc) return;

    QStringList effectiveArgs = args;
    QString prog = resolvetarsiaCommand(effectiveArgs);
    proc->setProgram(prog);
    proc->setArguments(effectiveArgs);

    // Setup process environment with PYTHONPATH and dynamic TARSIA_IMAGES_PATH
    QProcessEnvironment env = proc->processEnvironment();
    if (env.isEmpty()) {
        env = QProcessEnvironment::systemEnvironment();
    }

    QString resDir = resolveResourcesDir();
    if (!resDir.isEmpty()) {
        env.insert("TARSIA_IMAGES_PATH", resDir);
    }

    QString exe = resolvetarsiaExecutable();
    QString toolsParent;
    if (exe.endsWith(".py")) {
        toolsParent = QFileInfo(exe).absolutePath();
        proc->setWorkingDirectory(toolsParent);
    } else {
        QString toolsDir = resolveToolsDir();
        if (!toolsDir.isEmpty()) {
            toolsParent = QFileInfo(toolsDir).absolutePath();
        }
    }

    if (!toolsParent.isEmpty()) {
        QString cur = env.value("PYTHONPATH");
        if (!cur.isEmpty()) {
            env.insert("PYTHONPATH", toolsParent + ":" + cur);
        } else {
            env.insert("PYTHONPATH", toolsParent);
        }
    }
    proc->setProcessEnvironment(env);
}

int PathResolver::executetarsia(const QStringList &args, int timeoutMs)
{
    QProcess proc;
    configureProcess(&proc, args);
    proc.start();
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        proc.waitForFinished(200);
        return -1;
    }
    return proc.exitCode();
}

bool PathResolver::startDetachedtarsia(const QStringList &args)
{
    QProcess proc;
    configureProcess(&proc, args);
    return proc.startDetached();
}

QString PathResolver::userDataDir()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (dir.isEmpty()) {
        dir = QDir::homePath() + "/.local/share/tarsia";
    }
    QDir().mkpath(dir);
    return dir;
}

QString PathResolver::userStateDir()
{
    QString stateDir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                           .replace("/share", "/state") + "/tarsia";
    if (!QDir().mkpath(stateDir)) {
        stateDir = QDir::homePath() + "/.local/state/tarsia";
        QDir().mkpath(stateDir);
    }
    return stateDir;
}
