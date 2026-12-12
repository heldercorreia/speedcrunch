// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/parametricplotsampler.h"

#include "gui/plots/plotaxis.h"

#include <QtGlobal>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <utility>

namespace {

constexpr double undefined = std::numeric_limits<double>::quiet_NaN();

// All sizes are in pixels of the graph area.
constexpr double tolerancePx = ParametricPlotSampler::tolerance;
// A single inner sample that lies on a line this long or shorter vouches
// for its halves. Longer lines are split until their halves pass tests of
// their own, so that a detail between samples whose inner sample happens to
// lie on the line, or a turn back past an end, still shows.
constexpr double maxChordPx = 16;
// Points this far past an edge can still touch the visible part of a stroke.
constexpr double viewMarginPx = 4;
// Keeps screen arithmetic finite for huge values and infinities, while
// doubles still resolve far less than a pixel for points that close.
constexpr double screenLimitPx = 1e15;
// Across a jump or a pole, the line of the half that holds it keeps nearly
// all of its length on screen. A continuous curve keeps far less once the
// interval is short enough, even where it is very steep.
constexpr double minLengthKept = 0.99;
// The edges of the domain are always followed this many levels below the
// grid. Past that, only an end that still moves on screen gets closer.
constexpr int edgeDepth = 8;
// Grid values move by up to this share of a grid step, so that a curve with
// the period of the grid cannot fall on the same few points.
constexpr double gridJitter = 0.3;
// Places the grid offsets evenly, by the golden ratio.
constexpr double goldenRatioFraction = 0.6180339887498948482;
// Splits fall up to this share of an interval away from its middle.
constexpr double splitJitter = 0.1;
// After an interval looks rough, its parts count as rough for this many
// more levels. Across many turns, three samples can still happen to lie
// nearly on a line, but rarely this many times in a row.
constexpr int roughLevels = 4;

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

quint64 bitsOf(double value)
{
    quint64 bits;
    std::memcpy(&bits, &value, sizeof bits);
    return bits;
}

// A number from 0 to 1 that looks random, but depends only on a and b.
double unitHash(double a, double b)
{
    quint64 x = bitsOf(a) * 0x9e3779b97f4a7c15ULL ^ bitsOf(b);
    x ^= x >> 30;
    x *= 0xbf58476d1ce4e5b9ULL;
    x ^= x >> 27;
    x *= 0x94d049bb133111ebULL;
    x ^= x >> 31;
    return double(x >> 11) * 0x1.0p-53;
}

// Where the interval of t from a to b is split: near its middle, but not at
// the same share of every interval, so that splitting again and again cannot
// fall in step with a curve. The place depends only on the ends, so the
// values of t stay the same for every view.
double splitValue(double a, double b)
{
    const double fraction = 0.5 + splitJitter * (2 * unitHash(a, b) - 1);
    const double span = b - a;
    // Bounds near the ends of the double range can have a span past it.
    const double t = std::isfinite(span) ? std::fma(span, fraction, a) : a * (1 - fraction) + b * fraction;
    if (t > a && t < b)
        return t;
    // Only a few doubles lie between the ends.
    return a / 2 + b / 2;
}

// Orders the heap of waiting intervals: the lowest priority, then the lowest
// value of t, comes first, so the order is the same on every run.
template<typename Entry>
bool later(const Entry& a, const Entry& b)
{
    return a.priority > b.priority || (a.priority == b.priority && a.t > b.t);
}

}

void ParametricPlotSampler::start(const Viewport& view, const Domain& domain)
{
    start(view, domain, Limits{});
}

void ParametricPlotSampler::start(const Viewport& view, const Domain& domain, const Limits& limits)
{
    m_view = view;
    m_domain = domain;
    m_limits = limits;
    // A single value of t has no intervals.
    m_limits.gridIntervals = domain.first() < domain.last() ? qMax(1, limits.gridIntervals) : 0;
    m_limits.maxSamples = qMax(qsizetype(m_limits.gridIntervals) + 1, limits.maxSamples);
    m_limits.maxDepth = qMax(0, limits.maxDepth);
    m_gridIndex = 0;
    m_grids.clear();
    m_grid = 0;
    m_nodes.clear();
    m_nodes.reserve(2 * qsizetype(m_limits.gridIntervals) + 2);
    m_last = -1;
    m_low = QPointF(screenLimitPx, screenLimitPx);
    m_high = QPointF(-screenLimitPx, -screenLimitPx);
    m_pending.clear();
    m_evaluations = 0;
    m_roughBefore = false;
    m_limited = false;
    m_precisionLimited = false;
    m_phase = Phase::Grid;
}

