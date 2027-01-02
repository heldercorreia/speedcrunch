// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/evaluator/factorize.h"

#include "base/unicodechars.h"
#include "core/evaluator/evaluator.h"
#include "core/evaluator/factorizefields.h"
#include "core/evaluator/factorizereader.h"
#include "core/evaluator/functions.h"
#include "core/format/polynomialtext.h"
#include "math/algebra/factoredform.h"
#include "math/algebra/integerfactorization.h"
#include "math/algebra/mpoly.h"
#include "math/floatnum/floatconfig.h"

#include <QCoreApplication>

#include <algorithm>
#include <exception>
#include <optional>

using Algebra::BigInt;
using Algebra::BigRational;
using Algebra::MPoly;
using FactorizeReader::Failure;
using FactorizeReader::Kind;
using FactorizeReader::Multiplicand;
using FactorizeReader::Span;
using FactorizeReader::Variables;
namespace MPolys = Algebra::MPolys;

namespace {

class Text {
    Q_DECLARE_TR_FUNCTIONS(Factorize)
};

// Polynomials factor within this time unless the caller sets a deadline.
constexpr std::chrono::milliseconds PolynomialTimeLimit{30000};

enum class Domain { Rational, Real, Complex };

struct Request {
    std::optional<Domain> domain;
    // The variable named in the call, or empty.
    QString variable;
};

std::optional<Domain> domainFromName(const QString& name)
{
    // Only these ASCII capitals name a domain, and only in this position.
    if (name == QLatin1String("Q"))
        return Domain::Rational;
    if (name == QLatin1String("R"))
        return Domain::Real;
    if (name == QLatin1String("C"))
        return Domain::Complex;
    return std::nullopt;
}

bool isConstantName(const QString& name)
{
    return name == QLatin1String("i") || name == QLatin1String("j") || name == QLatin1String("pi")
        || name == QString(UnicodeChars::Pi) || name == QLatin1String("e") || name == QStringLiteral("ℯ")
        || name == QLatin1String("ans") || name == QString(UnicodeChars::Infinity);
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

Algebra::WorkControl controlFor(const Evaluator& evaluator, std::chrono::milliseconds defaultLimit)
{
    Algebra::WorkControl control;
    const QDeadlineTimer limit = evaluator.timeLimit();
    if (limit.isForever())
        control.setDeadline(Algebra::WorkControl::Clock::now() + defaultLimit);
    else
        control.setDeadline(Algebra::WorkControl::Clock::now()
                            + std::chrono::milliseconds(qMax<qint64>(0, limit.remainingTime())));
    return control;
}

// Runs slow work through the evaluator, so the GUI can offer to cancel it.
// Returns the reason when it stopped without a result.
template <typename Work>
Algebra::StopReason runWork(const Evaluator& evaluator, Algebra::WorkControl control, Work work)
{
    Algebra::StopReason stopped = Algebra::StopReason::None;
    std::exception_ptr failure;
    evaluator.runLongTask([&](const std::atomic<bool>& cancel) {
        Algebra::WorkControl taskControl = control;
        taskControl.setCancelFlag(&cancel);
        try {
            work(taskControl);
        } catch (const Algebra::WorkStopped& stop) {
            stopped = stop.reason;
        } catch (...) {
            failure = std::current_exception();
        }
    });
    if (failure)
        throw Failure{Text::tr("factorization failed")};
    if (stopped == Algebra::StopReason::TimeLimit)
        evaluator.shouldStopForTimeLimit();
    return stopped;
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

Quantity integerResult(const Evaluator& evaluator, const BigInt& n)
{
    if (n.isZero())
        throw Failure{Text::tr("0 has no prime factorization")};
    if (n.bitLength() > Algebra::IntegerFactorizer::MaxBits) {
        throw Failure{Text::tr("the integer is too large to factorize (limit: %1 bits)")
                          .arg(Algebra::IntegerFactorizer::MaxBits)};
    }
    Algebra::IntegerFactorization factorization;
    const Algebra::StopReason stopped = runWork(
        evaluator, controlFor(evaluator, Algebra::IntegerFactorizer::DefaultTimeLimit),
        [&](Algebra::WorkControl& control) { factorization = Algebra::IntegerFactorizer::factorize(n, control); });
    if (stopped != Algebra::StopReason::None)
        throw Failure{errorForStop(stopped)};
    // A live result has a short deadline: say it stopped instead of
    // showing a partial factorization.
    if (factorization.stopReason == Algebra::StopReason::TimeLimit && evaluator.shouldStopForTimeLimit())
        throw Failure{errorForStop(Algebra::StopReason::TimeLimit)};

    QVector<FactoredForm::Factor> factors;
    for (const Algebra::PrimePower& power : factorization.factors)
        factors.append({QString::fromStdString(power.base.toString()), power.exponent, statusFor(power.certainty)});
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

FactoredForm::Domain formDomain(Domain domain)
{
    switch (domain) {
    case Domain::Real:
        return FactoredForm::Domain::Real;
    case Domain::Complex:
        return FactoredForm::Domain::Complex;
    default:
        return FactoredForm::Domain::Rational;
    }
}

// A constant with radicals or other numbers: a unit of R or C.
Quantity numberResult(const QString& text, Domain domain)
{
    auto form = std::make_shared<const FactoredForm>(formDomain(domain), text, QVector<FactoredForm::Factor>{});
    Quantity result = Quantity::symbolic(form->expression());
    result.setFactoredForm(std::move(form));
    return result;
}

// A constant polynomial: a unit of the domain, so it is its own result.
Quantity constantResult(const BigRational& value, Domain domain)
{
    if (value.isZero())
        throw Failure{Text::tr("0 cannot be factorized")};
    Quantity result(HMath::fromIntegerRatio(value.numerator().toString().c_str(),
                                            value.denominator().toString().c_str()));
    if (!value.isInteger())
        result.setExactExpression(PolynomialText::rational(value));
    result.setFactoredForm(std::make_shared<const FactoredForm>(formDomain(domain),
                                                                 PolynomialText::rational(value),
                                                                 QVector<FactoredForm::Factor>{}));
    return result;
}

// Lower total degree first; then, term by term, the larger monomial and
// the smaller coefficient first. This gives (x-3)*(x+3).
bool factorBefore(const MPoly& a, const MPoly& b)
{
    if (a.totalDegree() != b.totalDegree())
        return a.totalDegree() < b.totalDegree();
    auto ia = a.terms().cbegin();
    auto ib = b.terms().cbegin();
    for (; ia != a.terms().cend() && ib != b.terms().cend(); ++ia, ++ib) {
        if (ia->first != ib->first)
            return ia->first > ib->first;
        if (ia->second != ib->second)
            return ia->second < ib->second;
    }
    return ia == a.terms().cend() && ib != b.terms().cend();
}

Quantity rationalResult(const Evaluator& evaluator, const MPoly& polynomial, const QStringList& names)
{
    Algebra::PolynomialFactorization factorization;
    const Algebra::StopReason stopped = runWork(
        evaluator, controlFor(evaluator, PolynomialTimeLimit), [&](Algebra::WorkControl& control) {
            factorization = Algebra::PolynomialFactorizer::factorOverRationals(polynomial, control);
        });
    if (stopped != Algebra::StopReason::None)
        throw Failure{errorForStop(stopped)};
    if (!factorization.isComplete() && evaluator.shouldStopForTimeLimit())
        throw Failure{errorForStop(Algebra::StopReason::TimeLimit)};

    std::sort(factorization.factors.begin(), factorization.factors.end(),
              [](const Algebra::PolynomialFactor& a, const Algebra::PolynomialFactor& b) {
                  return factorBefore(a.factor, b.factor);
              });
    QVector<FactoredForm::Factor> factors;
    for (const Algebra::PolynomialFactor& factor : factorization.factors) {
        factors.append({PolynomialText::polynomial(factor.factor, names), factor.multiplicity,
                        factor.proven ? FactoredForm::Status::Irreducible : FactoredForm::Status::Unresolved});
    }
    auto form = std::make_shared<const FactoredForm>(FactoredForm::Domain::Rational,
                                                      PolynomialText::rational(factorization.unit), factors);
    Quantity result = Quantity::symbolic(form->expression());
    result.setFactoredForm(std::move(form));
    return result;
}

QString constantName(const Variables& variables, int index)
{
    return variables.names.value(index);
}

Request readRequest(const FactorizeReader::Context& context, const QVector<Span>& arguments)
{
    Request request;
    if (arguments.size() == 2) {
        const QString name = FactorizeReader::nameArgument(context, arguments.at(1));
        if (name.isEmpty())
            throw Failure{Text::tr("expected a variable or a domain (Q, R or C) as the second argument")};
        request.domain = domainFromName(name);
        if (!request.domain)
            request.variable = name;
    } else if (arguments.size() == 3) {
        request.variable = FactorizeReader::nameArgument(context, arguments.at(1));
        if (request.variable.isEmpty())
            throw Failure{Text::tr("expected a variable name as the second argument")};
        const QString name = FactorizeReader::nameArgument(context, arguments.at(2));
        request.domain = domainFromName(name);
        if (!request.domain)
            throw Failure{Text::tr("unknown domain %1 (use Q, R or C)").arg(name.toHtmlEscaped())};
    }
    if (!request.variable.isEmpty()) {
        if (isConstantName(request.variable) || context.evaluator.isBuiltInVariable(request.variable)
            || context.evaluator.hasUserFunction(request.variable)) {
            throw Failure{Text::tr("%1 cannot be a variable").arg(request.variable.toHtmlEscaped())};
        }
    }
    return request;
}

std::optional<Domain> domainOf(const FactoredForm& form)
{
    switch (form.domain()) {
    case FactoredForm::Domain::Rational:
        return Domain::Rational;
    case FactoredForm::Domain::Real:
        return Domain::Real;
    case FactoredForm::Domain::Complex:
        return Domain::Complex;
    default:
        return std::nullopt;
    }
}

// A result factored again keeps its domain: factor(ans), factor(p) and
// factor(factor(p; C)).
std::optional<Domain> inheritedDomain(const FactorizeReader::Context& context, Span span)
{
    if (context.opcodes.at(span.first).type == Opcode::Factor
        && FactorizeReader::callEnd(context, span.first) == span.end - 1) {
        const QVector<Span> inner = FactorizeReader::arguments(context, span.first + 1, span.end - 1);
        if (inner.size() >= 2) {
            if (const auto domain = domainFromName(FactorizeReader::nameArgument(context, inner.last())))
                return domain;
        }
        return inner.isEmpty() ? std::nullopt : inheritedDomain(context, inner.first());
    }
    const QString name = FactorizeReader::nameArgument(context, span);
    if (name.isEmpty() || name == context.variable)
        return std::nullopt;
    Quantity value;
    if (context.parameters && context.parameters->contains(name))
        value = context.parameters->value(name);
    else if (name == QLatin1String("ans") || context.evaluator.hasVariable(name))
        value = context.evaluator.getVariable(name).value();
    const FactoredForm* form = value.factoredForm();
    return form ? domainOf(*form) : std::nullopt;
}

// True for numbers that are not real: i, and rootof() roots off the axis.
bool isNonreal(const Variables& variables, int v)
{
    return variables.kinds.at(v) == Kind::ImaginaryUnit
        || (variables.kinds.at(v) == Kind::Named && variables.atoms.at(v).value.imag() != 0);
}

// Numbers the variables so that the symbols come first, the named variable
// before the others and the rest by name, then the numbers.
std::vector<int> symbolOrder(const Variables& variables, const QVector<int>& symbols, const QString& named,
                             int* symbolCount)
{
    QVector<int> order = symbols;
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        const bool aNamed = variables.names.at(a) == named;
        const bool bNamed = variables.names.at(b) == named;
        if (aNamed != bNamed)
            return aNamed;
        return variables.names.at(a) < variables.names.at(b);
    });
    *symbolCount = order.size();
    for (int v = 0; v < variables.names.size(); ++v) {
        if (variables.isNumber(v))
            order.append(v);
    }
    // Symbols that cancelled out keep a place, but never occur.
    for (int v = 0; v < variables.names.size(); ++v) {
        if (!order.contains(v))
            order.append(v);
    }
    std::vector<int> renumber(std::size_t(variables.names.size()), 0);
    for (int position = 0; position < order.size(); ++position)
        renumber[std::size_t(order.at(position))] = position;
    return renumber;
}

Quantity fieldResult(const Evaluator& evaluator, const QVector<Multiplicand>& parts, const Variables& variables,
                     const QVector<int>& symbols, const QString& named, Domain domain)
{
    FactorizeFields::Setup setup;
    setup.field = domain == Domain::Complex ? FactorizeFields::Field::Complex : FactorizeFields::Field::Real;
    const std::vector<int> renumber = symbolOrder(variables, symbols, named, &setup.symbolCount);
    const int count = variables.names.size();
    setup.variables.names = QStringList(QVector<QString>(count));
    setup.variables.kinds = QVector<Kind>(count, Kind::Symbol);
    setup.variables.atoms = QVector<Variables::Atom>(count);
    for (int v = 0; v < count; ++v) {
        const int position = renumber[std::size_t(v)];
        setup.variables.names[position] = variables.names.at(v);
        setup.variables.kinds[position] = variables.kinds.at(v);
        setup.variables.atoms[position] = variables.atoms.at(v);
    }
    QVector<Multiplicand> renamed;
    for (const Multiplicand& part : parts)
        renamed.append({MPolys::renamed(part.value, renumber), part.power});

    FactorizeFields::Result factorization;
    const Algebra::StopReason stopped = runWork(
        evaluator, controlFor(evaluator, PolynomialTimeLimit),
        [&](Algebra::WorkControl& control) { factorization = FactorizeFields::factor(renamed, setup, control); });
    if (stopped != Algebra::StopReason::None)
        throw Failure{errorForStop(stopped)};
    const bool complete = std::all_of(factorization.factors.cbegin(), factorization.factors.cend(),
                                      [](const FactorizeFields::Factor& f) { return f.proven; });
    if (!complete && evaluator.shouldStopForTimeLimit())
        throw Failure{errorForStop(Algebra::StopReason::TimeLimit)};

    QVector<FactoredForm::Factor> factors;
    for (const FactorizeFields::Factor& factor : factorization.factors) {
        factors.append({PolynomialText::polynomial(factor.polynomial, setup.variables.names), factor.multiplicity,
                        factor.proven ? FactoredForm::Status::Irreducible : FactoredForm::Status::Unresolved});
    }
    auto form = std::make_shared<const FactoredForm>(formDomain(domain),
                                                      QString::fromStdString(factorization.unit.text()), factors);
    Quantity result = Quantity::symbolic(form->expression());
    result.setFactoredForm(std::move(form));
    return result;
}

Quantity factorize(const FactorizeReader::Context& context, const QVector<Span>& arguments)
{
    Request request = readRequest(context, arguments);
    if (!request.domain)
        request.domain = inheritedDomain(context, arguments.first());
    Variables variables;
    if (!request.variable.isEmpty())
        variables.index(request.variable, Kind::Symbol);
    const QVector<Multiplicand> parts = FactorizeReader::readMultiplicands(context, arguments.first(), variables);
    // Multiplying out large powers can be slow: live results stop at their
    // deadline.
    Algebra::WorkControl readControl;
    if (!context.evaluator.timeLimit().isForever())
        readControl = controlFor(context.evaluator, PolynomialTimeLimit);
    MPoly polynomial = FactorizeReader::product(parts, variables, &readControl);

    const QVector<int> symbols = variables.occurring(polynomial, Kind::Symbol);
    const QVector<int> numbers = variables.numbers(polynomial);
    QVector<int> nonreal;
    for (int v : numbers) {
        if (isNonreal(variables, v))
            nonreal.append(v);
    }
    const bool polynomialRequest = request.domain || !request.variable.isEmpty();

    if (symbols.isEmpty()) {
        if (!polynomialRequest || request.domain == Domain::Rational) {
            if (!nonreal.isEmpty() && !polynomialRequest)
                throw Failure{Text::tr("complex numbers cannot be factorized")};
            if (!numbers.isEmpty() && !polynomialRequest)
                throw Failure{Text::tr("%1 is not an integer").arg(constantName(variables, numbers.first()))};
            if (!numbers.isEmpty()) {
                throw Failure{Text::tr("over Q the coefficients must be rational, but they contain %1")
                                  .arg(constantName(variables, numbers.first()))};
            }
        }
        const Domain domain = request.domain.value_or(nonreal.isEmpty() ? Domain::Real : Domain::Complex);
        if (domain == Domain::Real && !nonreal.isEmpty()) {
            throw Failure{Text::tr("over R the coefficients must be real, but they contain %1")
                              .arg(constantName(variables, nonreal.first()))};
        }
        if (numbers.isEmpty()) {
            const BigRational value = polynomial.constant();
            if (polynomialRequest)
                return constantResult(value, domain);
            if (!value.isInteger())
                throw Failure{Text::tr("expected an integer, not %1").arg(PolynomialText::rational(value))};
            return integerResult(context.evaluator, value.numerator());
        }
        if (polynomial.isZero())
            throw Failure{Text::tr("0 cannot be factorized")};
        return numberResult(QString::fromStdString(FactorizeFields::number(polynomial, variables).text()), domain);
    }

    const Domain domain = request.domain.value_or(nonreal.isEmpty() ? Domain::Real : Domain::Complex);
    if (domain == Domain::Rational) {
        if (!numbers.isEmpty()) {
            throw Failure{Text::tr("over Q the coefficients must be rational, but they contain %1")
                              .arg(constantName(variables, numbers.first()))};
        }
        int symbolCount = 0;
        const std::vector<int> renumber = symbolOrder(variables, symbols, request.variable, &symbolCount);
        QStringList names(QVector<QString>(variables.names.size()));
        for (int v = 0; v < variables.names.size(); ++v)
            names[renumber[std::size_t(v)]] = variables.names.at(v);
        polynomial = MPolys::renamed(polynomial, renumber);
        return rationalResult(context.evaluator, polynomial, names);
    }
    if (domain == Domain::Real && !nonreal.isEmpty()) {
        throw Failure{Text::tr("over R the coefficients must be real, but they contain %1")
                          .arg(constantName(variables, nonreal.first()))};
    }
    return fieldResult(context.evaluator, parts, variables, symbols, request.variable, domain);
}

} // namespace

Quantity Factorize::evaluate(const Evaluator& evaluator, const QVector<Opcode>& opcodes, int first,
                             const QVector<Quantity>& constants, const QStringList& identifiers,
                             const QHash<QString, Quantity>* parameters, const EvaluateSpan& evaluateSpan,
                             EvaluationError* error)
{
    error->clear();
    try {
        FactorizeReader::Context context{opcodes, constants, identifiers, parameters, evaluator, evaluateSpan, {}};
        const int end = FactorizeReader::callEnd(context, first);
        const QVector<Span> arguments = FactorizeReader::arguments(context, first + 1, end);
        if (arguments.size() != int(opcodes.at(end).index) || arguments.isEmpty() || arguments.size() > 3)
            throw Failure{{EvaluationError::Kind::WrongArgumentCount, Text::tr("wrong number of arguments")}};
        if (arguments.size() >= 2) {
            // The named variable stays a variable even when it has a value.
            const QString name = FactorizeReader::nameArgument(context, arguments.at(1));
            if (arguments.size() == 3 || !domainFromName(name))
                context.variable = name;
        }
        return factorize(context, arguments);
    } catch (const Failure& failure) {
        *error = failure.message;
    } catch (const Algebra::WorkStopped& stopped) {
        // A live result then shows "too slow".
        if (stopped.reason == Algebra::StopReason::TimeLimit)
            evaluator.shouldStopForTimeLimit();
        *error = errorForStop(stopped.reason);
    } catch (const std::exception&) {
        *error = Text::tr("factorization failed");
    }
    return DMath::nan();
}
