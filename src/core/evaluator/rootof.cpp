// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/evaluator/rootof.h"

#include "core/evaluator/evaluator.h"
#include "core/evaluator/factorize.h"
#include "core/evaluator/factorizereader.h"
#include "core/format/polynomialtext.h"
#include "math/algebra/rootisolation.h"
#include "math/floatnum/floatconfig.h"

#include <QCoreApplication>
#include <QHash>

#include <memory>
#include <mutex>

using Algebra::BigRational;
using Algebra::IntPoly;
using Algebra::MPoly;
namespace MPolys = Algebra::MPolys;

namespace {

class Text {
    Q_DECLARE_TR_FUNCTIONS(Factorize)
};

// Isolating roots can be slow; plots and repeated results reuse them.
struct Cache {
    std::mutex mutex;
    QHash<QString, std::shared_ptr<Algebra::RootIsolation>> entries;
};

Cache& cache()
{
    static Cache instance;
    return instance;
}

QString key(const IntPoly& f)
{
    QStringList parts;
    for (const Algebra::BigInt& c : f)
        parts.append(QString::fromStdString(c.toString()));
    return parts.join(QLatin1Char(','));
}

std::shared_ptr<Algebra::RootIsolation> isolation(const IntPoly& f, Algebra::WorkControl& control)
{
    const QString name = key(f);
    {
        std::lock_guard<std::mutex> lock(cache().mutex);
        const auto it = cache().entries.constFind(name);
        if (it != cache().entries.constEnd())
            return it.value();
    }
    auto roots = std::make_shared<Algebra::RootIsolation>(f, control);
    std::lock_guard<std::mutex> lock(cache().mutex);
    if (cache().entries.size() > 64)
        cache().entries.clear();
    cache().entries.insert(name, roots);
    return roots;
}

// Boxes are shared through the cache, so refining them takes turns.
std::mutex& refiningMutex()
{
    static std::mutex mutex;
    return mutex;
}

} // namespace

int RootOf::rootCount(const IntPoly& f, Algebra::WorkControl& control)
{
    return isolation(f, control)->count();
}

CNumber RootOf::value(const IntPoly& f, int index, Algebra::WorkControl& control)
{
    const auto roots = isolation(f, control);
    // A few digits more than HNumber keeps, so every shown digit is right.
    constexpr int Digits = DECPRECISION + 6;
    constexpr int Bits = Digits * 10 / 3 + 16;
    Algebra::RootBox box;
    {
        std::lock_guard<std::mutex> lock(refiningMutex());
        box = roots->refine(index - 1, Bits, control);
    }
    const std::string re = Algebra::RootIsolations::decimal(box.reMid(), Digits);
    if (box.real)
        return CNumber(HNumber(re.c_str()));
    const std::string im = Algebra::RootIsolations::decimal(box.imMid(), Digits);
    return CNumber(HNumber(re.c_str()), HNumber(im.c_str()));
}

std::complex<long double> RootOf::approximate(const IntPoly& f, int index, Algebra::WorkControl& control)
{
    const auto roots = isolation(f, control);
    Algebra::RootBox box;
    {
        std::lock_guard<std::mutex> lock(refiningMutex());
        box = roots->refine(index - 1, 80, control);
    }
    return {static_cast<long double>(box.reMid().toDouble()), static_cast<long double>(box.imMid().toDouble())};
}

QString RootOf::text(const IntPoly& f, const QString& variable, int index)
{
    return QStringLiteral("rootof(%1;%2)")
        .arg(PolynomialText::polynomial(MPolys::fromIntPoly(f, 0), {variable}))
        .arg(index);
}

Quantity Factorize::evaluateRootOf(const Evaluator& evaluator, const QVector<Opcode>& opcodes, int first,
                                   const QVector<Quantity>& constants, const QStringList& identifiers,
                                   const QHash<QString, Quantity>* parameters, const EvaluateSpan& evaluateSpan,
                                   EvaluationError* error)
{
    error->clear();
    try {
        FactorizeReader::Context context{opcodes, constants, identifiers, parameters, evaluator, evaluateSpan, {}};
        const int end = FactorizeReader::callEnd(context, first);
        const QVector<FactorizeReader::Span> arguments = FactorizeReader::arguments(context, first + 1, end);
        if (arguments.size() != 2 || int(opcodes.at(end).index) != 2)
            throw FactorizeReader::Failure{{EvaluationError::Kind::WrongArgumentCount,
                                            Text::tr("wrong number of arguments")}};

        // Names in the polynomial are variables, even when they have values.
        FactorizeReader::Context polynomialContext = context;
        polynomialContext.namesAreSymbols = true;
        FactorizeReader::Variables variables;
        const MPoly polynomial = FactorizeReader::read(polynomialContext, arguments.at(0), variables);
        const QVector<int> symbols = variables.occurring(polynomial, FactorizeReader::Kind::Symbol);
        for (int v = 0; v < variables.names.size(); ++v) {
            if (variables.kinds.at(v) != FactorizeReader::Kind::Symbol && polynomial.dependsOn(v))
                throw FactorizeReader::Failure{Text::tr("the coefficients must be rational")};
        }
        if (symbols.size() != 1)
            throw FactorizeReader::Failure{Text::tr("expected a polynomial in one variable")};

        FactorizeReader::Variables indexVariables;
        const MPoly indexValue = FactorizeReader::read(context, arguments.at(1), indexVariables);
        const BigRational index = indexValue.constant();
        if (!indexValue.isConstant() || !index.isInteger() || index < BigRational(1)
            || !index.numerator().fitsInt64())
            throw FactorizeReader::Failure{Text::tr("the index must be a whole number from 1")};

        const IntPoly f = MPolys::toIntPoly(MPolys::integerPrimitive(polynomial), symbols.first());
        Algebra::WorkControl control;
        const QDeadlineTimer limit = evaluator.timeLimit();
        control.setDeadline(Algebra::WorkControl::Clock::now()
                            + (limit.isForever() ? std::chrono::milliseconds(20000)
                                                 : std::chrono::milliseconds(qMax<qint64>(0, limit.remainingTime()))));
        const int count = RootOf::rootCount(f, control);
        if (index.numerator().toInt64() > count) {
            throw FactorizeReader::Failure{
                Text::tr("index out of range (expected 1–%n)", nullptr, count)};
        }
        Quantity result(RootOf::value(f, int(index.numerator().toInt64()), control));
        // The value is rounded; the root itself is exact.
        result.markApproximate();
        return result;
    } catch (const FactorizeReader::Failure& failure) {
        *error = failure.message;
    } catch (const Algebra::WorkStopped& stopped) {
        if (stopped.reason == Algebra::StopReason::TimeLimit)
            evaluator.shouldStopForTimeLimit();
        *error = Text::tr("the roots could not be isolated in time");
    } catch (const std::exception&) {
        *error = Text::tr("the roots could not be isolated");
    }
    return DMath::nan();
}
