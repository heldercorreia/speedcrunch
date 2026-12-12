// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/evaluator/factorize.h"

#include "base/mathdsl.h"
#include "base/regexpatterns.h"
#include "core/evaluator/evaluator.h"
#include "core/evaluator/functions.h"
#include "math/algebra/bigrational.h"
#include "math/algebra/factoredform.h"
#include "math/algebra/integerfactorization.h"
#include "math/floatnum/floatconfig.h"

#include <QCoreApplication>
#include <QRegularExpression>

#include <exception>
#include <optional>

namespace {

using Algebra::BigInt;
using Algebra::BigRational;

class Text {
    Q_DECLARE_TR_FUNCTIONS(Factorize)
};

struct Failure {
    QString message;
};

struct Span {
    int first;
    int end;
};

// The size limit for exact intermediate values, in bits. It keeps powers
// such as 10^(10^9) from using all memory.
constexpr std::size_t MaxValueBits = 16 * Algebra::IntegerFactorizer::MaxBits;

// Reads decimal, scientific and prefixed integer literals exactly.
std::optional<BigRational> exactLiteral(QString text)
{
    text.remove(QLatin1Char(' '));
    text.remove(QLatin1Char('_'));
    static const QRegularExpression prefixed(QStringLiteral("^0([xXbBoOdD])([0-9A-Fa-f]+)$"));
    const auto prefixMatch = prefixed.match(text);
    if (prefixMatch.hasMatch()) {
        const QChar base = prefixMatch.captured(1).at(0).toLower();
        const QString digits = base == QLatin1Char('d') ? prefixMatch.captured(2)
                                                         : QStringLiteral("0") + base + prefixMatch.captured(2);
        BigInt value;
        if (!BigInt::fromString(digits.toStdString(), &value))
            return std::nullopt;
        return BigRational(value);
    }
    static const QRegularExpression decimal(
        QStringLiteral(R"(^([0-9]*)(?:[.,]([0-9]*))?(?:[eE]([+-]?[0-9]{1,6}))?$)"));
    const auto match = decimal.match(text);
    if (!match.hasMatch())
        return std::nullopt;
    const QString integerDigits = match.captured(1);
    const QString fractionDigits = match.captured(2);
    if (integerDigits.isEmpty() && fractionDigits.isEmpty())
        return std::nullopt;
    const int exponent = match.captured(3).isEmpty() ? 0 : match.captured(3).toInt();
    const long long scale = static_cast<long long>(exponent) - fractionDigits.size();
    if (scale > 4 * static_cast<long long>(Algebra::IntegerFactorizer::MaxBits) || scale < -100000)
        return std::nullopt;
    BigInt mantissa;
    if (!BigInt::fromString(QString(integerDigits + fractionDigits).toStdString(), &mantissa))
        mantissa = 0;
    const BigInt power = pow(BigInt(10), unsigned(scale < 0 ? -scale : scale));
    return scale < 0 ? BigRational(mantissa, power) : BigRational(mantissa * power);
}

// The exact value of a stored number, when it has one.
std::optional<BigRational> exactValue(const Quantity& value)
{
    if (value.isSymbolic() || value.isCollection() || value.hasUnit() || value.hasDimension()
        || value.isNan())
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
    // Every digit of a number with up to DECPRECISION digits is exact.
    auto format = HNumber::Format::Scientific() + HNumber::Format::Point()
        + HNumber::Format::Precision(DECPRECISION);
    format.removeTrailingZeroes = true;
    const QString text = HMath::format(value.numericValue().real, format);
    const bool negative = text.startsWith(QLatin1Char('-'));
    const auto literal = exactLiteral(negative ? text.mid(1) : text);
    if (!literal)
        return std::nullopt;
    const QString digits = text.section(QLatin1Char('e'), 0, 0).remove(QLatin1Char('.')).remove(QLatin1Char('-'));
    if (digits.size() >= DECPRECISION)
        return std::nullopt;
    return negative ? -*literal : *literal;
}

QString errorForStop(Algebra::StopReason reason)
{
    switch (reason) {
    case Algebra::StopReason::Cancelled:
        return Text::tr("factorization cancelled");
    case Algebra::StopReason::SizeLimit:
        return Text::tr("the input is too large to factorize");
    default:
        return Text::tr("factorization time limit exceeded");
    }
}

class Reader {
public:
    Reader(const QVector<Opcode>& opcodes, const QVector<Quantity>& constants, const QStringList& identifiers,
           const QHash<QString, Quantity>* parameters, const Evaluator& evaluator,
           const Factorize::EvaluateSpan& evaluateSpan)
        : m_opcodes(opcodes)
        , m_constants(constants)
        , m_identifiers(identifiers)
        , m_parameters(parameters)
        , m_evaluator(evaluator)
        , m_evaluateSpan(evaluateSpan)
    {
    }

