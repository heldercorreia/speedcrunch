// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/evaluator/factorizereader.h"

#include "base/mathdsl.h"
#include "base/regexpatterns.h"
#include "base/unicodechars.h"
#include "core/evaluator/evaluator.h"
#include "core/evaluator/factorizefields.h"
#include "core/evaluator/functions.h"
#include "core/evaluator/rootof.h"
#include "core/format/polynomialtext.h"
#include "math/algebra/factoredform.h"
#include "math/algebra/integerfactorization.h"
#include "math/floatnum/floatconfig.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>

using Algebra::BigInt;
using Algebra::BigRational;
using Algebra::MPoly;
namespace MPolys = Algebra::MPolys;

namespace {

class Text {
    Q_DECLARE_TR_FUNCTIONS(Factorize)
};

using FactorizeReader::Failure;
using FactorizeReader::Kind;
using FactorizeReader::Span;
using FactorizeReader::Variables;

// Limits that keep a typed power such as (x+1)^100000 from using all memory.
constexpr int MaxDegree = 2000;
constexpr std::size_t MaxTerms = 20000;
constexpr std::size_t MaxCoefficientBits = 16 * Algebra::IntegerFactorizer::MaxBits;

[[noreturn]] void tooLarge()
{
    throw Failure{Text::tr("the input is too large to factorize")};
}

std::optional<BigRational> exactLiteral(QString text)
{
    text.remove(QLatin1Char(' '));
    text.remove(QLatin1Char('_'));
    const auto prefixMatch = RegExpPatterns::prefixedIntegerLiteral().match(text);
    if (prefixMatch.hasMatch()) {
        const QChar base = prefixMatch.captured(1).at(0).toLower();
        const QString digits = base == QLatin1Char('d')
            ? prefixMatch.captured(2) : QStringLiteral("0") + base + prefixMatch.captured(2);
        BigInt value;
        if (!BigInt::fromString(digits.toStdString(), &value))
            return std::nullopt;
        return BigRational(value);
    }
    const auto match = RegExpPatterns::exactDecimalLiteral().match(text);
    if (!match.hasMatch())
        return std::nullopt;
    const QString integerDigits = match.captured(1);
    const QString fractionDigits = match.captured(2);
    if (integerDigits.isEmpty() && fractionDigits.isEmpty())
        return std::nullopt;
    const int exponent = match.captured(3).isEmpty() ? 0 : match.captured(3).toInt();
    const long long scale = static_cast<long long>(exponent) - fractionDigits.size();
    if (scale > static_cast<long long>(MaxCoefficientBits) / 3 || scale < -static_cast<long long>(MaxCoefficientBits) / 3)
        tooLarge();
    BigInt mantissa;
    if (!BigInt::fromString(QString(integerDigits + fractionDigits).toStdString(), &mantissa))
        mantissa = 0;
    const BigInt power = pow(BigInt(10), unsigned(scale < 0 ? -scale : scale));
    return scale < 0 ? BigRational(mantissa, power) : BigRational(mantissa * power);
}

void checkSize(const MPoly& p)
{
    if (p.termCount() > MaxTerms)
        tooLarge();
    for (const auto& [monomial, coefficient] : p.terms()) {
        for (std::uint16_t e : monomial) {
            if (e > MaxDegree)
                tooLarge();
        }
        if (coefficient.numerator().bitLength() > MaxCoefficientBits
            || coefficient.denominator().bitLength() > MaxCoefficientBits)
            tooLarge();
    }
}

// Exact value of a constant without variables or constants such as i.
std::optional<BigRational> rationalValue(const MPoly& p)
{
    if (!p.isConstant())
        return std::nullopt;
    return p.constant();
}

constexpr int MaxRootIndex = 1000;

std::complex<long double> toComplex(const BigRational& value)
{
    return {static_cast<long double>(value.toDouble()), 0};
}

QString rootName(const BigInt& base, int index)
{
    const QString radicand = QString::fromStdString(base.toString());
    if (index == 2)
        return QStringLiteral("sqrt(%1)").arg(radicand);
    if (index == 3)
        return QStringLiteral("cbrt(%1)").arg(radicand);
    return QStringLiteral("root(%1;%2)").arg(index).arg(radicand);
}

// The radical variable with the largest index for each base.
std::map<BigInt, int> finestRadicals(const Variables& variables)
{
    std::map<BigInt, int> result;
    for (int v = 0; v < variables.kinds.size(); ++v) {
        if (variables.kinds.at(v) != Kind::Radical)
            continue;
        const auto it = result.find(variables.atoms.at(v).base);
        if (it == result.end() || variables.atoms.at(it->second).index < variables.atoms.at(v).index)
            result[variables.atoms.at(v).base] = v;
    }
    return result;
}

// Applies i^2 = -1 and (p^(1/N))^N = p, and writes every radical of a base
// with the variable of the largest index.
MPoly reduce(const MPoly& p, const Variables& variables)
{
    bool needed = false;
    for (int v = 0; v < variables.kinds.size() && !needed; ++v) {
        const Kind kind = variables.kinds.at(v);
        needed = (kind == Kind::ImaginaryUnit || kind == Kind::Radical) && p.dependsOn(v);
    }
    if (!needed)
        return p;
    const std::map<BigInt, int> finest = finestRadicals(variables);
    MPoly result;
    for (const auto& [monomial, coefficient] : p.terms()) {
        Algebra::Monomial reducedMonomial = monomial;
        BigRational reducedCoefficient = coefficient;
        std::map<BigInt, long long> totals;
        for (int v = 0; v < int(monomial.size()); ++v) {
            const int e = MPolys::exponent(monomial, v);
            if (e == 0 || v >= variables.kinds.size())
                continue;
            if (variables.kinds.at(v) == Kind::ImaginaryUnit) {
                if ((e / 2) % 2)
                    reducedCoefficient = -reducedCoefficient;
                reducedMonomial = MPolys::withExponent(reducedMonomial, v, e % 2);
            } else if (variables.kinds.at(v) == Kind::Radical) {
                const Variables::Atom& atom = variables.atoms.at(v);
                const int n = variables.atoms.at(finest.at(atom.base)).index;
                totals[atom.base] += static_cast<long long>(e) * (n / atom.index);
                reducedMonomial = MPolys::withExponent(reducedMonomial, v, 0);
            }
        }
        for (const auto& [base, total] : totals) {
            const int v = finest.at(base);
            const long long n = variables.atoms.at(v).index;
            reducedCoefficient *= pow(BigRational(base), int(total / n));
            reducedMonomial = MPolys::withExponent(reducedMonomial, v, int(total % n));
        }
        result.addTerm(MPolys::trimmed(reducedMonomial), reducedCoefficient);
    }
    return result;
}

// The value of a polynomial that has only numbers.
std::complex<long double> numericValue(const MPoly& p, const Variables& variables)
{
    std::complex<long double> result = 0;
    for (const auto& [monomial, coefficient] : p.terms()) {
        std::complex<long double> term = toComplex(coefficient);
        for (int v = 0; v < int(monomial.size()); ++v) {
            const int e = MPolys::exponent(monomial, v);
            if (e)
                term *= std::pow(variables.atoms.at(v).value, e);
        }
        result += term;
    }
    return result;
}

class Reader {
public:
    Reader(const FactorizeReader::Context& context, Variables& variables)
        : m_context(context)
        , m_variables(variables)
    {
    }

