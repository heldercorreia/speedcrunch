// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotrestrictionrange.h"

#include "base/mathdsl.h"
#include "core/settings/settings.h"
#include "gui/plots/plotparametric.h"
#include "gui/plots/plotsampler.h"
#include "math/quantity.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace {

using Range = PlotRestrictionRange::Range;
constexpr double infinity = std::numeric_limits<double>::infinity();
const double pi = std::acos(-1.0);
constexpr int maxInstructions = 4096;
constexpr int maxCallDepth = 12;

Range fixed(double value)
{
    return {value, value, false, true, true};
}

Range empty(bool complex = false)
{
    return {infinity, -infinity, true, false, true, complex};
}

double below(double value)
{
    return std::nextafter(value, -infinity);
}

double above(double value)
{
    return std::nextafter(value, infinity);
}

Range rounded(double low, double high, bool maybeUndefined, bool continuous)
{
    if (std::isnan(low) || std::isnan(high))
        return {};
    const bool finite = std::isfinite(low) && std::isfinite(high);
    return {below(low), above(high), maybeUndefined || !finite, continuous && finite, true};
}

template<typename Function>
Range increasing(Range a, Function function)
{
    return rounded(function(a.low), function(a.high), a.maybeUndefined, a.continuous);
}

Range absolute(Range a)
{
    if (a.low < 0 && a.high > 0) {
        a.high = std::max(-a.low, a.high);
        a.low = 0;
    } else if (a.high <= 0) {
        const double low = -a.high;
        a.high = -a.low;
        a.low = low;
    }
    return a;
}

bool containsPhase(double low, double high, double phase, double period)
{
    const double cycle = std::ceil((below(low) - phase) / period);
    return below(std::fma(cycle, period, phase)) <= above(high);
}

Range wave(Range a, double radians, bool cosine)
{
    const double low = below(a.low * radians);
    const double high = above(a.high * radians);
    if (!std::isfinite(low) || !std::isfinite(high) || std::max(std::abs(low), std::abs(high)) > 1e12
        || high - low >= 2 * pi) {
        return {-1, 1, a.maybeUndefined, a.continuous, true};
    }
    // Allow for argument conversion, phase reduction and libm rounding.
    const double slack = 4 * std::numeric_limits<double>::epsilon() * std::max({1.0, std::abs(low), std::abs(high)});
    const double left = cosine ? std::cos(low) : std::sin(low);
    const double right = cosine ? std::cos(high) : std::sin(high);
    const double peak = cosine ? 0 : pi / 2;
    const double top = containsPhase(low - slack, high + slack, peak, 2 * pi) ? 1
        : std::min(1.0, above(std::max(left, right) + slack));
    const double bottom = containsPhase(low - slack, high + slack, peak - pi, 2 * pi) ? -1
        : std::max(-1.0, below(std::min(left, right) - slack));
    return {bottom, top, a.maybeUndefined, a.continuous, true};
}

Range power(Range a, Range b)
{
    if (!b.constant() || b.low < -64 || b.low > 64 || std::trunc(b.low) != b.low) {
        // For a positive base, the extrema are at the corners of the box
        // in (log(base), exponent). A negative base can require exact
        // arithmetic on the exponent, such as a fraction with odd denominator.
        if (a.low < 0) {
            // A mixed-sign base may narrow to a supported positive range.
            // Preserve the possible complex output until then.
            return a.high >= 0 ? Range{-infinity, infinity, true, false, true, true} : Range{};
        }
        if (a.low == 0 && b.low <= 0)
            return {-infinity, infinity, true, false, true};
        const std::array values{std::pow(a.low, b.low), std::pow(a.low, b.high),
                                std::pow(a.high, b.low), std::pow(a.high, b.high)};
        if (std::any_of(values.cbegin(), values.cend(), [](double v) { return std::isnan(v); }))
            return {};
        const auto ends = std::minmax_element(values.cbegin(), values.cend());
        return rounded(*ends.first, *ends.second, a.maybeUndefined || b.maybeUndefined, a.continuous && b.continuous);
    }
    const int exponent = int(b.low);
    if (exponent <= 0 && a.low <= 0 && a.high >= 0)
        return a.constant() ? empty() : Range{-infinity, infinity, true, false, true};
    if (exponent == 0)
        return {1, 1, a.maybeUndefined, a.continuous, true};
    if (exponent % 2 == 0)
        a = absolute(a);
    const double left = std::pow(a.low, exponent);
    const double right = std::pow(a.high, exponent);
    Range out = rounded(std::min(left, right), std::max(left, right), a.maybeUndefined, a.continuous);
    if (exponent % 2 == 0 && a.low == 0)
        out.low = 0;
    return out;
}

} // namespace

