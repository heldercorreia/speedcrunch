// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/evaluator/factorizereader.h"

#include "base/mathdsl.h"
#include "base/regexpatterns.h"
#include "base/unicodechars.h"
#include "core/evaluator/evaluator.h"
#include "core/evaluator/functions.h"
#include "math/algebra/factoredform.h"
#include "math/algebra/integerfactorization.h"
#include "math/floatnum/floatconfig.h"

#include <QCoreApplication>

#include <algorithm>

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
                // Other functions: use the value of the call when it is exact.
                const int first = stack.at(stack.size() - count).start;
                const QString callee = stack.at(stack.size() - count).name;
                for (int k = stack.size() - count + 1; k < stack.size(); ++k) {
                    if (stack.at(k).value && hasSymbols(*stack.at(k).value))
                        throw Failure{Text::tr("%1() of a variable is not a polynomial").arg(callee.toHtmlEscaped())};
                }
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
        return *stack.constLast().value;
    }

    // Applies i^2 = -1.
    MPoly reduced(const MPoly& p) const
    {
        const QVector<int> units = m_variables.occurring(p, Kind::ImaginaryUnit);
        if (units.isEmpty())
            return p;
        MPoly result;
        for (const auto& [monomial, coefficient] : p.terms()) {
            const int unit = units.first();
            const int e = MPolys::exponent(monomial, unit);
            const BigRational sign = (e / 2) % 2 ? BigRational(-1) : BigRational(1);
            result.addTerm(MPolys::withExponent(monomial, unit, e % 2), coefficient * sign);
        }
        return result;
    }

    bool hasSymbols(const MPoly& p) const
    {
        return !m_variables.occurring(p, Kind::Symbol).isEmpty();
    }

    MPoly binary(Opcode::Type type, const MPoly& left, const MPoly& right)
    {
        switch (type) {
        case Opcode::Add:
            return checked(left + right);
        case Opcode::Sub:
            return checked(left - right);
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
            return {pc, MPoly::variable(m_variables.index(name, Kind::Symbol)), {}};
        if (name == m_context.variable)
            return {pc, MPoly::variable(m_variables.index(name, Kind::Symbol)), {}};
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
        return {pc, MPoly::variable(m_variables.index(name, Kind::Symbol)), {}};
    }

    std::optional<MPoly> constantVariable(const QString& name)
    {
        if (name == QLatin1String("i") || name == QLatin1String("j"))
            return MPoly::variable(m_variables.index(QStringLiteral("i"), Kind::ImaginaryUnit));
        if (name == QLatin1String("pi") || name == QString(UnicodeChars::Pi))
            return MPoly::variable(m_variables.index(QString(UnicodeChars::Pi), Kind::Pi));
        if (name == QLatin1String("e") || name == QStringLiteral("ℯ"))
            return MPoly::variable(m_variables.index(QStringLiteral("e"), Kind::E));
        return std::nullopt;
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
        Algebra::WorkControl control = Algebra::WorkControl().withTimeLimit(std::chrono::seconds(5));
        MPoly quotient;
        try {
            if (MPolys::divideExact(left, right, &quotient, control))
                return quotient;
        } catch (const Algebra::WorkStopped&) {
        }
        throw Failure{Text::tr("the division leaves a remainder, so this is not a polynomial")};
    }

    MPoly power(const MPoly& base, const MPoly& exponentValue)
    {
        const auto exponent = rationalValue(exponentValue);
        if (!exponent || !exponent->isInteger() || !exponent->numerator().fitsInt64())
            throw Failure{Text::tr("only whole-number powers are supported")};
        long long n = exponent->numerator().toInt64();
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
        return result;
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
                throw Failure{Text::tr("%1() of a variable is not a polynomial").arg(name.toHtmlEscaped())};
            if (const auto constant = constantVariable(name))
                return *constant;
            return MPoly::variable(m_variables.index(name, Kind::Symbol));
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
    return names.size() - 1;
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
