// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/implicitplotsampler.h"

#include "math/hmath.h"
#include "math/quantity.h"

#include <QSet>

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>
#include <utility>

namespace {

constexpr double undefined = std::numeric_limits<double>::quiet_NaN();

// A zero counts as positive, so that a curve through a sample is found once,
// on the edges that lead to negative values.
bool negative(double value)
{
    return value < 0;
}

// Without its own samples, a smooth F can dip below the plane through the
// corners of a cell by an eighth of its second differences. Poles and steep
// parts between the samples can take it much further, so cells closer to
// zero than all of their second differences may hold a part of the curve.
constexpr double curvatureMargin = 1;
// Below this width, in pixels, an edge across which the change in F stays
// the same as it is halved holds a jump, not a zero.
constexpr double minJumpWidthPx = 1.0 / 1024;
// Across a jump, an interval half as wide still changes this much as its
// parent. Continuous functions change less, even with a vertical tangent.
constexpr double minJumpChangeKept = 0.99;
// Toward a pole, the middle of an interval lies past both ends again and
// again. A zero, even a steep one, soon looks straight instead.
constexpr int poleSteps = 3;
// Across a pole, a comparison close to it is at least this many times as
// large as at the samples on either side.
constexpr double poleGrowth = 64;
// Across the last interval of a halving, a continuous comparison changes at
// most this many times as fast as across the whole edge, also with a
// vertical tangent such as that of sqrt(x), and at most this many times one
// pixel for each pixel where it has a scale. A jump changes as much as
// across the whole edge.
constexpr double continuousSlopeFactor = 64;
// A comparison with a scale within this many pixels of zero lies on its
// boundary, at the place where the region changes abruptly.
constexpr double onBoundaryPx = 1.0 / 16;
// Toward the edge of the domain, the operands of a comparison are compared
// at these multiples of the width of the last interval of the halving.
constexpr double domainProbeFactor = 8;
// A jump or an edge of the domain that stayed next to a sample of the grid
// lies at that sample where a point this share of the last interval away
// from it is already past the jump or the edge.
constexpr double sampleEdgeShare = 1.0 / 65536;
// The sizes of the operands grow without bound toward the edge of the
// domain where each change is at least this share of the change one step
// farther from it, as with a logarithm, where each change is the same.
constexpr double divergingShare = 0.9;
// Where F at the saddle of a cell is this close to zero, compared to its
// largest corner, the curve crosses itself there. Near a crossing, F grows
// with the square of the distance, so this allows for a saddle found within
// about a quarter of the cell, while branches that miss each other by more
// stay apart.
constexpr double saddleCrossingFraction = 1.0 / 16;
// The lines between opposite crossings find the saddle within about an
// eighth of the cell. Next to a cell where the curve crosses itself, they
// also meet close to the crossing, but F there is not as close to zero.
constexpr double chordCrossingFraction = 1.0 / 64;
// A minimum of |F| between samples counts as a zero when it is this small
// compared to F one cell away. Smaller minimums are rounding errors.
constexpr double touchFraction = 1e-10;
// A minimum is only followed if three samples across it predict a value this
// close to zero, compared to the lower of the two outer samples.
constexpr double touchCandidateFraction = 0.5;
// Three samples fit a corner of |F|, as at a corner of max(F1, F2) or of
// abs(F), where the third one lies this close to the mirror line through the
// other two, compared to its value. Cells allow for curved sides, and the
// last check, a tiny distance apart, only for rounding.
constexpr double cornerFraction = 0.25;
constexpr double exactCornerFraction = 1e-3;
// F within touchFraction of zero puts a minimum within about the square root
// of that share of a cell from the zero, where F grows with the square of the
// distance. S, which grows at most about linearly there, counts as zero too
// when it is this small compared to S one cell away.
constexpr double strictTouchFraction = 1e-4;
constexpr int maxMinimizeSteps = 12;
// Steps closer to the best point than this share of the bracket give no
// new information.
constexpr double minimizeStepFraction = 1e-7;
// Splitting a cell takes at most five new samples, fewer where neighbors
// share them. The first level assumes this many.
constexpr double firstSplitCost = 4;
// The children of a split usually hold twice as many cells of the curve, and
// the crossings take about this many samples for each cell of the last level.
constexpr double crossingCost = 1.5;
// Cells bigger than asked for check their edges for hidden sign changes,
// with one or two samples on about one edge of each cell.
constexpr double edgeCheckCost = 2;
// A level is only split if the planned samples stay within this share of the
// limit, which leaves room for crossings at poles and jumps.
constexpr double planningShare = 0.8;
// One in this many evaluations is kept to check the cells of the last level.
constexpr qsizetype checkShare = 12;
// A curve this many times as long as the graph is wide and high still gets
// cells of a pixel or less.
constexpr qsizetype samplesPerGraphPixel = 64;

QPointF toQPointF(const ImplicitPlotSampler::Point& point)
{
    return {point.x, point.y};
}

// Where |F| falls along a line on one side of the middle sample, and rises
// along the mirror line on the other, it has a corner that reaches zero, as
// max(x - 1, 1 - x) does at x = 1. A parabola through the samples misses
// such a zero, and finds it only slowly. Gives the place of the zero, from
// the steeper side, or NaN where the samples do not fit a corner.
double cornerZero(double a, double fa, double b, double fb, double c, double fc, double fraction)
{
    const double left = (fa - fb) / (b - a);
    const double right = (fc - fb) / (c - b);
    if (!std::isfinite(left) || !std::isfinite(right) || !(fb >= 0))
        return undefined;
    if (left >= right) {
        const double zero = b + fb / left;
        const double expected = left * (c - zero);
        return left > 0 && zero <= c && qAbs(fc - expected) <= fraction * qMax(fc, expected) ? zero : undefined;
    }
    const double zero = b - fb / right;
    const double expected = right * (zero - a);
    return right > 0 && zero >= a && qAbs(fa - expected) <= fraction * qMax(fa, expected) ? zero : undefined;
}



ImplicitPlotSampler::Point interpolate(const ImplicitPlotSampler::Point& lo, double flo,
                                       const ImplicitPlotSampler::Point& hi, double fhi)
{
    double t = 0.5;
    if (std::isfinite(flo) && std::isfinite(fhi) && flo != fhi)
        t = qBound(0.0, flo / (flo - fhi), 1.0);
    return {lo.x + t * (hi.x - lo.x), lo.y + t * (hi.y - lo.y)};
}

}

size_t qHash(const ImplicitPlotSampler::Point& point, size_t seed)
{
    return qHashMulti(seed, point.x, point.y);
}

ImplicitPlotSampler::WideValue ImplicitPlotSampler::wideValueOf(const Quantity& result)
{
    // The same results have no value as for a function.
    if (std::isnan(PlotSampler::valueOf(result)))
        return {undefined, 0};
    return wideValueOf(result.numericValue().real);
}

ImplicitPlotSampler::WideValue ImplicitPlotSampler::wideValueOf(const HNumber& value)
{
    if (value.isNan())
        return {undefined, 0};
    if (value.isZero())
        return {0, 0};
    // The digits and the exponent of the number apart, as in 1.25e-400.
    const QString text = HMath::format(value, HNumber::Format::Scientific() + HNumber::Format::Precision(17));
    const qsizetype e = text.indexOf(QLatin1Char('e'), 0, Qt::CaseInsensitive);
    bool mantissaOk = false;
    bool exponentOk = true;
    WideValue wide{text.left(e < 0 ? text.size() : e).toDouble(&mantissaOk),
                   e < 0 ? 0 : text.mid(e + 1).toInt(&exponentOk)};
    if (!mantissaOk || !exponentOk || !std::isfinite(wide.mantissa) || wide.mantissa == 0)
        return {undefined, 0};
    // Rounding to 17 digits can give 10.
    while (qAbs(wide.mantissa) >= 10) {
        wide.mantissa /= 10;
        ++wide.exponent;
    }
    while (qAbs(wide.mantissa) < 1) {
        wide.mantissa *= 10;
        --wide.exponent;
    }
    return wide;
}

double ImplicitPlotSampler::Scale::operator()(const WideValue& value)
{
    if (value.mantissa == 0 || std::isnan(value.mantissa))
        return value.mantissa;
    // Until now, all values were zero or had no value, which no factor
    // changes.
    if (!m_exponent)
        m_exponent = value.exponent;
    const qint64 exponent = qint64(value.exponent) - *m_exponent;
    const double sign = value.mantissa < 0 ? -1 : 1;
    if (exponent > std::numeric_limits<double>::max_exponent10)
        return sign * std::numeric_limits<double>::infinity();
    if (exponent < std::numeric_limits<double>::min_exponent10 - 20)
        return sign * std::numeric_limits<double>::denorm_min();
    const double scaled = value.mantissa * std::pow(10.0, double(exponent));
    return scaled == 0 ? sign * std::numeric_limits<double>::denorm_min() : scaled;
}

qsizetype ImplicitPlotSampler::maxEvaluations(double width, double height)
{
    // The first grid, with one more cell on each side for rounding, plus
    // samples for long curves.
    const qsizetype columns = qsizetype(std::ceil(2 * width / baseCellPx)) + 3;
    const qsizetype rows = qsizetype(std::ceil(2 * height / baseCellPx)) + 3;
    return columns * rows + samplesPerGraphPixel * qsizetype(std::ceil(width + height));
}

void ImplicitPlotSampler::start(const Viewport& view, double cellPx, Region region, std::optional<bool> pastEdges)
{
    m_polarAngles = false;
    m_angularOrigin = false;
    m_checkUneven = false;
    m_unresolved = false;
    m_tracedEnds.clear();
    m_tracedIndex.clear();
    m_checks.clear();
    m_partChecks.clear();
    m_islands.clear();
    m_island = -1;
    m_outline = 0;
    m_checkedTiles.clear();
    m_failedCells.clear();
    m_view = view;
    m_region = region;
    m_cellPx = cellPx;
    const double xResolution = 2 * qMax(view.xResolution, PlotSampler::coordinateSpacing(view.xMin, view.xMax));
    const double yResolution = 2 * qMax(view.yResolution, PlotSampler::coordinateSpacing(view.yMin, view.yMax));
    m_xStep = PlotSampler::gridStepFor(view.xMax - view.xMin, qMax(1, int(std::ceil(view.width / baseCellPx))),
                                      xResolution);
    m_yStep = PlotSampler::gridStepFor(view.yMax - view.yMin, qMax(1, int(std::ceil(view.height / baseCellPx))),
                                      yResolution);
    // The grid reaches past the view. For a region, it does so also where
    // the view ends on one of its lines, so that a boundary along that line
    // has samples outside the region next to it.
    if (!pastEdges.value_or(region != Region::Zero)) {
        m_i0 = qint64(std::floor(view.xMin / m_xStep));
        m_i1 = qMax(m_i0 + 1, qint64(std::ceil(view.xMax / m_xStep)));
        m_j0 = qint64(std::floor(view.yMin / m_yStep));
        m_j1 = qMax(m_j0 + 1, qint64(std::ceil(view.yMax / m_yStep)));
    } else {
        m_i0 = qint64(std::ceil(view.xMin / m_xStep)) - 1;
        m_i1 = qMax(m_i0 + 1, qint64(std::floor(view.xMax / m_xStep)) + 1);
        m_j0 = qint64(std::ceil(view.yMin / m_yStep)) - 1;
        m_j1 = qMax(m_j0 + 1, qint64(std::floor(view.yMax / m_yStep)) + 1);
    }
    m_xBaseStep = m_xStep;
    m_yBaseStep = m_yStep;
    const auto levelsFor = [cellPx](double cell) {
        return cell > cellPx ? int(std::ceil(std::log2(cell / cellPx) - 1e-9)) : 0;
    };
    const int requestedLevel = qMax(levelsFor(view.xPixels(m_xStep)), levelsFor(view.yPixels(m_yStep)));
    // At the last level, edge probes still need a sample between grid
    // points. Stop splitting before neighboring coordinates round together.
    m_lastLevel = 0;
    while (m_lastLevel < requestedLevel && std::scalbn(m_xStep, -m_lastLevel - 1) >= xResolution
           && std::scalbn(m_yStep, -m_lastLevel - 1) >= yResolution) {
        ++m_lastLevel;
    }
    m_level = 0;
    m_phase = Phase::Base;
    m_index = 0;
    m_cells.clear();
    m_nextCells.clear();
    m_values.clear();
    m_strictValues.clear();
    m_chainStrict.clear();
    m_chainConstant.clear();
    m_chainScales.clear();
    m_chainBase.clear();
    m_logic = {};
    m_logicValues.clear();
    m_sizes.clear();
    m_truth = PlotLogic::allOf({region == Region::Zero       ? PlotLogic::Relation::Equal
                                : region == Region::Negative ? PlotLogic::Relation::Less
                                                             : PlotLogic::Relation::LessOrEqual});
    m_equationAreas.clear();
    m_equationMargin = {};
    m_request.reset();
    m_requestSizes = false;
    m_evaluations = 0;
    m_maxEvaluations = maxEvaluations(view.width, view.height);
    m_splitStart = 0;
    m_splitCells = 0;
    m_hasValue = false;
    m_incomplete = false;
    m_overflow = false;
    m_limited = false;
    m_precisionLimited = m_lastLevel < requestedLevel;
    m_areaCandidates.clear();
    m_areaCells.clear();
    m_crossings.clear();
    m_splits.clear();
    m_comparisonCells.clear();
    m_comparisonEdges.clear();
    m_comparisonVertices.clear();
    m_segments.clear();
    m_segmentSamples.clear();
    m_candidates.clear();
    m_touches.clear();
    m_touchOrder.clear();
    m_curve.clear();
    m_dashedCurve.clear();
    m_areas.clear();
    m_polygons.clear();
}