PlotLogic::Possibilities PlotRestrictionRange::Range::states() const
{
    using State = PlotLogic::State;
    return (low < 0 ? PlotLogic::bit(State::Below) : 0) | (low <= 0 && high >= 0 ? PlotLogic::bit(State::On) : 0)
        | (high > 0 ? PlotLogic::bit(State::Above) : 0) | (maybeUndefined ? PlotLogic::bit(State::Undefined) : 0);
}

PlotRestrictionRange::PlotRestrictionRange(char angleUnit)
    : m_nodes{{Op::Parameter, -1, -1, {}, Affine{1, 0}}}
    , m_toRadians(2 * pi / PlotParametric::fullTurn(angleUnit).upper)
    , m_complex(Settings::instance()->complexNumbers)
{ }

int PlotRestrictionRange::constant(const Quantity& quantity)
{
    if (m_nodes.size() >= maxInstructions)
        return -1;
    const double v = PlotSampler::valueOf(quantity);
    if (!std::isfinite(v) || !quantity.unitlessReal()) {
        // Units and values beyond double range still go through the point
        // evaluator. They cannot certify the range of an expression.
        return -1;
    }
    const HNumber& exact = *quantity.unitlessReal();
    const HNumber represented = PlotParametric::number(v);
    const Range range{exact < represented ? below(v) : v, exact > represented ? above(v) : v,
                      false, true, true};
    m_nodes.append({Op::Constant, -1, -1, range, Affine{0, v}, exact});
    return int(m_nodes.size() - 1);
}

int PlotRestrictionRange::undefined()
{
    if (m_nodes.size() >= maxInstructions)
        return -1;
    m_nodes.append({Op::Constant, -1, -1, empty()});
    return int(m_nodes.size() - 1);
}

int PlotRestrictionRange::add(Op op, int left, int right)
{
    if (left < 0 || m_nodes.size() >= maxInstructions)
        return -1;
    const auto& a = m_nodes.at(left).line;
    const auto b = right >= 0 ? m_nodes.at(right).line : std::nullopt;
    std::optional<Affine> line;
    if (a && op == Op::Negate) {
        line = Affine{-a->slope, -a->offset};
    } else if (a && b) {
        if (op == Op::Add || op == Op::Subtract) {
            const double sign = op == Op::Add ? 1 : -1;
            line = Affine{a->slope + sign * b->slope, a->offset + sign * b->offset};
        } else if (op == Op::Multiply && (a->slope == 0 || b->slope == 0)) {
            line = Affine{a->slope * b->offset + b->slope * a->offset, a->offset * b->offset};
        } else if (op == Op::Divide && b->slope == 0 && b->offset != 0) {
            line = Affine{a->slope / b->offset, a->offset / b->offset};
        }
    }
    m_nodes.append({op, left, right, {}, line});
    return int(m_nodes.size() - 1);
}

int PlotRestrictionRange::compile(const Evaluator& evaluator)
{
    const auto program = evaluator.compiledExpression();
    return program ? compile(evaluator, *program, {}, 0) : -1;
}

int PlotRestrictionRange::compile(const Evaluator& evaluator, const Evaluator::CompiledExpression& program,
                                  const QHash<QString, int>& arguments, int depth)
{
    if (program.instructions.size() > maxInstructions || depth > maxCallDepth)
        return -1;
    struct Entry { int node; QString name; };
    QVector<Entry> stack;
    for (const Opcode& instruction : program.instructions) {
        switch (instruction.type) {
        case Opcode::Load:
            stack.append(Entry{constant(program.constants.at(instruction.index)), {}});
            break;
        case Opcode::Ref: {
            const QString& name = program.identifiers.at(instruction.index);
            const auto arg = arguments.constFind(name);
            const int node = arg != arguments.constEnd() ? *arg : name == PlotParametric::parameterName() ? 0
                : evaluator.hasVariable(name) ? constant(evaluator.getVariable(name).value()) : -1;
            stack.append({node, node >= 0 || arg != arguments.constEnd() || evaluator.hasVariable(name)
                                       ? QString() : name});
            break;
        }
        case Opcode::Function: {
            const int size = int(instruction.index);
            if (size < 0 || stack.size() <= size)
                return -1;
            QVector<int> args(size);
            for (int k = size - 1; k >= 0; --k)
                args[k] = stack.takeLast().node;
            const QString name = stack.takeLast().name;
            stack.append(Entry{call(evaluator, name, args, depth), {}});
            break;
        }
        case Opcode::Neg:
            if (stack.isEmpty())
                return -1;
            stack.last() = {add(Op::Negate, stack.last().node), {}};
            break;
        case Opcode::Add:
        case Opcode::Sub:
        case Opcode::Mul:
        case Opcode::Div:
        case Opcode::Pow: {
            if (stack.size() < 2)
                return -1;
            const int b = stack.takeLast().node;
            const int a = stack.takeLast().node;
            const Op op = instruction.type == Opcode::Add ? Op::Add : instruction.type == Opcode::Sub ? Op::Subtract
                : instruction.type == Opcode::Mul ? Op::Multiply : instruction.type == Opcode::Div ? Op::Divide
                : Op::Power;
            stack.append(Entry{a >= 0 && b >= 0 ? add(op, a, b) : -1, {}});
            break;
        }
        default:
            return -1;
        }
    }
    return stack.size() == 1 ? stack.first().node : -1;
}