    struct Item {
        int start;
        std::optional<MPoly> value;
        // A function name, or the name that has no value.
        QString name;
    };

    MPoly read(Span span)
    {
        QVector<Item> stack;
        const QVector<Opcode>& opcodes = m_context.opcodes;
        for (int pc = span.first; pc < span.end; ++pc) {
            const Opcode& opcode = opcodes.at(pc);
            const int count = opcode.operandCount();
            if (count < 0 || count > stack.size())
                throw Failure{Text::tr("invalid expression")};
            const int start = count ? stack.at(stack.size() - count).start : pc;
            auto take = [&]() -> MPoly {
                Item item = stack.takeLast();
                if (!item.value)
                    throw Failure{Text::tr("%1 is not a number").arg(item.name.toHtmlEscaped())};
                return *item.value;
            };
            switch (opcode.type) {
            case Opcode::Nop:
            case Opcode::SummationTerm:
                break;
            case Opcode::Factor: {
                // factor(factor(p)) is factor(p).
                const int close = FactorizeReader::callEnd(m_context, pc);
                const QVector<Span> inner = FactorizeReader::arguments(m_context, pc + 1, close);
                if (inner.isEmpty())
                    throw Failure{Text::tr("invalid expression")};
                stack.append({pc, read(inner.first()), {}});
                pc = close;
                break;
            }
            case Opcode::RootOf: {
                const int close = FactorizeReader::callEnd(m_context, pc);
                const QVector<Span> inner = FactorizeReader::arguments(m_context, pc + 1, close);
                if (inner.size() != 2)
                    throw Failure{{EvaluationError::Kind::WrongArgumentCount, Text::tr("wrong number of arguments")}};
                FactorizeReader::Context context = m_context;
                context.namesAreSymbols = true;
                context.variable.clear();
                Variables variables;
                const MPoly polynomial = Reader(context, variables).read(inner.at(0));
                Variables indexVariables;
                const MPoly index = Reader(context, indexVariables).read(inner.at(1));
                stack.append({pc, rootOf(polynomial, variables, index), {}});
                pc = close;
                break;
            }
            case Opcode::Diff:
            case Opcode::Integrate:
            case Opcode::Limit: {
                const int close = FactorizeReader::callEnd(m_context, pc);
                stack.append({pc, numericSpan({pc, close + 1}), {}});
                pc = close;
                break;
            }
            case Opcode::Load: {
                const Quantity value = m_context.constants.value(int(opcode.index));
                std::optional<BigRational> exact;
                if (!opcode.text.isEmpty())
                    exact = exactLiteral(opcode.text);
                if (!exact)
                    exact = FactorizeReader::exactNumber(value);
                if (!exact)
                    throw Failure{Text::tr("the number %1 is not exact").arg(opcode.text.toHtmlEscaped())};
                stack.append({pc, MPoly(*exact), {}});
                break;
            }
            case Opcode::Ref:
                stack.append(reference(pc, m_context.identifiers.value(int(opcode.index)),
                                       opcode.text == QString(MathDsl::VariablePrefix)));
                break;
            case Opcode::UnitRef: {
                // A name such as b or m is a variable here, as in diff().
                const QString name = m_context.identifiers.value(int(opcode.index));
                stack.append({pc, MPoly::variable(m_variables.index(name, Kind::Symbol)), {}});
                break;
            }
            case Opcode::Unit: {
                const MPoly unit = take();
                const MPoly amount = take();
                stack.append({start, binary(Opcode::Mul, amount, unit), {}});
                break;
            }
            case Opcode::DivUnit: {
                const MPoly unit = take();
                MPoly divisor = binary(Opcode::Mul, take(), unit);
                if (opcode.index)
                    divisor = -divisor;
                const MPoly numerator = take();
                stack.append({start, binary(Opcode::Div, numerator, divisor), {}});
                break;
            }
            case Opcode::Conv:
                throw Failure{Text::tr("unit conversions are not supported")};
            case Opcode::Neg:
                stack.append({start, -take(), {}});
                break;
            case Opcode::Percent:
                stack.append({start, take().scaled(BigRational(BigInt(1), BigInt(100))), {}});
                break;
            case Opcode::Fact: {
                const auto value = rationalValue(take());
                if (!value || !value->isInteger() || value->isNegative() || *value > BigRational(5000))
                    throw Failure{Text::tr("the factorial needs a whole number from 0 to 5000")};
                BigInt product = 1;
                for (long long k = 2; k <= value->numerator().toInt64(); ++k)
                    product.mulSmallInPlace(BigInt::Limb(k));
                stack.append({start, MPoly(BigRational(product)), {}});
                break;
            }
            case Opcode::Add:
            case Opcode::Sub:
            case Opcode::Mul:
            case Opcode::Div:
            case Opcode::Pow:
            case Opcode::IntDiv:
            case Opcode::Modulo: {
                const MPoly right = take();
                const MPoly left = take();
                stack.append({start, binary(opcode.type, left, right), {}});
                break;
            }
            case Opcode::Function: {
                const int first = stack.at(stack.size() - count).start;
                const QString callee = stack.at(stack.size() - count).name;
                for (int k = stack.size() - count + 1; k < stack.size(); ++k) {
                    if (stack.at(k).value && hasSymbols(*stack.at(k).value))
                        throw Failure{Text::tr("%1() of a variable is not a polynomial").arg(callee.toHtmlEscaped())};
                }
                const QString function = canonicalFunction(callee);
                if (isExactFunction(function)) {
                    QVector<MPoly> values;
                    for (int k = stack.size() - count + 1; k < stack.size(); ++k) {
                        if (!stack.at(k).value)
                            throw Failure{Text::tr("%1 is not a number").arg(stack.at(k).name.toHtmlEscaped())};
                        values.append(*stack.at(k).value);
                    }
                    stack.resize(stack.size() - count);
                    stack.append({first, applyFunction(function, values), {}});
                    break;
                }
                // Other functions: use the value of the call when it is exact.
                stack.resize(stack.size() - count);
                stack.append({first, numericSpan({first, pc + 1}), {}});
                break;
            }
            default:
                throw Failure{Text::tr("unsupported expression")};
            }
        }
        if (stack.size() != 1)
            throw Failure{Text::tr("invalid expression")};
        if (!stack.constLast().value)
            throw Failure{Text::tr("%1 is not a number").arg(stack.constLast().name.toHtmlEscaped())};
        return reduced(*stack.constLast().value);
    }

