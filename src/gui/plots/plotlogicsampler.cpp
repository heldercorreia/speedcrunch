// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotlogicsampler.h"

#include <QHash>
#include <QLineF>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace {

constexpr double undefined = std::numeric_limits<double>::quiet_NaN();
// The cells, in pixels, that sort the segments of one curve when looking
// for crossings with another.
constexpr double crossingCellPx = 4;
// Crossings closer than this, in pixels, are one point.
constexpr double sameCrossingPx = 0.5;
// Curves that cross more often than this, as curves that wind along each
// other, show only these crossings.
constexpr qsizetype maxCrossings = 4096;
// A boundary of the region closer than this to a curve, in pixels, lies on
// that curve.
constexpr double sharedBoundaryPx = 0.5;

bool missing(const QPointF& point)
{
    return std::isnan(point.x()) || std::isnan(point.y());
}

QPointF between(const QPointF& a, const QPointF& b, double t)
{
    return a + (b - a) * t;
}

}

void PlotLogicSampler::start(const Viewport& view, double cellPx, const PlotLogic& logic,
                             const QVector<bool>& constant, const QVector<int>& sameCurves,
                             std::optional<bool> polarLinearAxes, bool checkUneven)
{
    m_view = view;
    m_cellPx = cellPx;
    m_logic = logic;
    m_polarLinearAxes = polarLinearAxes;
    m_checkUneven = checkUneven;
    const qsizetype count = logic.relations.size();
    m_constant = constant;
    m_constant.resize(count, false);
    m_sameCurves = sameCurves;
    for (qsizetype k = m_sameCurves.size(); k < count; ++k)
        m_sameCurves.append(int(k));
    m_sameCurves.resize(count);
    m_scales.clear();
    m_equations.clear();
    for (qsizetype k = 0; k < count; ++k) {
        if (logic.relations.at(k) == PlotLogic::Relation::Equal && !m_constant.at(k) && m_sameCurves.at(k) == k)
            m_equations.append(int(k));
    }
    m_equation = 0;
    m_points.clear();
    m_values.clear();
    m_traces.clear();
    m_crossings.clear();
    m_index = 0;
    m_partStyle = Style::None;
    m_incomplete = false;
    m_overflow = false;
    m_limited = false;
    m_precisionLimited = false;
    m_unresolved = false;
    m_curve.clear();
    m_dashedCurve.clear();
    m_regionCurve.clear();
    m_regionDashedCurve.clear();
    m_areas.clear();
    m_polygons.clear();
    m_phase = Phase::Curve;
    startNextCurve();
}

void PlotLogicSampler::setEvaluationLimit(qsizetype limit)
{
    m_sampler.setEvaluationLimit(limit);
}

QVector<QPointF> PlotLogicSampler::takeCurve()
{
    return std::exchange(m_curve, {});
}

QVector<QPointF> PlotLogicSampler::takeDashedCurve()
{
    return std::exchange(m_dashedCurve, {});
}

QVector<QRectF> PlotLogicSampler::takeAreas()
{
    return std::exchange(m_areas, {});
}

QVector<QPolygonF> PlotLogicSampler::takePolygons()
{
    return std::exchange(m_polygons, {});
}

void PlotLogicSampler::collectFlags()
{
    m_incomplete = m_incomplete || m_sampler.incomplete();
    m_overflow = m_overflow || m_sampler.overflow();
    m_limited = m_limited || m_sampler.limited();
    m_precisionLimited = m_precisionLimited || m_sampler.precisionLimited();
    m_unresolved = m_unresolved || m_sampler.unresolved();
}