void ParametricPlotSampler::startRestricted(const Viewport& view, double searchHalfWidth,
                                           const QVector<Domain>& pieces, const Limits& limits)
{
    start(view, {}, limits);
    double gridHalfWidth = searchHalfWidth;
    if (pieces.size() > 1 && limits.gridIntervals > 0) {
        const double hullHalfWidth = pieces.last().last() / 2 - pieces.first().first() / 2;
        // Keep the ordinary grid density when each continuous piece gets
        // its minimum from it. A remote piece can make the hull so wide
        // that this grid would give almost no samples to the actual curve.
        const double minimumWidth = (hullHalfWidth / limits.gridIntervals) * 2;
        if (hullHalfWidth > gridHalfWidth && std::all_of(pieces.cbegin(), pieces.cend(), [&](const Domain& piece) {
                return piece.first() == piece.last() || piece.last() / 2 - piece.first() / 2 >= minimumWidth;
            })) {
            gridHalfWidth = hullHalfWidth;
        }
    }
    qsizetype remaining = limits.maxSamples;
    for (const Domain& piece : pieces) {
        const double width = piece.last() / 2 - piece.first() / 2;
        const double share = gridHalfWidth > 0 ? qMin(1.0, width / gridHalfWidth) : 0;
        const int intervals = piece.first() < piece.last() ? qMax(2, int(limits.gridIntervals * share)) : 0;
        if (remaining < qsizetype(intervals) + 1) {
            m_limited = true;
            break;
        }
        remaining -= qsizetype(intervals) + 1;
        m_grids.append({piece, intervals});
    }
    if (m_grids.isEmpty()) {
        m_phase = Phase::Done;
    } else {
        m_nodes.reserve(2 * qMax(qsizetype(limits.gridIntervals) + 1, limits.maxSamples - remaining));
        m_domain = m_grids.first().domain;
        m_limits.gridIntervals = m_grids.first().intervals;
    }
}

double ParametricPlotSampler::gridValue(int index) const
{
    const double first = m_domain.first();
    const double last = m_domain.last();
    const int intervals = m_limits.gridIntervals;
    if (index <= 0)
        return first;
    if (index >= intervals)
        return last;
    const bool axis = m_limits.radialEnvelope && first == 0 && last == 1 && (4 * qint64(index)) % intervals == 0;
    const double offset = axis ? 0 : gridJitter * (2 * std::fmod(index * goldenRatioFraction, 1.0) - 1);
    const double fraction = (index + offset) / intervals;
    const double span = last - first;
    // Bounds near the ends of the double range can have a span past it.
    const double t = std::isfinite(span) ? std::fma(span, fraction, first) : first * (1 - fraction) + last * fraction;
    return qBound(first, t, last);
}

ParametricPlotSampler::Node ParametricPlotSampler::node(double t, const QPointF& point) const
{
    Node result{t, point, {}, !std::isnan(point.x()) && !std::isnan(point.y())};
    if (result.defined) {
        if (m_limits.radialClip > 0) {
            result.radius = std::hypot(point.x(), point.y());
            if (result.radius > m_limits.radialClip)
                result.point *= m_limits.radialClip / result.radius;
        }
        // The Y axis grows upward, the screen downward. Lengths are the same.
        const double x = (result.point.x() - m_view.xMin) / (m_view.xMax - m_view.xMin) * m_view.width;
        const double y = (m_view.yMax - result.point.y()) / (m_view.yMax - m_view.yMin) * m_view.height;
        result.far = !(std::abs(x) <= screenLimitPx && std::abs(y) <= screenLimitPx);
        result.pixel = {qBound(-screenLimitPx, x, screenLimitPx), qBound(-screenLimitPx, y, screenLimitPx)};
    }
    return result;
}

bool ParametricPlotSampler::visible(const QPointF& pixel) const
{
    return pixel.x() >= -viewMarginPx && pixel.x() <= m_view.width + viewMarginPx && pixel.y() >= -viewMarginPx
        && pixel.y() <= m_view.height + viewMarginPx;
}

