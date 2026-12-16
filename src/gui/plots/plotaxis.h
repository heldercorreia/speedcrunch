// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTAXIS_H
#define GUI_PLOTAXIS_H

#include <QRectF>

#include <cmath>
#include <limits>
#include <optional>

// How an axis of a plot places coordinates on the screen.
//
// Each axis has its own scale. A plot places points by their transformed
// coordinates, which change linearly across the screen: the coordinates
// themselves on a linear axis, and their base 10 logarithms on a
// logarithmic one. Samplers, navigation and the grid all work in
// transformed coordinates. Expressions always get and give the original
// coordinates: a scale never changes what an expression means, and never
// applies a logarithm to its inputs or its values.
//
// A logarithmic axis shows only coordinates above zero. Zero, negative
// values and values without a real value have no transformed coordinate on
// it, so a curve has a gap wherever its coordinates leave that domain.
enum class PlotScale { Linear, Log10 };

struct PlotScales {
    PlotScale x = PlotScale::Linear;
    PlotScale y = PlotScale::Linear;

    bool linear() const { return x == PlotScale::Linear && y == PlotScale::Linear; }
    // Whether both axes could show the same screen distance per step: per
    // unit on linear axes, per decade on logarithmic ones. Axes with
    // different scales have no common step.
    bool canHaveEqualAxes() const { return x == y; }
    bool operator==(const PlotScales& other) const { return x == other.x && y == other.y; }
    bool operator!=(const PlotScales& other) const { return !(*this == other); }
};

namespace PlotAxis {

// Where a view can go along one axis. The span of a view is its maximum
// minus its minimum in transformed coordinates: units on a linear axis,
// decades on a logarithmic one. Navigation keeps a view within these
// limits, and bounds typed in must suit them.
struct Limits {
    // The lowest and highest coordinates, transformed.
    double lowest;
    double highest;
    double minimumSpan;
    double maximumSpan;
    // The same coordinates, original, as people type them.
    double lowestCoordinate;
    double highestCoordinate;
    PlotScale scale;
};

// The farthest coordinate that sampling works with, also outside the view.
// It leaves room to subtract coordinates before reaching double overflow.
inline constexpr double linearCoordinateLimit = std::numeric_limits<double>::max() / 4;
// A linear axis shows coordinates from -100 to 100. Farther out, zooming back
// in would easily end far from the curves, or stop at the precision limit. The
// narrowest view about zero is -0.01 to 0.01.
inline constexpr Limits linearLimits{-100, 100, 0.02, 200, -100, 100, PlotScale::Linear};
// A logarithmic axis shows 0.01 to 12 decades between 1e-100 and 1e100.
inline constexpr Limits logLimits{-100, 100, 0.01, 12, 1e-100, 1e100, PlotScale::Log10};

constexpr const Limits& limits(PlotScale scale)
{
    return scale == PlotScale::Log10 ? logLimits : linearLimits;
}

}

// The bounds of a plot view, in original or in transformed coordinates.
struct PlotRange {
    double xMin = -10;
    double xMax = 10;
    double yMin = -10;
    double yMax = 10;

    double width() const { return xMax - xMin; }
    double height() const { return yMax - yMin; }
    bool operator==(const PlotRange& other) const
    {
        return xMin == other.xMin && xMax == other.xMax && yMin == other.yMin && yMax == other.yMax;
    }

    // Whether bounds suit a linear axis.
    static bool validAxis(double minimum, double maximum);
};

