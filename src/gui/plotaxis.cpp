// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plotaxis.h"

#include <QtGlobal>

namespace {

// Typed bounds reach a span limit only up to rounding, as six digits of
// 10^-0.005 and 10^0.005 do for the narrowest view.
constexpr double logTolerance = 1e-6;
// A zoom step that would change the span by less than this share is at a
// span limit already, where rounding leaves the span a little off.
constexpr double spanRounding = 1e-9;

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

bool validViewport(const PlotAxis::Limits& limits, const PlotRange& view)
{
    return view.xMin >= limits.lowest && view.xMax <= limits.highest
        && view.yMin >= limits.lowest && view.yMax <= limits.highest
        && view.width() > 0 && view.height() > 0;
}

PlotAxis::Bounds centeredBounds(const PlotAxis::Limits& limits, double minimum, double maximum, double span)
{
    const double center = minimum + (maximum - minimum) / 2;
    const double available = 2 * qMin(center - limits.lowest, limits.highest - center);
    span = qBound(limits.minimumSpan, span, qMax(limits.minimumSpan, qMin(available, limits.maximumSpan)));
    double low = center - span / 2;
    double high = center + span / 2;
    PlotAxis::constrain(limits, low, high);
    return {low, high};
}

PlotRange centeredView(const PlotAxis::Limits& limits, const PlotRange& view, const QSizeF& size, double unitsPerPixel)
{
    const auto x = centeredBounds(limits, view.xMin, view.xMax, size.width() * unitsPerPixel);
    const auto y = centeredBounds(limits, view.yMin, view.yMax, size.height() * unitsPerPixel);
    return {x.minimum, x.maximum, y.minimum, y.maximum};
}

}

bool PlotRange::validAxis(double minimum, double maximum)
{
    return PlotAxis::checkBounds(PlotScale::Linear, minimum, maximum) == PlotAxis::BoundsError::None;
}

