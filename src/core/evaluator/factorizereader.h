// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_EVALUATOR_FACTORIZEREADER_H
#define CORE_EVALUATOR_FACTORIZEREADER_H

#include "core/evaluator/evaluationerror.h"
#include "core/evaluator/opcode.h"
#include "math/algebra/mpoly.h"
#include "math/quantity.h"

#include <QHash>
#include <QStringList>
#include <QVector>

#include <complex>
#include <functional>
#include <optional>

class Evaluator;

// Reads the arguments of factorize() as exact polynomials. Names without a
// value become variables. Numbers such as i, π, sqrt(2) and rootof(...)
// become variables of their own kind, so that the reader stays exact. The
// reader applies i^2 = -1 and the powers of radicals: each integer p under
// a root has one variable p^(1/N), and sqrt(2)*root(4;2) reads as
// (2^(1/4))^3.
namespace FactorizeReader {

enum class Kind : quint8 {
    Symbol,
    ImaginaryUnit,
    Pi,
    E,
    // base^(1/index) for an integer base > 1.
    Radical,
    // Another number, such as rootof(x^5-x-1;1) or real(...), kept as text.
    Named
};

struct Variables {
    struct Atom {
        Algebra::BigInt base;
        int index = 0;
        std::complex<long double> value;
    };

    QStringList names;
    QVector<Kind> kinds;
    QVector<Atom> atoms;

    // The index of a variable, added when it is new.
    int index(const QString& name, Kind kind);
    // The variables of a kind that occur in a polynomial.
    QVector<int> occurring(const Algebra::MPoly& polynomial, Kind kind) const;
    // True for numbers: all kinds but Symbol.
    bool isNumber(int variable) const { return kinds.at(variable) != Kind::Symbol; }
    // True for the numbers that make a coefficient algebraic: i, radicals
    // and named numbers.
    bool isAlgebraic(int variable) const;
    // The variables that are numbers and occur in a polynomial.
    QVector<int> numbers(const Algebra::MPoly& polynomial) const;
};

struct Failure {
    EvaluationError message;
};

struct Span {
    int first;
    int end;
};

struct Context {
    const QVector<Opcode>& opcodes;
    const QVector<Quantity>& constants;
    const QStringList& identifiers;
    const QHash<QString, Quantity>* parameters;
    const Evaluator& evaluator;
    // Evaluates a part of an argument that has no variables.
    std::function<Quantity(int first, int count)> evaluateSpan;
    // This name stays a variable even when it has a value.
    QString variable;
    // Every name that is not a constant or function is a variable, as in
    // the polynomial of rootof().
    bool namesAreSymbols = false;
};

// A factor of a product as written, with its power.
struct Multiplicand {
    Algebra::MPoly value;
    int power = 1;
};

int callEnd(const Context& context, int first);
QVector<Span> arguments(const Context& context, int first, int end);
// The name when the span is a single name, else empty.
QString nameArgument(const Context& context, Span span);

// Throws Failure.
Algebra::MPoly read(const Context& context, Span span, Variables& variables);
// The factors of a product, as written; reads other expressions as one
// factor. Throws Failure.
QVector<Multiplicand> readMultiplicands(const Context& context, Span span, Variables& variables);
// The product of the multiplicands with the relations of the numbers
// applied. Throws WorkStopped when the control stops it.
Algebra::MPoly product(const QVector<Multiplicand>& multiplicands, const Variables& variables,
                       Algebra::WorkControl* control = nullptr);

// The exact value of a stored real number, when it has one.
std::optional<Algebra::BigRational> exactNumber(const Quantity& value);

} // namespace FactorizeReader

#endif // CORE_EVALUATOR_FACTORIZEREADER_H