int PlotRestrictionRange::call(const Evaluator& evaluator, const QString& name, const QVector<int>& args, int depth)
{
    if (args.contains(-1))
        return -1;
    const Function* function = FunctionRepo::instance()->find(name);
    if (!function) {
        const UserFunction* user = evaluator.symbolContext().functions().get(name);
        if (!user || user->usesBareUnits || user->arguments().size() != args.size())
            return -1;
        QHash<QString, int> bindings;
        const QStringList names = user->arguments();
        for (qsizetype k = 0; k < args.size(); ++k)
            bindings.insert(names.at(k), args.at(k));
        return compile(evaluator, {user->opcodes, user->constants, user->identifiers}, bindings, depth + 1);
    }
    const QString& id = function->identifier();
    static const QHash<QString, Op> unary{
        {QStringLiteral("abs"), Op::Abs}, {QStringLiteral("sqrt"), Op::Sqrt}, {QStringLiteral("cbrt"), Op::Cbrt},
        {QStringLiteral("exp"), Op::Exp}, {QStringLiteral("ln"), Op::Ln}, {QStringLiteral("log2"), Op::Log2},
        {QStringLiteral("log10"), Op::Log10}, {QStringLiteral("sin"), Op::Sin}, {QStringLiteral("cos"), Op::Cos},
        {QStringLiteral("tan"), Op::Tan}, {QStringLiteral("arcsin"), Op::Asin}, {QStringLiteral("arccos"), Op::Acos},
        {QStringLiteral("arctan"), Op::Atan}, {QStringLiteral("floor"), Op::Floor}, {QStringLiteral("ceil"), Op::Ceil},
        {QStringLiteral("int"), Op::Trunc}, {QStringLiteral("trunc"), Op::Trunc}, {QStringLiteral("round"), Op::Round},
        {QStringLiteral("roundeven"), Op::RoundEven}, {QStringLiteral("frac"), Op::Frac}, {QStringLiteral("sgn"), Op::Sign},
        {QStringLiteral("erf"), Op::Erf}, {QStringLiteral("erfc"), Op::Erfc}
    };
    if (args.size() == 1) {
        const auto op = unary.constFind(id);
        if (op != unary.constEnd())
            return add(*op, args.first());
        if (id == QLatin1String("cot") || id == QLatin1String("sec") || id == QLatin1String("csc")) {
            const int argument = args.first();
            const int numerator = id == QLatin1String("cot") ? add(Op::Cos, argument) : constant(Quantity(1));
            const int denominator = add(id == QLatin1String("sec") ? Op::Cos : Op::Sin, argument);
            return numerator >= 0 && denominator >= 0 ? add(Op::Divide, numerator, denominator) : -1;
        }
    }
    if (!args.isEmpty() && (id == QLatin1String("min") || id == QLatin1String("max"))) {
        int result = args.first();
        for (qsizetype k = 1; k < args.size(); ++k)
            result = add(id == QLatin1String("min") ? Op::Min : Op::Max, result, args.at(k));
        return result;
    }
    return -1;
}

PlotRestrictionRange::Range PlotRestrictionRange::value(int index) const
{
    return index >= 0 ? m_values.at(index) : Range{};
}

