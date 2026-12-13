// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotticks.h"

#include "base/mathdsl.h"
#include "core/settings/settings.h"
#include "base/unicodechars.h"
#include "gui/plots/plotsampler.h"

#include <QLocale>
#include <QVector>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <utility>

namespace {

QString withRadixCharacter(QString number)
{
    if (Settings::instance()->radixCharacter() == ',')
        number.replace(MathDsl::DotSep, MathDsl::CommaSep);
    return number;
}

QString tickLabel(double value, char format, int precision)
{
    return withRadixCharacter(QString::number(value == 0 ? 0 : value, format, precision));
}

// Removes the zeros at the end of the decimals of a number, with a . as its
// radix character.
void removeTrailingZeros(QString& number)
{
    if (!number.contains(MathDsl::DotSep))
        return;
    while (number.endsWith(MathDsl::Dig0))
        number.chop(1);
    if (number.endsWith(MathDsl::DotSep))
        number.chop(1);
}

// Whether a linear axis writes values in plain notation: values of up to
// seven digits at steps that are not tiny.
bool plainNotation(int magnitude, int stepExponent)
{
    return magnitude < 7 && stepExponent >= -6;
}

// The exponent of the first digit of a number.
int decimalExponent(double value)
{
    return int(std::floor(std::log10(value)));
}

// Bounds that lie on a tick up to rounding still show it.
constexpr double positionTolerance = 1e-9;

// A view that rounding left just short of a decade, as after zooming out,
// shows decades like a whole one.
bool withinDecade(double span)
{
    return span < 1 - positionTolerance;
}

// The exponent of a power of ten, in superscript characters. The canvas
// draws them as raised digits of its own font (see ScriptedText).
QString superscriptExponent(int exponent)
{
    QString result;
    if (exponent < 0)
        result += MathDsl::PowNeg;
    for (const QChar digit : QString::number(qAbs(exponent)))
        result += MathDsl::asciiDigitToSuperscript(digit);
    return result;
}

// A coefficient times a power of ten, as in 2.5 × 10³, with no coefficient
// where it is 1, as in 10³, and no power where the exponent is 0, as in 2.5.
QString powerLabel(const QString& coefficient, int exponent)
{
    if (exponent == 0)
        return coefficient;
    const QString power = QStringLiteral("10") + superscriptExponent(exponent);
    if (coefficient == QLatin1String("1"))
        return power;
    // Narrow spaces keep the label short enough for a narrow chart.
    return coefficient + UnicodeChars::NarrowNoBreakSpace + MathDsl::MulCrossOp + UnicodeChars::NarrowNoBreakSpace
        + power;
}

// The label of a tick within a decade, as its coefficient for the shared
// power of ten of the axis, with just enough digits for steps of a power of
// ten with the given exponent. Ticks are whole multiples of such a step, so
// the coefficient is exact at that number of digits, and never zero.
QString coefficientLabel(double value, int sharedExponent, int stepExponent)
{
    const int decimals = qBound(0, sharedExponent - stepExponent, 17);
    QString coefficient = QString::number(value / std::pow(10.0, sharedExponent), 'f', decimals);
    removeTrailingZeros(coefficient);
    return withRadixCharacter(coefficient);
}

// Multiples of each power of ten that get labels, from the sparsest set
// to the densest, with the smallest gap between two of them, in decades.
struct Multiples {
    QVector<int> factors;
    double gap;
};

const QVector<Multiples>& labeledMultiples()
{
    static const QVector<Multiples> sets{
        {{1, 2, 5}, std::log10(2.0)},
        {{1, 2, 3, 4, 5, 6, 7, 8, 9}, std::log10(10.0 / 9)},
    };
    return sets;
}

// Steps between labeled decades, where labels at every decade would be too
// close together.
constexpr int decadeSteps[] = {1, 2, 3, 5, 10, 20, 25, 50, 100};

}

