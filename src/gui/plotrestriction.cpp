// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plotrestriction.h"

#include "core/evaluator.h"
#include "gui/parametricplotsampler.h"
#include "gui/plotchain.h"
#include "gui/plotequation.h"
#include "gui/plotrestrictionrange.h"
#include "gui/plotsampler.h"
#include "math/quantity.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <vector>

namespace {

using Truth = PlotLogic::Truth;
using State = PlotLogic::State;
using Mask = PlotLogic::Possibilities;

constexpr Mask trueOnly = PlotLogic::bit(Truth::True);
constexpr Mask falseOnly = PlotLogic::bit(Truth::False);
constexpr qsizetype intervalBudget = 3 * ParametricPlotSampler::defaultMaxSamples / 4;
constexpr qsizetype analysisBudget = ParametricPlotSampler::defaultMaxSamples
    - 2 * ParametricPlotSampler::defaultGridIntervals;

State sign(const std::optional<HNumber>& number)
{
    if (!number)
        return State::Undefined;
    return number->isZero() ? State::On : number->isNegative() ? State::Below : State::Above;
}

bool opposite(State a, State b)
{
    return (a == State::Below && b == State::Above) || (a == State::Above && b == State::Below);
}

double asDouble(const HNumber& number)
{
    return PlotSampler::valueOf(Quantity(number));
}

double middle(double low, double high)
{
    return low < 0 && high > 0 ? low / 2 + high / 2 : low + (high - low) / 2;
}

struct Interval {
    double first;
    double last;
    bool operator<(const Interval& other) const { return first < other.first; }
};

QVector<Interval> joined(QVector<Interval> spans)
{
    std::sort(spans.begin(), spans.end());
    spans.detach();
    qsizetype write = 0;
    for (const Interval& span : std::as_const(spans)) {
        if (write > 0 && span.first <= spans.at(write - 1).last) {
            spans[write - 1].last = std::max(span.last, spans.at(write - 1).last);
        } else {
            spans[write++] = span;
        }
    }
    spans.resize(write);
    return spans;
}

} // namespace

class PlotRestriction::State {
public:
    State(const PlotParametric& curve, const PlotParametric::Domain& domain,
          const std::array<HNumber, 2>& bounds, const Evaluator& evaluator,
          const QStringList& allowedFunctions, char angleUnit);
    bool step(QDeadlineTimer deadline);

    enum class Phase { Prepare, Enclose, Resolve, Done };
    Phase phase = Phase::Prepare;
    Result result;

private:
    struct Operand {
        std::unique_ptr<Evaluator> evaluator;
        qsizetype duplicate = -1;
        std::optional<Quantity> fixed;
        int rangeNode = -1;
        bool random = false;
    };
    struct Comparison {
        int lower;
        int upper;
        std::optional<::State> fixed;
    };
    using Fields = QVector<std::optional<HNumber>>;
    struct Root {
        HNumber parameter;
        HNumber first;
        HNumber last;
    };

    bool prepare(QDeadlineTimer deadline);
    Mask enclose(double first, double last);
    void scan(Interval interval);
    void startResolving();
    void resolve(Interval interval, QDeadlineTimer deadline);
    void addBoundary(const Root& root, Truth truth, Interval interval);
    double approach(double safe, double boundary);
    void finish();

    HNumber parameter(double t) const;
    std::optional<Fields> fields(const HNumber& t, QDeadlineTimer deadline);
    std::optional<Root> findRoot(qsizetype comparison, const HNumber& first, const HNumber& last,
                                 const Fields& a, const Fields& b, QDeadlineTimer deadline);
    std::optional<Root> bisect(qsizetype comparison, HNumber first, HNumber last,
                               HNumber a, HNumber b, QDeadlineTimer deadline);
    Truth rootTruth(qsizetype comparison, const Root& root, QDeadlineTimer deadline);
    Truth truth(const Fields& fields) const;

