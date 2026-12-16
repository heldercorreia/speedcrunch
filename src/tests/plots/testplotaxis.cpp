// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "base/mathdsl.h"
#include "core/settings/settings.h"
#include "base/unicodechars.h"
#include "gui/plots/plotaxis.h"
#include "gui/plots/plotticks.h"
#include "tests/offscreenplatform.h"

#include <QApplication>
#include <QRandomGenerator>
#include <QSet>
#include <QTest>

#include <cmath>
#include <limits>

namespace {

constexpr double undefined = std::numeric_limits<double>::quiet_NaN();
constexpr double infinity = std::numeric_limits<double>::infinity();

using PlotAxis::BoundsError;
using PlotAxis::Bounds;

bool valid(PlotScale scale, const Bounds& bounds)
{
    return PlotAxis::checkBounds(scale, bounds.minimum, bounds.maximum) == BoundsError::None;
}

double span(PlotScale scale, const Bounds& bounds)
{
    return PlotAxis::forward(scale, bounds.maximum) - PlotAxis::forward(scale, bounds.minimum);
}

// A label with its superscript exponent written after ^, as in 2.5 × 10^3.
QString plainLabel(const QString& label)
{
    QString result;
    bool exponent = false;
    for (const QChar c : label) {
        if (MathDsl::isSuperscriptPowerChar(c)) {
            if (!exponent)
                result += QLatin1Char('^');
            exponent = true;
            result += c == MathDsl::PowNeg ? QLatin1Char('-') : MathDsl::superscriptDigitToAscii(c);
        } else {
            exponent = false;
            result += c == UnicodeChars::NarrowNoBreakSpace ? QLatin1Char(' ') : c;
        }
    }
    return result;
}

// The value a label shows, or NaN if it is not a number.
double labelValue(const QString& label)
{
    QString text = plainLabel(label).replace(QLatin1Char(','), QLatin1Char('.'));
    const qsizetype power = text.indexOf(QLatin1String("10^"));
    if (power >= 0) {
        QString coefficient = text.left(power).remove(QString(MathDsl::MulCrossOp)).trimmed();
        if (coefficient.isEmpty())
            coefficient = QStringLiteral("1");
        text = coefficient + QLatin1Char('e') + text.mid(power + 3);
    }
    bool ok = false;
    const double value = text.toDouble(&ok);
    return ok ? value : undefined;
}

QStringList labelsOf(const QList<PlotTick>& ticks)
{
    QStringList labels;
    for (const PlotTick& tick : ticks) {
        if (!tick.label.isEmpty())
            labels.append(plainLabel(tick.label));
    }
    return labels;
}

QList<PlotTick> labeled(const QList<PlotTick>& ticks)
{
    QList<PlotTick> result;
    for (const PlotTick& tick : ticks) {
        if (!tick.label.isEmpty())
            result.append(tick);
    }
    return result;
}

} // namespace

Q_DECLARE_METATYPE(PlotScale)
Q_DECLARE_METATYPE(PlotRange)

class TestPlotAxis : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void transforms_round_trip();
    void logarithmic_axes_show_only_positive_values();
    void limits_follow_the_scale();
    void bounds_suit_their_scale_data();
    void bounds_suit_their_scale();
    void smallest_spans_apply_at_all_coordinates();
    void ticks_keep_distinct_labels_at_small_spans();
    void views_stay_within_limits();
    void zoom_keeps_the_anchor_in_place();
    void zoom_stops_at_the_span_limits();
    void zoom_keeps_the_anchor_at_the_smallest_span();
    void narrowest_views_survive_original_coordinates();
    void zoom_reverses_away_from_limits();
    void pan_multiplies_logarithmic_bounds();
    void pan_stops_at_the_coordinate_limits();
    void scale_changes_keep_or_fit_bounds_data();
    void scale_changes_keep_or_fit_bounds();
    void scale_changes_never_give_invalid_bounds();
    void equal_axes_need_the_same_scale();
    void equal_viewports_expand_the_required_axis_data();
    void equal_viewports_expand_the_required_axis();
    void equal_viewports_keep_the_edited_axis();
    void equal_viewports_preserve_the_scale_on_resize();
    void equal_viewports_respect_limits();
    void equal_viewports_reject_invalid_geometry();
    void linear_ticks_stay_as_before();
    void logarithmic_ticks_mark_each_decade_evenly();
    void logarithmic_ticks_add_minor_lines_where_there_is_room();
    void logarithmic_ticks_skip_decades_where_labels_would_overlap();
    void logarithmic_ticks_label_multiples_where_there_is_room();
    void logarithmic_ticks_within_a_decade();
    void logarithmic_labels_use_powers_of_ten();
    void logarithmic_ticks_stay_above_zero();
    void logarithmic_labels_stay_distinct_near_the_limits();
    void logarithmic_labels_share_a_power_of_ten_within_a_decade();
    void shared_powers_of_ten_match_every_tick();
    void labels_keep_their_notation_for_any_result_format();
};

void TestPlotAxis::initTestCase()
{
    Settings::instance()->setRadixCharacter('.');
}

void TestPlotAxis::transforms_round_trip()
{
    for (double value : {-1e100, -3.5, -1e-100, 0.0, 1e-100, 2.5, 1e100})
        QCOMPARE(PlotAxis::inverse(PlotScale::Linear, PlotAxis::forward(PlotScale::Linear, value)), value);
    QCOMPARE(PlotAxis::forward(PlotScale::Log10, 1e-100), -100.0);
    QCOMPARE(PlotAxis::forward(PlotScale::Log10, 0.01), -2.0);
    QCOMPARE(PlotAxis::forward(PlotScale::Log10, 1.0), 0.0);
    QCOMPARE(PlotAxis::forward(PlotScale::Log10, 1e100), 100.0);
    QCOMPARE(PlotAxis::inverse(PlotScale::Log10, -2), 0.01);
    QCOMPARE(PlotAxis::inverse(PlotScale::Log10, 100), 1e100);
    QRandomGenerator random(7);
    for (int k = 0; k < 2000; ++k) {
        const double exponent = random.bounded(200.0) - 100;
        const double value = std::pow(10.0, exponent) * (1 + random.bounded(9.0));
        const double back = PlotAxis::inverse(PlotScale::Log10, PlotAxis::forward(PlotScale::Log10, value));
        QVERIFY2(qAbs(back / value - 1) < 1e-13, qPrintable(QString::number(value, 'g', 17)));
        const double transformed = PlotAxis::forward(PlotScale::Log10, value);
        QVERIFY(qAbs(PlotAxis::forward(PlotScale::Log10, PlotAxis::inverse(PlotScale::Log10, transformed)) - transformed)
                < 1e-13);
    }
}

void TestPlotAxis::logarithmic_axes_show_only_positive_values()
{
    for (double value : {0.0, -0.0, -1e-300, -1.0, -infinity, undefined})
        QVERIFY(std::isnan(PlotAxis::forward(PlotScale::Log10, value)));
    QCOMPARE(PlotAxis::forward(PlotScale::Log10, infinity), infinity);
    QVERIFY(std::isfinite(PlotAxis::forward(PlotScale::Log10, std::numeric_limits<double>::denorm_min())));
    for (double value : {0.0, -1.0, infinity, -infinity, undefined})
        QVERIFY(!PlotAxis::representable(PlotScale::Log10, value));
    QVERIFY(PlotAxis::representable(PlotScale::Log10, 1e-300));
    QVERIFY(PlotAxis::representable(PlotScale::Linear, 0));
    QVERIFY(PlotAxis::representable(PlotScale::Linear, -1));
    QVERIFY(!PlotAxis::representable(PlotScale::Linear, infinity));
    QVERIFY(!PlotAxis::representable(PlotScale::Linear, undefined));
}

