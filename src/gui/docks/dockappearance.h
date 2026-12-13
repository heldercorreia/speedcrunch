// SPDX-FileCopyrightText: 2007-2020, 2022, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_DOCKAPPEARANCE_H
#define GUI_DOCKAPPEARANCE_H

#include <optional>

class PlotsWidget;
class QAbstractButton;
class QEvent;
class QObject;
class QDockWidget;
class QLineEdit;
class QMainWindow;
class QPoint;
class QTabBar;
class QWidget;
class Settings;

namespace ThemeAppearance { struct GeneratedThemeSurfaces; }

namespace DockAppearance {

// True consumes the event, false uses the base filter, and nullopt continues.
std::optional<bool> filterChromeEvent(QObject* o, QEvent* e);

void applyPlotAppearance(PlotsWidget* plots, const ThemeAppearance::GeneratedThemeSurfaces& surfaces);
void applyDockAppearance(QMainWindow* owner, QDockWidget* dock,
                         const ThemeAppearance::GeneratedThemeSurfaces& surfaces,
                         bool forceNativePolish = true);
void applyDockAppearanceWhenOnScreen(QMainWindow* owner, QDockWidget* dock,
                                     const ThemeAppearance::GeneratedThemeSurfaces& surfaces,
                                     bool forceNativePolish, bool deferOffScreen);
void applyPending(QMainWindow* owner, QDockWidget* dock, const Settings* settings);
void applyToTabBar(QMainWindow* owner, QTabBar* tabBar,
                   const ThemeAppearance::GeneratedThemeSurfaces& surfaces, bool useSystemStyle);
void applyDockToolTipAppearance(QDockWidget* dock, const ThemeAppearance::GeneratedThemeSurfaces& surfaces);
void applyDockTitleButtonIcon(QAbstractButton* button, bool hovered);
void applyDockSearchClearButtonIcon(QLineEdit* searchBox,
                                    const ThemeAppearance::GeneratedThemeSurfaces& surfaces, bool focused);
void updateDockSystemTabCursor(QTabBar* tabBar, const QPoint& pos);

} // namespace DockAppearance

#endif
