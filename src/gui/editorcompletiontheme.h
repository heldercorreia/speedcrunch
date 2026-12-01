// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef GUI_EDITORCOMPLETIONTHEME_H
#define GUI_EDITORCOMPLETIONTHEME_H

#include <QColor>

struct EditorCompletionTheme {
    QColor backgroundColor;
    QColor foregroundColor;
    QColor scrollbarThumbColor;
    QColor scrollbarThumbForegroundColor;
    QColor selectedRowColor;
    QColor selectedRowForegroundColor;
    QColor outlineColor;
    QColor searchButtonFill;
    QColor searchButtonCross;
    int cornerRadius = 0;
};

#endif