void TestPlotAxis::limits_follow_the_scale()
{
    const PlotAxis::Limits& linear = PlotAxis::limits(PlotScale::Linear);
    QCOMPARE(linear.lowest, -100.0);
    QCOMPARE(linear.highest, 100.0);
    QCOMPARE(linear.minimumSpan, 0.02);
    QCOMPARE(linear.maximumSpan, 200.0);
    QCOMPARE(linear.highestCoordinate, linear.highest);
    QCOMPARE(linear.lowestCoordinate, linear.lowest);
    const PlotAxis::Limits& log = PlotAxis::limits(PlotScale::Log10);
    QCOMPARE(log.minimumSpan, 0.01);
    QCOMPARE(log.maximumSpan, 12.0);
    QCOMPARE(log.lowest, -100.0);
    QCOMPARE(log.highest, 100.0);
    QCOMPARE(log.lowestCoordinate, 1e-100);
    QCOMPARE(log.highestCoordinate, 1e100);
    // The narrowest views leave the sampler enough distinct coordinates.
    for (const PlotAxis::Limits* limits : {&linear, &log}) {
        const double start = limits->highest - limits->minimumSpan;
        QVERIFY(limits->minimumSpan > 1000 * PlotAxis::samplingSpan(*limits, start, limits->highest));
        QVERIFY(limits->minimumSpan > 1000 * PlotAxis::samplingSpan(*limits, limits->lowest, -start));
    }
    // The original coordinate limits are the transformed ones.
    QCOMPARE(PlotAxis::forward(PlotScale::Log10, log.lowestCoordinate), log.lowest);
    QCOMPARE(PlotAxis::forward(PlotScale::Log10, log.highestCoordinate), log.highest);
    QCOMPARE(PlotAxis::defaultBounds(PlotScale::Linear), (Bounds{-10, 10}));
    QCOMPARE(PlotAxis::defaultBounds(PlotScale::Log10), (Bounds{0.01, 100}));
    QVERIFY(PlotAxis::defaultRange({}) == PlotRange{});
    const PlotRange logLog = PlotAxis::defaultRange({PlotScale::Log10, PlotScale::Log10});
    QVERIFY((logLog == PlotRange{0.01, 100, 0.01, 100}));
    const PlotRange mixed = PlotAxis::defaultRange({PlotScale::Linear, PlotScale::Log10});
    QVERIFY((mixed == PlotRange{-10, 10, 0.01, 100}));
}

void TestPlotAxis::bounds_suit_their_scale_data()
{
    QTest::addColumn<PlotScale>("scale");
    QTest::addColumn<double>("minimum");
    QTest::addColumn<double>("maximum");
    QTest::addColumn<int>("error");
    const auto row = [](const char* name, PlotScale scale, double minimum, double maximum, BoundsError error) {
        QTest::newRow(name) << scale << minimum << maximum << int(error);
    };
    const PlotScale linear = PlotScale::Linear;
    const PlotScale log = PlotScale::Log10;
    row("linear default", linear, -10, 10, BoundsError::None);
    row("linear widest", linear, PlotAxis::linearLimits.lowest, PlotAxis::linearLimits.highest, BoundsError::None);
    row("linear narrowest", linear, -0.01, 0.01, BoundsError::None);
    row("linear narrowest from zero", linear, 0, 0.02, BoundsError::None);
    // The difference of these bounds rounds to just below 0.02.
    row("linear narrowest, rounded", linear, 5, 5.02, BoundsError::None);
    row("linear narrowest at the limits", linear, 99.98, 100, BoundsError::None);
    row("linear narrowest below zero", linear, -100, -99.98, BoundsError::None);
    row("linear just too narrow", linear, -0.01, 0.0099999999, BoundsError::TooNarrow);
    row("linear too narrow at the limit", linear, 99.9800000001, 100, BoundsError::TooNarrow);
    row("linear microscopic", linear, 0, 1e-12, BoundsError::TooNarrow);
    row("linear too narrow", linear, 99, std::nextafter(99, infinity), BoundsError::TooNarrow);
    row("linear equal bounds", linear, 0, 0, BoundsError::NotIncreasing);
    row("linear reversed", linear, 10, -10, BoundsError::NotIncreasing);
    row("linear below the limit", linear, std::nextafter(-100.0, -infinity), 0, BoundsError::OutOfRange);
    row("linear above the limit", linear, 0, std::nextafter(100.0, infinity), BoundsError::OutOfRange);
    row("linear far past the limit", linear, 1e12, 1e12 + 1, BoundsError::OutOfRange);
    row("linear largest", linear, -std::numeric_limits<double>::max(), std::numeric_limits<double>::max(),
        BoundsError::OutOfRange);
    row("linear infinite", linear, -infinity, 0, BoundsError::NotFinite);
    row("linear undefined", linear, 0, undefined, BoundsError::NotFinite);
    row("log default", log, 0.01, 100, BoundsError::None);
    row("log widest", log, 1e-6, 1e6, BoundsError::None);
    row("log 8 decades", log, 1e-4, 1e4, BoundsError::None);
    row("log 0.1 decades", log, 0.891251, 1.122018, BoundsError::None);
    row("log narrowest", log, std::pow(10.0, -0.005), std::pow(10.0, 0.005), BoundsError::None);
    row("log narrowest, typed", log, 1, 1.023293, BoundsError::None);
    row("log narrowest at the lowest", log, 1e-100, std::pow(10.0, -99.99), BoundsError::None);
    row("log narrowest at the highest", log, std::pow(10.0, 99.99), 1e100, BoundsError::None);
    row("log just too narrow", log, 1, 1.02329, BoundsError::TooNarrow);
    row("log lowest", log, 1e-100, 1e-98, BoundsError::None);
    row("log highest", log, 1e98, 1e100, BoundsError::None);
    row("log close to one", log, 1, 1.000000000001, BoundsError::TooNarrow);
    row("log too narrow near zero decades", log, 1, std::nextafter(1.0, infinity), BoundsError::TooNarrow);
    row("log transform collapses", log, 1e99, std::nextafter(1e99, infinity), BoundsError::TooNarrow);
    row("log reversed", log, 100, 0.01, BoundsError::NotIncreasing);
    row("log too wide", log, 1e-6, 1.1e6, BoundsError::TooWide);
    row("log zero", log, 0, 10, BoundsError::NotPositive);
    row("log negative", log, -10, 10, BoundsError::NotPositive);
    row("log negative maximum", log, -10, -1, BoundsError::NotPositive);
    row("log below the limit", log, 9e-101, 1e-99, BoundsError::OutOfRange);
    row("log above the limit", log, 1e99, 1.1e100, BoundsError::OutOfRange);
    row("log infinite", log, 1, infinity, BoundsError::NotFinite);
    row("log undefined", log, undefined, 1, BoundsError::NotFinite);
}

void TestPlotAxis::bounds_suit_their_scale()
{
    QFETCH(PlotScale, scale);
    QFETCH(double, minimum);
    QFETCH(double, maximum);
    QFETCH(int, error);
    QCOMPARE(int(PlotAxis::checkBounds(scale, minimum, maximum)), error);
    if (scale == PlotScale::Linear)
        QCOMPARE(PlotRange::validAxis(minimum, maximum), error == int(BoundsError::None));
}

