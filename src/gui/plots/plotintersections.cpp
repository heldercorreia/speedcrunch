// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotintersections.h"

#include "core/evaluator/evaluator.h"
#include "gui/plots/plotintersectionrefinement.h"
#include "gui/plots/plotsampler.h"
#include "math/quantity.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <utility>
#include <vector>

namespace PlotIntersections {
namespace {

constexpr int maxCurves = 32;
constexpr int maxNearbySystems = 12;
constexpr int maxEvaluations = 100000;
constexpr int precision = 48;

bool agree(double a, double b, double error)
{
    const double scale = qMax(std::abs(a), std::abs(b));
    const double roundoff = scale * (4 * std::numeric_limits<double>::epsilon());
    return std::abs(a - b) <= qMax(roundoff, error);
}

bool agree(const Parameter& a, const Parameter& b)
{
    if (a.uncertainty == 0 && b.uncertainty == 0)
        return a.value == b.value;
    return agree(PlotSampler::valueOf(Quantity(a.value)), PlotSampler::valueOf(Quantity(b.value)),
                 a.uncertainty + b.uncertainty);
}

bool sampledAsFunction(const Curve& curve)
{
    return curve.equation.kind == PlotEquation::Kind::Function;
}

bool sampledAsImplicit(const Curve& curve)
{
    return curve.equation.implicit();
}

} // namespace

bool samePoint(const Point& a, const Point& b)
{
    return agree(a.coordinates.x(), b.coordinates.x(), a.uncertainty.x() + b.uncertainty.x())
        && agree(a.coordinates.y(), b.coordinates.y(), a.uncertainty.y() + b.uncertainty.y());
}

bool mergeMembers(Point& point, const Point& other)
{
    bool changed = false;
    for (const Member& member : other.members) {
        auto existing = std::find_if(point.members.begin(), point.members.end(),
            [&member](const Member& value) { return value.id == member.id; });
        if (existing == point.members.end()) {
            point.members.append(member);
            changed = true;
            continue;
        }
        // A point on a Boolean region is included if any verified
        // representation of its boundary includes it.
        const auto included = member.included ? existing->included.value_or(false) || *member.included
                                              : existing->included;
        changed |= included != existing->included || (member.undefinedBoundary && !existing->undefinedBoundary);
        existing->included = included;
        existing->undefinedBoundary |= member.undefinedBoundary;
        for (const Parameter& parameter : member.parameters) {
            if (existing->parameters.size() >= 12)
                break;
            const auto equal = [&](const Parameter& value) { return agree(value, parameter); };
            if (std::none_of(existing->parameters.cbegin(), existing->parameters.cend(), equal)) {
                existing->parameters.append(parameter);
                changed = true;
            }
        }
    }
    return changed;
}

bool visible(const PlotTrace::View& view, const Point& point)
{
    return PlotAxis::representable(view.scales.x, point.coordinates.x())
        && PlotAxis::representable(view.scales.y, point.coordinates.y())
        && view.graph.contains(view.screen(point.coordinates));
}

struct Search::State {
    struct Row {
        Curve curve;
        Geometry geometry;
        std::unique_ptr<PlotTrace::Expression> expression;
        PlotParametric::Domain domain;
        std::array<HNumber, 2> bounds;

        Model model() { return {curve, *expression, domain, bounds}; }
    };

    struct Pair {
        int a;
        int b;
        int comparisons;
        int evaluations;
        int segment = -1;
        unsigned next = 0;
        Overlaps overlaps;
        QVector<QVector<int>> runs = {};
        std::unique_ptr<Refinement> pending = {};
        QVector<Point> segmentPoints = {};
        int phase = 0;
        int resumes = 0;
    };

    PlotTrace::View view;
    const Evaluator& source;
    QStringList functions;
    char angleUnit;
    Limits limits;
    Notices notices;
    std::vector<Row> rows;
    std::deque<Pair> queue;
    QVector<Point> points;
    size_t rowIndex = 0;
    bool started = false;
    bool changed = false;
    int evaluations = 0;

    State(PlotTrace::View view, QVector<Curve> curves, const Evaluator& source,
          QStringList functions, char angleUnit, Limits limits)
        : view(view), source(source), functions(std::move(functions)), angleUnit(angleUnit), limits(limits)
    {
        if (curves.size() > maxCurves) {
            notices.reached(Limit::Candidates);
            curves.resize(maxCurves);
        }
        if (curves.size() >= 2 && !view.graph.isEmpty()) {
            rows.reserve(size_t(curves.size()));
            for (Curve& curve : curves) {
                if (!curve.equalityRegion)
                    rows.push_back({std::move(curve), {}, {}, {}, {}});
            }
            if (rows.size() < 2)
                rows.clear();
        }
    }