void ImplicitPlotSampler::startChain(const Viewport& view, double cellPx, const QVector<bool>& strict,
                                     const QVector<bool>& constant)
{
    const bool anyStrict = strict.contains(true);
    const bool anyInclusive = strict.contains(false);
    start(view, cellPx, anyStrict && anyInclusive ? Region::Mixed : anyStrict ? Region::Negative : Region::NotPositive);
    m_chainStrict = strict;
    m_chainConstant = constant;
    m_chainConstant.resize(strict.size(), false);
    QVector<PlotLogic::Relation> relations;
    for (const bool isStrict : strict)
        relations.append(isStrict ? PlotLogic::Relation::Less : PlotLogic::Relation::LessOrEqual);
    m_truth = PlotLogic::allOf(relations);
}

void ImplicitPlotSampler::startLogic(const Viewport& view, double cellPx, const PlotLogic& logic,
                                     const QVector<bool>& constant, const QVector<QVector<QRectF>>& equationAreas,
                                     const QSizeF& equationMargin, bool pastEdges)
{
    start(view, cellPx, Region::Mixed, pastEdges);
    m_logic = logic;
    m_truth = logic;
    m_equationMargin = equationMargin;
    m_chainStrict.clear();
    for (const PlotLogic::Relation relation : logic.relations)
        m_chainStrict.append(relation != PlotLogic::Relation::LessOrEqual);
    m_chainConstant = constant;
    m_chainConstant.resize(m_chainStrict.size(), false);
    // The areas of each equation, by the cells of the first grid they and
    // their margins reach.
    m_equationAreas.clear();
    m_equationAreas.resize(m_chainStrict.size());
    for (qsizetype k = 0; k < equationAreas.size() && k < m_equationAreas.size(); ++k) {
        for (const QRectF& rect : equationAreas.at(k)) {
            const qint64 i0 = qint64(std::floor((rect.left() - m_equationMargin.width()) / m_xBaseStep));
            const qint64 i1 = qint64(std::floor((rect.right() + m_equationMargin.width()) / m_xBaseStep));
            const qint64 j0 = qint64(std::floor((rect.top() - m_equationMargin.height()) / m_yBaseStep));
            const qint64 j1 = qint64(std::floor((rect.bottom() + m_equationMargin.height()) / m_yBaseStep));
            for (qint64 i = i0; i <= i1; ++i) {
                for (qint64 j = j0; j <= j1; ++j)
                    m_equationAreas[k][{i, j}].append(rect);
            }
        }
    }
}

bool ImplicitPlotSampler::nearEquationArea(qsizetype k, const Point& point) const
{
    if (k >= m_equationAreas.size())
        return false;
    const auto rects = m_equationAreas.at(k).constFind(
        {qint64(std::floor(point.x / m_xBaseStep)), qint64(std::floor(point.y / m_yBaseStep))});
    if (rects == m_equationAreas.at(k).constEnd())
        return false;
    // The edges of an area are part of it, as its samples are. The cells
    // that the area ends in lie within the margin.
    const double dx = m_equationMargin.width();
    const double dy = m_equationMargin.height();
    return std::any_of(rects->cbegin(), rects->cend(), [&](const QRectF& rect) {
        return point.x >= rect.left() - dx && point.x <= rect.right() + dx && point.y >= rect.top() - dy
            && point.y <= rect.bottom() + dy;
    });
}

QVector<double> ImplicitPlotSampler::comparisonsAt(const Point& point) const
{
    if (m_chainStrict.isEmpty())
        return {m_values.value(point, undefined)};
    return m_logicValues.value(point);
}

QVector<double> ImplicitPlotSampler::sizesAt(const Point& point) const
{
    QVector<double> values = comparisonsAt(point);
    const auto sizes = m_sizes.constFind(point);
    if (sizes != m_sizes.constEnd() && sizes->size() == values.size())
        return *sizes;
    for (double& value : values)
        value = qAbs(value);
    return values;
}

std::optional<bool> ImplicitPlotSampler::sizesKnown(const Point& point)
{
    if (m_sizes.contains(point))
        return true;
    if (budgetSpent())
        return false;
    m_request = point;
    m_requestSizes = true;
    return std::nullopt;
}

double ImplicitPlotSampler::sizedComparison(qsizetype k, double value) const
{
    const double scale = m_chainScales.value(k, 0);
    return scale > 0 && std::isfinite(scale) ? value / scale : value;
}

PlotLogic::State ImplicitPlotSampler::stateBetween(qsizetype k, double a, double b) const
{
    using State = PlotLogic::State;
    const double first = sizedComparison(k, a);
    const double second = sizedComparison(k, b);
    const double scale = m_chainScales.value(k, 0);
    const double tolerance = scale > 0 && std::isfinite(scale) ? onBoundaryPx : 0;
    if (first == 0 || second == 0 || (first < 0) != (second < 0)
        || qMax(qAbs(first), qAbs(second)) <= tolerance) {
        return State::On;
    }
    return first < 0 ? State::Below : State::Above;
}

ImplicitPlotSampler::Membership ImplicitPlotSampler::membershipFor(QVector<PlotLogic::State> states,
                                                                    const QVector<bool>& unknown) const
{
    // Try every state for each unknown comparison: the place is part of the
    // region if the expression holds in all of them, and left out if it
    // holds in none.
    QVector<qsizetype> open;
    for (qsizetype k = 0; k < unknown.size(); ++k) {
        if (unknown.at(k))
            open.append(k);
    }
    if (open.size() > 3)
        return Membership::Unknown;
    bool included = false;
    bool excluded = false;
    for (int combination = 0; combination < 1 << (2 * open.size()); ++combination) {
        for (qsizetype n = 0; n < open.size(); ++n)
            states[open.at(n)] = PlotLogic::State((combination >> (2 * n)) & 3);
        (m_truth.holds(states) ? included : excluded) = true;
    }
    return included && excluded ? Membership::Unknown : included ? Membership::Included : Membership::Excluded;
}

ImplicitPlotSampler::Membership ImplicitPlotSampler::membershipAt(const Point& point) const
{
    return holds(point, m_values.value(point, undefined)) ? Membership::Included : Membership::Excluded;
}

void ImplicitPlotSampler::setEvaluationLimit(qsizetype limit)
{
    m_maxEvaluations = qMin(limit, maxEvaluations(m_view.width, m_view.height));
}

void ImplicitPlotSampler::setPolarAngles(bool linearAxes)
{
    m_polarAngles = true;
    m_angularOrigin = linearAxes && m_view.xMin <= 0 && m_view.xMax >= 0 && m_view.yMin <= 0 && m_view.yMax >= 0;
}

bool ImplicitPlotSampler::atEnd() const
{
    return m_phase == Phase::Done && !m_request;
}

QVector<QPointF> ImplicitPlotSampler::takeCurve()
{
    return std::exchange(m_curve, {});
}

QVector<QPointF> ImplicitPlotSampler::takeDashedCurve()
{
    return std::exchange(m_dashedCurve, {});
}

QVector<QRectF> ImplicitPlotSampler::takeAreas()
{
    return std::exchange(m_areas, {});
}

QVector<QPolygonF> ImplicitPlotSampler::takePolygons()
{
    return std::exchange(m_polygons, {});
}

bool ImplicitPlotSampler::holds(const Point& point, double f) const
{
    switch (m_region) {
    case Region::Zero:
        return f == 0;
    case Region::Negative:
        return f < 0;
    case Region::NotPositive:
        return f <= 0;
    case Region::Mixed:
        // S <= F, so F < 0 means that S < 0 too. Where F is zero, a strict
        // comparison that is zero too leaves the point out.
        return f < 0 || (f == 0 && m_strictValues.value(point, undefined) < 0);
    }
    return false;
}

bool ImplicitPlotSampler::inside(const Point& point, double f) const
{
    // Curves are where F changes sign. A region changes where the point
    // stops being part of it: a zero of F lies inside for <= and outside for
    // <, so that a maximum of zero along a line of the region, as along
    // y = x for -(y - x)^2 <= 0, bounds nothing.
    return m_region == Region::Zero ? negative(f) : holds(point, f);
}

bool ImplicitPlotSampler::changes(const Point& a, double fa, const Point& b, double fb) const
{
    const bool aDefined = !std::isnan(fa);
    const bool bDefined = !std::isnan(fb);
    return aDefined != bDefined || (aDefined && bDefined && inside(a, fa) != inside(b, fb));
}

bool ImplicitPlotSampler::strictAt(const Point& point) const
{
    switch (m_region) {
    case Region::Zero:
    case Region::NotPositive:
        return false;
    case Region::Negative:
        return true;
    case Region::Mixed:
        return m_strictValues.value(point, undefined) == m_values.value(point, undefined);
    }
    return false;
}

bool ImplicitPlotSampler::strictTouch(const Point& point, const Point neighbors[4]) const
{
    if (m_region != Region::Mixed)
        return m_region == Region::Negative;
    if (!m_logic.isEmpty()) {
        // Each comparison as good as zero, compared to its values around,
        // lies on its boundary. The whole expression then tells whether the
        // point is part of the region.
        const auto values = m_logicValues.constFind(point);
        if (values == m_logicValues.constEnd())
            return strictAt(point);
        QVector<PlotLogic::State> states(values->size(), PlotLogic::State::Above);
        for (qsizetype k = 0; k < values->size(); ++k) {
            const double u = logicValue(k, values->at(k), point);
            if (m_logic.relations.at(k) == PlotLogic::Relation::Equal) {
                states[k] = u < 0 ? PlotLogic::State::On : PlotLogic::State::Above;
                continue;
            }
            double size = 0;
            for (int n = 0; n < 4; ++n) {
                const auto around = m_logicValues.constFind(neighbors[n]);
                if (around == m_logicValues.constEnd())
                    continue;
                const double v = logicValue(k, around->at(k), neighbors[n]);
                if (std::isfinite(v))
                    size = qMax(size, qAbs(v));
            }
            states[k] = u == 0 || qAbs(u) <= strictTouchFraction * size ? PlotLogic::State::On
                : u < 0                                                 ? PlotLogic::State::Below
                                                                        : PlotLogic::State::Above;
        }
        return !m_logic.holds(states);
    }
    if (strictAt(point))
        return true;
    double size = 0;
    for (int k = 0; k < 4; ++k) {
        const double s = m_strictValues.value(neighbors[k], undefined);
        if (std::isfinite(s))
            size = qMax(size, qAbs(s));
    }
    return qAbs(m_strictValues.value(point, undefined)) <= strictTouchFraction * size;
}

bool ImplicitPlotSampler::areaCandidate(const double corners[4], const Point points[4], bool active) const
{
    // F zero at all corners may be zero everywhere, also though zeros make
    // every cell active. Such an area fills only where zero satisfies the
    // relation, and needs no smaller cells either way.
    if (corners[0] == 0 && corners[1] == 0 && corners[2] == 0 && corners[3] == 0)
        return true;
    // Otherwise, the boundary can pass close to an active cell.
    return holds(points[0], corners[0]) && holds(points[1], corners[1]) && holds(points[2], corners[2])
        && holds(points[3], corners[3]) && !active;
}

bool ImplicitPlotSampler::showsTouch(bool minimum, bool strict) const
{
    // A minimum of zero is a solution for an equation and for F <= 0, where
    // the region is nothing else there. A maximum of zero leaves out a
    // line or a point of the region for F < 0, and lies inside for F <= 0.
    // In a mixed chain, the strict comparisons that are zero there decide.
    switch (m_region) {
    case Region::Zero:
        return true;
    case Region::Negative:
        return !minimum;
    case Region::NotPositive:
        return minimum;
    case Region::Mixed:
        return minimum != strict;
    }
    return false;
}

QSizeF ImplicitPlotSampler::cellSize() const
{
    return {m_view.xPixels(m_xStep), m_view.yPixels(m_yStep)};
}

std::optional<double> ImplicitPlotSampler::value(const Point& point)
{
    const auto found = m_values.constFind(point);
    if (found != m_values.constEnd())
        return *found;
    m_request = point;
    return std::nullopt;
}

double ImplicitPlotSampler::known(qint64 i, qint64 j) const
{
    return m_values.value(at(i, j), undefined);
}

bool ImplicitPlotSampler::budgetSpent() const
{
    // The last cells traced get their check too, and the points after it
    // that only some samples look for.
    const qsizetype reserved = !m_checkUneven || m_phase > Phase::Check ? 0
        : m_maxEvaluations / (m_phase == Phase::Check ? 2 * checkShare : checkShare);
    return m_evaluations >= m_maxEvaluations - reserved;
}

void ImplicitPlotSampler::stayAtLevel()
{
    // One level short of the size asked for shows nearly the same detail.
    m_limited = m_limited || qMax(m_view.xPixels(m_xStep), m_view.yPixels(m_yStep)) > 2 * m_cellPx;
}

bool ImplicitPlotSampler::affordable(const Point& point)
{
    if (!budgetSpent() || m_values.contains(point))
        return true;
    m_incomplete = true;
    return false;
}