void TestPlotAxis::smallest_spans_apply_at_all_coordinates()
{
    struct Range {
        PlotScale scale;
        double center;
        double halfSpan;
    };
    for (const Range& view : {Range{PlotScale::Linear, 0, 0.5}, Range{PlotScale::Linear, 1, 0.5},
                             Range{PlotScale::Linear, 99, 0.5}, Range{PlotScale::Log10, 1, 0.5},
                             Range{PlotScale::Log10, 1e-99, 5e-100}, Range{PlotScale::Log10, 1e99, 5e98}}) {
        double halfSpan = view.halfSpan;
        QVERIFY(valid(view.scale, {view.center - halfSpan, view.center + halfSpan}));
        do {
            halfSpan *= 0.5;
        } while (valid(view.scale, {view.center - halfSpan, view.center + halfSpan}));
        QCOMPARE(PlotAxis::checkBounds(view.scale, view.center - halfSpan, view.center + halfSpan),
                 BoundsError::TooNarrow);
        const auto& limits = PlotAxis::limits(view.scale);
        const double low = PlotAxis::forward(view.scale, view.center - halfSpan);
        const double high = PlotAxis::forward(view.scale, view.center + halfSpan);
        QVERIFY(high - low < limits.minimumSpan && high - low > limits.minimumSpan / 3);
    }
}

void TestPlotAxis::ticks_keep_distinct_labels_at_small_spans()
{
    const double subnormal = std::numeric_limits<double>::denorm_min();
    const QList<Bounds> ranges{{0.999998, 1.000002}, {-2e-6, 2e-6}, {0, 1e-12}, {-1e-12, 1e-12},
                               {1e-20, 2e-20}, {1e12, 1e12 + 1}, {0, subnormal * 4096}};
    for (const Bounds& bounds : ranges) {
        const auto ticks = PlotTicks::linear(bounds.minimum, bounds.maximum, 8);
        QVERIFY(ticks.size() >= 2);
        double last = -infinity;
        for (const PlotTick& tick : ticks) {
            QVERIFY(tick.position >= bounds.minimum && tick.position <= bounds.maximum);
            const double printed = labelValue(tick.label);
            QVERIFY(printed > last);
            last = printed;
        }
    }
    for (double start : {0.0, 99.0}) {
        const auto ticks = PlotTicks::logarithmic(start, start + 1e-10, 700, 75, 3);
        QVERIFY(ticks.size() >= 2);
        for (qsizetype i = 1; i < ticks.size(); ++i) {
            QVERIFY(ticks.at(i - 1).position < ticks.at(i).position);
            QVERIFY(labelValue(ticks.at(i - 1).label) < labelValue(ticks.at(i).label));
        }
    }
}

void TestPlotAxis::views_stay_within_limits()
{
    for (PlotScale scale : {PlotScale::Linear, PlotScale::Log10}) {
        const PlotAxis::Limits& limits = PlotAxis::limits(scale);
        // Too narrow grows around its middle.
        double low = 3;
        double high = 3;
        PlotAxis::constrain(limits, low, high);
        QCOMPARE(PlotAxis::checkTransformedBounds(limits, low, high), BoundsError::None);
        QVERIFY(qAbs((low + high) / 2 - 3) < 1e-12);
        // Rounding near a limit never collapses the view.
        low = 99.99;
        high = std::nextafter(low, 200.0);
        PlotAxis::constrain(limits, low, high);
        QCOMPARE(PlotAxis::checkTransformedBounds(limits, low, high), BoundsError::None);
        QVERIFY(low >= limits.lowest && high <= limits.highest);
        // Too wide shrinks to the widest view.
        low = -50;
        high = 120;
        PlotAxis::constrain(limits, low, high);
        QVERIFY(high - low <= limits.maximumSpan);
        QVERIFY(low >= limits.lowest && high <= limits.highest);
        // Past a coordinate limit moves back and keeps its span.
        const double width = limits.highest / 16;
        low = limits.highest - width / 2;
        high = limits.highest + width / 2;
        PlotAxis::constrain(limits, low, high);
        QCOMPARE(high, limits.highest);
        QVERIFY(qAbs((high - low) / width - 1) < 1e-12);
        low = limits.lowest - 2 * width;
        high = limits.lowest - width;
        PlotAxis::constrain(limits, low, high);
        QCOMPARE(low, limits.lowest);
        QVERIFY(qAbs((high - low) / width - 1) < 1e-12);
        // Bounds that are not finite fall back to a valid view.
        low = undefined;
        high = 1;
        PlotAxis::constrain(limits, low, high);
        QVERIFY(std::isfinite(low) && std::isfinite(high));
        QCOMPARE(PlotAxis::checkTransformedBounds(limits, low, high), BoundsError::None);
    }
    // Even when the input span overflows, the constrained range is finite.
    double low = -std::numeric_limits<double>::max();
    double high = std::numeric_limits<double>::max();
    PlotAxis::constrain(PlotAxis::linearLimits, low, high);
    QCOMPARE(low, PlotAxis::linearLimits.lowest);
    QCOMPARE(high, PlotAxis::linearLimits.highest);
    // The widest logarithmic view keeps its middle.
    low = -20;
    high = 0;
    PlotAxis::constrain(PlotAxis::logLimits, low, high);
    QCOMPARE(low, -16.0);
    QCOMPARE(high, -4.0);
}

void TestPlotAxis::zoom_keeps_the_anchor_in_place()
{
    for (PlotScale scale : {PlotScale::Linear, PlotScale::Log10}) {
        const PlotAxis::Limits& limits = PlotAxis::limits(scale);
        for (double fraction : {0.0, 0.25, 0.5, 0.9, 1.0}) {
            for (double factor : {0.8, 1.25}) {
                double low = -1.5;
                double high = 2.5;
                const double anchor = low + (high - low) * fraction;
                QVERIFY(PlotAxis::zoom(limits, low, high, fraction, factor));
                QVERIFY(qAbs(low + (high - low) * fraction - anchor) < 1e-12);
                QVERIFY(qAbs((high - low) - 4 * factor) < 1e-12);
            }
        }
    }
    // On a logarithmic axis, the original coordinate under the anchor stays,
    // and the bounds keep their ratio to it.
    double low = PlotAxis::forward(PlotScale::Log10, 0.01);
    double high = PlotAxis::forward(PlotScale::Log10, 100);
    const double fraction = (std::log10(5.0) - low) / (high - low);
    QVERIFY(PlotAxis::zoom(PlotAxis::logLimits, low, high, fraction, 0.5));
    QVERIFY(qAbs(PlotAxis::inverse(PlotScale::Log10, low + (high - low) * fraction) - 5) < 1e-12);
    QVERIFY(qAbs((high - low) - 2) < 1e-12);
}

void TestPlotAxis::zoom_stops_at_the_span_limits()
{
    for (PlotScale scale : {PlotScale::Linear, PlotScale::Log10}) {
        const PlotAxis::Limits& limits = PlotAxis::limits(scale);
        double low = 1;
        double high = 2;
        // Repeated zooming in stops at the narrowest view, around the anchor.
        for (int k = 0; k < 200; ++k)
            PlotAxis::zoom(limits, low, high, 0.3, 0.8);
        QVERIFY(qAbs(high - low - limits.minimumSpan) < 1e-12);
        QVERIFY(qAbs(low + (high - low) * 0.3 - 1.3) < 1e-12);
        const double narrowLow = low;
        const double narrowHigh = high;
        for (int k = 0; k < 20; ++k)
            QVERIFY(!PlotAxis::zoom(limits, low, high, 0.3, 0.8));
        QVERIFY(low == narrowLow && high == narrowHigh);
        // Repeated zooming out stops at the widest view, within the limits.
        for (int k = 0; k < 4000; ++k) {
            PlotAxis::zoom(limits, low, high, 0.3, 1.25);
            PlotAxis::constrain(limits, low, high);
            QVERIFY(low >= limits.lowest && high <= limits.highest);
            QVERIFY(high - low <= limits.maximumSpan);
        }
        QCOMPARE(high - low, limits.maximumSpan);
        const double wideLow = low;
        const double wideHigh = high;
        for (int k = 0; k < 20; ++k)
            QVERIFY(!PlotAxis::zoom(limits, low, high, 0.3, 1.25));
        QVERIFY(low == wideLow && high == wideHigh);
    }
}

