// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotpolargridsettings.h"

#include "base/anglemode.h"
#include "base/mathdsl.h"
#include "base/regexpatterns.h"
#include "base/unicodechars.h"
#include "gui/plots/plotparametric.h"
#include "gui/plots/plotpolar.h"
#include "gui/plots/plotsampler.h"
#include "math/hmath.h"
#include "math/quantity.h"

#include <cmath>
#include <limits>
#include <numeric>
#include <utility>

namespace {

const QString& customName()
{
    static const QString name = QStringLiteral("custom");
    return name;
}

double toDouble(const HNumber& number)
{
    return PlotSampler::valueOf(Quantity(number));
}

HNumber wholeNumber(qint64 number)
{
    return HNumber(QByteArray::number(number).constData());
}

HNumber fullTurn(char angleUnit)
{
    switch (angleUnit) {
    case AngleMode::Degree:
    case AngleMode::Gradian:
    case AngleMode::Turn:
    case AngleMode::Revolution:
        return HNumber(int(PlotParametric::fullTurn(angleUnit).upper));
    default:
        return HNumber(2) * HMath::pi();
    }
}

}

PlotTurn PlotTurn::fraction(qint64 numerator, qint64 denominator)
{
    if (denominator <= 0)
        return approximate(std::numeric_limits<double>::quiet_NaN());
    const qint64 divisor = qMax<qint64>(1, std::gcd(numerator, denominator));
    numerator /= divisor;
    denominator /= divisor;
    const double value = double(numerator) / double(denominator);
    return denominator <= maxDenominator ? PlotTurn{numerator, denominator, value} : approximate(value);
}

PlotTurn PlotTurn::approximate(double turns)
{
    return {0, 0, turns};
}

PlotTurn PlotTurn::fromAngle(const HNumber& angle, char angleUnit)
{
    const HNumber turns = angle / fullTurn(angleUnit);
    const double value = toDouble(turns);
    if (!std::isfinite(value) || !(value > 0) || value > double(maxDenominator))
        return approximate(value);
    // The terms of the continued fraction of the angle give the fractions
    // closest to it. One of them is the angle itself where the next term
    // would be so large that only rounding can explain it.
    const HNumber largestRest("1e-20");
    HNumber rest = turns;
    qint64 numerators[]{0, 1};
    qint64 denominators[]{1, 0};
    for (;;) {
        const HNumber whole = HMath::floor(rest);
        const double term = toDouble(whole);
        // Rounds up where the sizes come close to the limit.
        if (!(term * double(denominators[1]) + double(denominators[0]) <= double(maxDenominator))
            || !(term * double(numerators[1]) + double(numerators[0]) <= double(maxDenominator))) {
            return approximate(value);
        }
        const qint64 numerator = qint64(term) * numerators[1] + numerators[0];
        const qint64 denominator = qint64(term) * denominators[1] + denominators[0];
        numerators[0] = std::exchange(numerators[1], numerator);
        denominators[0] = std::exchange(denominators[1], denominator);
        const HNumber error = HMath::abs(turns * wholeNumber(denominator) - wholeNumber(numerator));
        if (numerator > 0 && error * wholeNumber(denominator) < largestRest)
            return fraction(numerator, denominator);
        rest = rest - whole;
        if (rest.isZero())
            return approximate(value);
        rest = HNumber(1) / rest;
    }
}

PlotTurn PlotTurn::multipliedBy(qint64 factor) const
{
    if (exact() && qAbs(double(numerator) * double(factor)) < 9e18)
        return fraction(numerator * factor, denominator);
    return approximate(value * double(factor));
}

double PlotTurn::inUnit(char angleUnit) const
{
    const double turn = PlotParametric::fullTurn(angleUnit).upper;
    return exact() ? turn * double(numerator) / double(denominator) : turn * value;
}

std::pair<double, double> PlotTurn::cosSin() const
{
    if (!exact() || qAbs(numerator) > 4 * maxDenominator)
        return PlotPolar::cosSin(value, AngleMode::Turn);
    // Take away the nearest whole quarter turns, exactly, so that the rest
    // is at most an eighth of a turn.
    const qint64 quarters = qint64(std::floor((4 * double(numerator)) / double(denominator) + 0.5));
    const double rest = double(4 * numerator - quarters * denominator) / (4 * double(denominator));
    const auto [cosine, sine] = PlotPolar::cosSin(rest, AngleMode::Turn);
    switch ((quarters % 4 + 4) % 4) {
    case 1:
        return {0.0 - sine, cosine};
    case 2:
        return {0.0 - cosine, 0.0 - sine};
    case 3:
        return {sine, 0.0 - cosine};
    default:
        return {cosine, sine};
    }
}

