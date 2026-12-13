// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_EVALUATOR_FACTORIZEFIELDS_H
#define CORE_EVALUATOR_FACTORIZEFIELDS_H

#include "core/evaluator/factorizereader.h"
#include "math/algebra/radicalexpression.h"
#include "math/algebra/workcontrol.h"

#include <QStringList>

#include <vector>

// Factorization over R and C. The polynomial is first factored over Q,
// with π and e as independent variables; each factor is then split with
// exact roots: radicals where they exist, rootof() otherwise. Factors whose
// coefficients have radicals, i or rootof() are split when they have degree
// 1 or 2, or, over C, when only i occurs.
namespace FactorizeFields {

enum class Field { Real, Complex };

struct Factor {
    // A polynomial in the symbols.
    Algebra::RadicalPoly polynomial;
    int multiplicity = 1;
    // Irreducibility proven, else the factor may split further.
    bool proven = true;
};

struct Result {
    Algebra::RadicalExpression unit = Algebra::RadicalExpression(1);
    std::vector<Factor> factors;
};

struct Setup {
    Field field = Field::Real;
    // Variables below this are symbols; the others are numbers.
    int symbolCount = 0;
    // The names, kinds and values of all variables.
    FactorizeReader::Variables variables;
};

// Factors the product of the multiplicands. Stops at the time limit with
// factors that are not proven; cancellation throws WorkStopped.
Result factor(const QVector<FactorizeReader::Multiplicand>& multiplicands, const Setup& setup,
              Algebra::WorkControl& control);

// A polynomial in numbers only, such as 3*i+2, as one number: 2+3*i.
Algebra::RadicalExpression number(const Algebra::MPoly& value, const FactorizeReader::Variables& variables);

// True when a factor goes before another in a result.
bool factorBefore(const Factor& a, const Factor& b);

} // namespace FactorizeFields

#endif // CORE_EVALUATOR_FACTORIZEFIELDS_H
