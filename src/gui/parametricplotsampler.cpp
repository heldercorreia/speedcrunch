// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/parametricplotsampler.h"

#include "gui/plotaxis.h"

#include <QtGlobal>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace {

constexpr double undefined = std::numeric_limits<double>::quiet_NaN();

// All sizes are in pixels of the graph area. Lines closer than this to the
// curve look the same as the curve.
constexpr double tolerancePx = 0.5;
// Longer lines on screen are always split, so that a detail between two
// samples whose middle happens to lie on the line still gets a chance to
// show.
constexpr double maxChordPx = 16;
// Points this far past an edge can still touch the visible part of a stroke.
constexpr double viewMarginPx = 4;
// Keeps screen arithmetic finite for huge values and infinities.
constexpr double screenLimitPx = 1e9;
// Across a jump or a pole, the line of the half that holds it keeps nearly
// all of its length on screen. A continuous curve keeps far less once the
// interval is short enough, even where it is very steep.
constexpr double minLengthKept = 0.99;
// Levels of halving below the grid. Past this, no curve that the axes can
// resolve still looks like a jump.
constexpr int maxDepth = 48;
// The edges of the domain are always followed this many levels below the
// grid. Past that, only an end that still moves on screen gets closer.
constexpr int edgeDepth = 8;
// Grid values move by up to this share of a grid step, so that a curve with
// the period of the grid cannot fall on the same few points.
constexpr double gridJitter = 0.3;
// Places the grid offsets evenly, by the golden ratio.
constexpr double goldenRatioFraction = 0.6180339887498948482;

double length(const QPointF& a, const QPointF& b)
{
    return std::hypot(b.x() - a.x(), b.y() - a.y());
}

double distanceToSegment(const QPointF& point, const QPointF& a, const QPointF& b)
{
    const double dx = b.x() - a.x();
    const double dy = b.y() - a.y();
    const double lengthSquared = dx * dx + dy * dy;
    const double t = lengthSquared > 0
        ? qBound(0.0, ((point.x() - a.x()) * dx + (point.y() - a.y()) * dy) / lengthSquared, 1.0)
        : 0.0;
    return std::hypot(point.x() - (a.x() + t * dx), point.y() - (a.y() + t * dy));
}

// Keeps a far point finite, as PlotCanvas expects of every point of a
// contour, without moving it into any view.
double finiteCoordinate(double value)
{
    return qBound(-PlotAxis::linearCoordinateLimit, value, PlotAxis::linearCoordinateLimit);
}

}

void ParametricPlotSampler::start(const Viewport& view, const Domain& domain, int gridIntervals, qsizetype maxSamples)
{
    m_view = view;
    m_domain = domain;
    // A single value of t has no intervals.
    m_gridIntervals = domain.first() < domain.last() ? qMax(1, gridIntervals) : 0;
    m_gridIndex = 0;
    m_maxSamples = qMax(qsizetype(m_gridIntervals) + 1, maxSamples);
    m_nodes.clear();
    m_nodes.reserve(m_gridIntervals + 1);
    m_next.clear();
    m_index = 0;
    m_nextActive = false;
    m_evaluations = 0;
    m_limited = false;
    m_precisionLimited = false;
    m_phase = Phase::Grid;
}

double ParametricPlotSampler::gridValue(int index) const
{
    const double first = m_domain.first();
    const double last = m_domain.last();
    if (index <= 0)
        return first;
    if (index >= m_gridIntervals)
        return last;
    const double offset = gridJitter * (2 * std::fmod(index * goldenRatioFraction, 1.0) - 1);
    const double fraction = (index + offset) / m_gridIntervals;
    const double span = last - first;
    // Bounds near the ends of the double range can have a span past it.
    const double t = std::isfinite(span) ? std::fma(span, fraction, first) : first * (1 - fraction) + last * fraction;
    return qBound(first, t, last);
}

