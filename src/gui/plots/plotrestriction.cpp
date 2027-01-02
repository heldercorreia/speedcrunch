// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotrestriction.h"

#include "core/evaluator/evaluator.h"
#include "gui/plots/parametricplotsampler.h"
#include "gui/plots/plotchain.h"
#include "gui/plots/plotequation.h"
#include "gui/plots/plotrestrictionrange.h"
#include "gui/plots/plotsampler.h"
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
using Boundary = PlotRestriction::Boundary;
using SearchDomain = PlotRestriction::SearchDomain;

constexpr Mask trueOnly = PlotLogic::bit(Truth::True);
constexpr Mask falseOnly = PlotLogic::bit(Truth::False);
constexpr qsizetype intervalBudget = 3 * ParametricPlotSampler::defaultMaxSamples / 4;
constexpr qsizetype analysisBudget = ParametricPlotSampler::defaultMaxSamples
    - 2 * ParametricPlotSampler::defaultGridIntervals;

State sign(const std::optional<HNumber>& number)
{
    if (!number || number->isNan())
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
    qsizetype seed = 0;
    bool operator<(const Interval& other) const
    {
        return seed == other.seed ? first < other.first : seed < other.seed;
    }
};

struct Bounds {
    // Missing bounds stand for negative and positive infinity respectively.
    std::optional<Boundary> lower;
    std::optional<Boundary> upper;
};

using Intervals = QVector<Bounds>;

bool earlierStart(const std::optional<Boundary>& a, const std::optional<Boundary>& b)
{
    if (!a || !b)
        return !a && bool(b);
    return a->parameter == b->parameter ? a->included && !b->included : a->parameter < b->parameter;
}

bool earlierEnd(const std::optional<Boundary>& a, const std::optional<Boundary>& b)
{
    if (!a || !b)
        return bool(a) && !b;
    return a->parameter == b->parameter ? !a->included && b->included : a->parameter < b->parameter;
}

Intervals intersect(const Intervals& a, const Intervals& b)
{
    Intervals result;
    qsizetype i = 0;
    qsizetype j = 0;
    while (i < a.size() && j < b.size()) {
        const auto& x = a.at(i);
        const auto& y = b.at(j);
        const auto& lower = earlierStart(x.lower, y.lower) ? y.lower : x.lower;
        const bool xEndsFirst = earlierEnd(x.upper, y.upper);
        const auto& upper = xEndsFirst ? x.upper : y.upper;
        if (!lower || !upper || lower->parameter < upper->parameter
            || (lower->parameter == upper->parameter && lower->included && upper->included)) {
            result.append(Bounds{lower, upper});
        }
        if (xEndsFirst)
            ++i;
        else
            ++j;
    }
    return result;
}

Intervals unite(const Intervals& a, const Intervals& b)
{
    if (a.isEmpty())
        return b;
    if (b.isEmpty())
        return a;
    Intervals result;
    result.reserve(a.size() + b.size());
    qsizetype i = 0;
    qsizetype j = 0;
    while (i < a.size() || j < b.size()) {
        const bool takeA = j == b.size() || (i < a.size() && earlierStart(a.at(i).lower, b.at(j).lower));
        const Bounds& interval = takeA ? a.at(i++) : b.at(j++);
        if (!result.isEmpty()) {
            auto& end = result.last().upper;
            const auto& start = interval.lower;
            if (!end || !start || start->parameter < end->parameter
                || (start->parameter == end->parameter && (start->included || end->included))) {
                if (earlierEnd(end, interval.upper))
                    end = interval.upper;
                continue;
            }
        }
        result.append(interval);
    }
    return result;
}

struct PossibleDomains {
    Intervals yes;
    Intervals no;
    bool exact = true;
};

PossibleDomains compareBound(const HNumber& value, bool parameterFirst, PlotLogic::Relation relation)
{
    const Boundary open{value, false};
    const Boundary closed{value, true};
    if (relation == PlotLogic::Relation::Equal)
        return {{Bounds{closed, closed}}, {Bounds{{}, open}, Bounds{open, {}}}};
    const bool included = relation == PlotLogic::Relation::LessOrEqual;
    const Boundary trueEnd{value, included};
    const Boundary falseEnd{value, !included};
    if (parameterFirst)
        return {{Bounds{{}, trueEnd}}, {Bounds{falseEnd, {}}}};
    return {{Bounds{trueEnd, {}}}, {Bounds{{}, falseEnd}}};
}