void PlotLogicSampler::startNextCurve()
{
    // The grids reach a cell past the view where it ends on one of their
    // lines, so that the areas of an equation reach as far as the region.
    // An equation alone bounds nothing past the view, so it keeps its grid
    // inside the view, as a curve does.
    const bool pastEdges = m_logic.nodes.size() > 1;
    if (m_equation < m_equations.size()) {
        m_sampler.start(m_view, m_cellPx, ImplicitPlotSampler::Region::Zero, pastEdges);
        if (m_checkUneven)
            m_sampler.checkUnevenCells();
        m_phase = Phase::Curve;
        return;
    }
    // An equation alone without areas holds only on its curve.
    if (m_logic.nodes.size() == 1 && !m_constant.value(0)
        && std::all_of(m_traces.cbegin(), m_traces.cend(), [](const Trace& trace) { return trace.areas.isEmpty(); })) {
        m_equation = 0;
        startNextClassification();
        return;
    }
    // The region, with each equation holding on the areas its pass found,
    // and as far past them as it stays zero, within the cells they end in.
    QVector<QVector<QRectF>> areas(m_logic.relations.size());
    QSizeF margin;
    for (const Trace& trace : std::as_const(m_traces)) {
        for (qsizetype k = 0; k < areas.size(); ++k) {
            if (m_sameCurves.at(k) == trace.comparison)
                areas[k] = trace.areas;
        }
        if (!trace.areas.isEmpty())
            margin = margin.expandedTo(trace.cell);
    }
    m_sampler.startLogic(m_view, m_cellPx, m_logic, m_constant, areas, margin, pastEdges);
    if (m_polarLinearAxes)
        m_sampler.setPolarAngles(*m_polarLinearAxes);
    if (m_checkUneven)
        m_sampler.checkUnevenCells();
    m_phase = Phase::Region;
}

void PlotLogicSampler::startNextClassification()
{
    // An equation alone holds on its curve and nowhere beside it, so its
    // whole curve shows, solid, without evaluating it again.
    if (m_logic.nodes.size() == 1) {
        for (const Trace& trace : std::as_const(m_traces))
            m_curve += trace.curve;
        m_equation = m_traces.size();
    }
    if (m_equation < m_traces.size()) {
        m_points.clear();
        for (const QPointF& point : std::as_const(m_traces.at(m_equation).curve)) {
            if (!missing(point))
                m_points.append(point);
        }
        m_values.clear();
        m_index = 0;
        m_phase = Phase::Classify;
        return;
    }
    addRegionBoundary();
    findCrossings();
    m_index = 0;
    m_phase = Phase::Crossings;
}

bool PlotLogicSampler::step(const Function& function)
{
    while (true) {
        switch (m_phase) {
        case Phase::Region:
            if (!m_sampler.atEnd()) {
                if (!m_sampler.stepComparisons(function))
                    return false;
                if (!m_sampler.atEnd())
                    return true;
            }
            collectFlags();
            m_regionCurve = m_sampler.takeCurve();
            m_regionDashedCurve = m_sampler.takeDashedCurve();
            m_areas = m_sampler.takeAreas();
            m_polygons = m_sampler.takePolygons();
            m_scales = m_sampler.comparisonScales();
            m_equation = 0;
            startNextClassification();
            break;
        case Phase::Curve:
            if (!m_sampler.atEnd()) {
                const int comparison = m_equations.at(m_equation);
                const bool stepped = m_sampler.stepComparisons(
                    [&](double x, double y, bool sizes) -> std::optional<ImplicitPlotSampler::Comparisons> {
                        const std::optional<ImplicitPlotSampler::Comparisons> values = function(x, y, sizes);
                        if (!values)
                            return std::nullopt;
                        ImplicitPlotSampler::Comparisons one{{values->values.value(comparison, undefined)}, {}};
                        if (!values->sizes.isEmpty())
                            one.sizes = {values->sizes.value(comparison, undefined)};
                        return one;
                    });
                if (!stepped)
                    return false;
                if (!m_sampler.atEnd())
                    return true;
            }
            collectFlags();
            // The areas where the equation holds count in the pass of the
            // region, and its curve where the whole expression says.
            m_traces.append({m_equations.at(m_equation), m_sampler.takeCurve(), m_sampler.takeAreas(),
                             QSizeF((m_sampler.cellSize().width() / m_view.width) * (m_view.xMax - m_view.xMin),
                                    (m_sampler.cellSize().height() / m_view.height) * (m_view.yMax - m_view.yMin))});
            m_sampler.takeDashedCurve();
            m_sampler.takePolygons();
            ++m_equation;
            startNextCurve();
            break;
        case Phase::Classify:
            if (m_index < m_points.size()) {
                const QPointF point = m_points.at(m_index);
                const std::optional<ImplicitPlotSampler::Comparisons> values = function(point.x(), point.y(), false);
                if (!values)
                    return false;
                m_values.append(values->values);
                ++m_index;
                return true;
            }
            classifyCurve(m_traces.at(m_equation));
            ++m_equation;
            startNextClassification();
            break;
        case Phase::Crossings:
            if (m_index < m_crossings.size()) {
                const Crossing& crossing = m_crossings.at(m_index);
                const std::optional<ImplicitPlotSampler::Comparisons> values
                    = function(crossing.point.x(), crossing.point.y(), false);
                if (!values)
                    return false;
                classifyCrossing(crossing, values->values);
                ++m_index;
                return true;
            }
            m_traces.clear();
            m_crossings.clear();
            m_phase = Phase::Done;
            break;
        case Phase::Done:
            return true;
        }
    }
}