namespace PlotAxis {

// The transformed coordinate of an original one, NaN where the axis cannot
// show it. An infinity above zero stays one on a logarithmic axis.
inline double forward(PlotScale scale, double value)
{
    if (scale == PlotScale::Linear)
        return value;
    return value > 0 ? std::log10(value) : std::numeric_limits<double>::quiet_NaN();
}

// The original coordinate of a transformed one.
inline double inverse(PlotScale scale, double value)
{
    return scale == PlotScale::Linear ? value : std::pow(10.0, value);
}

// Whether the axis can show a coordinate: any finite one on a linear axis,
// and finite ones above zero on a logarithmic axis.
inline bool representable(PlotScale scale, double value)
{
    return std::isfinite(value) && (scale == PlotScale::Linear || value > 0);
}

struct Bounds {
    double minimum;
    double maximum;
    bool operator==(const Bounds& other) const { return minimum == other.minimum && maximum == other.maximum; }
};

// Why bounds in original coordinates do not suit an axis.
enum class BoundsError { None, NotFinite, NotPositive, NotIncreasing, OutOfRange, TooNarrow, TooWide };
BoundsError checkBounds(PlotScale scale, double minimum, double maximum);
BoundsError checkTransformedBounds(const Limits& limits, double minimum, double maximum);

// The separation needed for distinct samples at these transformed bounds.
double sampleResolution(const Limits& limits, double minimum, double maximum);
// The span that fits the sampler's grid and a midpoint per interval. Views
// always have more, but the range of a curve to fit can have less.
double samplingSpan(const Limits& limits, double minimum, double maximum);

// The bounds of a new view, in original coordinates: -10 to 10 on a linear
// axis, and 0.01 to 100 on a logarithmic one.
Bounds defaultBounds(PlotScale scale);

// Brings transformed bounds within the limits. A view that is too narrow
// grows and one that is too wide shrinks, both around their middle, and a
// view past the lowest or highest coordinate moves back by just enough, so
// that it keeps its span.
void constrain(const Limits& limits, double& minimum, double& maximum);

// Zooms transformed bounds by a factor below 1 to zoom in, or above 1 to
// zoom out, so that the point at the fraction of the view from its minimum
// stays there. The factor stops at the span limits. constrain() then moves
// the view within the coordinate limits, by as little as it needs. Returns
// false at a span limit, where the bounds stay as they are.
bool zoom(const Limits& limits, double& minimum, double& maximum, double fraction, double factor);

// Moves transformed bounds by an offset, as far as the coordinate limits
// allow. The span stays the same. On a logarithmic axis this multiplies both
// original bounds by the same factor.
void pan(const Limits& limits, double& minimum, double& maximum, double offset);

// The bounds that an axis takes when it changes to a scale, in original
// coordinates. Bounds that suit the scale stay. Toward a logarithmic scale,
// the axis shows the part above zero of its view, at most 12 decades below
// its maximum, and four decades below the maximum where the view reaches
// zero. With no part above zero, it shows the default bounds. Toward a
// linear scale, the axis takes the nearest valid view. The result always
// suits the scale.
Bounds boundsFor(PlotScale scale, double minimum, double maximum);

// Whole views, from original to transformed coordinates and back.
PlotRange forward(const PlotScales& scales, const PlotRange& range);
PlotRange inverse(const PlotScales& scales, const PlotRange& range);
// The bounds of a new view on both axes, in original coordinates.
PlotRange defaultRange(const PlotScales& scales);

// A viewport in transformed coordinates and the rectangle that draws it.
// The rectangle can be inset when the axis limits prevent using all the room.
struct Viewport {
    PlotRange view;
    QRectF graph;
};

// Expands the view about its center to show equal steps on both axes. With a
// fixed axis, keeps its bounds and matches the other axis to it instead.
Viewport equalViewport(const Limits& limits, const PlotRange& view, const QRectF& room,
                       std::optional<Qt::Orientation> fixedAxis = std::nullopt);

// Keeps the reference center and scale as the drawable area changes.
Viewport resizeEqualViewport(const Limits& limits, const PlotRange& reference, const QRectF& room,
                             double referenceWidth);

// Fits the existing spans at equal scale within the available area.
QRectF graphForEqualSpans(const PlotRange& view, const QRectF& room);

// Limits a proportional zoom to a single factor that suits both axes.
double equalZoomFactor(const Limits& limits, const PlotRange& view, double factor);

}

#endif
