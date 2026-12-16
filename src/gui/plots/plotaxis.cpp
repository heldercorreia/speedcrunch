// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotaxis.h"

#include "gui/plots/plotsampler.h"

#include <QtGlobal>

namespace {

constexpr double logOfTen = 2.302585092994046;
constexpr double spanRounding = 32 * std::numeric_limits<double>::epsilon();

double middle(double low, double high)
{
    const double span = high - low;
    return std::isfinite(span) ? low + span / 2 : low / 2 + high / 2;
}

bool positiveFinite(double value)
{
    return value > 0 && std::isfinite(value);
}

bool hasDrawableArea(const QRectF& room)
{
    return positiveFinite(room.width()) && positiveFinite(room.height())
        && std::isfinite(room.left()) && std::isfinite(room.top())
        && std::isfinite(room.right()) && std::isfinite(room.bottom());
}

// How much rounding can change the span between two bounds, as for 5 and
// 5.02, or for logarithmic bounds that were original ones in between.
double boundsRounding(const PlotAxis::Limits& limits, double minimum, double maximum)
{
    return 4 * PlotAxis::sampleResolution(limits, minimum, maximum);
}

bool wideEnough(const PlotAxis::Limits& limits, double minimum, double maximum)
{
    return maximum - minimum >= limits.minimumSpan - boundsRounding(limits, minimum, maximum);
}

bool atMinimumSpan(const PlotAxis::Limits& limits, double minimum, double maximum)
{
    return maximum - minimum <= limits.minimumSpan + boundsRounding(limits, minimum, maximum);
}

bool validViewport(const PlotAxis::Limits& limits, const PlotRange& view)
{
    using PlotAxis::BoundsError;
    return PlotAxis::checkTransformedBounds(limits, view.xMin, view.xMax) == BoundsError::None
        && PlotAxis::checkTransformedBounds(limits, view.yMin, view.yMax) == BoundsError::None;
}

PlotAxis::Bounds centeredBounds(const PlotAxis::Limits& limits, double minimum, double maximum, double span)
{
    const double center = middle(minimum, maximum);
    const double available = 2 * qMin(center - limits.lowest, limits.highest - center);
    span = qMin(span, qMin(available, limits.maximumSpan));
    double low = center - span / 2;
    double high = center + span / 2;
    PlotAxis::constrain(limits, low, high);
    return {low, high};
}

PlotRange centeredView(const PlotAxis::Limits& limits, const PlotRange& view, double width, double height)
{
    const auto x = centeredBounds(limits, view.xMin, view.xMax, width);
    const auto y = centeredBounds(limits, view.yMin, view.yMax, height);
    return {x.minimum, x.maximum, y.minimum, y.maximum};
}

}

bool PlotRange::validAxis(double minimum, double maximum)
{
    return PlotAxis::checkBounds(PlotScale::Linear, minimum, maximum) == PlotAxis::BoundsError::None;
}