bool PlotLogicSampler::statesOf(const QVector<double>& values, QVector<PlotLogic::State>& states) const
{
    const qsizetype count = m_logic.relations.size();
    if (values.size() != count)
        return false;
    states.resize(count);
    for (qsizetype k = 0; k < count; ++k) {
        const double value = values.at(k);
        if (std::isnan(value)) {
            states[k] = PlotLogic::State::Undefined;
            continue;
        }
        const double scale = m_scales.value(k, 0);
        // A constant comparison, or one without a size, is exact.
        const bool sized = !m_constant.at(k) && scale > 0 && std::isfinite(scale);
        const double distance = sized ? value / scale : value;
        const double tolerance = sized ? onBoundaryPx : 0;
        states[k] = qAbs(distance) <= tolerance ? PlotLogic::State::On
            : distance < 0                      ? PlotLogic::State::Below
                                                : PlotLogic::State::Above;
    }
    return true;
}

bool PlotLogicSampler::holdsWith(QVector<PlotLogic::State> states, int first, PlotLogic::State firstState,
                                 int second, PlotLogic::State secondState) const
{
    for (qsizetype k = 0; k < states.size(); ++k) {
        if (m_sameCurves.at(k) == first)
            states[k] = firstState;
        else if (second >= 0 && m_sameCurves.at(k) == second)
            states[k] = secondState;
    }
    return m_logic.holds(states);
}

PlotLogicSampler::Style PlotLogicSampler::styleOf(const QVector<PlotLogic::State>& states, int curve) const
{
    const bool on = holdsWith(states, curve, PlotLogic::State::On);
    // Another equation on the curve all along has the same curve, so beside
    // one is beside the other.
    QVector<PlotLogic::State> besides = states;
    for (qsizetype k = 0; k < besides.size(); ++k) {
        if (m_logic.relations.at(k) == PlotLogic::Relation::Equal && besides.at(k) == PlotLogic::State::On)
            besides[k] = PlotLogic::State::Above;
    }
    const bool beside = holdsWith(besides, curve, PlotLogic::State::Above);
    if (on == beside)
        return Style::None;
    return on ? Style::Solid : Style::Dashed;
}

void PlotLogicSampler::addPart(const QPointF& a, const QPointF& b, Style style)
{
    if (style != m_partStyle)
        endPart();
    if (style == Style::None)
        return;
    QVector<QPointF>& curve = style == Style::Solid ? m_curve : m_dashedCurve;
    if (m_partStyle == Style::None)
        curve.append(a);
    curve.append(b);
    m_partStyle = style;
}

void PlotLogicSampler::endPart()
{
    if (m_partStyle == Style::None)
        return;
    QVector<QPointF>& curve = m_partStyle == Style::Solid ? m_curve : m_dashedCurve;
    curve.append(QPointF(undefined, undefined));
    m_partStyle = Style::None;
}