void TestPlotAxis::zoom_keeps_the_anchor_at_the_smallest_span()
{
    for (PlotScale scale : {PlotScale::Linear, PlotScale::Log10}) {
        const PlotAxis::Limits& limits = PlotAxis::limits(scale);
        for (double start : {-100.0, -10.0, -4.9, -0.3, 0.0, 7.7, 63.1, 90.0}) {
            for (double fraction : {0.0, 0.1, 0.5, 0.9, 1.0}) {
                // The last step passes the limit, by a little or by a lot.
                for (double factor : {0.0, 0.01, 0.8, 0.999}) {
                    double low = start;
                    double high = start + 10;
                    const double anchor = low + (high - low) * fraction;
                    int steps = 0;
                    while (PlotAxis::zoom(limits, low, high, fraction, factor))
                        QVERIFY(++steps < 10000);
                    QVERIFY(qAbs(high - low - limits.minimumSpan) < 1e-12);
                    QVERIFY(qAbs(low + (high - low) * fraction - anchor) < 1e-11);
                    QCOMPARE(PlotAxis::checkTransformedBounds(limits, low, high), BoundsError::None);
                    // Zooming out again works at once.
                    QVERIFY(PlotAxis::zoom(limits, low, high, fraction, 1.25));
                    QVERIFY(qAbs(high - low - 1.25 * limits.minimumSpan) < 1e-12);
                }
            }
        }
    }
    // With equal axes, the first one at its smallest span stops both.
    const PlotAxis::Limits& limits = PlotAxis::linearLimits;
    QCOMPARE(PlotAxis::equalZoomFactor(limits, {0, 1, 0, 0.1}, 0), 0.2);
    QCOMPARE(PlotAxis::equalZoomFactor(limits, {0, 1, 5, 5.02}, 0.5), 1.0);
    QCOMPARE(PlotAxis::equalZoomFactor(limits, {5, 5.02, 0, 1}, 1.25), 1.25);
}

void TestPlotAxis::narrowest_views_survive_original_coordinates()
{
    // A view is saved, and shown in its dialog, in original coordinates.
    // Their rounding must not make the narrowest one invalid.
    QRandomGenerator random(7);
    for (PlotScale scale : {PlotScale::Linear, PlotScale::Log10}) {
        const PlotAxis::Limits& limits = PlotAxis::limits(scale);
        for (int k = 0; k < 50000; ++k) {
            const double reach = std::pow(10.0, random.bounded(5.0) - 3);
            const double start = qBound(-100.0, random.bounded(2 * reach) - reach, 99.0);
            double low = start;
            double high = start + 1;
            QVERIFY(PlotAxis::zoom(limits, low, high, random.generateDouble(), 0));
            const PlotRange range = PlotAxis::inverse({scale, scale}, {low, high, low, high});
            QVERIFY2(valid(scale, {range.xMin, range.xMax}), qPrintable(QString::number(low, 'g', 17)));
            QVERIFY((PlotAxis::boundsFor(scale, range.xMin, range.xMax) == Bounds{range.xMin, range.xMax}));
        }
    }
}

void TestPlotAxis::zoom_reverses_away_from_limits()
{
    for (PlotScale scale : {PlotScale::Linear, PlotScale::Log10}) {
        const PlotAxis::Limits& limits = PlotAxis::limits(scale);
        double low = -1.25;
        double high = 1.75;
        for (int k = 0; k < 10; ++k)
            QVERIFY(PlotAxis::zoom(limits, low, high, 0.4, 0.8));
        for (int k = 0; k < 10; ++k)
            QVERIFY(PlotAxis::zoom(limits, low, high, 0.4, 1.25));
        QVERIFY(qAbs(low + 1.25) < 1e-12);
        QVERIFY(qAbs(high - 1.75) < 1e-12);
    }
}

void TestPlotAxis::pan_multiplies_logarithmic_bounds()
{
    double low = PlotAxis::forward(PlotScale::Log10, 0.01);
    double high = PlotAxis::forward(PlotScale::Log10, 100);
    PlotAxis::pan(PlotAxis::logLimits, low, high, std::log10(3.0));
    QVERIFY(qAbs(PlotAxis::inverse(PlotScale::Log10, low) / 0.03 - 1) < 1e-12);
    QVERIFY(qAbs(PlotAxis::inverse(PlotScale::Log10, high) / 300 - 1) < 1e-12);
    QVERIFY(qAbs(PlotAxis::inverse(PlotScale::Log10, high) / PlotAxis::inverse(PlotScale::Log10, low) - 1e4) < 1e-8);
    // Panning back returns to the start.
    PlotAxis::pan(PlotAxis::logLimits, low, high, -std::log10(3.0));
    QVERIFY(qAbs(low + 2) < 1e-14);
    QVERIFY(qAbs(high - 2) < 1e-14);
}

void TestPlotAxis::pan_stops_at_the_coordinate_limits()
{
    for (PlotScale scale : {PlotScale::Linear, PlotScale::Log10}) {
        const PlotAxis::Limits& limits = PlotAxis::limits(scale);
        for (double span : {limits.maximumSpan / 8, limits.maximumSpan / 2}) {
            for (double direction : {-1.0, 1.0}) {
                double low = direction > 0 ? limits.highest - 2 * span : limits.lowest + span;
                double high = low + span;
                for (int k = 0; k < 400; ++k) {
                    PlotAxis::pan(limits, low, high, direction * (span / 16));
                    QVERIFY(low >= limits.lowest && high <= limits.highest);
                    QVERIFY(qAbs((high - low) / span - 1) < 1e-12);
                }
                QCOMPARE(direction < 0 ? low : high, direction < 0 ? limits.lowest : limits.highest);
                // Away from the limit, the view moves again at once.
                const double edge = direction < 0 ? low : high;
                const double offset = -direction * (span / 8);
                PlotAxis::pan(limits, low, high, offset);
                QCOMPARE(direction < 0 ? low : high, edge + offset);
            }
        }
    }
    // Original bounds stay within 1e-100 and 1e100.
    double low = 96;
    double high = 99;
    PlotAxis::pan(PlotAxis::logLimits, low, high, 5);
    QCOMPARE(PlotAxis::inverse(PlotScale::Log10, high), 1e100);
    QVERIFY(qAbs(PlotAxis::inverse(PlotScale::Log10, low) / 1e97 - 1) < 1e-12);
}

void TestPlotAxis::scale_changes_keep_or_fit_bounds_data()
{
    QTest::addColumn<PlotScale>("scale");
    QTest::addColumn<double>("minimum");
    QTest::addColumn<double>("maximum");
    QTest::addColumn<double>("expectedMinimum");
    QTest::addColumn<double>("expectedMaximum");
    const PlotScale linear = PlotScale::Linear;
    const PlotScale log = PlotScale::Log10;
    // Bounds that suit the new scale stay.
    QTest::newRow("to log, positive") << log << 0.5 << 20.0 << 0.5 << 20.0;
    QTest::newRow("to linear, valid") << linear << 0.01 << 100.0 << 0.01 << 100.0;
    // The part above zero, four decades below the maximum.
    QTest::newRow("to log, across zero") << log << -10.0 << 10.0 << 1e-3 << 10.0;
    QTest::newRow("to log, at zero") << log << 0.0 << 50.0 << 0.005 << 50.0;
    // At most 12 decades below the maximum.
    QTest::newRow("to log, too wide") << log << 1e-20 << 50.0 << 5e-11 << 50.0;
    // At least 0.01 decades, around the middle.
    const double center = (std::log10(5.0) + std::log10(5.01)) / 2;
    QTest::newRow("to log, too narrow") << log << 5.0 << 5.01 << std::pow(10.0, center - 0.005)
                                        << std::pow(10.0, center + 0.005);
    // No part above zero.
    QTest::newRow("to log, negative") << log << -10.0 << -1.0 << 0.01 << 100.0;
    QTest::newRow("to log, ending at zero") << log << -10.0 << 0.0 << 0.01 << 100.0;
    // Linear views take the nearest valid one.
    QTest::newRow("to linear, too wide") << linear << 1e-6 << 1e6 << -100.0 << 100.0;
    QTest::newRow("to linear, too far") << linear << 1e3 << 1e5 << -100.0 << 100.0;
    QTest::newRow("to linear, partly too far") << linear << 50.0 << 150.0 << 0.0 << 100.0;
    QTest::newRow("to linear, too narrow") << linear << 1e-50 << 1e-49 << -0.01 << 0.01;
}