ParametricPlotSampler::Node ParametricPlotSampler::node(double t, const QPointF& point) const
{
    Node result{t, point, {}, !std::isnan(point.x()) && !std::isnan(point.y()), {}};
    if (result.defined) {
        // The Y axis grows upward, the screen downward. Lengths are the same.
        const double x = (point.x() - m_view.xMin) / (m_view.xMax - m_view.xMin) * m_view.width;
        const double y = (m_view.yMax - point.y()) / (m_view.yMax - m_view.yMin) * m_view.height;
        result.pixel = {qBound(-screenLimitPx, x, screenLimitPx), qBound(-screenLimitPx, y, screenLimitPx)};
    }
    return result;
}

bool ParametricPlotSampler::visible(const QPointF& pixel) const
{
    return pixel.x() >= -viewMarginPx && pixel.x() <= m_view.width + viewMarginPx && pixel.y() >= -viewMarginPx
        && pixel.y() <= m_view.height + viewMarginPx;
}

bool ParametricPlotSampler::visible(const QPointF& a, const QPointF& b) const
{
    return qMax(a.x(), b.x()) >= -viewMarginPx && qMin(a.x(), b.x()) <= m_view.width + viewMarginPx
        && qMax(a.y(), b.y()) >= -viewMarginPx && qMin(a.y(), b.y()) <= m_view.height + viewMarginPx;
}

double ParametricPlotSampler::clippedLength(QPointF a, QPointF b) const
{
    // Keeps the part of the line from a to b where p * s <= q, for s from 0
    // to 1, on each side of the view.
    const QPointF delta = b - a;
    double first = 0;
    double last = 1;
    const auto keep = [&](double p, double q) {
        if (p == 0)
            return q >= 0;
        const double s = q / p;
        if (p < 0) {
            if (s > last)
                return false;
            first = qMax(first, s);
        } else {
            if (s < first)
                return false;
            last = qMin(last, s);
        }
        return true;
    };
    const double low = -viewMarginPx;
    if (!keep(-delta.x(), a.x() - low) || !keep(delta.x(), m_view.width + viewMarginPx - a.x())
        || !keep(-delta.y(), a.y() - low) || !keep(delta.y(), m_view.height + viewMarginPx - a.y())) {
        return 0;
    }
    return (last - first) * std::hypot(delta.x(), delta.y());
}

ParametricPlotSampler::Gap ParametricPlotSampler::freshGap(const Node& left, const Node& right, int depth) const
{
    Gap gap;
    gap.depth = depth;
    if (left.defined && right.defined) {
        gap.chord = clippedLength(left.pixel, right.pixel);
        gap.active = gap.chord > tolerancePx;
    } else if (left.defined != right.defined) {
        // Find where the curve stops having points, where that shows.
        gap.active = visible(left.defined ? left.pixel : right.pixel);
    }
    return gap;
}

