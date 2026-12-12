// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef GUI_EDITORLAYOUT_H
#define GUI_EDITORLAYOUT_H

#include "gui/theme/uiconfig.h"

namespace EditorLayout {

inline constexpr int kEditorOuterLeft = UiConfig::ModernEditorHorizontalMargin;
inline constexpr int kEditorOuterTop = UiConfig::ModernEditorTopMargin;
inline constexpr int kEditorOuterRight = UiConfig::ModernEditorHorizontalMargin;
inline constexpr int kEditorOuterBottom = UiConfig::ModernEditorBottomMargin;
inline constexpr int kEditorHorizontalPadding = UiConfig::ModernEditorHorizontalPadding;
inline constexpr int kEditorVerticalPadding = UiConfig::ModernEditorVerticalPadding;
inline constexpr int kEditorRadius = UiConfig::ModernEditorCornerRadius;
inline constexpr int kEditorCursorWidth = 2;
inline constexpr int kEditorDocumentMargin = 2;
inline constexpr int kClassicEditorHorizontalPadding = UiConfig::ClassicTextInset - kEditorDocumentMargin;

} // namespace EditorLayout

#endif