void ImplicitPlotSampler::addArea(int level, const Cell& cell)
{
    if (m_areaCells.size() <= level)
        m_areaCells.resize(level + 1);
    m_areaCells[level].insert(cell);
}

bool ImplicitPlotSampler::onArea(qint64 i, qint64 j) const
{
    // Whether the sample lies on a corner or an edge of an area cell of any
    // level up to the current one.
    for (int level = 0; level < m_areaCells.size() && level <= m_level; ++level) {
        const QSet<Cell>& cells = m_areaCells.at(level);
        if (cells.isEmpty())
            continue;
        const int shift = m_level - level;
        const qint64 mask = (qint64(1) << shift) - 1;
        const qint64 ci = i >> shift;
        const qint64 cj = j >> shift;
        for (qint64 di = (i & mask) == 0 ? -1 : 0; di <= 0; ++di) {
            for (qint64 dj = (j & mask) == 0 ? -1 : 0; dj <= 0; ++dj) {
                if (cells.contains({ci + di, cj + dj}))
                    return true;
            }
        }
    }
    return false;
}

bool ImplicitPlotSampler::onArea(const Vertex& vertex) const
{
    return vertex.kind == Vertex::LatticePoint && onArea(vertex.i, vertex.j);
}

bool ImplicitPlotSampler::step(const Function& function)
{
    return stepComparisons([&function](double x, double y, bool) -> std::optional<Comparisons> {
        const std::optional<double> f = function(x, y);
        if (!f)
            return std::nullopt;
        return Comparisons{{*f}, {}};
    });
}

bool ImplicitPlotSampler::stepChain(const ChainFunction& function)
{
    return stepComparisons([&function](double x, double y, bool) -> std::optional<Comparisons> {
        std::optional<QVector<double>> values = function(x, y);
        if (!values)
            return std::nullopt;
        return Comparisons{std::move(*values), {}};
    });
}

bool ImplicitPlotSampler::stepComparisons(const ComparisonFunction& function)
{
    return stepValues([this, &function](double x, double y) -> std::optional<Value> {
        const std::optional<Comparisons> comparisons = function(x, y, m_requestSizes);
        if (!comparisons)
            return std::nullopt;
        const Point point{x, y};
        // Without sizes, each value is its own size.
        if (m_requestSizes) {
            QVector<double> sizes = comparisons->sizes;
            if (sizes.size() != comparisons->values.size()) {
                sizes = comparisons->values;
                for (double& size : sizes)
                    size = qAbs(size);
            }
            m_sizes.insert(point, sizes);
        }
        if (m_chainStrict.isEmpty())
            return Value{comparisons->values.value(0, undefined), undefined};
        // Until the first grid is complete, the values keep their own sizes.
        if (m_chainScales.isEmpty())
            m_chainBase.insert(point, comparisons->values);
        m_logicValues.insert(point, comparisons->values);
        return combine(point, comparisons->values);
    });
}

double ImplicitPlotSampler::normalizeComparison(double value, double scale, bool strict)
{
    if (std::isnan(value))
        return undefined;
    if (!(scale > 0) || !std::isfinite(scale)) {
        const bool holds = strict ? value < 0 : value <= 0;
        return holds ? -flatComparisonPx : flatComparisonPx;
    }
    const double result = value / scale;
    if (result == 0 && value != 0)
        return std::copysign(std::numeric_limits<double>::denorm_min(), value);
    if (std::isinf(result) && std::isfinite(value))
        return std::copysign(std::numeric_limits<double>::max(), value);
    return result;
}

double ImplicitPlotSampler::logicValue(qsizetype k, double value, const Point& point) const
{
    if (std::isnan(value))
        return undefined;
    if (m_logic.relations.at(k) == PlotLogic::Relation::Equal) {
        // An equation holds on an area where it never changes and holds, or
        // where it is zero in or next to an area that the pass of its curve
        // found, so that the region reaches as far as the area does.
        const bool holds = value == 0 && (m_chainConstant.at(k) || nearEquationArea(k, point));
        return holds ? -flatComparisonPx : flatComparisonPx;
    }
    if (m_chainScales.isEmpty())
        return value;
    return normalizeComparison(value, m_chainScales.at(k), m_chainStrict.at(k));
}

ImplicitPlotSampler::Value ImplicitPlotSampler::combine(const Point& point, const QVector<double>& comparisons) const
{
    if (comparisons.size() != m_chainStrict.size())
        return {undefined, undefined};
    if (!m_logic.isEmpty()) {
        QVector<double> values(comparisons.size());
        for (qsizetype k = 0; k < comparisons.size(); ++k)
            values[k] = logicValue(k, comparisons.at(k), point);
        const PlotLogic::Value value = m_logic.value(values);
        return {value.f, value.strict};
    }
    double f = -std::numeric_limits<double>::infinity();
    double strict = -std::numeric_limits<double>::infinity();
    bool missing = false;
    bool known = false;
    for (qsizetype k = 0; k < comparisons.size(); ++k) {
        const double value = m_chainScales.isEmpty()
            ? comparisons.at(k)
            : normalizeComparison(comparisons.at(k), m_chainScales.at(k), m_chainStrict.at(k));
        if (std::isnan(value)) {
            missing = true;
            continue;
        }
        known = true;
        f = qMax(f, value);
        if (m_chainStrict.at(k))
            strict = qMax(strict, value);
    }
    // A chain is false where one of its comparisons fails, also where
    // another one has no value, and otherwise undefined there.
    if (missing && (!known || PlotLogic::holds({f, strict})))
        return {undefined, undefined};
    return {f, m_region == Region::Mixed ? strict : undefined};
}

void ImplicitPlotSampler::scaleChain()
{
    // The typical change of each comparison from one point of the grid to
    // the next, along X and along Y, in pixels. Medians leave out poles and
    // jumps, and changes of zero, as of x along Y, say nothing. A constant
    // comparison keeps a scale of zero.
    const qsizetype count = m_chainStrict.size();
    QVector<double> scales(count, 0);
    QVector<double> changes;
    for (qsizetype k = 0; k < count; ++k) {
        if (m_chainConstant.at(k))
            continue;
        double steepest = 0;
        for (const bool alongX : {true, false}) {
            changes.clear();
            for (qint64 j = m_j0; j <= m_j1 - (alongX ? 0 : 1); ++j) {
                for (qint64 i = m_i0; i <= m_i1 - (alongX ? 1 : 0); ++i) {
                    const auto a = m_chainBase.constFind(at(i, j));
                    const auto b = m_chainBase.constFind(alongX ? at(i + 1, j) : at(i, j + 1));
                    if (a == m_chainBase.constEnd() || b == m_chainBase.constEnd())
                        continue;
                    const double change = qAbs(b->at(k) - a->at(k));
                    if (std::isfinite(change) && change > 0)
                        changes.append(change);
                }
            }
            if (changes.isEmpty())
                continue;
            const auto middle = changes.begin() + changes.size() / 2;
            std::nth_element(changes.begin(), middle, changes.end());
            steepest = qMax(steepest, *middle / (alongX ? m_view.xPixels(m_xStep) : m_view.yPixels(m_yStep)));
        }
        if (std::isfinite(steepest) && steepest > 0) {
            scales[k] = steepest;
            continue;
        }
        // The samples happen not to change. Its largest value, if any, then
        // lies as far from zero as a constant comparison would.
        double largest = 0;
        for (const QVector<double>& values : std::as_const(m_chainBase)) {
            if (std::isfinite(values.at(k)))
                largest = qMax(largest, qAbs(values.at(k)));
        }
        const double sized = largest / flatComparisonPx;
        scales[k] = sized > 0 ? sized : largest > 0 ? largest : 1;
    }
    m_chainScales = scales;
    for (auto entry = m_chainBase.cbegin(); entry != m_chainBase.cend(); ++entry) {
        const Value value = combine(entry.key(), entry.value());
        m_values.insert(entry.key(), value.f);
        if (m_region == Region::Mixed)
            m_strictValues.insert(entry.key(), value.strict);
    }
    m_chainBase.clear();
}

bool ImplicitPlotSampler::stepValues(const ValueFunction& function)
{
    while (m_phase != Phase::Done || m_request) {
        if (m_request) {
            const Point point = *m_request;
            const std::optional<Value> result = function(point.x, point.y);
            if (!result)
                return false;
            m_request.reset();
            m_requestSizes = false;
            m_values.insert(point, result->f);
            if (m_region == Region::Mixed)
                m_strictValues.insert(point, result->strict);
            ++m_evaluations;
            if (std::isfinite(result->f) && point.x >= m_view.xMin && point.x <= m_view.xMax
                && point.y >= m_view.yMin && point.y <= m_view.yMax) {
                m_hasValue = true;
            }
            return true;
        }

        switch (m_phase) {
        case Phase::Base: {
            const qint64 columns = m_i1 - m_i0 + 1;
            const qint64 points = columns * (m_j1 - m_j0 + 1);
            while (m_index < points && !m_request) {
                if (value(at(m_i0 + m_index % columns, m_j0 + m_index / columns)))
                    ++m_index;
            }
            if (!m_request) {
                if (!m_chainStrict.isEmpty())
                    scaleChain();
                classifyBaseCells();
            }
            break;
        }
        case Phase::Areas:
            // The relation at the center tells an area from zeros that only
            // the corners share.
            while (m_index < m_areaCandidates.size() && !m_request) {
                const Cell& cell = m_areaCandidates.at(m_index);
                const Point middle{(double(cell.i) + 0.5) * m_xStep, (double(cell.j) + 0.5) * m_yStep};
                const std::optional<double> center = value(middle);
                if (!center)
                    break;
                const bool zeros = known(cell.i, cell.j) == 0 && known(cell.i + 1, cell.j) == 0
                    && known(cell.i, cell.j + 1) == 0 && known(cell.i + 1, cell.j + 1) == 0;
                if (zeros && *center == 0) {
                    if (holds(middle, 0) && holds(at(cell.i, cell.j), 0) && holds(at(cell.i + 1, cell.j), 0)
                        && holds(at(cell.i, cell.j + 1), 0) && holds(at(cell.i + 1, cell.j + 1), 0)) {
                        addArea(m_level, cell);
                    }
                } else if (!zeros && holds(middle, *center)) {
                    addArea(m_level, cell);
                } else {
                    m_cells.append(cell);
                }
                ++m_index;
            }
            if (!m_request) {
                m_areaCandidates.clear();
                beginLevel();
            }
            break;
        case Phase::Split:
            while (m_index < m_cells.size() && !m_request) {
                if (!splitFits()) {
                    // Stay at this level. Its values are all known.
                    stayAtLevel();
                    m_nextCells.clear();
                    if (m_areaCells.size() > m_level + 1)
                        m_areaCells.resize(m_level + 1);
                    m_phase = Phase::Edges;
                    m_index = 0;
                    break;
                }
                if (splitCell(m_cells.at(m_index)))
                    ++m_index;
            }
            if (m_phase == Phase::Split && !m_request) {
                m_cells = std::exchange(m_nextCells, {});
                m_xStep /= 2;
                m_yStep /= 2;
                ++m_level;
                beginLevel();
            }
            break;
        case Phase::Edges: {
            // A cached group can have many cells to clip without requesting
            // a new sample. Give the plot's time slice a chance to end.
            constexpr qsizetype comparisonCellsPerStep = 64;
            const qsizetype end = m_chainStrict.size() > 1 ? qMin(m_index + comparisonCellsPerStep, m_cells.size())
                                                          : m_cells.size();
            while (m_index < end && !m_request) {
                if (traceCell(m_cells.at(m_index))) {
                    if (m_checkUneven)
                        m_tracedEnds.append({m_polygons.size(), m_segments.size()});
                    ++m_index;
                }
            }
            if (!m_request) {
                if (m_index < m_cells.size())
                    return true;
                m_index = 0;
                if (m_checkUneven) {
                    m_phase = Phase::Check;
                    startCheck();
                } else {
                    collectTouchCandidates();
                    m_phase = Phase::Touches;
                }
            }
            break;
        }
        case Phase::Check:
            while (m_index < m_checks.size() && !m_request) {
                if (checkCell(CellCheck(m_checks.at(m_index))))
                    ++m_index;
                if (m_index == m_checks.size())
                    m_checks += std::exchange(m_partChecks, {});
            }
            if (!m_request && m_island < 0) {
                if (!m_checkedTiles.isEmpty())
                    findIslands();
                m_island = 0;
            }
            while (!m_request && m_island < m_islands.size()) {
                if (checkIsland(m_islands.at(m_island)))
                    ++m_island;
            }
            while (!m_request && !smallCells() && m_outline < m_cells.size()) {
                if (checkOutline(m_outline))
                    ++m_outline;
            }
            if (!m_request) {
                finishCheck();
                collectTouchCandidates();
                m_phase = Phase::Touches;
                m_index = 0;
            }
            break;
        case Phase::Touches:
            while (m_index < m_candidates.size() && !m_request) {
                if (followTouch(m_candidates.at(m_index)))
                    ++m_index;
            }
            if (!m_request) {
                linkTouches();
                assemble();
                collectAreas();
                m_phase = Phase::Done;
            }
            break;
        case Phase::Done:
            break;
        }
    }
    return true;
}

