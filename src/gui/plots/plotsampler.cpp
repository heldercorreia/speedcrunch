// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotsampler.h"

#include "math/hmath.h"
#include "math/quantity.h"

#include <cmath>
#include <limits>
#include <utility>

namespace {

constexpr double infinity = std::numeric_limits<double>::infinity();
constexpr double undefined = std::numeric_limits<double>::quiet_NaN();

// All sizes are in pixels of the graph area. Points this far past the top
// or bottom edge can still touch the visible part of a stroke.
constexpr double viewMarginPx = 4;
// Keeps screen arithmetic finite for huge values and infinities.
constexpr double screenLimitPx = 1e9;
// Lines closer than this to the curve look the same as the curve.
constexpr double tolerancePx = 0.5;
// Narrower intervals do not get extra samples only because the curve bends.
// The grid already has more than one sample per pixel in most views.
constexpr double minCurveWidthPx = 0.5;
// Below the grid, intervals this narrow whose ends are this close, or out of
// view on the same side, show nothing that more samples could change.
constexpr double minSkipWidthPx = 0.5;
constexpr double flatChangePx = tolerancePx / 2;
// At a jump, the change stays the same down to this width. A continuous
// function looks straight long before that, even arctan(1000*x) in the
// widest view.
constexpr double minJumpWidthPx = 1.0 / (1 << 12);
// Domain edges are always found to this width. Past it, only an end that is
// still moving, or has not moved yet, gets closer.
constexpr double edgeWidthPx = 1.0 / 16;
// Poles and the edges of the domain cost about one sample for each halving,
// so they can be followed much closer.
constexpr double minEdgeWidthPx = 1.0 / (1 << 20);
// Past that width, each step toward an edge the curve still moves to covers
// all but this part of the rest.
constexpr double edgeApproachFraction = 1.0 / (1 << 16);
// Across a jump, an interval half as wide still changes this much as its
// parent. Continuous functions change less, even with a vertical tangent
// like cbrt(x), which keeps about 79 % per halving.
constexpr double minJumpChangeKept = 0.99;
constexpr int maxDepth = 48;
// Extra samples for one grid interval. A pole or a jump needs about two
// samples per halving.
constexpr int maxIntervalEvaluations = 128;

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

bool oppositeSigns(double a, double b)
{
    return (a < 0 && b > 0) || (a > 0 && b < 0);
}

}

double PlotSampler::gridStepFor(double span, int intervals, double minimumStep)
{
    const double target = span / intervals;
    const double step = target > 0 ? std::scalbn(1.0, std::ilogb(target)) : std::numeric_limits<double>::denorm_min();
    if (step >= minimumStep)
        return step;
    const double floor = std::scalbn(1.0, std::ilogb(minimumStep));
    return floor < minimumStep ? 2 * floor : floor;
}

double PlotSampler::coordinateSpacing(double minimum, double maximum)
{
    const double magnitude = qMax(qAbs(minimum), qAbs(maximum));
    return std::nextafter(magnitude, infinity) - magnitude;
}

double PlotSampler::valueOf(const Quantity& result)
{
    if (result.isCollection() || result.isSymbolic() || result.isNan() || !result.isDimensionless()
        || !result.isReal()) {
        return undefined;
    }
    const HNumber value = result.numericValue().real;
    if (value.isNan())
        return undefined;
    if (value.isZero())
        return 0;
    // Values past the double range lie far outside any view. Keep their sign
    // and size instead of leaving a gap.
    const int exponent = value.decimalExponent();
    if (exponent > std::numeric_limits<double>::max_exponent10)
        return value.isNegative() ? -infinity : infinity;
    if (exponent < std::numeric_limits<double>::min_exponent10 - 20)
        return value.isNegative() ? -0.0 : 0.0;
    const QString text = HMath::format(value, HNumber::Format::Scientific() + HNumber::Format::Precision(16));
    bool ok = false;
    const double converted = text.toDouble(&ok);
    if (ok || std::isinf(converted))
        return converted;
    if (exponent < 0)
        return value.isNegative() ? -0.0 : 0.0;
    return undefined;
}

