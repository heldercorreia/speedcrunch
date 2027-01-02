// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_SYMBOLICCALCULUS_H
#define CORE_SYMBOLICCALCULUS_H

#include "core/evaluator/evaluationerror.h"
#include "core/evaluator/opcode.h"
#include "math/quantity.h"

#include <functional>
#include <optional>

class Evaluator;
struct UnitRatio;

namespace SymbolicCalculus {

inline constexpr int MaxSourceLength = 16384;
using EvaluateSpan = std::function<Quantity(int first, int count, const QString& variable,
                                           const Quantity& value)>;
using UnitLookup = std::function<bool(const QString&, Quantity*)>;
using VariableLookup = std::function<std::optional<Quantity>(const QString&)>;

bool isNamedInfinity(const QString& name);

Quantity evaluate(const Evaluator&, const QVector<Opcode>&, int first,
                  const QVector<Quantity>&, const QStringList& identifiers,
                  const EvaluateSpan&, const UnitLookup&, const VariableLookup&, EvaluationError* error);

Quantity sumInfinite(const Evaluator&, const QVector<Opcode>&, int first, int end,
                     const QVector<Quantity>&, const QStringList& identifiers,
                     const Quantity& lower, const Quantity& upper, const UnitLookup&,
                     const VariableLookup&, EvaluationError* error);

std::optional<Quantity> product(const Evaluator&, const QVector<Opcode>&, int first, int end,
                                const QVector<Quantity>&, const QStringList& identifiers,
                                const Quantity& lower, const Quantity& upper, const UnitLookup&,
                                const VariableLookup&, EvaluationError* error);

void refineExactPower(const Evaluator&, const QVector<Opcode>&, const QVector<Quantity>&,
                      const QStringList& identifiers, const UnitLookup&, const Quantity& exponent,
                      Quantity& result);

void refineRule3(const Evaluator&, const QVector<Opcode>&, int firstArgument, int end,
                 const QVector<Quantity>& constants, const QStringList& identifiers,
                 const QVector<Quantity>& arguments, const UnitLookup&, const VariableLookup&,
                 Quantity& result);

void refineUnitAttachment(const Evaluator&, const QVector<Opcode>&, int attachmentOpcode,
                          const QVector<Quantity>& constants,
                          const QStringList& identifiers, const VariableLookup&,
                          const Quantity& amount, const UnitRatio& scale, Quantity& result);

void refineUnitConversion(const Quantity& source, const UnitRatio& sourceScale,
                          const UnitRatio& targetScale, bool reciprocal, Quantity& result);

}

#endif