bool ImplicitPlotSampler::active(const double corners[4], double curvature) const
{
    int defined = 0;
    int negatives = 0;
    double nearest = std::numeric_limits<double>::infinity();
    for (int k = 0; k < 4; ++k) {
        const double f = corners[k];
        if (std::isnan(f))
            continue;
        ++defined;
        negatives += negative(f);
        nearest = qMin(nearest, qAbs(f));
    }
    // Next to a point without a value, such as a pole of 1/x, the values that
    // exist say nothing about F there. The curve can pass close to it.
    if (defined < 4)
        return defined > 0;
    return (negatives > 0 && negatives < 4) || nearest <= curvatureMargin * curvature;
}

void ImplicitPlotSampler::classifyBaseCells()
{
    // Second differences along X at (i, j), and along Y, moved inside the grid
    // at its edges. NaN where a sample has no value.
    const auto xDifference = [this](qint64 i, qint64 j) {
        const qint64 c = qBound(m_i0 + 1, i, m_i1 - 1);
        return m_i1 - m_i0 >= 2 ? known(c - 1, j) - 2 * known(c, j) + known(c + 1, j) : undefined;
    };
    const auto yDifference = [this](qint64 i, qint64 j) {
        const qint64 c = qBound(m_j0 + 1, j, m_j1 - 1);
        return m_j1 - m_j0 >= 2 ? known(i, c - 1) - 2 * known(i, c) + known(i, c + 1) : undefined;
    };
    // How far F can bend between the corners along one axis: the larger
    // second difference, plus how much they differ. A pole between the
    // samples changes them abruptly, while they change little for a smooth F.
    const auto bend = [](double first, double second) {
        double result = 0;
        if (std::isfinite(first))
            result = qAbs(first);
        if (std::isfinite(second))
            result = qMax(result, qAbs(second));
        if (std::isfinite(first) && std::isfinite(second))
            result += qAbs(second - first);
        return result;
    };
    for (qint64 j = m_j0; j < m_j1; ++j) {
        for (qint64 i = m_i0; i < m_i1; ++i) {
            const double corners[4] = {known(i, j), known(i + 1, j), known(i, j + 1), known(i + 1, j + 1)};
            const Point points[4] = {at(i, j), at(i + 1, j), at(i, j + 1), at(i + 1, j + 1)};
            // Curvature in X and in Y can both bend F toward zero.
            const double xCurvature = qMax(bend(xDifference(i, j), xDifference(i + 1, j)),
                                           bend(xDifference(i, j + 1), xDifference(i + 1, j + 1)));
            const double yCurvature = qMax(bend(yDifference(i, j), yDifference(i, j + 1)),
                                           bend(yDifference(i + 1, j), yDifference(i + 1, j + 1)));
            const bool isActive = active(corners, xCurvature + yCurvature) || hasComparisonCrossing(points);
            if (areaCandidate(corners, points, isActive))
                m_areaCandidates.append({i, j});
            else if (isActive)
                m_cells.append({i, j});
        }
    }
    m_phase = Phase::Areas;
    m_index = 0;
}

void ImplicitPlotSampler::beginLevel()
{
    m_index = 0;
    // Plan with the samples that the last split took for each cell.
    const double splitCost = m_splitCells > 0 ? double(m_evaluations - m_splitStart) / double(m_splitCells)
                                              : firstSplitCost;
    // Unless the children reach the size asked for, they may become the last
    // level and check their edges too.
    const double cellCost = crossingCost + (m_level + 1 < m_lastLevel ? edgeCheckCost : 0);
    const double planned = double(m_evaluations) + double(m_cells.size()) * (splitCost + 2 * cellCost);
    if (m_level < m_lastLevel && planned <= planningShare * double(m_maxEvaluations)) {
        m_phase = Phase::Split;
        m_splitStart = m_evaluations;
        m_splitCells = m_cells.size();
        return;
    }
    // Cells of the curve that could not get smaller.
    if (m_level < m_lastLevel && !m_cells.isEmpty())
        stayAtLevel();
    m_phase = Phase::Edges;
}

bool ImplicitPlotSampler::splitFits() const
{
    // Plan the split again with what it took so far, once that says enough.
    // A lower limit, or more samples or children than planned, can leave too
    // few samples for the crossings of the next level.
    const double cells = double(m_cells.size());
    const double done = double(m_index);
    const bool measured = m_index >= qMax(qsizetype(64), m_cells.size() / 8);
    const double splitCost = measured ? double(m_evaluations - m_splitStart) / done : firstSplitCost;
    const double children = measured ? double(m_nextCells.size()) * cells / done : 2 * cells;
    const double cellCost = crossingCost + (m_level + 1 < m_lastLevel ? edgeCheckCost : 0);
    return double(m_evaluations) + (cells - done) * splitCost + children * cellCost <= double(m_maxEvaluations);
}

bool ImplicitPlotSampler::splitCell(const Cell& cell)
{
    // The corners, the middles of the edges and the center, on the lattice
    // of the next level.
    const double xStep = m_xStep / 2;
    const double yStep = m_yStep / 2;
    double grid[3][3];
    Point places[3][3];
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            places[r][c] = {double(2 * cell.i + c) * xStep, double(2 * cell.j + r) * yStep};
            const std::optional<double> f = value(places[r][c]);
            if (!f)
                return false;
            grid[r][c] = *f;
        }
    }

    double xCurvature = 0;
    double yCurvature = 0;
    for (int k = 0; k < 3; ++k) {
        const double dx = grid[k][0] - 2 * grid[k][1] + grid[k][2];
        if (std::isfinite(dx))
            xCurvature = qMax(xCurvature, qAbs(dx));
        const double dy = grid[0][k] - 2 * grid[1][k] + grid[2][k];
        if (std::isfinite(dy))
            yCurvature = qMax(yCurvature, qAbs(dy));
    }
    // Children where the relation holds at all corners may lie inside an
    // area. Where F is zero at the corners, the relation at their centers,
    // on the lattice of the level after the next, tells. Elsewhere, F is too
    // far from zero to change sign inside. All values come first, so that a
    // retry adds nothing twice.
    enum class Fate { Drop, Area, Split };
    Fate fates[2][2];
    for (int b = 0; b <= 1; ++b) {
        for (int a = 0; a <= 1; ++a) {
            const double corners[4] = {grid[b][a], grid[b][a + 1], grid[b + 1][a], grid[b + 1][a + 1]};
            const Point points[4] = {places[b][a], places[b][a + 1], places[b + 1][a], places[b + 1][a + 1]};
            const bool isActive = active(corners, xCurvature + yCurvature) || hasComparisonCrossing(points);
            fates[b][a] = isActive ? Fate::Split : Fate::Drop;
            if (!areaCandidate(corners, points, isActive))
                continue;
            if (corners[0] != 0 || corners[1] != 0 || corners[2] != 0 || corners[3] != 0) {
                fates[b][a] = Fate::Area;
                continue;
            }
            const Point middle{double(4 * cell.i + 2 * a + 1) * xStep / 2, double(4 * cell.j + 2 * b + 1) * yStep / 2};
            const std::optional<double> f = value(middle);
            if (!f)
                return false;
            const bool zeroHolds = holds(middle, 0) && holds(points[0], 0) && holds(points[1], 0)
                && holds(points[2], 0) && holds(points[3], 0);
            fates[b][a] = *f != 0 ? Fate::Split : zeroHolds ? Fate::Area : Fate::Drop;
        }
    }
    for (int b = 0; b <= 1; ++b) {
        for (int a = 0; a <= 1; ++a) {
            const Cell child{2 * cell.i + a, 2 * cell.j + b};
            if (fates[b][a] == Fate::Area)
                addArea(m_level + 1, child);
            else if (fates[b][a] == Fate::Split)
                m_nextCells.append(child);
        }
    }
    return true;
}

ImplicitPlotSampler::Status ImplicitPlotSampler::findCrossing(Point lo, double flo, Point hi, double fhi,
                                                              double widthPx, Point& result, Point& outside,
                                                              std::optional<Membership>& membership, bool exactLo,
                                                              bool exactHi, qsizetype comparison)
{
    const bool tracingZero = comparison >= 0 || m_region == Region::Zero;
    const auto onNegativeSide = [&](const Point& point, double f) {
        return comparison >= 0 ? negative(f) : inside(point, f);
    };
    const Point firstLo = lo;
    const Point firstHi = hi;
    // Where a region changes at a pole or a jump, that place bounds it too.
    // A jump that stayed next to a sample of the grid all along lies at that
    // sample, as for floor(x) at x = 1, and the sample tells whether it is
    // part of the region. Elsewhere, the comparisons around it tell.
    const auto abrupt = [&]() {
        result = interpolate(lo, flo, hi, fhi);
        for (const bool atLo : {true, false}) {
            const Point& sample = atLo ? lo : hi;
            const Point& other = atLo ? hi : lo;
            if (!(atLo ? exactLo && lo == firstLo : exactHi && hi == firstHi))
                continue;
            // The jump lies at the sample where a point a tiny step from it
            // is already past the jump.
            const Point tiny{sample.x + sampleEdgeShare * (other.x - sample.x),
                             sample.y + sampleEdgeShare * (other.y - sample.y)};
            if (tiny == sample || !affordable(tiny))
                continue;
            const std::optional<double> ft = value(tiny);
            if (!ft)
                return Status::NeedValue;
            if (!std::isnan(*ft) && inside(tiny, *ft) != inside(sample, atLo ? flo : fhi)) {
                result = sample;
                membership = membershipAt(sample);
                return Status::Found;
            }
        }
        membership = jumpMembership(firstLo, firstHi, lo, hi, widthPx);
        return Status::Found;
    };
    int growth = 0;
    while (true) {
        outside = onNegativeSide(lo, flo) ? hi : lo;
        const Point middle{lo.x + (hi.x - lo.x) / 2, lo.y + (hi.y - lo.y) / 2};
        if (middle == lo || middle == hi) {
            result = interpolate(lo, flo, hi, fhi);
            return Status::Found;
        }
        // Without samples left, a sign change could still be a pole or a
        // jump. Leave it out rather than draw a false line.
        if (!affordable(middle))
            return Status::None;
        std::optional<double> fm = value(middle);
        if (!fm)
            return Status::NeedValue;
        if (comparison >= 0)
            fm = comparisonsAt(middle).value(comparison, undefined);
        if (std::isnan(*fm)) {
            // The sign changes across a part without values, which bounds
            // nothing for a curve. A region ends at the edge of that part on
            // the side where it holds.
            if (tracingZero)
                return Status::None;
            const bool loInside = inside(lo, flo);
            DomainEdge edge = DomainEdge::None;
            return findDomainCrossing(loInside ? lo : hi, loInside ? flo : fhi, middle, widthPx / 2, result,
                                      outside, edge, membership, loInside ? exactLo && lo == firstLo
                                                                          : exactHi && hi == firstHi);
        }
        const double change = qAbs(fhi - flo);
        // Across a pole the middle lies past both ends, on the branch nearer
        // to the pole. Across a jump nearly all the change lies in one half.
        // A value too large for a double keeps only its sign, so it never
        // shows that F is straight there.
        const bool infinite = std::isinf(flo) || std::isinf(fhi) || std::isinf(*fm);
        const bool beyond = *fm < qMin(flo, fhi) || *fm > qMax(flo, fhi);
        // Where F is zero at both ends, only S tells where the region
        // changes, so the values say nothing about the place.
        const bool flat = change == 0;
        const bool steep = infinite || beyond || flat || qAbs(*fm - flo) < change / 4
            || qAbs(fhi - *fm) < change / 4;
        if (onNegativeSide(middle, *fm) == onNegativeSide(lo, flo)) {
            lo = middle;
            flo = *fm;
        } else {
            hi = middle;
            fhi = *fm;
        }
        outside = onNegativeSide(lo, flo) ? hi : lo;
        if (!steep) {
            result = interpolate(lo, flo, hi, fhi);
            return Status::Found;
        }
        // A curve has no point at a pole, so its halving can stop early. A
        // region changes there, so its halving goes on to find the place.
        growth = beyond ? growth + 1 : 0;
        if (growth >= poleSteps && tracingZero) {
            result = interpolate(lo, flo, hi, fhi);
            return Status::Jump;
        }
        widthPx /= 2;
        if (widthPx < minJumpWidthPx) {
            result = interpolate(lo, flo, hi, fhi);
            if (std::isinf(flo) && std::isinf(fhi)) {
                // A zero between two values too large to tell apart from a
                // pole.
                m_overflow = true;
                return Status::Jump;
            }
            if (fhi == flo)
                return Status::Found;
            if (std::isinf(flo) || std::isinf(fhi) || !(qAbs(fhi - flo) < minJumpChangeKept * change))
                return tracingZero ? Status::Jump : abrupt();
            return Status::Found;
        }
    }
}

