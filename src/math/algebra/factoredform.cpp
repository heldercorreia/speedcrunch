// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "math/algebra/factoredform.h"

#include "base/mathdsl.h"

#include <QJsonArray>

#include <algorithm>

namespace {

const char* const DomainKeys[] = {"integer", "rational", "real", "complex"};
const char* const StatusKeys[] = {"prime", "probable_prime", "composite", "irreducible", "unresolved"};

bool isIdentifierChar(QChar c)
{
    return c.isLetterOrNumber() || c == QLatin1Char('_');
}

// True when the text needs no parentheses as a factor or power base: a
// number, a name, or one function call.
bool isAtom(const QString& text)
{
    if (text.isEmpty())
        return false;
    if (std::all_of(text.cbegin(), text.cend(), [](QChar c) { return c.isDigit(); }))
        return true;
    if (!text.at(0).isLetter())
        return false;
    int i = 0;
    while (i < text.size() && isIdentifierChar(text.at(i)))
        ++i;
    if (i == text.size())
        return true;
    if (text.at(i) != MathDsl::GroupStart || !text.endsWith(MathDsl::GroupEnd))
        return false;
    // The opening parenthesis must close at the very end.
    int depth = 0;
    for (int k = i; k < text.size(); ++k) {
        if (text.at(k) == MathDsl::GroupStart)
            ++depth;
        else if (text.at(k) == MathDsl::GroupEnd && --depth == 0)
            return k == text.size() - 1;
    }
    return false;
}

// A leading constant can stand before the factors without parentheses
// unless it is a sum, such as 2+i.
bool isSum(const QString& text)
{
    int depth = 0;
    for (int k = 1; k < text.size(); ++k) {
        const QChar c = text.at(k);
        if (c == MathDsl::GroupStart)
            ++depth;
        else if (c == MathDsl::GroupEnd)
            --depth;
        else if (depth == 0 && (c == MathDsl::AddOp || c == MathDsl::SubOpAl1))
            return true;
    }
    return false;
}

} // namespace

FactoredForm::FactoredForm(Domain domain, QString unit, QVector<Factor> factors)
    : m_domain(domain)
    , m_unit(std::move(unit))
    , m_factors(std::move(factors))
{
    if (m_unit == QLatin1String("1"))
        m_unit.clear();
    buildExpression();
}

void FactoredForm::buildExpression()
{
    QStringList parts;
    // A lone factor needs no parentheses: x^2-2.
    const bool lone = m_factors.size() == 1 && m_factors.first().exponent == 1 && m_unit.isEmpty();
    for (const Factor& factor : m_factors) {
        QString base = factor.base;
        if (!lone && !isAtom(base))
            base = QString(MathDsl::GroupStart) + base + MathDsl::GroupEnd;
        if (factor.exponent != 1)
            base += MathDsl::PowOp + QString::number(factor.exponent);
        parts.append(base);
    }
    const QString product = parts.join(MathDsl::MulOpAl1);
    if (product.isEmpty()) {
        m_expression = m_unit.isEmpty() ? QStringLiteral("1") : m_unit;
        return;
    }
    if (m_unit.isEmpty()) {
        m_expression = product;
    } else if (m_unit == QLatin1String("-1") && m_domain != Domain::Integer) {
        m_expression = QString(MathDsl::SubOpAl1) + product;
    } else {
        // A sum or a fraction in front gets parentheses: (1/4)*(x-2).
        QString unit = m_unit;
        if (isSum(unit) || unit.contains(MathDsl::DivOp))
            unit = QString(MathDsl::GroupStart) + unit + MathDsl::GroupEnd;
        m_expression = unit + MathDsl::MulOpAl1 + product;
    }
}

bool FactoredForm::isComplete() const
{
    return !hasStatus(Status::Composite) && !hasStatus(Status::Unresolved);
}

bool FactoredForm::hasStatus(Status status) const
{
    return std::any_of(m_factors.cbegin(), m_factors.cend(),
                       [status](const Factor& factor) { return factor.status == status; });
}

QStringList FactoredForm::basesWithStatus(Status status) const
{
    QStringList bases;
    for (const Factor& factor : m_factors) {
        if (factor.status == status)
            bases.append(factor.base);
    }
    return bases;
}

QString FactoredForm::domainKey(Domain domain)
{
    return QLatin1String(DomainKeys[int(domain)]);
}

QString FactoredForm::statusKey(Status status)
{
    return QLatin1String(StatusKeys[int(status)]);
}

QJsonObject FactoredForm::serialize() const
{
    QJsonObject json;
    json[QLatin1String("domain")] = domainKey(m_domain);
    if (!m_unit.isEmpty())
        json[QLatin1String("unit")] = m_unit;
    QJsonArray factors;
    for (const Factor& factor : m_factors) {
        QJsonObject entry;
        entry[QLatin1String("base")] = factor.base;
        entry[QLatin1String("exponent")] = factor.exponent;
        entry[QLatin1String("status")] = statusKey(factor.status);
        factors.append(entry);
    }
    json[QLatin1String("factors")] = factors;
    return json;
}

std::shared_ptr<const FactoredForm> FactoredForm::deSerialize(const QJsonObject& json)
{
    const QString domainText = json.value(QLatin1String("domain")).toString();
    const auto domainIt = std::find(std::begin(DomainKeys), std::end(DomainKeys), domainText);
    if (domainIt == std::end(DomainKeys))
        return nullptr;
    QVector<Factor> factors;
    for (const QJsonValue& value : json.value(QLatin1String("factors")).toArray()) {
        const QJsonObject entry = value.toObject();
        const QString statusText = entry.value(QLatin1String("status")).toString();
        const auto statusIt = std::find(std::begin(StatusKeys), std::end(StatusKeys), statusText);
        const QString base = entry.value(QLatin1String("base")).toString();
        const int exponent = entry.value(QLatin1String("exponent")).toInt(0);
        if (statusIt == std::end(StatusKeys) || base.isEmpty() || exponent < 1)
            return nullptr;
        factors.append({base, exponent, Status(statusIt - std::begin(StatusKeys))});
    }
    return std::make_shared<const FactoredForm>(Domain(domainIt - std::begin(DomainKeys)),
                                                json.value(QLatin1String("unit")).toString(), factors);
}