    // The factors of a product as written.
    QVector<FactorizeReader::Multiplicand> multiplicands(Span span)
    {
        const QVector<Opcode>& opcodes = m_context.opcodes;
        const Opcode& first = opcodes.at(span.first);
        const Opcode& last = opcodes.at(span.end - 1);
        if (first.type == Opcode::Factor && FactorizeReader::callEnd(m_context, span.first) == span.end - 1) {
            const QVector<Span> inner = FactorizeReader::arguments(m_context, span.first + 1, span.end - 1);
            if (!inner.isEmpty())
                return multiplicands(inner.first());
        }
        if (span.end == span.first + 1 && first.type == Opcode::Ref) {
            const QString name = m_context.identifiers.value(int(first.index));
            if (const auto stored = storedSymbolicText(name, first.text == QString(MathDsl::VariablePrefix)))
                return textMultiplicands(*stored);
        }
        const QVector<Span> operands = FactorizeReader::arguments(m_context, span.first, span.end - 1);
        if (last.type == Opcode::Mul && operands.size() == 2)
            return multiplicands(operands.at(0)) + multiplicands(operands.at(1));
        if (last.type == Opcode::Neg && operands.size() == 1)
            return QVector<FactorizeReader::Multiplicand>{{MPoly(-1), 1}} + multiplicands(operands.at(0));
        if (last.type == Opcode::Pow && operands.size() == 2) {
            const auto power = wholePower(read(operands.at(1)));
            if (power) {
                QVector<FactorizeReader::Multiplicand> result = multiplicands(operands.at(0));
                for (FactorizeReader::Multiplicand& part : result)
                    part.power *= *power;
                return result;
            }
        }
        return {{read(span), 1}};
    }

    // Applies i^2 = -1 and the powers of radicals.
    MPoly reduced(const MPoly& p) const
    {
        return reduce(p, m_variables);
    }

    bool hasSymbols(const MPoly& p) const
    {
        return !m_variables.occurring(p, Kind::Symbol).isEmpty();
    }

    // Live results have a deadline; reading a large power can be slow.
    void checkTime() const
    {
        if (m_context.evaluator.timeLimit().hasExpired())
            throw Algebra::WorkStopped{Algebra::StopReason::TimeLimit};
    }

    MPoly binary(Opcode::Type type, const MPoly& left, const MPoly& right)
    {
        checkTime();
        switch (type) {
        case Opcode::Add:
            return checked(reduced(left + right));
        case Opcode::Sub:
            return checked(reduced(left - right));
        case Opcode::Mul:
            if (left.termCount() * right.termCount() > MaxTerms * 4)
                tooLarge();
            return checked(reduced(left * right));
        case Opcode::Div:
            return checked(divide(left, right));
        case Opcode::IntDiv:
        case Opcode::Modulo: {
            const auto a = rationalValue(left);
            const auto b = rationalValue(right);
            if (!a || !b || !a->isInteger() || !b->isInteger())
                throw Failure{Text::tr("integer division needs whole numbers")};
            if (b->isZero())
                throw Failure{Text::tr("division by zero")};
            BigInt quotient;
            BigInt remainder;
            BigInt::floorDivMod(a->numerator(), b->numerator(), &quotient, &remainder);
            return MPoly(BigRational(type == Opcode::IntDiv ? quotient : remainder));
        }
        case Opcode::Pow:
            return power(left, right);
        default:
            throw Failure{Text::tr("unsupported expression")};
        }
    }

private:
    Item reference(int pc, const QString& name, bool explicitVariable)
    {
        if (explicitVariable)
            return {pc, symbol(name), {}};
        if (name == m_context.variable)
            return {pc, symbol(name), {}};
        if (m_context.namesAreSymbols) {
            if (FunctionRepo::instance()->find(name) || m_context.evaluator.hasUserFunction(name))
                return {pc, std::nullopt, name};
            if (const auto constant = constantVariable(name))
                return {pc, *constant, {}};
            return {pc, symbol(name), {}};
        }
        if (m_context.parameters) {
            const auto binding = m_context.parameters->constFind(name);
            if (binding != m_context.parameters->constEnd())
                return {pc, storedValue(name, binding.value()), {}};
        }
        if (FunctionRepo::instance()->find(name) || m_context.evaluator.hasUserFunction(name))
            return {pc, std::nullopt, name};
        if (const auto constant = constantVariable(name))
            return {pc, *constant, {}};
        if (name == QLatin1String("ans") || m_context.evaluator.hasVariable(name))
            return {pc, storedValue(name, m_context.evaluator.getVariable(name).value()), {}};
        if (name == QString(UnicodeChars::Infinity))
            throw Failure{Text::tr("infinity is not a number")};
        return {pc, symbol(name), {}};
    }

    MPoly symbol(const QString& name)
    {
        // √2 is one name, not a root; roots need parentheses.
        if (name.startsWith(UnicodeChars::SquareRoot) || name.startsWith(UnicodeChars::CubeRoot))
            throw Failure{Text::tr("%1 is not a valid name (write roots with parentheses)").arg(name.toHtmlEscaped())};
        return MPoly::variable(m_variables.index(name, Kind::Symbol));
    }

    std::optional<MPoly> constantVariable(const QString& name)
    {
        int v = -1;
        std::complex<long double> value;
        if (name == QLatin1String("i") || name == QLatin1String("j")) {
            v = m_variables.index(QStringLiteral("i"), Kind::ImaginaryUnit);
            value = {0, 1};
        } else if (name == QLatin1String("pi") || name == QString(UnicodeChars::Pi)) {
            v = m_variables.index(QString(UnicodeChars::Pi), Kind::Pi);
            value = {3.14159265358979323846264338327950288L, 0};
        } else if (name == QLatin1String("e") || name == QStringLiteral("ℯ")) {
            v = m_variables.index(QStringLiteral("e"), Kind::E);
            value = {2.71828182845904523536028747135266250L, 0};
        }
        if (v < 0)
            return std::nullopt;
        m_variables.atoms[v].value = value;
        return MPoly::variable(v);
    }

