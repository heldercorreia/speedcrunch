// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotintersectiongeometry.h"

#include <QSet>

#include <algorithm>
#include <cmath>

namespace PlotIntersections {
namespace {

constexpr int cellSize = 12;
constexpr double maxRunLength = 8;
constexpr qsizetype maxKnots = 63;
constexpr int maxCellsPerSegment = 1024;
constexpr int maxLocalComparisons = 512;
constexpr int maxNearbySegments = 96;

bool finite(const QPointF& point)
{
    return std::isfinite(point.x()) && std::isfinite(point.y());
}

double length(const QPointF& point)
{
    return std::hypot(point.x(), point.y());
}

double fraction(const QPointF& point, const Segment& segment)
{
    const QPointF delta = segment.b - segment.a;
    const double squared = QPointF::dotProduct(delta, delta);
    return squared == 0 ? 0 : qBound(0., QPointF::dotProduct(point - segment.a, delta) / squared, 1.);
}

QPointF along(const Segment& segment, double fraction)
{
    return segment.a + fraction * (segment.b - segment.a);
}

double cross(const QPointF& a, const QPointF& b)
{
    return a.x() * b.y() - a.y() * b.x();
}

QRect gridCells(const QRectF& rect)
{
    const auto cell = [](double pixel) { return int(std::floor(pixel / cellSize)); };
    return QRect(QPoint(cell(rect.left()), cell(rect.top())), QPoint(cell(rect.right()), cell(rect.bottom())));
}

} // namespace

QVector<Segment> Segment::chords() const
{
    if (knots.isEmpty())
        return {*this};
    QVector<Segment> result;
    result.reserve(knots.size() + 1);
    QPointF start = a;
    double parameter = first;
    auto previous = before;
    for (qsizetype i = 0; i <= knots.size(); ++i) {
        const auto end = i < knots.size() ? knots.at(i) : ChordEnd{b, last};
        const auto next = i + 1 < knots.size() ? std::optional(knots.at(i + 1).parameter)
            : i + 1 == knots.size()           ? std::optional(last) : after;
        result.append({start, end.point, QRectF(start, end.point).normalized(),
                       parameter, end.parameter, excluded, previous, next});
        previous = parameter;
        start = end.point;
        parameter = end.parameter;
    }
    return result;
}

double distance(const QPointF& point, const Segment& segment)
{
    const auto distanceToChord = [&](const QPointF& start, const QPointF& end) {
        const QPointF delta = end - start;
        const double squared = QPointF::dotProduct(delta, delta);
        const double t = squared == 0 ? 0 : qBound(0., QPointF::dotProduct(point - start, delta) / squared, 1.);
        return length(point - start - t * delta);
    };
    QPointF start = segment.a;
    double nearest = std::numeric_limits<double>::infinity();
    for (const ChordEnd& knot : segment.knots) {
        nearest = qMin(nearest, distanceToChord(start, knot.point));
        start = knot.point;
    }
    return qMin(nearest, distanceToChord(start, segment.b));
}

Approach closest(const Segment& a, const Segment& b)
{
    const QPointF u = a.b - a.a;
    const QPointF v = b.b - b.a;
    const double determinant = cross(u, v);
    if (determinant != 0) {
        const QPointF delta = b.a - a.a;
        const double s = cross(delta, v) / determinant;
        const double t = cross(delta, u) / determinant;
        if (s >= 0 && s <= 1 && t >= 0 && t <= 1)
            return {s, t, 0};
    }
    const double au = fraction(b.a, a);
    const double av = fraction(b.b, a);
    const double bu = fraction(a.a, b);
    const double bv = fraction(a.b, b);
    const Approach ends[] = {{au, 0, length(along(a, au) - b.a)}, {av, 1, length(along(a, av) - b.b)},
                             {0, bu, length(along(b, bu) - a.a)}, {1, bv, length(along(b, bv) - a.b)}};
    return *std::min_element(std::begin(ends), std::end(ends),
        [](const Approach& lhs, const Approach& rhs) { return lhs.distance < rhs.distance; });
}

bool parallel(const Segment& a, const Segment& b)
{
    const QPointF u = a.b - a.a;
    const QPointF v = b.b - b.a;
    return std::abs(cross(u, v)) <= 0.12 * length(u) * length(v);
}

bool Geometry::append(Segment segment, const Limits& limits, Notices& notices)
{
    // Short, nearly straight runs share one neighborhood search. Each
    // original knot survives, including the original parameter intervals.
    if (m_pending && sameCoordinates(m_pending->b, segment.a) && m_pending->last == segment.first
        && m_pending->excluded == segment.excluded && m_pending->knots.size() < maxKnots
        && !sameCoordinates(segment.a, segment.b) && !sameCoordinates(m_pending->a, m_pending->b)) {
        auto& pending = *m_pending;
        const QPointF delta = segment.b - pending.a;
        const double span = length(delta);
        const auto fits = [&](const QPointF& p) {
            const QPointF offset = p - pending.a;
            const double along = QPointF::dotProduct(delta, offset);
            return along > 0 && along < span * span && std::abs(cross(delta, offset)) <= straightness * span;
        };
        if (span <= maxRunLength && fits(pending.b)
            && std::all_of(pending.knots.cbegin(), pending.knots.cend(), [&](const ChordEnd& k) { return fits(k.point); })) {
            pending.knots.append({pending.b, pending.last});
            pending.b = segment.b;
            pending.last = segment.last;
            pending.after = segment.after;
            pending.bounds = pending.bounds.united(segment.bounds);
            return true;
        }
    }
    if (!flush(limits, notices))
        return false;
    m_pending = std::move(segment);
    return true;
}

bool Geometry::flush(const Limits& limits, Notices& notices)
{
    if (!m_pending)
        return true;
    const QRect cells = gridCells(m_pending->bounds);
    const int id = size();
    m_segments.append(std::move(*m_pending));
    m_pending.reset();
    for (int y = cells.top(); y <= cells.bottom(); ++y) {
        for (int x = cells.left(); x <= cells.right(); ++x) {
            if (m_entries == limits.spatialEntriesPerCurve) {
                notices.reached(Limit::Geometry);
                return false;
            }
            m_cells[QPoint(x, y)].append(id);
            ++m_entries;
        }
    }
    return true;
}

bool Geometry::indexNext(const Curve& curve, const PlotTrace::View& view, const Limits& limits, Notices& notices)
{
    if (!m_excluded && m_next == curve.samples.size()) {
        if (!flush(limits, notices))
            return false;
        m_next = 0;
        m_excluded = true;
    }
    const auto& samples = m_excluded ? curve.dashed : curve.samples;
    if (m_next == samples.size()) {
        flush(limits, notices);
        return false;
    }
    if (size() >= limits.segmentsPerCurve || m_entries >= limits.spatialEntriesPerCurve) {
        notices.reached(Limit::Geometry);
        return false;
    }

    const qsizetype last = m_next++;
    const QPointF point = samples.at(last);
    if (!finite(point))
        return flush(limits, notices);
    const bool joined = last > 0 && finite(samples.at(last - 1));
    if (!joined && last + 1 < samples.size() && finite(samples.at(last + 1)))
        return true;
    const qsizetype first = joined ? last - 1 : last;
    const QPointF start = samples.at(first);
    // One representative suffices for a run of identical points.
    if (sameCoordinates(start, point) && first > 0 && sameCoordinates(samples.at(first - 1), point))
        return true;

    const PlotTransform transform = view.transform();
    const QPointF a = transform.toScreen(start);
    const QPointF b = transform.toScreen(point);
    QPointF clippedA = a;
    QPointF clippedB = b;
    const QRectF search = view.graph.adjusted(-candidateMargin, -candidateMargin, candidateMargin, candidateMargin);
    if (!clipPlotLine(clippedA, clippedB, search))
        return flush(limits, notices);
    if (!m_excluded && !curve.unresolved.isEmpty()) {
        while (m_unresolved < curve.unresolved.size() && curve.unresolved.at(m_unresolved).second <= start.x())
            ++m_unresolved;
        if (m_unresolved < curve.unresolved.size() && curve.unresolved.at(m_unresolved).first < point.x()) {
            notices.reached(Limit::Sampling);
            return flush(limits, notices);
        }
    }

    const QRectF bounds = QRectF(clippedA, clippedB).normalized();
    const QRect cells = gridCells(bounds);
    if (qint64(cells.width()) * cells.height() > maxCellsPerSegment) {
        // A long diagonal need only touch cells along its own path.
        // Leave it unresolved if the chart is too large to index safely.
        notices.reached(Limit::Geometry);
        return true;
    }

    const auto parameter = [&](qsizetype index) {
        if (curve.equation.curve())
            return curve.parameters.value(index, std::numeric_limits<double>::quiet_NaN());
        return PlotAxis::inverse(view.scales.x, samples.at(index).x());
    };
    const auto neighbor = [&](qsizetype i) -> std::optional<double> {
        if (i < 0 || i >= samples.size() || !finite(samples.at(i)))
            return std::nullopt;
        if (!curve.unresolved.isEmpty()) {
            const double x = samples.at(i).x();
            const double low = qMin(x, start.x());
            const double high = qMax(x, point.x());
            const auto gap = std::lower_bound(curve.unresolved.cbegin(), curve.unresolved.cend(), low,
                [](const auto& range, double value) { return range.second < value; });
            if (gap != curve.unresolved.cend() && gap->first < high && gap->second > low)
                return std::nullopt;
        }
        const double value = parameter(i);
        return std::isfinite(value) ? std::optional(value) : std::nullopt;
    };
    return append({a, b, bounds, parameter(first), parameter(last), m_excluded,
                   neighbor(first - 1), neighbor(last + 1)}, limits, notices);
}

QVector<QVector<int>> Geometry::runs(const Segment& segment, const QVector<int>& nearby) const
{
    const QPointF along = segment.b - segment.a;
    // A window of a tight curve can turn a little more than the next one.
    // The run still advances along the segment.
    const auto direction = [&](int index) {
        const QPointF delta = at(index).b - at(index).a;
        if (std::abs(cross(along, delta)) > 0.35 * length(along) * length(delta))
            return 0;
        const double dot = QPointF::dotProduct(along, delta);
        return dot > 0 ? 1 : dot < 0 ? -1 : 0;
    };
    QVector<QVector<int>> runs;
    for (int index : nearby) {
        if (!runs.isEmpty() && runs.constLast().constLast() == index - 1) {
            const Segment& previous = at(index - 1);
            const Segment& next = at(index);
            if (sameCoordinates(previous.b, next.a) && previous.last == next.first
                && previous.excluded == next.excluded && direction(index) != 0
                && direction(index - 1) == direction(index)) {
                runs.last().append(index);
                continue;
            }
        }
        runs.append(QVector<int>{index});
    }
    // Without a parallel segment, they cross. Search each crossing.
    QVector<QVector<int>> result;
    for (const QVector<int>& run : std::as_const(runs)) {
        if (std::any_of(run.cbegin(), run.cend(), [&](int index) { return parallel(segment, at(index)); })) {
            result.append(run);
        } else {
            for (int index : run)
                result.append(QVector<int>{index});
        }
    }
    return result;
}

QVector<Segment> Geometry::chordsNear(const Segment& segment, const QVector<int>& nearby) const
{
    QVector<std::pair<double, Segment>> sorted;
    for (const Segment& chord : segment.chords()) {
        double nearest = std::numeric_limits<double>::infinity();
        for (int index : nearby)
            nearest = qMin(nearest, closest(chord, at(index)).distance);
        if (nearest <= candidateMargin + 2 * straightness)
            sorted.append({nearest, chord});
    }
    std::stable_sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    QVector<Segment> chords;
    chords.reserve(sorted.size());
    for (const auto& chord : std::as_const(sorted))
        chords.append(chord.second);
    return chords;
}

QVector<int> Geometry::near(const Segment& segment, int& comparisons, Notices& notices) const
{
    constexpr double searchMargin = candidateMargin + 2 * straightness;
    const QRectF expanded = segment.bounds.adjusted(-searchMargin, -searchMargin, searchMargin, searchMargin);
    const QRect cells = gridCells(expanded);
    QSet<int> seen;
    QVector<int> nearby;
    for (int y = cells.top(); y <= cells.bottom(); ++y) {
        for (int x = cells.left(); x <= cells.right(); ++x) {
            auto bucket = m_cells.constFind(QPoint(x, y));
            if (bucket == m_cells.cend())
                continue;
            for (int index : *bucket) {
                if (seen.contains(index))
                    continue;
                if (comparisons == 0 || seen.size() >= maxLocalComparisons || nearby.size() >= maxNearbySegments) {
                    notices.reached(Limit::Candidates);
                    return nearby;
                }
                seen.insert(index);
                --comparisons;
                const Segment& other = at(index);
                if (expanded.left() <= other.bounds.right() && expanded.right() >= other.bounds.left()
                    && expanded.top() <= other.bounds.bottom() && expanded.bottom() >= other.bounds.top()
                    && closest(segment, other).distance <= candidateMargin
                        + (segment.knots.isEmpty() ? 0 : straightness) + (other.knots.isEmpty() ? 0 : straightness)) {
                    nearby.append(index);
                }
            }
        }
    }
    std::sort(nearby.begin(), nearby.end());
    return nearby;
}

} // namespace PlotIntersections