void TestPlotAxis::scale_changes_keep_or_fit_bounds()
{
    QFETCH(PlotScale, scale);
    QFETCH(double, minimum);
    QFETCH(double, maximum);
    QFETCH(double, expectedMinimum);
    QFETCH(double, expectedMaximum);
    const Bounds bounds = PlotAxis::boundsFor(scale, minimum, maximum);
    QVERIFY2(qAbs(bounds.minimum / expectedMinimum - 1) < 1e-12 || bounds.minimum == expectedMinimum,
             qPrintable(QString::number(bounds.minimum, 'g', 17)));
    QVERIFY2(qAbs(bounds.maximum / expectedMaximum - 1) < 1e-12 || bounds.maximum == expectedMaximum,
             qPrintable(QString::number(bounds.maximum, 'g', 17)));
    QVERIFY(valid(scale, bounds));
}

void TestPlotAxis::scale_changes_never_give_invalid_bounds()
{
    QRandomGenerator random(11);
    const auto any = [&]() {
        switch (random.bounded(6)) {
        case 0: return undefined;
        case 1: return random.bounded(2) ? infinity : -infinity;
        case 2: return 0.0;
        case 3: return (random.bounded(2) ? 1 : -1) * std::pow(10.0, random.bounded(600.0) - 300);
        default: return random.bounded(400.0) - 200;
        }
    };
    for (int k = 0; k < 20000; ++k) {
        const double minimum = any();
        const double maximum = any();
        for (PlotScale scale : {PlotScale::Linear, PlotScale::Log10}) {
            const Bounds bounds = PlotAxis::boundsFor(scale, minimum, maximum);
            QVERIFY2(valid(scale, bounds), qPrintable(QStringLiteral("%1 %2").arg(minimum).arg(maximum)));
            const double width = span(scale, bounds);
            QVERIFY(width > 0);
            // And back again.
            const PlotScale other = scale == PlotScale::Linear ? PlotScale::Log10 : PlotScale::Linear;
            QVERIFY(valid(other, PlotAxis::boundsFor(other, bounds.minimum, bounds.maximum)));
        }
    }
}

void TestPlotAxis::equal_axes_need_the_same_scale()
{
    QVERIFY((PlotScales{PlotScale::Linear, PlotScale::Linear}.canHaveEqualAxes()));
    QVERIFY((PlotScales{PlotScale::Log10, PlotScale::Log10}.canHaveEqualAxes()));
    QVERIFY(!(PlotScales{PlotScale::Linear, PlotScale::Log10}.canHaveEqualAxes()));
    QVERIFY(!(PlotScales{PlotScale::Log10, PlotScale::Linear}.canHaveEqualAxes()));
    QVERIFY(PlotScales{}.linear());
}

void TestPlotAxis::equal_viewports_expand_the_required_axis_data()
{
    QTest::addColumn<QSize>("size");
    QTest::addColumn<PlotRange>("start");
    QTest::addColumn<PlotRange>("expected");
    QTest::addColumn<PlotScale>("scale");
    QTest::newRow("wide") << QSize(800, 400) << PlotRange{} << PlotRange{-20, 20, -10, 10} << PlotScale::Linear;
    QTest::newRow("tall") << QSize(400, 800) << PlotRange{} << PlotRange{-10, 10, -20, 20} << PlotScale::Linear;
    QTest::newRow("square expands Y") << QSize(600, 600) << PlotRange{-10, 10, -5, 5} << PlotRange{} << PlotScale::Linear;
    QTest::newRow("square expands X") << QSize(600, 600) << PlotRange{-5, 5, -10, 10} << PlotRange{} << PlotScale::Linear;
    QTest::newRow("off center") << QSize(800, 400) << PlotRange{3, 13, -17, 3} << PlotRange{-12, 28, -17, 3}
                               << PlotScale::Linear;
    QTest::newRow("decades") << QSize(800, 400) << PlotRange{0, 2, 2, 6} << PlotRange{-3, 5, 2, 6} << PlotScale::Log10;
}

void TestPlotAxis::equal_viewports_expand_the_required_axis()
{
    QFETCH(QSize, size);
    QFETCH(PlotRange, start);
    QFETCH(PlotRange, expected);
    QFETCH(PlotScale, scale);
    const QRectF room(QPointF(19, 8), size);
    const auto& limits = PlotAxis::limits(scale);
    const auto viewport = PlotAxis::equalViewport(limits, start, room);
    QVERIFY(viewport.view == expected);
    QCOMPARE(viewport.graph, room);
    QVERIFY(PlotAxis::equalViewport(limits, viewport.view, viewport.graph).view == expected);
}

void TestPlotAxis::equal_viewports_keep_the_edited_axis()
{
    const QRectF room(0, 0, 800, 400);
    const PlotRange edited{20, 40, -4, 4};
    auto result = PlotAxis::equalViewport(PlotAxis::linearLimits, edited, room, Qt::Horizontal);
    QVERIFY((result.view == PlotRange{20, 40, -5, 5}));
    QCOMPARE(result.graph, room);
    result = PlotAxis::equalViewport(PlotAxis::linearLimits, edited, room, Qt::Vertical);
    QVERIFY((result.view == PlotRange{22, 38, -4, 4}));
    QCOMPARE(result.graph, room);
}

void TestPlotAxis::equal_viewports_preserve_the_scale_on_resize()
{
    const QRectF room(12, 8, 320, 640);
    const PlotRange reference{-10, 30, -10, 10};
    const auto result = PlotAxis::resizeEqualViewport(PlotAxis::linearLimits, reference, room, 800);
    QVERIFY((result.view == PlotRange{2, 18, -16, 16}));
    QCOMPARE(result.graph, room);
}

void TestPlotAxis::equal_viewports_respect_limits()
{
    const auto& linear = PlotAxis::linearLimits;
    const QRectF wide(0, 0, 800, 400);
    const double limit = linear.highest;
    const auto capped = PlotAxis::equalViewport(linear, {limit * 0.75, limit, -limit / 4, limit / 4}, wide);
    QCOMPARE(capped.view.xMax, limit);
    QVERIFY(capped.view.width() < capped.view.height() * 2);
    QVERIFY(capped.graph.width() < wide.width());
    const auto resized = PlotAxis::resizeEqualViewport(linear, capped.view, QRectF(0, 0, 800, 200), capped.graph.width());
    QCOMPARE(resized.view.xMax, limit);
    QVERIFY(qAbs((resized.view.width() / resized.graph.width()) / (resized.view.height() / resized.graph.height()) - 1)
            < 1e-12);

    const auto& log = PlotAxis::logLimits;
    const PlotRange decades{-6, 6, 97, 99};
    const auto fixedY = PlotAxis::equalViewport(log, decades, QRectF(0, 0, 1, 1000), Qt::Vertical);
    QVERIFY(std::abs(fixedY.view.width() - 0.01) < 1e-12);
    QCOMPARE(fixedY.view.yMin, 97.0);
    QCOMPARE(fixedY.view.yMax, 99.0);
    QCOMPARE(fixedY.graph.width(), 1.0);
    QVERIFY(std::abs(fixedY.graph.height() - 200) < 1e-7);
    QCOMPARE(PlotAxis::equalZoomFactor(log, decades, infinity), 1.0);
    QCOMPARE(PlotAxis::equalZoomFactor(log, decades, 0), 0.005);
}