    // The text of a stored symbolic value that a name stands for.
    std::optional<QString> storedSymbolicText(const QString& name, bool explicitVariable)
    {
        if (explicitVariable || name == m_context.variable || m_context.namesAreSymbols)
            return std::nullopt;
        const Quantity* value = nullptr;
        Quantity stored;
        if (m_context.parameters) {
            const auto binding = m_context.parameters->constFind(name);
            if (binding != m_context.parameters->constEnd())
                value = &binding.value();
        }
        if (!value) {
            if (FunctionRepo::instance()->find(name) || m_context.evaluator.hasUserFunction(name)
                || constantVariable(name))
                return std::nullopt;
            if (name != QLatin1String("ans") && !m_context.evaluator.hasVariable(name))
                return std::nullopt;
            stored = m_context.evaluator.getVariable(name).value();
            value = &stored;
        }
        if (!value->isSymbolic() || value->isInfinite())
            return std::nullopt;
        return value->symbolicExpression();
    }

    static std::optional<int> wholePower(const MPoly& exponent)
    {
        const auto value = rationalValue(exponent);
        if (!value || !value->isInteger() || value->sign() <= 0 || *value > BigRational(MaxDegree))
            return std::nullopt;
        return int(value->numerator().toInt64());
    }

    // A variable for p^(1/m), as a power of the radical of p with the
    // largest index.
    MPoly radicalAtom(const BigInt& base, int m)
    {
        const std::map<BigInt, int> finest = finestRadicals(m_variables);
        const auto it = finest.find(base);
        int index = m;
        if (it != finest.end()) {
            const int n = m_variables.atoms.at(it->second).index;
            if (n % m == 0)
                return MPolys::power(MPoly::variable(it->second), unsigned(n / m));
            index = std::lcm(n, m);
            if (index > MaxRootIndex)
                tooLarge();
        }
        const int v = m_variables.index(rootName(base, index), Kind::Radical);
        Variables::Atom& atom = m_variables.atoms[v];
        atom.base = base;
        atom.index = index;
        atom.value = {std::exp2(static_cast<long double>(base.log2Abs()) / index), 0};
        return MPolys::power(MPoly::variable(v), unsigned(index / m));
    }

    // q^(1/n) for a rational q, exactly.
    MPoly radical(const BigRational& q, int n)
    {
        if (n < 1 || n > MaxRootIndex)
            throw Failure{Text::tr("the root index must be a whole number from 1 to %1").arg(MaxRootIndex)};
        if (q.isZero() || n == 1)
            return MPoly(q);
        if (q.isNegative()) {
            if (n % 2)
                return -radical(-q, n);
            if (n == 2) {
                const MPoly unit = *constantVariable(QStringLiteral("i"));
                return reduced(unit * radical(-q, 2));
            }
            throw Failure{Text::tr("even roots of negative numbers are not supported")};
        }
        Algebra::WorkControl control = Algebra::WorkControl().withTimeLimit(std::chrono::milliseconds(500));
        BigRational coefficient = 1;
        MPoly result(1);
        for (int part = 0; part < 2; ++part) {
            const BigInt& number = part == 0 ? q.numerator() : q.denominator();
            if (number.isOne())
                continue;
            const Algebra::IntegerFactorization factorization = Algebra::IntegerFactorizer::factorize(number, control);
            for (const Algebra::PrimePower& power : factorization.factors) {
                // p^(e/n) = p^w * p^(r/n) with 0 <= r < n.
                const long long e = part == 0 ? power.exponent : -power.exponent;
                long long whole = e / n;
                long long rest = e % n;
                if (rest < 0) {
                    rest += n;
                    --whole;
                }
                coefficient *= pow(BigRational(power.base), int(whole));
                if (rest) {
                    const int g = std::gcd(int(rest), n);
                    result = reduced(result * MPolys::power(radicalAtom(power.base, n / g), unsigned(rest / g)));
                }
            }
        }
        return result.scaled(coefficient);
    }

    MPoly named(const QString& text, std::complex<long double> value)
    {
        const int v = m_variables.index(text, Kind::Named);
        m_variables.atoms[v].value = value;
        return MPoly::variable(v);
    }

    QString text(const MPoly& p) const
    {
        return PolynomialText::polynomial(p, m_variables.names);
    }

    static QString canonicalFunction(const QString& name)
    {
        const Function* function = FunctionRepo::instance()->find(name);
        return function ? function->identifier() : QString();
    }

    static bool isExactFunction(const QString& name)
    {
        static const QStringList names{QStringLiteral("sqrt"), QStringLiteral("cbrt"), QStringLiteral("root"),
                                       QStringLiteral("real"), QStringLiteral("imag"), QStringLiteral("abs"),
                                       QStringLiteral("conj")};
        return names.contains(name);
    }

    bool isRealNumber(const MPoly& p) const
    {
        for (int v : m_variables.numbers(p)) {
            if (m_variables.kinds.at(v) == Kind::ImaginaryUnit
                || (m_variables.kinds.at(v) == Kind::Named && m_variables.atoms.at(v).value.imag() != 0))
                return false;
        }
        return true;
    }

    // The part with an even or an odd power of i.
    MPoly imaginaryPart(const MPoly& p, bool odd) const
    {
        const QVector<int> units = m_variables.occurring(p, Kind::ImaginaryUnit);
        if (units.isEmpty())
            return odd ? MPoly() : p;
        MPoly result;
        for (const auto& [monomial, coefficient] : p.terms()) {
            if ((MPolys::exponent(monomial, units.first()) % 2 == 1) == odd)
                result.addTerm(MPolys::withExponent(monomial, units.first(), 0), coefficient);
        }
        return result;
    }