    bool compile(Row& row, QDeadlineTimer deadline)
    {
        if (row.expression)
            return true;
        if (row.curve.equation.curve() && !row.curve.restriction) {
            Evaluator evaluator(functions);
            evaluator.copyGlobalSymbolContextFrom(source);
            const auto result = row.curve.equation.parametric.domain(evaluator, angleUnit, &row.bounds, deadline);
            if (result.error != PlotParametric::DomainError::None)
                return false;
            row.domain = result.domain;
        }
        row.expression = std::make_unique<PlotTrace::Expression>(row.curve.equation, source, functions, angleUnit);
        return true;
    }

    void startPairs()
    {
        started = true;
        // Nearby rows are considered first when there are more than the
        // supported number of pairs. Every admitted pair gets a turn.
        for (size_t offset = 1; offset < rows.size(); ++offset) {
            for (size_t i = 0; i + offset < rows.size(); ++i) {
                size_t a = i;
                size_t b = i + offset;
                if (!rows[a].geometry.size() || !rows[b].geometry.size())
                    continue;
                if (queue.size() >= size_t(qMax(0, limits.pairs))) {
                    notices.reached(Limit::Candidates);
                    return;
                }
                const Curve& first = rows[a].curve;
                const Curve& second = rows[b].curve;
                // Refine along an explicit or parameterized curve when one
                // is available. Prefer its parameter to an inverse curve.
                if ((!sampledAsImplicit(second) && sampledAsImplicit(first))
                    || (sampledAsFunction(first) && second.equation.curve())) {
                    std::swap(a, b);
                } else if (((first.equation.curve() && second.equation.curve())
                            || (sampledAsImplicit(first) && sampledAsImplicit(second)))
                           && rows[a].geometry.size() < rows[b].geometry.size()) {
                    // Go along the denser curve, whichever row it is in. Each
                    // of its pieces has fewer pieces of the other nearby.
                    std::swap(a, b);
                }
                queue.push_back({int(a), int(b), qMax(0, limits.comparisonsPerPair), qMax(0, limits.evaluationsPerPair),
                                 -1, 0, Overlaps(rows[a].curve.id, rows[b].curve.id)});
            }
        }
    }

    QVector<QVector<int>> runsAlong(const Row& a, const Segment& segment, const Row& b, const QVector<int>& nearby)
    {
        // The field of an implicit curve covers all of its segments.
        if (sampledAsImplicit(a.curve) && std::any_of(nearby.cbegin(), nearby.cend(),
                [&](int index) { return parallel(segment, b.geometry.at(index)); })) {
            return {nearby};
        }
        return b.geometry.runs(segment, nearby);
    }

    // Puts the nearest runs first, and leaves out those beyond the limit.
    void sortRuns(QVector<QVector<int>>& runs, const Segment& segment, const Row& b)
    {
        QVector<std::pair<double, QVector<int>>> sorted;
        for (const QVector<int>& run : std::as_const(runs)) {
            double nearest = std::numeric_limits<double>::infinity();
            for (int index : run)
                nearest = qMin(nearest, closest(segment, b.geometry.at(index)).distance);
            sorted.append({nearest, run});
        }
        std::stable_sort(sorted.begin(), sorted.end(),
                         [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });
        if (sorted.size() > maxNearbySystems) {
            sorted.resize(maxNearbySystems);
            notices.reached(Limit::Candidates);
        }
        runs.clear();
        for (const auto& run : std::as_const(sorted))
            runs.append(run.second);
    }

    void publish(const Point& point)
    {
        auto existing = std::find_if(points.begin(), points.end(),
            [&point](const Point& other) { return samePoint(point, other); });
        if (existing != points.end()) {
            changed |= mergeMembers(*existing, point);
        } else if (points.size() < limits.points) {
            points.append(point);
            changed = true;
        } else {
            notices.reached(Limit::Points);
        }
    }