void TestPlotAxis::equal_viewports_reject_invalid_geometry()
{
    const auto& limits = PlotAxis::linearLimits;
    const PlotRange normal;
    const QRectF room(0, 0, 800, 400);
    QVERIFY(PlotAxis::equalViewport(limits, normal, {}).view == normal);
    QVERIFY(PlotAxis::resizeEqualViewport(limits, normal, {}, 0.2).graph.isEmpty());
    QVERIFY(PlotAxis::resizeEqualViewport(limits, normal, room, infinity).graph.isEmpty());
    QVERIFY(PlotAxis::equalViewport(limits, {0, infinity, -10, 10}, room).graph.isEmpty());
    QVERIFY(PlotAxis::equalViewport(limits, {10, -10, -10, 10}, room).graph.isEmpty());
    QVERIFY(PlotAxis::equalViewport(limits, normal, QRectF(0, 0, infinity, 400)).graph.isEmpty());
    QCOMPARE(PlotAxis::equalZoomFactor(limits, normal, undefined), 1.0);
}

void TestPlotAxis::linear_ticks_stay_as_before()
{
    QCOMPARE(labelsOf(PlotTicks::linear(-10, 10, 8)),
             QStringList({QStringLiteral("-10"), QStringLiteral("-5"), QStringLiteral("0"), QStringLiteral("5"),
                          QStringLiteral("10")}));
    QCOMPARE(labelsOf(PlotTicks::linear(-0.01, 0.01, 4)),
             QStringList({QStringLiteral("-0.010"), QStringLiteral("-0.005"), QStringLiteral("0.000"),
                          QStringLiteral("0.005"), QStringLiteral("0.010")}));
    for (const PlotTick& tick : PlotTicks::linear(-3, 7, 6)) {
        QCOMPARE(tick.position, tick.value);
        QVERIFY(!tick.minor);
    }
}

void TestPlotAxis::logarithmic_ticks_mark_each_decade_evenly()
{
    const QList<PlotTick> ticks = PlotTicks::logarithmic(-2, 2, 600, 75, 3);
    const QList<PlotTick> labels = labeled(ticks);
    QCOMPARE(labelsOf(ticks), QStringList({QStringLiteral("10^-2"), QStringLiteral("10^-1"), QStringLiteral("1"),
                                           QStringLiteral("10^1"), QStringLiteral("10^2")}));
    // Each decade takes the same distance on the screen.
    for (qsizetype k = 1; k < labels.size(); ++k)
        QCOMPARE(labels.at(k).position - labels.at(k - 1).position, 1.0);
    for (const PlotTick& tick : labels)
        QVERIFY(!tick.minor);
    // The same after panning and zooming.
    const QList<PlotTick> panned = labeled(PlotTicks::logarithmic(-1.3, 2.7, 600, 75, 3));
    QCOMPARE(panned.first().value, 0.1);
    for (qsizetype k = 1; k < panned.size(); ++k)
        QCOMPARE(panned.at(k).position - panned.at(k - 1).position, 1.0);
}

void TestPlotAxis::logarithmic_ticks_add_minor_lines_where_there_is_room()
{
    // 150 pixels per decade leave room for lines at 2 to 9 times each power.
    const QList<PlotTick> ticks = PlotTicks::logarithmic(-2, 2, 600, 75, 3);
    QVector<double> minor;
    for (const PlotTick& tick : ticks) {
        if (tick.minor) {
            QVERIFY(tick.label.isEmpty());
            minor.append(tick.value);
        }
    }
    QCOMPARE(minor.size(), 4 * 8);
    QVERIFY(qAbs(minor.first() - 0.02) < 1e-15);
    QVERIFY(qAbs(minor.last() - 90) < 1e-12);
    for (const PlotTick& tick : ticks)
        QVERIFY(qAbs(tick.position - std::log10(tick.value)) < 1e-12);
    // At 25 pixels per decade, the last gap of a decade would be a pixel.
    for (const PlotTick& tick : PlotTicks::logarithmic(-6, 6, 300, 75, 3))
        QVERIFY(!tick.minor);
}

void TestPlotAxis::logarithmic_ticks_skip_decades_where_labels_would_overlap()
{
    // 12 decades on 300 pixels: a label every third decade, a line at each.
    QList<PlotTick> ticks = PlotTicks::logarithmic(-6, 6, 300, 75, 3);
    QCOMPARE(labelsOf(ticks), QStringList({QStringLiteral("10^-6"), QStringLiteral("10^-3"), QStringLiteral("1"),
                                           QStringLiteral("10^3"), QStringLiteral("10^6")}));
    QCOMPARE(ticks.size(), 13);
    // Labels keep their distance at the widest view, for any length.
    for (double length : {150.0, 200.0, 300.0, 450.0, 600.0, 900.0, 1400.0}) {
        for (double start : {-100.0, -7.3, -6.0, 0.4, 88.0}) {
            ticks = labeled(PlotTicks::logarithmic(start, start + 12, length, 75, 3));
            QVERIFY2(ticks.size() >= 2, qPrintable(QString::number(length)));
            for (qsizetype k = 1; k < ticks.size(); ++k) {
                const double gap = (ticks.at(k).position - ticks.at(k - 1).position) * length / 12;
                // Where few decades get labels, a denser step can be needed
                // to show two, which still leaves room for short labels.
                QVERIFY2(gap >= 75 || (ticks.size() <= 3 && gap >= 40),
                         qPrintable(QStringLiteral("%1 %2 %3").arg(length).arg(start).arg(gap)));
            }
        }
    }
}

void TestPlotAxis::logarithmic_ticks_label_multiples_where_there_is_room()
{
    // Two decades on 600 pixels label 1, 2 and 5 times each power of ten.
    QCOMPARE(labelsOf(PlotTicks::logarithmic(-1, 1, 600, 75, 3)),
             QStringList({QStringLiteral("10^-1"), QStringLiteral("2 × 10^-1"), QStringLiteral("5 × 10^-1"),
                          QStringLiteral("1"), QStringLiteral("2"), QStringLiteral("5"), QStringLiteral("10^1")}));
    // A little over a decade on a long axis labels every multiple.
    const QStringList labels = labelsOf(PlotTicks::logarithmic(0, 1.2, 2400, 75, 3));
    QCOMPARE(labels.first(), QStringLiteral("1"));
    QVERIFY(labels.contains(QStringLiteral("3")));
    QVERIFY(labels.contains(QStringLiteral("9")));
    QVERIFY(labels.contains(QStringLiteral("10^1")));
}