void PlotSampler::start(const Viewport& view, double gridStep, bool refineCurves)
{
    m_view = view;
    const double minimumStep = 2 * qMax(view.xResolution, coordinateSpacing(view.xMin, view.xMax));
    m_step = gridStep >= minimumStep ? gridStep : gridStepFor(gridStep, 1, minimumStep);
    m_index = std::floor(view.xMin / m_step);
    m_lastIndex = std::ceil(view.xMax / m_step);
    m_refineCurves = refineCurves;
    m_started = false;
    m_pending.clear();
    m_samples.clear();
    m_unresolved.clear();
    m_samples.reserve(qsizetype(2 * (m_lastIndex - m_index) + 1));
    m_evaluations = 0;
    const qsizetype gridIntervals = qsizetype(m_lastIndex - m_index);
    m_refinementBudget = maxEvaluations(gridIntervals) - (2 * gridIntervals + 1);
    m_intervalEvaluations = 0;
}

bool PlotSampler::atEnd() const
{
    return m_started && m_pending.isEmpty() && m_index >= m_lastIndex;
}

QVector<QPointF> PlotSampler::takeSamples()
{
    return std::exchange(m_samples, {});
}

PlotSampler::UnresolvedIntervals PlotSampler::takeUnresolvedIntervals()
{
    return std::exchange(m_unresolved, {});
}

double PlotSampler::screenX(double x) const
{
    return m_view.xPixels(x - m_view.xMin);
}

double PlotSampler::screenY(double y) const
{
    return qBound(-screenLimitPx, m_view.yPixels(y - m_view.yMin), screenLimitPx);
}

bool PlotSampler::visible(double screenY) const
{
    return screenY >= -viewMarginPx && screenY <= m_view.height + viewMarginPx;
}

bool PlotSampler::canSplit(const Interval& interval) const
{
    return interval.depth < maxDepth && m_intervalEvaluations + 2 <= maxIntervalEvaluations
        && m_refinementBudget >= 2;
}

void PlotSampler::append(const QPointF& point)
{
    if (std::isnan(point.y()) && (m_samples.isEmpty() || std::isnan(m_samples.constLast().y())))
        return;
    m_samples.append(point);
}

void PlotSampler::appendBreak(double x)
{
    append(QPointF(x, undefined));
}

void PlotSampler::appendWithBreak(const QPointF& left, const QPointF& middle, const QPointF& right,
                                  bool middleOnLeft)
{
    // Keep the middle with the side it belongs to, and the break between.
    if (middleOnLeft) {
        append(middle);
        appendBreak(middle.x() + (right.x() - middle.x()) / 2);
    } else {
        appendBreak(left.x() + (middle.x() - left.x()) / 2);
        append(middle);
    }
    append(right);
}

void PlotSampler::split(const Interval& interval, const QPointF& middle, double jumpChange,
                        double leftMovement, double rightMovement, bool settleDefinedSide)
{
    // Each child evaluates at most its own midpoint. Reserve both now, so a
    // pass never goes over its budget, and return what a child skips.
    m_intervalEvaluations += 2;
    m_refinementBudget -= 2;
    // Next to a pole or a domain edge, a part narrower than a pixel with
    // values of the same sign at both ends is a steep piece of one branch.
    // A line shows it.
    const auto settled = [&](const QPointF& a, const QPointF& b) {
        return settleDefinedSide && !std::isnan(a.y()) && !std::isnan(b.y())
            && !oppositeSigns(a.y(), b.y()) && m_view.xPixels(b.x() - a.x()) < minSkipWidthPx;
    };
    m_pending.append({middle, interval.right, jumpChange, rightMovement, interval.depth + 1,
                      settled(middle, interval.right)});
    m_pending.append({interval.left, middle, jumpChange, leftMovement, interval.depth + 1,
                      settled(interval.left, middle)});
}