std::pair<qint64, qint64> PlotPolarGridSettings::radialStepInPi() const
{
    // The text says that π is meant, and the number which part of it. A
    // decimal that is only close to it, as 3.14159, is no part of π.
    const QString text = UnicodeChars::normalizePiAliasesToPi(radialStepText.section(MathDsl::CommentSep, 0, 0));
    if (radialSpacing != Spacing::Custom
        || (!text.contains(UnicodeChars::Pi) && !text.contains(RegExpPatterns::piAliasFactor()))) {
        return {0, 1};
    }
    constexpr qint64 largestDenominator = 1000;
    constexpr double largestNumerator = 1000;
    static const double pi = std::acos(-1.0);
    for (qint64 denominator = 1; denominator <= largestDenominator; ++denominator) {
        const double numerator = std::round(radialStep / pi * double(denominator));
        if (numerator >= 1 && numerator <= largestNumerator
            && std::abs(numerator * pi / double(denominator) - radialStep)
                <= 4 * std::numeric_limits<double>::epsilon() * radialStep) {
            return {qint64(numerator), denominator};
        }
    }
    return {0, 1};
}

bool PlotPolarGridSettings::validRadialStep(double step)
{
    return std::isfinite(step) && step > 0;
}

bool PlotPolarGridSettings::validAngularStep(const PlotTurn& step)
{
    return std::isfinite(step.value) && step.value > 0 && step.value <= 1;
}

QJsonObject PlotPolarGridSettings::toJson() const
{
    const PlotPolarGridSettings defaults;
    QJsonObject object;
    if (radialSpacing == Spacing::Custom)
        object.insert(QStringLiteral("radialSpacing"), customName());
    if (radialStep != defaults.radialStep)
        object.insert(QStringLiteral("radialStep"), radialStep);
    if (!radialStepText.isEmpty())
        object.insert(QStringLiteral("radialStepText"), radialStepText);
    if (angularSpacing == Spacing::Custom)
        object.insert(QStringLiteral("angularSpacing"), customName());
    if (angularStep != defaults.angularStep) {
        // In turns, and as an exact fraction where it is one.
        object.insert(QStringLiteral("angularStep"), angularStep.value);
        if (angularStep.exact()) {
            object.insert(QStringLiteral("angularStepNumerator"), angularStep.numerator);
            object.insert(QStringLiteral("angularStepDenominator"), angularStep.denominator);
        }
    }
    for (const auto& [key, shown] : {std::pair("circles", circles), std::pair("rays", rays),
                                     std::pair("radialLabels", radialLabels),
                                     std::pair("angularLabels", angularLabels)}) {
        if (!shown)
            object.insert(QLatin1String(key), false);
    }
    return object;
}

PlotPolarGridSettings PlotPolarGridSettings::fromJson(const QJsonObject& object)
{
    PlotPolarGridSettings settings;
    // A saved number, NaN for one that is no number, or the default.
    const auto number = [&object](const QString& key, double fallback) {
        const QJsonValue value = object.value(key);
        return value.isUndefined() ? fallback : value.toDouble(std::numeric_limits<double>::quiet_NaN());
    };
    // Custom spacing with a step that does not work is automatic.
    const double radialStep = number(QStringLiteral("radialStep"), settings.radialStep);
    if (validRadialStep(radialStep)) {
        settings.radialStep = radialStep;
        settings.radialStepText = object.value(QStringLiteral("radialStepText")).toString();
        if (object.value(QStringLiteral("radialSpacing")).toString() == customName())
            settings.radialSpacing = Spacing::Custom;
    }

    PlotTurn angularStep = settings.angularStep;
    const qint64 numerator = object.value(QStringLiteral("angularStepNumerator")).toInteger();
    const qint64 denominator = object.value(QStringLiteral("angularStepDenominator")).toInteger();
    if (numerator > 0 && numerator <= denominator && denominator <= PlotTurn::maxDenominator)
        angularStep = PlotTurn::fraction(numerator, denominator);
    else if (object.contains(QStringLiteral("angularStep")))
        angularStep = PlotTurn::approximate(number(QStringLiteral("angularStep"), 0));
    if (validAngularStep(angularStep)) {
        settings.angularStep = angularStep;
        if (object.value(QStringLiteral("angularSpacing")).toString() == customName())
            settings.angularSpacing = Spacing::Custom;
    }

    settings.circles = object.value(QStringLiteral("circles")).toBool(true);
    settings.rays = object.value(QStringLiteral("rays")).toBool(true);
    settings.radialLabels = object.value(QStringLiteral("radialLabels")).toBool(true);
    settings.angularLabels = object.value(QStringLiteral("angularLabels")).toBool(true);
    return settings;
}