ImplicitPlotSampler::Membership ImplicitPlotSampler::jumpMembership(const Point& firstLo, const Point& firstHi,
                                                                    const Point& lo, const Point& hi,
                                                                    double widthPx) const
{
    using State = PlotLogic::State;
    const QVector<double> atLo = comparisonsAt(lo);
    const QVector<double> atHi = comparisonsAt(hi);
    const QVector<double> atFirstLo = comparisonsAt(firstLo);
    const QVector<double> atFirstHi = comparisonsAt(firstHi);
    const qsizetype count = m_truth.relations.size();
    if (atLo.size() != count || atHi.size() != count || atFirstLo.size() != count || atFirstHi.size() != count)
        return Membership::Unknown;
    // How much narrower the last interval is than the edge.
    const double span = qMax(qAbs(firstHi.x - firstLo.x), qAbs(firstHi.y - firstLo.y));
    const double ratio = span > 0 ? qMax(qAbs(hi.x - lo.x), qAbs(hi.y - lo.y)) / span : 0;
    const Point middle{(lo.x + hi.x) / 2, (lo.y + hi.y) / 2};
    QVector<State> states(count, State::Undefined);
    QVector<bool> unknown(count, false);
    for (qsizetype k = 0; k < count; ++k) {
        const double a = sizedComparison(k, atLo.at(k));
        const double b = sizedComparison(k, atHi.at(k));
        const double firstA = sizedComparison(k, atFirstLo.at(k));
        const double firstB = sizedComparison(k, atFirstHi.at(k));
        // Without a value on either side, it has none there either. Where it
        // has a value on one side only, its own domain ends there, and the
        // samples do not tell which side the place belongs to.
        if (std::isnan(a) && std::isnan(b))
            continue;
        if (std::isnan(a) || std::isnan(b)) {
            unknown[k] = true;
            continue;
        }
        // At a pole, the comparison has no value. A finite jump could have
        // either value at the place itself, or another one.
        const double around = qMax(qAbs(firstA), qAbs(firstB));
        if (std::isinf(a) || std::isinf(b)
            || (std::isfinite(around) && qMin(qAbs(a), qAbs(b)) >= poleGrowth * around && around > 0)) {
            continue;
        }
        const double scale = m_chainScales.value(k, 0);
        const double reach = continuousSlopeFactor
            * qMax(ratio * qAbs(firstB - firstA), scale > 0 && std::isfinite(scale) ? widthPx : 0.0);
        if (!(qAbs(b - a) <= reach)) {
            unknown[k] = true;
            continue;
        }
        states[k] = stateBetween(k, atLo.at(k), atHi.at(k));
    }
    // Joined conditions count an equation only on its areas.
    for (qsizetype k = 0; k < count; ++k) {
        if (!m_logic.isEmpty() && m_truth.relations.at(k) == PlotLogic::Relation::Equal
            && !m_chainConstant.value(k) && !nearEquationArea(k, middle) && states.at(k) == State::On) {
            states[k] = State::Above;
        }
    }
    return membershipFor(states, unknown);
}

ImplicitPlotSampler::Status ImplicitPlotSampler::findDomainCrossing(Point defined, double fd, Point undefinedEnd,
                                                                    double widthPx, Point& result, Point& outside,
                                                                    DomainEdge& edge,
                                                                    std::optional<Membership>& membership,
                                                                    bool exactDefined, bool exactUndefined)
{
    const Point firstDefined = defined;
    const Point firstUndefined = undefinedEnd;
    // Halve the edge toward the end without a value, keeping a defined end,
    // until F changes sign or the edge of the domain is narrower than a jump.
    while (true) {
        const Point middle{defined.x + (undefinedEnd.x - defined.x) / 2,
                           defined.y + (undefinedEnd.y - defined.y) / 2};
        widthPx /= 2;
        if (widthPx < minJumpWidthPx || middle == defined || middle == undefinedEnd) {
            // Where the region reaches the edge of the domain, that edge
            // bounds it, also where the points without a value form a line
            // or a single point, as the line x = 0 for x/x = 1.
            if (m_region == Region::Zero || !holds(defined, fd))
                return Status::None;
            edge = DomainEdge::Found;
            outside = defined;
            // An edge that stayed next to a sample of the grid lies at that
            // sample where a point a tiny step from it lies past the edge:
            // the sample has a value, as sqrt(x) at x = 0, and is part of
            // the region, or it has none, as ln(x) there or x/x on the line
            // x = 0, and is left out.
            const auto atSample = [&](const Point& sample, const Point& toward, bool defined) -> std::optional<bool> {
                const Point tiny{sample.x + sampleEdgeShare * (toward.x - sample.x),
                                 sample.y + sampleEdgeShare * (toward.y - sample.y)};
                if (tiny == sample || !affordable(tiny))
                    return false;
                const std::optional<double> ft = value(tiny);
                if (!ft)
                    return std::nullopt;
                return std::isnan(*ft) == defined;
            };
            if (exactUndefined && undefinedEnd == firstUndefined) {
                const std::optional<bool> at = atSample(undefinedEnd, defined, false);
                if (!at)
                    return Status::NeedValue;
                if (*at) {
                    result = undefinedEnd;
                    membership = Membership::Excluded;
                    return Status::Found;
                }
            }
            result = defined;
            if (exactDefined && defined == firstDefined) {
                const std::optional<bool> at = atSample(defined, undefinedEnd, true);
                if (!at)
                    return Status::NeedValue;
                if (*at) {
                    membership = Membership::Included;
                    return Status::Found;
                }
            }
            // Elsewhere, the edge is left out only where the sizes of the
            // operands show that a comparison has no value there, as for
            // ln(x), and the samples cannot tell otherwise.
            Membership decided = Membership::Unknown;
            const Status status = domainMembership(defined, undefinedEnd, decided);
            if (status == Status::NeedValue)
                return status;
            membership = decided;
            return Status::Found;
        }
        if (!affordable(middle))
            return Status::None;
        const std::optional<double> fm = value(middle);
        if (!fm)
            return Status::NeedValue;
        if (std::isnan(*fm)) {
            undefinedEnd = middle;
        } else if (*fm == 0 && m_region == Region::Zero) {
            result = middle;
            outside = middle;
            return Status::Found;
        } else if (inside(middle, *fm) != inside(defined, fd)) {
            return findCrossing(defined, fd, middle, *fm, widthPx, result, outside, membership,
                                exactDefined && defined == firstDefined);
        } else {
            defined = middle;
            fd = *fm;
        }
    }
}

ImplicitPlotSampler::Status ImplicitPlotSampler::domainMembership(const Point& defined, const Point& undefinedEnd,
                                                                  Membership& membership)
{
    using State = PlotLogic::State;
    membership = Membership::Unknown;
    // Points at distances from the edge that grow by the same factor each
    // time, from the middle of the last interval, which lies within half
    // its width of the edge. The farthest one lies about half a cell away.
    const Point step{defined.x - undefinedEnd.x, defined.y - undefinedEnd.y};
    const Point middle{(defined.x + undefinedEnd.x) / 2, (defined.y + undefinedEnd.y) / 2};
    Point probes[3];
    double factor = 1;
    for (Point& probe : probes) {
        factor *= domainProbeFactor;
        probe = {middle.x + factor * step.x, middle.y + factor * step.y};
    }
    for (const Point& probe : probes) {
        const std::optional<bool> known = sizesKnown(probe);
        if (!known)
            return Status::NeedValue;
        if (!*known)
            return Status::Found;
    }
    const QVector<double> atDefined = comparisonsAt(defined);
    const QVector<double> atUndefined = comparisonsAt(undefinedEnd);
    const QVector<double> sizes[3] = {sizesAt(probes[0]), sizesAt(probes[1]), sizesAt(probes[2])};
    const qsizetype count = m_truth.relations.size();
    if (atDefined.size() != count || atUndefined.size() != count
        || std::any_of(std::begin(sizes), std::end(sizes), [count](const QVector<double>& size) {
               return size.size() != count;
           })) {
        return Status::Found;
    }
    QVector<State> states(count, State::Undefined);
    QVector<bool> unknown(count, false);
    for (qsizetype k = 0; k < count; ++k) {
        if (std::isnan(atDefined.at(k)))
            continue;
        if (!std::isnan(atUndefined.at(k))) {
            states[k] = stateBetween(k, atDefined.at(k), atUndefined.at(k));
            continue;
        }
        // The comparison loses its value at the edge. Where the sizes of its
        // operands seem to grow without bound toward it, it is taken to have
        // no real value there either, as ln(x) has none at x = 0. Three
        // samples suggest this but cannot prove it. Where they settle, the
        // edge could still have no value, as for sqrt(x)/sqrt(x) at x = 0,
        // so the samples cannot tell.
        const double s1 = sizes[0].at(k);
        const double s2 = sizes[1].at(k);
        const double s3 = sizes[2].at(k);
        const double d12 = qAbs(s1 - s2);
        const double d23 = qAbs(s2 - s3);
        if (std::isinf(s1) || (s1 > s2 && s2 > s3 && d12 >= divergingShare * d23))
            continue;
        unknown[k] = true;
    }
    for (qsizetype k = 0; k < count; ++k) {
        if (!m_logic.isEmpty() && m_truth.relations.at(k) == PlotLogic::Relation::Equal
            && !m_chainConstant.value(k) && !nearEquationArea(k, defined) && states.at(k) == State::On) {
            states[k] = State::Above;
        }
    }
    membership = membershipFor(states, unknown);
    return Status::Found;
}

ImplicitPlotSampler::Status ImplicitPlotSampler::edgeCrossing(const Vertex& edge, Crossing& crossing)
{
    const auto memo = m_crossings.constFind(edge);
    if (memo != m_crossings.constEnd()) {
        crossing = *memo;
        return crossing.found ? Status::Found : crossing.placed ? Status::Jump : Status::None;
    }
    const bool vertical = edge.kind == Vertex::VerticalEdge;
    const qint64 i = edge.i + (vertical ? 0 : 1);
    const qint64 j = edge.j + (vertical ? 1 : 0);
    const Point a = at(edge.i, edge.j);
    const Point b = at(i, j);
    const double fa = known(edge.i, edge.j);
    const double fb = known(i, j);
    const Vertex aSample{edge.i, edge.j, Vertex::LatticePoint};
    const Vertex bSample{i, j, Vertex::LatticePoint};
    if (m_region == Region::Zero && ((fa == 0 && std::isnan(fb)) || (fb == 0 && std::isnan(fa)))) {
        // The curve passes through a sample at the edge of the domain.
        crossing = fa == 0 ? Crossing{true, true, aSample, toQPointF(a)} : Crossing{true, true, bSample, toQPointF(b)};
        m_crossings.insert(edge, crossing);
        return Status::Found;
    }
    Point point{};
    Point outside{undefined, undefined};
    DomainEdge domain = DomainEdge::None;
    std::optional<Membership> decided;
    const double widthPx = vertical ? m_view.yPixels(m_yStep) : m_view.xPixels(m_xStep);
    // Both ends are samples of the grid.
    const Status status = std::isnan(fa)
        ? findDomainCrossing(b, fb, a, widthPx, point, outside, domain, decided, true, true)
        : std::isnan(fb) ? findDomainCrossing(a, fa, b, widthPx, point, outside, domain, decided, true, true)
                         : findCrossing(a, fa, b, fb, widthPx, point, outside, decided, true, true);
    if (status == Status::NeedValue)
        return status;
    // Toward a sample where F is zero, F can change sign before it, as where
    // the curve crosses itself next to the sample. Where it changes sign at
    // the sample, the curve passes through it, and neighboring cells share it.
    // An edge of the domain at a sample passes through it too.
    const Vertex vertex = ((fa == 0 || domain != DomainEdge::None) && point == a) ? aSample
        : ((fb == 0 || domain != DomainEdge::None) && point == b)                 ? bSample
                                                                                  : edge;
    const Membership membership = decided ? *decided : strictAt(outside) ? Membership::Excluded : Membership::Included;
    crossing = {status == Status::Found, status != Status::None, vertex, toQPointF(point), membership,
                domain != DomainEdge::None};
    m_crossings.insert(edge, crossing);
    return status;
}

ImplicitPlotSampler::Status ImplicitPlotSampler::edgeSplit(const Vertex& edge, Point& split)
{
    // Two sign changes on one edge only matter where cells are bigger than
    // asked for.
    if (m_level >= m_lastLevel)
        return Status::None;
    const bool vertical = edge.kind == Vertex::VerticalEdge;
    const qint64 i = edge.i + (vertical ? 0 : 1);
    const qint64 j = edge.j + (vertical ? 1 : 0);
    const double fa = known(edge.i, edge.j);
    const double fb = known(i, j);
    const Point a = at(edge.i, edge.j);
    const Point b = at(i, j);
    if (!std::isfinite(fa) || !std::isfinite(fb) || inside(a, fa) != inside(b, fb))
        return Status::None;
    const auto memo = m_splits.constFind(edge);
    if (memo != m_splits.constEnd()) {
        split = *memo;
        return std::isnan(split.x) ? Status::None : Status::Found;
    }
    const auto finish = [&](std::optional<Point> point) {
        split = point.value_or(Point{undefined, undefined});
        m_splits.insert(edge, split);
        return point ? Status::Found : Status::None;
    };
    const auto opposite = [&](const Point& point, double f) {
        return std::isfinite(f) && inside(point, f) != inside(a, fa);
    };

    // Without a check, the curve still shows, so the pass stays complete.
    const Point middle{a.x + (b.x - a.x) / 2, a.y + (b.y - a.y) / 2};
    if (budgetSpent() && !m_values.contains(middle))
        return finish(std::nullopt);
    const std::optional<double> fm = value(middle);
    if (!fm)
        return Status::NeedValue;
    if (opposite(middle, *fm))
        return finish(middle);
    // Both sign changes can lie in one half. A parabola through the three
    // samples tells where F comes closest to zero.
    const double sign = inside(a, fa) ? -1 : 1;
    const double ga = sign * fa;
    const double gm = sign * *fm;
    const double gb = sign * fb;
    // A zero in the middle counts as positive, but can still have a sign
    // change next to it.
    if (!std::isfinite(gm))
        return finish(std::nullopt);
    const double c = 2 * ga - 4 * gm + 2 * gb;
    const double slope = -3 * ga + 4 * gm - gb;
    const double t = c > 0 ? -slope / (2 * c) : -1;
    if (!(t > 0 && t < 1) || ga + slope * t + c * t * t > touchCandidateFraction * qMin(qMin(ga, gm), gb))
        return finish(std::nullopt);
    const Point lowest{a.x + t * (b.x - a.x), a.y + t * (b.y - a.y)};
    if (budgetSpent() && !m_values.contains(lowest))
        return finish(std::nullopt);
    const std::optional<double> fl = value(lowest);
    if (!fl)
        return Status::NeedValue;
    return finish(opposite(lowest, *fl) ? std::optional<Point>(lowest) : std::nullopt);
}

