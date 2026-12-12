// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_MACHELPMENU_H
#define GUI_MACHELPMENU_H

class QMenu;
class QString;
class QUrl;

namespace MacHelpMenu {
using OpenPage = void (*)(const QUrl&);
using ShowResults = void (*)(const QString&);

void install(QMenu* menu, OpenPage openPage, ShowResults showResults);
}

#endif // GUI_MACHELPMENU_H