    // sqrt(), cbrt(), root(), real(), imag(), abs() and conj() of numbers.
    MPoly applyFunction(const QString& function, const QVector<MPoly>& arguments)
    {
        const int expected = function == QLatin1String("root") ? 2 : 1;
        if (arguments.size() != expected)
            throw Failure{{EvaluationError::Kind::WrongArgumentCount, Text::tr("wrong number of arguments")}};
        const MPoly& x = arguments.last();
        const std::complex<long double> value = numericValue(x, m_variables);
        const auto exact = rationalValue(x);
        // The same text as in results, so a result reads back the same.
        const QString argument = QString::fromStdString(FactorizeFields::number(x, m_variables).text());
        const QString callText = function + QLatin1Char('(') + argument + QLatin1Char(')');
        if (function == QLatin1String("sqrt") || function == QLatin1String("cbrt")
            || function == QLatin1String("root")) {
            int n = function == QLatin1String("sqrt") ? 2 : 3;
            if (function == QLatin1String("root")) {
                const auto index = rationalValue(arguments.first());
                if (!index || !index->isInteger() || index->sign() <= 0 || *index > BigRational(MaxRootIndex))
                    throw Failure{Text::tr("the root index must be a whole number from 1 to %1").arg(MaxRootIndex)};
                n = int(index->numerator().toInt64());
            }
            if (exact)
                return radical(*exact, n);
            const bool realRoot = isRealNumber(x) && (n % 2 == 1 || value.real() > 0);
            if (!realRoot && n != 2)
                throw Failure{Text::tr("this root is not supported")};
            const std::complex<long double> root = realRoot
                ? std::complex<long double>(std::copysign(std::pow(std::abs(value.real()), 1.0L / n), value.real()), 0)
                : std::sqrt(value);
            const QString name = function == QLatin1String("root")
                ? QStringLiteral("root(%1;%2)").arg(n).arg(argument) : callText;
            return named(name, root);
        }
        if (exact) {
            if (function == QLatin1String("imag"))
                return MPoly();
            if (function == QLatin1String("abs"))
                return MPoly(exact->abs());
            return x;
        }
        // Both ends of the range come from one list. Each call makes a new one.
        const QVector<int> numbers = m_variables.numbers(x);
        const bool gaussian = std::all_of(numbers.cbegin(), numbers.cend(), [&](int v) {
            return m_variables.kinds.at(v) != Kind::Named || m_variables.atoms.at(v).value.imag() == 0;
        });
        if (gaussian) {
            // a + b i with real a and b.
            const MPoly a = imaginaryPart(x, false);
            const MPoly b = imaginaryPart(x, true);
            if (function == QLatin1String("real"))
                return a;
            if (function == QLatin1String("imag"))
                return b;
            if (function == QLatin1String("conj"))
                return a - b * *constantVariable(QStringLiteral("i"));
            if (b.isZero())
                return value.real() < 0 ? -a : a;
        }
        if (function == QLatin1String("real"))
            return named(callText, {value.real(), 0});
        if (function == QLatin1String("imag"))
            return named(callText, {value.imag(), 0});
        if (function == QLatin1String("abs"))
            return named(callText, {std::abs(value), 0});
        return named(callText, std::conj(value));
    }

    // rootof(polynomial; index) as a named number.
    MPoly rootOf(const MPoly& polynomial, const Variables& variables, const MPoly& indexValue)
    {
        const QVector<int> symbols = variables.occurring(polynomial, Kind::Symbol);
        if (!variables.numbers(polynomial).isEmpty())
            throw Failure{Text::tr("the coefficients must be rational")};
        if (symbols.size() != 1)
            throw Failure{Text::tr("expected a polynomial in one variable")};
        const auto index = rationalValue(indexValue);
        if (!index || !index->isInteger() || *index < BigRational(1) || !index->numerator().fitsInt64())
            throw Failure{Text::tr("the index must be a whole number from 1")};
        const Algebra::IntPoly f = MPolys::toIntPoly(MPolys::integerPrimitive(polynomial), symbols.first());
        Algebra::WorkControl control = Algebra::WorkControl().withTimeLimit(std::chrono::seconds(10));
        const int count = RootOf::rootCount(f, control);
        if (index->numerator().toInt64() > count)
            throw Failure{Text::tr("index out of range (expected 1–%n)", nullptr, count)};
        const int k = int(index->numerator().toInt64());
        return named(RootOf::text(f, variables.names.at(symbols.first()), k), RootOf::approximate(f, k, control));
    }

    MPoly storedValue(const QString& name, const Quantity& value)
    {
        if (value.isSymbolic()) {
            if (value.isInfinite())
                throw Failure{Text::tr("%1 is not a number").arg(name.toHtmlEscaped())};
            return parseText(value.symbolicExpression());
        }
        if (value.hasUnit() || value.hasDimension())
            throw Failure{Text::tr("units are not supported")};
        if (value.isReal()) {
            if (const auto exact = FactorizeReader::exactNumber(value))
                return MPoly(*exact);
        } else if (!value.isApproximate() && !value.isCollection() && !value.isNan()) {
            const auto real = FactorizeReader::exactNumber(DMath::real(value));
            const auto imag = FactorizeReader::exactNumber(DMath::imag(value));
            if (real && imag) {
                const MPoly unit = MPoly::variable(m_variables.index(QStringLiteral("i"), Kind::ImaginaryUnit));
                return MPoly(*real) + unit.scaled(*imag);
            }
        }
        throw Failure{Text::tr("%1 has no exact value").arg(name.toHtmlEscaped())};
    }

    MPoly divide(const MPoly& left, const MPoly& right)
    {
        if (right.isZero())
            throw Failure{Text::tr("division by zero")};
        if (const auto value = rationalValue(right))
            return left.scaled(value->inverse());
        // a + b i: multiply by its conjugate over a^2 + b^2.
        const QVector<int> units = m_variables.occurring(right, Kind::ImaginaryUnit);
        bool gaussian = units.size() == 1 && right.degree(units.first()) == 1;
        for (int v = 0; gaussian && v < right.variableCount(); ++v)
            gaussian = v == units.first() || !right.dependsOn(v);
        if (gaussian) {
            const int unit = units.first();
            const BigRational a = MPolys::evaluate(right, unit, 0).constant();
            const BigRational b = MPolys::leadingCoefficient(right, unit).constant();
            const MPoly conjugate = MPoly(a) - MPoly::variable(unit).scaled(b);
            return reduced(left * conjugate).scaled((a * a + b * b).inverse());
        }
        if (!hasSymbols(right)) {
            if (const auto inverted = inverse(right))
                return reduced(left * *inverted);
            throw Failure{Text::tr("division by %1 is not supported").arg(text(right).toHtmlEscaped())};
        }
        Algebra::WorkControl control = Algebra::WorkControl().withTimeLimit(std::chrono::seconds(5));
        MPoly quotient;
        try {
            if (MPolys::divideExact(left, right, &quotient, control))
                return quotient;
        } catch (const Algebra::WorkStopped&) {
        }
        throw Failure{Text::tr("the division leaves a remainder, so this is not a polynomial")};
    }

