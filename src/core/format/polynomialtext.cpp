// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/format/polynomialtext.h"

#include "base/mathdsl.h"

QString PolynomialText::rational(const Algebra::BigRational& value)
{
    return QString::fromStdString(value.toString());
}

QString PolynomialText::polynomial(const Algebra::MPoly& f, const QStringList& names)
{
    if (f.isZero())
        return QStringLiteral("0");
    QString text;
    bool first = true;
    for (const auto& [monomial, coefficient] : f.terms()) {
        QStringList factors;
        for (std::size_t v = 0; v < monomial.size(); ++v) {
            if (!monomial[v])
                continue;
            QString factor = names.value(int(v));
            if (monomial[v] > 1)
                factor += MathDsl::PowOp + QString::number(monomial[v]);
            factors.append(factor);
        }
        const Algebra::BigRational magnitude = coefficient.abs();
        if (factors.isEmpty() || !magnitude.isOne())
            factors.prepend(rational(magnitude));
        if (coefficient.isNegative())
            text += MathDsl::SubOpAl1;
        else if (!first)
            text += MathDsl::AddOp;
        text += factors.join(MathDsl::MulOpAl1);
        first = false;
    }
    return text;
}
