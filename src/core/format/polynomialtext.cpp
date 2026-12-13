// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/format/polynomialtext.h"

#include "base/mathdsl.h"

QString PolynomialText::rational(const Algebra::BigRational& value)
{
    return QString::fromStdString(value.toString());
}

namespace {

QString monomialText(const Algebra::Monomial& monomial, const QStringList& names)
{
    QStringList factors;
    for (std::size_t v = 0; v < monomial.size(); ++v) {
        if (!monomial[v])
            continue;
        QString factor = names.value(int(v));
        if (monomial[v] > 1)
            factor += MathDsl::PowOp + QString::number(monomial[v]);
        factors.append(factor);
    }
    return factors.join(MathDsl::MulOpAl1);
}

} // namespace

QString PolynomialText::polynomial(const Algebra::RadicalPoly& f, const QStringList& names)
{
    if (f.empty())
        return QStringLiteral("0");
    QString text;
    for (const auto& [monomial, coefficient] : f) {
        const QString variables = monomialText(monomial, names);
        const bool first = text.isEmpty();
        if (variables.isEmpty()) {
            const QString constant = QString::fromStdString(coefficient.text());
            if (!first && !constant.startsWith(MathDsl::SubOpAl1))
                text += MathDsl::AddOp;
            text += constant;
            continue;
        }
        if (coefficient.isSum()) {
            if (!first)
                text += MathDsl::AddOp;
            text += MathDsl::GroupStart + QString::fromStdString(coefficient.text()) + MathDsl::GroupEnd
                + MathDsl::MulOpAl1 + variables;
            continue;
        }
        // One term: sign, numerator, radicals, variables, denominator.
        Algebra::BigRational scale = coefficient.rational();
        QString radicals;
        if (!coefficient.isRational()) {
            scale = coefficient.terms().front().coefficient;
            radicals = QString::fromStdString(coefficient.terms().front().monomial.text());
        }
        if (scale.isNegative())
            text += MathDsl::SubOpAl1;
        else if (!first)
            text += MathDsl::AddOp;
        const Algebra::BigRational magnitude = scale.abs();
        QStringList parts;
        if (!magnitude.numerator().isOne())
            parts.append(QString::fromStdString(magnitude.numerator().toString()));
        if (!radicals.isEmpty())
            parts.append(radicals);
        parts.append(variables);
        text += parts.join(MathDsl::MulOpAl1);
        if (!magnitude.denominator().isOne())
            text += MathDsl::DivOp + QString::fromStdString(magnitude.denominator().toString());
    }
    return text;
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