void PlotSampler::skip(const Interval& interval)
{
    --m_intervalEvaluations;
    ++m_refinementBudget;
    append(interval.right);
}

bool PlotSampler::process(const Interval& interval, const Function& function)
{
    const QPointF& left = interval.left;
    const QPointF& right = interval.right;
    const bool leftDefined = !std::isnan(left.y());
    const bool rightDefined = !std::isnan(right.y());
    const double leftY = screenY(left.y());
    const double rightY = screenY(right.y());
    const double width = m_view.xPixels(right.x() - left.x());
    const auto hidden = [this](double y) {
        return y < -viewMarginPx ? -1 : y > m_view.height + viewMarginPx ? 1 : 0;
    };
    if (interval.depth > 0) {
        // The grid does not look for values between two points without
        // one, and narrow parts that change too little to see need no more.
        const bool flat = leftDefined && rightDefined && width < minSkipWidthPx
            && (qAbs(rightY - leftY) <= flatChangePx
                || (hidden(leftY) != 0 && hidden(leftY) == hidden(rightY)));
        if (interval.settled || flat || (!leftDefined && !rightDefined)) {
            skip(interval);
            return true;
        }
    }

    const bool refinable = canSplit(interval);
    // Once the edge of the domain is this close, a curve that still moves
    // toward it, such as ln(x) at zero, could need hundreds of halvings to
    // reach the edge of the view. Step toward the undefined end instead.
    const bool approachEdge = refinable && leftDefined != rightDefined && width <= 2 * minEdgeWidthPx
        && interval.edgeMovement > tolerancePx / 4 && visible(leftDefined ? leftY : rightY);
    const double middleX = approachEdge
        ? (leftDefined ? right.x() - (right.x() - left.x()) * edgeApproachFraction
                       : left.x() + (right.x() - left.x()) * edgeApproachFraction)
        : left.x() + (right.x() - left.x()) / 2;
    if (!(middleX > left.x() && middleX < right.x())) {
        // No double lies between the two points.
        if (interval.depth > 0) {
            --m_intervalEvaluations;
            ++m_refinementBudget;
        }
        if (leftDefined && rightDefined && qAbs(rightY - leftY) > tolerancePx)
            appendBreak(left.x());
        append(right);
        return true;
    }
    const std::optional<double> value = function(middleX);
    if (!value)
        return false;
    ++m_evaluations;
    const QPointF middle(middleX, *value);
    const bool middleDefined = !std::isnan(middle.y());
    const double middleY = screenY(middle.y());

    if (approachEdge) {
        if (middleDefined) {
            const double movement = qAbs(middleY - (leftDefined ? leftY : rightY));
            split(interval, middle, undefined, leftDefined ? undefined : movement,
                  leftDefined ? movement : undefined, true);
            return true;
        }
        // The edge lies between the middle and the defined end, closer than
        // any pixel can show.
        append(middle);
        append(right);
        return true;
    }

    if (leftDefined && middleDefined && rightDefined) {
        const double change = qAbs(rightY - leftY);
        const double low = qMin(leftY, rightY);
        const double high = qMax(leftY, rightY);
        // Across a pole the two sides have opposite signs, and the middle lies
        // past both on the branch nearer to the pole.
        if (oppositeSigns(left.y(), right.y())
            && (middleY < low - tolerancePx || middleY > high + tolerancePx)) {
            // Follow both branches until they leave the view, so that they
            // reach its edge.
            if (refinable && width > minEdgeWidthPx && (visible(leftY) || visible(rightY))) {
                split(interval, middle, undefined, undefined, undefined, true);
                return true;
            }
            appendWithBreak(left, middle, right, oppositeSigns(middle.y(), right.y()));
            return true;
        }

        // Nearly all the change of a jump lies in one half of the interval.
        // Look closer only where the change shows.
        const auto clampToView = [this](double y) {
            return qBound(-viewMarginPx, y, m_view.height + viewMarginPx);
        };
        const bool visibleChange = qAbs(clampToView(rightY) - clampToView(leftY)) > tolerancePx;
        const bool abrupt = change > tolerancePx
            && (qAbs(middleY - leftY) < change / 4 || qAbs(rightY - middleY) < change / 4);
        if (abrupt && visibleChange) {
            if (refinable && width > minJumpWidthPx) {
                split(interval, middle, change);
                return true;
            }
            // Across a jump, the change stays the same as the interval gets
            // smaller. Without a parent split for a jump, there is nothing to
            // compare with, and the curve stays joined.
            if (change >= minJumpChangeKept * interval.jumpChange) {
                appendWithBreak(left, middle, right, qAbs(middleY - leftY) < qAbs(rightY - middleY));
                return true;
            }
            if (m_refineCurves && !refinable && width > minJumpWidthPx)
                m_unresolved.append({left.x(), right.x()});
        } else if (m_refineCurves
                   && !(hidden(leftY) != 0 && hidden(leftY) == hidden(middleY)
                        && hidden(middleY) == hidden(rightY))) {
            const QPointF a(screenX(left.x()), leftY);
            const QPointF m(screenX(middleX), middleY);
            const QPointF b(screenX(right.x()), rightY);
            if (distanceToSegment(m, a, b) > tolerancePx) {
                if (refinable && width > minCurveWidthPx) {
                    split(interval, middle, undefined);
                    return true;
                }
                m_unresolved.append({left.x(), right.x()});
            }
        }
        append(middle);
        append(right);
        return true;
    }

    // Some of the points have no value. Find the edge of the domain, so that
    // the curve ends where the function does, until that end leaves the view.
    // Track how far the defined end moves as it gets closer: a moving end
    // means the curve still changes on the way to the edge.
    double leftMovement = undefined;
    double rightMovement = undefined;
    if (middleDefined) {
        if (rightDefined)
            leftMovement = qAbs(middleY - rightY);
        if (leftDefined)
            rightMovement = qAbs(middleY - leftY);
    } else {
        if (!rightDefined)
            leftMovement = interval.edgeMovement;
        if (!leftDefined)
            rightMovement = interval.edgeMovement;
    }
    // An end that has not moved yet gives no hint of the slope there, and
    // costs only one sample for each halving.
    const auto refineEdge = [&](bool aDefined, double aY, bool bDefined, double bY, double movement) {
        const double halfWidth = width / 2;
        return aDefined != bDefined && visible(aDefined ? aY : bY)
            && (halfWidth > edgeWidthPx || movement > tolerancePx / 4
                || (std::isnan(movement) && halfWidth > minEdgeWidthPx));
    };
    if (refinable
        && (refineEdge(leftDefined, leftY, middleDefined, middleY, leftMovement)
            || refineEdge(middleDefined, middleY, rightDefined, rightY, rightMovement))) {
        split(interval, middle, undefined, leftMovement, rightMovement, true);
        return true;
    }
    append(middle);
    append(right);
    return true;
}

bool PlotSampler::step(const Function& function)
{
    if (!m_pending.isEmpty())
        return process(m_pending.takeLast(), function);

    if (m_started && m_index >= m_lastIndex)
        return true;
    if (m_started)
        ++m_index;
    const double x = qBound(-std::numeric_limits<double>::max(), m_index * m_step,
                            std::numeric_limits<double>::max());
    const std::optional<double> value = function(x);
    if (!value)
        return false;
    ++m_evaluations;
    const QPointF point(x, *value);
    if (m_started) {
        m_pending.append({m_gridLeft, point, undefined, undefined, 0});
        m_intervalEvaluations = 0;
    } else {
        append(point);
        m_started = true;
    }
    m_gridLeft = point;
    return true;
}
