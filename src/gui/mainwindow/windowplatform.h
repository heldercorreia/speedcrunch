// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_MAINWINDOW_WINDOWPLATFORM_H
#define GUI_MAINWINDOW_WINDOWPLATFORM_H

#include <QGuiApplication>
#include <QLatin1String>

// Whether the app runs on Wayland, where the compositor controls window
// placement, raising and stacking.
inline bool isWaylandPlatform()
{
    return QGuiApplication::platformName() == QLatin1String("wayland");
}

#endif // GUI_MAINWINDOW_WINDOWPLATFORM_H