void PlotLogicSampler::classifyCurve(const Trace& trace)
{
    const int curve = trace.comparison;
    const QVector<QPointF>& traced = trace.curve;
    const qsizetype count = m_logic.relations.size();
    QVector<PlotLogic::State> states;
    QVector<PlotLogic::State> nextStates;
    QVector<double> middle(count);
    QVector<double> cuts;
    // The polylines of the curve, each followed by a missing point, and the
    // values at each point in the same order.
    qsizetype value = 0;
    qsizetype start = 0;
    while (start < traced.size()) {
        qsizetype end = start;
        while (end < traced.size() && !missing(traced.at(end)))
            ++end;
        const qsizetype first = value;
        value += end - start;
        if (end - start == 1) {
            // A single point of the curve: a dot where it is a solution, and
            // an open circle where it is left out of the region around it.
            statesOf(m_values.at(first), states);
            const Style style = styleOf(states, curve);
            if (style != Style::None) {
                QVector<QPointF>& points = style == Style::Solid ? m_curve : m_dashedCurve;
                points.append(traced.at(start));
                points.append(QPointF(undefined, undefined));
            }
        }
        for (qsizetype k = start; k + 1 < end; ++k) {
            const QVector<double>& a = m_values.at(first + (k - start));
            const QVector<double>& b = m_values.at(first + (k - start) + 1);
            const QPointF& pa = traced.at(k);
            const QPointF& pb = traced.at(k + 1);
            statesOf(a, states);
            statesOf(b, nextStates);
            // Another equation is on the curve only where it is on it at
            // both ends, as an equation with the same curve is. Where the
            // curves cross, the crossing shows apart.
            using State = PlotLogic::State;
            for (qsizetype c = 0; c < count; ++c) {
                if (m_logic.relations.at(c) != PlotLogic::Relation::Equal || m_sameCurves.at(c) == curve
                    || states.at(c) == State::Undefined || nextStates.at(c) == State::Undefined) {
                    continue;
                }
                if (states.at(c) != State::On || nextStates.at(c) != State::On)
                    states[c] = nextStates[c] = State::Above;
            }
            if (states == nextStates) {
                addPart(pa, pb, styleOf(states, curve));
                continue;
            }
            // Cut where a comparison reaches its boundary, or leaves it.
            cuts = {0, 1};
            const QVector<PlotLogic::State> equations = states;
            for (qsizetype c = 0; c < count; ++c) {
                if (states.at(c) == nextStates.at(c) || m_sameCurves.at(c) == curve)
                    continue;
                // Where a comparison has a value at one end only, the edge of
                // its domain lies somewhere between, so the middle splits
                // the part.
                if (std::isnan(a.at(c)) || std::isnan(b.at(c))) {
                    cuts.append(0.5);
                    continue;
                }
                const double scale = m_scales.value(c, 0);
                const bool sized = !m_constant.at(c) && scale > 0 && std::isfinite(scale);
                const double reach = sized ? onBoundaryPx * scale : 0;
                for (const double level : {-reach, reach}) {
                    const double t = (level - a.at(c)) / (b.at(c) - a.at(c));
                    if (t > 0 && t < 1)
                        cuts.append(t);
                }
            }
            std::sort(cuts.begin(), cuts.end());
            cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
            for (qsizetype c = 0; c + 1 < cuts.size(); ++c) {
                const double t = (cuts.at(c) + cuts.at(c + 1)) / 2;
                for (qsizetype m = 0; m < count; ++m) {
                    const bool known = !std::isnan(a.at(m)) && !std::isnan(b.at(m));
                    middle[m] = known ? a.at(m) + t * (b.at(m) - a.at(m)) : t < 0.5 ? a.at(m) : b.at(m);
                }
                statesOf(middle, states);
                for (qsizetype m = 0; m < count; ++m) {
                    if (m_logic.relations.at(m) == PlotLogic::Relation::Equal && m_sameCurves.at(m) != curve
                        && states.at(m) != State::Undefined && equations.at(m) != State::Undefined) {
                        states[m] = equations.at(m);
                    }
                }
                const Style style = styleOf(states, curve);
                addPart(between(pa, pb, cuts.at(c)), between(pa, pb, cuts.at(c + 1)), style);
            }
        }
        endPart();
        start = end + 1;
    }
}