void TestPlotAxis::logarithmic_ticks_within_a_decade()
{
    // Between 2 and 4, steps of 1, 2 or 5 times a power of ten.
    QList<PlotTick> ticks = PlotTicks::logarithmic(std::log10(2.0), std::log10(4.0), 600, 75, 3);
    QCOMPARE(labelsOf(ticks), QStringList({QStringLiteral("2"), QStringLiteral("2.5"), QStringLiteral("3"),
                                           QStringLiteral("3.5"), QStringLiteral("4")}));
    QCOMPARE(PlotTicks::sharedExponent(std::log10(2.0), std::log10(4.0)), 0);
    for (const PlotTick& tick : ticks)
        QVERIFY(qAbs(tick.position - std::log10(tick.value)) < 1e-12);
    // The narrowest view around 1 still has useful labels and lines.
    ticks = PlotTicks::logarithmic(-0.005, 0.005, 600, 75, 3);
    QCOMPARE(labelsOf(ticks), QStringList({QStringLiteral("0.99"), QStringLiteral("0.995"), QStringLiteral("1"),
                                           QStringLiteral("1.005"), QStringLiteral("1.01")}));
    // Coefficients of the power of ten of the middle of the view.
    QCOMPARE(labelsOf(PlotTicks::logarithmic(std::log10(1990.0), std::log10(3010.0), 300, 75, 3)),
             QStringList({QStringLiteral("2"), QStringLiteral("2.5"), QStringLiteral("3")}));
    QCOMPARE(PlotTicks::sharedExponent(std::log10(1990.0), std::log10(3010.0)), 3);
    // Also on a short axis, and near the coordinate limits.
    for (double start : {-100.0, -50.005, 0.0, 99.99}) {
        for (double length : {120.0, 300.0}) {
            ticks = PlotTicks::logarithmic(start, start + 0.01, length, 20, 3);
            QVERIFY2(labelsOf(ticks).size() >= 2, qPrintable(QStringLiteral("%1 %2").arg(start).arg(length)));
            for (qsizetype k = 1; k < ticks.size(); ++k)
                QVERIFY(ticks.at(k).position > ticks.at(k - 1).position);
        }
    }
}

void TestPlotAxis::logarithmic_labels_use_powers_of_ten()
{
    // Each decade from 10^-100 to 10^100 labels 1, 2 and 5 times its power
    // of ten in the same notation, without the coefficient 1 or the power
    // 10^0.
    const auto power = [](int exponent) {
        return exponent == 0 ? QStringLiteral("1") : QStringLiteral("10^%1").arg(exponent);
    };
    const auto times = [](int factor, int exponent) {
        return exponent == 0 ? QString::number(factor) : QStringLiteral("%1 × 10^%2").arg(factor).arg(exponent);
    };
    for (int exponent = -100; exponent < 100; ++exponent) {
        QCOMPARE(labelsOf(PlotTicks::logarithmic(exponent, exponent + 1, 600, 75, 3)),
                 QStringList({power(exponent), times(2, exponent), times(5, exponent), power(exponent + 1)}));
    }
    QCOMPARE(labelsOf(PlotTicks::logarithmic(-100, -96, 600, 75, 3)),
             QStringList({QStringLiteral("10^-100"), QStringLiteral("10^-99"), QStringLiteral("10^-98"),
                          QStringLiteral("10^-97"), QStringLiteral("10^-96")}));
    QCOMPARE(labelsOf(PlotTicks::logarithmic(96, 100, 600, 75, 3)),
             QStringList({QStringLiteral("10^96"), QStringLiteral("10^97"), QStringLiteral("10^98"),
                          QStringLiteral("10^99"), QStringLiteral("10^100")}));
    // The exponents are superscript characters, which the canvas draws as
    // raised digits of its own font.
    const QList<PlotTick> ticks = labeled(PlotTicks::logarithmic(-3, -2, 600, 75, 3));
    QCOMPARE(ticks.at(0).label, QStringLiteral("10") + MathDsl::PowNeg + MathDsl::Powers[3]);
    QCOMPARE(ticks.at(1).label, QStringLiteral("2") + UnicodeChars::NarrowNoBreakSpace + MathDsl::MulCrossOp
                                    + UnicodeChars::NarrowNoBreakSpace + QStringLiteral("10") + MathDsl::PowNeg
                                    + MathDsl::Powers[3]);
    // Coefficients follow the radix setting.
    Settings::instance()->setRadixCharacter(',');
    QCOMPARE(labelsOf(PlotTicks::logarithmic(-1, 0, 600, 75, 3)).at(1), QStringLiteral("2 × 10^-1"));
    QCOMPARE(labelsOf(PlotTicks::logarithmic(std::log10(2.0), std::log10(4.0), 600, 75, 3)).at(1),
             QStringLiteral("2,5"));
    Settings::instance()->setRadixCharacter('.');
}

void TestPlotAxis::logarithmic_ticks_stay_above_zero()
{
    QRandomGenerator random(3);
    for (int k = 0; k < 3000; ++k) {
        const double span = std::pow(10.0, random.bounded(3.1) - 2);
        const double start = random.bounded(200.0 - span) - 100;
        const double length = 100 + random.bounded(1500.0);
        const double labelPx = random.bounded(2) ? 75 : 20;
        QSet<QString> seen;
        const double multiplier = std::pow(10.0, PlotTicks::sharedExponent(start, start + span));
        for (const PlotTick& tick : PlotTicks::logarithmic(start, start + span, length, labelPx, 3)) {
            QVERIFY(tick.value > 0);
            QVERIFY(std::isfinite(tick.position));
            QVERIFY(tick.position >= start - 1e-9 && tick.position <= start + span + 1e-9);
            QVERIFY2(!tick.label.startsWith(QLatin1Char('-')), qPrintable(tick.label));
            if (tick.label.isEmpty())
                continue;
            // Each label shows its own value, and no two are the same.
            const double shown = labelValue(tick.label) * multiplier;
            QVERIFY2(shown > 0 && qAbs(shown / tick.value - 1) < 1e-6, qPrintable(plainLabel(tick.label)));
            QVERIFY2(!seen.contains(tick.label), qPrintable(plainLabel(tick.label)));
            seen.insert(tick.label);
        }
    }
}

void TestPlotAxis::logarithmic_labels_stay_distinct_near_the_limits()
{
    QRandomGenerator random(5);
    for (int k = 0; k < 4000; ++k) {
        const double span = std::pow(10.0, random.bounded(3.1) - 2);
        // Views that touch or nearly touch a limit.
        const double offset = random.bounded(4) == 0 ? 0 : random.bounded(2.0);
        const double start = random.bounded(2) ? -100 + offset : 100 - offset - span;
        const double length = 100 + random.bounded(1500.0);
        const double labelPx = random.bounded(2) ? 75 : 20;
        const QList<PlotTick> ticks = labeled(PlotTicks::logarithmic(start, start + span, length, labelPx, 3));
        const double multiplier = std::pow(10.0, PlotTicks::sharedExponent(start, start + span));
        const QString view = QStringLiteral("%1 + %2 over %3").arg(start).arg(span).arg(length);
        QVERIFY2(ticks.size() >= 2 || length < 2 * labelPx, qPrintable(view));
        QSet<QString> seen;
        for (const PlotTick& tick : ticks) {
            QVERIFY2(!seen.contains(tick.label), qPrintable(view + QStringLiteral(": ") + tick.label));
            seen.insert(tick.label);
            // Each label shows its own value, never rounded to zero.
            const double shown = labelValue(tick.label) * multiplier;
            QVERIFY2(shown > 0, qPrintable(view + QStringLiteral(": ") + plainLabel(tick.label)));
            QVERIFY2(qAbs(shown / tick.value - 1) < 1e-6, qPrintable(view + QStringLiteral(": ") + plainLabel(tick.label)));
        }
    }
}

void TestPlotAxis::labels_keep_their_notation_for_any_result_format()
{
    // Axis labels have a notation of their own, which the result format
    // does not change.
    Settings* settings = Settings::instance();
    const char format = settings->resultFormat;
    const QStringList logLabels = labelsOf(PlotTicks::logarithmic(-6, 6, 600, 75, 3));
    const QStringList linearLabels = labelsOf(PlotTicks::linear(-10, 10, 8));
    for (char other : {'f', 'e', 'n', 'g'}) {
        settings->resultFormat = other;
        QCOMPARE(labelsOf(PlotTicks::logarithmic(-6, 6, 600, 75, 3)), logLabels);
        QCOMPARE(labelsOf(PlotTicks::linear(-10, 10, 8)), linearLabels);
    }
    settings->resultFormat = format;
}

