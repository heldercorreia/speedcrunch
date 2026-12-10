// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plottrace.h"

#include "core/evaluator.h"
#include "core/mathdsl.h"
#include "core/settings.h"
#include "gui/plotchain.h"
#include "gui/plotsampler.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace PlotTrace {

namespace {

constexpr double contourTolerance = 1e-5;
constexpr double normalRadius = 1.5;
constexpr double chordTolerance = 2.0;

double distance(const QPointF& a, const QPointF& b)
{
    return std::hypot(a.x() - b.x(), a.y() - b.y());
}

bool visible(const View& view, const QPointF& coordinates)
{
    return PlotAxis::representable(view.scales.x, coordinates.x())
        && PlotAxis::representable(view.scales.y, coordinates.y())
        && view.graph.contains(view.screen(coordinates));
}

Result resultAt(const Geometry& curve, Hit hit, const QPointF& point, HNumber x, HNumber y)
{
    return {curve.id, curve.revision, curve.kind, hit, point, std::move(x), std::move(y), {}, {}, {}};
}

void setPositionError(Result& result, const View& view, double pixels)
{
    const auto error = [](double value, double distance, PlotScale scale) {
        return scale == PlotScale::Linear ? distance : std::abs(value * std::expm1(std::log(10.0) * distance));
    };
    result.pixelError = pixels;
    result.coordinateError = {
        error(result.coordinates.x(), pixels * view.range.width() / view.graph.width(), view.scales.x),
        error(result.coordinates.y(), pixels * view.range.height() / view.graph.height(), view.scales.y)
    };
}

using WideValue = ImplicitPlotSampler::WideValue;

bool finite(WideValue value)
{
    return std::isfinite(value.mantissa);
}

// Comparing relative magnitudes avoids treating a scale factor on an
// equation as evidence for or against a root.
double ratio(WideValue value, WideValue reference)
{
    if (value.mantissa == 0)
        return 0;
    if (reference.mantissa == 0)
        return std::numeric_limits<double>::infinity();
    const qint64 exponent = qint64(value.exponent) - reference.exponent;
    return std::abs(value.mantissa / reference.mantissa) * std::pow(10.0, qBound(-320LL, exponent, 320LL));
}

struct Probe {
    double offset;
    QPointF coordinates;
    QVector<WideValue> values;
};

using ProbeAt = std::function<std::optional<Probe>(double offset)>;

struct Root {
    Probe probe;
    double uncertainty;
};

// Refine a sign bracket by a safeguarded secant step. A sign change alone
// could be a jump, so require convergence in location AND in value.
std::optional<Root> bracketedRoot(Probe low, Probe high, qsizetype comparison, const ProbeAt& probeAt)
{
    const auto value = [comparison](const Probe& p) { return p.values.at(comparison); };
    const WideValue reference = ratio(value(low), value(high)) <= 1 ? value(low) : value(high);
    if (std::signbit(value(low).mantissa) == std::signbit(value(high).mantissa))
        return std::nullopt;

    for (int step = 0; step < 32; ++step) {
        const double span = high.offset - low.offset;
        const double relative = ratio(value(low), value(high));
        const double fraction = std::isfinite(relative) ? relative / (1 + relative) : 1;
        const double estimate = low.offset + span * fraction;
        // An accurate secant estimate close to an endpoint can still give
        // a root. Bisect if an earlier estimate already stalled there.
        const double offset = (step % 2 == 0) ? estimate
            : low.offset + span * qBound(0.25, fraction, 0.75);
        const auto next = probeAt(offset);
        if (!next || !finite(value(*next)))
            return std::nullopt;
        if (value(*next).mantissa == 0)
            return Root{*next, 0};
        if (std::signbit(value(*next).mantissa) == std::signbit(value(low).mantissa))
            low = *next;
        else
            high = *next;
        if (span <= contourTolerance)
            break;

        const double change = ratio(value(*next), reference);
        // When one side falls much closer to zero, probe a tiny bracket
        // about it. This certifies the location of smooth roots quickly.
        if (change < 1e-7 && step < 4) {
            const auto left = probeAt(offset - contourTolerance / 2);
            const auto right = probeAt(offset + contourTolerance / 2);
            if (left && right && finite(value(*left)) && finite(value(*right))
                && std::signbit(value(*left).mantissa) != std::signbit(value(*right).mantissa)) {
                return Root{*next, contourTolerance};
            }
        }
    }

    const Probe& best = ratio(value(low), value(high)) <= 1 ? low : high;
    const double width = high.offset - low.offset;
    if (width <= 2 * contourTolerance && ratio(value(best), reference) < 0.05)
        return Root{best, width};
    return std::nullopt;
}

// Even-multiplicity zeros do not bracket a sign change. Narrow the local
// valley in |F| and require a large drop on both sides. A flat nonzero
// field, a pole, and a shallow local minimum do not establish a zero.
std::optional<Root> touchingRoot(const Probe& start, const Probe& center, const Probe& end,
                                qsizetype comparison, const ProbeAt& probeAt)
{
    const auto value = [comparison](const Probe& p) { return p.values.at(comparison); };
    const WideValue reference = ratio(value(start), value(end)) <= 1 ? value(start) : value(end);
    if (ratio(value(center), reference) >= 1)
        return std::nullopt;

    constexpr double golden = 0.6180339887498948482;
    double low = start.offset;
    double high = end.offset;
    auto left = probeAt(high - golden * (high - low));
    auto right = probeAt(low + golden * (high - low));
    Probe best = center;
    for (int step = 0; step < 28; ++step) {
        if (!left || !right || !finite(value(*left)) || !finite(value(*right)))
            return std::nullopt;
        const bool keepLeft = ratio(value(*left), value(*right)) <= 1;
        const Probe& candidate = keepLeft ? *left : *right;
        if (ratio(value(candidate), value(best)) < 1)
            best = candidate;
        if (value(best).mantissa == 0)
            return Root{best, 0};
        if (high - low <= contourTolerance)
            break;
        if (keepLeft) {
            high = right->offset;
            right = left;
            left = probeAt(high - golden * (high - low));
        } else {
            low = left->offset;
            left = right;
            right = probeAt(low + golden * (high - low));
        }
    }
    const double width = high - low;
    if (width <= 2 * contourTolerance && ratio(value(best), reference) < 1e-8)
        return Root{best, width};
    return std::nullopt;
}

PlotLogic::State comparisonState(WideValue value)
{
    if (!finite(value))
        return PlotLogic::State::Undefined;
    if (value.mantissa == 0)
        return PlotLogic::State::On;
    return value.mantissa < 0 ? PlotLogic::State::Below : PlotLogic::State::Above;
}


} // namespace

