// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 John Wiley (K5GDE)
#pragma once

// include/app/PiPaths.h
//
// Single source of truth for where PiDroid keeps user files.
//
// Normal run (PIDROID_HOME unset):
//   settings   ~/.config/pidroid.ini
//   cache      ~/.config/pidroid/YSFHosts.txt
//   log, QSO   ~/.local/share/pidroid/
//
// Dev run (PIDROID_HOME=/some/folder, normally the version folder itself):
//   settings   /some/folder/config/pidroid.ini
//   cache      /some/folder/config/pidroid/YSFHosts.txt
//   log, QSO   /some/folder/logs/   (pidroid.log, pidroid.log.1, qso.adi)
// so a test run never touches your normal settings, logs or QSO log.
//
// Dev build (version string contains "-dev") run from a source tree, e.g.
// <tree>/build/pidroid with <tree>/src/main.cpp beside it: PIDROID_HOME is
// not needed, the tree itself is the home (<tree>/config, <tree>/logs), so a
// dev build never touches your normal settings or logs. Release builds never
// do this.

#include "app/Version.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QString>

namespace PiDroid {
namespace PiPaths {

// -dev builds only: the folder above the program's folder, if it holds
// src/main.cpp (i.e. the program was built in and run from its source tree).
// Empty for release builds, test programs and anything installed elsewhere.
inline QString devTreeRoot()
{
    static const QString root = []() -> QString {
        if (!QString(QLatin1String(PIDROID_VERSION)).contains(QLatin1String("-dev")))
            return QString();
        const QFileInfo exe(QFile::symLinkTarget(QStringLiteral("/proc/self/exe")));
        if (!exe.exists())
            return QString();
        QDir d = exe.absoluteDir();
        if (!d.cdUp())
            return QString();
        return QFileInfo(d.filePath(QStringLiteral("src/main.cpp"))).isFile()
                   ? QDir::cleanPath(d.absolutePath()) : QString();
    }();
    return root;
}

inline QString homeOverride()
{
    const QByteArray v = qgetenv("PIDROID_HOME");
    if (!v.isEmpty())
        return QDir::cleanPath(QString::fromLocal8Bit(v));
    return devTreeRoot();
}

// Folder holding pidroid.ini (and the pidroid/ cache subfolder).
inline QString configRoot()
{
    const QString ov = homeOverride();
    return ov.isEmpty() ? QDir::homePath() + QStringLiteral("/.config")
                        : ov + QStringLiteral("/config");
}

inline QString iniFile()
{
    return configRoot() + QStringLiteral("/pidroid.ini");
}

// Base of the normal-run data folder (see logDir() for the log folder).
inline QString dataRoot()
{
    const QString ov = homeOverride();
    return ov.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        : ov + QStringLiteral("/data");
}

// Folder holding pidroid.log, pidroid.log.1 and qso.adi.
inline QString logDir()
{
    const QString ov = homeOverride();
    return ov.isEmpty() ? dataRoot() + QStringLiteral("/pidroid")
                        : ov + QStringLiteral("/logs");
}

} // namespace PiPaths
} // namespace PiDroid