void TestPlotAxis::logarithmic_labels_share_a_power_of_ten_within_a_decade()
{
    // Around 1, the labels need no multiplier.
    QCOMPARE(labelsOf(PlotTicks::logarithmic(std::log10(0.997), std::log10(1.005), 300, 75, 3)),
             QStringList({QStringLiteral("0.998"), QStringLiteral("1"), QStringLiteral("1.002"),
                          QStringLiteral("1.004")}));
    QCOMPARE(PlotTicks::sharedExponent(std::log10(0.997), std::log10(1.005)), 0);
    QVERIFY(PlotTicks::multiplierLabel(0).isEmpty());
    // Zooming out can leave a view just short of a decade. It shows
    // decades, as a whole one does.
    QCOMPARE(PlotTicks::sharedExponent(0.15, 1.15 - 1e-13), 0);
    QCOMPARE(labelsOf(PlotTicks::logarithmic(0.15, 1.15 - 1e-13, 300, 75, 3)),
             labelsOf(PlotTicks::logarithmic(0.15, 1.15, 300, 75, 3)));
    QCOMPARE(PlotTicks::sharedExponent(0.15, 0.95), 1);
    // Near the highest coordinate, coefficients of 10^100.
    QCOMPARE(labelsOf(PlotTicks::logarithmic(std::log10(9.975e99), 100, 300, 75, 3)),
             QStringList({QStringLiteral("0.998"), QStringLiteral("0.999"), QStringLiteral("1")}));
    QCOMPARE(PlotTicks::sharedExponent(std::log10(9.975e99), 100), 100);
    QCOMPARE(PlotTicks::multiplierLabel(100), MathDsl::MulCrossOp + QStringLiteral("10") + MathDsl::Powers[1]
                                                 + MathDsl::Powers[0] + MathDsl::Powers[0]);
    // Near the lowest coordinate, coefficients of 10^-100.
    QCOMPARE(labelsOf(PlotTicks::logarithmic(-100, std::log10(1.012e-100), 300, 75, 3)),
             QStringList({QStringLiteral("1.005"), QStringLiteral("1.01")}));
    QCOMPARE(PlotTicks::sharedExponent(-100, std::log10(1.012e-100)), -100);
    QCOMPARE(plainLabel(PlotTicks::multiplierLabel(-100)), QStringLiteral("×10^-100"));
    // Around other powers of ten, the nearest one to the middle of the view.
    QCOMPARE(labelsOf(PlotTicks::logarithmic(std::log10(9.9), std::log10(10.1), 300, 75, 3)),
             QStringList({QStringLiteral("0.99"), QStringLiteral("1"), QStringLiteral("1.01")}));
    QCOMPARE(PlotTicks::sharedExponent(std::log10(9.9), std::log10(10.1)), 1);
    QCOMPARE(labelsOf(PlotTicks::logarithmic(std::log10(0.099), std::log10(0.101), 300, 75, 3)),
             QStringList({QStringLiteral("0.99"), QStringLiteral("1"), QStringLiteral("1.01")}));
    QCOMPARE(PlotTicks::sharedExponent(std::log10(0.099), std::log10(0.101)), -1);
    QCOMPARE(labelsOf(PlotTicks::logarithmic(std::log10(1.99e50), std::log10(4.01e50), 600, 75, 3)),
             QStringList({QStringLiteral("2"), QStringLiteral("2.5"), QStringLiteral("3"), QStringLiteral("3.5"),
                          QStringLiteral("4")}));
    QCOMPARE(PlotTicks::sharedExponent(std::log10(1.99e50), std::log10(4.01e50)), 50);
    // From the middle of a decade up, the next power of ten.
    QCOMPARE(PlotTicks::sharedExponent(std::log10(2.99), std::log10(3.41)), 1);
    QCOMPARE(labelsOf(PlotTicks::logarithmic(std::log10(2.99), std::log10(3.41), 300, 75, 3)),
             QStringList({QStringLiteral("0.3"), QStringLiteral("0.32"), QStringLiteral("0.34")}));
    // A decade or more keeps the powers of ten, without a multiplier.
    QCOMPARE(PlotTicks::sharedExponent(0.2, 1.2), 0);
    QCOMPARE(labelsOf(PlotTicks::logarithmic(0.2, 1.2, 600, 75, 3)).constLast(), QStringLiteral("10^1"));
    QCOMPARE(PlotTicks::sharedExponent(0.2, 1.199), 1);
    for (const QString& label : labelsOf(PlotTicks::logarithmic(0.2, 1.199, 600, 75, 3)))
        QVERIFY2(!label.contains(QLatin1Char('^')), qPrintable(label));
    // The multiplier depends on the view alone.
    QCOMPARE(PlotTicks::sharedExponent(99.4, 99.6), PlotTicks::sharedExponent(99.4, 99.6));
    QCOMPARE(PlotTicks::sharedExponent(-99.6, -99.4), -100);
    // Coefficients follow the radix setting.
    Settings::instance()->setRadixCharacter(',');
    QCOMPARE(labelsOf(PlotTicks::logarithmic(-100, std::log10(1.012e-100), 300, 75, 3)).at(0),
             QStringLiteral("1,005"));
    Settings::instance()->setRadixCharacter('.');
}

void TestPlotAxis::shared_powers_of_ten_match_every_tick()
{
    QRandomGenerator random(13);
    for (int k = 0; k < 20000; ++k) {
        const double span = std::pow(10.0, random.bounded(2.0) - 2) * 0.999;
        const double start = random.bounded(200.0 - span) - 100;
        const double length = 100 + random.bounded(1500.0);
        const double labelPx = random.bounded(2) ? 75 : 20;
        const int shared = PlotTicks::sharedExponent(start, start + span);
        QCOMPARE(shared, int(std::lround(start + span / 2)));
        const QList<PlotTick> ticks = labeled(PlotTicks::logarithmic(start, start + span, length, labelPx, 3));
        const QString view = QStringLiteral("%1 + %2 over %3").arg(start, 0, 'g', 17).arg(span).arg(length);
        QVERIFY2(ticks.size() >= 2 || length < 2 * labelPx, qPrintable(view));
        QSet<QString> seen;
        for (const PlotTick& tick : ticks) {
            const QString label = plainLabel(tick.label);
            QVERIFY2(!label.contains(QLatin1Char('^')), qPrintable(view + QStringLiteral(": ") + label));
            QVERIFY2(!seen.contains(label), qPrintable(view + QStringLiteral(": twice ") + label));
            seen.insert(label);
            // No needless trailing zeros.
            QVERIFY2(!label.contains(QLatin1Char('.')) || !label.endsWith(QLatin1Char('0')), qPrintable(label));
            // The coefficient times the multiplier is the tick, to the
            // digits the coefficient shows, and never zero.
            const double coefficient = labelValue(tick.label);
            QVERIFY2(coefficient > 0, qPrintable(view + QStringLiteral(": ") + label));
            const qsizetype point = label.indexOf(QLatin1Char('.'));
            const int decimals = point < 0 ? 0 : int(label.size() - point - 1);
            const double expected = tick.value / std::pow(10.0, shared);
            QVERIFY2(qAbs(coefficient - expected) <= 0.5 * std::pow(10.0, -decimals) + 1e-12 * expected,
                     qPrintable(view + QStringLiteral(": ") + label));
        }
    }
}

int main(int argc, char** argv)
{
    TestPlatform::useOffscreenByDefault();
    QApplication app(argc, argv);
    TestPlotAxis test;
    return QTest::qExec(&test, argc, argv);
}

#include "testplotaxis.moc"