    int callEnd(int first) const
    {
        const unsigned index = m_opcodes.at(first).index;
        if (index <= unsigned(first) || index >= unsigned(m_opcodes.size())
            || m_opcodes.at(int(index)).type != Opcode::Function) {
            throw Failure{Text::tr("invalid expression")};
        }
        return int(index);
    }

    QVector<Span> arguments(int first, int end) const
    {
        QVector<Span> spans;
        for (int pc = first; pc < end; ++pc) {
            const Opcode& opcode = m_opcodes.at(pc);
            if (opcode.type == Opcode::Nop || opcode.type == Opcode::SummationTerm)
                continue;
            if (opcode.isSymbolicCall()) {
                const int close = callEnd(pc);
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

    // The name when the span is a single name, else empty.
    QString nameArgument(Span span) const
    {
        const Opcode& opcode = m_opcodes.at(span.first);
        if (span.end == span.first + 1 && opcode.type == Opcode::Ref)
            return m_identifiers.value(int(opcode.index));
        return {};
    }

    struct Item {
        int start;
        std::optional<BigRational> value;
        // A function name, or the name that has no value.
        QString name;
    };

    BigRational readNumber(Span span)
    {
        QVector<Item> stack;
        for (int pc = span.first; pc < span.end; ++pc) {
            const Opcode& opcode = m_opcodes.at(pc);
            const int count = opcode.operandCount();
            if (count < 0 || count > stack.size())
                throw Failure{Text::tr("invalid expression")};
            const int start = count ? stack.at(stack.size() - count).start : pc;
            auto take = [&]() -> BigRational {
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
                // factor(factor(n)) is factor(n).
                const int close = callEnd(pc);
                const QVector<Span> inner = arguments(pc + 1, close);
                if (inner.isEmpty())
                    throw Failure{Text::tr("invalid expression")};
                stack.append({pc, readNumber(inner.first()), {}});
                pc = close;
                break;
            }
            case Opcode::Diff:
            case Opcode::Integrate:
            case Opcode::Limit: {
                const int close = callEnd(pc);
                stack.append({pc, numericSpan({pc, close + 1}), {}});
                pc = close;
                break;
            }
            case Opcode::Load: {
                const Quantity value = m_constants.value(int(opcode.index));
                std::optional<BigRational> exact;
                if (!opcode.text.isEmpty())
                    exact = exactLiteral(opcode.text);
                if (!exact)
                    exact = exactValue(value);
                if (!exact)
                    throw Failure{Text::tr("the number %1 is not exact").arg(opcode.text.toHtmlEscaped())};
                stack.append({pc, exact, {}});
                break;
            }
            case Opcode::Ref:
                stack.append(reference(pc, m_identifiers.value(int(opcode.index))));
                break;
            case Opcode::UnitRef:
            case Opcode::Unit:
            case Opcode::DivUnit:
            case Opcode::Conv:
                throw Failure{Text::tr("units are not supported")};
            case Opcode::Neg:
                stack.append({start, -take(), {}});
                break;
            case Opcode::Percent:
                stack.append({start, take() / BigRational(100), {}});
                break;
            case Opcode::Fact: {
                const BigRational value = take();
                if (!value.isInteger() || value.isNegative() || value > BigRational(5000))
                    throw Failure{Text::tr("the factorial needs a whole number from 0 to 5000")};
                BigInt product = 1;
                for (long long k = 2; k <= value.numerator().toInt64(); ++k)
                    product.mulSmallInPlace(BigInt::Limb(k));
                stack.append({start, BigRational(product), {}});
                break;
            }
            case Opcode::Add:
            case Opcode::Sub:
            case Opcode::Mul:
            case Opcode::Div:
            case Opcode::Pow:
            case Opcode::IntDiv:
            case Opcode::Modulo: {
                const BigRational right = take();
                const BigRational left = take();
                stack.append({start, binary(opcode.type, left, right), {}});
                break;
            }
            case Opcode::Function: {
                // Other functions: use the value of the call when it is exact.
                const int first = stack.at(stack.size() - count).start;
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

private:
    Item reference(int pc, const QString& name)
    {
        if (m_parameters) {
            const auto binding = m_parameters->constFind(name);
            if (binding != m_parameters->constEnd()) {
                const auto exact = exactValue(binding.value());
                if (!exact)
                    throw Failure{Text::tr("%1 has no exact value").arg(name.toHtmlEscaped())};
                return {pc, exact, {}};
            }
        }
        if (FunctionRepo::instance()->find(name) || m_evaluator.hasUserFunction(name))
            return {pc, std::nullopt, name};
        if (name == QLatin1String("i") || name == QLatin1String("j"))
            throw Failure{Text::tr("complex numbers cannot be factorized")};
        const bool answer = name == QLatin1String("ans");
        if (!answer && m_evaluator.isBuiltInVariable(name))
            throw Failure{Text::tr("%1 is not an integer").arg(name.toHtmlEscaped())};
        // A name with a value stands for that value, like ans.
        if (m_evaluator.hasVariable(name)) {
            const auto exact = exactValue(m_evaluator.getVariable(name).value());
            if (!exact)
                throw Failure{Text::tr("%1 has no exact value").arg(name.toHtmlEscaped())};
            return {pc, exact, {}};
        }
        throw Failure{Text::tr("%1 is not a number; polynomials cannot be factorized").arg(name.toHtmlEscaped())};
    }

    BigRational binary(Opcode::Type type, const BigRational& left, const BigRational& right)
    {
        switch (type) {
        case Opcode::Add:
            return left + right;
        case Opcode::Sub:
            return left - right;
        case Opcode::Mul:
            return checked(left * right);
        case Opcode::Div:
            if (right.isZero())
                throw Failure{Text::tr("division by zero")};
            return left / right;
        case Opcode::IntDiv:
        case Opcode::Modulo: {
            if (!left.isInteger() || !right.isInteger())
                throw Failure{Text::tr("integer division needs whole numbers")};
            if (right.isZero())
                throw Failure{Text::tr("division by zero")};
            BigInt quotient;
            BigInt remainder;
            BigInt::floorDivMod(left.numerator(), right.numerator(), &quotient, &remainder);
            return type == Opcode::IntDiv ? BigRational(quotient) : BigRational(remainder);
        }
        case Opcode::Pow: {
            if (!right.isInteger() || !right.numerator().fitsInt64())
                throw Failure{Text::tr("only whole-number powers are supported")};
            const long long exponent = right.numerator().toInt64();
            if (left.isZero() && exponent < 0)
                throw Failure{Text::tr("division by zero")};
            if (left.isZero() || left.abs().isOne())
                return pow(left, exponent % 2 == 0 ? (exponent == 0 ? 0 : 2) : 1);
            const double bits = std::max(left.numerator().log2Abs(), left.denominator().log2Abs());
            if (double(exponent < 0 ? -exponent : exponent) * bits > double(MaxValueBits))
                throw Failure{Text::tr("the input is too large to factorize")};
            return pow(left, int(exponent));
        }
        default:
            throw Failure{Text::tr("unsupported expression")};
        }
    }

    static BigRational checked(BigRational value)
    {
        if (value.numerator().bitLength() > MaxValueBits || value.denominator().bitLength() > MaxValueBits)
            throw Failure{Text::tr("the input is too large to factorize")};
        return value;
    }

    BigRational numericSpan(Span span)
    {
        const Quantity value = m_evaluateSpan(span.first, span.end - span.first);
        const auto exact = exactValue(value);
        if (!exact)
            throw Failure{Text::tr("expected an exact number")};
        return *exact;
    }

    const QVector<Opcode>& m_opcodes;
    const QVector<Quantity>& m_constants;
    const QStringList& m_identifiers;
    const QHash<QString, Quantity>* m_parameters;
    const Evaluator& m_evaluator;
    const Factorize::EvaluateSpan& m_evaluateSpan;
};

QString factoredValueText(const BigInt& value)
{
    return QString::fromStdString(value.toString());
}

FactoredForm::Status statusFor(Algebra::PrimeCertainty certainty)
{
    switch (certainty) {
    case Algebra::PrimeCertainty::Proven:
        return FactoredForm::Status::Prime;
    case Algebra::PrimeCertainty::Probable:
        return FactoredForm::Status::ProbablePrime;
    default:
        return FactoredForm::Status::Composite;
    }
}

Quantity integerResult(const Evaluator& evaluator, const BigInt& n, QString* error)
{
    if (n.isZero()) {
        *error = Text::tr("0 has no prime factorization");
        return DMath::nan();
    }
    if (n.bitLength() > Algebra::IntegerFactorizer::MaxBits) {
        *error = Text::tr("the integer is too large to factorize (limit: %1 bits)")
                     .arg(Algebra::IntegerFactorizer::MaxBits);
        return DMath::nan();
    }

    Algebra::WorkControl control;
    const QDeadlineTimer limit = evaluator.timeLimit();
    if (!limit.isForever()) {
        control.setDeadline(Algebra::WorkControl::Clock::now()
                            + std::chrono::milliseconds(qMax<qint64>(0, limit.remainingTime())));
    }
    Algebra::IntegerFactorization factorization;
    Algebra::StopReason stopped = Algebra::StopReason::None;
    std::exception_ptr failure;
    evaluator.runLongTask([&](const std::atomic<bool>& cancel) {
        Algebra::WorkControl taskControl = control;
        taskControl.setCancelFlag(&cancel);
        try {
            factorization = Algebra::IntegerFactorizer::factorize(n, taskControl);
        } catch (const Algebra::WorkStopped& stop) {
            stopped = stop.reason;
        } catch (...) {
            failure = std::current_exception();
        }
    });
    if (failure) {
        *error = Text::tr("factorization failed");
        return DMath::nan();
    }
    if (stopped != Algebra::StopReason::None) {
        *error = errorForStop(stopped);
        return DMath::nan();
    }
    // A live result has a short deadline: say it stopped instead of
    // showing a partial factorization.
    if (factorization.stopReason == Algebra::StopReason::TimeLimit && evaluator.shouldStopForTimeLimit()) {
        *error = errorForStop(Algebra::StopReason::TimeLimit);
        return DMath::nan();
    }

    QVector<FactoredForm::Factor> factors;
    for (const Algebra::PrimePower& power : factorization.factors)
        factors.append({factoredValueText(power.base), power.exponent, statusFor(power.certainty)});
    auto form = std::make_shared<const FactoredForm>(FactoredForm::Domain::Integer,
                                                      factorization.sign < 0 ? QStringLiteral("-1") : QString(),
                                                      factors);
    const std::string digits = n.toString();
    Quantity result(HNumber(digits.c_str()));
    // A value with more digits than HNumber keeps is rounded.
    if (n.decimalDigits() > std::size_t(DECPRECISION))
        result.markApproximate();
    result.setFactoredForm(std::move(form));
    return result;
}

} // namespace

Quantity Factorize::evaluate(const Evaluator& evaluator, const QVector<Opcode>& opcodes, int first,
                             const QVector<Quantity>& constants, const QStringList& identifiers,
                             const QHash<QString, Quantity>* parameters, const EvaluateSpan& evaluateSpan,
                             QString* error)
{
    error->clear();
    try {
        Reader reader(opcodes, constants, identifiers, parameters, evaluator, evaluateSpan);
        const int end = reader.callEnd(first);
        const QVector<Span> arguments = reader.arguments(first + 1, end);
        if (arguments.size() != int(opcodes.at(end).index) || arguments.isEmpty() || arguments.size() > 3)
            throw Failure{Text::tr("wrong number of arguments")};
        if (arguments.size() > 1)
            throw Failure{Text::tr("a variable or domain applies only to polynomials, which are not supported")};
        const BigRational value = reader.readNumber(arguments.first());
        if (!value.isInteger())
            throw Failure{Text::tr("expected an integer, not %1").arg(QString::fromStdString(value.toString()))};
        return integerResult(evaluator, value.numerator(), error);
    } catch (const Failure& failure) {
        *error = failure.message;
    } catch (const std::exception&) {
        *error = Text::tr("factorization failed");
    }
    return DMath::nan();
}
