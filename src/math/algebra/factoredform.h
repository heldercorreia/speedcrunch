// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef MATH_ALGEBRA_FACTOREDFORM_H
#define MATH_ALGEBRA_FACTOREDFORM_H

#include <QJsonObject>
#include <QString>
#include <QVector>

#include <memory>

// The result of factor(): a product of factors with exponents. Each base
// is a SpeedCrunch expression, so the whole product is valid input. A
// Quantity carries it next to its value; display code shows it instead of
// the value, and any calculation with the value drops it.
class FactoredForm {
public:
    enum class Domain : quint8 {
        Integer,  // prime factors of an integer
        Rational, // Q
        Real,     // R
        Complex   // C
    };

    enum class Status : quint8 {
        Prime,         // an integer with a primality proof
        ProbablePrime, // an integer that passed Baillie-PSW, without a proof
        Composite,     // an integer known to be composite but not split
        Irreducible,   // a polynomial proven irreducible over the domain
        Unresolved     // a polynomial factor not proven irreducible
    };

    struct Factor {
        QString base;
        int exponent = 1;
        Status status = Status::Prime;

        bool operator==(const Factor& other) const
        {
            return base == other.base && exponent == other.exponent && status == other.status;
        }
    };

    FactoredForm() = default;
    FactoredForm(Domain domain, QString unit, QVector<Factor> factors);

    Domain domain() const { return m_domain; }
    // The constant in front: empty for 1, "-1", "2", "1/2", "i", ...
    const QString& unit() const { return m_unit; }
    const QVector<Factor>& factors() const { return m_factors; }

    // The whole product in SpeedCrunch syntax, such as 2^3*3^2*5.
    const QString& expression() const { return m_expression; }
    // True when some factor may still split.
    bool isComplete() const;
    bool hasStatus(Status status) const;
    QStringList basesWithStatus(Status status) const;

    QJsonObject serialize() const;
    // Null for invalid data.
    static std::shared_ptr<const FactoredForm> deSerialize(const QJsonObject& json);

    bool operator==(const FactoredForm& other) const
    {
        return m_domain == other.m_domain && m_unit == other.m_unit && m_factors == other.m_factors;
    }

    static QString domainKey(Domain domain);
    static QString statusKey(Status status);

private:
    void buildExpression();

    Domain m_domain = Domain::Integer;
    QString m_unit;
    QVector<Factor> m_factors;
    QString m_expression;
};

#endif // MATH_ALGEBRA_FACTOREDFORM_H
