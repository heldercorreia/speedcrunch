// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef SPEEDCRUNCH_OFFSCREENPLATFORM_H
#define SPEEDCRUNCH_OFFSCREENPLATFORM_H

#include <QByteArray>
#include <QDir>
#include <QString>
#include <QtGlobal>

namespace TestPlatform {

// Uses the offscreen platform when the caller chose no platform. Call it
// before the application is created.
inline void useOffscreenByDefault()
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
#if defined(Q_OS_WIN)
    // Windows offscreen uses FreeType, which does not find the system fonts.
    // Without fonts, text does not get its real size. Keep a font directory
    // that the caller set.
    if (qgetenv("QT_QPA_PLATFORM").startsWith("offscreen")
        && qEnvironmentVariableIsEmpty("QT_QPA_FONTDIR")) {
        const QString windowsDirectory = qEnvironmentVariable("SystemRoot");
        if (!windowsDirectory.isEmpty()) {
            const QString fonts = QDir(windowsDirectory).filePath(QStringLiteral("Fonts"));
            if (QDir(fonts).exists())
                qputenv("QT_QPA_FONTDIR", fonts.toUtf8());
        }
    }
#endif
}

} // namespace TestPlatform

#endif