PlotRestrictionRange::Range PlotRestrictionRange::apply(const Node& node) const
{
    const Range a = value(node.left);
    const Range b = value(node.right);
    if (node.op == Op::Constant)
        return node.value;
    if (a.maybeComplex || b.maybeComplex) {
        // A non-real intermediate may become real again. Until the real
        // range can be isolated, this operation cannot decide membership.
        return {};
    }
    if (a.empty() || (node.right >= 0 && b.empty()))
        return empty();
    if (!a.known || (node.right >= 0 && !b.known))
        return {};
    const bool undef = a.maybeUndefined || (node.right >= 0 && b.maybeUndefined);
    const bool smooth = a.continuous && (node.right < 0 || b.continuous);
    switch (node.op) {
    case Op::Parameter:
    case Op::Constant:
        break;
    case Op::Add:
        return rounded(a.low + b.low, a.high + b.high, undef, smooth);
    case Op::Subtract:
        return difference(node.left, node.right);
    case Op::Negate:
        return {-a.high, -a.low, undef, smooth, true};
    case Op::Multiply:
    case Op::Divide: {
        if (node.op == Op::Divide && b.low <= 0 && b.high >= 0)
            return b.constant() ? empty() : Range{-infinity, infinity, true, false, true};
        if (node.op == Op::Multiply && node.left == node.right)
            return power(a, fixed(2));
        if (node.op == Op::Multiply && ((a.constant() && a.low == 0) || (b.constant() && b.low == 0)))
            return {0, 0, undef, smooth, true};
        const auto combine = [divide = node.op == Op::Divide](double x, double y) {
            return divide ? x / y : x * y;
        };
        const std::array values{combine(a.low, b.low), combine(a.low, b.high),
                                combine(a.high, b.low), combine(a.high, b.high)};
        if (std::any_of(values.cbegin(), values.cend(), [](double v) { return std::isnan(v); }))
            return {};
        const auto ends = std::minmax_element(values.cbegin(), values.cend());
        return rounded(*ends.first, *ends.second, undef, smooth);
    }
    case Op::Power:
        return power(a, b);
    case Op::Abs:
        return absolute(a);
    case Op::Sqrt:
        if (a.high < 0)
            return empty(m_complex);
        return {a.low <= 0 ? 0 : below(std::sqrt(a.low)), above(std::sqrt(a.high)),
                undef || a.low < 0, smooth && a.low >= 0, true, m_complex && a.low < 0};
    case Op::Cbrt:
        return increasing(a, [](double v) { return std::cbrt(v); });
    case Op::Exp:
        return increasing(a, [](double v) { return std::exp(v); });
    case Op::Ln:
    case Op::Log2:
    case Op::Log10: {
        if (a.high <= 0)
            return empty(m_complex && a.low < 0);
        const auto log = [op = node.op](double v) {
            return op == Op::Ln ? std::log(v) : op == Op::Log2 ? std::log2(v) : std::log10(v);
        };
        return {a.low <= 0 ? -infinity : below(log(a.low)), above(log(a.high)),
                undef || a.low <= 0, smooth && a.low > 0, true, m_complex && a.low < 0};
    }
    case Op::Sin:
    case Op::Cos:
        return wave(a, m_toRadians, node.op == Op::Cos);
    case Op::Tan: {
        const double low = below(a.low * m_toRadians);
        const double high = above(a.high * m_toRadians);
        if (!std::isfinite(low) || !std::isfinite(high) || std::max(std::abs(low), std::abs(high)) > 1e10
            || containsPhase(low, high, pi / 2, pi)) {
            return {-infinity, infinity, true, false, true};
        }
        const double slack = 4 * std::numeric_limits<double>::epsilon() * std::max({1.0, std::abs(low), std::abs(high)});
        if (containsPhase(low - slack, high + slack, pi / 2, pi))
            return {-infinity, infinity, true, false, true};
        return rounded(std::tan(low - slack), std::tan(high + slack), undef, smooth);
    }
    case Op::Asin:
    case Op::Acos: {
        if (a.low > 1 || a.high < -1)
            return empty(m_complex);
        const double low = std::max(-1.0, a.low);
        const double high = std::min(1.0, a.high);
        const bool real = a.low >= -1 && a.high <= 1;
        Range out = node.op == Op::Asin
            ? rounded(std::asin(low) / m_toRadians, std::asin(high) / m_toRadians, undef || !real, smooth && real)
            : rounded(std::acos(high) / m_toRadians, std::acos(low) / m_toRadians, undef || !real, smooth && real);
        out.maybeComplex = m_complex && !real;
        return out;
    }
    case Op::Atan:
        return increasing(a, [&](double v) { return std::atan(v) / m_toRadians; });
    case Op::Floor:
    case Op::Ceil:
    case Op::Trunc:
    case Op::Round:
    case Op::RoundEven:
    case Op::Sign: {
        const auto snap = [op = node.op](double v) {
            switch (op) {
            case Op::Floor: return std::floor(v);
            case Op::Ceil: return std::ceil(v);
            case Op::Trunc: return std::trunc(v);
            case Op::Round: return std::round(v);
            case Op::RoundEven: {
                const double base = std::floor(v);
                const double fraction = v - base;
                return fraction == 0.5 ? base + (std::fmod(base, 2.0) != 0) : std::round(v);
            }
            default: return v < 0 ? -1.0 : v > 0 ? 1.0 : 0.0;
            }
        };
        const double low = snap(a.low);
        const double high = snap(a.high);
        return {low, high, undef, smooth && low == high, true};
    }
    case Op::Frac: {
        const double low = std::trunc(a.low);
        const double high = std::trunc(a.high);
        if (low == high && std::isfinite(low))
            return rounded(a.low - low, a.high - high, undef, smooth);
        return {-1, 1, undef, false, true};
    }
    case Op::Min:
        return {std::min(a.low, b.low), std::min(a.high, b.high), undef, smooth, true};
    case Op::Max:
        return {std::max(a.low, b.low), std::max(a.high, b.high), undef, smooth, true};
    case Op::Erf:
        return increasing(a, [](double v) { return std::erf(v); });
    case Op::Erfc:
        return rounded(std::erfc(a.high), std::erfc(a.low), undef, smooth);
    }
    return {};
}