QVector<Interval> joined(QVector<Interval> spans)
{
    std::sort(spans.begin(), spans.end());
    spans.detach();
    qsizetype write = 0;
    for (const Interval& span : std::as_const(spans)) {
        if (write > 0 && span.seed == spans.at(write - 1).seed && span.first <= spans.at(write - 1).last) {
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
    void finishPartial();

    enum class Phase { Prepare, Infer, Enclose, Resolve, Done };
    Phase phase = Phase::Prepare;
    Result result;

private:
    struct Operand {
        std::unique_ptr<Evaluator> evaluator;
        qsizetype duplicate = -1;
        std::optional<Quantity> fixed;
        int rangeNode = -1;
        bool parameter = false;
        bool available = false;
    };
    struct Comparison {
        int lower;
        int upper;
        std::optional<::State> fixed;
        bool available = false;
    };
    using Fields = QVector<std::optional<HNumber>>;
    struct Root {
        HNumber parameter;
        HNumber first;
        HNumber last;
        qsizetype uniqueComparison = -1;
        bool pointSolution = false;
    };
    struct Seed {
        PlotParametric::Domain domain;
        PlotRestriction::SearchInterval bounds;
        double width;
        double enclosureLower;
        double enclosureUpper;
    };

    bool prepare(QDeadlineTimer deadline);
    void infer();
    void startSearch(PossibleDomains domain);
    void startSeed(const Bounds& bounds, bool exact);
    void unresolved(qsizetype count = 1);
    Mask enclose(double first, double last, const Seed& seed);
    bool mayInclude(double first, double last, const Seed& seed, qsizetype rootComparison);
    void scan(Interval interval);
    void startResolving();
    void resolve(Interval interval, QDeadlineTimer deadline);
    void addBoundary(const Root& root, Truth truth, Interval interval, bool localize = true);
    double approach(double safe, double boundary, const Seed& seed);
    void finish();

    HNumber parameter(double t, const Seed& seed) const;
    std::optional<Fields> fields(const HNumber& t, QDeadlineTimer deadline);
    std::optional<Root> findRoot(qsizetype comparison, const HNumber& first, const HNumber& last,
                                 const Fields& a, const Fields& b, const Seed& seed, QDeadlineTimer deadline);
    std::optional<Root> bisect(qsizetype comparison, HNumber first, HNumber last,
                               HNumber a, HNumber b, QDeadlineTimer deadline);
    Truth rootTruth(qsizetype comparison, const Root& root, const Seed& seed, QDeadlineTimer deadline);
    Truth truth(const Fields& fields) const;

    PlotParametric curve;
    Bounds fallback;
    Evaluator symbols;
    QStringList allowed;
    PlotRestrictionRange range;
    std::vector<Operand> operands;
    QHash<QString, qsizetype> reusable;
    QVector<Comparison> comparisons;
    QVector<PossibleDomains> possibleDomains;
    QVector<Mask> signs;
    QVector<PlotRestrictionRange::Range> fieldsRange;
    QVector<Seed> seeds;
    std::deque<Interval> pending;
    QVector<Interval> inside;
    QVector<Interval> windows;
    QVector<Piece> points;
    qsizetype checks = 0;
    qsizetype nextLogic = 0;
    qsizetype nextWindow = 0;
};

PlotRestriction::State::State(const PlotParametric& source, const PlotParametric::Domain& base,
                              const std::array<HNumber, 2>& precisionBounds, const Evaluator& evaluator,
                              const QStringList& allowedFunctions, char angleUnit)
    : curve(source)
    , fallback{Boundary{precisionBounds[0], base.lowerIncluded}, Boundary{precisionBounds[1], base.upperIncluded}}
    , allowed(allowedFunctions)
    , range(angleUnit)
{
    symbols.copySymbolContextFrom(evaluator);
    symbols.setVariable(curve.parameter(), Quantity(0), Variable::BuiltIn);
    for (const auto& comparison : curve.restriction->comparisons) {
        const bool reversed = PlotEquation::reversed(comparison.relation);
        comparisons.append(Comparison{reversed ? comparison.right : comparison.left,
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
            comparison.available = operands[size_t(comparison.lower)].available
                && operands[size_t(comparison.upper)].available;
            if (a && b)
                comparison.fixed = sign(PlotChain::difference(*a, *b));
        }
        possibleDomains.resize(curve.restriction->logic.nodes.size());
        phase = Phase::Infer;
        return true;
    }

    auto evaluator = std::make_unique<Evaluator>(allowed, Evaluator::UserCalls::CheckBody);
    evaluator->copySymbolContextFrom(symbols);
    const QString text = evaluator->autoFix(curve.bindParameter(parts.at(k), *evaluator),
                                            Evaluator::ImplicitFunctionArgument::Disabled);
    Operand plan;
    {
        const bool random = Evaluator::expressionUsesRandomFunction(text, evaluator.get());
        plan.duplicate = random ? -1 : reusable.value(text, -1);
        if (plan.duplicate >= 0) {
            const Operand& prior = operands[size_t(plan.duplicate)];
            plan.rangeNode = prior.rangeNode;
            plan.fixed = prior.fixed;
            plan.parameter = prior.parameter;
            plan.available = prior.available;
        } else {
            if (!random)
                reusable.insert(text, k);
            evaluator->setExpression(text);
            evaluator->setTimeLimit(deadline);
            Quantity value = evaluator->evalNoAssign();
            const QString error = evaluator->error();
            if (evaluator->stoppedForTimeLimit()) {
                unresolved();
            } else if (PlotEquation::invalidEvaluation(*evaluator)
                       || evaluator->evaluationError().kind() == EvaluationError::Kind::UnavailableFunction) {
                if (result.error.isEmpty())
                    result.error = error;
                plan.fixed = DMath::nan();
                plan.rangeNode = range.undefined();
                plan.available = true;
            } else if (const auto program = evaluator->compiledExpression(); program && !random) {
                plan.available = true;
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
                    if (program->instructions.size() == 1) {
                        const auto& instruction = program->instructions.first();
                        plan.parameter = instruction.type == Opcode::Ref
                            && curve.isParameterName(program->identifiers.at(instruction.index));
                    }
                    plan.rangeNode = range.compile(*evaluator);
                    plan.evaluator = std::move(evaluator);
                }
            }
        }
    }
    operands.push_back(std::move(plan));
    return true;
}

void PlotRestriction::State::infer()
{
    const PlotLogic& logic = curve.restriction->logic;
    if (nextLogic == logic.nodes.size()) {
        startSearch(std::move(possibleDomains.last()));
        possibleDomains.clear();
        return;
    }
    const Intervals all{Bounds{}};
    // A set bounds where a node can be true or false. Undefined comparisons
    // can belong to neither. Taking the complement of an approximate true
    // set would lose valid points under negation.
    const auto& node = logic.nodes.at(nextLogic);
    auto& current = possibleDomains[nextLogic++];
    if (node.op == PlotLogic::Op::Comparison) {
        const auto& cmp = comparisons.at(node.first);
        const auto relation = logic.relations.at(node.first);
        const auto& a = operands[size_t(cmp.lower)];
        const auto& b = operands[size_t(cmp.upper)];
        if (cmp.fixed || (a.parameter && b.parameter)) {
            const Truth truth = PlotLogic::truth(relation, cmp.fixed.value_or(::State::On));
            if (truth == Truth::True)
                current.yes = all;
            else if (truth == Truth::False)
                current.no = all;
        } else if (a.parameter && b.fixed && b.fixed->unitlessReal()) {
            current = compareBound(*b.fixed->unitlessReal(), true, relation);
        } else if (b.parameter && a.fixed && a.fixed->unitlessReal()) {
            current = compareBound(*a.fixed->unitlessReal(), false, relation);
        } else {
            current = {all, all, false};
        }
        return;
    }
    // The condition parser produces a tree in postfix order. Release
    // child sets as soon as their parent has combined them.
    auto a = std::move(possibleDomains[node.first]);
    if (node.op == PlotLogic::Op::Not) {
        current = {std::move(a.no), std::move(a.yes), a.exact};
        return;
    }
    auto b = std::move(possibleDomains[node.second]);
    current.exact = a.exact && b.exact;
    switch (node.op) {
    case PlotLogic::Op::And:
        current.yes = intersect(a.yes, b.yes);
        current.no = unite(a.no, b.no);
        break;
    case PlotLogic::Op::Or:
        current.yes = unite(a.yes, b.yes);
        current.no = intersect(a.no, b.no);
        break;
    case PlotLogic::Op::Xor:
        current.yes = unite(intersect(a.yes, b.no), intersect(a.no, b.yes));
        current.no = unite(intersect(a.yes, b.yes), intersect(a.no, b.no));
        break;
    case PlotLogic::Op::Comparison:
    case PlotLogic::Op::Not:
        break;
    }
}

void PlotRestriction::State::startSearch(PossibleDomains domain)
{
    if (domain.yes.isEmpty()) {
        result.searchDomain = SearchDomain::Empty;
    } else if (domain.yes.first().lower && domain.yes.last().upper) {
        result.searchDomain = SearchDomain::Finite;
    } else {
        result.searchIntervals.append({*fallback.lower, *fallback.upper});
        domain.yes = intersect(domain.yes, {fallback});
    }
    for (const Bounds& bounds : std::as_const(domain.yes)) {
        if (result.searchDomain == SearchDomain::Finite)
            result.searchIntervals.append({*bounds.lower, *bounds.upper});
        startSeed(bounds, domain.exact);
    }
    if (result.searchDomain == SearchDomain::Default)
        result.searchHalfWidth = asDouble(fallback.upper->parameter) / 2 - asDouble(fallback.lower->parameter) / 2;
    phase = Phase::Enclose;
}

void PlotRestriction::State::startSeed(const Bounds& bounds, bool exact)
{
    const auto& lo = *bounds.lower;
    const auto& hi = *bounds.upper;
    const double lower = asDouble(lo.parameter);
    const double upper = asDouble(hi.parameter);
    if (!std::isfinite(lower) || !std::isfinite(upper)
        || (lower == upper && lo.parameter != hi.parameter)) {
        unresolved();
        return;
    }
    const HNumber lowKey = PlotParametric::number(lower);
    const HNumber highKey = PlotParametric::number(upper);
    PlotParametric::Domain domain{lower, upper, lo.included || lowKey > lo.parameter,
                                  hi.included || highKey < hi.parameter};
    if (domain.first() > domain.last()) {
        unresolved();
        return;
    }
    if (domain.first() == domain.last() && lo.parameter != hi.parameter)
        unresolved();
    if ((!seeds.isEmpty() && domain.first() <= seeds.last().domain.last())
        || (!result.pieces.isEmpty() && domain.first() <= result.pieces.last().domain.last())) {
        // Distinct exact endpoints may share a double key. A key must
        // never stand for two different parameter values in the cache.
        unresolved();
        return;
    }
    const double halfWidth = upper / 2 - lower / 2;
    result.searchHalfWidth += halfWidth;
    if (exact) {
        result.pieces.append({domain, lo, hi});
        if (lo.included)
            result.anchors.insert(lower, lo.parameter);
        if (hi.included)
            result.anchors.insert(upper, hi.parameter);
    } else {
        pending.push_back({domain.first(), domain.last(), seeds.size()});
        const double enclosureLower = lo.included && lowKey > lo.parameter
            ? std::nextafter(lower, -std::numeric_limits<double>::infinity()) : domain.first();
        const double enclosureUpper = hi.included && highKey < hi.parameter
            ? std::nextafter(upper, std::numeric_limits<double>::infinity()) : domain.last();
        seeds.append({domain, {lo, hi}, std::ldexp(upper, -34) - std::ldexp(lower, -34),
                      enclosureLower, enclosureUpper});
    }
}

void PlotRestriction::State::unresolved(qsizetype count)
{
    if (count > 0) {
        result.limited = true;
        result.unresolvedIntervals += count;
    }
}

Mask PlotRestriction::State::enclose(double first, double last, const Seed& seed)
{
    if (result.samplingCost >= analysisBudget) {
        result.limited = true;
        fieldsRange.fill({});
        signs.fill(PlotRestrictionRange::Range{}.states());
        return trueOnly | falseOnly | PlotLogic::bit(Truth::Undefined);
    }
    ++result.samplingCost;
    if (first == seed.domain.first())
        first = seed.enclosureLower;
    if (last == seed.domain.last())
        last = seed.enclosureUpper;
    range.evaluate(first, last);
    for (qsizetype k = 0; k < comparisons.size(); ++k) {
        const Comparison& cmp = comparisons.at(k);
        fieldsRange[k] = range.difference(operands[size_t(cmp.lower)].rangeNode, operands[size_t(cmp.upper)].rangeNode);
        signs[k] = cmp.fixed ? PlotLogic::bit(*cmp.fixed) : fieldsRange.at(k).states();
    }
    return curve.restriction->logic.possible(signs);
}

bool PlotRestriction::State::mayInclude(double first, double last, const Seed& seed, qsizetype rootComparison)
{
    const Mask possible = enclose(first, last, seed);
    if (rootComparison < 0 || !(possible & trueOnly))
        return possible & trueOnly;
    // This subinterval excludes a certified root. The root's comparison
    // cannot equal zero again here, even if its rounded range touches zero.
    auto& states = signs[rootComparison];
    states &= ~PlotLogic::bit(::State::On);
    const Mask nonzero = PlotLogic::bit(::State::Below) | PlotLogic::bit(::State::Above);
    if (!(states & nonzero))
        states |= nonzero;
    return curve.restriction->logic.possible(signs) & trueOnly;
}

void PlotRestriction::State::scan(Interval interval)
{
    const Seed& seed = seeds.at(interval.seed);
    if (interval.first == interval.last) {
        windows.append(interval);
        return;
    }
    const Mask possible = enclose(interval.first, interval.last, seed);
    if (possible == trueOnly) {
        inside.append(interval);
        return;
    }
    if (!(possible & trueOnly))
        return;

    const double center = middle(interval.first, interval.last);
    if (!(center > interval.first && center < interval.last) || interval.last - interval.first <= seed.width) {
        windows.append(interval);
    } else if (std::none_of(fieldsRange.cbegin(), fieldsRange.cend(), [](const auto& field) {
                   const auto states = field.states();
                   return field.known && (states & (states - 1));
               })) {
        // No operand analysis can narrow this part of the domain.
        unresolved();
    } else {
        pending.push_back({interval.first, center, interval.seed});
        pending.push_back({center, interval.last, interval.seed});
    }
}

void PlotRestriction::State::startResolving()
{
    unresolved(qsizetype(pending.size()));
    pending.clear();
    inside = joined(std::move(inside));
    windows = joined(std::move(windows));
    for (const Interval& interval : std::as_const(inside)) {
        const Seed& seed = seeds.at(interval.seed);
        Piece piece{{interval.first, interval.last}, {}, {}};
        if (interval.first == seed.domain.first()) {
            piece.start = seed.bounds.start;
            if (piece.start->included)
                result.anchors.insert(interval.first, piece.start->parameter);
        }
        if (interval.last == seed.domain.last()) {
            piece.end = seed.bounds.end;
            if (piece.end->included)
                result.anchors.insert(interval.last, piece.end->parameter);
        }
        result.pieces.append(std::move(piece));
    }
    phase = Phase::Resolve;
}

HNumber PlotRestriction::State::parameter(double t, const Seed& seed) const
{
    if (t == seed.domain.lower && seed.bounds.start.included)
        return seed.bounds.start.parameter;
    if (t == seed.domain.upper && seed.bounds.end.included)
        return seed.bounds.end.parameter;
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
    Fields differences;
    differences.reserve(comparisons.size());
    for (const Comparison& comparison : comparisons)
        differences.append(PlotChain::difference(values.at(comparison.lower), values.at(comparison.upper)));
    return differences;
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
    const Fields& a, const Fields& b, const Seed& seed, QDeadlineTimer deadline)
{
    const Comparison& comparison = comparisons.at(k);
    const auto field = fieldsRange.at(k);
    const double lo = asDouble(first);
    const double hi = asDouble(last);
    const auto hints = range.rootHints(operands[size_t(comparison.lower)].rangeNode,
                                       operands[size_t(comparison.upper)].rangeNode, lo, hi);
    if (field.continuous || field.maybeUndefined) {
        for (double hint : hints) {
            const HNumber candidate = parameter(hint, seed);
            if (candidate < first || candidate > last)
                continue;
            const auto value = fields(candidate, deadline);
            if (value && sign(value->at(k)) == ::State::On)
                return Root{candidate, candidate, candidate};
        }
    }
    const auto left = sign(a.at(k));
    const auto right = sign(b.at(k));
    if (left == ::State::On && (first == seed.bounds.start.parameter || right == ::State::Undefined))
        return Root{first, first, first};
    if (right == ::State::On && (last == seed.bounds.end.parameter || left == ::State::Undefined))
        return Root{last, last, last};
    if (field.continuous && opposite(left, right))
        return bisect(k, first, last, *a.at(k), *b.at(k), deadline);
    return std::nullopt;
}

Truth PlotRestriction::State::rootTruth(qsizetype k, const Root& root, const Seed& seed, QDeadlineTimer deadline)
{
    if (root.first == root.last) {
        const auto value = fields(root.parameter, deadline);
        return value ? truth(*value) : Truth::Undefined;
    }
    const double first = asDouble(root.first);
    const double last = asDouble(root.last);
    enclose(std::nextafter(first, -std::numeric_limits<double>::infinity()),
            std::nextafter(last, std::numeric_limits<double>::infinity()), seed);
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

void PlotRestriction::State::addBoundary(const Root& root, Truth truth, Interval interval, bool localize)
{
    if (truth == Truth::Undefined)
        return;
    const HNumber& value = root.parameter;
    const double t = asDouble(value);
    const Seed& seed = seeds.at(interval.seed);
    const auto& lower = seed.bounds.start;
    const auto& upper = seed.bounds.end;
    const bool included = truth == Truth::True && (lower.included || value != lower.parameter)
        && (upper.included || value != upper.parameter);
    const Boundary marker{value, included};
    auto next = std::lower_bound(result.pieces.begin(), result.pieces.end(), interval.last,
                                 [](const Piece& piece, double t) { return piece.domain.lower < t; });
    const bool starts = next != result.pieces.end() && next->domain.lower == interval.last;
    const bool ends = next != result.pieces.begin() && (next - 1)->domain.upper == interval.first;
    if (starts)
        next->domain.lower = approach(next->domain.lower, t, seed);
    if (ends)
        (next - 1)->domain.upper = approach((next - 1)->domain.upper, t, seed);

    // The root proves a point, but it does not explain the rest of the
    // window. Check both residual spans outside the root's numerical
    // bracket and a few representable parameters of roundoff.
    bool resolved = localize;
    if (localize && interval.first < interval.last) {
        double low = asDouble(root.first);
        double high = asDouble(root.last);
        for (int i = 0; i < 32; ++i) {
            low = std::nextafter(low, -std::numeric_limits<double>::infinity());
            high = std::nextafter(high, std::numeric_limits<double>::infinity());
        }
        // The extension test halves the window at most 24 times.
        // Allow one final subdivision's width where a root is near zero.
        const double step = std::ldexp(interval.last - interval.first, -23);
        low = qMin(low, asDouble(root.first) - step);
        high = qMax(high, asDouble(root.last) + step);
        const bool left = low <= interval.first || (ends ? (next - 1)->domain.upper >= low
            : !mayInclude(interval.first, low, seed, root.uniqueComparison));
        const bool right = high >= interval.last || (starts ? next->domain.lower <= high
            : !mayInclude(high, interval.last, seed, root.uniqueComparison));
        resolved = left && right;
        if (!resolved)
            unresolved();
    }
    if (resolved) {
        if (starts)
            next->start = marker;
        if (ends)
            (next - 1)->end = marker;
    }

    if (!included || value < lower.parameter || value > upper.parameter)
        return;
    const bool reaches = (starts && t >= next->domain.lower) || (ends && t <= (next - 1)->domain.upper);
    // A verified value at an edge of an unknown span does not establish
    // an isolated solution. Keep it only if the surrounding window was
    // resolved or a certified line already reaches it.
    if (!resolved && !reaches && !root.pointSolution)
        return;
    const auto previous = result.anchors.constFind(t);
    if (previous != result.anchors.constEnd() && *previous != value) {
        unresolved();
        return;
    }
    result.anchors.insert(t, value);
    if (!reaches) {
        // Keep a proved point even if no continuous part reaches it. When a
        // line approaches it, the unsolved sliver stays a break in the data.
        const auto endpoint = resolved && !starts && !ends ? std::optional(marker) : std::nullopt;
        points.append({{t, t}, endpoint, endpoint});
    }
}

double PlotRestriction::State::approach(double safe, double boundary, const Seed& seed)
{
    // Close the sliver left by the boundary search wherever an interval
    // test can still vouch for the entire extension.
    for (int step = 0; step < 24 && safe != boundary; ++step) {
        const double t = step == 0 ? boundary : middle(std::min(safe, boundary), std::max(safe, boundary));
        if (t == safe)
            break;
        if (enclose(std::min(safe, t), std::max(safe, t), seed) == trueOnly)
            safe = t;
        else
            boundary = t;
    }
    return safe;
}

void PlotRestriction::State::resolve(Interval interval, QDeadlineTimer deadline)
{
    const Seed& seed = seeds.at(interval.seed);
    const HNumber first = parameter(interval.first, seed);
    const HNumber last = parameter(interval.last, seed);
    const auto a = fields(first, deadline);
    const auto b = fields(last, deadline);
    if (!a || !b) {
        unresolved();
        return;
    }
    enclose(interval.first, interval.last, seed);
    if (interval.first == interval.last && first == last) {
        // A single exact parameter can be checked even when an operation
        // has no range rule. Missing point values still have all states.
        for (qsizetype k = 0; k < comparisons.size(); ++k) {
            signs[k] = comparisons.at(k).available ? PlotLogic::bit(sign(a->at(k)))
                : PlotRestrictionRange::Range{}.states();
        }
        const Mask possible = curve.restriction->logic.possible(signs);
        if (possible == trueOnly)
            addBoundary({first, first, first}, Truth::True, interval);
        else if (possible & trueOnly)
            unresolved();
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
                    if (t < first || t > last)
                        continue;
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
        enclose(interval.first, interval.last, seed);
        const Comparison& cmp = comparisons.at(k);
        const bool unique = range.uniqueWaveRoot(operands[size_t(cmp.lower)].rangeNode,
                                                 operands[size_t(cmp.upper)].rangeNode);
        auto root = findRoot(k, first, last, *a, *b, seed, deadline);
        if (!root)
            continue;
        const Truth here = rootTruth(k, *root, seed, deadline);
        if (here != Truth::Undefined) {
            if (unique)
                root->uniqueComparison = k;
            root->pointSolution = unique
                || curve.restriction->logic.relations.at(k) == PlotLogic::Relation::Equal;
            roots.append({*root, here});
        }
    }
    if (!roots.isEmpty()) {
        std::sort(roots.begin(), roots.end(), [](const auto& x, const auto& y) {
            return x.first.parameter < y.first.parameter;
        });
        // Only a single boundary can be assigned to this small interval.
        // Several distinct roots still contribute their proved points, but
        // nothing connects them or stands for their intervening intervals.
        const bool same = roots.first().first.parameter == roots.last().first.parameter;
        if (same) {
            addBoundary(roots.first().first, roots.first().second, interval);
        } else {
            unresolved();
            for (const auto& [root, here] : std::as_const(roots)) {
                if (here == Truth::True)
                    addBoundary(root, here, {asDouble(root.parameter), asDouble(root.parameter), interval.seed}, false);
            }
        }
        return;
    }
    // A pole or a non-real operand can end a component without giving the
    // predicate a value at the boundary. Keep the two sides separate.
    unresolved();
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
    case Phase::Infer:
        infer();
        break;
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

void PlotRestriction::State::finishPartial()
{
    if (phase == Phase::Done)
        return;
    if (phase == Phase::Prepare || phase == Phase::Infer)
        unresolved();
    if (phase == Phase::Enclose)
        startResolving();
    if (phase == Phase::Resolve)
        unresolved(windows.size() - nextWindow);
    finish();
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

void PlotRestriction::finishPartial()
{
    m_state->finishPartial();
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
    return t >= parameter(domain.first()) && t <= parameter(domain.last());
}

HNumber PlotRestriction::Result::parameter(double t) const
{
    const auto anchor = anchors.constFind(t);
    return anchor == anchors.constEnd() ? PlotParametric::number(t) : *anchor;
}
