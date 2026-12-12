// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTPOLARGRIDSETTINGS_H
#define GUI_PLOTPOLARGRIDSETTINGS_H

#include <QJsonObject>
#include <QString>

#include <utility>

class HNumber;

// An angle as a part of a full turn, which is the same in every angle unit.
// Fractions of a turn, such as 30 degrees or π/6, stay exact, so changes of
// the angle unit never round them.
struct PlotTurn {
    // Small enough for angles that only just differ where doubles do, and for
    // four times a numerator as a double without rounding.
    static constexpr qint64 maxDenominator = 1'000'000'000'000'000;

    // The exact fraction in lowest terms, where the denominator is above 0.
    qint64 numerator = 0;
    qint64 denominator = 0;
    // The fraction, or an angle that is none, as a number of turns.
    double value = 0;

    static PlotTurn fraction(qint64 numerator, qint64 denominator);
    static PlotTurn approximate(double turns);
    // An angle in the angle unit. It becomes an exact fraction only if the
    // calculation gave one up to its last digits, so 0.5236 radians are not
    // taken for π/6.
    static PlotTurn fromAngle(const HNumber& angle, char angleUnit);

    bool exact() const { return denominator > 0; }
    PlotTurn multipliedBy(qint64 factor) const;
    // The angle in the angle unit.
    double inUnit(char angleUnit) const;
    // Its cosine and sine, exact at whole quarter turns.
    std::pair<double, double> cosSin() const;

    bool operator==(const PlotTurn& other) const
    {
        return exact() == other.exact()
            && (exact() ? numerator == other.numerator && denominator == other.denominator : value == other.value);
    }
    bool operator!=(const PlotTurn& other) const { return !(*this == other); }
};

// How the polar grid of a plot looks. These settings stay while another grid
// is in use.
struct PlotPolarGridSettings {
    enum class Spacing { Automatic, Custom };

    Spacing radialSpacing = Spacing::Automatic;
    // The distance between circles with custom spacing.
    double radialStep = 1;
    // The calculation that gave it, as typed, such as 1/3. Only for the
    // dialog that edits it: the number is what counts.
    QString radialStepText;
    Spacing angularSpacing = Spacing::Automatic;
    // The angle between rays with custom spacing.
    PlotTurn angularStep = PlotTurn::fraction(1, 12);
    bool circles = true;
    bool rays = true;
    bool radialLabels = true;
    bool angularLabels = true;

    // Labels show only with the lines they label. Their own settings stay
    // while the lines are hidden.
    bool showsRadialLabels() const { return circles && radialLabels; }
    bool showsAngularLabels() const { return rays && angularLabels; }

    // Custom radial spacing that was typed with π, such as 2π/3, as its whole
    // number of π over the second number here, or 0 and 1 for other spacing.
    std::pair<qint64, qint64> radialStepInPi() const;

    static bool validRadialStep(double step);
    // Above zero and at most one full turn.
    static bool validAngularStep(const PlotTurn& step);

    // Only what differs from the defaults is saved. What is missing or
    // invalid gets its default.
    QJsonObject toJson() const;
    static PlotPolarGridSettings fromJson(const QJsonObject& object);

    bool operator==(const PlotPolarGridSettings& other) const
    {
        return radialSpacing == other.radialSpacing && radialStep == other.radialStep
            && radialStepText == other.radialStepText && angularSpacing == other.angularSpacing
            && angularStep == other.angularStep && circles == other.circles && rays == other.rays
            && radialLabels == other.radialLabels && angularLabels == other.angularLabels;
    }
    bool operator!=(const PlotPolarGridSettings& other) const { return !(*this == other); }
};

#endif