void PlotRestrictionRange::evaluate(double first, double last)
{
    m_values.resize(m_nodes.size());
    m_values[0] = {first, last, false, true, true};
    for (qsizetype k = 1; k < m_nodes.size(); ++k)
        m_values[k] = apply(m_nodes.at(k));
}

PlotRestrictionRange::Range PlotRestrictionRange::difference(int left, int right) const
{
    const Range a = value(left);
    const Range b = value(right);
    if (a.empty() || b.empty())
        return empty();
    if (!a.known || !b.known)
        return {};
    const bool undef = a.maybeUndefined || b.maybeUndefined;
    const bool continuous = a.continuous && b.continuous;
    if (left == right || (a.constant() && b.constant() && a.low == b.low))
        return {0, 0, undef, continuous, true};
    Range out = rounded(a.low - b.high, a.high - b.low, undef, continuous);
    // Keep an exact zero bound where the operand ranges meet. In particular
    // ranges for squares and absolute values may reach zero from above.
    if (a.low == b.high)
        out.low = 0;
    if (a.high == b.low)
        out.high = 0;
    return out;
}

bool PlotRestrictionRange::appendAffine(QVector<double>& hints, Affine line, double target,
                                       double first, double last) const
{
    if (line.slope == 0)
        return false;
    const double t = (target - line.offset) / line.slope;
    if (std::isfinite(t) && t >= below(first) && t <= above(last)) {
        hints.append(std::clamp(t, first, last));
        return true;
    }
    return false;
}

void PlotRestrictionRange::appendHints(QVector<double>& hints, int expression, double target,
                                      double first, double last, int depth) const
{
    if (expression < 0 || depth > maxCallDepth || hints.size() >= 16)
        return;
    const Node& n = m_nodes.at(expression);
    if (n.line) {
        appendAffine(hints, *n.line, target, first, last);
    } else if (n.op == Op::Sqrt && target >= 0) {
        appendHints(hints, n.left, target * target, first, last, depth + 1);
    } else if (target == 0 && (n.op == Op::Abs || (n.op == Op::Power && value(n.right).low > 0))) {
        appendHints(hints, n.left, 0, first, last, depth + 1);
    } else if (target == 0 && n.op == Op::Multiply) {
        appendHints(hints, n.left, 0, first, last, depth + 1);
        appendHints(hints, n.right, 0, first, last, depth + 1);
    } else if (n.op == Op::Min || n.op == Op::Max) {
        appendHints(hints, n.left, target, first, last, depth + 1);
        appendHints(hints, n.right, target, first, last, depth + 1);
    } else if ((n.op == Op::Sin || n.op == Op::Cos || n.op == Op::Tan)
               && (target == 0 || ((target == 1 || target == -1) && n.op != Op::Tan))) {
        const auto line = m_nodes.at(n.left).line;
        if (!line || line->slope == 0)
            return;
        const double phase = n.op == Op::Sin ? std::asin(target) : n.op == Op::Cos ? std::acos(target) : 0;
        const double period = target == 0 ? pi : 2 * pi;
        const double at = std::fma(line->slope, first / 2 + last / 2, line->offset) * m_toRadians;
        const double cycle = std::round((at - phase) / period);
        for (int i = -1; i <= 1; ++i)
            appendAffine(hints, *line, std::fma(cycle + i, period, phase) / m_toRadians, first, last);
    }
}