void ParametricPlotSampler::split(const Node& left, const Node& middle, const Node& right, Gap& leftGap,
                                  Gap& rightGap) const
{
    const Gap& gap = left.gap;
    const int depth = gap.depth + 1;
    leftGap = Gap{};
    rightGap = Gap{};
    leftGap.depth = depth;
    rightGap.depth = depth;

    if (left.defined && middle.defined && right.defined) {
        const QPointF& a = left.pixel;
        const QPointF& m = middle.pixel;
        const QPointF& b = right.pixel;
        // Nothing of this part shows, unless the curve leaves and comes back
        // between the samples, which the grid is dense enough to see.
        const QPointF low(qMin(qMin(a.x(), m.x()), b.x()), qMin(qMin(a.y(), m.y()), b.y()));
        const QPointF high(qMax(qMax(a.x(), m.x()), b.x()), qMax(qMax(a.y(), m.y()), b.y()));
        if (!visible(low, high))
            return;
        const double whole = length(a, b);
        const double chord = clippedLength(a, b);
        // Nearly all the change of a jump lies in one half, so the middle
        // can lie on the line and still hide a gap.
        const bool abrupt = whole > tolerancePx && (length(a, m) < whole / 4 || length(m, b) < whole / 4);
        const bool needed = distanceToSegment(m, a, b) > tolerancePx || chord > maxChordPx || abrupt;
        // A half whose ends lie close together can still hide a turn, as
        // between two samples at the same height on either side of a peak,
        // so each half of a part that needs samples gets one.
        const auto half = [&](const QPointF& p, const QPointF& q, Gap& out) {
            out.chord = clippedLength(p, q);
            out.stagnant = chord > tolerancePx && out.chord >= minLengthKept * chord ? gap.stagnant + 1 : 0;
            out.active = needed && visible(p, q);
        };
        half(a, m, leftGap);
        half(m, b, rightGap);
        return;
    }
    if (left.defined && right.defined) {
        // A gap in the domain between two points: two edges to find.
        leftGap.active = visible(left.pixel);
        rightGap.active = visible(right.pixel);
        return;
    }
    if (!left.defined && !right.defined)
        return;

    // An edge of the domain. Track how far the defined end moves as it gets
    // closer: a moving end means the curve still changes on the way there.
    const bool leftDefined = left.defined;
    const Node& defined = leftDefined ? left : right;
    if (middle.defined) {
        Gap& inner = leftDefined ? leftGap : rightGap;
        Gap& edge = leftDefined ? rightGap : leftGap;
        inner = freshGap(defined, middle, depth);
        const double movement = length(middle.pixel, defined.pixel);
        edge.edgeMovement = movement;
        edge.active = visible(middle.pixel) && (depth < edgeDepth || movement > tolerancePx / 4);
    } else {
        Gap& edge = leftDefined ? leftGap : rightGap;
        edge.edgeMovement = gap.edgeMovement;
        edge.active = visible(defined.pixel)
            && (depth < edgeDepth || std::isnan(gap.edgeMovement) || gap.edgeMovement > tolerancePx / 4);
    }
}

void ParametricPlotSampler::settle(Gap& gap, bool bothDefined, bool precision)
{
    gap.active = false;
    if (!bothDefined) {
        // An edge found as closely as the doubles allow is found.
        if (!precision)
            m_limited = true;
        return;
    }
    // A line that kept its length while the interval shrank crosses a jump
    // or a pole.
    if (gap.stagnant >= 1 && gap.chord > tolerancePx) {
        gap.broken = true;
        return;
    }
    // A part too short to see, such as the half beside a jump, shows all it
    // can.
    if (!(gap.chord > tolerancePx))
        return;
    if (precision)
        m_precisionLimited = true;
    else
        m_limited = true;
}

void ParametricPlotSampler::finishGrid()
{
    bool active = false;
    for (qsizetype i = 0; i + 1 < m_nodes.size(); ++i) {
        Gap& gap = m_nodes[i].gap;
        gap = freshGap(m_nodes.at(i), m_nodes.at(i + 1), 0);
        // Every interval of the grid gets its middle, also where its ends
        // lie close together or off the view, so that a turn between two
        // samples at the same place still shows.
        gap.active = gap.active || (m_nodes.at(i).defined && m_nodes.at(i + 1).defined);
        active = active || gap.active;
    }
    if (!m_nodes.isEmpty())
        m_nodes.last().gap = Gap{};
    m_next.clear();
    m_index = 0;
    m_nextActive = false;
    m_phase = active ? Phase::Refine : Phase::Done;
}

void ParametricPlotSampler::finishLevel()
{
    if (!m_nodes.isEmpty()) {
        Node last = m_nodes.constLast();
        last.gap = Gap{};
        m_next.append(last);
    }
    m_nodes.swap(m_next);
    m_next.clear();
    m_index = 0;
    if (!std::exchange(m_nextActive, false))
        m_phase = Phase::Done;
}

