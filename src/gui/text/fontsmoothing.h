// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_FONTSMOOTHING_H
#define GUI_FONTSMOOTHING_H

#include <QtGlobal>

#ifdef Q_OS_WIN

#include <QFont>
#include <QString>

// Makes all text follow the font smoothing setting of Windows.
//
// Qt draws text itself, so Windows does not apply its setting to the app.
// Qt 6 reads only the ClearType switch, and only once, at the first paint.
// With "Smooth edges of screen fonts" turned off, it still draws ClearType
// text. Qt follows the antialiasing flags in a font's style strategy, so this
// sets them on the application font and on the fonts Qt gives widget classes.
// The flags are set as values, not as explicit choices, so every font copied
// from these fonts or resolved against them follows later changes too.
//
// Other platforms follow their own settings, so this exists on Windows only.
namespace FontSmoothing {

enum class Mode {
    Platform,  // The setting could not be read. The fonts stay as they are.
    ClearType, // Subpixel antialiasing.
    Grayscale, // Antialiasing without subpixels.
    Off,       // No antialiasing.
};

// The mode for the values Windows reports for SPI_GETFONTSMOOTHING and
// SPI_GETFONTSMOOTHINGTYPE.
Mode modeFor(bool smoothingEnabled, unsigned smoothingType);

// The current system mode, or Platform when it can't be read.
Mode systemMode();

// The mode applied when the app started, or Platform before that. Qt keeps
// its choice between ClearType and grayscale from that time.
Mode launchMode();

// The mode last applied to the application fonts.
Mode appliedMode();

// Sets the antialiasing flags of a strategy for a mode and keeps the others.
QFont::StyleStrategy strategyFor(Mode mode, QFont::StyleStrategy strategy);

// Returns the font with the antialiasing flags for a mode. The strategy is
// not marked as set, so the font still follows the fonts it resolves against.
QFont withMode(QFont font, Mode mode);

// Returns the font without its own antialiasing flags. Use it for fonts read
// from settings or chosen by the user, so they follow the system setting.
QFont followingSystem(const QFont& font);

// Applies a mode to the application font and the widget class fonts, and
// updates the widgets. Returns whether a font changed.
bool applyToApplication(Mode mode);

// Applies the system mode. Call it before creating widgets, and again after
// anything that resets the application or class fonts.
bool applyToApplication();

// Applies the system mode again when the setting changes.
void followSystemChanges();

// A short name of a mode for diagnostics.
QString name(Mode mode);

// Lines for App Diagnostics.
QString diagnostics();

} // namespace FontSmoothing

#endif // Q_OS_WIN

#endif