    PlotParametric curve;
    PlotParametric::Domain domain;
    std::array<HNumber, 2> bounds;
    Evaluator symbols;
    QStringList allowed;
    PlotRestrictionRange range;
    std::vector<Operand> operands;
    QHash<QString, qsizetype> reusable;
    QVector<Comparison> comparisons;
    QVector<Mask> signs;
    QVector<PlotRestrictionRange::Range> fieldsRange;
    std::deque<Interval> pending;
    QVector<Interval> inside;
    QVector<Interval> windows;
    QVector<Piece> points;
    qsizetype checks = 0;
    qsizetype nextWindow = 0;
    double windowWidth;
};

PlotRestriction::State::State(const PlotParametric& source, const PlotParametric::Domain& base,
                              const std::array<HNumber, 2>& precisionBounds, const Evaluator& evaluator,
                              const QStringList& allowedFunctions, char angleUnit)
    : curve(source)
    , domain(base)
    , bounds(precisionBounds)
    , allowed(allowedFunctions)
    , range(angleUnit)
    , windowWidth(std::ldexp(base.last(), -34) - std::ldexp(base.first(), -34))
{
    symbols.copySymbolContextFrom(evaluator);
    symbols.setVariable(curve.parameter(), Quantity(0), Variable::BuiltIn);
    for (const auto& comparison : curve.restriction->comparisons) {
        const bool reversed = PlotEquation::reversed(comparison.relation);
        comparisons.append({reversed ? comparison.right : comparison.left,
                            reversed ? comparison.left : comparison.right, {}});
    }
    signs.resize(comparisons.size());
    fieldsRange.resize(comparisons.size());
    operands.reserve(size_t(curve.restriction->operands.size()));
}

bool PlotRestriction::State::prepare(QDeadlineTimer deadline)
{
    const qsizetype k = qsizetype(operands.size());
    const QStringList& parts = curve.restriction->operands;
    if (k == parts.size()) {
        for (Comparison& comparison : comparisons) {
            const auto& a = operands[size_t(comparison.lower)].fixed;
            const auto& b = operands[size_t(comparison.upper)].fixed;
            if (a && b)
                comparison.fixed = sign(PlotChain::difference(*a, *b));
        }
        pending.push_back({domain.first(), domain.last()});
        phase = Phase::Enclose;
        return true;
    }

    auto evaluator = std::make_unique<Evaluator>(allowed, Evaluator::UserCalls::CheckBody);
    evaluator->copySymbolContextFrom(symbols);
    const QString text = evaluator->autoFix(curve.bindParameter(parts.at(k), *evaluator),
                                            Evaluator::ImplicitFunctionArgument::Disabled);
    Operand plan;
    plan.random = Evaluator::expressionUsesRandomFunction(text, evaluator.get());
    if (!plan.random) {
        plan.duplicate = reusable.value(text, -1);
        if (plan.duplicate >= 0) {
            const Operand& prior = operands[size_t(plan.duplicate)];
            plan.rangeNode = prior.rangeNode;
            plan.fixed = prior.fixed;
        } else {
            reusable.insert(text, k);
            evaluator->setExpression(text);
            evaluator->setVariable(curve.parameter(), Quantity(PlotParametric::number(middle(domain.first(), domain.last()))),
                                   Variable::BuiltIn);
            evaluator->setTimeLimit(deadline);
            Quantity value = evaluator->evalNoAssign();
            const QString error = evaluator->error();
            if (evaluator->stoppedForTimeLimit()) {
                result.limited = true;
            } else if (PlotEquation::invalidEvaluation(*evaluator, error)
                       || Evaluator::isUnavailableFunctionError(error)) {
                if (result.error.isEmpty())
                    result.error = error;
                plan.fixed = DMath::nan();
                plan.rangeNode = range.undefined();
            } else if (const auto program = evaluator->compiledExpression()) {
                const bool depends = std::any_of(program->instructions.cbegin(), program->instructions.cend(),
                                                 [&](const Opcode& instruction) {
                    if (instruction.type != Opcode::Ref)
                        return false;
                    const QString& name = program->identifiers.at(instruction.index);
                    return curve.isParameterName(name) || evaluator->hasUserFunction(name);
                });
                if (!depends) {
                    plan.fixed = error.isEmpty() ? std::move(value) : DMath::nan();
                    plan.rangeNode = range.constant(*plan.fixed);
                } else {
                    plan.rangeNode = range.compile(*evaluator);
                    plan.evaluator = std::move(evaluator);
                }
            }
        }
    }
    operands.push_back(std::move(plan));
    return true;
}

