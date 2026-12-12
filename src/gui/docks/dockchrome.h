// SPDX-FileCopyrightText: 2007-2020, 2022, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_DOCKCHROME_H
#define GUI_DOCKCHROME_H

class QColor;
class QWidget;

namespace DockChrome {

inline constexpr auto ThemedDockCheckBoxProperty = "speedcrunchThemedDockCheckBox";

void install();
void setSeparatorColors(QWidget* widget, const QColor& normal, const QColor& active,
                        const QColor& background, int strokeWidth);

} // namespace DockChrome

#endif