HNumber number(double value)
{
    return HNumber(QByteArray::number(value, 'g', std::numeric_limits<double>::max_digits10).constData());
}

QString formatNumber(const HNumber& value, double uncertainty)
{
    if (value.isZero())
        return QStringLiteral("0");
    const int preference = Settings::instance()->resultPrecision;
    const int decimals = preference < 0 ? 8 : qMin(14, preference);
    const int exponent = value.decimalExponent();
    const int places = uncertainty > 0 && std::isfinite(uncertainty)
        ? qBound(0, exponent - int(std::ceil(std::log10(uncertainty))), 14) : 14;
    const bool scientific = exponent >= 9 || exponent < -4 || exponent < -decimals || exponent > places;
    HNumber::Format format = (scientific ? HNumber::Format::Scientific() : HNumber::Format::Fixed())
        + HNumber::Format::Precision(qMin(decimals, scientific ? places : places - exponent));
    format.removeTrailingZeroes = true;
    QString text = HMath::format(value, format);
    if (Settings::instance()->radixCharacter() == ',')
        text.replace(MathDsl::DotSep, MathDsl::CommaSep);
    return text.replace(MathDsl::SubOpAl1, UnicodeChars::MinusSign);
}

QString copyNumber(const HNumber& value)
{
    if (value.isZero())
        return QStringLiteral("0");
    HNumber::Format format = HNumber::Format::General();
    format.removeTrailingZeroes = true;
    QString text = HMath::format(value, format);
    const QString allDigits = HMath::formatAllDigits(value);
    if (HMath::formatAllDigits(HNumber(text.toLatin1().constData())) != allDigits)
        text = allDigits;
    if (Settings::instance()->radixCharacter() == ',')
        text.replace(MathDsl::DotSep, MathDsl::CommaSep);
    return text;
}