Mask PlotRestriction::State::enclose(double first, double last)
{
    if (result.samplingCost >= analysisBudget) {
        result.limited = true;
        fieldsRange.fill({});
        signs.fill(PlotRestrictionRange::Range{}.states());
        return trueOnly | falseOnly | PlotLogic::bit(Truth::Undefined);
    }
    ++result.samplingCost;
    range.evaluate(first, last);
    for (qsizetype k = 0; k < comparisons.size(); ++k) {
        const Comparison& cmp = comparisons.at(k);
        fieldsRange[k] = range.difference(operands[size_t(cmp.lower)].rangeNode, operands[size_t(cmp.upper)].rangeNode);
        signs[k] = cmp.fixed ? PlotLogic::bit(*cmp.fixed) : fieldsRange.at(k).states();
    }
    return curve.restriction->logic.possible(signs);
}

void PlotRestriction::State::scan(Interval interval)
{
    if (domain.first() == domain.last()) {
        windows.append(interval);
        return;
    }
    const Mask possible = enclose(interval.first, interval.last);
    if (possible == trueOnly) {
        inside.append(interval);
        return;
    }
    if (!(possible & trueOnly))
        return;

    const double center = middle(interval.first, interval.last);
    if (!(center > interval.first && center < interval.last) || interval.last - interval.first <= windowWidth) {
        windows.append(interval);
    } else if (std::none_of(fieldsRange.cbegin(), fieldsRange.cend(), [](const auto& field) {
                   const auto states = field.states();
                   return field.known && (states & (states - 1));
               })) {
        // No operand analysis can narrow this part of the domain.
        result.limited = true;
    } else {
        pending.push_back({interval.first, center});
        pending.push_back({center, interval.last});
    }
}

void PlotRestriction::State::startResolving()
{
    result.limited |= !pending.empty();
    pending.clear();
    inside = joined(std::move(inside));
    windows = joined(std::move(windows));
    for (const Interval& interval : std::as_const(inside)) {
        Piece piece{{interval.first, interval.last}, {}, {}};
        if (interval.first == domain.first())
            piece.start = Boundary{bounds[0], domain.lowerIncluded};
        if (interval.last == domain.last())
            piece.end = Boundary{bounds[1], domain.upperIncluded};
        result.pieces.append(std::move(piece));
    }
    phase = Phase::Resolve;
}

HNumber PlotRestriction::State::parameter(double t) const
{
    if (t == domain.lower && domain.lowerIncluded)
        return bounds[0];
    if (t == domain.upper && domain.upperIncluded)
        return bounds[1];
    return PlotParametric::number(t);
}

std::optional<PlotRestriction::State::Fields> PlotRestriction::State::fields(const HNumber& t, QDeadlineTimer deadline)
{
    if (result.samplingCost >= analysisBudget) {
        result.limited = true;
        return std::nullopt;
    }
    ++result.samplingCost;
    QVector<Quantity> values;
    values.reserve(qsizetype(operands.size()));
    const Quantity parameter(t);
    for (const Operand& operand : operands) {
        if (operand.fixed) {
            values.append(*operand.fixed);
        } else if (operand.duplicate >= 0) {
            values.append(values.at(operand.duplicate));
        } else if (operand.evaluator) {
            if (deadline.hasExpired())
                return std::nullopt;
            operand.evaluator->setVariable(curve.parameter(), parameter, Variable::BuiltIn);
            operand.evaluator->setTimeLimit(deadline);
            const Quantity value = operand.evaluator->evalNoAssign();
            if (operand.evaluator->stoppedForTimeLimit())
                return std::nullopt;
            values.append(operand.evaluator->error().isEmpty() ? value : DMath::nan());
        } else {
            values.append(DMath::nan());
        }
    }
    Fields result;
    result.reserve(comparisons.size());
    for (const Comparison& comparison : comparisons)
        result.append(PlotChain::difference(values.at(comparison.lower), values.at(comparison.upper)));
    return result;
}

