// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/unitprovenance.h"

#include "core/mathdsl.h"
#include "core/units.h"
#include "math/rational.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

#include <cstdlib>
#include <limits>

bool operator==(const UnitFactor& a, const UnitFactor& b)
{
    return a.unit == b.unit && a.prefix == b.prefix && a.exponent == b.exponent;
}

UnitProvenance* UnitProvenance::create(const UnitFactorList& factors)
{
    if (factors.isEmpty() || !TypedUnits::withinLimits(factors))
        return nullptr;
    UnitProvenance* provenance = new UnitProvenance;
    for (const UnitFactor& factor : factors) {
        provenance->m_factors[provenance->m_size++] = {
            quint16(factor.unit), quint8(factor.prefix), qint8(factor.exponent)};
    }
    return provenance;
}

UnitFactor UnitProvenance::at(int index) const
{
    const PackedFactor& packed = m_factors[index];
    return {UnitId(packed.unit), PrefixId(packed.prefix), int(packed.exponent)};
}

UnitFactorList UnitProvenance::factors() const
{
    UnitFactorList list;
    for (int i = 0; i < m_size; ++i)
        list.append(at(i));
    return list;
}

namespace {

bool sameUnitAndPrefix(const UnitFactor& a, const UnitFactor& b)
{
    return a.unit == b.unit && a.prefix == b.prefix;
}

// Adds a factor, combining it with a factor of the same unit and prefix.
void addFactor(UnitFactorList& list, const UnitFactor& factor)
{
    if (factor.exponent == 0)
        return;
    for (qsizetype i = 0; i < list.size(); ++i) {
        if (!sameUnitAndPrefix(list.at(i), factor))
            continue;
        list[i].exponent += factor.exponent;
        if (list.at(i).exponent == 0)
            list.remove(i);
        return;
    }
    list.append(factor);
}

// Square and cubic units become powers of their length unit, and the
// kilogram becomes the gram with kilo, so that km² and km^2 are the same.
UnitFactor canonicalFactor(UnitId unit, PrefixId prefix, int exponent)
{
    if (prefix != PrefixId::Unknown)
        return {unit, prefix, exponent};
    struct Power {
        UnitId unit;
        UnitId base;
        PrefixId prefix;
        int exponent;
    };
    static const Power powers[] = {
        {UnitId::Kilogram, UnitId::Gram, PrefixId::Kilo, 1},
        {UnitId::SquareMetre, UnitId::Metre, PrefixId::Unknown, 2},
        {UnitId::SquareKilometre, UnitId::Metre, PrefixId::Kilo, 2},
        {UnitId::SquareMillimetre, UnitId::Metre, PrefixId::Milli, 2},
        {UnitId::CubicMetre, UnitId::Metre, PrefixId::Unknown, 3},
        {UnitId::CubicKilometre, UnitId::Metre, PrefixId::Kilo, 3},
        {UnitId::CubicDecimetre, UnitId::Metre, PrefixId::Deci, 3},
        {UnitId::CubicCentimetre, UnitId::Metre, PrefixId::Centi, 3},
        {UnitId::CubicMillimetre, UnitId::Metre, PrefixId::Milli, 3},
        {UnitId::SquareInch, UnitId::Inch, PrefixId::Unknown, 2},
        {UnitId::CubicInch, UnitId::Inch, PrefixId::Unknown, 3},
        {UnitId::SquareFoot, UnitId::Foot, PrefixId::Unknown, 2},
        {UnitId::CubicFoot, UnitId::Foot, PrefixId::Unknown, 3},
        {UnitId::SquareYard, UnitId::Yard, PrefixId::Unknown, 2},
        {UnitId::CubicYard, UnitId::Yard, PrefixId::Unknown, 3},
        {UnitId::SquareMile, UnitId::Mile, PrefixId::Unknown, 2},
        {UnitId::CubicMile, UnitId::Mile, PrefixId::Unknown, 3},
    };
    for (const Power& power : powers) {
        if (power.unit == unit)
            return {power.base, power.prefix, power.exponent * exponent};
    }
    return {unit, prefix, exponent};
}

bool isAngleUnit(UnitId unit)
{
    const QList<UnitQuantity> quantities = unitQuantities(unit);
    return unit == UnitId::RevolutionPerMinute
        || quantities.contains(UnitQuantity::PlaneAngle)
        || quantities.contains(UnitQuantity::SolidAngle);
}

// A factor that may be stored: never an angle, an affine temperature or a
// unit without a dimension.
bool isStorableUnit(UnitId unit)
{
    return unit != UnitId::Unknown
        && !isAngleUnit(unit)
        && !Units::isAffineUnitName(unitName(unit))
        && !Units::unitDimension(unit).isEmpty();
}

// Registered units that read as a product, used only to cancel factors and
// to compare forms, never to choose a unit.
UnitFactorList decomposition(const UnitFactor& factor)
{
    UnitFactorList parts;
    if (factor.prefix != PrefixId::Unknown)
        return parts;
    switch (factor.unit) {
    case UnitId::KilometrePerHour:
        parts = {{UnitId::Metre, PrefixId::Kilo, 1}, {UnitId::Hour, PrefixId::Unknown, -1}};
        break;
    case UnitId::MilePerHour:
        parts = {{UnitId::Mile, PrefixId::Unknown, 1}, {UnitId::Hour, PrefixId::Unknown, -1}};
        break;
    case UnitId::Knot:
        parts = {{UnitId::NauticalMile, PrefixId::Unknown, 1}, {UnitId::Hour, PrefixId::Unknown, -1}};
        break;
    case UnitId::KilowattHour:
        parts = {{UnitId::Watt, PrefixId::Kilo, 1}, {UnitId::Hour, PrefixId::Unknown, 1}};
        break;
    default:
        break;
    }
    for (UnitFactor& part : parts)
        part.exponent *= factor.exponent;
    return parts;
}

// A rank for a prefix, so that closer prefixes can be found: the power of
// ten, or about that for binary prefixes.
int prefixRank(PrefixId prefix)
{
    if (prefix == PrefixId::Unknown)
        return 0;
    for (const UnitPrefixSpec& spec : siPrefixes()) {
        if (spec.id == prefix)
            return spec.power;
    }
    for (const UnitPrefixSpec& spec : binaryIecPrefixes()) {
        if (spec.id == prefix)
            return spec.power * 3 / 10;
    }
    return 0;
}

// Units of one family cancel each other: lengths, areas and volumes, times,
// masses, currents, kelvin temperatures, amounts and luminous intensities.
bool sameFamily(UnitId a, UnitId b)
{
    const UnitDimension& dimension = Units::unitDimension(a);
    if (dimension.size() != 1 || dimension != Units::unitDimension(b))
        return false;
    const UnitQuantity quantity = dimension.firstKey();
    const Rational exponent = dimension.first();
    if (quantity == UnitQuantity::Length)
        return exponent == Rational(1) || exponent == Rational(2) || exponent == Rational(3);
    if (exponent != Rational(1))
        return false;
    switch (quantity) {
    case UnitQuantity::Time:
    case UnitQuantity::Mass:
    case UnitQuantity::ElectricCurrent:
    case UnitQuantity::ThermodynamicTemperature:
    case UnitQuantity::AmountOfSubstance:
    case UnitQuantity::LuminousIntensity:
        return true;
    default:
        return false;
    }
}

// 1 for factors that combine (same unit and prefix), 2 for the same unit
// with another prefix, 3 for units of one family, and 0 otherwise.
int cancelLevel(const UnitFactor& a, const UnitFactor& b)
{
    if (sameUnitAndPrefix(a, b))
        return 1;
    if (a.unit == b.unit)
        return 2;
    return sameFamily(a.unit, b.unit) ? 3 : 0;
}

bool oppositeSigns(const UnitFactor& a, const UnitFactor& b)
{
    return (a.exponent < 0) != (b.exponent < 0);
}

// An order for factors that never depends on where they were typed.
qint64 identityKey(const UnitFactor& factor)
{
    return qint64(factor.unit) * 1000 + prefixRank(factor.prefix) + 500;
}

// Splits one registered unit, such as kph, when one of its parts cancels
// another factor.
bool decomposeOne(UnitFactorList& list)
{
    for (qsizetype c = 0; c < list.size(); ++c) {
        const UnitFactorList parts = decomposition(list.at(c));
        if (parts.isEmpty())
            continue;
        bool helps = false;
        for (const UnitFactor& part : parts) {
            for (qsizetype k = 0; k < list.size() && !helps; ++k) {
                helps = k != c && oppositeSigns(part, list.at(k))
                    && cancelLevel(part, list.at(k)) != 0;
            }
        }
        if (!helps)
            continue;
        list.remove(c);
        for (const UnitFactor& part : parts)
            addFactor(list, part);
        return true;
    }
    return false;
}

// Cancels the best pair of factors on opposite sides, if there is one.
bool cancelOne(UnitFactorList& list)
{
    struct Key {
        int level;
        int distance;
        qint64 low;
        qint64 high;
        bool operator<(const Key& other) const
        {
            if (level != other.level)
                return level < other.level;
            if (distance != other.distance)
                return distance < other.distance;
            if (low != other.low)
                return low < other.low;
            return high < other.high;
        }
    };
    qsizetype bestI = -1;
    qsizetype bestJ = -1;
    Key best{};
    for (qsizetype i = 0; i < list.size(); ++i) {
        for (qsizetype j = i + 1; j < list.size(); ++j) {
            const UnitFactor& a = list.at(i);
            const UnitFactor& b = list.at(j);
            if (!oppositeSigns(a, b))
                continue;
            const int level = cancelLevel(a, b);
            if (level == 0)
                continue;
            const int distance = level == 2
                ? std::abs(prefixRank(a.prefix) - prefixRank(b.prefix)) : 0;
            const qint64 keyA = identityKey(a);
            const qint64 keyB = identityKey(b);
            const Key key{level, distance, qMin(keyA, keyB), qMax(keyA, keyB)};
            if (bestI < 0 || key < best) {
                best = key;
                bestI = i;
                bestJ = j;
            }
        }
    }
    if (bestI < 0)
        return false;
    const int powers = qMin(std::abs(list.at(bestI).exponent), std::abs(list.at(bestJ).exponent));
    list[bestI].exponent += list.at(bestI).exponent < 0 ? powers : -powers;
    list[bestJ].exponent += list.at(bestJ).exponent < 0 ? powers : -powers;
    if (list.at(bestJ).exponent == 0)
        list.remove(bestJ);
    if (list.at(bestI).exponent == 0)
        list.remove(bestI);
    return true;
}

// Reads a trailing exponent such as ², ⁻¹ or ^-1 from a unit name part.
bool splitExponent(const QString& part, QString* base, int* exponent)
{
    *exponent = 1;
    int end = part.size();
    while (end > 0 && MathDsl::isSuperscriptPowerChar(part.at(end - 1)))
        --end;
    if (end < part.size()) {
        QString digits;
        for (int i = end; i < part.size(); ++i) {
            const QChar ch = part.at(i);
            if (ch == MathDsl::PowNeg)
                digits += QLatin1Char('-');
            else if (ch != MathDsl::PowPos)
                digits += MathDsl::superscriptDigitToAscii(ch);
        }
        bool ok = false;
        *exponent = digits.toInt(&ok);
        if (!ok)
            return false;
        *base = part.left(end);
        return !base->isEmpty();
    }
    const int caret = part.indexOf(MathDsl::PowOp);
    if (caret > 0) {
        QString digits = part.mid(caret + 1);
        digits.replace(MathDsl::SubOp, MathDsl::SubOpAl1);
        bool ok = false;
        *exponent = digits.toInt(&ok);
        if (!ok)
            return false;
        *base = part.left(caret);
        return true;
    }
    *base = part;
    return !base->isEmpty();
}

} // namespace