Expression::Expression(const PlotEquation& equation, const Evaluator& source,
                       const QStringList& allowedFunctions, char angleUnit)
{
    auto evaluator = std::make_unique<Evaluator>(allowedFunctions);
    evaluator->copyGlobalSymbolContextFrom(source);
    if (equation.curve()) {
        m_parametric = std::make_unique<PlotParametricCurve>(allowedFunctions);
        m_parametric->setUp(equation.parametric, *evaluator, angleUnit);
    } else if (equation.kind == PlotEquation::Kind::Implicit) {
        evaluator->setVariable(QStringLiteral("x"), Quantity(0), Variable::BuiltIn);
        evaluator->setVariable(QStringLiteral("y"), Quantity(0), Variable::BuiltIn);
        m_implicit = std::make_unique<PlotChain>(allowedFunctions);
        m_implicit->setUp(equation, *evaluator);
        QVector<PlotLogic::Relation> relations;
        for (const PlotEquation::Comparison& comparison : equation.comparisons)
            relations.append(PlotEquation::logicRelation(comparison.relation));
        m_logic = equation.hasLogic() ? equation.logic : PlotLogic::allOf(relations);
        m_boundary = equation.hasLogic() || equation.inequality();
        m_constant = m_implicit->constant();
    } else {
        m_function = std::move(evaluator);
        m_function->setExpression(m_function->autoFix(equation.function, Evaluator::ImplicitFunctionArgument::Disabled));
    }
}

Expression::~Expression() = default;

std::optional<Result> Expression::refine(const Geometry& curve, const View& view, Hit hit,
                                         QDeadlineTimer deadline, std::optional<QPointF> pointer)
{
    if (deadline.hasExpired())
        return std::nullopt;
    const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
    if (m_function)
        return function(curve, view, hit, deadline, pointer);
    if (m_parametric)
        return parametric(curve, view, hit, deadline, pointer);
    return implicit(curve, view, hit, deadline);
}

std::optional<Expression::Point> Expression::evaluateFunction(const HNumber& x, QDeadlineTimer deadline)
{
    m_function->setVariable(QStringLiteral("x"), Quantity(x), Variable::BuiltIn);
    m_function->setTimeLimit(deadline);
    const Quantity value = m_function->evalNoAssign();
    if (m_function->stoppedForTimeLimit() || !m_function->error().isEmpty())
        return std::nullopt;
    const QPointF point{PlotSampler::valueOf(Quantity(x)), PlotSampler::valueOf(value)};
    if (!std::isfinite(point.x()) || !std::isfinite(point.y()))
        return std::nullopt;
    return Point{point, {x, value.numericValue().real, {}}};
}

std::optional<Expression::Point> Expression::evaluateParametric(const HNumber& parameter, QDeadlineTimer deadline)
{
    Point point;
    const auto sample = m_parametric->evaluate(parameter, deadline, point.numbers);
    if (!sample || !std::isfinite(sample->x) || !std::isfinite(sample->y))
        return std::nullopt;
    point.coordinates = {sample->x, sample->y};
    return point;
}

std::optional<Expression::Field> Expression::evaluateImplicit(const HNumber& x, const HNumber& y,
                                                              QDeadlineTimer deadline)
{
    auto sample = m_implicit->evaluate(x, y, deadline);
    if (!sample || sample->invalidExpression)
        return std::nullopt;
    return std::move(sample->values);
}

PlotLogic::Truth Expression::regionAt(const Field& values) const
{
    QVector<PlotLogic::State> states;
    states.reserve(values.size());
    for (WideValue value : values)
        states.append(comparisonState(value));
    return m_logic.truth(states);
}

std::optional<bool> Expression::boundaryAt(const Field& values, qsizetype comparison) const
{
    QVector<PlotLogic::State> states;
    states.reserve(values.size());
    for (WideValue value : values)
        states.append(comparisonState(value));
    states[comparison] = PlotLogic::State::On;
    const bool included = m_logic.holds(states);
    states[comparison] = PlotLogic::State::Below;
    const bool below = m_logic.holds(states);
    states[comparison] = PlotLogic::State::Above;
    if (included != below || included != m_logic.holds(states))
        return included;
    return std::nullopt;
}