void PlotLogicSampler::addRegionBoundary()
{
    if (m_curve.isEmpty() && m_dashedCurve.isEmpty()) {
        m_curve += std::exchange(m_regionCurve, {});
        m_dashedCurve += std::exchange(m_regionDashedCurve, {});
        return;
    }
    // A boundary of the region along a part of the curve of an equation
    // that shows takes the style of that part, which counts the equation
    // too, as for x^2 + y^2 <= 4 and not x^2 + y^2 = 4.
    const auto pixel = [&](const QPointF& point) {
        return QPointF(m_view.xPixels(point.x() - m_view.xMin), m_view.yPixels(m_view.yMax - point.y()));
    };
    const auto cellOf = [](const QPointF& point) {
        return std::make_pair(qint64(std::floor(point.x())), qint64(std::floor(point.y())));
    };
    QHash<std::pair<qint64, qint64>, QVector<QPointF>> drawn;
    for (const QVector<QPointF>* curve : {&m_curve, &m_dashedCurve}) {
        for (qsizetype k = 0; k < curve->size(); ++k) {
            const QPointF& point = curve->at(k);
            if (missing(point))
                continue;
            const QPointF end = pixel(point);
            const QPointF start = k > 0 && !missing(curve->at(k - 1)) ? pixel(curve->at(k - 1)) : end;
            const int steps = qBound(1, int(std::ceil(QLineF(start, end).length() / sharedBoundaryPx)), 4096);
            for (int step = 0; step <= steps; ++step) {
                const QPointF along = between(start, end, double(step) / steps);
                drawn[cellOf(along)].append(along);
            }
        }
    }
    const auto near = [&](const QPointF& point) {
        const QPointF at = pixel(point);
        const auto [i, j] = cellOf(at);
        for (qint64 di = -1; di <= 1; ++di) {
            for (qint64 dj = -1; dj <= 1; ++dj) {
                const auto found = drawn.constFind({i + di, j + dj});
                if (found == drawn.constEnd())
                    continue;
                for (const QPointF& other : *found) {
                    if (QLineF(at, other).length() <= sharedBoundaryPx)
                        return true;
                }
            }
        }
        return false;
    };
    for (const auto& [from, to] : {std::pair{&m_regionCurve, &m_curve}, std::pair{&m_regionDashedCurve, &m_dashedCurve}}) {
        bool open = false;
        for (qsizetype k = 0; k < from->size(); ++k) {
            const QPointF& point = from->at(k);
            const bool first = k == 0 || missing(from->at(k - 1));
            if (missing(point)) {
                if (open)
                    to->append(point);
                open = false;
                continue;
            }
            const bool next = k + 1 < from->size() && !missing(from->at(k + 1));
            if (first && !next) {
                // A single point.
                if (!near(point)) {
                    to->append(point);
                    to->append(QPointF(undefined, undefined));
                }
                continue;
            }
            if (first)
                continue;
            const QPointF& previous = from->at(k - 1);
            if (near(previous) && near(point) && near(between(previous, point, 0.5))) {
                if (open)
                    to->append(QPointF(undefined, undefined));
                open = false;
                continue;
            }
            if (!open)
                to->append(previous);
            to->append(point);
            open = true;
        }
        if (open)
            to->append(QPointF(undefined, undefined));
        from->clear();
    }
}