    bool stepPair(Pair& pair, QDeadlineTimer deadline)
    {
        Row& a = rows[size_t(pair.a)];
        Row& b = rows[size_t(pair.b)];
        if (pair.segment < 0) {
            // Visit the breadth of the view before exhausting work in a
            // dense part of one curve, such as next to an asymptote.
            unsigned span = 1;
            while (span < unsigned(a.geometry.size()))
                span *= 2;
            do {
                if (pair.next == span) {
                    const int passes = sampledAsFunction(a.curve) ? 4 : 2;
                    if (++pair.phase == passes)
                        return false;
                    pair.next = 0;
                }
                unsigned index = 0;
                unsigned order = pair.next++;
                for (unsigned bit = span / 2; bit != 0; bit /= 2, order /= 2) {
                    if (order % 2)
                        index += bit;
                }
                pair.segment = int(index);
            } while (pair.segment >= a.geometry.size());
        }
        // A refinement that the deadline stopped keeps its values. Without
        // evaluations left, it still ends with what it found.
        if (pair.comparisons <= 0
            || ((pair.evaluations <= 0 || evaluations >= maxEvaluations) && !pair.pending)) {
            notices.reached(pair.comparisons <= 0 ? Limit::Candidates : Limit::Evaluations);
            return false;
        }
        const Segment& segment = a.geometry.at(pair.segment);
        // Trace the screen-resolvable portions first. Close roots inside
        // their intervals still get the full numerical search.
        if (sampledAsFunction(a.curve) && (segment.bounds.width() < 0.125) != (pair.phase >= 2)) {
            pair.segment = -1;
            return true;
        }
        const bool system = sampledAsImplicit(a.curve) || b.curve.equation.curve();
        if (!pair.pending) {
            if (pair.runs.isEmpty()) {
                const auto nearby = b.geometry.near(segment, pair.comparisons, notices);
                const bool crossing = std::any_of(nearby.cbegin(), nearby.cend(),
                    [&](int index) { return closest(segment, b.geometry.at(index)).distance <= 1e-9; });
                if (!nearby.isEmpty() && crossing == (pair.phase % 2 == 0))
                    pair.runs = system ? runsAlong(a, segment, b, nearby) : QVector<QVector<int>>{nearby};
                if (system)
                    sortRuns(pair.runs, segment, b);
            }
            if (pair.runs.isEmpty()) {
                pair.segment = -1;
                return true;
            }
            pair.pending = std::make_unique<Refinement>();
            pair.resumes = 0;
        }
        if (!compile(a, deadline) || !compile(b, deadline)) {
            if (deadline.hasExpired() && ++pair.resumes < 10)
                return true;
            notices.reached(Limit::Refinement);
            return false;
        }

        const int allowance = qMin(pair.evaluations, maxEvaluations - evaluations);
        int remaining = allowance;
        const qsizetype completed = pair.pending->evaluations();
        const auto result = pair.pending->advance(view, a.model(), segment, b.model(), b.geometry,
                                                    pair.runs.constFirst(), pair.overlaps, deadline, remaining);
        evaluations += allowance - remaining;
        pair.evaluations -= allowance - remaining;
        if (!result) {
            if (pair.pending->evaluations() != completed)
                pair.resumes = 0;
            if (++pair.resumes < 10)
                return true;
        }

        pair.pending.reset();
        if (result) {
            notices.overlap |= result->overlap;
            notices.precision |= result->precision;
            if (result->limited)
                notices.reached(remaining <= 0 ? Limit::Evaluations : Limit::Refinement);
            if (!result->shared.isEmpty()) {
                for (const SharedArc& arc : result->shared)
                    pair.overlaps.add(arc);
                // Other pieces of the curves may have met there before.
                changed |= points.removeIf([&](const Point& point) { return pair.overlaps.contains(point); }) > 0;
            }
            pair.segmentPoints += result->points;
        } else {
            notices.reached(Limit::Refinement);
        }

        const QVector<int> run = pair.runs.takeFirst();
        if (result && result->split) {
            for (int index : run)
                pair.runs.append(QVector<int>{index});
            sortRuns(pair.runs, segment, b);
        }
        if (result && result->overlap && result->shared.isEmpty() && system) {
            // It is unknown how far they overlap. A point found in this
            // window could be on the overlap.
            pair.runs.clear();
            pair.segmentPoints.clear();
        } else if (pair.overlaps.covers(segment.first, segment.last)) {
            pair.runs.clear();
        }
        if (pair.runs.isEmpty()) {
            for (const Point& point : std::as_const(pair.segmentPoints)) {
                if (!pair.overlaps.contains(point))
                    publish(point);
            }
            pair.segmentPoints.clear();
            pair.segment = -1;
        }
        return true;
    }
};

Search::Search(PlotTrace::View view, QVector<Curve> curves, const Evaluator& source,
               QStringList allowedFunctions, char angleUnit, Limits limits, QVector<Point> previous)
    : m_state(std::make_unique<State>(view, std::move(curves), source, std::move(allowedFunctions), angleUnit, limits))
{
    m_state->points = std::move(previous);
}

Search::~Search() = default;

bool Search::advance(QDeadlineTimer deadline)
{
    State& state = *m_state;
    const HMath::ScopedWorkingPrecision workingPrecision(precision);
    while (!deadline.hasExpired()) {
        if (state.rowIndex < state.rows.size()) {
            State::Row& row = state.rows[state.rowIndex];
            if (!row.geometry.indexNext(row.curve, state.view, state.limits, state.notices))
                ++state.rowIndex;
            continue;
        }
        if (!state.started)
            state.startPairs();
        if (state.queue.empty())
            return true;
        auto pair = std::move(state.queue.front());
        state.queue.pop_front();
        if (state.stepPair(pair, deadline))
            state.queue.push_back(std::move(pair));
    }
    return false;
}

const QVector<Point>& Search::points() const
{
    return m_state->points;
}

bool Search::takeChanges()
{
    return std::exchange(m_state->changed, false);
}

Notices Search::notices() const
{
    return m_state->notices;
}

} // namespace PlotIntersections