    // 1/c for a number c with i and radicals: multiplies by conjugates for
    // i and square roots, and solves a linear system for one other root.
    std::optional<MPoly> inverse(MPoly c)
    {
        MPoly numerator(1);
        for (int round = 0; round < 64; ++round) {
            if (c.isZero())
                throw Failure{Text::tr("division by zero")};
            if (const auto value = rationalValue(c))
                return numerator.scaled(value->inverse());
            const QVector<int> numbers = m_variables.numbers(c);
            int quadratic = -1;
            for (int v : numbers) {
                const Kind kind = m_variables.kinds.at(v);
                if (kind == Kind::ImaginaryUnit || (kind == Kind::Radical && m_variables.atoms.at(v).index == 2))
                    quadratic = v;
            }
            if (quadratic >= 0) {
                // c = a + b v with v^2 rational: multiply by a - b v.
                MPoly conjugate;
                for (const auto& [monomial, coefficient] : c.terms())
                    conjugate.addTerm(monomial, MPolys::exponent(monomial, quadratic) % 2 ? -coefficient : coefficient);
                numerator = reduced(numerator * conjugate);
                c = reduced(c * conjugate);
                continue;
            }
            if (numbers.size() != 1 || m_variables.kinds.at(numbers.first()) != Kind::Radical)
                return std::nullopt;
            return numerator.isConstant() ? std::optional<MPoly>(reduced(numerator * radicalInverse(c, numbers.first())))
                                          : std::nullopt;
        }
        return std::nullopt;
    }

    // 1/c for c = sum a_k v^k with v^n = p: solves c * b = 1 for b.
    MPoly radicalInverse(const MPoly& c, int v)
    {
        const int n = m_variables.atoms.at(v).index;
        const BigRational p(m_variables.atoms.at(v).base);
        std::vector<BigRational> a(static_cast<std::size_t>(n));
        for (const auto& [monomial, coefficient] : c.terms())
            a[std::size_t(MPolys::exponent(monomial, v))] = coefficient;
        // Column j holds c * v^j.
        std::vector<std::vector<BigRational>> m(std::size_t(n), std::vector<BigRational>(std::size_t(n + 1)));
        for (int j = 0; j < n; ++j) {
            for (int k = 0; k < n; ++k) {
                const int e = j + k;
                const BigRational value = e >= n ? a[std::size_t(k)] * p : a[std::size_t(k)];
                m[std::size_t(e % n)][std::size_t(j)] += value;
            }
        }
        m[0][std::size_t(n)] = 1;
        for (int col = 0; col < n; ++col) {
            int pivot = col;
            while (pivot < n && m[std::size_t(pivot)][std::size_t(col)].isZero())
                ++pivot;
            if (pivot == n)
                throw Failure{Text::tr("division by zero")};
            std::swap(m[std::size_t(pivot)], m[std::size_t(col)]);
            const BigRational inverse = m[std::size_t(col)][std::size_t(col)].inverse();
            for (BigRational& value : m[std::size_t(col)])
                value *= inverse;
            for (int row = 0; row < n; ++row) {
                if (row == col || m[std::size_t(row)][std::size_t(col)].isZero())
                    continue;
                const BigRational factor = m[std::size_t(row)][std::size_t(col)];
                for (int k = col; k <= n; ++k)
                    m[std::size_t(row)][std::size_t(k)] -= factor * m[std::size_t(col)][std::size_t(k)];
            }
        }
        MPoly result;
        for (int k = 0; k < n; ++k)
            result += MPolys::power(MPoly::variable(v), unsigned(k)).scaled(m[std::size_t(k)][std::size_t(n)]);
        return result;
    }

    MPoly power(const MPoly& base, const MPoly& exponentValue)
    {
        const auto exponent = rationalValue(exponentValue);
        const auto baseValue = rationalValue(base);
        // q^(a/b) for rational q is (q^(1/b))^a.
        if (exponent && !exponent->isInteger() && baseValue && exponent->denominator() <= BigInt(MaxRootIndex)
            && exponent->numerator().abs() <= BigInt(MaxDegree)) {
            if (baseValue->isZero()) {
                if (exponent->isNegative())
                    throw Failure{Text::tr("division by zero")};
                return MPoly();
            }
            const int b = int(exponent->denominator().toInt64());
            const long long a = exponent->numerator().toInt64();
            const MPoly root = radical(a < 0 ? baseValue->inverse() : *baseValue, b);
            return power(root, MPoly(BigRational(a < 0 ? -a : a)));
        }
        if (!exponent || !exponent->isInteger() || !exponent->numerator().fitsInt64())
            throw Failure{Text::tr("only whole-number powers are supported")};
        long long n = exponent->numerator().toInt64();
        if (n < 0 && !hasSymbols(base) && !baseValue) {
            const auto inverted = inverse(base);
            if (!inverted)
                throw Failure{Text::tr("division by %1 is not supported").arg(text(base).toHtmlEscaped())};
            return power(*inverted, MPoly(BigRational(-n)));
        }
        if (n < 0) {
            const auto value = rationalValue(base);
            if (!value)
                throw Failure{Text::tr("a negative power of a variable is not a polynomial")};
            if (value->isZero())
                throw Failure{Text::tr("division by zero")};
            if (value->abs().isOne())
                return MPoly(pow(*value, int(n % 2 == 0 ? 2 : 1)));
            if (double(-n) * std::max(value->numerator().log2Abs(), value->denominator().log2Abs())
                > double(MaxCoefficientBits))
                tooLarge();
            return MPoly(pow(*value, int(n)));
        }
        if (base.isConstant()) {
            const BigRational value = base.constant();
            if (value.isZero() || value.abs().isOne())
                return MPoly(n == 0 ? BigRational(1) : pow(value, int(n % 2 == 0 ? 2 : 1)));
            if (double(n) * std::max(value.numerator().log2Abs(), value.denominator().log2Abs())
                > double(MaxCoefficientBits))
                tooLarge();
            return MPoly(pow(value, int(n)));
        }
        if (n > MaxDegree)
            tooLarge();
        MPoly result(1);
        MPoly b = base;
        while (n) {
            checkTime();
            if (n & 1)
                result = checked(reduced(result * b));
            n >>= 1;
            if (n)
                b = checked(reduced(b * b));
        }
        return result;
    }

    MPoly numericSpan(Span span)
    {
        const Quantity value = m_context.evaluateSpan(span.first, span.end - span.first);
        // A symbolic result, as from diff(), is read as a polynomial.
        if (value.isSymbolic() && !value.isInfinite())
            return parseText(value.symbolicExpression());
        if (const auto exact = FactorizeReader::exactNumber(value))
            return MPoly(*exact);
        throw Failure{Text::tr("expected an exact number")};
    }

    static MPoly checked(MPoly p)
    {
        checkSize(p);
        return p;
    }