bool ParametricPlotSampler::visible(const QPointF& a, const QPointF& b, double margin) const
{
    const double near = viewMarginPx + margin;
    return qMax(a.x(), b.x()) >= -near && qMin(a.x(), b.x()) <= m_view.width + near && qMax(a.y(), b.y()) >= -near
        && qMin(a.y(), b.y()) <= m_view.height + near;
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
        // An interval gets its inner sample also where its ends lie close
        // together or off the view, so that a turn between two samples at
        // the same place still shows.
        gap.chord = clippedLength(left.pixel, right.pixel);
        gap.active = true;
    } else if (left.defined != right.defined) {
        // Find where the curve stops having points. Its last point so far
        // may lie off the view while the curve on the way there does not.
        gap.active = true;
    }
    return gap;
}

bool ParametricPlotSampler::split(const Node& left, const Node& middle, const Node& right, Gap& leftGap,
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
        const double span = right.t - left.t;
        const double fraction = std::isfinite(span) ? (middle.t - left.t) / span : 0.5;
        const bool closeRays = m_limits.radialEnvelope && span <= m_limits.closeRays;
        const double deviation = m_limits.radialEnvelope && !closeRays
            ? length(m, a + fraction * (b - a)) : distanceToSegment(m, a, b);
        const double whole = length(a, b);
        const double chord = clippedLength(a, b);
        const double first = length(a, m);
        const double second = length(m, b);
        // Nearly all the change of a jump lies in one half, so the inner
        // sample can lie on the line and still hide a gap.
        const double evenShare = qMin(fraction, 1 - fraction) / 2;
        const bool abrupt = whole > tolerancePx && (first < whole * evenShare || second < whole * evenShare);
        // A curve that runs past an end and back, or around and back to
        // where it started, travels much farther than the line between the
        // ends, even when all three samples lie close together.
        const bool detour = first + second - whole > tolerancePx;
        const bool far = left.far || middle.far || right.far;
        // Where the line has shrunk to a small share of the line across the
        // interval before, its ends and inner sample can lie close together
        // only by chance, as after whole turns, so a test that passes needs
        // another level to confirm it. Even where the curve slows down to a
        // stop, a line keeps a larger share.
        const bool collapsed = gap.parentLength > tolerancePx && 8 * whole < gap.parentLength;
        bool mayEnterView = false;
        if (m_limits.radialClip > 0) {
            const double low = qMin(left.radius, qMin(middle.radius, right.radius));
            const double linear = std::fma(fraction, right.radius - left.radius, left.radius);
            const double bend = std::abs(middle.radius - linear);
            // These chords lie outside the rectangle even with rounding.
            // Look closer if the original lengths or a recent test suggest
            // an inward turn, even when the capped points all look flat.
            const double clear = low - 0.9 * m_limits.radialClip;
            if (clear > 2 * bend && gap.rough == 0) {
                leftGap.validated = rightGap.validated = true;
                return false;
            }
            mayEnterView = low > m_limits.radialClip && clear < 2 * bend;
            // The same for rays that end before the view.
            if (m_limits.radialNear > 0) {
                const double high = qMax(left.radius, qMax(middle.radius, right.radius));
                const double inner = m_limits.radialNear - high;
                if (inner > 2 * bend && gap.rough == 0) {
                    leftGap.validated = rightGap.validated = true;
                    return false;
                }
                mayEnterView = mayEnterView || (inner > 0 && inner < 2 * bend);
            }
        }
        const bool failed = far || deviation > tolerancePx || abrupt || detour || collapsed || mayEnterView;
        // The curve between the samples strays from their lines about as far
        // as the inner sample does from the line between the ends, as on an
        // arc whose samples all lie past an edge of the view while its bulge
        // crosses it. Where the inner sample strays far for the length of
        // its lines, or the curve runs back nearly as far as it went, the
        // samples are too far apart to tell, as across many turns: the curve
        // may reach any place it reaches elsewhere.
        const bool looksRough = failed && (8 * deviation >= qMax(first, second) || first + second >= 2 * whole);
        const int rough = looksRough ? roughLevels : qMax(0, gap.rough - 1);
        const bool reachable = failed && rough > 0 && curveVisible();
        const QPointF low(qMin(qMin(a.x(), m.x()), b.x()), qMin(qMin(a.y(), m.y()), b.y()));
        const QPointF high(qMax(qMax(a.x(), m.x()), b.x()), qMax(qMax(a.y(), m.y()), b.y()));
        // Where none of that reaches the view, nothing of this part shows,
        // and no line joins the samples, as none was tested.
        if (!m_limits.radialEnvelope && !reachable && !visible(low, high, deviation))
            return looksRough;
        // A half whose ends lie close together can still hide a turn, as
        // between two samples at the same height on either side of a peak,
        // so each half of a part that failed gets its own test. Where the
        // interval looked rough lately, three samples across whole turns can
        // still pass by chance, so the halves of a pass get tests of their
        // own once more.
        const bool confirm = !failed && gap.rough > 0;
        const bool needed = failed || confirm || (chord > maxChordPx && !closeRays);
        const auto half = [&](const QPointF& p, const QPointF& q, Gap& out) {
            out.chord = clippedLength(p, q);
            out.reach = deviation;
            out.rough = confirm ? 0 : rough;
            out.parentLength = whole;
            out.stagnant = chord > tolerancePx && out.chord >= minLengthKept * chord ? gap.stagnant + 1 : 0;
            out.active = needed && (m_limits.radialEnvelope || reachable || visible(p, q, deviation));
            // A single inner sample vouches for a short line only: the
            // halves of a long one need tests of their own.
            out.validated = !needed;
        };
        half(a, m, leftGap);
        half(m, b, rightGap);
        return looksRough;
    }
    if (left.defined && right.defined) {
        // A gap in the domain between two points: two edges to find.
        leftGap.active = visible(left.pixel);
        rightGap.active = visible(right.pixel);
        return false;
    }
    if (!left.defined && !right.defined)
        return false;

    // An edge of the domain. Track how far the defined end moves as it gets
    // closer: a moving end means the curve still changes on the way there.
    const bool leftDefined = left.defined;
    const Node& defined = leftDefined ? left : right;
    if (middle.defined) {
        Gap& inner = leftDefined ? leftGap : rightGap;
        Gap& edge = leftDefined ? rightGap : leftGap;
        inner = freshGap(defined, middle, depth);
        // The curve on the way to the edge can stray about as far as its
        // last step, or anywhere where its steps keep their length.
        const double movement = length(middle.pixel, defined.pixel);
        const bool wild = movement > tolerancePx && 2 * movement >= gap.edgeMovement;
        edge.edgeMovement = movement;
        edge.active = (visible(middle.pixel, middle.pixel, movement) || (wild && curveVisible()))
            && (depth < edgeDepth || movement > tolerancePx / 4);
    } else {
        Gap& edge = leftDefined ? leftGap : rightGap;
        const double movement = gap.edgeMovement;
        edge.edgeMovement = movement;
        edge.active = visible(defined.pixel, defined.pixel, std::isnan(movement) ? 0 : movement)
            && (depth < edgeDepth || std::isnan(movement) || movement > tolerancePx / 4);
    }
    return false;
}

