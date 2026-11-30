// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_MAINWINDOWREGISTRY_H
#define GUI_MAINWINDOWREGISTRY_H

#include <QList>
#include <QPointer>

class MainWindow;

namespace MainWindowRegistry {

QList<QPointer<MainWindow>>& allMainWindows();
QPointer<MainWindow>& lastActiveMainWindow();
MainWindow* activeMainWindowForMenuAction(MainWindow* fallback);

} // namespace MainWindowRegistry

#endif