ImplicitPlotSampler::Status ImplicitPlotSampler::halfEdgeCrossing(const Vertex& edge, int half, const Point& split,
                                                                  Crossing& crossing)
{
    const bool vertical = edge.kind == Vertex::VerticalEdge;
    const Vertex key = vertical ? Vertex{edge.i, 2 * edge.j + half, Vertex::VerticalHalf}
                                : Vertex{2 * edge.i + half, edge.j, Vertex::HorizontalHalf};
    const auto memo = m_crossings.constFind(key);
    if (memo != m_crossings.constEnd()) {
        crossing = *memo;
        return crossing.found ? Status::Found : crossing.placed ? Status::Jump : Status::None;
    }
    const Point a = at(edge.i, edge.j);
    const Point b = vertical ? at(edge.i, edge.j + 1) : at(edge.i + 1, edge.j);
    const Point lo = half == 0 ? a : split;
    const Point hi = half == 0 ? split : b;
    const double share = vertical ? (hi.y - lo.y) / m_yStep : (hi.x - lo.x) / m_xStep;
    const double widthPx = share * (vertical ? m_view.yPixels(m_yStep) : m_view.xPixels(m_xStep));
    Point point{};
    Point outside{undefined, undefined};
    std::optional<Membership> decided;
    const Status status = findCrossing(lo, m_values.value(lo, undefined), hi, m_values.value(hi, undefined),
                                       widthPx, point, outside, decided, half == 0, half == 1);
    if (status == Status::NeedValue)
        return status;
    // A sign change at a sample where F is zero joins the cells around it,
    // as in edgeCrossing.
    const qint64 i = edge.i + (vertical ? 0 : 1);
    const qint64 j = edge.j + (vertical ? 1 : 0);
    const Vertex vertex = (half == 0 && point == a && known(edge.i, edge.j) == 0)
        ? Vertex{edge.i, edge.j, Vertex::LatticePoint}
        : (half == 1 && point == b && known(i, j) == 0) ? Vertex{i, j, Vertex::LatticePoint} : key;
    const Membership membership = decided ? *decided : strictAt(outside) ? Membership::Excluded : Membership::Included;
    crossing = {status == Status::Found, status != Status::None, vertex, toQPointF(point), membership};
    m_crossings.insert(key, crossing);
    return status;
}

bool ImplicitPlotSampler::hasSplitEdge(const Cell& cell) const
{
    for (const Vertex& edge : {Vertex{cell.i, cell.j, Vertex::HorizontalEdge},
                               Vertex{cell.i, cell.j + 1, Vertex::HorizontalEdge},
                               Vertex{cell.i, cell.j, Vertex::VerticalEdge},
                               Vertex{cell.i + 1, cell.j, Vertex::VerticalEdge}}) {
        const auto split = m_splits.constFind(edge);
        if (split != m_splits.constEnd() && !std::isnan(split->x))
            return true;
    }
    return false;
}

bool ImplicitPlotSampler::traceCell(const Cell& cell)
{
    const qint64 i = cell.i;
    const qint64 j = cell.j;
    const double f00 = known(i, j);
    const double f10 = known(i + 1, j);
    const double f01 = known(i, j + 1);
    const double f11 = known(i + 1, j + 1);
    // The edges in order around the cell, from the bottom left corner:
    // bottom, right, top and left. Bottom and right run the way their keys
    // do, from the lower index to the higher one. Top and left run back.
    const Vertex edges[4] = {{i, j, Vertex::HorizontalEdge}, {i + 1, j, Vertex::VerticalEdge},
                             {i, j + 1, Vertex::HorizontalEdge}, {i, j, Vertex::VerticalEdge}};
    const double starts[4] = {f00, f10, f11, f01};
    const Point corners[4] = {at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)};
    const Status composite = traceComparisonCell(cell, corners);
    if (composite != Status::None)
        return composite == Status::Found;
    Point splits[4];
    bool split[4] = {};
    for (int e = 0; e < 4; ++e) {
        const Status status = edgeSplit(edges[e], splits[e]);
        if (status == Status::NeedValue)
            return false;
        split[e] = status == Status::Found;
    }

    // The samples around the cell, with the crossings between them in the
    // same order. Crossing k lies just after sample after[k].
    double samples[8];
    Point points[8];
    int sampleCount = 0;
    Crossing crossings[8];
    bool found[8] = {};
    int after[8];
    int count = 0;
    const auto add = [&](Status status, const Crossing& crossing) {
        found[count] = status == Status::Found;
        crossings[count] = crossing;
        after[count] = sampleCount - 1;
        ++count;
    };
    for (int e = 0; e < 4; ++e) {
        points[sampleCount] = corners[e];
        samples[sampleCount++] = starts[e];
        if (split[e]) {
            for (int k = 0; k < 2; ++k) {
                Crossing crossing;
                const Status status = halfEdgeCrossing(edges[e], e < 2 ? k : 1 - k, splits[e], crossing);
                if (status == Status::NeedValue)
                    return false;
                add(status, crossing);
                if (k == 0) {
                    points[sampleCount] = splits[e];
                    samples[sampleCount++] = m_values.value(splits[e], undefined);
                }
            }
        } else if (changes(corners[e], starts[e], corners[(e + 1) % 4], starts[(e + 1) % 4])) {
            Crossing crossing;
            const Status status = edgeCrossing(edges[e], crossing);
            if (status == Status::NeedValue)
                return false;
            add(status, crossing);
        }
    }
    const bool defined = !std::isnan(f00) && !std::isnan(f10) && !std::isnan(f01) && !std::isnan(f11);
    if (count == 0) {
        // A cell of a region without its boundary.
        if (m_region != Region::Zero && defined && holds(corners[0], f00) && holds(corners[1], f10)
            && holds(corners[2], f11) && holds(corners[3], f01)) {
            addArea(m_level, cell);
        }
        return true;
    }
    // A line with a strict end is dashed, so that a strict comparison wins
    // where it meets an inclusive one, and one with an end that the samples
    // cannot tell about is left out.
    const auto join = [&](int a, int b) {
        if (found[a] && found[b]) {
            const Membership first = crossings[a].membership;
            const Membership second = crossings[b].membership;
            const Membership membership = first == Membership::Unknown || second == Membership::Unknown
                ? Membership::Unknown
                : first == Membership::Excluded || second == Membership::Excluded ? Membership::Excluded
                                                                                  : Membership::Included;
            addSegment(crossings[a].vertex, crossings[a].point, crossings[b].vertex, crossings[b].point,
                       membership);
        }
    };

    // Next to a point without a value, the samples that exist say less about
    // where the curve runs.
    if (!defined) {
        // Join the crossings only where a line clearly passes through: two
        // crossings, or two on the edge of the domain and two others.
        const auto joinPair = [&](auto&& matches) {
            int joined[2] = {-1, -1};
            int pairCount = 0;
            for (int k = 0; k < count; ++k) {
                if (found[k] && matches(k) && pairCount++ < 2)
                    joined[pairCount - 1] = k;
            }
            if (pairCount == 2)
                join(joined[0], joined[1]);
            return pairCount;
        };
        if (joinPair([](int) { return true; }) > 2) {
            joinPair([&](int k) { return crossings[k].domain; });
            joinPair([&](int k) { return !crossings[k].domain; });
        }
        if (m_region == Region::Zero)
            return true;
        // A region fills up to the edge of the domain as up to any other
        // boundary, where each line cuts off a part of the cell next to it.
        int partner[8];
        std::fill(partner, partner + 8, -1);
        if (count == 2) {
            partner[0] = 1;
            partner[1] = 0;
        } else if (count == 4) {
            int domains[4];
            int others[4];
            int domainCount = 0;
            int otherCount = 0;
            for (int k = 0; k < count; ++k) {
                if (crossings[k].domain)
                    domains[domainCount++] = k;
                else
                    others[otherCount++] = k;
            }
            const bool adjacent
                = domainCount == 2 && (domains[1] == domains[0] + 1 || (domains[0] == 0 && domains[1] == 3));
            if (!adjacent)
                return true;
            partner[domains[0]] = domains[1];
            partner[domains[1]] = domains[0];
            partner[others[0]] = others[1];
            partner[others[1]] = others[0];
        } else {
            return true;
        }
        fillCell(crossings, count, samples, points, sampleCount, after, partner, false, Point{});
        return true;
    }
    // Each crossing joins the crossing at the other end of its line through
    // the cell, or all of them meet at the saddle, where the curve crosses
    // itself.
    int partner[8];
    std::fill(partner, partner + 8, -1);
    bool star = false;
    Point middle{};
    // A pole or a jump through the cell parts it, and the curve does not
    // cross it. Two crossings of the curve next to each other around the
    // cell then join each other, and the two of the jump join too. F at the
    // saddle says nothing there: it can lie on either side of the jump.
    const auto pairAcrossJump = [&]() {
        if (count != 4)
            return false;
        int foundCount = 0;
        for (int k = 0; k < count; ++k) {
            if (!crossings[k].placed)
                return false;
            foundCount += found[k];
        }
        if (foundCount != 2)
            return false;
        for (int k = 0; k < count; ++k) {
            const int next = (k + 1) % count;
            if (found[k] && found[next]) {
                partner[k] = next;
                partner[next] = k;
                partner[(k + 2) % count] = (k + 3) % count;
                partner[(k + 3) % count] = (k + 2) % count;
                return true;
            }
        }
        return false;
    };
    if (count == 2) {
        partner[0] = 1;
        partner[1] = 0;
    } else if (!pairAcrossJump()
               && !pairCrossings(cell, crossings, found, count, samples, points, sampleCount, after, partner, star,
                                 middle)) {
        return false;
    }
    if (star) {
        const Vertex vertex{i, j, Vertex::CellCenter};
        for (int k = 0; k < count; ++k) {
            if (found[k])
                addSegment(crossings[k].vertex, crossings[k].point, vertex, toQPointF(middle),
                           crossings[k].membership);
        }
    } else {
        for (int k = 0; k < count; ++k) {
            if (k < partner[k])
                join(k, partner[k]);
        }
    }
    // The check of an equation compares the side of the curve.
    if (m_region != Region::Zero || m_checkUneven)
        fillCell(crossings, count, samples, points, sampleCount, after, partner, star, middle);
    return true;
}

bool ImplicitPlotSampler::pairCrossings(const Cell& cell, const Crossing crossings[], const bool found[], int count,
                                        const double samples[], const Point points[], int sampleCount, const int after[], int partner[],
                                        bool& star, Point& middle)
{
    const qint64 i = cell.i;
    const qint64 j = cell.j;
    const double f00 = known(i, j);
    const double f10 = known(i + 1, j);
    const double f01 = known(i, j + 1);
    const double f11 = known(i + 1, j + 1);

    // Around the cell, the parts between crossings alternate in sign. F at
    // the saddle in the middle tells which parts of one sign it joins.
    // Where the curve crosses itself, each branch crosses the edges twice,
    // so with four crossings the saddle lies where the lines between
    // opposite crossings meet. Otherwise use the saddle of the surface
    // through the corners.
    double u = 0.5;
    double v = 0.5;
    double saddle = (f00 + f10 + f01 + f11) / 4;
    const double curvature = f00 - f10 - f01 + f11;
    if (std::isfinite(curvature) && curvature != 0) {
        u = (f00 - f01) / curvature;
        v = (f00 - f10) / curvature;
        const double estimate = (f00 * f11 - f10 * f01) / curvature;
        if (std::isfinite(estimate))
            saddle = estimate;
    }
    double crossingFraction = saddleCrossingFraction;
    if (count == 4 && found[0] && found[1] && found[2] && found[3]) {
        const auto local = [&](const QPointF& point) {
            return QPointF((point.x() - xAt(i)) / m_xStep, (point.y() - yAt(j)) / m_yStep);
        };
        const QPointF c0 = local(crossings[0].point);
        const QPointF c1 = local(crossings[1].point);
        const QPointF first = local(crossings[2].point) - c0;
        const QPointF second = local(crossings[3].point) - c1;
        const double determinant = first.x() * second.y() - first.y() * second.x();
        if (determinant != 0) {
            const QPointF offset = c1 - c0;
            const double t = (offset.x() * second.y() - offset.y() * second.x()) / determinant;
            u = c0.x() + t * first.x();
            v = c0.y() + t * first.y();
            // Lines that meet outside the cell cross there, not here.
            crossingFraction = u >= 0 && u <= 1 && v >= 0 && v <= 1 ? chordCrossingFraction : 0;
        }
    }
    u = std::isfinite(u) ? qBound(0.0625, u, 0.9375) : 0.5;
    v = std::isfinite(v) ? qBound(0.0625, v, 0.9375) : 0.5;
    middle = {xAt(i) + u * m_xStep, yAt(j) + v * m_yStep};
    if (!budgetSpent() || m_values.contains(middle)) {
        const std::optional<double> fs = value(middle);
        if (!fs)
            return false;
        if (std::isfinite(*fs))
            saddle = *fs;
    }
    const double farthest = qMax(qMax(qAbs(f00), qAbs(f10)), qMax(qAbs(f01), qAbs(f11)));
    // Next to a value too large for a double, F at the saddle cannot be
    // compared with the corners. Only an exact zero there is a crossing.
    if (std::isinf(farthest))
        crossingFraction = 0;
    // The curve crosses itself at the saddle.
    star = qAbs(saddle) <= crossingFraction * farthest;
    if (star)
        return true;
    // The curve cuts off each part with the other sign from the middle.
    for (int k = 0; k < count; ++k) {
        const int s = (after[k] + 1) % sampleCount;
        if (inside(points[s], samples[s]) != inside(middle, saddle)) {
            partner[k] = (k + 1) % count;
            partner[(k + 1) % count] = k;
        }
    }
    return true;
}

