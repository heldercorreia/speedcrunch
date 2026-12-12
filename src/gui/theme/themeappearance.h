// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_THEMEAPPEARANCE_H
#define GUI_THEMEAPPEARANCE_H

#include "gui/theme/oklchutils.h"

#include <QVector>

class ColorScheme;
class Editor;
class QPalette;
class Settings;
class QWidget;

namespace ToolTipStyleUtils { struct PopupTheme; struct TreePopupTheme; }

namespace ThemeAppearance {

struct ThemeSurfaceColors
{
    QColor background;
    QColor foreground;
};

struct ThemeScrollBarColors
{
    QColor track;
    QColor thumb;
    QColor hoverThumb;
    QColor pressedThumb;
};

struct GeneratedThemeSurfaces
{
    QColor base;
    ThemeSurfaceColors primary;
    ThemePolarity polarity;
    QVector<QColor> backgrounds;
    QVector<QColor> foregrounds;
    // 100: outer window chrome, including tab-row empty space and dock padding.
    ThemeSurfaceColors window;
    // 200: result display and active session surface. This is the background
    // role from the selected SpeedCrunch theme.
    ThemeSurfaceColors result;
    // 300: expression editor, dock list/table content, bitfield bit cells,
    // hovered dock header buttons, and normal keypad buttons. The editor no
    // longer has an independent theme role; it is derived from the
    // result-display background by moving one OKLCH shade step away from the
    // base surface.
    ThemeSurfaceColors editorAndLists;
    // 400: dock title bars, dock/list/table headers, combo popup fill,
    // list/table hovered items, active dock tabs, selected session tabs,
    // popup/input borders, normal bitfield buttons, hovered keypad buttons,
    // and hovered bitfield bit cells.
    ThemeSurfaceColors headersAndBorders;
    // 500: input controls, search boxes, combo boxes, hovered session tabs,
    // hovered bitfield buttons, and pressed keypad buttons.
    ThemeSurfaceColors inputs;
    // 600: inactive tabs, session tab close-button hover fills, and pressed
    // bitfield buttons.
    ThemeSurfaceColors hoverAndInactiveTabs;
};

ColorScheme activeColorScheme(const Settings* settings);
QString colorSchemeDisplayName(const QString& schemeName, const ColorScheme& scheme);
QString colorSchemeDisplayName(const QString& schemeName);
GeneratedThemeSurfaces generatedSurfaceColorsForScheme(const ColorScheme& scheme);
GeneratedThemeSurfaces generatedSurfaceColors(const Settings* settings);
QPalette paletteForThemeSurface(const QPalette& inherited, const ThemeSurfaceColors& surface);
ThemeSurfaceColors themeSurfaceForShadeIndex(const GeneratedThemeSurfaces& surfaces, int shadeIndex);
ThemeScrollBarColors scrollBarColorsForSurfaceIndex(const GeneratedThemeSurfaces& surfaces, int surfaceIndex);

QString scrollBarStyleSheet(const ThemeScrollBarColors& colors);
ToolTipStyleUtils::PopupTheme popupToolTipTheme(const GeneratedThemeSurfaces& surfaces);
ToolTipStyleUtils::PopupTheme resultToolTipTheme(const GeneratedThemeSurfaces& surfaces);

void applyEditorCompletionAppearance(Editor* editor, const GeneratedThemeSurfaces& surfaces);
ToolTipStyleUtils::TreePopupTheme completionPopupTheme(const GeneratedThemeSurfaces& surfaces,
                                                      bool useSystemStyle);
void applyThemeBackgroundRoleToWidget(QWidget* widget, const QColor& background);
bool setStyleSheetIfChanged(QWidget* widget, const QString& styleSheet);

} // namespace ThemeAppearance

#endif
