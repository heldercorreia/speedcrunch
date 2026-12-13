// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_EVALUATOR_FACTORIZEREADER_H
#define CORE_EVALUATOR_FACTORIZEREADER_H

#include "core/evaluator/opcode.h"
#include "math/algebra/mpoly.h"
#include "math/quantity.h"

#include <QHash>
#include <QStringList>
#include <QVector>

#include <functional>
#include <optional>

class Evaluator;

// Reads the arguments of factorize() as exact polynomials. Names without a
// value become variables. Constants such as i and π become variables of
// their own kind, with i^2 = -1 applied, so that the reader stays exact.
namespace FactorizeReader {

enum class Kind : quint8 {
    Symbol,
    ImaginaryUnit,
    Pi,
    E
};

struct Variables {
    QStringList names;
    QVector<Kind> kinds;

    // The index of a variable, added when it is new.
    int index(const QString& name, Kind kind);
    // The variables of a kind that occur in a polynomial.
    QVector<int> occurring(const Algebra::MPoly& polynomial, Kind kind) const;
};

struct Failure {
    QString message;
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
};

int callEnd(const Context& context, int first);
QVector<Span> arguments(const Context& context, int first, int end);
// The name when the span is a single name, else empty.
QString nameArgument(const Context& context, Span span);

// Throws Failure.
Algebra::MPoly read(const Context& context, Span span, Variables& variables);

// The exact value of a stored real number, when it has one.
std::optional<Algebra::BigRational> exactNumber(const Quantity& value);

} // namespace FactorizeReader

#endif // CORE_EVALUATOR_FACTORIZEREADER_H
