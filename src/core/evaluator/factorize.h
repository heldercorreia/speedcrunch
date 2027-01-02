// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_EVALUATOR_FACTORIZE_H
#define CORE_EVALUATOR_FACTORIZE_H

#include "core/evaluator/evaluationerror.h"
#include "core/evaluator/opcode.h"
#include "math/quantity.h"

#include <QHash>
#include <QStringList>
#include <QVector>

#include <functional>

class Evaluator;

// factorize() and its alias factor(). The arguments are read from the
// opcodes, not evaluated first, so that names can stay symbols.
namespace Factorize {

// Evaluates a part of an argument that has no symbols.
using EvaluateSpan = std::function<Quantity(int first, int count)>;

// Runs the call that starts at the Factor opcode `first`. Sets error and
// returns NaN on failure.
Quantity evaluate(const Evaluator& evaluator, const QVector<Opcode>& opcodes, int first,
                  const QVector<Quantity>& constants, const QStringList& identifiers,
                  const QHash<QString, Quantity>* parameters, const EvaluateSpan& evaluateSpan,
                  EvaluationError* error);

// rootof(polynomial; index): the root with this index of a polynomial with
// rational coefficients, as a number. Real roots come first in increasing
// order, then the others by real part and imaginary part.
Quantity evaluateRootOf(const Evaluator& evaluator, const QVector<Opcode>& opcodes, int first,
                        const QVector<Quantity>& constants, const QStringList& identifiers,
                        const QHash<QString, Quantity>* parameters, const EvaluateSpan& evaluateSpan,
                        EvaluationError* error);

} // namespace Factorize

#endif // CORE_EVALUATOR_FACTORIZE_H