std::optional<Result> Expression::function(const Geometry& curve, const View& view, Hit hit,
                                           QDeadlineTimer deadline, std::optional<QPointF> pointer)
{
    const double left = curve.samples.at(hit.first).x();
    const double right = curve.samples.at(hit.last).x();
    const double u = pointer ? view.transform().fromScreen(*pointer).x()
                             : left + hit.fraction * (right - left);
    const double at = u >= left && u <= right ? u : left + hit.fraction * (right - left);
    const double x = PlotAxis::inverse(view.scales.x, at);
    if (!PlotAxis::representable(view.scales.x, x))
        return std::nullopt;
    auto point = evaluateFunction(number(x), deadline);
    if (!point || !visible(view, point->coordinates))
        return std::nullopt;
    if (right > left)
        hit.fraction = (at - left) / (right - left);
    return resultAt(curve, hit, point->coordinates, std::move(point->numbers.x), std::move(point->numbers.y));
}

std::optional<Result> Expression::parametric(const Geometry& curve, const View& view, Hit hit,
                                             QDeadlineTimer deadline, std::optional<QPointF> pointer)
{
    if (curve.parameters.size() != curve.samples.size())
        return std::nullopt;
    const double start = curve.parameters.at(hit.first);
    const double end = curve.parameters.at(hit.last);
    const PlotTransform transform = view.transform();
    const QPointF a = transform.toScreen(curve.samples.at(hit.first));
    const QPointF b = transform.toScreen(curve.samples.at(hit.last));
    struct Point {
        double fraction;
        double t;
        QPointF coordinates;
        double distance;
    };
    const auto evaluate = [&](double fraction, PlotParametricCurve::Numbers* numbers = nullptr) -> std::optional<Point> {
        if (deadline.hasExpired())
            return std::nullopt;
        const double t = fraction == 1 ? end : std::fma(fraction, end - start, start);
        const auto sample = m_parametric->evaluate(t, deadline, numbers);
        if (!sample || !PlotAxis::representable(view.scales.x, sample->x)
            || !PlotAxis::representable(view.scales.y, sample->y)) {
            return std::nullopt;
        }
        const QPointF point{sample->x, sample->y};
        const QPointF pixel = view.screen(point);
        const QPointF segment = b - a;
        const double squared = QPointF::dotProduct(segment, segment);
        const double projected = squared == 0 ? 0 : qBound(0.0, QPointF::dotProduct(pixel - a, segment) / squared, 1.0);
        if (distance(pixel, a + projected * segment) > chordTolerance)
            return std::nullopt;
        return Point{fraction, t, point, pointer ? distance(pixel, *pointer) : 0};
    };

    double uncertainty = 0;
    // Refine within one validated sampling interval. A golden section
    // search needs no derivative and handles vertical or folded curves.
    if (pointer && a != b && start < end) {
        auto best = evaluate(hit.fraction);
        if (!best)
            return std::nullopt;
        if (best->distance > contourTolerance) {
            constexpr double golden = 0.6180339887498948482;
            double low = 0;
            double high = 1;
            auto left = evaluate(1 - golden);
            auto right = evaluate(golden);
            for (int step = 0; step < 22; ++step) {
                if (!left || !right)
                    return std::nullopt;
                const bool keepLeft = left->distance <= right->distance;
                const Point& candidate = keepLeft ? *left : *right;
                if (candidate.distance < best->distance)
                    best = candidate;
                if (keepLeft) {
                    high = right->fraction;
                    right = left;
                    left = evaluate(high - golden * (high - low));
                } else {
                    low = left->fraction;
                    left = right;
                    right = evaluate(low + golden * (high - low));
                }
                if ((high - low) * distance(a, b) <= contourTolerance)
                    break;
            }
            uncertainty = high - low;
        } else {
            uncertainty = qMin(1.0, contourTolerance / distance(a, b));
        }
        hit.fraction = best->fraction;
    }

    PlotParametricCurve::Numbers numbers;
    const auto point = evaluate(hit.fraction, &numbers);
    if (!point || !visible(view, point->coordinates))
        return std::nullopt;
    Result result = resultAt(curve, hit, point->coordinates, std::move(numbers.x), std::move(numbers.y));
    result.parameter = point->t;
    result.radius = std::move(numbers.radius);
    setPositionError(result, view, distance(a, b) * uncertainty);
    result.parameterError = (end - start) * uncertainty;
    return result;
}