    // A symbolic result as text, such as 2*x^2-1 or (x-1)*(x+1). Names in
    // it are variables or constants; they never take a stored value.
    MPoly parseText(const QString& text)
    {
        m_text = text;
        m_position = 0;
        MPoly result = parseSum();
        skipSpaces();
        if (m_position != m_text.size())
            throw Failure{Text::tr("unsupported stored expression")};
        return reduced(result);
    }

    // The factors of a stored product such as -(x-1)*(x+1)^2.
    QVector<FactorizeReader::Multiplicand> textMultiplicands(const QString& text)
    {
        m_text = text;
        m_position = 0;
        QVector<FactorizeReader::Multiplicand> result;
        if (isMinus(peek())) {
            ++m_position;
            result.append({MPoly(-1), 1});
        }
        for (;;) {
            const MPoly base = parseAtom();
            int power = 1;
            if (peek() == MathDsl::PowOp) {
                ++m_position;
                const auto whole = wholePower(parseUnary());
                if (!whole)
                    return {{parseText(text), 1}};
                power = *whole;
            }
            result.append({reduced(base), power});
            if (!isTimes(peek()))
                break;
            ++m_position;
        }
        skipSpaces();
        if (m_position != m_text.size())
            return {{parseText(text), 1}};
        return result;
    }

    // The arguments of a call in the text, from after the opening
    // parenthesis to after the closing one.
    QStringList callArguments()
    {
        QStringList arguments;
        int depth = 0;
        int start = m_position;
        for (; m_position < m_text.size(); ++m_position) {
            const QChar c = m_text.at(m_position);
            if (c == MathDsl::GroupStart) {
                ++depth;
            } else if (c == MathDsl::GroupEnd) {
                if (depth == 0) {
                    arguments.append(m_text.mid(start, m_position - start));
                    ++m_position;
                    return arguments;
                }
                --depth;
            } else if (depth == 0 && c == MathDsl::FunArgSep) {
                arguments.append(m_text.mid(start, m_position - start));
                start = m_position + 1;
            }
        }
        throw Failure{Text::tr("unsupported stored expression")};
    }

    MPoly parseCall(const QString& name)
    {
        ++m_position;
        const QStringList arguments = callArguments();
        if (name == QLatin1String("rootof")) {
            if (arguments.size() != 2)
                throw Failure{Text::tr("unsupported stored expression")};
            FactorizeReader::Context context = m_context;
            context.namesAreSymbols = true;
            context.variable.clear();
            Variables variables;
            const MPoly polynomial = Reader(context, variables).parseText(arguments.at(0));
            Variables indexVariables;
            const MPoly index = Reader(context, indexVariables).parseText(arguments.at(1));
            return rootOf(polynomial, variables, index);
        }
        const QString function = canonicalFunction(name);
        if (!isExactFunction(function))
            throw Failure{Text::tr("%1() of a variable is not a polynomial").arg(name.toHtmlEscaped())};
        QVector<MPoly> values;
        for (const QString& argument : arguments) {
            const MPoly value = Reader(m_context, m_variables).parseText(argument);
            if (hasSymbols(value))
                throw Failure{Text::tr("%1() of a variable is not a polynomial").arg(name.toHtmlEscaped())};
            values.append(value);
        }
        return applyFunction(function, values);
    }

    void skipSpaces()
    {
        while (m_position < m_text.size() && m_text.at(m_position).isSpace())
            ++m_position;
    }

    QChar peek()
    {
        skipSpaces();
        return m_position < m_text.size() ? m_text.at(m_position) : QChar();
    }

    static bool isMinus(QChar c) { return c == MathDsl::SubOpAl1 || c == MathDsl::SubOp; }
    static bool isTimes(QChar c)
    {
        return c == MathDsl::MulOpAl1 || c == MathDsl::MulDotOp || c == MathDsl::MulCrossOp;
    }

    MPoly parseSum()
    {
        MPoly result = parseProduct();
        for (;;) {
            const QChar c = peek();
            if (c == MathDsl::AddOp) {
                ++m_position;
                result = binary(Opcode::Add, result, parseProduct());
            } else if (isMinus(c)) {
                ++m_position;
                result = binary(Opcode::Sub, result, parseProduct());
            } else {
                return result;
            }
        }
    }

    MPoly parseProduct()
    {
        MPoly result = parseUnary();
        for (;;) {
            const QChar c = peek();
            if (isTimes(c)) {
                ++m_position;
                result = binary(Opcode::Mul, result, parseUnary());
            } else if (c == MathDsl::DivOp) {
                ++m_position;
                result = binary(Opcode::Div, result, parseUnary());
            } else {
                return result;
            }
        }
    }

    MPoly parseUnary()
    {
        const QChar c = peek();
        if (isMinus(c)) {
            ++m_position;
            return -parseUnary();
        }
        if (c == MathDsl::AddOp) {
            ++m_position;
            return parseUnary();
        }
        return parsePower();
    }

    MPoly parsePower()
    {
        const MPoly base = parseAtom();
        if (peek() == MathDsl::PowOp) {
            ++m_position;
            return binary(Opcode::Pow, base, parseUnary());
        }
        return base;
    }

    MPoly parseAtom()
    {
        const QChar c = peek();
        if (c == MathDsl::GroupStart) {
            ++m_position;
            const MPoly inner = parseSum();
            if (peek() != MathDsl::GroupEnd)
                throw Failure{Text::tr("unsupported stored expression")};
            ++m_position;
            return inner;
        }
        if (c.isDigit() || c == MathDsl::DotSep) {
            const int start = m_position;
            while (m_position < m_text.size()
                   && (m_text.at(m_position).isDigit() || m_text.at(m_position) == MathDsl::DotSep))
                ++m_position;
            if (m_position < m_text.size() && (m_text.at(m_position) == QLatin1Char('e')
                                               || m_text.at(m_position) == QLatin1Char('E'))) {
                int next = m_position + 1;
                if (next < m_text.size() && (m_text.at(next) == MathDsl::AddOp || isMinus(m_text.at(next))))
                    ++next;
                if (next < m_text.size() && m_text.at(next).isDigit()) {
                    m_position = next;
                    while (m_position < m_text.size() && m_text.at(m_position).isDigit())
                        ++m_position;
                }
            }
            QString literal = m_text.mid(start, m_position - start);
            literal.replace(UnicodeChars::MinusSign, QLatin1Char('-'));
            const auto value = exactLiteral(literal);
            if (!value)
                throw Failure{Text::tr("unsupported stored expression")};
            return MPoly(*value);
        }
        if (c.isLetter() || c == QLatin1Char('_')) {
            const int start = m_position;
            while (m_position < m_text.size()
                   && (m_text.at(m_position).isLetterOrNumber() || m_text.at(m_position) == QLatin1Char('_')))
                ++m_position;
            const QString name = m_text.mid(start, m_position - start);
            if (peek() == MathDsl::GroupStart)
                return parseCall(name);
            if (const auto constant = constantVariable(name))
                return *constant;
            return symbol(name);
        }
        throw Failure{Text::tr("unsupported stored expression")};
    }

