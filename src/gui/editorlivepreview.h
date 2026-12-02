// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef GUI_EDITORLIVEPREVIEW_H
#define GUI_EDITORLIVEPREVIEW_H

#include <QString>

struct EditorLivePreview {
    bool enabled = true;
    bool mouseSelectionInProgress = false;
    bool dismissed = false;
    // Keep the expression without its comment.
    QString timedOutExpression;
    QString hoveredUnitAmbiguity;
};

#endif