namespace TypedUnits {

LiteralKind literalFactor(const QString& identifier, UnitFactor* factor)
{
    UnitId unit = UnitId::Unknown;
    PrefixId prefix = PrefixId::Unknown;
    if (!Units::unitIdentity(identifier, &unit, &prefix) || unit == UnitId::Unknown)
        return LiteralKind::Unsupported;
    if (isAngleUnit(unit) || Units::isAffineUnitName(unitName(unit))
        || Units::isExplicitAngleUnitName(identifier))
    {
        return LiteralKind::Unsupported;
    }
    if (Units::unitDimension(unit).isEmpty())
        return LiteralKind::Neutral;
    if (factor)
        *factor = canonicalFactor(unit, prefix, 1);
    return LiteralKind::Factor;
}

UnitFactorList product(const UnitFactorList& left, const UnitFactorList& right, bool divide)
{
    UnitFactorList result = left;
    for (UnitFactor factor : right) {
        if (divide)
            factor.exponent = -factor.exponent;
        addFactor(result, factor);
    }
    return result;
}

bool power(const UnitFactorList& factors, const Rational& exponent, UnitFactorList* result)
{
    result->clear();
    if (exponent.isZero())
        return true;
    for (const UnitFactor& factor : factors) {
        const Rational raised = Rational(factor.exponent, 1) * exponent;
        if (!raised.isValid() || raised.denominator() != 1)
            return false;
        result->append({factor.unit, factor.prefix, raised.numerator()});
    }
    return true;
}

UnitFactorList normalized(const UnitFactorList& factors)
{
    UnitFactorList list;
    for (const UnitFactor& factor : factors)
        addFactor(list, factor);
    while (decomposeOne(list) || cancelOne(list)) {
    }
    return list;
}

bool withinLimits(const UnitFactorList& factors)
{
    if (factors.size() > UnitProvenance::MaxFactors)
        return false;
    for (const UnitFactor& factor : factors) {
        if (factor.exponent == 0 || std::abs(factor.exponent) > UnitProvenance::MaxExponent)
            return false;
        if (int(factor.unit) < 0 || int(factor.unit) > std::numeric_limits<quint16>::max()
            || int(factor.prefix) < 0 || int(factor.prefix) > std::numeric_limits<quint8>::max())
        {
            return false;
        }
    }
    return true;
}

bool sameNormalized(const UnitFactorList& a, const UnitFactorList& b)
{
    const UnitFactorList left = normalized(a);
    const UnitFactorList right = normalized(b);
    if (left.size() != right.size())
        return false;
    for (const UnitFactor& factor : left) {
        if (!right.contains(factor))
            return false;
    }
    return true;
}

bool allCoherentSi(const UnitFactorList& factors)
{
    for (const UnitFactor& factor : factors) {
        if (!isCoherentSiUnit(factor.unit))
            return false;
    }
    return true;
}

QMap<UnitQuantity, Rational> dimension(const UnitFactorList& factors)
{
    QMap<UnitQuantity, Rational> result;
    for (const UnitFactor& factor : factors) {
        const UnitDimension& unitDimension = Units::unitDimension(factor.unit);
        for (auto it = unitDimension.constBegin(); it != unitDimension.constEnd(); ++it)
            result[it.key()] += it.value() * Rational(factor.exponent, 1);
    }
    for (auto it = result.begin(); it != result.end();) {
        if (it.value().isZero())
            it = result.erase(it);
        else
            ++it;
    }
    return result;
}

bool factorsForUnitName(const QString& unitName, UnitFactorList* factors)
{
    factors->clear();
    QString part;
    bool divideNext = false;
    bool ok = true;
    const auto endPart = [&] {
        if (part.isEmpty())
            return;
        QString base;
        int exponent = 1;
        UnitFactor factor{};
        if (!splitExponent(part, &base, &exponent)
            || literalFactor(base, &factor) != LiteralKind::Factor)
        {
            ok = false;
        } else {
            factor.exponent *= divideNext ? -exponent : exponent;
            addFactor(*factors, factor);
        }
        part.clear();
        divideNext = false;
    };
    for (const QChar ch : unitName) {
        if (ch == MathDsl::GroupStart || ch == MathDsl::GroupEnd
            || ch == MathDsl::UnitStart || ch == MathDsl::UnitEnd)
        {
            return false;
        }
        if (ch.isSpace() || ch == MathDsl::MulOpAl1 || ch == MathDsl::MulDotOp
            || ch == MathDsl::MulCrossOp)
        {
            endPart();
            continue;
        }
        if (ch == MathDsl::DivOp) {
            endPart();
            divideNext = true;
            continue;
        }
        part.append(ch);
    }
    endPart();
    return ok && !factors->isEmpty();
}

QString text(const UnitFactorList& factors)
{
    QString result;
    for (const UnitFactor& factor : factors) {
        if (!result.isEmpty())
            result += MathDsl::MulDotOp;
        const QString symbol = unitSymbol(factor.unit);
        if (factor.prefix != PrefixId::Unknown)
            result += prefixSymbol(factor.prefix);
        result += symbol.isEmpty() ? ::unitName(factor.unit) : symbol;
        if (factor.exponent != 1) {
            if (factor.exponent < 0)
                result += MathDsl::PowNeg;
            for (const QChar digit : QString::number(std::abs(factor.exponent)))
                result += MathDsl::asciiDigitToSuperscript(digit);
        }
    }
    return result;
}

QJsonArray toJson(const UnitFactorList& factors)
{
    QJsonArray json;
    for (const UnitFactor& factor : factors) {
        QJsonObject item;
        item[QLatin1String("unit")] = ::unitName(factor.unit);
        if (factor.prefix != PrefixId::Unknown)
            item[QLatin1String("prefix")] = prefixName(factor.prefix);
        item[QLatin1String("exp")] = factor.exponent;
        json.append(item);
    }
    return json;
}

bool fromJson(const QJsonArray& json, UnitFactorList* factors)
{
    factors->clear();
    if (json.isEmpty() || json.size() > UnitProvenance::MaxFactors)
        return false;
    for (const QJsonValue& value : json) {
        if (!value.isObject())
            return false;
        const QJsonObject item = value.toObject();
        const QJsonValue unitValue = item.value(QLatin1String("unit"));
        const QJsonValue exponentValue = item.value(QLatin1String("exp"));
        if (!unitValue.isString() || !exponentValue.isDouble())
            return false;
        const QString name = unitValue.toString();
        const UnitId unit = unitId(normalizeUnitName(name));
        if (unit == UnitId::Unknown || ::unitName(unit) != name || !isStorableUnit(unit))
            return false;
        const double exponentNumber = exponentValue.toDouble();
        const int exponent = int(exponentNumber);
        if (double(exponent) != exponentNumber || exponent == 0
            || std::abs(exponent) > UnitProvenance::MaxExponent)
        {
            return false;
        }
        PrefixId prefix = PrefixId::Unknown;
        if (item.contains(QLatin1String("prefix"))) {
            const QJsonValue prefixValue = item.value(QLatin1String("prefix"));
            if (!prefixValue.isString())
                return false;
            prefix = prefixId(prefixValue.toString());
            if (prefix == PrefixId::Unknown || prefixName(prefix) != prefixValue.toString())
                return false;
            const UnitPrefixSpec* spec = nullptr;
            bool binary = false;
            for (const UnitPrefixSpec& candidate : siPrefixes()) {
                if (candidate.id == prefix)
                    spec = &candidate;
            }
            for (const UnitPrefixSpec& candidate : binaryIecPrefixes()) {
                if (candidate.id == prefix) {
                    spec = &candidate;
                    binary = true;
                }
            }
            if (!spec || !unitPrefixPolicyAllows(unitPrefixPolicy(unit), *spec, binary))
                return false;
        }
        addFactor(*factors, canonicalFactor(unit, prefix, exponent));
    }
    return !factors->isEmpty() && withinLimits(*factors);
}

} // namespace TypedUnits