void ParametricPlotSampler::include(const Node& sample)
{
    if (!sample.defined)
        return;
    m_low = {qMin(m_low.x(), sample.pixel.x()), qMin(m_low.y(), sample.pixel.y())};
    m_high = {qMax(m_high.x(), sample.pixel.x()), qMax(m_high.y(), sample.pixel.y())};
}

bool ParametricPlotSampler::curveVisible() const
{
    // The curve reaches past its samples, by more where they lie farther
    // apart, so the box grows with its size.
    const double margin = (m_high.x() - m_low.x() + m_high.y() - m_low.y()) / 8;
    return m_low.x() <= m_high.x() && visible(m_low, m_high, margin);
}

void ParametricPlotSampler::schedule(qsizetype index)
{
    const Node& left = m_nodes.at(index);
    const Gap& gap = left.gap;
    if (!gap.active)
        return;
    // The intervals of the grid come first, so every part of the interval
    // of t gets a look. After that, an interval that halves its length on
    // screen with each level keeps about the same priority all the way down,
    // and one that does not falls behind by a level each time.
    double priority = -1;
    if (gap.depth > 0) {
        const double size = qMax(std::isnan(gap.chord) ? 0 : gap.chord, qMax(gap.reach, tolerancePx));
        priority = gap.depth + std::log2(size / tolerancePx);
    }
    m_pending.push_back({priority, left.t, index});
    std::push_heap(m_pending.begin(), m_pending.end(), later<Pending>);
}