Truth PlotRestriction::State::truth(const Fields& values) const
{
    QVector<::State> states;
    states.reserve(values.size());
    for (const auto& value : values)
        states.append(sign(value));
    return curve.restriction->logic.truth(states);
}

std::optional<PlotRestriction::State::Root> PlotRestriction::State::bisect(
    qsizetype index, HNumber first, HNumber last, HNumber a, HNumber b, QDeadlineTimer deadline)
{
    // Sign change on a continuous, real interval proves a root. Keep the
    // bracket even when the calculator cannot represent the root exactly.
    HNumber estimate = first;
    const HNumber two(2);
    for (int step = 0; step < 24; ++step) {
        estimate = first + (last - first) / two;
        if (step < 4 || step == 23) {
            const HNumber interpolated = first + (last - first) * (a / (a - b));
            if (interpolated > first && interpolated < last)
                estimate = interpolated;
        }
        if (!(estimate > first && estimate < last))
            break;
        const auto values = fields(estimate, deadline);
        if (!values || !values->at(index))
            return std::nullopt;
        const HNumber& value = *values->at(index);
        if (value.isZero())
            return Root{estimate, estimate, estimate};
        if (value.isNegative() == a.isNegative()) {
            first = estimate;
            a = value;
        } else {
            last = estimate;
            b = value;
        }
        const double low = asDouble(first);
        const double high = asDouble(last);
        if (std::nextafter(low, high) >= high)
            break;
    }
    const HNumber interpolated = first + (last - first) * (a / (a - b));
    if (interpolated >= first && interpolated <= last)
        estimate = interpolated;
    return Root{estimate, first, last};
}

std::optional<PlotRestriction::State::Root> PlotRestriction::State::findRoot(
    qsizetype k, const HNumber& first, const HNumber& last,
    const Fields& a, const Fields& b, QDeadlineTimer deadline)
{
    const Comparison& comparison = comparisons.at(k);
    const auto field = fieldsRange.at(k);
    const double lo = asDouble(first);
    const double hi = asDouble(last);
    const auto hints = range.rootHints(operands[size_t(comparison.lower)].rangeNode,
                                       operands[size_t(comparison.upper)].rangeNode, lo, hi);
    if (field.continuous || field.maybeUndefined) {
        for (double hint : hints) {
            const HNumber candidate = parameter(hint);
            const auto value = fields(candidate, deadline);
            if (value && sign(value->at(k)) == ::State::On)
                return Root{candidate, candidate, candidate};
        }
    }
    const auto left = sign(a.at(k));
    const auto right = sign(b.at(k));
    if (left == ::State::On && (first == bounds[0] || right == ::State::Undefined))
        return Root{first, first, first};
    if (right == ::State::On && (last == bounds[1] || left == ::State::Undefined))
        return Root{last, last, last};
    if (field.continuous && opposite(left, right))
        return bisect(k, first, last, *a.at(k), *b.at(k), deadline);
    return std::nullopt;
}

Truth PlotRestriction::State::rootTruth(qsizetype k, const Root& root, QDeadlineTimer deadline)
{
    if (root.first == root.last) {
        const auto value = fields(root.parameter, deadline);
        return value ? truth(*value) : Truth::Undefined;
    }
    const double first = asDouble(root.first);
    const double last = asDouble(root.last);
    enclose(std::nextafter(first, -std::numeric_limits<double>::infinity()),
            std::nextafter(last, std::numeric_limits<double>::infinity()));
    const Comparison& comparison = comparisons.at(k);
    for (qsizetype i = 0; i < comparisons.size(); ++i) {
        const Comparison& other = comparisons.at(i);
        const auto id = [&](int operand) {
            const auto duplicate = operands[size_t(operand)].duplicate;
            return duplicate >= 0 ? duplicate : qsizetype(operand);
        };
        if ((id(other.lower) == id(comparison.lower) && id(other.upper) == id(comparison.upper))
            || (id(other.lower) == id(comparison.upper) && id(other.upper) == id(comparison.lower))) {
            signs[i] = PlotLogic::bit(::State::On);
        }
    }
    const Mask possible = curve.restriction->logic.possible(signs);
    return possible == trueOnly ? Truth::True : possible == falseOnly ? Truth::False : Truth::Undefined;
}