    const FactorizeReader::Context& m_context;
    Variables& m_variables;
    QString m_text;
    int m_position = 0;
};

} // namespace

int FactorizeReader::Variables::index(const QString& name, Kind kind)
{
    for (int i = 0; i < names.size(); ++i) {
        if (names.at(i) == name && kinds.at(i) == kind)
            return i;
    }
    names.append(name);
    kinds.append(kind);
    atoms.append(Atom{});
    return names.size() - 1;
}

bool FactorizeReader::Variables::isAlgebraic(int variable) const
{
    const Kind kind = kinds.at(variable);
    return kind == Kind::ImaginaryUnit || kind == Kind::Radical || kind == Kind::Named;
}

QVector<int> FactorizeReader::Variables::numbers(const MPoly& polynomial) const
{
    QVector<int> result;
    for (int i = 0; i < kinds.size(); ++i) {
        if (isNumber(i) && polynomial.dependsOn(i))
            result.append(i);
    }
    return result;
}

QVector<int> FactorizeReader::Variables::occurring(const MPoly& polynomial, Kind kind) const
{
    QVector<int> result;
    for (int i = 0; i < kinds.size(); ++i) {
        if (kinds.at(i) == kind && polynomial.dependsOn(i))
            result.append(i);
    }
    return result;
}

int FactorizeReader::callEnd(const Context& context, int first)
{
    const unsigned index = context.opcodes.at(first).index;
    if (index <= unsigned(first) || index >= unsigned(context.opcodes.size())
        || context.opcodes.at(int(index)).type != Opcode::Function) {
        throw Failure{Text::tr("invalid expression")};
    }
    return int(index);
}

QVector<Span> FactorizeReader::arguments(const Context& context, int first, int end)
{
    QVector<Span> spans;
    for (int pc = first; pc < end; ++pc) {
        const Opcode& opcode = context.opcodes.at(pc);
        if (opcode.type == Opcode::Nop || opcode.type == Opcode::SummationTerm)
            continue;
        if (opcode.isSymbolicCall()) {
            const int close = callEnd(context, pc);
            spans.append({pc, close + 1});
            pc = close;
            continue;
        }
        const int operands = opcode.operandCount();
        if (operands < 0 || operands > spans.size())
            throw Failure{Text::tr("invalid expression")};
        const int start = operands ? spans.at(spans.size() - operands).first : pc;
        spans.resize(spans.size() - operands);
        spans.append({start, pc + 1});
    }
    return spans;
}

QString FactorizeReader::nameArgument(const Context& context, Span span)
{
    const Opcode& opcode = context.opcodes.at(span.first);
    if (span.end == span.first + 1 && opcode.type == Opcode::Ref)
        return context.identifiers.value(int(opcode.index));
    return {};
}

MPoly FactorizeReader::read(const Context& context, Span span, Variables& variables)
{
    Reader reader(context, variables);
    return reader.read(span);
}

QVector<FactorizeReader::Multiplicand> FactorizeReader::readMultiplicands(const Context& context, Span span,
                                                                           Variables& variables)
{
    Reader reader(context, variables);
    QVector<Multiplicand> result = reader.multiplicands(span);
    // Radicals read later may have a larger index.
    for (Multiplicand& part : result)
        part.value = reduce(part.value, variables);
    return result;
}

MPoly FactorizeReader::product(const QVector<Multiplicand>& multiplicands, const Variables& variables,
                               Algebra::WorkControl* control)
{
    const auto multiply = [&](const MPoly& a, const MPoly& b) {
        if (control)
            control->checkNow();
        MPoly p = reduce(a * b, variables);
        checkSize(p);
        return p;
    };
    MPoly result(1);
    for (const Multiplicand& part : multiplicands) {
        if (part.power > MaxDegree)
            tooLarge();
        // Square and multiply.
        MPoly power(1);
        MPoly base = part.value;
        for (int n = part.power; n > 0; n >>= 1) {
            if (n & 1)
                power = multiply(power, base);
            if (n > 1)
                base = multiply(base, base);
        }
        result = multiply(result, power);
    }
    return result;
}

std::optional<BigRational> FactorizeReader::exactNumber(const Quantity& value)
{
    if (value.isSymbolic() || value.isCollection() || value.hasUnit() || value.hasDimension() || value.isNan())
        return std::nullopt;
    if (const FactoredForm* form = value.factoredForm()) {
        if (form->domain() != FactoredForm::Domain::Integer)
            return std::nullopt;
        BigInt product = form->unit() == QLatin1String("-1") ? BigInt(-1) : BigInt(1);
        for (const FactoredForm::Factor& factor : form->factors()) {
            BigInt base;
            if (!BigInt::fromString(factor.base.toStdString(), &base))
                return std::nullopt;
            product *= pow(base, unsigned(factor.exponent));
        }
        return BigRational(product);
    }
    if (!value.isReal() || value.isApproximate())
        return std::nullopt;
    const QString& stored = value.exactExpression();
    if (!stored.isEmpty()) {
        const auto match = RegExpPatterns::integerOrFraction().match(stored);
        if (!match.hasMatch())
            return std::nullopt;
        const BigInt numerator = BigInt::fromString(match.captured(1).toStdString());
        const BigInt denominator = match.capturedStart(2) < 0
            ? BigInt(1) : BigInt::fromString(match.captured(2).toStdString());
        return BigRational(numerator, denominator);
    }
    // Every digit of a number with fewer than DECPRECISION digits is exact.
    auto format = HNumber::Format::Scientific() + HNumber::Format::Point()
        + HNumber::Format::Precision(DECPRECISION);
    format.removeTrailingZeroes = true;
    const QString text = HMath::format(value.numericValue().real, format);
    const bool negative = text.startsWith(MathDsl::SubOpAl1);
    const auto literal = exactLiteral(negative ? text.mid(1) : text);
    if (!literal)
        return std::nullopt;
    QString digits = text.section(QLatin1Char('e'), 0, 0);
    digits.remove(MathDsl::DotSep);
    digits.remove(MathDsl::SubOpAl1);
    if (digits.size() >= DECPRECISION)
        return std::nullopt;
    return negative ? -*literal : *literal;
}
