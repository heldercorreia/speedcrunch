// SPDX-FileCopyrightText: 2007-2020, 2022, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/docks/dockappearance.h"

#include "core/settings/settings.h"
#include "gui/docks/bitfieldwidget.h"
#include "gui/docks/bookdock.h"
#include "gui/docks/constantswidget.h"
#include "gui/docks/dockchrome.h"
#include "gui/docks/dockcomboboxchevron.h"
#include "gui/docks/dockliststyle.h"
#include "gui/docks/manualwidget.h"
#include "gui/theme/lineeditstyleutils.h"
#include "gui/theme/menustyleutils.h"
#include "gui/theme/oklchutils.h"
#include "gui/plots/plotswidget.h"
#include "gui/plots/plottoolbar.h"
#include "gui/theme/startupappearance.h"
#include "gui/theme/themeappearance.h"
#include "gui/theme/themedlineedit.h"
#include "gui/theme/tooltipstyleutils.h"
#include "gui/theme/uiconfig.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMouseEvent>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QProxyStyle>
#include <QPushButton>
#include <QScrollBar>
#include <QStyleOption>
#include <QTabBar>
#include <QTextBrowser>
#include <QToolButton>
#include <QTreeWidget>

#include <algorithm>

namespace DockAppearance {

using ThemeAppearance::GeneratedThemeSurfaces;
using ThemeAppearance::ThemeScrollBarColors;
using ThemeAppearance::ThemeSurfaceColors;
using ThemeAppearance::paletteForThemeSurface;
using ThemeAppearance::popupToolTipTheme;
using ThemeAppearance::scrollBarColorsForSurfaceIndex;
using ThemeAppearance::scrollBarStyleSheet;
using ThemeAppearance::setStyleSheetIfChanged;
using ThemeAppearance::themeSurfaceForShadeIndex;

constexpr char DockAppearancePendingProperty[] = "speedcrunchDockAppearancePending";
constexpr int kDockComboPopupHorizontalPadding = 8;
constexpr int kDockComboPopupVerticalPadding = 6;

static bool samePaletteColors(const QPalette& a, const QPalette& b)
{
    for (int group = 0; group < QPalette::NColorGroups; ++group) {
        for (int role = 0; role < QPalette::NColorRoles; ++role) {
            const QBrush& left = a.brush(QPalette::ColorGroup(group), QPalette::ColorRole(role));
            const QBrush& right = b.brush(QPalette::ColorGroup(group), QPalette::ColorRole(role));
            if (left.style() != Qt::SolidPattern || right.style() != Qt::SolidPattern) {
                if (left != right)
                    return false;
            } else if (left.color().rgba() != right.color().rgba()) {
                return false;
            }
        }
    }
    return true;
}

static void setDockPaletteIfChanged(QWidget* widget, const QPalette& palette)
{
    const QPalette current = widget->palette();
    // Matching colors must also keep the same explicit palette roles.
    if (widget->testAttribute(Qt::WA_SetPalette) && samePaletteColors(current, palette)
        && current.resolveMask() == palette.resolveMask()) {
        StartupDiagnostics::appearanceAssignment(widget, true, false, true);
        return;
    }
    StartupDiagnostics::setAppearancePalette(widget, palette);
}

void applyDockToolTipAppearance(QDockWidget* dock, const GeneratedThemeSurfaces& surfaces)
{
    const ToolTipStyleUtils::PopupTheme theme = popupToolTipTheme(surfaces);
    QWidget* dockContent = dock->widget();
    if (BitFieldWidget* bitField = qobject_cast<BitFieldWidget*>(dockContent))
        bitField->setToolTipThemeColors(theme.background, theme.foreground, theme.outline,
                                        theme.cornerRadius);
    if (ConstantsWidget* constants = qobject_cast<ConstantsWidget*>(dockContent))
        constants->setSummaryPopupThemeColors(theme.background, theme.foreground, theme.outline,
                                              theme.cornerRadius);
    if (BookDock* book = qobject_cast<BookDock*>(dock))
        book->setToolTipTheme(theme);

}

static void saveNativeDockSurface(QWidget* widget);
static void restoreNativeDockSurface(QWidget* widget, bool forceNativePolish = true);

static void applyScrollCornerColorToScrollArea(QAbstractScrollArea* area, const QColor& color)
{
    if (area == nullptr || !color.isValid())
        return;

    QWidget* corner = area->cornerWidget();
    if (corner == nullptr) {
        corner = new QWidget(area);
        area->setCornerWidget(corner);
    }
    saveNativeDockSurface(corner);

    QPalette palette = corner->palette();
    for (const QPalette::ColorGroup group : {QPalette::Active,
                                             QPalette::Inactive,
                                             QPalette::Disabled}) {
        palette.setColor(group, QPalette::Window, color);
        palette.setColor(group, QPalette::Base, color);
        palette.setColor(group, QPalette::Button, color);
    }
    StartupDiagnostics::setAppearancePalette(corner, palette);
    corner->setAutoFillBackground(true);
    corner->setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheetIfChanged(corner, QStringLiteral("QWidget { background-color: %1; border: 0; }")
                              .arg(color.name()));
}

static void applyScrollBarColorsToScrollArea(QAbstractScrollArea* area, const ThemeScrollBarColors& colors)
{
    if (area == nullptr)
        return;

    const QString styleSheet = scrollBarStyleSheet(colors);
    if (QScrollBar* bar = area->verticalScrollBar())
        setStyleSheetIfChanged(bar, styleSheet);
    if (QScrollBar* bar = area->horizontalScrollBar())
        setStyleSheetIfChanged(bar, styleSheet);
    applyScrollCornerColorToScrollArea(area, colors.track);
}

static QIcon dockTitleButtonIcon(bool isCloseButton, const QColor& fill, const QColor& foreground)
{
    const auto pixmapForScale = [isCloseButton, &fill, &foreground](qreal scale) {
        constexpr int logicalSize = 18;
        const int physicalSize = qRound(logicalSize * scale);
        QPixmap pixmap(physicalSize, physicalSize);
        pixmap.setDevicePixelRatio(scale);
        pixmap.fill(Qt::transparent);

        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawEllipse(QRectF(0.5, 0.5, 17.0, 17.0));

        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(foreground, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (isCloseButton) {
            painter.drawLine(QPointF(6.5, 6.5), QPointF(11.5, 11.5));
            painter.drawLine(QPointF(11.5, 6.5), QPointF(6.5, 11.5));
        } else {
            painter.drawRect(QRectF(6.5, 6.5, 5.0, 5.0));
        }
        return pixmap;
    };

    QIcon icon;
    icon.addPixmap(pixmapForScale(1.0));
    icon.addPixmap(pixmapForScale(2.0));
    icon.addPixmap(pixmapForScale(3.0));
    return icon;
}

void applyDockTitleButtonIcon(QAbstractButton* button, bool hovered)
{
    if (button == nullptr)
        return;

    const bool closeButton =
        button->property("speedcrunchDockHeaderCloseButton").toBool();
    const QColor fill =
        button->property(hovered
                             ? "speedcrunchDockHeaderButtonHoverFill"
                             : "speedcrunchDockHeaderButtonFill").value<QColor>();
    const QColor foreground =
        button->property(hovered
                             ? "speedcrunchDockHeaderButtonHoverForeground"
                             : "speedcrunchDockHeaderButtonForeground").value<QColor>();
    button->setIcon(dockTitleButtonIcon(closeButton, fill, foreground));
}

void applyDockSearchClearButtonIcon(QLineEdit* searchBox,
                                    const GeneratedThemeSurfaces& surfaces,
                                    bool focused)
{
    if (searchBox == nullptr)
        return;

    const ThemeSurfaceColors clearButtonSurface = focused
        ? surfaces.primary
        : themeSurfaceForShadeIndex(surfaces, UiConfig::DockTextInputOutlineShade);
    LineEditStyleUtils::applyClearButtonColors(searchBox, clearButtonSurface.background,
                                              clearButtonSurface.foreground);
}

void applyDockSearchClearButtonIcon(QLineEdit* searchBox,
                                    const GeneratedThemeSurfaces& surfaces)
{
    applyDockSearchClearButtonIcon(searchBox, surfaces, searchBox != nullptr && searchBox->hasFocus());
}

static void applySurfaceToLabel(QLabel* label, const ThemeSurfaceColors& surface)
{
    if (label == nullptr)
        return;

    setDockPaletteIfChanged(label, paletteForThemeSurface(label->palette(), surface));
    setStyleSheetIfChanged(label, QStringLiteral(
        "QLabel { background-color: %1; color: %2; }")
                             .arg(surface.background.name(),
                                  surface.foreground.name()));
}

static void applyNoMatchLabelSurface(QAbstractItemView* view, const ThemeSurfaceColors& surface)
{
    if (view == nullptr || view->viewport() == nullptr)
        return;

    for (QLabel* label : view->viewport()->findChildren<QLabel*>(QString(), Qt::FindDirectChildrenOnly)) {
        if (!label->property("dockListNoMatchLabel").toBool())
            continue;
        setDockPaletteIfChanged(label, paletteForThemeSurface(label->palette(), surface));
        setStyleSheetIfChanged(label, QStringLiteral("QLabel { background: transparent; color: %1; }")
                                 .arg(surface.foreground.name()));
    }
}

static bool isStructuralDockBackgroundWidget(QWidget* widget)
{
    if (widget == nullptr || widget->window()->windowType() == Qt::Popup
        || widget->window()->windowType() == Qt::ToolTip)
        return false;
    if (qobject_cast<QAbstractButton*>(widget)
        || qobject_cast<QAbstractScrollArea*>(widget)
        || qobject_cast<QComboBox*>(widget)
        || qobject_cast<QHeaderView*>(widget)
        || qobject_cast<QLabel*>(widget)
        || qobject_cast<QLineEdit*>(widget)
        || qobject_cast<QMenu*>(widget)
        || qobject_cast<QScrollBar*>(widget)
        || qobject_cast<BitFieldWidget*>(widget)
        || dynamic_cast<DockComboBoxChevron*>(widget)) {
        return false;
    }
    if (qobject_cast<QAbstractScrollArea*>(widget->parentWidget()))
        return false;
    return true;
}

static void applySurfaceToStructuralDockWidget(QWidget* widget, const ThemeSurfaceColors& surface)
{
    if (!isStructuralDockBackgroundWidget(widget))
        return;

    setDockPaletteIfChanged(widget, paletteForThemeSurface(widget->palette(), surface));
    widget->setAutoFillBackground(true);
    widget->setAttribute(Qt::WA_StyledBackground, true);
    // Dock containers share their stylesheet with child menus. Limit these
    // colors to the structural surfaces so the menu setting controls popups.
    widget->setProperty("speedcrunchDockSurface", true);
    setStyleSheetIfChanged(widget, QStringLiteral(
        "QWidget[speedcrunchDockSurface=\"true\"] { background-color: %1; color: %2; }")
                              .arg(surface.background.name(),
                                   surface.foreground.name()));
}

static void applySurfaceToContainingRow(QWidget* root, QWidget* item, const ThemeSurfaceColors& surface)
{
    if (root == nullptr || item == nullptr)
        return;

    QList<QWidget*> candidates = root->findChildren<QWidget*>();
    candidates.prepend(root);
    for (QWidget* candidate : candidates) {
        QLayout* layout = candidate->layout();
        if (layout == nullptr || layout->indexOf(item) < 0)
            continue;

        applySurfaceToStructuralDockWidget(candidate, surface);
        for (int index = 0; index < layout->count(); ++index) {
            applySurfaceToLabel(qobject_cast<QLabel*>(layout->itemAt(index)->widget()), surface);
        }
        return;
    }
}

static bool isComboBoxPopupView(const QAbstractItemView* view, const QList<QComboBox*>& comboBoxes)
{
    for (const QComboBox* comboBox : comboBoxes) {
        if (comboBox->view() == view || comboBox->isAncestorOf(view))
            return true;
    }
    return false;
}

void updateDockSystemTabCursor(QTabBar* tabBar, const QPoint& pos)
{
    if (tabBar == nullptr)
        return;

    tabBar->setCursor(tabBar->tabAt(pos) >= 0
                          ? Qt::PointingHandCursor
                          : Qt::ArrowCursor);
}

static void applyDockChromeAppearance(QMainWindow* owner,
                               QDockWidget* dock,
                               const GeneratedThemeSurfaces& surfaces,
                               bool forceNativePolish)
{
    if (dock == nullptr)
        return;

    StartupDiagnostics::AppearanceScope timing("Apply dock chrome appearance", dock);
    StartupDiagnostics::observeAppearanceSettings(timing);

    saveNativeDockSurface(dock);
    QList<QAbstractButton*> titleButtons;
    for (QAbstractButton* button : dock->findChildren<QAbstractButton*>(
             QString(), Qt::FindDirectChildrenOnly)) {
        if (button->objectName() != QLatin1String("qt_dockwidget_closebutton")
            && button->objectName() != QLatin1String("qt_dockwidget_floatbutton"))
            continue;
        saveNativeDockSurface(button);
        if (!button->property("speedcrunchNativeDockHeaderButton").isValid()) {
            const QVariantList state {button->minimumSize(), button->maximumSize(), button->iconSize(),
                                      QVariant::fromValue(button->cursor()), button->hasMouseTracking(),
                                      button->testAttribute(Qt::WA_Hover)};
            button->setProperty("speedcrunchNativeDockHeaderButton", state);
        }
        titleButtons.append(button);
    }
    if (Settings::instance()->dockAppearance == Settings::DockAppearanceSystem) {
        for (QAbstractButton* button : titleButtons) {
            button->setProperty("speedcrunchDockHeaderButton", false);
            if (owner != nullptr)
                button->removeEventFilter(owner);
            restoreNativeDockSurface(button, forceNativePolish);
            const QVariantList state = button->property("speedcrunchNativeDockHeaderButton").toList();
            button->setMinimumSize(state.at(0).toSize());
            button->setMaximumSize(state.at(1).toSize());
            button->setIconSize(state.at(2).toSize());
            button->setCursor(state.at(3).value<QCursor>());
            button->setMouseTracking(state.at(4).toBool());
            button->setAttribute(Qt::WA_Hover, state.at(5).toBool());
        }
        restoreNativeDockSurface(dock, forceNativePolish);
        // Some system styles leave the title background transparent. Fill the
        // dock with its system palette so the main window theme cannot show through.
        dock->setAutoFillBackground(true);
        // Let Qt refresh native title icons and layout for the current dock state.
        QEvent styleChange(QEvent::StyleChange);
        QCoreApplication::sendEvent(dock, &styleChange);
        dock->updateGeometry();
        dock->update();
        return;
    }

    const ThemeSurfaceColors titleButton =
        themeSurfaceForShadeIndex(surfaces, UiConfig::DockHeaderButtonFillShade);
    const ThemeSurfaceColors titleButtonHover =
        themeSurfaceForShadeIndex(surfaces, UiConfig::DockHeaderButtonHoverFillShade);
    setDockPaletteIfChanged(dock, paletteForThemeSurface(dock->palette(), surfaces.headersAndBorders));
    const bool styleChanged = setStyleSheetIfChanged(dock, QStringLiteral(
        "QDockWidget {"
        " color: %2;"
        "}"
        "QDockWidget::title {"
        " background-color: %1; color: %2; padding: 5px 4px;"
        "}"
        "QDockWidget::close-button, QDockWidget::float-button {"
        " background-color: transparent; border: none; padding: 0px;"
        " width: 18px; height: 18px;"
        "}"
        "QAbstractButton#qt_dockwidget_closebutton,"
        "QAbstractButton#qt_dockwidget_floatbutton {"
        " background-color: %3; color: %4;"
        " border: none; border-radius: 9px; padding: 0px;"
        " min-width: 18px; max-width: 18px;"
        " min-height: 18px; max-height: 18px;"
        "}"
        "QAbstractButton#qt_dockwidget_closebutton:hover,"
        "QAbstractButton#qt_dockwidget_floatbutton:hover {"
        " background-color: %5; color: %6;"
        "}")
                            .arg(surfaces.headersAndBorders.background.name(),
                                 surfaces.headersAndBorders.foreground.name(),
                                 titleButton.background.name(),
                                 titleButton.foreground.name(),
                                 titleButtonHover.background.name(),
                                 titleButtonHover.foreground.name()));
    if (styleChanged) {
        dock->style()->unpolish(dock);
        dock->style()->polish(dock);
        dock->setWindowTitle(dock->windowTitle());
        dock->update();
    }
    for (QAbstractButton* button : titleButtons) {
        const bool closeButton = button->objectName() == QLatin1String("qt_dockwidget_closebutton");
        button->setProperty("speedcrunchDockHeaderButton", true);
        button->setProperty("speedcrunchDockHeaderCloseButton", closeButton);
        button->setProperty("speedcrunchDockHeaderButtonFill", titleButton.background);
        button->setProperty("speedcrunchDockHeaderButtonForeground", titleButton.foreground);
        button->setProperty("speedcrunchDockHeaderButtonHoverFill", titleButtonHover.background);
        button->setProperty("speedcrunchDockHeaderButtonHoverForeground",
                            titleButtonHover.foreground);
        if (owner != nullptr)
            button->installEventFilter(owner);
        button->setCursor(Qt::PointingHandCursor);
        button->setMouseTracking(true);
        button->setAttribute(Qt::WA_Hover, true);
        button->setFixedSize(QSize(18, 18));
        button->setIconSize(QSize(18, 18));
        setStyleSheetIfChanged(button, QStringLiteral(
            "QAbstractButton {"
            " background-color: %1; color: %2;"
            " border: none; border-radius: 9px; padding: 0px;"
            " min-width: 18px; max-width: 18px;"
            " min-height: 18px; max-height: 18px;"
            "}"
            "QAbstractButton:hover {"
            " background-color: %3; color: %4;"
            "}").arg(titleButton.background.name(),
                     titleButton.foreground.name(),
                     titleButtonHover.background.name(),
                     titleButtonHover.foreground.name()));
        setDockPaletteIfChanged(button, paletteForThemeSurface(button->palette(), titleButton));
        applyDockTitleButtonIcon(button, button->underMouse());
    }
}

static void saveNativeDockSurface(QWidget* widget)
{
    // Keep frame and background settings before the first theme application.
    if (widget->property("speedcrunchNativeDockSurface").isValid())
        return;
    QVariantList state {widget->styleSheet(), widget->autoFillBackground(),
                        widget->testAttribute(Qt::WA_StyledBackground)};
    if (QFrame* frame = qobject_cast<QFrame*>(widget)) {
        state << int(frame->frameShape()) << int(frame->frameShadow())
              << frame->lineWidth() << frame->midLineWidth();
    }
    widget->setProperty("speedcrunchNativeDockSurface", state);
    if (QAbstractButton* button = qobject_cast<QAbstractButton*>(widget))
        button->setProperty("speedcrunchNativeDockIcon", button->icon());
    if (QLineEdit* edit = qobject_cast<QLineEdit*>(widget)) {
        for (QAction* action : edit->actions())
            action->setProperty("speedcrunchNativeDockIcon", action->icon());
    }
}

static void restoreNativeDockSurface(QWidget* widget, bool forceNativePolish)
{
    const QVariantList state = widget->property("speedcrunchNativeDockSurface").toList();
    if (state.size() < 3)
        return;
    if (widget->property(DockChrome::ThemedDockCheckBoxProperty).isValid())
        widget->setProperty(DockChrome::ThemedDockCheckBoxProperty, QVariant());
    const QString styleSheet = widget->property("dockListNoMatchLabel").toBool()
        ? QStringLiteral("QLabel { background: transparent; }") : state.at(0).toString();
    const bool styleSheetChanged = setStyleSheetIfChanged(widget, styleSheet);
    bool needsPolish = forceNativePolish || styleSheetChanged;
    if (!needsPolish) {
        const QPointer<QStyle> lastPolishedStyle =
            widget->property("speedcrunchNativeDockPolishedStyle").value<QPointer<QStyle>>();
        const QVariant sourcePalette = widget->property("speedcrunchNativeDockSourcePalette");
        const QVariant restoredPalette = widget->property("speedcrunchNativeDockRestoredPalette");
        // Stylesheets can alter native palette roles during polish.
        needsPolish = lastPolishedStyle != widget->style()
            || !sourcePalette.isValid() || !restoredPalette.isValid()
            || sourcePalette.value<QPalette>() != MenuStyle::systemPalette(widget)
            || widget->palette() != restoredPalette.value<QPalette>();
    }
    if (needsPolish) {
        StartupDiagnostics::Scope timing("Restore native dock style");
        widget->style()->unpolish(widget);
        const QPalette nativePalette = MenuStyle::systemPalette(widget);
        StartupDiagnostics::setAppearancePalette(widget, nativePalette);
        widget->style()->polish(widget);
        widget->setProperty("speedcrunchNativeDockSourcePalette", nativePalette);
    } else {
        StartupDiagnostics::appearanceAssignment(widget, true, false, true);
    }
    widget->setAutoFillBackground(state.at(1).toBool());
    widget->setAttribute(Qt::WA_StyledBackground, state.at(2).toBool());
    if (QFrame* frame = qobject_cast<QFrame*>(widget)) {
        if (state.size() == 7) {
            frame->setFrameShape(static_cast<QFrame::Shape>(state.at(3).toInt()));
            frame->setFrameShadow(static_cast<QFrame::Shadow>(state.at(4).toInt()));
            frame->setLineWidth(state.at(5).toInt());
            frame->setMidLineWidth(state.at(6).toInt());
        }
    }
    if (QAbstractButton* button = qobject_cast<QAbstractButton*>(widget))
        button->setIcon(button->property("speedcrunchNativeDockIcon").value<QIcon>());
    for (const char* property : {"dockListHoverBackground", "dockListHoverForeground",
                                 "dockListActiveSelectionBackground", "dockListActiveSelectionForeground",
                                 "dockListInactiveSelectionBackground", "dockListInactiveSelectionForeground"})
        widget->setProperty(property, QVariant());
    if (ThemedLineEdit* edit = dynamic_cast<ThemedLineEdit*>(widget))
        edit->setCursorColor(QColor());
    if (QLineEdit* edit = qobject_cast<QLineEdit*>(widget)) {
        for (QAction* action : edit->actions())
            action->setIcon(action->property("speedcrunchNativeDockIcon").value<QIcon>());
    }
    if (needsPolish) {
        widget->setProperty("speedcrunchNativeDockPolishedStyle",
                            QVariant::fromValue(QPointer<QStyle>(widget->style())));
        widget->setProperty("speedcrunchNativeDockRestoredPalette", widget->palette());
    }
    widget->update();
}

static void alignDockSearchRow(QWidget* content)
{
    QLineEdit* search = content->findChild<QLineEdit*>();
    if (!search || !search->parentWidget()->layout())
        return;

    const auto combos = content->findChildren<QComboBox*>();
    if (combos.isEmpty())
        return;
    int bottomInset = 0;
    for (QComboBox* combo : combos) {
        QStyleOptionComboBox option;
        option.initFrom(combo);
        option.rect = QRect(QPoint(), combo->sizeHint());
        const QRect itemRect = combo->style()->subElementRect(QStyle::SE_ComboBoxLayoutItem, &option, combo);
        if (!itemRect.isEmpty())
            bottomInset = qMax(bottomInset, option.rect.bottom() - itemRect.bottom());
    }
    // Native dropdowns reserve space below their painted bounds in the row above.
    QLayout* layout = search->parentWidget()->layout();
    QMargins margins = layout->contentsMargins();
    margins.setTop(qMax(0, UiConfig::DockSearchRowVerticalPadding - bottomInset));
    layout->setContentsMargins(margins);
}

static void applyPlotGroupAppearance(QGroupBox* group, const ThemeSurfaceColors& surface,
                                     const QColor& outline)
{
    setDockPaletteIfChanged(group, paletteForThemeSurface(group->palette(), surface));
    group->setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheetIfChanged(group, QStringLiteral(
        "QGroupBox { background-color: %1; color: %2; border: 1px solid %3;"
        " border-radius: %4px; margin: 0; }")
        .arg(surface.background.name(), surface.foreground.name(), outline.name())
        .arg(UiConfig::ControlCornerRadius));
}

static void applyContentButtonAppearance(const QList<QWidget*>& widgets, const ThemeSurfaceColors& surface,
                                         const GeneratedThemeSurfaces& surfaces)
{
    const auto normal = themeSurfaceForShadeIndex(surfaces, UiConfig::DockHeaderShade);
    const auto hover = themeSurfaceForShadeIndex(surfaces, UiConfig::DockHoveredItemShade);
    const auto pressed = surfaces.hoverAndInactiveTabs;
    const QColor focus = legibleForegroundForBackground(normal.background, surfaces.primary.background, 3.0);
    QColor disabledText = normal.foreground;
    disabledText.setAlphaF(disabledText.alphaF() * 0.5);
    const QString style = QStringLiteral(
        "QPushButton, QToolButton {"
        " background-color: %1; color: %2; border: 1px solid transparent;"
        " border-radius: %8px; padding: 3px 8px;"
        "}"
        "QToolButton { background-color: transparent; color: %9; }"
        "QPushButton:hover, QToolButton:hover { background-color: %3; color: %4; }"
        "QPushButton:pressed, QToolButton:pressed { background-color: %5; color: %6; }"
        "QPushButton:checked:enabled { background-color: %10; color: %11; border-color: %7; }"
        "QPushButton:focus, QToolButton:focus { border-color: %7; }"
        "QPushButton:disabled { color: %12; }")
        .arg(normal.background.name(), normal.foreground.name(), hover.background.name(),
             hover.foreground.name(), pressed.background.name(), pressed.foreground.name(),
             focus.name())
        .arg(UiConfig::ControlCornerRadius)
        .arg(surface.foreground.name(), surfaces.primary.background.name(), surfaces.primary.foreground.name(),
             disabledText.name(QColor::HexArgb));
    for (QWidget* widget : widgets) {
        if (auto* toolbar = qobject_cast<PlotToolbar*>(widget->parentWidget())) {
            setDockPaletteIfChanged(widget, toolbar->palette());
            continue;
        }
        const bool removeButton = qobject_cast<QToolButton*>(widget) != nullptr;
        if (removeButton || qobject_cast<QPushButton*>(widget)) {
            setDockPaletteIfChanged(widget, paletteForThemeSurface(widget->palette(),
                                                                    removeButton ? surface : normal));
            setStyleSheetIfChanged(widget, style);
        }
    }
}

static void applyManualColors(ManualWidget* manual, const QColor& background, const QColor& foreground,
                              const QColor& link, const GeneratedThemeSurfaces& surfaces)
{
    ManualWidget::ThemeColors colors;
    colors.background = background;
    colors.foreground = foreground;
    colors.link = link;
    // Examples look like calculations in the result display with every dock style.
    colors.exampleBackground = surfaces.result.background;
    colors.exampleForeground = surfaces.result.foreground;

    const ColorScheme scheme = ThemeAppearance::activeColorScheme(Settings::instance());
    const QList<QPair<QString, ColorScheme::Role>> syntaxRoles {
        {QStringLiteral("number"), ColorScheme::Number},
        {QStringLiteral("function"), ColorScheme::Function},
        {QStringLiteral("variable"), ColorScheme::Variable},
        {QStringLiteral("operator"), ColorScheme::Operator},
        {QStringLiteral("parens"), ColorScheme::Parens},
        {QStringLiteral("separator"), ColorScheme::Separator},
        {QStringLiteral("unit"), ColorScheme::Unit},
        {QStringLiteral("result"), ColorScheme::Result},
        {QStringLiteral("comment"), ColorScheme::Comment},
    };
    if (scheme.isValid()) {
        for (const auto& role : syntaxRoles) {
            if (scheme.hasColorForRole(role.second))
                colors.syntax.insert(role.first, scheme.colorForRole(role.second));
        }
    }
    manual->setThemeColors(colors);
}

static void applyContentAppearance(QMainWindow* owner, QDockWidget* dock, QWidget* dockContent,
                                const GeneratedThemeSurfaces& surfaces,
                                const QList<QWidget*>& widgets, bool forceNativePolish)
{
    StartupDiagnostics::AppearanceScope timing("Apply dock content appearance", dock);
    StartupDiagnostics::observeAppearanceSettings(timing);
    if (dockContent == nullptr)
        return;

    if (Settings::instance()->dockAppearance == Settings::DockAppearanceSystem) {
        for (QWidget* widget : widgets) {
            if (!qobject_cast<QMenu*>(widget))
                restoreNativeDockSurface(widget, forceNativePolish);
        }
        dockContent->setAutoFillBackground(true);
        if (BookDock* book = qobject_cast<BookDock*>(dock)) {
            const QPalette palette = MenuStyle::systemPalette(book->findChild<QTextBrowser*>());
            book->setContentSurfaceColors(palette.color(QPalette::Base), palette.color(QPalette::Text));
        }
        if (BitFieldWidget* bitField = qobject_cast<BitFieldWidget*>(dockContent))
            bitField->setThemeColors(QColor(), QColor());
        if (ManualWidget* manual = qobject_cast<ManualWidget*>(dockContent)) {
            const QPalette palette = MenuStyle::systemPalette(manual->browser());
            applyManualColors(manual, palette.color(QPalette::Base), palette.color(QPalette::Text),
                              palette.color(QPalette::Link), surfaces);
        }
        if (dock)
            applyDockToolTipAppearance(dock, surfaces);
        for (QComboBox* combo : dockContent->findChildren<QComboBox*>())
            DockComboBoxChevron::applySystemAppearance(combo);
        alignDockSearchRow(dockContent);
        return;
    }

    const ThemeSurfaceColors dockBackground =
        themeSurfaceForShadeIndex(surfaces, UiConfig::DockBackgroundShade);
    const ThemeSurfaceColors dockHeader =
        themeSurfaceForShadeIndex(surfaces, UiConfig::DockHeaderShade);
    const ThemeSurfaceColors dockHoveredItem =
        themeSurfaceForShadeIndex(surfaces, UiConfig::DockHoveredItemShade);
    const int dockComboPopupShade =
        qMin(UiConfig::DockBackgroundShade + 1, UiConfig::Shade600);
    const ThemeSurfaceColors dockComboPopup =
        themeSurfaceForShadeIndex(surfaces, dockComboPopupShade);
    const ThemeSurfaceColors dockTextInput =
        themeSurfaceForShadeIndex(surfaces, UiConfig::DockTextInputShade);
    const ThemeSurfaceColors dockTextInputOutline =
        themeSurfaceForShadeIndex(surfaces, UiConfig::DockTextInputOutlineShade);
    const ThemeSurfaceColors dockUnfocusedSelection =
        themeSurfaceForShadeIndex(surfaces, UiConfig::DockUnfocusedSelectedItemShade);
    BitFieldWidget* bitField = qobject_cast<BitFieldWidget*>(dockContent);
    const QList<QComboBox*> comboBoxes = dockContent->findChildren<QComboBox*>();
    const bool isPlots = qobject_cast<PlotsWidget*>(dockContent) != nullptr;
    ManualWidget* manual = qobject_cast<ManualWidget*>(dockContent);
    // A plot page is a session page, like the result display, not a dock.
    const ThemeSurfaceColors& dockSurface = isPlots ? surfaces.result : dockBackground;

    setDockPaletteIfChanged(dockContent, paletteForThemeSurface(dockContent->palette(), dockSurface));
    dockContent->setAutoFillBackground(true);
    applySurfaceToStructuralDockWidget(dockContent, dockSurface);
    auto* plotGroup = isPlots ? dockContent->findChild<QGroupBox*>() : nullptr;
    for (QWidget* child : dockContent->findChildren<QWidget*>()) {
        if (child == plotGroup) {
            applyPlotGroupAppearance(plotGroup, dockSurface, dockHeader.background);
            continue;
        }
        if (auto* toolbar = qobject_cast<PlotToolbar*>(child)) {
            QPalette palette = paletteForThemeSurface(toolbar->palette(), dockSurface);
            palette.setColor(QPalette::Highlight, surfaces.primary.background);
            palette.setColor(QPalette::HighlightedText, surfaces.primary.foreground);
            setDockPaletteIfChanged(toolbar, palette);
            continue;
        }
        applySurfaceToStructuralDockWidget(child, dockSurface);
    }
    for (QCheckBox* checkBox : dockContent->findChildren<QCheckBox*>()) {
        checkBox->setProperty(DockChrome::ThemedDockCheckBoxProperty, true);
        setDockPaletteIfChanged(checkBox, paletteForThemeSurface(checkBox->palette(), dockSurface));
        checkBox->update();
    }
    if (manual != nullptr) {
        for (QWidget* widget : widgets) {
            if (auto* label = qobject_cast<QLabel*>(widget))
                setDockPaletteIfChanged(label, paletteForThemeSurface(label->palette(), dockSurface));
        }
    }
    if (isPlots || manual != nullptr)
        applyContentButtonAppearance(widgets, dockSurface, surfaces);
    if (bitField != nullptr) {
        const ThemeSurfaceColors bitfieldHover =
            themeSurfaceForShadeIndex(surfaces, UiConfig::BitfieldBitHoverShade);
        const ThemeSurfaceColors bitfieldButton =
            themeSurfaceForShadeIndex(surfaces, UiConfig::BitfieldButtonFillShade);
        const ThemeSurfaceColors bitfieldButtonHover =
            themeSurfaceForShadeIndex(surfaces, UiConfig::BitfieldButtonHoverFillShade);
        const ThemeSurfaceColors bitfieldButtonPressed =
            themeSurfaceForShadeIndex(surfaces, UiConfig::BitfieldButtonPressedFillShade);
        bitField->setThemeColors(dockBackground.background,
                                 dockBackground.foreground,
                                 bitfieldHover.background,
                                 bitfieldHover.foreground,
                                 dockUnfocusedSelection.background,
                                 dockUnfocusedSelection.foreground,
                                 surfaces.primary.background,
                                 surfaces.primary.foreground,
                                 bitfieldButton.background,
                                 bitfieldButton.foreground,
                                 bitfieldButtonHover.background,
                                 bitfieldButtonHover.foreground,
                                 bitfieldButtonPressed.background,
                                 bitfieldButtonPressed.foreground);
    }
    const ThemeScrollBarColors listScrollBars = scrollBarColorsForSurfaceIndex(
        surfaces, isPlots ? UiConfig::ResultDisplayShade : UiConfig::DockBackgroundShade);
    const ThemeScrollBarColors comboPopupScrollBars =
        scrollBarColorsForSurfaceIndex(surfaces, dockComboPopupShade);

    if (BookDock* bookDock = qobject_cast<BookDock*>(dock)) {
        bookDock->setContentSurfaceColors(dockBackground.background,
                                          dockBackground.foreground);
    }

    if (manual != nullptr)
        applyManualColors(manual, dockBackground.background, dockBackground.foreground,
                          surfaces.primary.background, surfaces);

    if (dock)
        applyDockToolTipAppearance(dock, surfaces);

    QList<QAbstractScrollArea*> scrollAreas = dockContent->findChildren<QAbstractScrollArea*>();
    if (auto* scrollArea = qobject_cast<QAbstractScrollArea*>(dockContent))
        scrollAreas.prepend(scrollArea);
    for (QAbstractScrollArea* scrollArea : std::as_const(scrollAreas)) {
        if (qobject_cast<QAbstractItemView*>(scrollArea))
            continue;
        if (isPlots) {
            setDockPaletteIfChanged(scrollArea, paletteForThemeSurface(scrollArea->palette(), dockSurface));
            QWidget* viewport = scrollArea->viewport();
            setDockPaletteIfChanged(viewport, paletteForThemeSurface(viewport->palette(), dockSurface));
        }
        applyScrollBarColorsToScrollArea(scrollArea, listScrollBars);
    }

    for (QComboBox* comboBox : comboBoxes) {
        applySurfaceToContainingRow(dockContent, comboBox, dockSurface);
        setDockPaletteIfChanged(comboBox, paletteForThemeSurface(comboBox->palette(), dockTextInput));
        DockComboBoxChevron::PopupTheme popupTheme;
        const int chevronGap = 4;
        popupTheme.buttonStyle = QStringLiteral(
            "QComboBox {"
            " background-color: %1; color: %2;"
            " border: %7px solid %3; border-radius: %6px; padding: %8px %4px %8px %9px;"
            "}"
            "QComboBox::drop-down {"
            " subcontrol-origin: border; subcontrol-position: top right;"
            " width: %5px; border: none; background: transparent;"
            "}"
            "QComboBox::down-arrow {"
            " image: none; width: 0px; height: 0px;"
            "}")
                                    .arg(dockTextInput.background.name(),
                                         dockTextInput.foreground.name(),
                                         dockTextInputOutline.background.name())
                                    .arg(DockComboBoxChevron::IndicatorWidth + chevronGap)
                                    .arg(DockComboBoxChevron::IndicatorWidth)
                                    .arg(UiConfig::ControlCornerRadius)
                                    .arg(UiConfig::DockTextInputUnfocusedOutlineStrokeWidth)
                                    .arg(UiConfig::DockTextInputVerticalPadding)
                                    .arg(UiConfig::DockTextInputHorizontalPadding);
        if (QAbstractItemView* popupView = comboBox->view()) {
            QPalette popupPalette = paletteForThemeSurface(MenuStyle::systemPalette(popupView), dockComboPopup);
            popupPalette.setColor(QPalette::Highlight, dockHoveredItem.background);
            popupPalette.setColor(QPalette::HighlightedText, dockHoveredItem.foreground);
            popupTheme.viewStyle = QStringLiteral(
                "QAbstractItemView {"
                " background-color: %1; color: %2;"
                " border: 0; border-radius: %7px; outline: 0;"
                " padding: %3px %4px;"
                "}"
                "QAbstractItemView::item {"
                " border: 0; border-radius: %8px;"
                "}"
                "QAbstractItemView::item:hover {"
                " background-color: %5; color: %6;"
                " border-radius: %8px;"
                "}")
                                         .arg(dockComboPopup.background.name(),
                                              dockComboPopup.foreground.name())
                                         .arg(kDockComboPopupVerticalPadding)
                                         .arg(kDockComboPopupHorizontalPadding)
                                         .arg(dockHoveredItem.background.name(),
                                              dockHoveredItem.foreground.name())
                                         .arg(UiConfig::CompletionPopupCornerRadius)
                                         .arg(UiConfig::DockHoveredItemCornerRadius);
            popupTheme.palette = popupPalette;
            popupTheme.scrollBarStyle = scrollBarStyleSheet(comboPopupScrollBars);
            DockComboBoxChevron::apply(comboBox, dockTextInput.foreground,
                                       dockTextInputOutline.background, popupTheme);
        }
    }

    for (QLineEdit* searchBox : dockContent->findChildren<QLineEdit*>()) {
        applySurfaceToContainingRow(dockContent, searchBox, dockSurface);
        if (dock)
            searchBox->setProperty("speedcrunchDockTextInput", true);
        if (owner != nullptr)
            searchBox->installEventFilter(owner);
        setDockPaletteIfChanged(searchBox, paletteForThemeSurface(searchBox->palette(), dockTextInput));
        if (ThemedLineEdit* themedSearchBox = dynamic_cast<ThemedLineEdit*>(searchBox))
            themedSearchBox->setCursorColor(surfaces.primary.background);
        // Shrink the padding by the extra focus ring width so the text doesn't shift on focus.
        const int focusInset = UiConfig::OutlineStrokeWidth
            - UiConfig::DockTextInputUnfocusedOutlineStrokeWidth;
        setStyleSheetIfChanged(searchBox, QStringLiteral(
            "QLineEdit {"
            " background-color: %1; color: %2;"
            " border: %5px solid %3; border-radius: %7px; padding: %8px %9px;"
            "}"
            "QLineEdit:focus {"
            " border: %6px solid %4; padding: %10px %11px;"
            "}")
                                     .arg(dockTextInput.background.name(),
                                          dockTextInput.foreground.name(),
                                          dockTextInputOutline.background.name(),
                                          surfaces.primary.background.name())
                                     .arg(UiConfig::DockTextInputUnfocusedOutlineStrokeWidth)
                                     .arg(UiConfig::OutlineStrokeWidth)
                                     .arg(UiConfig::ControlCornerRadius)
                                     .arg(UiConfig::DockTextInputVerticalPadding)
                                     .arg(UiConfig::DockTextInputHorizontalPadding)
                                     .arg(UiConfig::DockTextInputVerticalPadding - focusInset)
                                     .arg(UiConfig::DockTextInputHorizontalPadding - focusInset));
        applyDockSearchClearButtonIcon(searchBox, surfaces);
    }

    for (QAbstractItemView* view : dockContent->findChildren<QAbstractItemView*>()) {
        if (qobject_cast<QHeaderView*>(view) || isComboBoxPopupView(view, comboBoxes))
            continue;
        view->setFrameShape(QFrame::NoFrame);
        QPalette palette = paletteForThemeSurface(view->palette(), dockBackground);
        palette.setColor(QPalette::Active, QPalette::Highlight, surfaces.primary.background);
        palette.setColor(QPalette::Active, QPalette::HighlightedText, surfaces.primary.foreground);
        palette.setColor(QPalette::Inactive, QPalette::Highlight, dockUnfocusedSelection.background);
        palette.setColor(QPalette::Inactive, QPalette::HighlightedText, dockUnfocusedSelection.foreground);
        palette.setColor(QPalette::Disabled, QPalette::Highlight, dockUnfocusedSelection.background);
        palette.setColor(QPalette::Disabled, QPalette::HighlightedText, dockUnfocusedSelection.foreground);
        view->setProperty("dockListHoverBackground", dockHoveredItem.background);
        view->setProperty("dockListHoverForeground", dockHoveredItem.foreground);
        view->setProperty("dockListActiveSelectionBackground", surfaces.primary.background);
        view->setProperty("dockListActiveSelectionForeground", surfaces.primary.foreground);
        view->setProperty("dockListInactiveSelectionBackground", dockUnfocusedSelection.background);
        view->setProperty("dockListInactiveSelectionForeground", dockUnfocusedSelection.foreground);
        setStyleSheetIfChanged(view, QStringLiteral(
            "QAbstractItemView {"
            " background-color: %1; color: %2;"
            " border: 0;"
            " padding: %3px;"
            "}")
                                .arg(dockBackground.background.name(),
                                     dockBackground.foreground.name())
                                .arg(UiConfig::DockListPadding)
                            + scrollBarStyleSheet(listScrollBars));
        setDockPaletteIfChanged(view, palette);
        setDockPaletteIfChanged(view->viewport(), palette);
        applyScrollBarColorsToScrollArea(view, listScrollBars);
        applyNoMatchLabelSurface(view, dockBackground);
    }

    for (QHeaderView* header : dockContent->findChildren<QHeaderView*>()) {
        const auto metricInputs = [header]() {
            QVariantList inputs {header->font(), MenuStyle::systemPalette(header),
                header->logicalDpiX(), header->logicalDpiY(), int(header->layoutDirection()), header->count()};
            // Compare the header data itself. Lists reset their models when
            // they reload rows, but that does not change the header size.
            if (const QAbstractItemModel* model = header->model()) {
                for (int section = 0; section < header->count(); ++section) {
                    inputs << model->headerData(section, header->orientation(), Qt::DisplayRole)
                           << model->headerData(section, header->orientation(), Qt::FontRole)
                           << model->headerData(section, header->orientation(), Qt::SizeHintRole)
                           << model->headerData(section, header->orientation(), Qt::DecorationRole).isValid();
                }
            }
            return inputs;
        };
        const QVariantList metrics = header->property("speedcrunchNativeHeaderMetrics").toList();
        const QPointer<QStyle> measuredStyle =
            header->property("speedcrunchNativeHeaderStyle").value<QPointer<QStyle>>();
        const bool reuseMetrics = !forceNativePolish && metrics.size() == 2
            && measuredStyle == header->style()
            && header->property("speedcrunchNativeHeaderInputs").toList() == metricInputs()
            && header->property("speedcrunchThemedHeaderStyleSheet").toString() == header->styleSheet();
        int headerMargin;
        int headerContentHeight;
        if (reuseMetrics) {
            StartupDiagnostics::Scope headerMetricsTiming("Reuse native dock header metrics");
            headerMargin = metrics.at(0).toInt();
            headerContentHeight = metrics.at(1).toInt();
        } else {
            StartupDiagnostics::Scope headerMetricsTiming("Measure native dock header metrics");
            restoreNativeDockSurface(header);
            QStyleOptionHeader option;
            option.initFrom(header);
            headerMargin = qMax(0, header->style()->pixelMetric(QStyle::PM_HeaderMargin, &option, header));
            // Keep the native height, including the two themed border strokes.
            // Preserve native size variants without reusing themed size hints.
            QHeaderView nativeHeader(header->orientation(), header->parentWidget());
            nativeHeader.setStyle(header->style());
            nativeHeader.setFont(header->font());
            nativeHeader.setModel(header->model());
            nativeHeader.ensurePolished();
            headerContentHeight = qMax(0, nativeHeader.sizeHint().height() - 2);
        }
        setDockPaletteIfChanged(header, paletteForThemeSurface(header->palette(), dockBackground));
        setStyleSheetIfChanged(header, QStringLiteral(
            "QHeaderView { background-color: %1; color: %2; border: 0; padding: 0; }"
            "QHeaderView::section {"
            " background-color: %1; color: %2;"
            " border: 0;"
            " border-top: 1px solid %3;"
            " border-right: 1px solid %3;"
            " border-bottom: 1px solid %3;"
            " padding: 0px %4px;"
            " height: %5px;"
            "}"
            "QHeaderView::section:first {"
            " border-left: 0;"
            "}"
            "QHeaderView::section:last {"
            " border-right: 0;"
            "}")
                                  .arg(dockBackground.background.name(),
                                       dockBackground.foreground.name(),
                                       dockHeader.background.name())
                                  .arg(headerMargin)
                                  .arg(headerContentHeight));
        if (!reuseMetrics) {
            header->setProperty("speedcrunchNativeHeaderMetrics", QVariantList {headerMargin, headerContentHeight});
            header->setProperty("speedcrunchNativeHeaderStyle", QVariant::fromValue(QPointer<QStyle>(header->style())));
            header->setProperty("speedcrunchNativeHeaderInputs", metricInputs());
            header->setProperty("speedcrunchThemedHeaderStyleSheet", header->styleSheet());
        }
    }
    alignDockSearchRow(dockContent);
}

static QList<QWidget*> contentWidgets(QWidget* content)
{
    QList<QWidget*> widgets;
    if (content) {
        widgets = content->findChildren<QWidget*>();
        widgets.removeIf([](QWidget* widget) { return widget->window()->windowType() == Qt::ToolTip; });
        widgets.prepend(content);
        // Capture native state before the parent's stylesheet can polish children.
        for (QWidget* widget : widgets) {
            if (!qobject_cast<QMenu*>(widget))
                saveNativeDockSurface(widget);
        }
    }
    return widgets;
}

void applyPlotAppearance(PlotsWidget* plots, const GeneratedThemeSurfaces& surfaces)
{
    plots->setToolTipTheme(popupToolTipTheme(surfaces));
    const auto widgets = contentWidgets(plots);
    applyContentAppearance(nullptr, nullptr, plots, surfaces, widgets, true);
    for (QWidget* widget : widgets) {
        auto* label = qobject_cast<QLabel*>(widget);
        if (label == nullptr || label->window() != plots->window())
            continue;

        // Desktop styles can give labels a different palette from the panel
        // under them. Set the text color against the panel after it is styled.
        const QPalette panel = label->parentWidget()->palette();
        const QColor foreground = legibleForegroundForBackground(
            panel.color(QPalette::Window), panel.color(QPalette::WindowText), 4.5);
        setStyleSheetIfChanged(label, QStringLiteral("QLabel { color: %1; }").arg(foreground.name()));
    }
}

void applyDockAppearance(QMainWindow* owner, QDockWidget* dock,
                         const GeneratedThemeSurfaces& surfaces, bool forceNativePolish)
{
    if (dock == nullptr)
        return;
    StartupDiagnostics::AppearanceScope timing("Apply dock appearance", dock);
    dock->setProperty(DockAppearancePendingProperty, QVariant());
    const auto widgets = contentWidgets(dock->widget());
    // Set the parent style first so it does not repolish freshly styled contents.
    applyDockChromeAppearance(owner, dock, surfaces, forceNativePolish);
    applyContentAppearance(owner, dock, dock->widget(), surfaces, widgets, forceNativePolish);
}

// Styling a dock repolishes all of its contents, which is most of the cost of
// a new window's theme. A new window styles the docks it shows, and the others
// when they first come on screen. Refreshes leave those waiting docks alone.
void applyDockAppearanceWhenOnScreen(QMainWindow* owner, QDockWidget* dock,
                                     const GeneratedThemeSurfaces& surfaces, bool forceNativePolish,
                                     bool deferOffScreen)
{
    if (dock == nullptr || dock->property(DockAppearancePendingProperty).toBool())
        return;
    if (deferOffScreen && DockListStyle::dockIsOffScreen(owner, dock)) {
        StartupDiagnostics::AppearanceScope timing("Defer off-screen dock appearance", dock);
        dock->setProperty(DockAppearancePendingProperty, true);
        return;
    }
    applyDockAppearance(owner, dock, surfaces, forceNativePolish);
}

static void applyDockTabBarBackgroundToWidget(QWidget* widget, const ThemeSurfaceColors& surface)
{
    if (widget == nullptr)
        return;

    widget->setProperty("speedcrunchDockTabBackground", true);
    StartupDiagnostics::setAppearancePalette(widget, paletteForThemeSurface(widget->palette(), surface));
    widget->setAutoFillBackground(true);
    widget->setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheetIfChanged(widget, QStringLiteral(
        "QWidget[speedcrunchDockTabBackground=\"true\"] {"
        " background-color: %1; border: 0;"
        "}")
                              .arg(surface.background.name()));
}

void applyToTabBar(QMainWindow* owner, QTabBar* tabBar, const GeneratedThemeSurfaces& tabSurfaces,
                   bool useSystemStyle)
{
    saveNativeDockSurface(tabBar);
    if (!tabBar->property("speedcrunchNativeDockTabBar").isValid()) {
        const QVariantList state {tabBar->drawBase(), QVariant::fromValue(tabBar->cursor()),
                                  tabBar->hasMouseTracking(), tabBar->testAttribute(Qt::WA_Hover)};
        tabBar->setProperty("speedcrunchNativeDockTabBar", state);
    }
    QWidget* tabBarParent = tabBar->parentWidget();
    const bool separateParent = tabBarParent != nullptr && tabBarParent != owner
        && !qobject_cast<QDockWidget*>(tabBarParent);
    if (separateParent)
        saveNativeDockSurface(tabBarParent);
    if (useSystemStyle) {
        tabBar->setProperty("speedcrunchDockSystemTabBar", false);
        tabBar->removeEventFilter(owner);
        restoreNativeDockSurface(tabBar);
        const QVariantList state = tabBar->property("speedcrunchNativeDockTabBar").toList();
        tabBar->setDrawBase(state.at(0).toBool());
        tabBar->setCursor(state.at(1).value<QCursor>());
        tabBar->setMouseTracking(state.at(2).toBool());
        tabBar->setAttribute(Qt::WA_Hover, state.at(3).toBool());
        // Fill unused space with system colors instead of the main window theme.
        tabBar->setAutoFillBackground(true);
        if (separateParent) {
            restoreNativeDockSurface(tabBarParent);
            tabBarParent->setAutoFillBackground(true);
        }
        return;
    }
    if (separateParent) {
        applyDockTabBarBackgroundToWidget(tabBarParent, tabSurfaces.window);
    }
    const QPalette tabBarPalette =
        paletteForThemeSurface(tabBar->palette(), tabSurfaces.headersAndBorders);
    if (!tabBar->property("speedcrunchDockSystemTabBar").toBool()) {
        tabBar->setProperty("speedcrunchDockSystemTabBar", true);
        tabBar->setMouseTracking(true);
        tabBar->setAttribute(Qt::WA_Hover, true);
        tabBar->installEventFilter(owner);
    }
    updateDockSystemTabCursor(tabBar, tabBar->mapFromGlobal(QCursor::pos()));
    tabBar->setDrawBase(false);
    StartupDiagnostics::setAppearancePalette(tabBar, tabBarPalette);
    setStyleSheetIfChanged(tabBar, QStringLiteral(
        "QTabBar { background-color: %1; }"
        "QTabBar QToolButton {"
        " background-color: %1; color: %2; border: 0;"
        "}"
        "QTabBar QToolButton:hover {"
        " background-color: %3; color: %4;"
        "}"
        "QTabBar QToolButton:pressed {"
        " background-color: %5; color: %6;"
        "}"
        "QTabBar::tab {"
        " background-color: transparent; color: %2;"
        " padding: 5px 14px; margin: 2px 1px;"
        "}"
        "QTabBar::tab:!selected:hover {"
        " background-color: %3; color: %4;"
        " border-radius: 10px;"
        "}"
        "QTabBar::tab:selected {"
        " background-color: %5; color: %6;"
        " border-radius: 10px;"
        "}")
                              .arg(tabSurfaces.window.background.name(),
                                   tabSurfaces.window.foreground.name(),
                                   tabSurfaces.result.background.name(),
                                   tabSurfaces.result.foreground.name(),
                                   tabSurfaces.headersAndBorders.background.name(),
                                   tabSurfaces.headersAndBorders.foreground.name()));
    StartupDiagnostics::setAppearancePalette(tabBar, tabBarPalette);
}

void applyPending(QMainWindow* owner, QDockWidget* dock, const Settings* settings)
{
    if (dock == nullptr || !dock->property(DockAppearancePendingProperty).toBool())
        return;
    StartupDiagnostics::AppearanceContext context("Dock coming on screen");
    dock->setProperty(DockAppearancePendingProperty, QVariant());
    applyDockAppearance(owner, dock, ThemeAppearance::generatedSurfaceColors(settings));
}

std::optional<bool> filterChromeEvent(QObject* o, QEvent* e)
{
    if (QAbstractButton* button = qobject_cast<QAbstractButton*>(o);
        button != nullptr && button->property("speedcrunchDockHeaderButton").toBool()) {
        if (e->type() == QEvent::Paint) {
            // Qt's dock title button ignores QAbstractButton::iconSize() and
            // shrinks icons to 5/8 of PM_SmallIconSize on framed styles (Windows).
            // Paint our themed icon directly at its intended logical size.
            QPainter painter(button);
            const QSize size = button->iconSize().boundedTo(button->size());
            const QRect iconRect(QPoint((button->width() - size.width()) / 2,
                                        (button->height() - size.height()) / 2), size);
            button->icon().paint(&painter, iconRect, Qt::AlignCenter,
                                 button->isEnabled() ? QIcon::Normal : QIcon::Disabled);
            return true;
        } else if (e->type() == QEvent::Enter
            || e->type() == QEvent::HoverEnter
            || e->type() == QEvent::MouseMove) {
            applyDockTitleButtonIcon(button, true);
        } else if (e->type() == QEvent::Leave) {
            applyDockTitleButtonIcon(button, false);
        }
        return false;
    }

    if (QTabBar* tabBar = qobject_cast<QTabBar*>(o);
        tabBar != nullptr && tabBar->property("speedcrunchDockSystemTabBar").toBool()) {
        if (e->type() == QEvent::Enter) {
            QEnterEvent* enterEvent = static_cast<QEnterEvent*>(e);
            updateDockSystemTabCursor(tabBar, enterEvent->position().toPoint());
        } else if (e->type() == QEvent::HoverEnter || e->type() == QEvent::HoverMove) {
            QHoverEvent* hoverEvent = static_cast<QHoverEvent*>(e);
            updateDockSystemTabCursor(tabBar, hoverEvent->position().toPoint());
        } else if (e->type() == QEvent::MouseMove) {
            QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(e);
            updateDockSystemTabCursor(tabBar, mouseEvent->pos());
        } else if (e->type() == QEvent::Leave) {
            tabBar->setCursor(Qt::ArrowCursor);
        }
        return false;
    }

    return std::nullopt;
}

} // namespace DockAppearance
