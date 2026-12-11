/*
 * LinStack - Native Android Gaming Environment for Linux
 * Copyright (C) 2026 Muhammad (modomedoh-a11y) <httpsgithub.com/modomedoh-a11y/LinStack/modomedoh-a11y/LinStack>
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
#define LIN_STACK_DATADIR LIN_STACK_INSTALL_PREFIX "/share/linstack"
#endif

QString PathResolver::resolveResourcesDir()
{
    QString appDir = QCoreApplication::applicationDirPath();
    QStringList candidates = {
        // 1. Candidate resources directories (post-install or local project paths)
        "/opt/linstack/resources",
        appDir + "/resources",
        appDir + "/../resources",
        appDir + "/../../resources",
        appDir + "/../LinStack/resources",
        appDir + "/../../LinStack/resources",
        QDir::currentPath() + "/resources",
        QDir::currentPath() + "/LinStack/resources",
        QDir::currentPath() + "/../resources",
        QDir::homePath() + "/LinStack/LinStack/resources",
        QDir::homePath() + "/LinStack/resources",
        // 2. System Android images directory
        "/var/lib/linstack/images",
        QString(LIN_STACK_DATADIR) + "/resources",
        "/usr/share/linstack/resources",
        "/usr/local/share/linstack/resources"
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
    if (QFileInfo::exists("/opt/linstack/resources") && QFileInfo("/opt/linstack/resources").isDir()) {
        return "/opt/linstack/resources";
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
        "/usr/share/linstack/resources/" + cleanName,
        "/usr/local/share/linstack/resources/" + cleanName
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

QString PathResolver::resolveLinstackExecutable()
{
    QString appDir = QCoreApplication::applicationDirPath();
    QStringList candidatePaths = {
        // 1. Local project / portable builds (LinStack_core/linstack.py or wrapper)
        appDir + "/linstack",
        appDir + "/../linstack",
        appDir + "/LinStack_core/linstack.py",
        appDir + "/../LinStack_core/linstack.py",
        appDir + "/../../LinStack_core/linstack.py",
        appDir + "/../linstack.py",
        QDir::currentPath() + "/linstack",
        QDir::currentPath() + "/LinStack_core/linstack.py",
        QDir::currentPath() + "/../LinStack_core/linstack.py",
        // 2. Standard system installation directories
        "/opt/linstack/LinStack_core/linstack.py",
        "/usr/local/bin/linstack",
        QString(LIN_STACK_INSTALL_PREFIX) + "/bin/linstack",
        "/usr/bin/linstack"
    };

    for (const QString &p : candidatePaths) {
        if (QFileInfo::exists(p)) {
            return QDir::cleanPath(p);
        }
    }

    QString systemExe = QStandardPaths::findExecutable("linstack");
    if (!systemExe.isEmpty()) {
        return systemExe;
    }

    return "linstack";
}

QString PathResolver::resolveCompositorExecutable()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidatePaths = {
        appDir + "/linstack-compositor",
        appDir + "/../bin/linstack-compositor",
        QDir::currentPath() + "/LinStack/build/linstack-compositor",
        QDir::currentPath() + "/linstack-compositor",
        "/opt/linstack/bin/linstack-compositor",
        "/usr/local/bin/linstack-compositor",
        QString(LIN_STACK_INSTALL_PREFIX) + "/bin/linstack-compositor",
        "/usr/bin/linstack-compositor"
    };

    for (const QString &p : candidatePaths) {
        QFileInfo fi(p);
        if (fi.exists() && fi.isExecutable()) {
            return QDir::cleanPath(p);
        }
    }

    const QString inPath = QStandardPaths::findExecutable("linstack-compositor");
    if (!inPath.isEmpty()) {
        return inPath;
    }
    return "linstack-compositor";
}

QString PathResolver::resolveToolsDir()
{
    QString appDir = QCoreApplication::applicationDirPath();
    QStringList candidates = {
        appDir + "/tools",
        appDir + "/../tools",
        appDir + "/LinStack_core/tools",
        appDir + "/../LinStack_core/tools",
        appDir + "/../../LinStack_core/tools",
        QDir::currentPath() + "/tools",
        QDir::currentPath() + "/LinStack_core/tools",
        QString(LIN_STACK_DATADIR) + "/tools",
        "/opt/linstack/LinStack_core/tools",
        "/opt/linstack/tools",
        "/usr/lib/linstack/tools",
        "/usr/share/linstack/tools"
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
        appDir + "/LinStack_core",
        appDir + "/../LinStack_core",
        appDir + "/../../LinStack_core",
        "/opt/linstack/LinStack_core",
        QDir::currentPath() + "/LinStack_core",
        QDir::currentPath() + "/../LinStack_core",
    };
    for (const QString &d : candidates) {
        if (QFileInfo::exists(d + "/Makefile") || QFileInfo::exists(d + "/linstack.py")) {
            return QDir::cleanPath(d);
        }
    }
    return QString();
}

QString PathResolver::resolveLinstackCommand(QStringList &args)
{
    QString exe = resolveLinstackExecutable();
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
    QString prog = resolveLinstackCommand(effectiveArgs);
    proc->setProgram(prog);
    proc->setArguments(effectiveArgs);

    // Setup process environment with PYTHONPATH and dynamic LINSTACK_IMAGES_PATH
    QProcessEnvironment env = proc->processEnvironment();
    if (env.isEmpty()) {
        env = QProcessEnvironment::systemEnvironment();
    }

    QString resDir = resolveResourcesDir();
    if (!resDir.isEmpty()) {
        env.insert("LINSTACK_IMAGES_PATH", resDir);
    }

    QString exe = resolveLinstackExecutable();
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

int PathResolver::executeLinstack(const QStringList &args, int timeoutMs)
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

bool PathResolver::startDetachedLinstack(const QStringList &args)
{
    QProcess proc;
    configureProcess(&proc, args);
    return proc.startDetached();
}

QString PathResolver::userDataDir()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (dir.isEmpty()) {
        dir = QDir::homePath() + "/.local/share/linStack";
    }
    QDir().mkpath(dir);
    return dir;
}

QString PathResolver::userStateDir()
{
    QString stateDir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                           .replace("/share", "/state") + "/linStack";
    if (!QDir().mkpath(stateDir)) {
        stateDir = QDir::homePath() + "/.local/state/linStack";
        QDir().mkpath(stateDir);
    }
    return stateDir;
}