void PlotRestriction::State::addBoundary(const Root& root, Truth truth, Interval interval)
{
    if (truth == Truth::Undefined)
        return;
    const HNumber& value = root.parameter;
    const double t = asDouble(value);
    const bool included = truth == Truth::True && (domain.lowerIncluded || value != bounds[0])
        && (domain.upperIncluded || value != bounds[1]);
    const Boundary marker{value, included};
    auto next = std::lower_bound(result.pieces.begin(), result.pieces.end(), interval.last,
                                 [](const Piece& piece, double t) { return piece.domain.lower < t; });
    const bool starts = next != result.pieces.end() && next->domain.lower == interval.last;
    const bool ends = next != result.pieces.begin() && (next - 1)->domain.upper == interval.first;
    if (starts) {
        next->start = marker;
        next->domain.lower = approach(next->domain.lower, t);
    }
    if (ends) {
        (next - 1)->end = marker;
        (next - 1)->domain.upper = approach((next - 1)->domain.upper, t);
    }

    if (!included || value < bounds[0] || value > bounds[1])
        return;
    const auto previous = result.anchors.constFind(t);
    if (previous != result.anchors.constEnd() && *previous != value) {
        result.limited = true;
        return;
    }
    result.anchors.insert(t, value);
    if ((!starts || t < next->domain.lower) && (!ends || t > (next - 1)->domain.upper)) {
        // Keep a proved point even if no continuous part reaches it. When a
        // line approaches it, the unsolved sliver stays a break in the data.
        points.append({{t, t}, !starts && !ends ? std::optional(marker) : std::nullopt,
                          !starts && !ends ? std::optional(marker) : std::nullopt});
    }
}

double PlotRestriction::State::approach(double safe, double boundary)
{
    // Close the sliver left by the boundary search wherever an interval
    // test can still vouch for the entire extension.
    for (int step = 0; step < 24 && safe != boundary; ++step) {
        const double t = step == 0 ? boundary : middle(std::min(safe, boundary), std::max(safe, boundary));
        if (t == safe)
            break;
        if (enclose(std::min(safe, t), std::max(safe, t)) == trueOnly)
            safe = t;
        else
            boundary = t;
    }
    return safe;
}

void PlotRestriction::State::resolve(Interval interval, QDeadlineTimer deadline)
{
    const HNumber first = parameter(interval.first);
    const HNumber last = parameter(interval.last);
    const auto a = fields(first, deadline);
    const auto b = fields(last, deadline);
    if (!a || !b) {
        result.limited = true;
        return;
    }
    enclose(interval.first, interval.last);
    if (interval.first == interval.last && first == last) {
        if (truth(*a) == Truth::True)
            addBoundary({first, first, first}, Truth::True, interval);
        return;
    }
    const auto ranges = fieldsRange;
    const bool changesTruth = truth(*a) != truth(*b);
    QVector<std::pair<Root, Truth>> roots;
    for (qsizetype k = 0; k < comparisons.size(); ++k) {
        if (comparisons.at(k).fixed)
            continue;
        if (!ranges.at(k).continuous && changesTruth) {
            const Comparison& comparison = comparisons.at(k);
            for (int operand : {comparison.lower, comparison.upper}) {
                for (const HNumber& t : range.jumpHints(operands[size_t(operand)].rangeNode,
                                                        interval.first, interval.last)) {
                    const auto value = fields(t, deadline);
                    if (value && truth(*value) != Truth::Undefined)
                        roots.append({{t, t, t}, truth(*value)});
                }
            }
        }
        if (!(ranges.at(k).states() & PlotLogic::bit(::State::On))
            || ranges.at(k).constant()) {
            continue;
        }
        enclose(interval.first, interval.last);
        const auto root = findRoot(k, first, last, *a, *b, deadline);
        if (!root)
            continue;
        const Truth here = rootTruth(k, *root, deadline);
        if (here != Truth::Undefined)
            roots.append({*root, here});
    }
    if (!roots.isEmpty()) {
        std::sort(roots.begin(), roots.end(), [](const auto& x, const auto& y) {
            return x.first.parameter < y.first.parameter;
        });
        // Only a single boundary can be assigned to this small interval.
        // Several distinct roots still contribute their proved points, but
        // nothing connects them or stands for their intervening intervals.
        const bool same = asDouble(roots.first().first.parameter) == asDouble(roots.last().first.parameter);
        result.limited |= !same;
        if (same) {
            addBoundary(roots.first().first, roots.first().second, interval);
        } else {
            for (const auto& [root, here] : std::as_const(roots)) {
                if (here == Truth::True)
                    addBoundary(root, here, {asDouble(root.parameter), asDouble(root.parameter)});
            }
        }
        return;
    }
    // A pole or a non-real operand can end a component without giving the
    // predicate a value at the boundary. Keep the two sides separate.
    result.limited = true;
}