namespace PlotTicks {

double niceStep(double target)
{
    if (!(target > 0))
        return std::numeric_limits<double>::denorm_min();
    const double magnitude = std::pow(10.0, std::floor(std::log10(target)));
    if (magnitude == 0)
        return target;
    const double normalized = target / magnitude;
    const double step = normalized <= 1 ? 1 : normalized <= 2 ? 2 : normalized <= 5 ? 5 : 10;
    return step * magnitude;
}

QString decimalLabel(double value, int decimals)
{
    QString label = QString::number(value, 'f', decimals);
    removeTrailingZeros(label);
    // Rounding can leave the sign of a small number.
    if (label == QLatin1String("-0"))
        label.remove(0, 1);
    return withRadixCharacter(label);
}

StepLabels::StepLabels(double step, double largest, double accuracy)
{
    if (!(step > 0) || !std::isfinite(step) || !(largest > 0) || !std::isfinite(largest))
        return;
    const int stepExponent = decimalExponent(step);
    const int magnitude = decimalExponent(qMax(step, largest));
    // All digits, if the step has only a few.
    constexpr int fewDigits = 6;
    int digits = 1;
    while (digits <= fewDigits && qAbs(QString::number(step, 'e', digits - 1).toDouble() - step) > 1e-12 * step)
        ++digits;
    m_exact = digits <= fewDigits;
    m_decimals = m_exact ? digits - 1 - stepExponent : int(std::ceil(-std::log10(2 * accuracy * step)));
    // A number has no more digits than these.
    m_decimals = qMin(m_decimals, std::numeric_limits<double>::max_digits10 - 1 - magnitude);
    if (plainNotation(magnitude, stepExponent))
        return;
    // The lengths of the largest label. A power of ten is about as wide as
    // four digits.
    constexpr int powerLength = 4;
    const auto withDecimals = [](int whole, int decimals) { return whole + (decimals > 0 ? decimals + 1 : 0); };
    m_scientific = withDecimals(1, magnitude + m_decimals) + powerLength
        < withDecimals(qMax(0, magnitude) + 1, m_decimals);
}

QString StepLabels::label(double value) const
{
    if (value == 0 || !std::isfinite(value))
        return decimalLabel(0, 0);
    if (!m_scientific)
        return decimalLabel(value, qMax(0, m_decimals));
    // The same number of decimals for all values, and at least one digit.
    const QString text
        = QString::number(value, 'e', qBound(0, decimalExponent(qAbs(value)) + m_decimals, 17));
    const qsizetype exponentAt = text.indexOf(QLatin1Char('e'));
    QString coefficient = text.left(exponentAt);
    removeTrailingZeros(coefficient);
    return powerLabel(withRadixCharacter(coefficient), text.mid(exponentAt + 1).toInt());
}

int sharedExponent(double minimum, double maximum)
{
    const double span = maximum - minimum;
    if (!std::isfinite(minimum) || !std::isfinite(maximum) || !(span > 0) || !withinDecade(span))
        return 0;
    return int(std::lround((minimum + maximum) / 2));
}

QString multiplierLabel(int exponent)
{
    return exponent == 0 ? QString() : MathDsl::MulCrossOp + QStringLiteral("10") + superscriptExponent(exponent);
}

QList<PlotTick> linear(double minimum, double maximum, int count)
{
    const double span = maximum - minimum;
    if (!std::isfinite(span) || !(span > 0) || count < 1)
        return {};
    const double step = qMax(niceStep(span / count), PlotSampler::coordinateSpacing(minimum, maximum));
    if (!std::isfinite(step) || step <= 0)
        return {};
    const double farthest = qMax(qAbs(minimum), qAbs(maximum));
    const int stepExponent = decimalExponent(step);
    const int magnitude = decimalExponent(farthest);
    const bool fixed = plainNotation(magnitude, stepExponent);
    const int precision = fixed ? qMax(0, -stepExponent)
                                : qBound(1, magnitude - stepExponent + 1, std::numeric_limits<double>::max_digits10);
    const double first = std::ceil(minimum / step);
    QList<PlotTick> result;
    for (qint64 i = 0; i <= qint64(count) + 1; ++i) {
        const double value = (first + i) * step;
        if (value > maximum)
            break;
        if (value < minimum || (!result.isEmpty() && value <= result.constLast().position))
            continue;
        QString label = tickLabel(value, fixed ? 'f' : 'g', precision);
        if (!result.isEmpty() && label == result.constLast().label) {
            result.last().label = tickLabel(result.constLast().value, 'g', QLocale::FloatingPointShortest);
            label = tickLabel(value, 'g', QLocale::FloatingPointShortest);
        }
        result.append({value, value, std::move(label)});
    }
    return result;
}

QList<PlotTick> logarithmic(double minimum, double maximum, double lengthPx, double labelPx, double linePx)
{
    const double span = maximum - minimum;
    // Views never span more than a few dozen decades. Others have no ticks
    // that could show.
    if (!std::isfinite(minimum) || !std::isfinite(maximum) || !(span > 0) || span > 1000 || !(lengthPx > 0))
        return {};
    const double pxPerDecade = lengthPx / span;
    if (withinDecade(span)) {
        // Within a decade, the scale is close to linear. Steps that would
        // leave a single label, or two labels too close to show both, get
        // smaller, so that the axis shows a scale.
        const double low = PlotAxis::inverse(PlotScale::Log10, minimum);
        const double high = PlotAxis::inverse(PlotScale::Log10, maximum);
        const int count = qMax(2, int(lengthPx / labelPx));
        const double neededPx = qMin(labelPx, lengthPx / 2);
        QList<PlotTick> result;
        for (int steps = count; steps <= count + 8; ++steps) {
            QList<PlotTick> ticks = linear(low, high, steps);
            for (PlotTick& tick : ticks)
                tick.position = PlotAxis::forward(PlotScale::Log10, tick.value);
            ticks.erase(std::unique(ticks.begin(), ticks.end(), [](const PlotTick& a, const PlotTick& b) {
                return a.position == b.position;
            }), ticks.end());
            const bool spread = ticks.size() >= 2
                && (ticks.constLast().position - ticks.constFirst().position) * pxPerDecade >= neededPx;
            if (spread || result.size() < 2)
                result = std::move(ticks);
            if (spread)
                break;
        }
        // Coefficients of one power of ten for the whole axis, with the
        // digits the steps need.
        const double step = result.size() >= 2 ? result.at(1).value - result.at(0).value : high - low;
        const int stepExponent = int(std::floor(std::log10(step) + positionTolerance));
        const int shared = sharedExponent(minimum, maximum);
        for (PlotTick& tick : result)
            tick.label = coefficientLabel(tick.value, shared, stepExponent);
        return result;
    }

    const int first = int(std::ceil(minimum - positionTolerance));
    const int last = int(std::floor(maximum + positionTolerance));
    const auto inView = [&](double position) {
        return position >= minimum - positionTolerance && position <= maximum + positionTolerance;
    };
    // The densest labels that keep their distance. Where that leaves fewer
    // than two in the view, take denser ones.
    int decadeStep = 1;
    const Multiples* multiples = nullptr;
    const auto labelCount = [&]() {
        int count = 0;
        for (int exponent = first - 1; exponent <= last; ++exponent) {
            if (multiples) {
                for (int factor : multiples->factors)
                    count += inView(exponent + std::log10(double(factor)));
            } else if (exponent % decadeStep == 0) {
                count += inView(exponent);
            }
        }
        return count;
    };
    for (const Multiples& set : labeledMultiples()) {
        if (pxPerDecade * set.gap >= labelPx)
            multiples = &set;
    }
    if (!multiples) {
        int index = 0;
        while (index + 1 < int(std::size(decadeSteps)) && decadeSteps[index] * pxPerDecade < labelPx)
            ++index;
        for (; index >= 0; --index) {
            decadeStep = decadeSteps[index];
            if (labelCount() >= 2)
                break;
        }
        decadeStep = decadeSteps[qMax(0, index)];
        if (index < 0) {
            for (const Multiples& set : labeledMultiples()) {
                multiples = &set;
                if (labelCount() >= 2)
                    break;
            }
        }
    }

    const bool decadeLines = pxPerDecade >= linePx;
    const bool minorLines = pxPerDecade * std::log10(10.0 / 9) >= linePx;
    QList<PlotTick> result;
    for (int exponent = first - 1; exponent <= last; ++exponent) {
        const double power = std::pow(10.0, exponent);
        for (int factor = 1; factor <= 9; ++factor) {
            const double position = factor == 1 ? double(exponent) : exponent + std::log10(double(factor));
            if (!inView(position))
                continue;
            const double value = factor * power;
            const bool labeled = multiples ? multiples->factors.contains(factor)
                                           : factor == 1 && exponent % decadeStep == 0;
            if (labeled)
                result.append({value, position, powerLabel(QString::number(factor), exponent)});
            else if (factor == 1 ? decadeLines : minorLines)
                result.append({value, position, {}, factor != 1});
        }
    }
    return result;
}

}
