// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/themeappearance.h"

#include "core/colorscheme.h"
#include "core/settings.h"
#include "gui/startupappearance.h"
#include "gui/uiconfig.h"

#include <QApplication>
#include <QJsonDocument>
#include <QPalette>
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

} // namespace ThemeAppearance