namespace PlotAxis {

BoundsError checkBounds(PlotScale scale, double minimum, double maximum)
{
    if (!std::isfinite(minimum) || !std::isfinite(maximum))
        return BoundsError::NotFinite;
    const Limits& limits = PlotAxis::limits(scale);
    if (scale == PlotScale::Linear) {
        if (minimum < limits.lowest || maximum > limits.highest)
            return BoundsError::OutOfRange;
        if (!(maximum >= minimum + limits.minimumSpan))
            return BoundsError::TooNarrow;
        if (maximum - minimum > limits.maximumSpan)
            return BoundsError::TooWide;
        return BoundsError::None;
    }
    if (minimum <= 0 || maximum <= 0)
        return BoundsError::NotPositive;
    if (minimum < limits.lowestCoordinate || maximum > limits.highestCoordinate)
        return BoundsError::OutOfRange;
    const double low = std::log10(minimum);
    const double high = std::log10(maximum);
    if (!(high - low >= limits.minimumSpan - logTolerance))
        return BoundsError::TooNarrow;
    if (high - low > limits.maximumSpan + logTolerance)
        return BoundsError::TooWide;
    return BoundsError::None;
}

Bounds defaultBounds(PlotScale scale)
{
    return scale == PlotScale::Log10 ? Bounds{0.01, 100} : Bounds{-10, 10};
}

void constrain(const Limits& limits, double& minimum, double& maximum)
{
    if (!std::isfinite(minimum) || !std::isfinite(maximum)) {
        minimum = qMax(limits.lowest, -limits.maximumSpan / 2);
        maximum = qMin(limits.highest, minimum + limits.maximumSpan);
        return;
    }
    if (maximum < minimum + limits.minimumSpan) {
        const double center = minimum + (maximum - minimum) / 2;
        minimum = center - limits.minimumSpan / 2;
        maximum = minimum + limits.minimumSpan;
    }
    double span = maximum - minimum;
    if (span >= limits.highest - limits.lowest) {
        minimum = limits.lowest;
        maximum = limits.highest;
        return;
    }
    if (span > limits.maximumSpan) {
        const double center = minimum + span / 2;
        minimum = center - limits.maximumSpan / 2;
        maximum = minimum + limits.maximumSpan;
        span = maximum - minimum;
    }
    if (minimum < limits.lowest) {
        minimum = limits.lowest;
        maximum = qMin(limits.highest, limits.lowest + span);
    } else if (maximum > limits.highest) {
        minimum = qMax(limits.lowest, limits.highest - span);
        maximum = limits.highest;
    }
}

bool zoom(const Limits& limits, double& minimum, double& maximum, double fraction, double factor)
{
    const double span = maximum - minimum;
    // Clamp the span rather than each bound, so that the point under the
    // anchor stays in place up to the limit.
    const double next = qBound(limits.minimumSpan, span * factor, limits.maximumSpan);
    if (factor < 1 ? next >= span * (1 - spanRounding) : next <= span * (1 + spanRounding))
        return false;
    const double value = minimum + span * fraction;
    minimum = value - next * fraction;
    maximum = minimum + next;
    return true;
}

void pan(const Limits& limits, double& minimum, double& maximum, double offset)
{
    minimum += offset;
    maximum += offset;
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
    const double unitsPerPixel = qMax(view.width() / room.width(), view.height() / room.height());
    if (!positiveFinite(unitsPerPixel))
        return {};
    QRectF graph(0, 0, qMin(room.width(), view.width() / unitsPerPixel),
                 qMin(room.height(), view.height() / unitsPerPixel));
    graph.moveCenter(room.center());
    return graph;
}

Viewport resizeEqualViewport(const Limits& limits, const PlotRange& reference, const QRectF& room,
                             double unitsPerPixel)
{
    if (!hasDrawableArea(room) || !positiveFinite(unitsPerPixel) || !validViewport(limits, reference)) {
        return {reference, {}};
    }
    // At very small sizes the graph may need to show more units per pixel
    // to keep both spans above the minimum. At the maximum span, inset the
    // graph where the range cannot grow any further.
    unitsPerPixel = qMax(unitsPerPixel, limits.minimumSpan / qMin(room.width(), room.height()));
    const PlotRange view = centeredView(limits, reference, room.size(), unitsPerPixel);
    const QRectF scaleRoom(0, 0, qMin(room.width(), view.width() / unitsPerPixel),
                           qMin(room.height(), view.height() / unitsPerPixel));
    QRectF graph = graphForEqualSpans(view, scaleRoom);
    graph.moveCenter(room.center());
    return {view, graph};
}

Viewport equalViewport(const Limits& limits, const PlotRange& view, const QRectF& room,
                       std::optional<Qt::Orientation> fixedAxis)
{
    if (!hasDrawableArea(room) || !validViewport(limits, view))
        return {view, {}};

    const double xUnitsPerPixel = view.width() / room.width();
    const double yUnitsPerPixel = view.height() / room.height();
    const double unitsPerPixel = fixedAxis == Qt::Horizontal ? xUnitsPerPixel
        : fixedAxis == Qt::Vertical ? yUnitsPerPixel : qMax(xUnitsPerPixel, yUnitsPerPixel);
    if (!positiveFinite(unitsPerPixel))
        return {view, {}};
    PlotRange next = centeredView(limits, view, room.size(), unitsPerPixel);
    // Keep an unchanged axis exact, including its rounding at the limits.
    if (fixedAxis == Qt::Horizontal || (!fixedAxis && next.width() <= view.width() * (1 + 1e-12))) {
        next.xMin = view.xMin;
        next.xMax = view.xMax;
    }
    if (fixedAxis == Qt::Vertical || (!fixedAxis && next.height() <= view.height() * (1 + 1e-12))) {
        next.yMin = view.yMin;
        next.yMax = view.yMax;
    }
    return {next, graphForEqualSpans(next, room)};
}

double equalZoomFactor(const Limits& limits, const PlotRange& view, double factor)
{
    if (!positiveFinite(view.width()) || !positiveFinite(view.height()) || std::isnan(factor))
        return 1;
    const double minimum = limits.minimumSpan / qMin(view.width(), view.height());
    const double maximum = limits.maximumSpan / qMax(view.width(), view.height());
    const double next = qBound(qMin(minimum, maximum), factor, maximum);
    return std::abs(next - 1) <= spanRounding ? 1 : next;
}

}