void ParametricPlotSampler::settle(qsizetype index, Limit limit)
{
    Node& left = m_nodes[index];
    const Node& right = m_nodes.at(left.next);
    Gap& gap = left.gap;
    gap.active = false;
    if (!left.defined || !right.defined) {
        // An edge found as closely as the pass allows is found.
        if (limit == Limit::Samples)
            m_limited = true;
        return;
    }
    // A line that kept its length while the interval shrank as far as the
    // pass allows crosses a jump or a pole. One that only ran out of samples
    // may as well cross many turns.
    if (gap.stagnant >= 1 && gap.chord > tolerancePx && limit != Limit::Samples) {
        gap.broken = true;
        return;
    }
    // The line stays out, and the note about the sampling limit shows
    // unless neither the line nor the curve it stands for can stray far
    // enough to see.
    if (!(gap.chord > tolerancePx || gap.reach > tolerancePx))
        return;
    if (limit == Limit::Precision)
        m_precisionLimited = true;
    else
        m_limited = true;
}

void ParametricPlotSampler::finishGrid()
{
    for (qsizetype i = m_nodes.isEmpty() ? -1 : 0; i >= 0 && m_nodes.at(i).next >= 0; i = m_nodes.at(i).next) {
        Node& left = m_nodes[i];
        if (left.gap.broken)
            continue;
        const Node& right = m_nodes.at(left.next);
        left.gap = freshGap(left, right, 0);
        schedule(i);
    }
    if (m_last >= 0)
        m_nodes[m_last].gap = Gap{};
    m_phase = m_pending.empty() ? Phase::Done : Phase::Refine;
}

bool ParametricPlotSampler::step(const Function& function)
{
    if (m_phase == Phase::Grid) {
        const auto nextGrid = [&]() {
            if (m_grid + 1 >= m_grids.size())
                return false;
            const auto& grid = m_grids.at(++m_grid);
            m_domain = grid.domain;
            m_limits.gridIntervals = grid.intervals;
            m_gridIndex = 0;
            return true;
        };
        while (m_gridIndex <= m_limits.gridIntervals || nextGrid()) {
            const double t = gridValue(m_gridIndex);
            const bool newPiece = m_gridIndex == 0 && m_grid > 0;
            // Values that round to the same double count once.
            if (!newPiece && m_last >= 0 && !(t > m_nodes.at(m_last).t)) {
                ++m_gridIndex;
                continue;
            }
            const std::optional<QPointF> point = function(t);
            if (!point)
                return false;
            ++m_evaluations;
            ++m_gridIndex;
            m_nodes.append(node(t, *point));
            include(m_nodes.constLast());
            const qsizetype index = m_nodes.size() - 1;
            if (m_last >= 0) {
                m_nodes[m_last].next = index;
                m_nodes[m_last].gap.broken = newPiece;
            }
            m_last = index;
            if (m_gridIndex > m_limits.gridIntervals && m_grid + 1 >= m_grids.size())
                finishGrid();
            return true;
        }
        finishGrid();
        return true;
    }

    while (m_phase == Phase::Refine) {
        if (m_pending.empty()) {
            m_phase = Phase::Done;
            break;
        }
        if (m_evaluations >= m_limits.maxSamples) {
            for (const Pending& pending : m_pending)
                settle(pending.node, Limit::Samples);
            m_pending.clear();
            m_phase = Phase::Done;
            break;
        }
        const qsizetype index = m_pending.front().node;
        const auto pop = [&]() {
            std::pop_heap(m_pending.begin(), m_pending.end(), later<Pending>);
            m_pending.pop_back();
        };
        Node left = m_nodes.at(index);
        const Node& right = m_nodes.at(left.next);
        // An interval of the grid next to one that looked rough may be
        // rough too.
        if (left.gap.depth == 0)
            left.gap.rough = m_roughBefore ? roughLevels : 0;
        const double middle = splitValue(left.t, right.t);
        if (!(middle > left.t && middle < right.t) || right.t - left.t <= m_limits.minInterval) {
            pop();
            settle(index, Limit::Precision);
            continue;
        }
        if (left.gap.depth >= m_limits.maxDepth) {
            pop();
            settle(index, Limit::Depth);
            continue;
        }
        const std::optional<QPointF> point = function(middle);
        if (!point)
            return false;
        pop();
        ++m_evaluations;
        Node middleNode = node(middle, *point);
        include(middleNode);
        Gap leftGap;
        const bool rough = split(left, middleNode, right, leftGap, middleNode.gap);
        if (left.gap.depth == 0)
            m_roughBefore = rough;
        middleNode.next = left.next;
        m_nodes.append(middleNode);
        const qsizetype middleIndex = m_nodes.size() - 1;
        Node& leftNode = m_nodes[index];
        leftNode.gap = leftGap;
        leftNode.next = middleIndex;
        schedule(index);
        schedule(middleIndex);
        return true;
    }
    return true;
}