std::optional<Result> Expression::implicit(const Geometry& curve, const View& view, Hit hit, QDeadlineTimer deadline)
{
    const auto& points = curve.points(hit.excluded);
    const PlotTransform transform = view.transform();
    const QPointF tangent = transform.toScreen(points.at(hit.last)) - transform.toScreen(points.at(hit.first));
    const double span = std::hypot(tangent.x(), tangent.y());
    const QPointF normal = span == 0 ? QPointF(1, 0) : QPointF(-tangent.y(), tangent.x()) / span;

    const auto refineAlong = [&](const QPointF& direction) -> std::optional<Root> {
        const ProbeAt probeAt = [&](double offset) -> std::optional<Probe> {
            if (deadline.hasExpired())
                return std::nullopt;
            const QPointF point = view.coordinates(hit.screen + direction * offset);
            if (!PlotAxis::representable(view.scales.x, point.x()) || !PlotAxis::representable(view.scales.y, point.y()))
                return std::nullopt;
            auto sample = m_implicit->evaluate(point.x(), point.y(), deadline);
            if (!sample || sample->invalidExpression)
                return std::nullopt;
            return Probe{offset, point, std::move(sample->values)};
        };
        const auto center = probeAt(0);
        const auto low = probeAt(-normalRadius);
        const auto high = probeAt(normalRadius);
        if (!center || !low || !high)
            return std::nullopt;

        std::optional<Root> closest;
        for (qsizetype i = 0; i < center->values.size() && !deadline.hasExpired(); ++i) {
            if (m_constant.at(i))
                continue;
            const WideValue a = low->values.at(i);
            const WideValue b = center->values.at(i);
            const WideValue c = high->values.at(i);
            if (!finite(b))
                continue;
            if (b.mantissa == 0 && ((finite(a) && a.mantissa != 0) || (finite(c) && c.mantissa != 0))
                && boundaryAt(center->values, i) == !hit.excluded) {
                return Root{*center, 0};
            }
            const auto accept = [&](std::optional<Root> root) {
                if (root && visible(view, root->probe.coordinates)
                    && (!closest || std::abs(root->probe.offset) < std::abs(closest->probe.offset))
                    && boundaryAt(root->probe.values, i) == !hit.excluded) {
                    closest = std::move(root);
                }
            };
            // Adjacent sign brackets keep the search close to the seed,
            // including where a second root lies on the same normal.
            if (b.mantissa != 0 && finite(a) && a.mantissa != 0
                && std::signbit(a.mantissa) != std::signbit(b.mantissa)) {
                accept(bracketedRoot(*low, *center, i, probeAt));
            }
            if (b.mantissa != 0 && finite(c) && c.mantissa != 0
                && std::signbit(b.mantissa) != std::signbit(c.mantissa)) {
                accept(bracketedRoot(*center, *high, i, probeAt));
            }
            if (!closest && finite(a) && finite(c) && a.mantissa != 0 && c.mantissa != 0
                && std::signbit(a.mantissa) == std::signbit(c.mantissa)) {
                accept(touchingRoot(*low, *center, *high, i, probeAt));
            }
        }
        return closest;
    };

    auto root = refineAlong(normal);
    if (!root && span == 0)
        root = refineAlong(QPointF(0, 1));
    if (!root || !visible(view, root->probe.coordinates))
        return std::nullopt;
    const QPointF point = root->probe.coordinates;
    Result result = resultAt(curve, hit, point, number(point.x()), number(point.y()));
    if (m_boundary)
        result.boundaryIncluded = !hit.excluded;
    setPositionError(result, view, root->uncertainty);
    return result;
}

} // namespace PlotTrace
