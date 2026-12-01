// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef GUI_EDITORHISTORY_H
#define GUI_EDITORHISTORY_H

#include <QString>

struct EditorHistoryNavigation {
    QString draft;
    int position = 0;
    int entryCount = 0;
};

#endif