QVector<double> PlotRestrictionRange::rootHints(int left, int right, double first, double last) const
{
    QVector<double> hints;
    if (left < 0 || right < 0)
        return hints;
    const auto a = m_nodes.at(left).line;
    const auto b = m_nodes.at(right).line;
    if (a && b) {
        appendAffine(hints, {a->slope - b->slope, a->offset - b->offset}, 0, first, last);
    } else if (b && b->slope == 0) {
        appendHints(hints, left, b->offset, first, last);
    } else if (a && a->slope == 0) {
        appendHints(hints, right, a->offset, first, last);
    }
    return hints;
}

bool PlotRestrictionRange::uniqueWaveRoot(int left, int right) const
{
    const auto unique = [this](int wave, int constant) {
        const Node& n = m_nodes.at(wave);
        const auto& target = m_nodes.at(constant).exact;
        if ((n.op != Op::Sin && n.op != Op::Cos) || !target
            || (*target != HNumber(0) && *target != HNumber(1) && *target != HNumber(-1))) {
            return false;
        }
        const auto& line = m_nodes.at(n.left).line;
        const Range input = value(n.left);
        // Consecutive roots are at least half a turn apart. Leave margin
        // for the conversion to radians at both ends.
        return line && std::isfinite(line->slope) && line->slope != 0 && std::isfinite(line->offset)
            && input.continuous && !input.maybeUndefined
            && (input.high - input.low) * m_toRadians < pi / 2;
    };
    return left >= 0 && right >= 0 && (unique(left, right) || unique(right, left));
}

HNumber PlotRestrictionRange::linearAt(int expression, const HNumber& t) const
{
    QVector<HNumber> values(expression + 1, HMath::nan());
    values[0] = t;
    for (int k = 1; k <= expression; ++k) {
        const Node& n = m_nodes.at(k);
        if (!n.line)
            continue;
        if (n.exact) {
            values[k] = *n.exact;
            continue;
        }
        const HNumber& a = values.at(n.left);
        if (n.op == Op::Negate) {
            values[k] = -a;
            continue;
        }
        const HNumber& b = values.at(n.right);
        switch (n.op) {
        case Op::Add: values[k] = a + b; break;
        case Op::Subtract: values[k] = a - b; break;
        case Op::Multiply: values[k] = a * b; break;
        case Op::Divide: values[k] = a / b; break;
        default: break;
        }
    }
    return values.last();
}

QVector<HNumber> PlotRestrictionRange::jumpHints(int operand, double first, double last) const
{
    if (operand < 0)
        return {};
    const Node& n = m_nodes.at(operand);
    switch (n.op) {
    case Op::Floor: case Op::Ceil: case Op::Trunc: case Op::Round: case Op::RoundEven:
    case Op::Frac: case Op::Sign: case Op::Sqrt:
        break;
    default:
        return {};
    }
    const auto& line = m_nodes.at(n.left).line;
    if (!line || line->slope == 0)
        return {};
    const double center = std::fma(first / 2 + last / 2, line->slope, line->offset);
    if (!std::isfinite(center))
        return {};
    const double shift = n.op == Op::Round || n.op == Op::RoundEven ? 0.5 : 0;
    const bool atZero = n.op == Op::Sign || n.op == Op::Sqrt;
    const double knot = atZero ? 0 : std::round(center - shift) + shift;
    QVector<HNumber> points;
    QVector<double> hints;
    for (double value : {knot - 1, knot, knot + 1}) {
        if (atZero && value != 0)
            continue;
        if (!appendAffine(hints, *line, value, first, last))
            continue;
        const HNumber offset = linearAt(n.left, HNumber(0));
        const HNumber slope = linearAt(n.left, HNumber(1)) - offset;
        if (slope.isNan() || slope.isZero())
            continue;
        const HNumber target = PlotParametric::number(value);
        const HNumber t = (target - offset) / slope;
        // A rounded parameter on the far side of the jump cannot tell
        // which value the calculator gives at the jump itself.
        if (linearAt(n.left, t) == target)
            points.append(t);
    }
    return points;
}