void PlotLogicSampler::findCrossings()
{
    m_crossings.clear();
    if (m_traces.size() < 2)
        return;
    // Intersect in pixels. Cross products in plot coordinates can
    // underflow on tiny views or overflow on very large ones.
    const auto pixel = [&](const QPointF& point) {
        return QPointF(m_view.xPixels(point.x() - m_view.xMin), m_view.yPixels(point.y() - m_view.yMin));
    };
    const auto cellOf = [](const QPointF& point) {
        return std::make_pair(qint64(std::floor(point.x() / crossingCellPx)),
                              qint64(std::floor(point.y() / crossingCellPx)));
    };
    for (qsizetype a = 0; a < m_traces.size(); ++a) {
        for (qsizetype b = a + 1; b < m_traces.size(); ++b) {
            const QVector<QPointF>& first = m_traces.at(a).curve;
            const QVector<QPointF>& second = m_traces.at(b).curve;
            // The same curve, written another way, crosses itself nowhere.
            if (first == second)
                continue;
            // The segments of the second curve by the cells they touch.
            QHash<std::pair<qint64, qint64>, QVector<qsizetype>> cells;
            for (qsizetype k = 0; k + 1 < second.size(); ++k) {
                if (missing(second.at(k)) || missing(second.at(k + 1)))
                    continue;
                const QPointF firstPixel = pixel(second.at(k));
                const QPointF lastPixel = pixel(second.at(k + 1));
                const auto lo = cellOf({qMin(firstPixel.x(), lastPixel.x()), qMin(firstPixel.y(), lastPixel.y())});
                const auto hi = cellOf({qMax(firstPixel.x(), lastPixel.x()), qMax(firstPixel.y(), lastPixel.y())});
                for (qint64 i = lo.first; i <= hi.first; ++i) {
                    for (qint64 j = lo.second; j <= hi.second; ++j)
                        cells[{i, j}].append(k);
                }
            }
            QSet<std::pair<qint64, qint64>> found;
            QSet<qsizetype> checked;
            for (qsizetype k = 0; k + 1 < first.size(); ++k) {
                if (missing(first.at(k)) || missing(first.at(k + 1)))
                    continue;
                const QLineF line(pixel(first.at(k)), pixel(first.at(k + 1)));
                const auto lo = cellOf({qMin(line.x1(), line.x2()), qMin(line.y1(), line.y2())});
                const auto hi = cellOf({qMax(line.x1(), line.x2()), qMax(line.y1(), line.y2())});
                checked.clear();
                for (qint64 i = lo.first; i <= hi.first; ++i) {
                    for (qint64 j = lo.second; j <= hi.second; ++j) {
                        const auto segments = cells.constFind({i, j});
                        if (segments == cells.constEnd())
                            continue;
                        for (const qsizetype s : *segments) {
                            if (checked.contains(s))
                                continue;
                            checked.insert(s);
                            QPointF point;
                            if (line.intersects(QLineF(pixel(second.at(s)), pixel(second.at(s + 1))), &point)
                                != QLineF::BoundedIntersection) {
                                continue;
                            }
                            const std::pair<qint64, qint64> place{qint64(std::floor(point.x() / sameCrossingPx)),
                                                                qint64(std::floor(point.y() / sameCrossingPx))};
                            if (found.contains(place) || m_crossings.size() >= maxCrossings)
                                continue;
                            found.insert(place);
                            const QPointF coordinate(std::fma(point.x() / m_view.width, m_view.xMax - m_view.xMin,
                                                               m_view.xMin),
                                                     std::fma(point.y() / m_view.height, m_view.yMax - m_view.yMin,
                                                               m_view.yMin));
                            m_crossings.append({m_traces.at(a).comparison, m_traces.at(b).comparison, coordinate});
                        }
                    }
                }
            }
        }
    }
}

void PlotLogicSampler::classifyCrossing(const Crossing& crossing, const QVector<double>& values)
{
    QVector<PlotLogic::State> states;
    if (!statesOf(values, states))
        return;
    using State = PlotLogic::State;
    const bool both = holdsWith(states, crossing.first, State::On, crossing.second, State::On);
    // Whether either curve shows solid at the crossing, or the region
    // covers it.
    const bool around = holdsWith(states, crossing.first, State::On, crossing.second, State::Above)
        || holdsWith(states, crossing.first, State::Above, crossing.second, State::On)
        || holdsWith(states, crossing.first, State::Above, crossing.second, State::Above);
    if (both == around)
        return;
    QVector<QPointF>& points = both ? m_curve : m_dashedCurve;
    points.append(crossing.point);
    points.append(QPointF(undefined, undefined));
}