void PlotRestriction::State::finish()
{
    result.pieces.append(points);
    std::stable_sort(result.pieces.begin(), result.pieces.end(),
                     [](const Piece& a, const Piece& b) { return a.domain.lower < b.domain.lower; });
    result.pieces.erase(std::unique(result.pieces.begin(), result.pieces.end(), [](const Piece& a, const Piece& b) {
        return a.domain.lower == b.domain.lower && a.domain.upper == b.domain.upper;
    }), result.pieces.end());
    phase = Phase::Done;
}

bool PlotRestriction::State::step(QDeadlineTimer deadline)
{
    if (deadline.hasExpired())
        return false;
    const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
    switch (phase) {
    case Phase::Prepare:
        return prepare(deadline);
    case Phase::Enclose:
        if (pending.empty() || checks >= intervalBudget) {
            startResolving();
        } else {
            const Interval interval = pending.front();
            pending.pop_front();
            ++checks;
            scan(interval);
        }
        break;
    case Phase::Resolve:
        if (nextWindow == windows.size())
            finish();
        else
            resolve(windows.at(nextWindow++), deadline);
        break;
    case Phase::Done:
        return false;
    }
    return true;
}

PlotRestriction::PlotRestriction(const PlotParametric& curve, const PlotParametric::Domain& domain,
                                 const std::array<HNumber, 2>& bounds, const Evaluator& evaluator,
                                 const QStringList& allowedFunctions, char angleUnit)
    : m_state(std::make_unique<State>(curve, domain, bounds, evaluator, allowedFunctions, angleUnit))
{ }

PlotRestriction::~PlotRestriction() = default;

bool PlotRestriction::step(QDeadlineTimer deadline)
{
    return m_state->step(deadline);
}

bool PlotRestriction::atEnd() const
{
    return m_state->phase == State::Phase::Done;
}

PlotRestriction::Result PlotRestriction::takeResult()
{
    return std::move(m_state->result);
}

QVector<PlotParametric::Domain> PlotRestriction::Result::domains() const
{
    QVector<PlotParametric::Domain> domains;
    domains.reserve(pieces.size());
    for (const Piece& piece : pieces)
        domains.append(piece.domain);
    return domains;
}

bool PlotRestriction::Result::contains(const HNumber& t) const
{
    const double value = asDouble(t);
    if (!std::isfinite(value))
        return false;
    const auto anchor = anchors.constFind(value);
    if (anchor != anchors.constEnd() && t == *anchor)
        return true;
    const auto after = std::upper_bound(pieces.cbegin(), pieces.cend(), value,
                                        [](double t, const Piece& piece) { return t < piece.domain.lower; });
    if (after == pieces.cbegin())
        return false;
    const auto& domain = (after - 1)->domain;
    return t >= PlotParametric::number(domain.first()) && t <= PlotParametric::number(domain.last())
        && (domain.first() != domain.last() || anchor == anchors.constEnd());
}

HNumber PlotRestriction::Result::parameter(double t) const
{
    const auto anchor = anchors.constFind(t);
    return anchor == anchors.constEnd() ? PlotParametric::number(t) : *anchor;
}