bool ParametricPlotSampler::joined(const Node& left) const
{
    // Only a line that a test vouches for, even where its ends lie close
    // together: between them, the curve can go anywhere.
    return left.next >= 0 && left.defined && m_nodes.at(left.next).defined && left.gap.validated
        && !left.gap.broken;
}

bool ParametricPlotSampler::unresolved(const Node& left) const
{
    return left.next >= 0 && left.defined && m_nodes.at(left.next).defined && !left.gap.validated
        && !left.gap.broken;
}

QVector<QPointF> ParametricPlotSampler::curve(QVector<double>* parameters) const
{
    QVector<QPointF> result;
    result.reserve(m_nodes.size() + m_nodes.size() / 8 + 1);
    const QPointF separator(undefined, undefined);
    if (parameters) {
        parameters->clear();
        parameters->reserve(result.capacity());
    }
    const auto append = [&](const QPointF& point, double t) {
        result.append(point);
        if (parameters)
            parameters->append(t);
    };
    bool open = false;
    // Whether the curve before the sample is unknown.
    bool unknownBefore = false;
    for (qsizetype i = m_nodes.isEmpty() ? -1 : 0; i >= 0; i = m_nodes.at(i).next) {
        const Node& sample = m_nodes.at(i);
        const bool unknownAfter = unresolved(sample);
        if (!sample.defined) {
            if (std::exchange(open, false))
                append(separator, undefined);
        } else if (open || (!unknownBefore && !unknownAfter) || joined(sample)) {
            // A sample that no line reaches is a dot where the curve has
            // a single point, but not where the curve around it is unknown,
            // so that what could not be followed does not turn into dots.
            append({finiteCoordinate(sample.point.x()), finiteCoordinate(sample.point.y())}, sample.t);
            open = true;
            if (!joined(sample)) {
                append(separator, undefined);
                open = false;
            }
        }
        unknownBefore = unknownAfter;
    }
    return result;
}

QVector<ParametricPlotSampler::Sample> ParametricPlotSampler::samples() const
{
    QVector<Sample> result;
    result.reserve(m_nodes.size());
    for (qsizetype i = m_nodes.isEmpty() ? -1 : 0; i >= 0; i = m_nodes.at(i).next) {
        const Node& sample = m_nodes.at(i);
        const bool between = sample.next >= 0 && sample.defined && m_nodes.at(sample.next).defined;
        result.append({sample.t, sample.point, between && !joined(sample), unresolved(sample),
                       m_limits.radialClip > 0 && sample.radius > m_limits.radialClip});
    }
    return result;
}

std::optional<ParametricPlotSampler::Endpoint> ParametricPlotSampler::startPoint() const
{
    if (m_nodes.isEmpty())
        return std::nullopt;
    const Node& node = m_nodes.constFirst();
    if (node.t != m_domain.first() || !node.defined || !std::isfinite(node.point.x())
        || !std::isfinite(node.point.y())) {
        return std::nullopt;
    }
    return Endpoint{node.point, m_domain.lowerIncluded};
}

std::optional<ParametricPlotSampler::Endpoint> ParametricPlotSampler::endPoint() const
{
    // The last value of the grid is evaluated last.
    if (m_phase == Phase::Grid || m_last < 0)
        return std::nullopt;
    const Node& node = m_nodes.at(m_last);
    if (node.t != m_domain.last() || !node.defined || !std::isfinite(node.point.x())
        || !std::isfinite(node.point.y())) {
        return std::nullopt;
    }
    return Endpoint{node.point, m_domain.upperIncluded};
}