bool ParametricPlotSampler::step(const Function& function)
{
    if (m_phase == Phase::Grid) {
        while (m_gridIndex <= m_gridIntervals) {
            const double t = gridValue(m_gridIndex);
            // Values that round to the same double count once.
            if (!m_nodes.isEmpty() && !(t > m_nodes.constLast().t)) {
                ++m_gridIndex;
                continue;
            }
            const std::optional<QPointF> point = function(t);
            if (!point)
                return false;
            ++m_evaluations;
            ++m_gridIndex;
            m_nodes.append(node(t, *point));
            if (m_gridIndex > m_gridIntervals)
                finishGrid();
            return true;
        }
        finishGrid();
        return true;
    }

    while (m_phase == Phase::Refine) {
        if (m_index + 1 >= m_nodes.size()) {
            finishLevel();
            continue;
        }
        const Node& left = m_nodes.at(m_index);
        const Node& right = m_nodes.at(m_index + 1);
        if (!left.gap.active) {
            m_next.append(left);
            ++m_index;
            continue;
        }
        const double middle = left.t / 2 + right.t / 2;
        const bool outOfSamples = m_evaluations >= m_maxSamples;
        if (!(middle > left.t && middle < right.t) || left.gap.depth >= maxDepth || outOfSamples) {
            Node settled = left;
            settle(settled.gap, left.defined && right.defined, !outOfSamples);
            m_next.append(settled);
            ++m_index;
            continue;
        }
        const std::optional<QPointF> point = function(middle);
        if (!point)
            return false;
        ++m_evaluations;
        Node leftNode = left;
        Node middleNode = node(middle, *point);
        split(left, middleNode, right, leftNode.gap, middleNode.gap);
        m_nextActive = m_nextActive || leftNode.gap.active || middleNode.gap.active;
        m_next.append(leftNode);
        m_next.append(middleNode);
        ++m_index;
        return true;
    }
    return true;
}

QVector<ParametricPlotSampler::Node> ParametricPlotSampler::nodes() const
{
    if (m_phase != Phase::Refine)
        return m_nodes;
    QVector<Node> result = m_next;
    result.append(m_nodes.mid(m_index));
    return result;
}

QVector<QPointF> ParametricPlotSampler::curve() const
{
    const QVector<Node> all = nodes();
    QVector<QPointF> result;
    result.reserve(all.size() + all.size() / 8 + 1);
    const QPointF separator(undefined, undefined);
    bool open = false;
    for (qsizetype i = 0; i < all.size(); ++i) {
        const Node& sample = all.at(i);
        if (!sample.defined) {
            if (std::exchange(open, false))
                result.append(separator);
            continue;
        }
        result.append({finiteCoordinate(sample.point.x()), finiteCoordinate(sample.point.y())});
        open = true;
        if (sample.gap.broken && i + 1 < all.size()) {
            result.append(separator);
            open = false;
        }
    }
    if (open)
        result.append(separator);
    return result;
}

QVector<ParametricPlotSampler::Sample> ParametricPlotSampler::samples() const
{
    const QVector<Node> all = nodes();
    QVector<Sample> result;
    result.reserve(all.size());
    for (const Node& sample : all)
        result.append({sample.t, sample.point, sample.gap.broken});
    return result;
}

std::optional<ParametricPlotSampler::Endpoint> ParametricPlotSampler::startPoint() const
{
    // The first sample is in m_next once a level has started.
    const QVector<Node>& first = m_phase == Phase::Refine && !m_next.isEmpty() ? m_next : m_nodes;
    if (first.isEmpty())
        return std::nullopt;
    const Node& node = first.constFirst();
    if (node.t != m_domain.first() || !node.defined || !std::isfinite(node.point.x())
        || !std::isfinite(node.point.y())) {
        return std::nullopt;
    }
    return Endpoint{node.point, m_domain.lowerIncluded};
}

std::optional<ParametricPlotSampler::Endpoint> ParametricPlotSampler::endPoint() const
{
    // The last sample stays in m_nodes until a level ends.
    if (m_phase == Phase::Grid || m_nodes.isEmpty())
        return std::nullopt;
    const Node& node = m_nodes.constLast();
    if (node.t != m_domain.last() || !node.defined || !std::isfinite(node.point.x())
        || !std::isfinite(node.point.y())) {
        return std::nullopt;
    }
    return Endpoint{node.point, m_domain.upperIncluded};
}