void ImplicitPlotSampler::fillCell(const Crossing crossings[], int count, const double samples[],
                                   const Point points[], int sampleCount, const int after[], const int partner[],
                                   bool star, const Point& middle)
{
    // Without the place of every sign change, leave the cell empty rather
    // than fill the wrong part. Poles and jumps have a place, without a line.
    for (int k = 0; k < count; ++k) {
        if (!crossings[k].placed)
            return;
    }
    // The samples from just after crossing k up to crossing k + 1 are all
    // part of the region, or none of them is.
    const auto firstOf = [&](int k) { return (after[k] + 1) % sampleCount; };
    const auto endOf = [&](int k) { return (after[(k + 1) % count] + 1) % sampleCount; };
    const auto partInside = [&](int k) { return inside(points[firstOf(k)], samples[firstOf(k)]); };
    // Walk around each part of the region: along the edges of the cell
    // where it holds, and across the cell along the curve.
    bool visited[8] = {};
    for (int start = 0; start < count; ++start) {
        if (visited[start] || !partInside(start))
            continue;
        QPolygonF polygon;
        int k = start;
        do {
            visited[k] = true;
            polygon.append(crossings[k].point);
            for (int s = firstOf(k); s != endOf(k); s = (s + 1) % sampleCount)
                polygon.append(toQPointF(points[s]));
            const int next = (k + 1) % count;
            polygon.append(crossings[next].point);
            if (star) {
                polygon.append(toQPointF(middle));
                break;
            }
            k = partner[next];
        } while (k >= 0 && k != start && !visited[k]);
        m_polygons.append(polygon);
    }
}


void ImplicitPlotSampler::collectTouchCandidates()
{
    for (const Segment& segment : std::as_const(m_segments)) {
        for (const Vertex& end : {segment.a, segment.b}) {
            if (end.kind == Vertex::LatticePoint)
                m_segmentSamples.insert({end.i, end.j});
        }
    }
    // A zero of F without a sign change is a minimum of |F|. Any corner of a
    // cell without a sign change can lie next to one. A zero counts as
    // positive, so a sample where F is zero with negative values all around
    // looks like a sign change, but its crossings all meet at the sample.
    // Samples where F is zero are checked in every cell.
    QSet<Cell> seen;
    for (const Cell& cell : std::as_const(m_cells)) {
        if (m_comparisonCells.contains(cell) || isUnresolved(cell))
            continue;
        const Cell corners[4] = {{cell.i, cell.j}, {cell.i + 1, cell.j}, {cell.i, cell.j + 1},
                                 {cell.i + 1, cell.j + 1}};
        int negatives = 0;
        bool defined = true;
        for (const Cell& corner : corners) {
            const double f = known(corner.i, corner.j);
            defined = defined && !std::isnan(f);
            negatives += inside(at(corner.i, corner.j), f);
        }
        if (!defined)
            continue;
        // Hidden sign changes on an edge already give the curve there.
        const bool crossed = (negatives > 0 && negatives < 4) || hasSplitEdge(cell);
        for (const Cell& corner : corners) {
            if (seen.contains(corner) || (crossed && known(corner.i, corner.j) != 0))
                continue;
            seen.insert(corner);
            // Next to a cell that the samples do not describe, a low sample
            // says nothing either.
            if (m_unresolved && (isUnresolved(corner) || isUnresolved({corner.i - 1, corner.j})
                                 || isUnresolved({corner.i, corner.j - 1}) || isUnresolved({corner.i - 1, corner.j - 1}))) {
                continue;
            }
            // An area where F is zero already shows its zeros. Next to the
            // area of an inequality, a zero still shows.
            if (known(corner.i, corner.j) != 0 || !onArea(corner.i, corner.j))
                m_candidates.append(corner);
        }
    }
}

ImplicitPlotSampler::Status ImplicitPlotSampler::minimize(const Point& origin, const Point& direction,
                                                          double sign, double ref, double below,
                                                          double at, double above, double& bestOffset,
                                                          double& best)
{
    // Parabolas through three samples around the minimum, from one step
    // below the origin to one step above it. Where they stop short of zero,
    // a corner of |F|, as of max(F1, F2) or abs(F), can still reach it along
    // its straight sides, which parabolas approach only slowly.
    double a = -1;
    double b = 0;
    double c = 1;
    double fa = below;
    double fb = at;
    double fc = above;
    bestOffset = 0;
    best = at;
    for (int step = 0; step < 2 * maxMinimizeSteps && best > touchFraction * ref; ++step) {
        const double width = c - a;
        double u = b;
        if (step >= maxMinimizeSteps) {
            u = cornerZero(a, fa, b, fb, c, fc, cornerFraction);
            if (!(u > a && u < c) || qAbs(u - b) < minimizeStepFraction * width)
                break;
        } else {
            const double p = (b - a) * (fb - fc);
            const double q = (b - c) * (fb - fa);
            const double denominator = 2 * (p - q);
            if (denominator != 0)
                u = b - ((b - a) * p - (b - c) * q) / denominator;
            // Fall back to halving the wider side where the parabola gives
            // no new point inside the bracket.
            if (!(u > a && u < c) || qAbs(u - b) < minimizeStepFraction * width)
                u = b - a > c - b ? b - (b - a) / 2 : b + (c - b) / 2;
        }
        const Point point{origin.x + u * direction.x, origin.y + u * direction.y};
        if (point == origin || !affordable(point))
            break;
        const std::optional<double> f = value(point);
        if (!f)
            return Status::NeedValue;
        if (std::isnan(*f))
            break;
        const double g = sign * *f;
        if (g < best) {
            best = g;
            bestOffset = u;
        }
        // F changes sign between the samples, so a small loop of the curve
        // lies there.
        if (g <= 0)
            break;
        if (g < fb) {
            if (u < b) {
                c = b;
                fc = fb;
            } else {
                a = b;
                fa = fb;
            }
            b = u;
            fb = g;
        } else if (u < b) {
            a = u;
            fa = g;
        } else {
            c = u;
            fc = g;
        }
    }
    return Status::Found;
}

bool ImplicitPlotSampler::followTouch(const Cell& candidate)
{
    const qint64 i = candidate.i;
    const qint64 j = candidate.j;
    const Point origin = at(i, j);
    const double f0 = known(i, j);
    // A value too large for a double gives no minimum to follow.
    if (!std::isfinite(f0))
        return true;
    if (f0 != 0 && (m_comparisonCells.contains({i, j}) || m_comparisonCells.contains({i - 1, j})
                    || m_comparisonCells.contains({i, j - 1}) || m_comparisonCells.contains({i - 1, j - 1}))) {
        // A minimum of the combined expression next to traced comparisons
        // can be the gap between two crossings, or one of the crossings
        // themselves. The individual contours already describe it.
        return true;
    }
    const double sign = f0 < 0 ? -1 : 1;
    const Point neighbors[4] = {at(i - 1, j), at(i + 1, j), at(i, j - 1), at(i, j + 1)};
    // Rule out most samples with the neighbors already known: next to a sign
    // change or a point without a value, or lower on both axes.
    double g[4];
    bool missing = false;
    for (int k = 0; k < 4; ++k) {
        const auto found = m_values.constFind(neighbors[k]);
        missing = missing || found == m_values.constEnd();
        g[k] = found == m_values.constEnd() ? std::numeric_limits<double>::infinity() : sign * *found;
        if (f0 != 0 && (negative(g[k]) || std::isnan(g[k])))
            return true;
    }
    const double g0 = sign * f0;
    if (f0 != 0 && (g0 > g[0] || g0 > g[1]) && (g0 > g[2] || g0 > g[3]))
        return true;
    if (missing) {
        if (budgetSpent()) {
            m_incomplete = true;
            return true;
        }
        for (const Point& neighbor : neighbors) {
            if (!value(neighbor))
                return false;
        }
        return followTouch(candidate);
    }
    const auto accept = [this, &candidate](const Point& point, bool strict) {
        if (m_checkUneven && m_region != Region::Zero) {
            const Status status = checkTouch(candidate, point, strict);
            if (status != Status::Found)
                return status != Status::NeedValue;
        }
        m_touches.insert(candidate, {toQPointF(point), strict});
        m_touchOrder.append(candidate);
        return true;
    };
    // A sample on the curve. Where the neighbors have both signs, the curve
    // passes through it and the cells around it draw that. Otherwise F has a
    // minimum or a maximum of zero there, as x^2 + y^2 or -(x^2 + y^2) has.
    if (f0 == 0) {
        // Lines between crossings already pass through it, as along a line
        // left out of the region of -(y - x)^2 < 0.
        if (m_segmentSamples.contains(candidate))
            return true;
        const bool anyNegative = std::any_of(g, g + 4, [](double v) { return v < 0; });
        const bool anyPositive = std::any_of(g, g + 4, [](double v) { return v > 0; });
        if (anyNegative && anyPositive)
            return true;
        const bool strict = strictTouch(origin, neighbors);
        return !showsTouch(!anyNegative, strict) || accept(origin, strict);
    }
    // Next to values too large for a double, nothing says how close to zero
    // the sample is.
    if (!std::all_of(g, g + 4, [](double v) { return std::isfinite(v); }))
        return true;

    // Along an axis where the sample is lower than both its neighbors, |F|
    // has a minimum between them. A parabola through the three samples
    // tells how much lower.
    const double xCurvature = g[0] + g[1] - 2 * g0;
    const double yCurvature = g[2] + g[3] - 2 * g0;
    const bool xMinimum = g0 <= g[0] && g0 <= g[1] && xCurvature > 0;
    const bool yMinimum = g0 <= g[2] && g0 <= g[3] && yCurvature > 0;
    if (!xMinimum && !yMinimum)
        return true;
    double predicted = g0;
    double rise = std::numeric_limits<double>::infinity();
    if (xMinimum) {
        predicted -= (g[0] - g[1]) * (g[0] - g[1]) / (8 * xCurvature);
        rise = qMin(rise, qMin(g[0], g[1]));
    }
    if (yMinimum) {
        predicted -= (g[2] - g[3]) * (g[2] - g[3]) / (8 * yCurvature);
        rise = qMin(rise, qMin(g[2], g[3]));
    }
    if (predicted > touchCandidateFraction * rise) {
        // A corner of |F| can still reach zero between the samples, as
        // max(x - 1, 1 - x) does at x = 1. A jump fits the same samples, so
        // F must fall toward the zero of the corner too.
        const double xCorner = xMinimum ? cornerZero(-1, g[0], 0, g0, 1, g[1], cornerFraction) : undefined;
        const double yCorner = yMinimum ? cornerZero(-1, g[2], 0, g0, 1, g[3], cornerFraction) : undefined;
        if (!std::isfinite(xCorner) && !std::isfinite(yCorner))
            return true;
        const Point zero = std::isfinite(xCorner) ? Point{origin.x + xCorner * m_xStep, origin.y}
                                                  : Point{origin.x, origin.y + yCorner * m_yStep};
        if (zero == origin || !affordable(zero))
            return true;
        const std::optional<double> fz = value(zero);
        if (!fz)
            return false;
        if (!(sign * *fz < cornerFraction * g0))
            return true;
    }

    // Look across the valley first, along the axis where F bends most.
    const bool alongX = xMinimum && (!yMinimum || xCurvature >= yCurvature);
    const double below = alongX ? g[0] : g[2];
    const double above = alongX ? g[1] : g[3];
    const double ref = qMax(below, above);
    const Point first = alongX ? Point{m_xStep, 0} : Point{0, m_yStep};
    const Point second = alongX ? Point{0, m_yStep} : Point{m_xStep, 0};
    const Point directions[2] = {first, second};
    // Accepts a minimum that reaches zero, also where F changes sign around
    // a small loop of the curve.
    const auto acceptZero = [&](const Point& point, double lowest, double firstBend, double secondBend) {
        if (lowest < 0)
            return accept(point, strictAt(point));
        const bool strict = strictTouch(point, neighbors);
        if (lowest == 0)
            return !showsTouch(sign > 0, strict) || accept(point, strict);
        const double bends[2] = {firstBend, secondBend};
        bool above = false;
        if (staysAboveZero(point, sign, lowest, directions, bends, above) == Status::NeedValue)
            return false;
        return above || !showsTouch(sign > 0, strict) || accept(point, strict);
    };
    double offset = 0;
    double best = g0;
    if (minimize(origin, first, sign, ref, below, g0, above, offset, best) == Status::NeedValue)
        return false;
    const Point nearest{origin.x + offset * first.x, origin.y + offset * first.y};
    if (best <= touchFraction * ref)
        return acceptZero(nearest, best, alongX ? xCurvature : yCurvature, alongX ? yCurvature : xCurvature);

    // An isolated zero may lie off the line through the samples. Look along
    // the other axis from the lowest point found.
    if (budgetSpent()) {
        m_incomplete = true;
        return true;
    }
    const std::optional<double> fBelow = value({nearest.x - second.x, nearest.y - second.y});
    if (!fBelow)
        return false;
    const std::optional<double> fAbove = value({nearest.x + second.x, nearest.y + second.y});
    if (!fAbove)
        return false;
    const double gBelow = sign * *fBelow;
    const double gAbove = sign * *fAbove;
    if (!(gBelow > 0) || !(gAbove > 0) || best > gBelow || best > gAbove)
        return true;
    double secondOffset = 0;
    double secondBest = best;
    if (minimize(nearest, second, sign, ref, gBelow, best, gAbove, secondOffset, secondBest)
        == Status::NeedValue) {
        return false;
    }
    if (secondBest <= touchFraction * ref) {
        return acceptZero({nearest.x + secondOffset * second.x, nearest.y + secondOffset * second.y}, secondBest,
                          alongX ? xCurvature : yCurvature, gBelow + gAbove - 2 * best);
    }
    return true;
}

