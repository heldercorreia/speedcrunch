// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef GUI_EDITORLIVEPREVIEW_H
#define GUI_EDITORLIVEPREVIEW_H

#include "math/quantity.h"

#include <QString>

#include <optional>

struct EditorLivePreview {
    bool enabled = true;
    bool mouseSelectionInProgress = false;
    bool dismissed = false;
    // Keep the expression without its comment.
    QString timedOutExpression;
    QString hoveredUnitAmbiguity;
    // The last value calculated from the text, kept while the text has errors.
    std::optional<Quantity> quantity;
    // The last result shown for the text, and that text without spaces. An
    // error keeps this result beside it while the text only gets longer.
    QString lastResultMarkup;
    QString lastResultText;

    void clearLastResult()
    {
        lastResultMarkup.clear();
        lastResultText.clear();
    }
};

#endif