namespace PlotAxis {

double sampleResolution(const Limits& limits, double minimum, double maximum)
{
    const double spacing = PlotSampler::coordinateSpacing(minimum, maximum);
    // Near log10(1) the log coordinates have much finer spacing than their
    // original values. Allow for one relative step of a positive double
    // after transforming samples back for the evaluator.
    return limits.scale == PlotScale::Linear ? spacing
        : qMax(spacing, std::numeric_limits<double>::epsilon() / logOfTen);
}

double samplingSpan(const Limits& limits, double minimum, double maximum)
{
    return (2 * PlotSampler::minGridIntervals) * sampleResolution(limits, minimum, maximum);
}

BoundsError checkTransformedBounds(const Limits& limits, double minimum, double maximum)
{
    if (!std::isfinite(minimum) || !std::isfinite(maximum))
        return BoundsError::NotFinite;
    if (!(minimum < maximum))
        return BoundsError::NotIncreasing;
    if (minimum < limits.lowest || maximum > limits.highest)
        return BoundsError::OutOfRange;
    const double span = maximum - minimum;
    const double tolerance = limits.scale == PlotScale::Log10 ? boundsRounding(limits, minimum, maximum) : 0;
    if (!std::isfinite(span) || span - tolerance > limits.maximumSpan)
        return BoundsError::TooWide;
    if (!wideEnough(limits, minimum, maximum))
        return BoundsError::TooNarrow;
    return BoundsError::None;
}

BoundsError checkBounds(PlotScale scale, double minimum, double maximum)
{
    if (!std::isfinite(minimum) || !std::isfinite(maximum))
        return BoundsError::NotFinite;
    const Limits& limits = PlotAxis::limits(scale);
    if (scale == PlotScale::Log10 && (minimum <= 0 || maximum <= 0))
        return BoundsError::NotPositive;
    if (!(minimum < maximum))
        return BoundsError::NotIncreasing;
    if (minimum < limits.lowestCoordinate || maximum > limits.highestCoordinate)
        return BoundsError::OutOfRange;
    const double low = forward(scale, minimum);
    const double high = forward(scale, maximum);
    return low < high ? checkTransformedBounds(limits, low, high) : BoundsError::TooNarrow;
}

Bounds defaultBounds(PlotScale scale)
{
    return scale == PlotScale::Log10 ? Bounds{0.01, 100} : Bounds{-10, 10};
}

void constrain(const Limits& limits, double& minimum, double& maximum)
{
    const auto reset = [&]() {
        const Bounds defaults = defaultBounds(limits.scale);
        minimum = forward(limits.scale, defaults.minimum);
        maximum = forward(limits.scale, defaults.maximum);
    };
    if (!std::isfinite(minimum) || !std::isfinite(maximum)) {
        reset();
        return;
    }
    const auto place = [&](double low, double span) {
        minimum = qBound(limits.lowest, low, limits.highest - span);
        maximum = qMin(limits.highest, minimum + span);
    };
    const double span = maximum - minimum;
    // Keep an already usable view exact, including subnormal bounds.
    if (minimum < limits.lowest || maximum > limits.highest || span > limits.maximumSpan || span <= 0) {
        const double size = qBound(0.0, span, limits.maximumSpan);
        place(size == span ? minimum : middle(minimum, maximum) - size / 2, size);
    }
    if (wideEnough(limits, minimum, maximum))
        return;
    place(middle(minimum, maximum) - limits.minimumSpan / 2, limits.minimumSpan);
    if (checkTransformedBounds(limits, minimum, maximum) != BoundsError::None)
        reset();
}

bool zoom(const Limits& limits, double& minimum, double& maximum, double fraction, double factor)
{
    if (!(factor >= 0) || factor == 1)
        return false;
    if (factor < 1 && atMinimumSpan(limits, minimum, maximum))
        return false;
    const double span = maximum - minimum;
    // Stop at the span limits here. Growing the view later, around its
    // middle, would move the point at the anchor.
    const double next = qMin(qMax(span * factor, limits.minimumSpan), limits.maximumSpan);
    // Work about the anchor, with one rounding per bound. A large zoom
    // near zero can make the new span smaller than a step of the old one.
    const double anchor = std::fma(span, fraction, minimum);
    double low = std::fma(-next, fraction, anchor);
    double high = std::fma(next, 1 - fraction, anchor);
    if (next == limits.maximumSpan && limits.scale == PlotScale::Linear) {
        low = limits.lowest;
        high = limits.highest;
    }
    constrain(limits, low, high);
    const double actual = high - low;
    if (factor < 1 ? span - actual <= spanRounding * span : actual - span <= spanRounding * span)
        return false;
    minimum = low;
    maximum = high;
    return true;
}

void pan(const Limits& limits, double& minimum, double& maximum, double offset)
{
    if (offset == 0 || std::isnan(offset))
        return;
    const double span = maximum - minimum;
    if (offset >= limits.highest - maximum) {
        maximum = limits.highest;
        minimum = maximum - span;
    } else if (offset <= limits.lowest - minimum) {
        minimum = limits.lowest;
        maximum = minimum + span;
    } else {
        minimum += offset;
        maximum += offset;
    }
    constrain(limits, minimum, maximum);
}

Bounds boundsFor(PlotScale to, double minimum, double maximum)
{
    if (checkBounds(to, minimum, maximum) == BoundsError::None)
        return {minimum, maximum};
    const Limits& limits = PlotAxis::limits(to);
    double low = minimum;
    double high = maximum;
    if (to == PlotScale::Log10) {
        if (!(maximum > 0) || !std::isfinite(maximum))
            return defaultBounds(to);
        // The part of the view above zero, from the maximum down.
        const Bounds standard = defaultBounds(to);
        const double defaultSpan = std::log10(standard.maximum) - std::log10(standard.minimum);
        high = std::log10(maximum);
        low = minimum > 0 ? std::log10(minimum) : high - defaultSpan;
        if (high - low > limits.maximumSpan)
            low = high - limits.maximumSpan;
    }
    constrain(limits, low, high);
    const Bounds result{inverse(to, low), inverse(to, high)};
    return checkBounds(to, result.minimum, result.maximum) == BoundsError::None ? result : defaultBounds(to);
}

PlotRange forward(const PlotScales& scales, const PlotRange& range)
{
    return {forward(scales.x, range.xMin), forward(scales.x, range.xMax), forward(scales.y, range.yMin),
            forward(scales.y, range.yMax)};
}

PlotRange inverse(const PlotScales& scales, const PlotRange& range)
{
    // A power of ten at a limit can round past it, which would make the
    // bounds of a valid view invalid.
    const auto original = [](PlotScale scale, double value) {
        const Limits& limits = PlotAxis::limits(scale);
        return qBound(limits.lowestCoordinate, inverse(scale, value), limits.highestCoordinate);
    };
    return {original(scales.x, range.xMin), original(scales.x, range.xMax), original(scales.y, range.yMin),
            original(scales.y, range.yMax)};
}

PlotRange defaultRange(const PlotScales& scales)
{
    const Bounds x = defaultBounds(scales.x);
    const Bounds y = defaultBounds(scales.y);
    return {x.minimum, x.maximum, y.minimum, y.maximum};
}

QRectF graphForEqualSpans(const PlotRange& view, const QRectF& room)
{
    if (!hasDrawableArea(room) || !positiveFinite(view.width()) || !positiveFinite(view.height()))
        return {};
    QRectF graph(0, 0, qMin(room.width(), (view.width() / view.height()) * room.height()),
                 qMin(room.height(), (view.height() / view.width()) * room.width()));
    graph.moveCenter(room.center());
    return graph;
}

Viewport resizeEqualViewport(const Limits& limits, const PlotRange& reference, const QRectF& room,
                             double referenceWidth)
{
    if (!hasDrawableArea(room) || !positiveFinite(referenceWidth) || !validViewport(limits, reference)) {
        return {reference, {}};
    }
    // At very small sizes the graph may need to show more units per pixel
    // to keep both spans above the minimum. At the maximum span, inset the
    // graph where the range cannot grow any further.
    const double aspect = room.width() / room.height();
    const double xSpan = qMax(reference.width() * (room.width() / referenceWidth),
                              limits.minimumSpan * qMax(1.0, aspect));
    const double ySpan = qMax(reference.width() * (room.height() / referenceWidth),
                              limits.minimumSpan * qMax(1.0, 1 / aspect));
    const PlotRange view = centeredView(limits, reference, xSpan, ySpan);
    const QRectF scaleRoom(0, 0, room.width() * qMin(1.0, view.width() / xSpan),
                           room.height() * qMin(1.0, view.height() / ySpan));
    QRectF graph = graphForEqualSpans(view, scaleRoom.isEmpty() ? room : scaleRoom);
    graph.moveCenter(room.center());
    return {view, graph};
}

Viewport equalViewport(const Limits& limits, const PlotRange& view, const QRectF& room,
                       std::optional<Qt::Orientation> fixedAxis)
{
    if (!hasDrawableArea(room) || !validViewport(limits, view))
        return {view, {}};

    const double aspect = room.width() / room.height();
    const bool matchX = fixedAxis ? *fixedAxis == Qt::Horizontal : view.width() >= view.height() * aspect;
    const double xSpan = matchX ? view.width() : view.height() * aspect;
    const double ySpan = matchX ? view.width() / aspect : view.height();
    PlotRange next = centeredView(limits, view, xSpan, ySpan);
    // Keep an unchanged axis exact, including its rounding at the limits.
    if (fixedAxis == Qt::Horizontal || (!fixedAxis && next.width() <= view.width() * (1 + 1e-12))) {
        next.xMin = view.xMin;
        next.xMax = view.xMax;
    }
    if (fixedAxis == Qt::Vertical || (!fixedAxis && next.height() <= view.height() * (1 + 1e-12))) {
        next.yMin = view.yMin;
        next.yMax = view.yMax;
    }
    const QRectF graph = graphForEqualSpans(next, room);
    if (fixedAxis && (graph.width() < 1 || graph.height() < 1))
        return equalViewport(limits, next, room);
    return {next, graph};
}

double equalZoomFactor(const Limits& limits, const PlotRange& view, double factor)
{
    if (!positiveFinite(view.width()) || !positiveFinite(view.height()) || std::isnan(factor))
        return 1;
    if (factor < 1 && (atMinimumSpan(limits, view.xMin, view.xMax) || atMinimumSpan(limits, view.yMin, view.yMax)))
        return 1;
    const double minimum = limits.minimumSpan / qMin(view.width(), view.height());
    const double maximum = limits.maximumSpan / qMax(view.width(), view.height());
    const double next = qBound(qMin(minimum, maximum), factor, maximum);
    return std::abs(next - 1) <= spanRounding ? 1 : next;
}

}