ImplicitPlotSampler::Status ImplicitPlotSampler::staysAboveZero(const Point& point, double sign, double best,
                                                                const Point directions[2], const double bends[2],
                                                                bool& above)
{
    // A minimum close to zero only compared to the samples around it can
    // still be a minimum above zero, as for x^2 + y^2 + 1e-30 = 0. Closer to
    // a true zero, F keeps falling, and a parabola through F at both sides,
    // where F would rise by the minimum again, reaches zero. Above zero, the
    // parabola stays close to the minimum along every axis.
    above = false;
    bool checked = false;
    for (int k = 0; k < 2; ++k) {
        if (!(bends[k] > 0))
            continue;
        const double reach = std::sqrt(2 * best / bends[k]);
        const Point lo{point.x - reach * directions[k].x, point.y - reach * directions[k].y};
        const Point hi{point.x + reach * directions[k].x, point.y + reach * directions[k].y};
        // Closer than the coordinates can tell apart, the minimum counts as
        // zero.
        if (lo == point || hi == point)
            return Status::Found;
        if (!affordable(lo) || !affordable(hi)) {
            above = true;
            return Status::Found;
        }
        const std::optional<double> fLo = value(lo);
        if (!fLo)
            return Status::NeedValue;
        const std::optional<double> fHi = value(hi);
        if (!fHi)
            return Status::NeedValue;
        const double gLo = sign * *fLo;
        const double gHi = sign * *fHi;
        if (gLo <= 0 || gHi <= 0)
            return Status::Found;
        // A corner keeps falling to its zero, while a minimum above zero
        // rises the same on both sides.
        if (std::isfinite(cornerZero(-1, gLo, 0, best, 1, gHi, exactCornerFraction)))
            return Status::Found;
        const double bend = gLo + gHi - 2 * best;
        if (!std::isfinite(bend) || bend < 0)
            continue;
        // Where F does not change at all, as far below the range of a
        // double, it stays at the minimum.
        checked = true;
        if (bend == 0 ? gLo != gHi : best - (gHi - gLo) * (gHi - gLo) / (8 * bend) <= best / 2)
            return Status::Found;
    }
    above = checked;
    return Status::Found;
}

void ImplicitPlotSampler::linkTouches()
{
    for (const Cell& cell : std::as_const(m_touchOrder)) {
        const Touch touch = m_touches.value(cell);
        const Vertex vertex{cell.i, cell.j, Vertex::Touch};
        const auto has = [this](qint64 i, qint64 j) { return m_touches.contains({i, j}); };
        bool linked = has(cell.i - 1, cell.j) || has(cell.i, cell.j - 1)
            || (has(cell.i - 1, cell.j - 1) && !has(cell.i - 1, cell.j) && !has(cell.i, cell.j - 1))
            || (has(cell.i - 1, cell.j + 1) && !has(cell.i - 1, cell.j) && !has(cell.i, cell.j + 1));
        const auto link = [&](qint64 i, qint64 j) {
            const Touch other = m_touches.value({i, j});
            addSegment(vertex, touch.point, {i, j, Vertex::Touch}, other.point,
                       touch.strict || other.strict ? Membership::Excluded : Membership::Included);
            linked = true;
        };
        if (has(cell.i + 1, cell.j))
            link(cell.i + 1, cell.j);
        if (has(cell.i, cell.j + 1))
            link(cell.i, cell.j + 1);
        // Diagonal neighbors only where no shared neighbor joins them.
        if (has(cell.i + 1, cell.j + 1) && !has(cell.i + 1, cell.j) && !has(cell.i, cell.j + 1))
            link(cell.i + 1, cell.j + 1);
        if (has(cell.i + 1, cell.j - 1) && !has(cell.i + 1, cell.j) && !has(cell.i, cell.j - 1))
            link(cell.i + 1, cell.j - 1);
        if (!linked) {
            QVector<QPointF>& curve = touch.strict ? m_dashedCurve : m_curve;
            curve.append(touch.point);
            curve.append(QPointF(undefined, undefined));
        }
    }
}

void ImplicitPlotSampler::addSegment(const Vertex& a, const QPointF& pa, const Vertex& b, const QPointF& pb,
                                     Membership membership)
{
    // The edge of an area of an equation is part of the area. A region
    // changes only where its boundary lies, also along the edge of a cell
    // inside it.
    if (!(a == b) && (m_region != Region::Zero || !(onArea(a) && onArea(b))))
        m_segments.append({a, pa, b, pb, membership});
}

void ImplicitPlotSampler::assemble()
{
    // The cells on both sides of a line of samples where F is zero can both
    // give the line between two of them. One copy keeps the polylines whole,
    // so that dashes run on along them. A strict copy wins, and a copy that
    // knows whether the line is part of the region wins over one that does
    // not.
    QHash<std::pair<Vertex, Vertex>, qsizetype> copies;
    QVector<Segment> unique;
    unique.reserve(m_segments.size());
    for (const Segment& segment : std::as_const(m_segments)) {
        const bool swap = std::tie(segment.a.kind, segment.a.i, segment.a.j)
            > std::tie(segment.b.kind, segment.b.i, segment.b.j);
        const std::pair<Vertex, Vertex> key = swap ? std::make_pair(segment.b, segment.a)
                                                   : std::make_pair(segment.a, segment.b);
        const auto copy = copies.constFind(key);
        if (copy == copies.constEnd()) {
            copies.insert(key, unique.size());
            unique.append(segment);
        } else {
            Membership& kept = unique[*copy].membership;
            if (segment.membership == Membership::Excluded || kept == Membership::Unknown)
                kept = segment.membership;
        }
    }
    m_segments = std::move(unique);
    if (m_angularOrigin)
        resolveAngularOrigin();
    // Dashed and solid parts end where they meet. Parts that the samples
    // cannot tell about draw nothing.
    m_segments.removeIf([](const Segment& segment) { return segment.membership == Membership::Unknown; });
    const auto solid = std::stable_partition(m_segments.begin(), m_segments.end(), [](const Segment& segment) {
        return segment.membership == Membership::Included;
    });
    const QVector<Segment> dashed(solid, m_segments.end());
    m_segments.erase(solid, m_segments.end());
    assembleSegments(m_segments, m_curve);
    assembleSegments(dashed, m_dashedCurve);
    m_segments.clear();
    m_crossings.clear();
    m_splits.clear();
    m_comparisonCells.clear();
    m_comparisonEdges.clear();
    m_comparisonVertices.clear();
}

void ImplicitPlotSampler::resolveAngularOrigin()
{
    const Point origin{0, 0};
    if (!m_values.contains(origin))
        return;
    const QPointF point;
    const Membership atOrigin = membershipAt(origin);
    const auto position = [](const QPointF& at) { return Point{at.x(), at.y()}; };
    QHash<Point, Membership> continuations;
    for (const Segment& segment : std::as_const(m_segments)) {
        if (segment.pa == point)
            continuations.insert(position(segment.pb), Membership::Unknown);
        if (segment.pb == point)
            continuations.insert(position(segment.pa), Membership::Unknown);
    }
    if (!continuations.isEmpty()) {
        for (const Segment& segment : std::as_const(m_segments)) {
            if (segment.pa == point || segment.pb == point || segment.membership == Membership::Unknown)
                continue;
            for (const QPointF& end : {segment.pa, segment.pb}) {
                if (auto match = continuations.find(position(end)); match != continuations.end()) {
                    if (*match == Membership::Unknown || *match == segment.membership)
                        *match = segment.membership;
                    else
                        continuations.erase(match);
                }
            }
        }
        for (Segment& segment : m_segments) {
            const auto match = segment.pa == point ? continuations.constFind(position(segment.pb))
                : segment.pb == point ? continuations.constFind(position(segment.pa)) : continuations.constEnd();
            if (match != continuations.constEnd() && *match != Membership::Unknown)
                segment.membership = *match;
        }
    }
    // Use the nearest available lattice samples on each side. This also
    // finds an isolated origin in a region that fills its surroundings
    // and gives the contour sampler no sign change.
    bool differs = false;
    for (int j = -1; j <= 1 && !differs; ++j) {
        for (int i = -1; i <= 1 && !differs; ++i) {
            if (i == 0 && j == 0)
                continue;
            for (int level = m_level; level >= 0; --level) {
                const Point near{std::ldexp(i * m_xBaseStep, -level), std::ldexp(j * m_yBaseStep, -level)};
                if (m_values.contains(near)) {
                    differs = membershipAt(near) != atOrigin;
                    break;
                }
            }
        }
    }
    if (differs) {
        QVector<QPointF>& curve = atOrigin == Membership::Included ? m_curve : m_dashedCurve;
        curve.append(point);
        curve.append(QPointF(undefined, undefined));
    }
}

void ImplicitPlotSampler::assembleSegments(const QVector<Segment>& segments, QVector<QPointF>& curve)
{
    QHash<Vertex, QVector<qsizetype>> incident;
    incident.reserve(segments.size() * 2);
    for (qsizetype s = 0; s < segments.size(); ++s) {
        incident[segments.at(s).a].append(s);
        incident[segments.at(s).b].append(s);
    }
    QVector<bool> used(segments.size(), false);
    const auto walk = [&](Vertex current, qsizetype segment) {
        curve.append(segments.at(segment).a == current ? segments.at(segment).pa : segments.at(segment).pb);
        while (segment >= 0) {
            used[segment] = true;
            const Segment& next = segments.at(segment);
            const bool forward = next.a == current;
            current = forward ? next.b : next.a;
            const QPointF end = forward ? next.pb : next.pa;
            curve.append(end);
            segment = -1;
            if (m_angularOrigin && end.isNull())
                break;
            const QVector<qsizetype>& around = incident[current];
            if (around.size() == 2) {
                for (qsizetype other : around) {
                    if (!used.at(other))
                        segment = other;
                }
            }
        }
        curve.append(QPointF(undefined, undefined));
    };
    // Open polylines end where a vertex does not join exactly two segments.
    for (qsizetype s = 0; s < segments.size(); ++s) {
        const Segment& segment = segments.at(s);
        for (const auto& [vertex, point] : {std::pair{segment.a, segment.pa}, std::pair{segment.b, segment.pb}}) {
            if (!used.at(s) && (incident[vertex].size() != 2 || (m_angularOrigin && point.isNull())))
                walk(vertex, s);
        }
    }
    // The rest are closed loops.
    for (qsizetype s = 0; s < segments.size(); ++s) {
        if (!used.at(s))
            walk(segments.at(s).a, s);
    }
}

void ImplicitPlotSampler::collectAreas()
{
    // One rectangle for each run of area cells in a row of a level.
    for (int level = 0; level < m_areaCells.size(); ++level) {
        QVector<Cell> cells(m_areaCells.at(level).cbegin(), m_areaCells.at(level).cend());
        std::sort(cells.begin(), cells.end(), [](const Cell& a, const Cell& b) {
            return a.j != b.j ? a.j < b.j : a.i < b.i;
        });
        const double xStep = std::ldexp(m_xBaseStep, -level);
        const double yStep = std::ldexp(m_yBaseStep, -level);
        for (qsizetype first = 0; first < cells.size();) {
            qsizetype last = first;
            while (last + 1 < cells.size() && cells.at(last + 1).j == cells.at(first).j
                   && cells.at(last + 1).i == cells.at(last).i + 1) {
                ++last;
            }
            m_areas.append(QRectF(QPointF(double(cells.at(first).i) * xStep, double(cells.at(first).j) * yStep),
                                  QPointF(double(cells.at(last).i + 1) * xStep, double(cells.at(last).j + 1) * yStep)));
            first = last + 1;
        }
    }
    m_areaCells.clear();
}
