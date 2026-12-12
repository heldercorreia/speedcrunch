// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/theme/themeappearance.h"

#include "core/settings/colorscheme.h"
#include "core/settings/settings.h"
#include "gui/editor/editor.h"
#include "gui/theme/startupappearance.h"
#include "gui/theme/tooltipstyleutils.h"
#include "gui/theme/uiconfig.h"

#include <QApplication>
#include <QJsonDocument>
#include <QPalette>
#include <QSplitter>
#include <QWidget>

namespace ThemeAppearance {

ColorScheme activeColorScheme(const Settings* settings)
{
    if (settings && settings->colorScheme == QLatin1String("Custom")) {
        const QJsonDocument doc = QJsonDocument::fromJson(settings->customColorSchemeJson.toUtf8());
        const ColorScheme custom(doc);
        if (custom.isValid())
            return custom;
    }

    const ColorScheme named = ColorScheme::loadByName(settings ? settings->colorScheme : QString());
    if (named.isValid())
        return named;
    return ColorScheme::loadByName(QStringLiteral("Terminal"));
}

QString colorSchemeDisplayName(const QString& schemeName, const ColorScheme& scheme)
{
    const QString displayName = scheme.displayName();
    return displayName.isEmpty() ? schemeName : displayName;
}

QString colorSchemeDisplayName(const QString& schemeName)
{
    return colorSchemeDisplayName(schemeName, ColorScheme::loadByName(schemeName));
}

namespace {
constexpr int kThemeGeneratedShadeCount = UiConfig::Shade600 + 1;
} // namespace

GeneratedThemeSurfaces generatedSurfaceColorsForScheme(const ColorScheme& scheme)
{
    const QColor base = scheme.isValid()
        ? scheme.colorForRole(ColorScheme::Background)
        : QApplication::palette().color(QPalette::Base);
    const QColor configuredPrimary = scheme.isValid() && scheme.hasColorForRole(ColorScheme::Primary)
        ? scheme.colorForRole(ColorScheme::Primary)
        : QColor();
    const QColor fallbackText = QApplication::palette().color(QPalette::Text);
    // Only these colors affect generated surfaces. Keep one entry per thread
    // so repeated widget refreshes share the shades without growing the cache.
    struct SurfaceCache {
        QColor base;
        QColor primary;
        QColor fallbackText;
        GeneratedThemeSurfaces surfaces;
        bool valid = false;
    };
    static thread_local SurfaceCache cache;
    const bool unchanged = cache.valid && cache.base == base
        && cache.primary == configuredPrimary && cache.fallbackText == fallbackText;
    StartupDiagnostics::AppearanceScope timing(unchanged
        ? "Reuse theme surface colors" : "Generate theme surface colors", nullptr,
        [&]() { return StartupDiagnostics::appearanceInputs({base, configuredPrimary, fallbackText}); });
    if (unchanged)
        return cache.surfaces;

    const QColor generatedPrimary = configuredPrimary.isValid()
        ? QColor() : generatePrimaryFromBackground(base);
    const QColor primary = configuredPrimary.isValid()
        ? configuredPrimary
        : (generatedPrimary.isValid()
              ? generatedPrimary
              : fallbackText);
    const ThemePolarity polarity = themePolarityForBackground(base);
    const QVector<QColor> shades = generateOklchShades(base,
                                                       kThemeGeneratedShadeCount,
                                                       polarity);
    const QVector<QColor> foregrounds = aaForegroundsForBackgrounds(shades);
    const QColor fallbackForeground = aaForegroundForBackground(base);
    const auto surface = [&](int index) {
        return ThemeSurfaceColors {
            shades.value(index, base),
            foregrounds.value(index, fallbackForeground)
        };
    };
    const GeneratedThemeSurfaces surfaces {
        base,
        ThemeSurfaceColors { primary, aaForegroundForBackground(primary) },
        polarity,
        shades,
        foregrounds,
        surface(UiConfig::WindowBackgroundShade),
        surface(UiConfig::ResultDisplayShade),
        surface(UiConfig::DockBackgroundShade),
        surface(UiConfig::DockHeaderShade),
        surface(UiConfig::DockUnfocusedSelectedItemShade),
        surface(UiConfig::Shade600)
    };
    cache = {base, configuredPrimary, fallbackText, surfaces, true};
    return surfaces;
}

GeneratedThemeSurfaces generatedSurfaceColors(const Settings* settings)
{
    return generatedSurfaceColorsForScheme(activeColorScheme(settings));
}

QPalette paletteForThemeSurface(const QPalette& inherited, const ThemeSurfaceColors& surface)
{
    QPalette palette = inherited;
    for (const QPalette::ColorGroup group : {QPalette::Active,
                                             QPalette::Inactive,
                                             QPalette::Disabled}) {
        palette.setColor(group, QPalette::Window, surface.background);
        palette.setColor(group, QPalette::WindowText, surface.foreground);
        palette.setColor(group, QPalette::Base, surface.background);
        palette.setColor(group, QPalette::Text, surface.foreground);
        palette.setColor(group, QPalette::Button, surface.background);
        palette.setColor(group, QPalette::ButtonText, surface.foreground);
    }
    return palette;
}

ThemeSurfaceColors themeSurfaceForShadeIndex(const GeneratedThemeSurfaces& surfaces, int shadeIndex)
{
    const QColor fallbackBackground = surfaces.base.isValid()
        ? surfaces.base
        : QApplication::palette().color(QPalette::Base);
    const QColor fallbackForeground = aaForegroundForBackground(fallbackBackground);
    return {
        surfaces.backgrounds.value(shadeIndex, fallbackBackground),
        surfaces.foregrounds.value(shadeIndex, fallbackForeground)
    };
}

ThemeScrollBarColors scrollBarColorsForSurfaceIndex(const GeneratedThemeSurfaces& surfaces, int surfaceIndex)
{
    const auto colorAt = [&surfaces](int index) {
        return surfaces.backgrounds.value(qBound(0, index, surfaces.backgrounds.size() - 1));
    };
    return {
        colorAt(surfaceIndex),
        colorAt(surfaceIndex + 1),
        colorAt(surfaceIndex + 2),
        colorAt(surfaceIndex + 3)
    };
}

bool setStyleSheetIfChanged(QWidget* widget, const QString& styleSheet)
{
    // Even an identical stylesheet makes Qt repolish the widget's children.
    if (widget->styleSheet() == styleSheet) {
        StartupDiagnostics::appearanceAssignment(widget, false, false, true);
        return false;
    }
    StartupDiagnostics::setAppearanceStyleSheet(widget, styleSheet);
    return true;
}

namespace {

ToolTipStyleUtils::PopupTheme toolTipTheme(const GeneratedThemeSurfaces& surfaces,
                                           int backgroundShade, int outlineShade,
                                           int cornerRadius)
{
    // Invalid colors leave the tooltip to the system style.
    if (Settings::instance()->toolTipAppearance == Settings::ToolTipAppearanceSystem)
        return {};
    const ThemeSurfaceColors surface = themeSurfaceForShadeIndex(surfaces, backgroundShade);
    return {surface.background, surface.foreground,
            themeSurfaceForShadeIndex(surfaces, outlineShade).background, cornerRadius};
}

} // namespace

ToolTipStyleUtils::PopupTheme popupToolTipTheme(const GeneratedThemeSurfaces& surfaces)
{
    return toolTipTheme(surfaces, UiConfig::CompletionPopupBackgroundShade,
                        UiConfig::CompletionPopupOutlineShade,
                        UiConfig::CompletionPopupCornerRadius);
}

ToolTipStyleUtils::PopupTheme resultToolTipTheme(const GeneratedThemeSurfaces& surfaces)
{
    return toolTipTheme(surfaces, UiConfig::ResultTooltipBackgroundShade,
                        UiConfig::ResultTooltipOutlineShade,
                        UiConfig::ResultTooltipCornerRadius);
}

QString scrollBarStyleSheet(const ThemeScrollBarColors& colors)
{
    return QStringLiteral(
        "QScrollBar:vertical {"
        " background: %1; border: 0; margin: 0; width: 10px;"
        "}"
        "QScrollBar:horizontal {"
        " background: %1; border: 0; margin: 0; height: 10px;"
        "}"
        "QScrollBar::handle:vertical, QScrollBar::handle:horizontal {"
        " background: %2; border: 0; border-radius: 4px; min-height: 20px; min-width: 20px;"
        "}"
        "QScrollBar::handle:vertical:hover, QScrollBar::handle:horizontal:hover {"
        " background: %3;"
        "}"
        "QScrollBar::handle:vertical:pressed, QScrollBar::handle:horizontal:pressed {"
        " background: %4;"
        "}"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,"
        "QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {"
        " background: %1; border: 0; width: 0; height: 0;"
        "}"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical,"
        "QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {"
        " background: %1;"
        "}")
        .arg(colors.track.name(),
             colors.thumb.name(),
             colors.hoverThumb.name(),
             colors.pressedThumb.name());
}

ToolTipStyleUtils::TreePopupTheme completionPopupTheme(const GeneratedThemeSurfaces& surfaces,
                                                      bool useSystemStyle)
{
    if (useSystemStyle) {
        // Invalid colors leave the lists to the system style. Native macOS
        // popups have rounded corners, so keep them there.
        ToolTipStyleUtils::TreePopupTheme theme;
#ifdef Q_OS_MACOS
        theme.cornerRadius = UiConfig::CompletionPopupCornerRadius;
#endif
        return theme;
    }
    const ThemeSurfaceColors completionPopup =
        themeSurfaceForShadeIndex(surfaces, UiConfig::CompletionPopupBackgroundShade);
    const ThemeSurfaceColors completionScrollbarThumb =
        themeSurfaceForShadeIndex(surfaces, UiConfig::CompletionPopupScrollbarThumbShade);
    const ThemeSurfaceColors completionSelectedRow =
        themeSurfaceForShadeIndex(surfaces, UiConfig::CompletionPopupSelectedRowShade);
    const ThemeSurfaceColors completionOutline =
        themeSurfaceForShadeIndex(surfaces, UiConfig::CompletionPopupOutlineShade);
    return {completionPopup.background, completionPopup.foreground,
            completionScrollbarThumb.background, completionScrollbarThumb.foreground,
            completionSelectedRow.background, completionSelectedRow.foreground,
            completionOutline.background, UiConfig::CompletionPopupCornerRadius};
}

void applyEditorCompletionAppearance(Editor* editor, const GeneratedThemeSurfaces& surfaces)
{
    const bool system = Settings::instance()->toolTipAppearance == Settings::ToolTipAppearanceSystem;
    const auto theme = completionPopupTheme(surfaces, system);
    editor->setThemeCompletionColors(theme.background, theme.foreground,
                                     theme.scrollbarThumb, theme.scrollbarThumbForeground,
                                     theme.selectedRow, theme.selectedRowForeground,
                                     theme.outline, theme.cornerRadius,
                                     system ? QColor() : surfaces.primary.background,
                                     system ? QColor() : surfaces.primary.foreground);
}

void applyThemeBackgroundRoleToWidget(QWidget* widget, const QColor& background)
{
    if (widget == nullptr)
        return;
    StartupDiagnostics::AppearanceScope timing("Apply themed widget background", widget);

    QPalette pal = widget->palette();
    for (const QPalette::ColorGroup group : {QPalette::Active,
                                             QPalette::Inactive,
                                             QPalette::Disabled}) {
        pal.setColor(group, QPalette::Window, background);
        pal.setColor(group, QPalette::Base, background);
        pal.setColor(group, QPalette::Button, background);
    }
    StartupDiagnostics::setAppearancePalette(widget, pal);
    widget->setAutoFillBackground(true);
    widget->setAttribute(Qt::WA_StyledBackground, true);
    if (!qobject_cast<QSplitter*>(widget)) {
        // Keep the surface color local. An unqualified stylesheet also paints
        // child menus, even when they have a complete system palette.
        widget->setProperty("speedcrunchThemeSurfaceBackground", true);
        setStyleSheetIfChanged(widget, QStringLiteral(
            "QWidget[speedcrunchThemeSurfaceBackground=\"true\"] { background-color: %1; }")
                                 .arg(background.name()));
    }
}

} // namespace ThemeAppearance
