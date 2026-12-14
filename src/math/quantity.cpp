// SPDX-FileCopyrightText: 2016-2018, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later



#include "quantity.h"

#include "base/complexform.h"
#include "base/unicodechars.h"
#include "base/mathdsl.h"
#include "base/regexpatterns.h"
#include "math/algebra/factoredform.h"
#include "math/floatnum/floatconfig.h"
#include "math/units/unitdisplayoptions.h"
#include "math/units/unitdisplayformat.h"
#include "math/units/unitprefixes.h"
#include "math/units/unitprovenance.h"
#include "rational.h"
#include "zeta.h"
#include "math/units/units.h"

#include <QMutex>
#include <QRegularExpression>
#include <QJsonArray>
#include <QStringList>

#include <algorithm>
#include <utility>

#include <limits>
#include <optional>

#define RATIONAL_TOL HNumber("1e-20")

#define ENSURE_DIMENSIONLESS(x) \
    if (!(x).isDimensionless()) \
        return DMath::nan(InvalidDimension);

#define ENSURE_SAME_DIMENSION(x, y) \
    if ((!(x).sameDimension(y))) \
        return DMath::nan(DimensionMismatch);

namespace {

enum class SemanticUnitKind {
    None,
    Frequency,
    Activity,
    AbsorbedDose,
    EquivalentDose,
    ActivePower,
    ApparentPower,
    ReactivePower
};

enum class InformationUnitFamily {
    None,
    Bit,
    Byte
};

// The built-in unit and prefix that the unit name of a quantity gives,
// through prefixes and aliases, as kHz or kilohertz for the hertz.
bool unitNameIdentity(const Quantity& q, UnitId* id, PrefixId* prefix)
{
    if (!q.hasUnit())
        return false;
    const QString name = q.unitName().trimmed();
    UnitId unit = unitIdForName(name);
    PrefixId unitPrefix = PrefixId::Unknown;
    if (unit == UnitId::Unknown && !Units::unitIdentity(name, &unit, &unitPrefix))
        return false;
    if (unit == UnitId::Unknown)
        return false;
    *id = unit;
    *prefix = unitPrefix;
    return true;
}

// A conversion to a user unit, as 1[kW] -> VA after a user unit VA, has an
// unsupported typed unit, while a conversion to a built-in unit keeps the
// typed unit of its target. Such a quantity never names a built-in unit, even
// when the user unit has exactly the built-in scale.
bool isUserUnitConversion(const Quantity& q)
{
    return q.unitOrigin() == UnitOrigin::Explicit && q.typedUnitState() == TypedUnitState::Unsupported;
}

// True when a quantity whose name gives a built-in unit in the unit registry
// really has that unit, and not a user unit saved with the same name, as VA
// saved as 2 W. The metadata of a conversion to a user unit decides first.
// Otherwise the scales must be equal, as HNumber compares them, to its full
// working precision: there is no tolerance, so a user unit that differs in
// any stored digit is never the built-in unit. Built-in and prefix scales are
// exact, and unit powers are computed exactly.
bool hasIdentityScale(const Quantity& q, UnitId id, PrefixId prefix)
{
    return !isUserUnitConversion(q) && q.unit() == Units::unitScale(id) * Units::prefixScale(prefix);
}

// The built-in units of the two operands of a product, with any prefix, as
// kW or milliwatt for the watt, for the rules that name a product such as N·m
// or W·s. Each name is looked up once, and a scale only when a rule matches.
class ProductOperands {
public:
    ProductOperands(const Quantity& left, const Quantity& right)
        : m_operands{&left, &right}
    {
    }

    // True when one operand is the first unit and the other the second.
    bool isPair(UnitId first, UnitId second)
    {
        const UnitId left = unit(0);
        const UnitId right = unit(1);
        if (!((left == first && right == second) || (left == second && right == first)))
            return false;
        return hasOwnScale(0) && hasOwnScale(1);
    }

    // True when the operand on the given side (0 or 1) is the unit.
    bool is(int side, UnitId expected) { return unit(side) == expected && hasOwnScale(side); }

private:
    UnitId unit(int side)
    {
        if (!m_found[side]) {
            m_found[side] = true;
            if (!unitNameIdentity(*m_operands[side], &m_units[side], &m_prefixes[side]))
                m_units[side] = UnitId::Unknown;
        }
        return m_units[side];
    }

    bool hasOwnScale(int side)
    {
        return hasIdentityScale(*m_operands[side], m_units[side], m_prefixes[side]);
    }

    const Quantity* m_operands[2];
    UnitId m_units[2] = {UnitId::Unknown, UnitId::Unknown};
    PrefixId m_prefixes[2] = {PrefixId::Unknown, PrefixId::Unknown};
    bool m_found[2] = {false, false};
};

// The kind of a unit that has the dimension of another unit but another
// meaning, as Hz and Bq. Only from the name; the scale is not checked.
SemanticUnitKind semanticUnitKind(const Quantity& q, UnitId* id, PrefixId* prefix)
{
    if (!q.hasUnit())
        return SemanticUnitKind::None;
    // Every name of these units, with or without a prefix, ends with its
    // symbol or registry name, so other names skip the lookup.
    static const QStringList endings = [] {
        QStringList list;
        for (const UnitId unit : {UnitId::Watt, UnitId::VoltAmpere, UnitId::VoltAmpereReactive, UnitId::Hertz,
                                  UnitId::Becquerel, UnitId::Gray, UnitId::Sievert})
        {
            list << unitSymbol(unit) << ::unitName(unit);
        }
        return list;
    }();
    const QString name = q.unitName().trimmed();
    if (std::none_of(endings.cbegin(), endings.cend(),
                     [&name](const QString& ending) { return name.endsWith(ending, Qt::CaseInsensitive); }))
    {
        return SemanticUnitKind::None;
    }
    if (!unitNameIdentity(q, id, prefix))
        return SemanticUnitKind::None;
    switch (*id) {
    case UnitId::Watt:
        return SemanticUnitKind::ActivePower;
    case UnitId::VoltAmpere:
        return SemanticUnitKind::ApparentPower;
    case UnitId::VoltAmpereReactive:
        return SemanticUnitKind::ReactivePower;
    case UnitId::Hertz:
        return SemanticUnitKind::Frequency;
    case UnitId::Becquerel:
        return SemanticUnitKind::Activity;
    case UnitId::Gray:
        return SemanticUnitKind::AbsorbedDose;
    case UnitId::Sievert:
        return SemanticUnitKind::EquivalentDose;
    default:
        return SemanticUnitKind::None;
    }
}

// The kind of a built-in unit with the dimension of another unit but another
// meaning, as Hz and Bq, whatever its prefix. None for a user unit saved with
// a built-in name.
SemanticUnitKind semanticUnitKind(const Quantity& q)
{
    UnitId id = UnitId::Unknown;
    PrefixId prefix = PrefixId::Unknown;
    const SemanticUnitKind kind = semanticUnitKind(q, &id, &prefix);
    return kind != SemanticUnitKind::None && hasIdentityScale(q, id, prefix) ? kind : SemanticUnitKind::None;
}

// True when two quantities have units of two kinds that are never added or
// subtracted, as W and VA, Hz and Bq, or Gy and Sv, whatever their prefixes
// or aliases. The scales are only checked for such a pair.
bool haveConflictingSemanticKinds(const Quantity& a, const Quantity& b)
{
    UnitId idA = UnitId::Unknown;
    UnitId idB = UnitId::Unknown;
    PrefixId prefixA = PrefixId::Unknown;
    PrefixId prefixB = PrefixId::Unknown;
    const SemanticUnitKind kindA = semanticUnitKind(a, &idA, &prefixA);
    if (kindA == SemanticUnitKind::None)
        return false;
    const SemanticUnitKind kindB = semanticUnitKind(b, &idB, &prefixB);
    if (kindB == SemanticUnitKind::None || kindA == kindB)
        return false;
    return hasIdentityScale(a, idA, prefixA) && hasIdentityScale(b, idB, prefixB);
}

InformationUnitFamily informationUnitFamily(const QString& unitName)
{
    QString n = unitName.trimmed();
    if (n.startsWith(MathDsl::GroupStart) && n.endsWith(MathDsl::GroupEnd) && n.size() > 2)
        n = n.mid(1, n.size() - 2).trimmed();
    if (n.isEmpty())
        return InformationUnitFamily::None;

    if (n.endsWith(QLatin1String("byte"), Qt::CaseInsensitive)
        || n.endsWith(QLatin1Char('B')))
        return InformationUnitFamily::Byte;
    if (n.endsWith(QLatin1String("bit"), Qt::CaseInsensitive)
        || n.endsWith(QLatin1Char('b')))
        return InformationUnitFamily::Bit;
    return InformationUnitFamily::None;
}

const char* unitOriginKey(UnitOrigin origin)
{
    switch (origin) {
    case UnitOrigin::Derived: return "derived";
    case UnitOrigin::Typed: return "typed";
    case UnitOrigin::Semantic: return "semantic";
    case UnitOrigin::Explicit: return "explicit";
    case UnitOrigin::Legacy: return "legacy";
    case UnitOrigin::None:
    case UnitOrigin::Unknown:
        break;
    }
    return "unknown";
}

bool unitOriginFromKey(const QString& key, UnitOrigin* origin)
{
    for (const UnitOrigin candidate : {UnitOrigin::Unknown, UnitOrigin::Derived, UnitOrigin::Typed,
                                       UnitOrigin::Semantic, UnitOrigin::Explicit, UnitOrigin::Legacy}) {
        if (key == QLatin1String(unitOriginKey(candidate))) {
            *origin = candidate;
            return true;
        }
    }
    return false;
}

// Compares dimensions, ignoring zero exponents.
bool sameCleanDimension(const QMap<UnitQuantity, Rational>& a, const QMap<UnitQuantity, Rational>& b)
{
    const auto clean = [](const QMap<UnitQuantity, Rational>& dimension) {
        QMap<UnitQuantity, Rational> result;
        for (auto it = dimension.constBegin(); it != dimension.constEnd(); ++it) {
            if (!it.value().isZero())
                result.insert(it.key(), it.value());
        }
        return result;
    };
    return clean(a) == clean(b);
}

bool hasNonZeroDimension(const QMap<UnitQuantity, Rational>& dimension)
{
    for (auto it = dimension.constBegin(); it != dimension.constEnd(); ++it) {
        if (!it.value().isZero())
            return true;
    }
    return false;
}

// The named-unit caches below hold only what depends on their keys: a unit
// name, or a dimension with the unit notation. Built-in units never change
// while SpeedCrunch runs, user units never reach these lookups (they make a
// typed unit unsupported first), and explicit targets and kept names are
// handled before. Each cache is cleared when it grows past its limit, so
// many different dimensions cannot use much memory.
constexpr int NamedUnitCacheLimit = 1024;

// The factors of a unit name used for calculations, read once per name.
bool cachedFactorsForUnitName(const QString& name, UnitFactorList* factors)
{
    static QHash<QString, std::optional<UnitFactorList>> cache;
    static QMutex mutex;
    {
        const QMutexLocker locker(&mutex);
        const auto it = cache.constFind(name);
        if (it != cache.constEnd()) {
            if (it.value())
                *factors = *it.value();
            return it.value().has_value();
        }
    }
    UnitFactorList parsed;
    const bool ok = TypedUnits::factorsForUnitName(name, &parsed);
    const QMutexLocker locker(&mutex);
    if (cache.size() >= NamedUnitCacheLimit)
        cache.clear();
    cache.insert(name, ok ? std::optional<UnitFactorList>(parsed) : std::nullopt);
    if (ok)
        *factors = parsed;
    return ok;
}

// The factors of the unit that SI shows for a quantity with no unit name.
// Apart from speeds, where a value such as 1 km/h is named kph, it depends
// only on the dimension and the unit notation, so it is found once for each.
bool shownSiFactors(const Quantity& q, const QMap<UnitQuantity, Rational>& dimension,
                    UnitFactorList* factors)
{
    QMap<UnitQuantity, Rational> key;
    for (auto it = dimension.constBegin(); it != dimension.constEnd(); ++it) {
        if (!it.value().isZero())
            key.insert(it.key(), it.value());
    }
    if (key.size() == 2 && key.value(UnitQuantity::Length) == Rational(1)
        && key.value(UnitQuantity::Time) == Rational(-1))
    {
        Quantity speed(q);
        speed.cleanDimension();
        Units::findUnit(speed, false);
        return cachedFactorsForUnitName(speed.unitName(), factors);
    }
    const char style = runtimeUnitNegativeExponentStyle();
    using Key = std::pair<char, QMap<UnitQuantity, Rational>>;
    static QHash<Key, QString> names;
    static QMutex mutex;
    QString name;
    bool found = false;
    {
        const QMutexLocker locker(&mutex);
        const auto it = names.constFind(Key(style, key));
        if (it != names.constEnd()) {
            name = it.value();
            found = true;
        }
    }
    if (!found) {
        Quantity probe(CNumber(1));
        for (auto it = key.constBegin(); it != key.constEnd(); ++it)
            probe.modifyDimension(it.key(), it.value());
        Units::findUnit(probe, false);
        name = probe.unitName();
        const QMutexLocker locker(&mutex);
        if (names.size() >= NamedUnitCacheLimit)
            names.clear();
        names.insert(Key(style, key), name);
    }
    return cachedFactorsForUnitName(name, factors);
}

// Products and quotients of units of two kinds with the same dimension, as
// W and VA or Hz and Bq, never simplify by dimension alone.
void applySemanticFamilyRules(Quantity& result, const Quantity& left, const Quantity& right, bool divide);

bool isSteradianUnitName(const QString& unitName)
{
    return unitIdForName(unitName) == UnitId::Steradian;
}

bool hasCalculationOnlyUnit(const Quantity& q)
{
    return q.hasUnit() && Units::isCalculationOnlyUnitName(q.unitName());
}

// A product or quotient of two units builds its unit name as if a typed km,
// mA or min had no name, so new units keep their SI form. A plain number
// keeps the typed unit for later calculations.
bool combinesCalculationOnlyUnit(const Quantity& a, const Quantity& b)
{
    const auto isPlainNumber = [](const Quantity& q) {
        return q.isDimensionless() && !q.hasUnit();
    };
    return !isPlainNumber(a) && !isPlainNumber(b)
        && (hasCalculationOnlyUnit(a) || hasCalculationOnlyUnit(b));
}

// Two units are the same when they have the same scale and name the same
// unit, also through aliases such as m and metre, or km and kilometre.
bool sameUnitIdentity(const Quantity& a, const Quantity& b)
{
    if (!a.hasUnit() || !b.hasUnit() || a.unit() != b.unit())
        return false;
    const QString nameA = a.unitName();
    const QString nameB = b.unitName();
    if (nameA == nameB)
        return true;
    const UnitId idA = unitIdForName(nameA);
    if (idA != UnitId::Unknown && idA == unitIdForName(nameB))
        return true;
    UnitId baseA = UnitId::Unknown;
    UnitId baseB = UnitId::Unknown;
    int powerA = 0;
    int powerB = 0;
    return Units::prefixedUnitIdentity(nameA, &baseA, &powerA)
        && Units::prefixedUnitIdentity(nameB, &baseB, &powerB)
        && baseA == baseB && powerA == powerB;
}

Quantity withoutCalculationOnlyUnit(const Quantity& q)
{
    if (!hasCalculationOnlyUnit(q))
        return q;
    Quantity plain(q);
    plain.stripUnits();
    return plain;
}

enum class AffineTemperatureScale {
    None,
    Celsius,
    Fahrenheit
};

AffineTemperatureScale affineTemperatureScaleFromDisplayUnitName(const QString& unitName)
{
    QString normalized = UnicodeChars::normalizeUnitSymbolAliases(unitName).trimmed();
    if (normalized.isEmpty())
        return AffineTemperatureScale::None;

    auto matchesUnitAndAliases = [&](UnitId id) {
        if (normalized == ::unitSymbol(id) || normalized == ::unitName(id))
            return true;
        const QStringList aliases = Units::affineUnitAliases(id);
        for (const QString& alias : aliases) {
            if (normalized == UnicodeChars::normalizeUnitSymbolAliases(alias).trimmed())
                return true;
        }
        return false;
    };

    if (matchesUnitAndAliases(UnitId::DegreeCelsius)) {
        return AffineTemperatureScale::Celsius;
    }
    if (matchesUnitAndAliases(UnitId::DegreeFahrenheit)) {
        return AffineTemperatureScale::Fahrenheit;
    }

    return AffineTemperatureScale::None;
}

bool tryAffineScaleByRealScalar(const Quantity& affineQuantity,
                                const HNumber& scalar,
                                CNumber* scaledBaseValueOut)
{
    if (!scaledBaseValueOut
        || !affineQuantity.hasUnit()
        || !affineQuantity.numericValue().isNearReal())
    {
        return false;
    }

    const AffineTemperatureScale scale =
        affineTemperatureScaleFromDisplayUnitName(affineQuantity.unitName());
    if (scale == AffineTemperatureScale::None)
        return false;

    static const HNumber kelvinOffset("273.15");
    static const HNumber five(5);
    static const HNumber nine(9);
    static const HNumber thirtyTwo(32);

    HNumber affineValue;
    if (scale == AffineTemperatureScale::Celsius) {
        affineValue = affineQuantity.numericValue().real - kelvinOffset;
    } else {
        affineValue =
            (affineQuantity.numericValue().real - kelvinOffset) * (nine / five)
            + thirtyTwo;
    }

    const HNumber scaledAffineValue = affineValue * scalar;
    HNumber scaledBaseValue;
    if (scale == AffineTemperatureScale::Celsius) {
        scaledBaseValue = scaledAffineValue + kelvinOffset;
    } else {
        scaledBaseValue =
            ((scaledAffineValue - thirtyTwo) * (five / nine)) + kelvinOffset;
    }

    *scaledBaseValueOut = CNumber(scaledBaseValue);
    return true;
}

bool tryAffineValueFromBase(const Quantity& affineQuantity,
                            HNumber* affineValueOut,
                            AffineTemperatureScale* scaleOut = nullptr)
{
    if (!affineValueOut
        || !affineQuantity.hasUnit()
        || !affineQuantity.numericValue().isNearReal())
    {
        return false;
    }

    const AffineTemperatureScale scale =
        affineTemperatureScaleFromDisplayUnitName(affineQuantity.unitName());
    if (scale == AffineTemperatureScale::None)
        return false;

    static const HNumber kelvinOffset("273.15");
    static const HNumber five(5);
    static const HNumber nine(9);
    static const HNumber thirtyTwo(32);

    if (scale == AffineTemperatureScale::Celsius) {
        *affineValueOut = affineQuantity.numericValue().real - kelvinOffset;
    } else {
        *affineValueOut =
            (affineQuantity.numericValue().real - kelvinOffset) * (nine / five)
            + thirtyTwo;
    }

    if (scaleOut)
        *scaleOut = scale;
    return true;
}

bool tryAffineBaseFromValue(const HNumber& affineValue,
                            const AffineTemperatureScale scale,
                            HNumber* baseValueOut)
{
    if (!baseValueOut || scale == AffineTemperatureScale::None)
        return false;

    static const HNumber kelvinOffset("273.15");
    static const HNumber five(5);
    static const HNumber nine(9);
    static const HNumber thirtyTwo(32);

    if (scale == AffineTemperatureScale::Celsius) {
        *baseValueOut = affineValue + kelvinOffset;
    } else {
        *baseValueOut = ((affineValue - thirtyTwo) * (five / nine)) + kelvinOffset;
    }
    return true;
}

// True for a reading on the °C or °F scale, which is an absolute temperature.
// A value in K can be an absolute temperature or a difference.
bool isAffineTemperature(const Quantity& q)
{
    return q.hasUnit()
        && affineTemperatureScaleFromDisplayUnitName(q.unitName()) != AffineTemperatureScale::None;
}

bool isExactDimension(const Quantity& q, const QMap<UnitQuantity, Rational>& expected)
{
    return q.getDimensionByQuantity() == expected;
}

// W·h is Wh and A·h is Ah, with the prefix of the W or A, as in kW·h = kWh.
// The power must be in W (named or an unnamed SI power) and the time in h;
// VA and var never give Wh. Returns false when the rule does not apply.
bool tryHourProductUnit(const Quantity& a, const Quantity& b, CNumber* scale, QString* name)
{
    const auto watts = [](const Quantity& q) {
        QMap<UnitQuantity, Rational> d;
        d.insert(UnitQuantity::Mass, Rational(1));
        d.insert(UnitQuantity::Length, Rational(2));
        d.insert(UnitQuantity::Time, Rational(-3));
        return isExactDimension(q, d);
    };
    const auto amperes = [](const Quantity& q) {
        QMap<UnitQuantity, Rational> d;
        d.insert(UnitQuantity::ElectricCurrent, Rational(1));
        return isExactDimension(q, d);
    };
    for (int order = 0; order < 2; ++order) {
        const Quantity& rate = order == 0 ? a : b;
        const Quantity& time = order == 0 ? b : a;
        UnitId timeUnit = UnitId::Unknown;
        PrefixId timePrefix = PrefixId::Unknown;
        if (!time.hasUnit() || !Units::unitIdentity(time.unitName(), &timeUnit, &timePrefix)
            || timeUnit != UnitId::Hour || timePrefix != PrefixId::Unknown)
        {
            continue;
        }
        UnitId base = UnitId::Unknown;
        PrefixId prefix = PrefixId::Unknown;
        if (rate.hasUnit()) {
            base = unitIdForName(rate.unitName());
            if (base == UnitId::Unknown)
                Units::unitIdentity(rate.unitName(), &base, &prefix);
        } else if (watts(rate)) {
            base = UnitId::Watt;
        } else if (amperes(rate)) {
            base = UnitId::Ampere;
        }
        QString symbol;
        if (base == UnitId::Watt && watts(rate))
            symbol = unitSymbol(UnitId::WattHour);
        else if (base == UnitId::Ampere && amperes(rate))
            symbol = unitSymbol(UnitId::AmpereHour);
        else
            continue;
        // kW·h keeps the name of the existing kWh unit.
        *name = base == UnitId::Watt && prefix == PrefixId::Kilo
            ? unitSymbol(UnitId::KilowattHour)
            : (prefix == PrefixId::Unknown ? QString() : prefixSymbol(prefix)) + symbol;
        *scale = rate.unit() * time.unit();
        return true;
    }
    return false;
}


bool parseUnitFactorAndExponent(const QString& token, QString* baseOut, int* exponentOut)
{
    if (!baseOut || !exponentOut)
        return false;
    QString t = token.trimmed();
    if (t.isEmpty())
        return false;

    int exponent = 1;
    int suffixStart = t.size();
    while (suffixStart > 0) {
        const QChar ch = t.at(suffixStart - 1);
        if (!UnicodeChars::isSuperscriptDigit(ch)
            && !UnicodeChars::isSuperscriptSign(ch))
        {
            break;
        }
        --suffixStart;
    }
    if (suffixStart < t.size()) {
        bool negative = false;
        int pos = suffixStart;
        if (t.at(pos) == MathDsl::PowNeg || t.at(pos) == MathDsl::PowPos) {
            negative = t.at(pos) == MathDsl::PowNeg;
            ++pos;
        }
        if (pos >= t.size())
            return false;
        QString digits;
        for (; pos < t.size(); ++pos) {
            const QChar ascii = MathDsl::superscriptDigitToAscii(t.at(pos));
            if (ascii.isNull())
                return false;
            digits += ascii;
        }
        bool ok = false;
        int value = digits.toInt(&ok);
        if (!ok)
            return false;
        exponent = negative ? -value : value;
        t = t.left(suffixStart).trimmed();
    } else {
        const int caret = t.lastIndexOf(MathDsl::PowOp);
        if (caret >= 0 && caret + 1 < t.size()) {
            bool ok = false;
            const int value = t.mid(caret + 1).trimmed().toInt(&ok);
            if (!ok)
                return false;
            exponent = value;
            t = t.left(caret).trimmed();
        }
    }

    if (t.isEmpty())
        return false;
    *baseOut = t;
    *exponentOut = exponent;
    return true;
}

QString formatUnitFactorWithExponent(const QString& base, int exponent)
{
    if (exponent == 1)
        return base;
    QString suffix;
    if (exponent < 0)
        suffix += MathDsl::PowNeg;
    const QString digits = QString::number(qAbs(exponent));
    for (const QChar ch : digits)
        suffix += MathDsl::asciiDigitToSuperscript(ch);
    return base + suffix;
}

bool unitTextContainsExplicitAngleFactor(const QString& unitText)
{
    if (unitText.isEmpty())
        return false;
    QString token;
    auto flushTokenIsAngle = [&]() {
        if (token.isEmpty())
            return false;
        QString base;
        int exponent = 0;
        const QString raw = token;
        token.clear();
        if (!parseUnitFactorAndExponent(raw, &base, &exponent))
            return false;
        return Units::isExplicitAngleUnitName(base);
    };
    for (int i = 0; i < unitText.size(); ++i) {
        const QChar ch = unitText.at(i);
        const bool isUnitChar =
            UnicodeChars::isUnitIdentifierChar(ch)
            || UnicodeChars::isSuperscriptDigit(ch)
            || UnicodeChars::isSuperscriptSign(ch)
            || ch == MathDsl::PowOp;
        if (isUnitChar) {
            token += ch;
            continue;
        }
        if (flushTokenIsAngle())
            return true;
    }
    return flushTokenIsAngle();
}

// Keeps a built-in unit such as km through a power when the result is still a
// whole power of that unit: (2 km)^2 is 4 km² and sqrt(4 km²) is 2 km. The new
// scale comes from the unit's exact value. Other powers, composite or user
// units, temperatures and angles fall back to SI units.
void keepUnitThroughPower(const Quantity& base, const Rational& exponent, Quantity* result)
{
    if (!base.hasUnit() || base.isDimensionless())
        return;
    const QString name = base.unitName();
    if (Units::isAffineUnitName(name) || unitTextContainsExplicitAngleFactor(name))
        return;
    QString factor;
    int factorExponent = 1;
    if (!parseUnitFactorAndExponent(name, &factor, &factorExponent) || factorExponent == 0)
        return;
    Quantity factorValue;
    if (!Units::tryGetBuiltInUnitValue(factor, &factorValue) || !factorValue.numericValue().isReal())
        return;
    const Rational power = Rational(factorExponent, 1) * exponent;
    if (power.denominator() != 1 || power.numerator() == 0)
        return;
    // The power of a real scale is exact; the integer overload of CMath::raise
    // goes through logarithms. A user unit saved with a built-in name keeps
    // its own scale, and only through whole powers.
    CNumber scale = CMath::raise(factorValue.numericValue(), CNumber(power.numerator()));
    const CNumber builtInBaseScale = CMath::raise(factorValue.numericValue(), CNumber(factorExponent));
    if (isUserUnitConversion(base) || base.unit() != builtInBaseScale) {
        if (exponent.denominator() != 1)
            return;
        scale = CMath::raise(base.unit(), CNumber(exponent.numerator()));
    }
    if (scale.isNan() || scale.isZero())
        return;
    result->setDisplayUnit(scale, formatUnitFactorWithExponent(factor, power.numerator()));
    if (base.unitOrigin() == UnitOrigin::Typed)
        result->setUnitOrigin(UnitOrigin::Typed);
}

// A power multiplies the exponents of the typed unit. When one would not be
// whole, as in km^0.5, the typed unit cannot be shown and is unsupported.
void setPowerTypedUnit(const Quantity& base, const Rational& exponent, Quantity* result)
{
    if (const UnitProvenance* typed = base.typedUnit()) {
        UnitFactorList factors;
        if (TypedUnits::power(typed->factors(), exponent, &factors))
            result->setTypedUnit(factors);
        else
            result->setTypedUnitState(TypedUnitState::Unsupported);
        return;
    }
    result->setTypedUnitState(base.typedUnitState());
}

QString simplifyExplicitAngleCompositeDisplayUnits(const QString& unitName)
{
    QString normalized = unitName.trimmed();
    if (normalized.isEmpty())
        return normalized;

    if (!unitTextContainsExplicitAngleFactor(normalized))
        return normalized;
    if (normalized.contains(MathDsl::DivOp)
        || normalized.contains(MathDsl::AddOp)
        || normalized.contains(MathDsl::SubOpAl1)
        || normalized.contains(MathDsl::GroupStart)
        || normalized.contains(MathDsl::GroupEnd))
    {
        return normalized;
    }

    struct Factor {
        QString base;
        int exponent = 1;
    };
    QList<Factor> factors;
    QString token;
    auto flushToken = [&]() -> bool {
        if (token.isEmpty())
            return true;
        QString base;
        int exponent = 0;
        const QString raw = token;
        token.clear();
        if (!parseUnitFactorAndExponent(raw, &base, &exponent))
            return false;
        factors.append(Factor{base, exponent});
        return true;
    };
    const auto isMulSeparator = [](const QChar ch) {
        return ch.isSpace()
            || ch == MathDsl::MulOpAl1
            || ch == MathDsl::MulDotOp
            || ch == MathDsl::MulCrossOp;
    };
    for (int i = 0; i < normalized.size(); ++i) {
        const QChar ch = normalized.at(i);
        if (isMulSeparator(ch)) {
            if (!flushToken())
                return unitName;
            continue;
        }
        token += ch;
    }
    if (!flushToken())
        return unitName;
    if (factors.size() < 2)
        return normalized;

    const QString kgName = ::unitName(UnitId::Kilogram);
    const QString kgSymbol = ::unitSymbol(UnitId::Kilogram);
    const QString mName = ::unitName(UnitId::Metre);
    const QString mSymbol = ::unitSymbol(UnitId::Metre);
    const QString sName = ::unitName(UnitId::Second);
    const QString sSymbol = ::unitSymbol(UnitId::Second);
    const QString jSymbol = ::unitSymbol(UnitId::Joule);
    const QString metreName = ::unitName(UnitId::Metre);
    for (int i = 0; i < factors.size(); ++i) {
        if (factors[i].base == ::unitName(UnitId::SquareMetre)) {
            factors[i].base = metreName;
            factors[i].exponent *= 2;
        } else if (factors[i].base == ::unitName(UnitId::CubicMetre)) {
            factors[i].base = metreName;
            factors[i].exponent *= 3;
        }
    }

    int kgIndex = -1;
    int mIndex = -1;
    int sIndex = -1;
    for (int i = 0; i < factors.size(); ++i) {
        const QString b = factors.at(i).base;
        if (kgIndex < 0 && (b == kgName || b == kgSymbol))
            kgIndex = i;
        else if (mIndex < 0 && (b == mName || b == mSymbol))
            mIndex = i;
        else if (sIndex < 0 && (b == sName || b == sSymbol))
            sIndex = i;
    }

    if (kgIndex < 0 || mIndex < 0 || sIndex < 0) {
        return normalized;
    }
    if (factors[kgIndex].exponent <= 0 || factors[mIndex].exponent < 2) {
        return normalized;
    }

    const int jExp = qMin(factors[kgIndex].exponent, factors[mIndex].exponent / 2);
    if (jExp <= 0)
        return normalized;

    factors[kgIndex].exponent -= jExp;
    factors[mIndex].exponent -= 2 * jExp;
    factors[sIndex].exponent += 2 * jExp;

    int jIndex = -1;
    for (int i = 0; i < factors.size(); ++i) {
        if (factors.at(i).base == jSymbol) {
            jIndex = i;
            break;
        }
    }
    if (jIndex >= 0) {
        factors[jIndex].exponent += jExp;
    } else {
        factors.insert(kgIndex, Factor{jSymbol, jExp});
    }

    QStringList rendered;
    for (const Factor& factor : factors) {
        if (factor.exponent == 0)
            continue;
        rendered << formatUnitFactorWithExponent(factor.base, factor.exponent);
    }
    if (rendered.isEmpty())
        return normalized;
    return rendered.join(QString(MathDsl::MulDotOp));
}

QString simplifyRepeatedCompositeDisplayUnitFactors(const QString& unitName)
{
    QString normalized = unitName.trimmed();
    if (normalized.isEmpty())
        return normalized;

    if (normalized.contains(MathDsl::DivOp)
        || normalized.contains(MathDsl::AddOp)
        || normalized.contains(MathDsl::SubOpAl1)
        || normalized.contains(MathDsl::GroupStart)
        || normalized.contains(MathDsl::GroupEnd))
    {
        return normalized;
    }

    QMap<QString, int> exponentsByBase;
    QStringList order;
    QString token;
    const auto isMulSeparator = [](const QChar ch) {
        return ch.isSpace()
            || ch == MathDsl::MulOpAl1
            || ch == MathDsl::MulDotOp
            || ch == MathDsl::MulCrossOp;
    };
    auto flushToken = [&]() -> bool {
        const QString raw = token.trimmed();
        token.clear();
        if (raw.isEmpty())
            return true;
        QString base;
        int exponent = 0;
        if (!parseUnitFactorAndExponent(raw, &base, &exponent))
            return false;
        if (!exponentsByBase.contains(base))
            order.append(base);
        exponentsByBase[base] += exponent;
        return true;
    };

    for (int i = 0; i < normalized.size(); ++i) {
        const QChar ch = normalized.at(i);
        if (isMulSeparator(ch)) {
            if (!flushToken())
                return unitName;
            continue;
        }
        token += ch;
    }
    if (!flushToken())
        return unitName;

    QStringList rendered;
    for (const QString& base : order) {
        const int exponent = exponentsByBase.value(base);
        if (exponent == 0)
            continue;
        rendered << formatUnitFactorWithExponent(base, exponent);
    }
    if (rendered.isEmpty())
        return normalized;
    return rendered.join(QString(MathDsl::MulDotOp));
}

QString normalizeDisplayUnitNameForOutput(const QString& unitName)
{
    QString normalized = unitName.trimmed();
    if (normalized.isEmpty())
        return normalized;

    if (unitId(normalized) == UnitId::Degree) {
        return QString(UnicodeChars::DegreeSign);
    }

    const bool isCompositeUnit =
        normalized.contains(MathDsl::MulOpAl1)
        || normalized.contains(MathDsl::MulDotOp)
        || normalized.contains(MathDsl::MulCrossOp)
        || normalized.contains(MathDsl::DivOp);
    if (isCompositeUnit
        && (normalized.contains(UnicodeChars::DegreeSign)
            || normalized.contains(UnicodeChars::MasculineOrdinalIndicator)))
    {
        normalized.replace(UnicodeChars::MasculineOrdinalIndicator, UnicodeChars::DegreeSign);
        normalized.replace(QString(UnicodeChars::DegreeSign), Units::degreeAliasSymbol());
    }
    normalized = simplifyExplicitAngleCompositeDisplayUnits(normalized);

    // Keep explicit conversion-expression targets unchanged; they are meant
    // to mirror user-entered structure (operators and grouping).
    if (normalized.contains(MathDsl::MulOpAl1)
        || normalized.contains(MathDsl::MulDotOp)
        || normalized.contains(MathDsl::MulCrossOp)
        || normalized.contains(MathDsl::DivOp)
        || normalized.contains(MathDsl::AddOp)
        || normalized.contains(MathDsl::SubOpAl1)
        || normalized.contains(MathDsl::GroupStart)
        || normalized.contains(MathDsl::GroupEnd)
        || normalized.contains(QLatin1String("->"))
        || normalized.contains(MathDsl::TransOp))
    {
        return normalized;
    }

    normalized.replace(QRegularExpression(QStringLiteral("\\s+")),
                       QString(MathDsl::MulDotOp));
    return normalized;
}

QString composeProductUnitName(const QString& left, const QString& right)
{
    const QString l = left.trimmed();
    const QString r = right.trimmed();
    if (l.isEmpty())
        return r;
    if (r.isEmpty())
        return l;
    return l + QLatin1Char(' ') + r;
}

bool needsGroupingInQuotient(const QString& unitName)
{
    const QString n = unitName.trimmed();
    return n.contains(QLatin1Char(' '))
           || n.contains(MathDsl::MulOpAl1)
           || n.contains(MathDsl::MulDotOp)
           || n.contains(MathDsl::MulCrossOp)
           || n.contains(QLatin1Char('/'));
}

QString composeQuotientUnitName(const QString& numerator, const QString& denominator)
{
    const QString n = numerator.trimmed();
    QString d = denominator.trimmed();
    if (n.isEmpty())
        return d;
    if (d.isEmpty())
        return n;
    if (needsGroupingInQuotient(d))
        d = QString(MathDsl::GroupStart) + d + QString(MathDsl::GroupEnd);
    return n + QStringLiteral(" / ") + d;
}

QString composeAnglePerSecondUnitName(const QString& angleUnitName)
{
    const QString secondName = ::unitName(UnitId::Second);
    if (runtimeUnitNegativeExponentStyle() == UnitDisplay::NegativeExponentSuperscript) {
        return composeProductUnitName(
            angleUnitName,
            secondName + QString(MathDsl::PowNeg) + QString(MathDsl::Pow1));
    }
    return composeQuotientUnitName(angleUnitName, secondName);
}

bool isSpeedDimension(const QMap<UnitQuantity, Rational>& dimension)
{
    return dimension.size() == 2
           && dimension.value(UnitQuantity::Length) == Rational(1)
           && dimension.value(UnitQuantity::Time) == Rational(-1);
}

bool tryNamedSpeedDisplayUnit(const CNumber& displayUnitValue,
                              QString* displayUnitName,
                              CNumber* normalizedDisplayUnitValue)
{
    static const QList<UnitId> candidates = {
        UnitId::MilePerHour,
        UnitId::KilometrePerHour,
        UnitId::Knot
    };

    for (const UnitId id : candidates) {
        const QString name = unitName(id);
        Quantity value;
        if (!Units::tryGetBuiltInUnitValue(name, &value))
            continue;
        if (value.numericValue() != displayUnitValue)
            continue;

        if (displayUnitName)
            *displayUnitName = name;
        if (normalizedDisplayUnitValue)
            *normalizedDisplayUnitValue = value.numericValue();
        return true;
    }
    return false;
}

// Picks the unit of a sum or difference for later calculations: the coarsest
// unit of the operands, so 1 km + 300 m and 0.001 km + 300 m both stay in km.
// An operand without a unit counts as its SI unit. On a tie the left operand
// wins. The size of the result never matters; the formatter picks a readable
// form for display. Sexagesimal values, affine temperatures, information
// units and dimensionless results keep the left operand's unit, as before.
// The typed unit and the origin of the unit come from the same operand.
void applyCoarsestUnitForLinearSum(const Quantity& left,
                                   const Quantity& right,
                                   Quantity* result)
{
    if (result->isDimensionless())
        return;
    if (left.format().mode == HNumber::Format::Mode::Sexagesimal
        || right.format().mode == HNumber::Format::Mode::Sexagesimal)
    {
        return;
    }
    HNumber affineValue;
    if (tryAffineValueFromBase(left, &affineValue) || tryAffineValueFromBase(right, &affineValue))
        return;
    if (informationUnitFamily(left.unitName()) != InformationUnitFamily::None
        || informationUnitFamily(right.unitName()) != InformationUnitFamily::None)
    {
        return;
    }

    const CNumber leftScale = left.hasUnit() ? left.unit() : CNumber(1);
    const CNumber rightScale = right.hasUnit() ? right.unit() : CNumber(1);
    if (!leftScale.isNearReal() || !rightScale.isNearReal())
        return;
    const auto abs = [](const HNumber& value) {
        return value < HNumber(0) ? -value : value;
    };
    const Quantity& chosen =
        abs(rightScale.real) > abs(leftScale.real) ? right : left;
    if (&chosen != result)
        result->copyTypedUnit(chosen);
    if (!chosen.hasUnit()) {
        result->stripUnits();
        return;
    }
    // result may be the left operand itself (+=), so copy before changing it.
    const CNumber unit = chosen.unit();
    const QString name = chosen.unitName();
    const UnitOrigin origin = chosen.unitOrigin();
    result->setDisplayUnit(unit, name);
    result->setUnitOrigin(origin);
}

QMap<UnitQuantity, Rational> dimensionCandela()
{
    QMap<UnitQuantity, Rational> dim;
    dim.insert(UnitQuantity::LuminousIntensity, Rational(1));
    return dim;
}

QMap<UnitQuantity, Rational> dimensionMetre()
{
    QMap<UnitQuantity, Rational> dim;
    dim.insert(UnitQuantity::Length, Rational(1));
    return dim;
}

QMap<UnitQuantity, Rational> dimensionSecond()
{
    QMap<UnitQuantity, Rational> dim;
    dim.insert(UnitQuantity::Time, Rational(1));
    return dim;
}

QMap<UnitQuantity, Rational> dimensionAmpere()
{
    QMap<UnitQuantity, Rational> dim;
    dim.insert(UnitQuantity::ElectricCurrent, Rational(1));
    return dim;
}

QMap<UnitQuantity, Rational> dimensionCubicMetre()
{
    QMap<UnitQuantity, Rational> dim;
    dim.insert(UnitQuantity::Length, Rational(3));
    return dim;
}

QMap<UnitQuantity, Rational> dimensionSquareMetre()
{
    QMap<UnitQuantity, Rational> dim;
    dim.insert(UnitQuantity::Length, Rational(2));
    return dim;
}

QMap<UnitQuantity, Rational> dimensionPascal()
{
    QMap<UnitQuantity, Rational> dim;
    dim.insert(UnitQuantity::Mass, Rational(1));
    dim.insert(UnitQuantity::Length, Rational(-1));
    dim.insert(UnitQuantity::Time, Rational(-2));
    return dim;
}

QMap<UnitQuantity, Rational> dimensionNewton()
{
    QMap<UnitQuantity, Rational> dim;
    dim.insert(UnitQuantity::Mass, Rational(1));
    dim.insert(UnitQuantity::Length, Rational(1));
    dim.insert(UnitQuantity::Time, Rational(-2));
    return dim;
}

QMap<UnitQuantity, Rational> dimensionJoule()
{
    QMap<UnitQuantity, Rational> dim;
    dim.insert(UnitQuantity::Mass, Rational(1));
    dim.insert(UnitQuantity::Length, Rational(2));
    dim.insert(UnitQuantity::Time, Rational(-2));
    return dim;
}

QMap<UnitQuantity, Rational> dimensionWatt()
{
    QMap<UnitQuantity, Rational> dim;
    dim.insert(UnitQuantity::Mass, Rational(1));
    dim.insert(UnitQuantity::Length, Rational(2));
    dim.insert(UnitQuantity::Time, Rational(-3));
    return dim;
}

QMap<UnitQuantity, Rational> dimensionVolt()
{
    QMap<UnitQuantity, Rational> dim;
    dim.insert(UnitQuantity::Mass, Rational(1));
    dim.insert(UnitQuantity::Length, Rational(2));
    dim.insert(UnitQuantity::Time, Rational(-3));
    dim.insert(UnitQuantity::ElectricCurrent, Rational(-1));
    return dim;
}

QMap<UnitQuantity, Rational> dimensionFarad()
{
    QMap<UnitQuantity, Rational> dim;
    dim.insert(UnitQuantity::Mass, Rational(-1));
    dim.insert(UnitQuantity::Length, Rational(-2));
    dim.insert(UnitQuantity::Time, Rational(4));
    dim.insert(UnitQuantity::ElectricCurrent, Rational(2));
    return dim;
}

QMap<UnitQuantity, Rational> dimensionTesla()
{
    QMap<UnitQuantity, Rational> dim;
    dim.insert(UnitQuantity::Mass, Rational(1));
    dim.insert(UnitQuantity::Time, Rational(-2));
    dim.insert(UnitQuantity::ElectricCurrent, Rational(-1));
    return dim;
}

}

Quantity operator-(const Quantity& q)
{
    if (q.isCollection()) {
        QVector<QVector<Quantity>> rows = q.matrix();
        for (QVector<Quantity>& row : rows) {
            for (Quantity& element : row)
                element = -element;
        }
        return q.isList() ? Quantity::list(rows.value(0)) : Quantity::matrix(rows);
    }
    Quantity res(q);
    if (res.isInfinite()) {
        if (res.m_symbolicExpression.size() == 1)
            res.m_symbolicExpression.prepend(MathDsl::SubOpAl1);
        else
            res.m_symbolicExpression.remove(0, 1);
        return res;
    }
    // Negate °C/°F values in their shown scale, not in base Kelvin, so that
    // -40[°C] means -40 °C (233.15 K) instead of -313.15 K.
    CNumber negatedAffineBaseValue;
    if (tryAffineScaleByRealScalar(q, HNumber(-1), &negatedAffineBaseValue)) {
        res.setNumericValue(negatedAffineBaseValue);
        return res;
    }
    res.setNumericValue(-res.m_numericValue);
    return res;
}

Quantity operator-(const Quantity& a, const Quantity& b)
{
    if (a.isCollection() || b.isCollection())
        return a + (-b);
    Quantity res(a);
    res.m_format = Quantity::Format();
    if (!a.sameDimension(b))
        return DMath::nan(DimensionMismatch);
    if (haveConflictingSemanticKinds(a, b))
        return DMath::nan(DimensionMismatch);
    res.setNumericValue(res.m_numericValue - b.m_numericValue);
    if (isAffineTemperature(a) && isAffineTemperature(b)) {
        // Two absolute temperatures differ by a temperature difference, which
        // has no offset: 50 °C - 10 °C is 40 K, not the reading 40 °C, and
        // 50 °C - 50 °F is also 40 K. It is shown in kelvin.
        res.stripUnits();
        res.setTypedUnitState(TypedUnitState::Absent);
        res.cleanDimension();
        return res;
    }
    res.cleanDimension();
    applyCoarsestUnitForLinearSum(a, b, &res);
    return res;
}

bool operator>(const Quantity& l, const Quantity& r)
{
    if (l.sameDimension(r))
        return l.m_numericValue > r.m_numericValue;
    return false;
}

bool operator<(const Quantity& l, const Quantity& r)
{
    if (l.sameDimension(r))
        return l.m_numericValue < r.m_numericValue;
    return false;
}

bool operator>=(const Quantity& l, const Quantity& r)
{
    if (l.sameDimension(r))
        return l.m_numericValue >= r.m_numericValue;
    return false;
}

bool operator<=(const Quantity& l, const Quantity& r)
{
    if (l.sameDimension(r))
        return l.m_numericValue <= r.m_numericValue;
    return false;
}

bool operator==(const Quantity& l, const Quantity& r)
{
    if (l.isSymbolic() || r.isSymbolic())
        return l.m_symbolicExpression == r.m_symbolicExpression && l.sameDimension(r);
    if (l.isCollection() || r.isCollection())
        return l.m_matrix == r.m_matrix;
    if (l.sameDimension(r))
        return l.m_numericValue == r.m_numericValue;
    return false;
}

// Returns TRUE upon dimension mismatch.
bool operator!=(const Quantity& l, const Quantity& r)
{
    if (l.isSymbolic() || r.isSymbolic() || l.isCollection() || r.isCollection())
        return !(l == r);
    if (l.sameDimension(r))
        return l.m_numericValue != r.m_numericValue;
    return true;
}

Quantity operator*(const HNumber& l, const Quantity& r)
{
    return r * l;
}

Quantity operator*(const CNumber& l, const Quantity& r)
{
    return r * l;
}

Quantity operator/(const HNumber& l, const Quantity& r)
{
    return Quantity(l) / r;
}

Quantity operator/(const CNumber& l, const Quantity& r)
{
    return Quantity(l) / r;
}

Quantity::Quantity()
    : m_numericValue(0)
    , m_unit(nullptr)
    , m_unitName("")
    , m_collectionIsMatrix(false)
{
}

Quantity::Quantity(const Quantity& other)
    : m_numericValue(other.m_numericValue)
    , m_dimension(other.m_dimension)
    , m_unit(nullptr)
    , m_unitName(other.m_unitName)
    , m_format(other.m_format)
    , m_matrix(other.m_matrix)
    , m_symbolicExpression(other.m_symbolicExpression)
    , m_exactExpression(other.m_exactExpression)
    , m_factoredForm(other.m_factoredForm)
    , m_typedUnit(other.m_typedUnit)
    , m_collectionIsMatrix(other.m_collectionIsMatrix)
    , m_approximate(other.m_approximate)
    , m_unitOrigin(other.m_unitOrigin)
    , m_typedUnitState(other.m_typedUnitState)
{
    if (other.hasUnit())
        this->m_unit = new CNumber(other.unit());
    cleanDimension();
}

// Leaves the same state as a copy. The moved-from quantity can then only be
// assigned to or destroyed.
Quantity::Quantity(Quantity&& other) noexcept
    : m_numericValue(std::move(other.m_numericValue))
    , m_dimension(std::move(other.m_dimension))
    // Collections have no unit, and their matrix is not moved yet.
    , m_unit(other.hasUnit() ? std::exchange(other.m_unit, nullptr) : nullptr)
    , m_unitName(std::move(other.m_unitName))
    , m_format(other.m_format)
    , m_matrix(std::move(other.m_matrix))
    , m_symbolicExpression(std::move(other.m_symbolicExpression))
    , m_exactExpression(std::move(other.m_exactExpression))
    , m_factoredForm(std::move(other.m_factoredForm))
    , m_typedUnit(std::move(other.m_typedUnit))
    , m_collectionIsMatrix(other.m_collectionIsMatrix)
    , m_approximate(other.m_approximate)
    , m_unitOrigin(other.m_unitOrigin)
    , m_typedUnitState(std::exchange(other.m_typedUnitState, TypedUnitState::Absent))
{
    cleanDimension();
}

Quantity::Quantity(int i)
    : Quantity(CNumber(i))
{
}

Quantity::Quantity(const QJsonObject& json)
    : Quantity()
{
    *this = deSerialize(json);
}

Quantity::Quantity(const HNumber& h)
    : Quantity(CNumber(h))
{
}

Quantity::Quantity(const CNumber& c)
    : Quantity()
{
    this->m_numericValue = c;
}

Quantity::~Quantity()
{
    delete m_unit;
}

Quantity Quantity::symbolic(const QString& expression)
{
    Quantity value(CMath::nan());
    value.m_symbolicExpression = expression;
    return value;
}

Quantity Quantity::infinity()
{
    return symbolic(QString(UnicodeChars::Infinity));
}

bool Quantity::isInfinite() const
{
    return (m_symbolicExpression.size() == 1 && m_symbolicExpression.front() == UnicodeChars::Infinity)
        || (m_symbolicExpression.size() == 2 && m_symbolicExpression.front() == MathDsl::SubOpAl1
            && m_symbolicExpression.back() == UnicodeChars::Infinity);
}

QString Quantity::symbolicExpression() const
{
    if (!isInfinite() || (!hasUnit() && !hasDimension()))
        return m_symbolicExpression;

    Quantity value(*this);
    if (!value.hasUnit())
        Units::findUnit(value);
    const QString unitName = UnitDisplayFormat::normalizeUnitTextForDisplay(
        normalizeDisplayUnitNameForOutput(value.unitName()));
    return m_symbolicExpression + MathDsl::UnitStart + unitName + MathDsl::UnitEnd;
}

void Quantity::setExactExpression(const QString& expression)
{
    m_exactExpression = expression;
    m_approximate = false;
}

void Quantity::markApproximate()
{
    m_exactExpression.clear();
    m_factoredForm.reset();
    m_approximate = true;
}

bool Quantity::isNan() const
{
    if (isSymbolic())
        return false;
    if (isCollection()) {
        for (const QVector<Quantity>& row : m_matrix)
            for (const Quantity& element : row)
                if (element.isNan())
                    return true;
        return false;
    }
    return m_numericValue.isNan();
}

bool Quantity::isZero() const
{
    if (isCollection())
        return false;
    return m_numericValue.isZero();
}

bool Quantity::isReal() const
{
    if (isSymbolic())
        return false;
    if (isCollection()) {
        for (const QVector<Quantity>& row : m_matrix)
            for (const Quantity& element : row)
                if (!element.isReal())
                    return false;
        return true;
    }
    return m_numericValue.isReal();
}

bool Quantity::isPositive() const
{
    if (isCollection())
        return false;
    return m_numericValue.isPositive();
}

bool Quantity::isNegative() const
{
    if (isCollection())
        return false;
    return m_numericValue.isNegative();
}

bool Quantity::isInteger() const
{
    if (isCollection())
        return false;
    return (!this->hasDimension() && !this->hasUnit()) && m_numericValue.isInteger();
}

bool Quantity::isCollection() const
{
    return !m_matrix.isEmpty();
}

bool Quantity::isList() const
{
    return isCollection() && !m_collectionIsMatrix;
}

bool Quantity::isMatrix() const
{
    return isCollection() && m_collectionIsMatrix;
}

int Quantity::rows() const
{
    return isCollection() ? m_matrix.size() : 0;
}

int Quantity::columns() const
{
    return isCollection() && !m_matrix.isEmpty() ? m_matrix.at(0).size() : 0;
}

int Quantity::elementCount() const
{
    return rows() * columns();
}

QVector<Quantity> Quantity::elements() const
{
    QVector<Quantity> result;
    for (const QVector<Quantity>& row : m_matrix)
        result += row;
    return result;
}

QVector<QVector<Quantity>> Quantity::matrix() const
{
    return m_matrix;
}

Quantity Quantity::list(const QVector<Quantity>& elements)
{
    for (const Quantity& element : elements) {
        if (element.isMatrix())
            return DMath::nan(OutOfDomain);
        if (!element.isCollection()
            && (element.hasUnit() || element.hasDimension()))
            return DMath::nan(InvalidDimension);
    }

    bool allRows = !elements.isEmpty();
    for (const Quantity& element : elements)
        allRows = allRows && element.isList();

    if (allRows) {
        QVector<QVector<Quantity>> rows;
        int columns = -1;
        for (const Quantity& element : elements) {
            const QVector<Quantity> row = element.elements();
            if (columns < 0)
                columns = row.size();
            if (row.size() != columns)
                return DMath::nan(DimensionMismatch);
            rows.append(row);
        }
        return Quantity::matrix(rows);
    }

    for (const Quantity& element : elements) {
        if (element.isCollection())
            return DMath::nan(OutOfDomain);
    }

    Quantity result;
    result.m_matrix.append(elements);
    result.m_collectionIsMatrix = false;
    result.m_numericValue = CMath::nan(OutOfDomain);
    return result;
}

Quantity Quantity::matrix(const QVector<QVector<Quantity>>& rows)
{
    if (rows.isEmpty())
        return DMath::nan(OutOfDomain);
    const int columns = rows.at(0).size();
    if (columns == 0)
        return DMath::nan(OutOfDomain);
    for (const QVector<Quantity>& row : rows) {
        if (row.size() != columns)
            return DMath::nan(DimensionMismatch);
        for (const Quantity& element : row) {
            if (element.isCollection())
                return DMath::nan(OutOfDomain);
        }
    }
    Quantity result;
    result.m_matrix = rows;
    result.m_collectionIsMatrix = true;
    result.m_numericValue = CMath::nan(OutOfDomain);
    return result;
}

bool Quantity::hasUnit() const
{
    if (isCollection())
        return false;
    return this->m_unit != NULL;
}

CNumber Quantity::unit() const
{
    if (this->hasUnit())
        return CNumber(*(this->m_unit));
    return CNumber(1);
}

QString Quantity::unitName() const
{
    if (this->hasUnit())
        return m_unitName;
    return "";
}

CNumber Quantity::numericValue() const
{
    if (isCollection())
        return CMath::nan(OutOfDomain);
    return m_numericValue;
}

const HNumber* Quantity::unitlessReal() const
{
    return !isCollection() && !isSymbolic() && !hasUnit() && m_dimension.isEmpty()
        && m_numericValue.isReal() && !m_numericValue.real.isNan() ? &m_numericValue.real : nullptr;
}

void Quantity::setNumericValue(const CNumber& value)
{
    m_numericValue = value;
    m_exactExpression.clear();
    m_factoredForm.reset();
}

Quantity& Quantity::setDisplayUnit(const CNumber unit, const QString& name)
{
    if (unit.isNan())
        *this = DMath::nan(InvalidDimension);
    else {
        stripUnits();
        m_unit = new CNumber(unit);
        m_unitName = name;
        m_unitOrigin = UnitOrigin::Derived;
    }
    return *this;
}

Quantity& Quantity::setCoherentSiDisplayUnit(const QString& name)
{
    // A coherent SI label replaces the operands' units, including their scale.
    // Only authored composite labels can keep the product or quotient scale.
    setDisplayUnit(CNumber(1), name);
    setUnitOrigin(UnitOrigin::Semantic);
    return *this;
}

Quantity& Quantity::setAnglePerSecondDisplayUnit(const Quantity& angle)
{
    // Keep the angle's scale, but use seconds regardless of the input time unit.
    return setDisplayUnit(angle.unit(), composeAnglePerSecondUnitName(angle.unitName()));
}

Quantity& Quantity::setFormat(Format c)
{
    m_format = c;
    if (!c.isNull())
        m_factoredForm.reset();
    return *this;
}

bool Quantity::isUnitExplicit() const
{
    return hasUnit()
        && (m_unitOrigin == UnitOrigin::Explicit || m_unitOrigin == UnitOrigin::Legacy);
}

void Quantity::setUnitExplicit(bool explicitUnit)
{
    if (explicitUnit)
        setUnitOrigin(UnitOrigin::Explicit);
    else if (isUnitExplicit())
        setUnitOrigin(UnitOrigin::Unknown);
}

void Quantity::setUnitOrigin(UnitOrigin origin)
{
    m_unitOrigin = hasUnit() ? origin : UnitOrigin::None;
}

const UnitProvenance* Quantity::typedUnit() const
{
    return m_typedUnitState == TypedUnitState::Present ? m_typedUnit.data() : nullptr;
}

void Quantity::setTypedUnit(const UnitFactorList& factors)
{
    if (factors.isEmpty()) {
        setTypedUnitState(TypedUnitState::Absent);
        return;
    }
    UnitProvenance* provenance = UnitProvenance::create(factors);
    if (!provenance) {
        setTypedUnitState(TypedUnitState::Discarded);
        return;
    }
    m_typedUnit = QExplicitlySharedDataPointer<const UnitProvenance>(provenance);
    m_typedUnitState = TypedUnitState::Present;
}

void Quantity::setTypedUnitState(TypedUnitState state)
{
    if (state == TypedUnitState::Present)
        return;
    m_typedUnit.reset();
    m_typedUnitState = state;
}

void Quantity::copyTypedUnit(const Quantity& other)
{
    m_typedUnit = other.m_typedUnit;
    m_typedUnitState = other.m_typedUnitState;
}

void Quantity::setSemanticDisplayUnit(const CNumber& unit, const QString& name)
{
    setDisplayUnit(unit, name);
    setUnitOrigin(UnitOrigin::Semantic);
    UnitFactorList factors;
    if (hasUnit() && TypedUnits::factorsForUnitName(name, &factors))
        setTypedUnit(factors);
    else
        setTypedUnitState(TypedUnitState::Unsupported);
}

// A typed unit must have the dimension of its quantity. When code changes
// the dimension, the typed unit no longer describes the value.
void Quantity::dropStaleTypedUnit()
{
    if (m_typedUnitState != TypedUnitState::Present
        || sameCleanDimension(TypedUnits::dimension(m_typedUnit->factors()), m_dimension))
    {
        return;
    }
    setTypedUnitState(hasNonZeroDimension(m_dimension) ? TypedUnitState::Unsupported
                                                       : TypedUnitState::Absent);
}

void Quantity::stripUnits()
{
    m_exactExpression.clear();
    delete m_unit;
    m_unit = nullptr;
    m_unitName = "";
    m_unitOrigin = UnitOrigin::None;
}

bool Quantity::hasDimension() const
{
    if (isCollection())
        return false;
    return !this->m_dimension.empty();
}

/*
 * Unlike hasDimension(), this does a clean up first, i.e. it
 * checks for redundant exponents.
 */
bool Quantity::isDimensionless() const
{
    if (m_dimension.isEmpty() || isCollection())
        return true;
    Quantity temp(*this);
    temp.cleanDimension();
    return temp.m_dimension.empty();
}

QMap<QString, Rational> Quantity::getDimension() const
{
    Quantity temp(*this);
    temp.cleanDimension();
    QMap<QString, Rational> result;
    for (auto it = temp.m_dimension.constBegin(); it != temp.m_dimension.constEnd(); ++it) {
        const QString key = unitQuantityDimensionKey(it.key());
        if (key.isEmpty())
            continue;
        result.insert(key, it.value());
    }
    return result;
}

QMap<UnitQuantity, Rational> Quantity::getDimensionByQuantity() const
{
    // Products of plain numbers compare dimensions many times. Share the
    // stored map unless it has exponents of zero to leave out.
    const auto zero = std::find_if(m_dimension.cbegin(), m_dimension.cend(),
                                   [](const Rational& exponent) { return exponent.isZero(); });
    if (zero == m_dimension.cend())
        return m_dimension;
    QMap<UnitQuantity, Rational> dimension;
    for (auto i = m_dimension.cbegin(); i != m_dimension.cend(); ++i) {
        if (!i.value().isZero())
            dimension.insert(i.key(), i.value());
    }
    return dimension;
}

void Quantity::modifyDimension(const QString& key, const Rational& exponent)
{
    UnitQuantity quantity = UnitQuantity::Unspecified;
    if (!unitQuantityFromDimensionKey(key, &quantity))
        return;
    modifyDimension(quantity, exponent);
}

void Quantity::modifyDimension(UnitQuantity key, const Rational& exponent)
{
    if (exponent.isZero())
        m_dimension.remove(key);
    else
        m_dimension.insert(key, exponent);
    dropStaleTypedUnit();
}

void Quantity::copyDimension(const Quantity& other)
{
    this->m_dimension = other.m_dimension;
    dropStaleTypedUnit();
}

void Quantity::clearDimension()
{
    this->m_dimension.clear();
    dropStaleTypedUnit();
}

// Note: Does NOT clean the dimension vector first.
// The calling function must do so on its own.
bool Quantity::sameDimension(const Quantity& other) const
{
    return this->m_dimension == other.m_dimension;
}

void Quantity::cleanDimension()
{
    auto firstZero = m_dimension.cbegin();
    while (firstZero != m_dimension.cend() && !firstZero.value().isZero())
        ++firstZero;
    if (firstZero == m_dimension.cend())
        return;

    auto i = m_dimension.begin();
    while (i != m_dimension.end()) {
        if (i.value().isZero())
            i = m_dimension.erase(i);
        else
            ++i;
    }
}

void Quantity::serialize(QJsonObject& json) const
{
    if (isCollection()) {
        QJsonArray rows;
        for (const QVector<Quantity>& row : m_matrix) {
            QJsonArray values;
            for (const Quantity& element : row) {
                QJsonObject elementJson;
                element.serialize(elementJson);
                values.append(elementJson);
            }
            rows.append(values);
        }
        json["matrix"] = rows;
        json["matrix_kind"] = isMatrix() ? QStringLiteral("matrix") : QStringLiteral("list");
        return;
    }

    const QString value = CMath::format(
        m_numericValue,
        CNumber::Format::Fixed() + CNumber::Format::Precision(DECPRECISION));
    json["val"] = value;
    // val has a fixed number of decimals, so it can lose digits, as for 3 km/h
    // or a very small number. Then every digit is saved too, so the value
    // reads back the same and shows the same results again.
    if (!isSymbolic()) {
        const CNumber readBack(QString(value).replace(QLatin1Char(','), QLatin1Char('.')).toLatin1().constData());
        if (HMath::formatAllDigits(readBack.real) != HMath::formatAllDigits(m_numericValue.real)
            || HMath::formatAllDigits(readBack.imag) != HMath::formatAllDigits(m_numericValue.imag))
        {
            json["val_digits"] = HMath::formatAllDigits(m_numericValue.real);
            if (!m_numericValue.imag.isZero())
                json["val_imag_digits"] = HMath::formatAllDigits(m_numericValue.imag);
        }
    }
    if (isSymbolic())
        json["symbolic"] = m_symbolicExpression;
    if (!m_exactExpression.isEmpty())
        json["exact_expression"] = m_exactExpression;
    if (m_factoredForm)
        json["factored"] = m_factoredForm->serialize();
    if (m_approximate)
        json["approximate"] = true;

    if (hasDimension()) {
        QJsonObject dim_json;
        auto i = m_dimension.constBegin();
        while (i != m_dimension.constEnd()) {
            const auto& exp = i.value();
            const QString key = unitQuantityDimensionKey(i.key());
            if (!key.isEmpty())
                dim_json[key] = exp.toString();
            ++i;
        }
        json["dim"] = dim_json;
    }

    if (hasUnit()) {
        QJsonObject unit_json;
        m_unit->serialize(unit_json);
        json["unit"] = unit_json;
        json["unit_name"] = m_unitName;
        // Older readers only know unit_explicit; unit_origin wins when both
        // are present.
        json["unit_explicit"] = isUnitExplicit();
        json["unit_origin"] = unitOriginKey(m_unitOrigin);
    }
    if (const UnitProvenance* typed = typedUnit())
        json["typed_unit"] = TypedUnits::toJson(typed->factors());
    else if (m_typedUnitState == TypedUnitState::Discarded)
        json["typed_unit_state"] = QStringLiteral("discarded");
    else if (m_typedUnitState == TypedUnitState::Unsupported)
        json["typed_unit_state"] = QStringLiteral("unsupported");

    if (!m_format.isNull()) {
        QJsonObject format_json;
        m_format.serialize(format_json);
        json["format"] = format_json;
    }
}

Quantity Quantity::deSerialize(const QJsonObject& json)
{
    if (json.contains(QLatin1String("matrix"))) {
        QVector<QVector<Quantity>> rows;
        const QJsonArray rowsJson = json[QLatin1String("matrix")].toArray();
        for (const QJsonValue& rowValue : rowsJson) {
            QVector<Quantity> row;
            const QJsonArray rowJson = rowValue.toArray();
            for (const QJsonValue& value : rowJson)
                row.append(Quantity::deSerialize(value.toObject()));
            rows.append(row);
        }
        if (json[QLatin1String("matrix_kind")].toString() != QStringLiteral("matrix"))
            return Quantity::list(rows.at(0));
        return Quantity::matrix(rows);
    }

    Quantity result;
    result.m_symbolicExpression = json.value(QLatin1String("symbolic")).toString();
    result.m_approximate = json.value(QLatin1String("approximate")).toBool();
    if (result.isSymbolic()) {
        result.m_numericValue = CMath::nan();
    } else if (json.contains(QLatin1String("val"))) {
        QString str = json[QLatin1String("val")].toString();
        str.replace(QLatin1Char(','), QLatin1Char('.'));
        result.m_numericValue = CNumber(str.toLatin1().constData());
        // Every digit of the value, when val lost some.
        const QJsonValue digits = json.value(QLatin1String("val_digits"));
        if (digits.isString()) {
            const QJsonValue imagDigits = json.value(QLatin1String("val_imag_digits"));
            const HNumber real = HMath::parseAllDigits(digits.toString());
            const HNumber imag = imagDigits.isString() ? HMath::parseAllDigits(imagDigits.toString())
                                                       : HNumber(0);
            if (!real.isNan() && !imag.isNan())
                result.m_numericValue = CNumber(real, imag);
        }
    }
    result.stripUnits();
    if (json.contains(QLatin1String("unit"))) {
        QJsonObject unit_json = json[QLatin1String("unit")].toObject();
        result.m_unit = new CNumber(unit_json);
    }
    if (json.contains(QLatin1String("unit_name")))
        result.m_unitName = json[QLatin1String("unit_name")].toString();
    // unit_origin wins over unit_explicit. Older sessions have neither, and
    // their stored unit may be an automatic display choice or a typed one, so
    // it is shown as stored, like before. No other origin is guessed.
    if (result.hasUnit()) {
        UnitOrigin origin = UnitOrigin::None;
        const QJsonValue originJson = json.value(QLatin1String("unit_origin"));
        const QJsonValue explicitJson = json.value(QLatin1String("unit_explicit"));
        if (originJson.isString() && unitOriginFromKey(originJson.toString(), &origin))
            result.m_unitOrigin = origin;
        else if (explicitJson.isBool())
            result.m_unitOrigin = explicitJson.toBool() ? UnitOrigin::Explicit : UnitOrigin::Unknown;
        else
            result.m_unitOrigin = UnitOrigin::Legacy;
    }

    if (json.contains(QLatin1String("dim"))) {
        QJsonObject dim_json = json[QLatin1String("dim")].toObject();
        for (int i = 0; i < dim_json.count(); ++i) {
            auto key = dim_json.keys().at(i);
            Rational val(dim_json[key].toString());
            UnitQuantity quantity = UnitQuantity::Unspecified;
            if (unitQuantityFromDimensionKey(key, &quantity))
                result.modifyDimension(quantity, val);
        }
    }
    if (json.contains(QLatin1String("format"))) {
        QJsonObject format_json = json[QLatin1String("format")].toObject();
        result.m_format = Quantity::Format::deSerialize(format_json);
    }
    if (!result.isApproximate() && result.isReal())
        result.m_exactExpression = json.value(QLatin1String("exact_expression")).toString();
    if (json.value(QLatin1String("factored")).isObject())
        result.m_factoredForm = FactoredForm::deSerialize(json.value(QLatin1String("factored")).toObject());
    // A typed unit that is not valid, or has another dimension, is dropped;
    // the quantity itself stays as saved.
    const QString typedState = json.value(QLatin1String("typed_unit_state")).toString();
    if (typedState == QLatin1String("discarded")) {
        result.setTypedUnitState(TypedUnitState::Discarded);
    } else if (!typedState.isEmpty()) {
        result.setTypedUnitState(TypedUnitState::Unsupported);
    } else if (json.contains(QLatin1String("typed_unit"))) {
        UnitFactorList factors;
        const QJsonValue typedJson = json.value(QLatin1String("typed_unit"));
        if (typedJson.isArray() && TypedUnits::fromJson(typedJson.toArray(), &factors)
            && sameCleanDimension(TypedUnits::dimension(factors), result.m_dimension))
        {
            result.setTypedUnit(factors);
        } else {
            result.setTypedUnitState(TypedUnitState::Unsupported);
        }
    }
    return result;
}

Error Quantity::error() const
{
    if (isSymbolic())
        return Success;
    if (isCollection()) {
        for (const QVector<Quantity>& row : m_matrix) {
            for (const Quantity& element : row) {
                if (element.error() != Success)
                    return element.error();
            }
        }
        return Success;
    }
    return m_numericValue.error();
}

Quantity& Quantity::operator=(const Quantity& other)
{
    if (this == &other)
        return *this;
    m_numericValue = other.m_numericValue;
    m_dimension = other.m_dimension;
    m_format = other.m_format;
    m_matrix = other.m_matrix;
    m_collectionIsMatrix = other.m_collectionIsMatrix;
    m_symbolicExpression = other.m_symbolicExpression;
    m_approximate = other.m_approximate;
    m_typedUnit = other.m_typedUnit;
    m_typedUnitState = other.m_typedUnitState;
    stripUnits();
    if(other.hasUnit()) {
        m_unit = new CNumber(*other.m_unit);
        m_unitName = other.m_unitName;
        m_unitOrigin = other.m_unitOrigin;
    }
    m_exactExpression = other.m_exactExpression;
    m_factoredForm = other.m_factoredForm;
    cleanDimension();
    return *this;
}

Quantity& Quantity::operator=(Quantity&& other) noexcept
{
    if (this == &other)
        return *this;
    const bool otherHasUnit = other.hasUnit();
    m_numericValue = std::move(other.m_numericValue);
    m_dimension = std::move(other.m_dimension);
    m_format = other.m_format;
    m_matrix = std::move(other.m_matrix);
    m_collectionIsMatrix = other.m_collectionIsMatrix;
    m_symbolicExpression = std::move(other.m_symbolicExpression);
    m_approximate = other.m_approximate;
    m_typedUnit = std::move(other.m_typedUnit);
    m_typedUnitState = std::exchange(other.m_typedUnitState, TypedUnitState::Absent);
    stripUnits();
    if (otherHasUnit) {
        m_unit = std::exchange(other.m_unit, nullptr);
        m_unitName = std::move(other.m_unitName);
        m_unitOrigin = other.m_unitOrigin;
    }
    m_exactExpression = std::move(other.m_exactExpression);
    m_factoredForm = std::move(other.m_factoredForm);
    cleanDimension();
    return *this;
}

Quantity Quantity::operator+(const Quantity& other) const
{
    if (isCollection() || other.isCollection()) {
        if ((!isCollection() && (hasUnit() || hasDimension()))
            || (!other.isCollection() && (other.hasUnit() || other.hasDimension())))
            return DMath::nan(InvalidDimension);
        if (!isCollection() || !other.isCollection())
            return DMath::nan(NotImplemented);
        if (rows() != other.rows() || columns() != other.columns())
            return DMath::nan(DimensionMismatch);

        QVector<QVector<Quantity>> resultRows;
        for (int r = 0; r < m_matrix.size(); ++r) {
            QVector<Quantity> row;
            for (int c = 0; c < m_matrix.at(r).size(); ++c)
                row.append(m_matrix.at(r).at(c) + other.m_matrix.at(r).at(c));
            resultRows.append(row);
        }
        return resultRows.size() == 1 ? Quantity::list(resultRows.at(0)) : Quantity::matrix(resultRows);
    }

    if (!this->sameDimension(other))
        return DMath::nan(DimensionMismatch);
    const InformationUnitFamily info1 = informationUnitFamily(this->unitName());
    const InformationUnitFamily info2 = informationUnitFamily(other.unitName());
    if (info1 != InformationUnitFamily::None
        && info2 != InformationUnitFamily::None
        && info1 != info2)
    {
        // Do not mix byte-family and bit-family implicitly.
        return DMath::nan(DimensionMismatch);
    }
    if (haveConflictingSemanticKinds(*this, other))
        return DMath::nan(DimensionMismatch);
    Quantity result(*this);
    result.m_format = Quantity::Format();
    HNumber lhsAffine;
    HNumber rhsAffine;
    AffineTemperatureScale lhsScale = AffineTemperatureScale::None;
    AffineTemperatureScale rhsScale = AffineTemperatureScale::None;
    const bool lhsIsAffine = tryAffineValueFromBase(*this, &lhsAffine, &lhsScale);
    const bool rhsIsAffine = tryAffineValueFromBase(other, &rhsAffine, &rhsScale);
    if (lhsIsAffine && rhsIsAffine && lhsScale == rhsScale) {
        HNumber baseSum;
        if (tryAffineBaseFromValue(lhsAffine + rhsAffine, lhsScale, &baseSum))
            result.setNumericValue(baseSum);
        else
            result.setNumericValue(result.m_numericValue + other.m_numericValue);
    } else {
        result.setNumericValue(result.m_numericValue + other.m_numericValue);
    }
    if (info1 != InformationUnitFamily::None && info1 == info2
        && this->hasUnit() && other.hasUnit())
    {
        // For storage-style math keep the coarsest explicit unit from operands.
        const Quantity& chosen = this->unit().real >= other.unit().real ? *this : other;
        result.setDisplayUnit(chosen.unit(), chosen.unitName());
        result.setUnitOrigin(chosen.unitOrigin());
        result.copyTypedUnit(chosen);
    } else {
        result.cleanDimension();
        applyCoarsestUnitForLinearSum(*this, other, &result);
    }
    return result;
}

Quantity& Quantity::operator+=(const Quantity& other)
{
    if (!this->sameDimension(other))
        *this = DMath::nan(DimensionMismatch);
    else {
        const InformationUnitFamily info1 = informationUnitFamily(this->unitName());
        const InformationUnitFamily info2 = informationUnitFamily(other.unitName());
        if (info1 != InformationUnitFamily::None
            && info2 != InformationUnitFamily::None
            && info1 != info2)
        {
            *this = DMath::nan(DimensionMismatch);
            return *this;
        }
        if (haveConflictingSemanticKinds(*this, other)) {
            *this = DMath::nan(DimensionMismatch);
            return *this;
        }
        HNumber lhsAffine;
        HNumber rhsAffine;
        AffineTemperatureScale lhsScale = AffineTemperatureScale::None;
        AffineTemperatureScale rhsScale = AffineTemperatureScale::None;
        const bool lhsIsAffine = tryAffineValueFromBase(*this, &lhsAffine, &lhsScale);
        const bool rhsIsAffine = tryAffineValueFromBase(other, &rhsAffine, &rhsScale);
        if (lhsIsAffine && rhsIsAffine && lhsScale == rhsScale) {
            HNumber baseSum;
            if (tryAffineBaseFromValue(lhsAffine + rhsAffine, lhsScale, &baseSum))
                setNumericValue(baseSum);
            else
                setNumericValue(m_numericValue + other.m_numericValue);
        } else {
            setNumericValue(m_numericValue + other.m_numericValue);
        }
        if (info1 != InformationUnitFamily::None && info1 == info2
            && this->hasUnit() && other.hasUnit())
        {
            if (this->unit().real < other.unit().real) {
                this->setDisplayUnit(other.unit(), other.unitName());
                this->setUnitOrigin(other.unitOrigin());
                this->copyTypedUnit(other);
            }
        } else {
            this->cleanDimension();
            applyCoarsestUnitForLinearSum(*this, other, this);
        }
    }
    return *this;
}

Quantity& Quantity::operator-=(const Quantity& other)
{
    return operator=(*this - other);
}

// The typed unit of a product or quotient. A plain number changes nothing.
// A quantity with a dimension but no typed unit makes the result unknown, so
// no partial form is ever shown as typed. A discarded or unsupported typed
// unit stays so until a conversion gives a new unit.
void Quantity::setProductTypedUnit(const Quantity& left, const Quantity& right, bool divide)
{
    if (isCollection() || isNan()) {
        setTypedUnitState(TypedUnitState::Absent);
        return;
    }
    const auto isNeutral = [](const Quantity& q) {
        return q.m_typedUnitState == TypedUnitState::Absent
            && (q.isCollection() || !hasNonZeroDimension(q.m_dimension));
    };
    const auto isBlocked = [](const Quantity& q) {
        return q.m_typedUnitState == TypedUnitState::Discarded
            || q.m_typedUnitState == TypedUnitState::Unsupported;
    };
    if (isBlocked(left) || isBlocked(right)) {
        const bool unsupported = left.m_typedUnitState == TypedUnitState::Unsupported
            || right.m_typedUnitState == TypedUnitState::Unsupported;
        setTypedUnitState(unsupported ? TypedUnitState::Unsupported : TypedUnitState::Discarded);
        return;
    }
    const bool leftPresent = left.m_typedUnitState == TypedUnitState::Present;
    const bool rightPresent = right.m_typedUnitState == TypedUnitState::Present;
    if (!leftPresent && !rightPresent) {
        setTypedUnitState(TypedUnitState::Absent);
        return;
    }
    if ((!leftPresent && !isNeutral(left)) || (!rightPresent && !isNeutral(right))) {
        setTypedUnitState(TypedUnitState::Unsupported);
        return;
    }

    // A plain number keeps the shared factors of the other operand.
    if (!rightPresent) {
        copyTypedUnit(left);
        return;
    }
    if (!leftPresent && !divide) {
        copyTypedUnit(right);
        return;
    }

    UnitFactorList factors = TypedUnits::product(
        leftPresent ? left.m_typedUnit->factors() : UnitFactorList(),
        rightPresent ? right.m_typedUnit->factors() : UnitFactorList(), divide);

    // Approved simplifications win in every mode, so later steps build on
    // them: a kept name such as N·m gives its own factors, and a result made
    // only of SI units, such as V/Ω or kΩ·mA, takes the named SI unit that
    // its unnamed form shows. A named unit that is already one of the typed
    // units, as the metre in km·m/cm, changes nothing: those factors cancel
    // when shown.
    if (hasUnit() && unitOrigin() == UnitOrigin::Semantic) {
        UnitFactorList named;
        if (cachedFactorsForUnitName(unitName(), &named))
            factors = named;
        else {
            setTypedUnitState(TypedUnitState::Unsupported);
            return;
        }
    } else if (hasNonZeroDimension(m_dimension) && factors.size() >= 2
               && TypedUnits::allCoherentSi(factors) && !isUnitExplicit())
    {
        // The unit that SI shows: the unit name, or the name an unnamed
        // result gets.
        UnitFactorList named;
        const bool shown = hasUnit() ? cachedFactorsForUnitName(unitName(), &named)
                                     : shownSiFactors(*this, m_dimension, &named);
        if (shown && named.size() == 1
            && named.first().exponent == 1 && TypedUnits::isSiForm(named.first()))
        {
            const UnitId id = named.first().unit;
            const bool alreadyTyped = std::any_of(factors.cbegin(), factors.cend(),
                                                  [id](const UnitFactor& factor) {
                                                      return factor.unit == id;
                                                  });
            if (!alreadyTyped)
                factors = named;
        }
    }

    // Limits apply after cancellation; past them the typed unit is dropped.
    if (!TypedUnits::withinLimits(factors))
        factors = TypedUnits::normalized(factors);
    setTypedUnit(factors);
}

namespace {

bool isPowerFamilyFactor(const UnitFactor& factor)
{
    return factor.unit == UnitId::VoltAmpere || factor.unit == UnitId::VoltAmpereReactive;
}

bool hasPowerFamilyFactor(const UnitFactorList& factors)
{
    return std::any_of(factors.cbegin(), factors.cend(), isPowerFamilyFactor);
}

// False when a unit name cannot have VA or var in it, which every name of
// those units, with or without a prefix, contains. Saves the cache lookups
// for most products.
bool mayHavePowerFamilyFactor(const Quantity& q)
{
    if (!q.hasUnit())
        return false;
    const QString name = q.unitName();
    return name.contains(u"VA") || name.contains(u"var") || name.contains(u"volt_ampere");
}

// True when a quantity has exactly the unit of its built-in factors, and not
// a user unit saved with a built-in name, as VA saved as 2 W. As for single
// units, conversions to user units never qualify and there is no tolerance.
bool hasBuiltInScale(const Quantity& q, const UnitFactorList& factors)
{
    return !isUserUnitConversion(q) && q.unit() == TypedUnits::scale(factors);
}

// False when a unit name cannot have Hz, Bq, Gy or Sv in it, which every
// name of those units, with or without a prefix, contains.
bool mayHaveDoseOrRateFactor(const Quantity& q)
{
    if (!q.hasUnit())
        return false;
    static const QStringList parts = [] {
        QStringList list;
        for (const UnitId unit : {UnitId::Hertz, UnitId::Becquerel, UnitId::Gray, UnitId::Sievert})
            list << unitSymbol(unit) << ::unitName(unit);
        return list;
    }();
    const QString name = q.unitName();
    return std::any_of(parts.cbegin(), parts.cend(),
                       [&name](const QString& part) { return name.contains(part, Qt::CaseInsensitive); });
}

// True when units of two kinds with the same dimension meet, as Hz and Bq,
// or Gy and Sv, whatever their exponents.
bool hasMixedDoseOrRate(const UnitFactorList& factors)
{
    const auto has = [&factors](UnitId unit) {
        return std::any_of(factors.cbegin(), factors.cend(),
                           [unit](const UnitFactor& factor) { return factor.unit == unit; });
    };
    return (has(UnitId::Hertz) && has(UnitId::Becquerel)) || (has(UnitId::Gray) && has(UnitId::Sievert));
}

// Units of two kinds with the same dimension never simplify by dimension
// alone, even when the result has no dimension. Units combine only with the
// same unit, with any prefix, as in typed units: kVA / VA is 1000, kHz / Hz
// is 1000 and VA·h / s is 3600 VA.
// - Any product or quotient with VA or var keeps its composite unit, as
//   var²/VA, kWh/kVA, W/VA or VA/var. VA / V is A and VA / A is V, the two
//   approved relations; var never takes them.
// - Hz and Bq, or Gy and Sv, keep their composite unit when they meet, as
//   Hz/Bq or Gy/Sv, and in later products and quotients of such a unit.
//   Other products with them, such as Hz·m, keep their older handling.
void applySemanticFamilyRules(Quantity& result, const Quantity& left, const Quantity& right, bool divide)
{
    // These units only come from a unit name, so an operation where no
    // operand has one is never checked further.
    if (!left.hasUnit() && !right.hasUnit())
        return;
    if (result.isCollection() || result.isNan() || result.isUnitExplicit())
        return;
    // A plain number keeps the unit of the other operand.
    const auto isPlainNumber = [](const Quantity& q) { return !q.hasUnit() && q.isDimensionless(); };
    if (isPlainNumber(left) || isPlainNumber(right))
        return;
    const bool mayHavePower = mayHavePowerFamilyFactor(left) || mayHavePowerFamilyFactor(right);
    if (!mayHavePower && !mayHaveDoseOrRateFactor(left) && !mayHaveDoseOrRateFactor(right))
        return;
    // The factors of each unit name, found once for each name. The scales
    // are only compared when one of these units takes part.
    UnitFactorList leftFactors;
    UnitFactorList rightFactors;
    const std::pair<const Quantity*, UnitFactorList*> operands[]
        = {{&left, &leftFactors}, {&right, &rightFactors}};
    bool powerFamily = false;
    bool mixedOperand = false;
    for (const auto& [operand, factors] : operands) {
        if (!operand->hasUnit())
            continue;
        if (!cachedFactorsForUnitName(operand->unitName(), factors))
            return;
        powerFamily = powerFamily || hasPowerFamilyFactor(*factors);
        mixedOperand = mixedOperand || hasMixedDoseOrRate(*factors);
    }
    const UnitFactorList named = TypedUnits::product(leftFactors, rightFactors, divide);
    if (!powerFamily && !mixedOperand && !hasMixedDoseOrRate(named))
        return;
    for (const auto& [operand, factors] : operands) {
        // An operand with no unit name takes the SI unit it shows.
        const bool found = operand->hasUnit()
            || shownSiFactors(*operand, operand->getDimensionByQuantity(), factors);
        if (!found || !hasBuiltInScale(*operand, *factors))
            return;
    }
    const UnitFactorList combined
        = TypedUnits::normalized(TypedUnits::product(leftFactors, rightFactors, divide));
    if (!powerFamily && !mixedOperand && !hasMixedDoseOrRate(combined))
        return;
    if (combined.isEmpty()) {
        result.stripUnits();
        return;
    }
    const auto hasFactor = [&combined](UnitId unit, int exponent) {
        return std::any_of(combined.cbegin(), combined.cend(), [unit, exponent](const UnitFactor& factor) {
            return factor.unit == unit && factor.exponent == exponent;
        });
    };
    if (combined.size() == 2 && hasFactor(UnitId::VoltAmpere, 1)
        && (hasFactor(UnitId::Volt, -1) || hasFactor(UnitId::Ampere, -1)))
    {
        const UnitId unit = hasFactor(UnitId::Volt, -1) ? UnitId::Ampere : UnitId::Volt;
        result.setDisplayUnit(CNumber(1), ::unitName(unit));
        result.setUnitOrigin(UnitOrigin::Semantic);
        return;
    }
    const QString name = TypedUnits::displayName(
        combined, runtimeUnitNegativeExponentStyle() == UnitDisplay::NegativeExponentSuperscript);
    result.setDisplayUnit(TypedUnits::scale(combined), name);
}

// A whole power of a unit made of built-in units raises each of its units,
// as in (1[N·m])^2, which is 1 N²·m², or (1[W] / 1[VA])^2, which is 1 W²·VA⁻²,
// with the exact scale. False when the name is not made of built-in units
// with their own scale, or when a unit would get a power that is not whole;
// the caller then keeps its other handling, such as SI units for km^0.5.
bool raiseUnitFactors(const Quantity& base, const Rational& exponent, Quantity* result)
{
    if (!base.hasUnit() || base.isCollection() || result->isNan() || exponent.isZero())
        return false;
    UnitFactorList factors;
    if (!cachedFactorsForUnitName(base.unitName(), &factors) || !hasBuiltInScale(base, factors))
        return false;
    UnitFactorList powered;
    if (!TypedUnits::power(factors, exponent, &powered) || powered.isEmpty())
        return false;
    const QString name = TypedUnits::displayName(
        powered, runtimeUnitNegativeExponentStyle() == UnitDisplay::NegativeExponentSuperscript);
    result->setDisplayUnit(TypedUnits::scale(powered), name);
    // A power of a typed unit or of a kept name such as N·m keeps that origin.
    const UnitOrigin origin = base.unitOrigin();
    if (origin == UnitOrigin::Typed || origin == UnitOrigin::Semantic)
        result->setUnitOrigin(origin);
    return true;
}

// True for a unit name made of several units, as N·m or W/VA.
bool isCompositeUnitName(const QString& name)
{
    const QString trimmed = name.trimmed();
    return std::any_of(trimmed.cbegin(), trimmed.cend(), [](QChar ch) {
        return ch.isSpace() || ch == MathDsl::MulOpAl1 || ch == MathDsl::MulDotOp || ch == MathDsl::MulCrossOp
            || ch == MathDsl::DivOp;
    });
}

// A whole power of a quantity with a unit that is not made of built-in units,
// as a dimensionless user unit. A single unit takes the power on its own
// exponent; a unit made of several units is dropped, never given an exponent
// on its whole name.
void raiseOtherUnit(const Quantity& base, int exponent, Quantity* result)
{
    QString factor;
    int factorExponent = 1;
    if (isCompositeUnitName(base.unitName())
        || !parseUnitFactorAndExponent(base.unitName(), &factor, &factorExponent))
    {
        return;
    }
    const int power = factorExponent * exponent;
    if (power == 0)
        return;
    result->setDisplayUnit(CMath::raise(base.unit(), CNumber(exponent)),
                           formatUnitFactorWithExponent(factor, power));
    if (base.unitOrigin() == UnitOrigin::Typed)
        result->setUnitOrigin(UnitOrigin::Typed);
}

} // namespace

Quantity Quantity::operator*(const Quantity& other) const
{
    Quantity result = multiplyUnits(other);
    applySemanticFamilyRules(result, *this, other, false);
    result.setProductTypedUnit(*this, other, false);
    return result;
}

// The unit used for calculations. The typed unit is added by operator*.
namespace {

// The unit that a rule gives to a product of two built-in units with any
// prefixes: N·m stays N·m, Pa·m³ and C·V are J, and W·s stays W·s. Empty when
// no such rule applies. Products with a typed prefix such as kPa or ms are
// calculated without the prefixed name, so this is checked on the operands
// as typed.
QString keptProductUnitName(const Quantity& a, const Quantity& b)
{
    if (unitTextContainsExplicitAngleFactor(a.unitName()) || unitTextContainsExplicitAngleFactor(b.unitName()))
        return QString();
    // Every rule has N, Pa, W or C on one side, so other names skip the lookup.
    static const QStringList endings = [] {
        QStringList list;
        for (const UnitId unit : {UnitId::Newton, UnitId::Pascal, UnitId::Watt, UnitId::Coulomb})
            list << unitSymbol(unit) << ::unitName(unit);
        return list;
    }();
    const auto mayMatch = [](const Quantity& q) {
        const QString name = q.unitName().trimmed();
        return std::any_of(endings.cbegin(), endings.cend(),
                           [&name](const QString& ending) { return name.endsWith(ending); });
    };
    if (!mayMatch(a) && !mayMatch(b))
        return QString();
    ProductOperands operands(a, b);
    if (operands.isPair(UnitId::Newton, UnitId::Metre))
        return unitPhrase(UnitPhraseId::NewtonMetre).toString();
    if ((operands.is(0, UnitId::Pascal) && isExactDimension(b, dimensionCubicMetre()))
        || (operands.is(1, UnitId::Pascal) && isExactDimension(a, dimensionCubicMetre())))
    {
        return QString(::unitName(UnitId::Joule));
    }
    if (operands.isPair(UnitId::Watt, UnitId::Second))
        return unitPhrase(UnitPhraseId::WattSecond).toString();
    if (operands.isPair(UnitId::Coulomb, UnitId::Volt))
        return QString(::unitName(UnitId::Joule));
    return QString();
}

} // namespace

Quantity Quantity::multiplyUnits(const Quantity& other) const
{
    if (isCollection() || other.isCollection()) {
        if ((!isCollection() && (hasUnit() || hasDimension()))
            || (!other.isCollection() && (other.hasUnit() || other.hasDimension())))
            return DMath::nan(InvalidDimension);
        if (isCollection() && other.isCollection()
            && (isMatrix() || other.isMatrix())) {
            const int lhsRows = isList() ? 1 : rows();
            const int lhsColumns = columns();
            const bool rhsListAsColumn = other.isList() && lhsColumns == other.columns();
            const int rhsRows = other.isList()
                ? (rhsListAsColumn ? other.columns() : 1)
                : other.rows();
            const int rhsColumns = other.isList()
                ? (rhsListAsColumn ? 1 : other.columns())
                : other.columns();
            if (lhsColumns != rhsRows)
                return DMath::nan(DimensionMismatch);
            QVector<QVector<Quantity>> resultRows;
            for (int r = 0; r < lhsRows; ++r) {
                QVector<Quantity> row;
                for (int c = 0; c < rhsColumns; ++c) {
                    Quantity sum(0);
                    for (int k = 0; k < lhsColumns; ++k) {
                        const Quantity& left = isList()
                            ? m_matrix.at(0).at(k)
                            : m_matrix.at(r).at(k);
                        const Quantity& right = other.isList()
                            ? other.m_matrix.at(0).at(rhsListAsColumn ? k : c)
                            : other.m_matrix.at(k).at(c);
                        sum += left * right;
                    }
                    row.append(sum);
                }
                resultRows.append(row);
            }
            if (resultRows.size() == 1) {
                if (resultRows.at(0).size() == 1)
                    return resultRows.at(0).at(0);
                return Quantity::list(resultRows.at(0));
            }
            return Quantity::matrix(resultRows);
        }

        const bool lhsCollection = isCollection();
        const bool rhsCollection = other.isCollection();
        if (lhsCollection && rhsCollection)
            return DMath::nan(NotImplemented);
        const QVector<QVector<Quantity>> source =
            lhsCollection ? m_matrix : other.m_matrix;
        QVector<QVector<Quantity>> resultRows;
        for (int r = 0; r < source.size(); ++r) {
            QVector<Quantity> row;
            for (int c = 0; c < source.at(r).size(); ++c) {
                const Quantity& left = lhsCollection ? m_matrix.at(r).at(c) : *this;
                const Quantity& right = rhsCollection ? other.m_matrix.at(r).at(c) : other;
                row.append(left * right);
            }
            resultRows.append(row);
        }
        return resultRows.size() == 1 ? Quantity::list(resultRows.at(0)) : Quantity::matrix(resultRows);
    }

    if (combinesCalculationOnlyUnit(*this, other)) {
        Quantity result = withoutCalculationOnlyUnit(*this).multiplyUnits(withoutCalculationOnlyUnit(other));
        // The rules for N·m, Pa·m³, W·s and C·V still see the typed prefixed
        // unit, so 2[MPa] * 3[L] is in J as 2[Pa] * 3[L] is.
        if (!result.isNan() && result.unitOrigin() != UnitOrigin::Semantic) {
            const QString kept = keptProductUnitName(*this, other);
            if (!kept.isEmpty())
                result.setCoherentSiDisplayUnit(kept);
        }
        return result;
    }

    Quantity result(*this);

    if (this->isDimensionless()
        && this->numericValue().isNearReal()
        && other.hasUnit()
        && affineTemperatureScaleFromDisplayUnitName(other.unitName()) != AffineTemperatureScale::None)
    {
        CNumber scaledBaseValue;
        if (tryAffineScaleByRealScalar(other, this->numericValue().real, &scaledBaseValue)) {
            result = other;
            result.setNumericValue(scaledBaseValue);
            return result;
        }
    } else if (other.isDimensionless()
               && other.numericValue().isNearReal()
               && this->hasUnit()
               && affineTemperatureScaleFromDisplayUnitName(this->unitName()) != AffineTemperatureScale::None)
    {
        CNumber scaledBaseValue;
        if (tryAffineScaleByRealScalar(*this, other.numericValue().real, &scaledBaseValue)) {
            result = *this;
            result.setNumericValue(scaledBaseValue);
            return result;
        }
    }

    result.setNumericValue(result.m_numericValue * other.m_numericValue);
    const bool lhsExplicitAngleUnit =
        this->hasUnit() && Units::isExplicitAngleUnitName(this->unitName());
    const bool rhsExplicitAngleUnit =
        other.hasUnit() && Units::isExplicitAngleUnitName(other.unitName());
    const bool lhsExplicitAngleDimensionless =
        lhsExplicitAngleUnit && this->isDimensionless();
    const bool rhsExplicitAngleDimensionless =
        rhsExplicitAngleUnit && other.isDimensionless();
    const auto isPureInverseTimeQuantity = [](const Quantity& quantity) {
        QMap<UnitQuantity, Rational> dimension = quantity.getDimensionByQuantity();
        return dimension.size() == 1
               && dimension.contains(UnitQuantity::Time)
               && dimension.value(UnitQuantity::Time) == Rational(-1);
    };
    // A scalar factor keeps the unit of the other operand. The formatter
    // picks a readable SI prefix for display; it is never stored here.
    const auto copyDisplayUnit = [&](const Quantity& source) {
        result.stripUnits();
        result.m_unit = new CNumber(source.unit());
        result.m_unitName = source.unitName();
        result.m_unitOrigin = source.unitOrigin();
    };
    const auto unitTextContainsExplicitAngleFactor = [](const QString& unitText) {
        if (unitText.isEmpty())
            return false;
        QString token;
        auto flushTokenIsAngle = [&]() {
            if (token.isEmpty())
                return false;
            QString base = token.trimmed();
            token.clear();
            while (!base.isEmpty()
                   && (UnicodeChars::isSuperscriptDigit(base.at(base.size() - 1))
                       || UnicodeChars::isSuperscriptSign(base.at(base.size() - 1))))
            {
                base.chop(1);
            }
            return !base.isEmpty() && Units::isExplicitAngleUnitName(base);
        };
        for (int i = 0; i < unitText.size(); ++i) {
            const QChar ch = unitText.at(i);
            const bool isUnitChar =
                UnicodeChars::isUnitIdentifierChar(ch)
                || UnicodeChars::isSuperscriptDigit(ch)
                || UnicodeChars::isSuperscriptSign(ch);
            if (isUnitChar) {
                token += ch;
                continue;
            }
            if (flushTokenIsAngle())
                return true;
        }
        return flushTokenIsAngle();
    };
    if (!other.isDimensionless()) {
        result.stripUnits();
        auto i = other.m_dimension.constBegin();
        while (i != other.m_dimension.constEnd()) {
            const auto& exp = i.value();
            const auto& name = i.key();
            if (!result.m_dimension.contains(name))
                result.m_dimension[name] = Rational(0);
            result.m_dimension[name] += exp;
            ++i;
        }
        result.cleanDimension();

        // Preserve preferred display unit when multiplying a dimensionless
        // value by a quantity with an explicit display unit.
        if (this->isDimensionless()
            && other.hasUnit()
            && !lhsExplicitAngleUnit)
        {
            copyDisplayUnit(other);
        }
    }

    if (!result.hasUnit()) {
        const QString n1 = normalizeUnitName(this->unitName());
        const QString n2 = normalizeUnitName(other.unitName());
        // The rules below use the built-in unit behind any prefix, so they
        // give the same unit for kW·s as for W·s.
        ProductOperands operands(*this, other);
        const bool hasExplicitAngleFactorOperand =
            unitTextContainsExplicitAngleFactor(this->unitName())
            || unitTextContainsExplicitAngleFactor(other.unitName());
        const bool isNewtonMetrePair =
            operands.isPair(UnitId::Newton, UnitId::Metre)
            || (isExactDimension(*this, dimensionNewton()) && isExactDimension(other, dimensionMetre()))
            || (isExactDimension(*this, dimensionMetre()) && isExactDimension(other, dimensionNewton()));
        // VA and var have the dimension of W but are other quantities, so
        // rules that name W results never use them.
        const auto isApparentOrReactivePower = [](const Quantity& q) {
            if (!mayHavePowerFamilyFactor(q))
                return false;
            const SemanticUnitKind kind = semanticUnitKind(q);
            return kind == SemanticUnitKind::ApparentPower || kind == SemanticUnitKind::ReactivePower;
        };
        const bool otherPowerOperand = isApparentOrReactivePower(*this) || isApparentOrReactivePower(other);
        CNumber hourProductScale;
        QString hourProductName;
        if (!hasExplicitAngleFactorOperand && isNewtonMetrePair) {
            // Keep N·m explicit by default because it is semantically ambiguous:
            // energy is expressed in J, while torque is commonly expressed as N·m.
            // Users can still request an explicit conversion target ("-> joule").
            result.setCoherentSiDisplayUnit(unitPhrase(UnitPhraseId::NewtonMetre).toString());
        } else if (!hasExplicitAngleFactorOperand
                   && tryHourProductUnit(*this, other, &hourProductScale, &hourProductName))
        {
            // W·h is Wh and A·h is Ah in every result unit mode.
            result.setDisplayUnit(hourProductScale, hourProductName);
            result.setUnitOrigin(UnitOrigin::Semantic);
        } else if (!hasExplicitAngleFactorOperand
                   && ((operands.is(0, UnitId::Pascal)
                    && isExactDimension(other, dimensionCubicMetre()))
                   || (operands.is(1, UnitId::Pascal)
                       && isExactDimension(*this, dimensionCubicMetre()))))
        {
            result.setCoherentSiDisplayUnit(QString(::unitName(UnitId::Joule)));
        } else if (!hasExplicitAngleFactorOperand && !otherPowerOperand
                   && (operands.isPair(UnitId::Watt, UnitId::Second)
                   || (isExactDimension(*this, dimensionWatt())
                       && isExactDimension(other, dimensionSecond())
                       && !other.hasUnit())
                   || (isExactDimension(*this, dimensionSecond())
                       && isExactDimension(other, dimensionWatt())
                       && !this->hasUnit())))
        {
            // Keep W·s explicit by default: although dimensionally equal to J,
            // it often conveys time-integration context (power over time).
            // Auto-collapsing to J can hide that intent unless user requests
            // an explicit conversion ("-> joule").
            result.setCoherentSiDisplayUnit(unitPhrase(UnitPhraseId::WattSecond).toString());
        } else if (!hasExplicitAngleFactorOperand
                   && operands.isPair(UnitId::Coulomb, UnitId::Volt))
        {
            result.setCoherentSiDisplayUnit(QString(::unitName(UnitId::Joule)));
        } else if (!hasExplicitAngleFactorOperand
                   && ((isExactDimension(*this, dimensionVolt())
                    && isExactDimension(other, dimensionSecond()))
                   || (isExactDimension(other, dimensionVolt())
                       && isExactDimension(*this, dimensionSecond()))))
        {
            result.setCoherentSiDisplayUnit(QString(::unitName(UnitId::Weber)));
        } else if (!hasExplicitAngleFactorOperand
                   && ((isExactDimension(*this, dimensionVolt())
                    && isExactDimension(other, dimensionAmpere()))
                   || (isExactDimension(other, dimensionVolt())
                       && isExactDimension(*this, dimensionAmpere()))))
        {
            result.setCoherentSiDisplayUnit(QString(::unitName(UnitId::Watt)));
        } else if (!hasExplicitAngleFactorOperand && !otherPowerOperand
                   && ((isExactDimension(*this, dimensionWatt())
                    && isExactDimension(other, dimensionVolt()))
                   || (isExactDimension(other, dimensionWatt())
                       && isExactDimension(*this, dimensionVolt()))))
        {
            result.setCoherentSiDisplayUnit(unitPhrase(UnitPhraseId::VoltSquaredAmpere).toString());
        } else if (!hasExplicitAngleFactorOperand
                   && ((isExactDimension(*this, dimensionFarad())
                    && isExactDimension(other, dimensionVolt()))
                   || (isExactDimension(other, dimensionFarad())
                       && isExactDimension(*this, dimensionVolt()))))
        {
            result.setCoherentSiDisplayUnit(QString(::unitName(UnitId::Coulomb)));
        } else if (!hasExplicitAngleFactorOperand
                   && ((isExactDimension(*this, dimensionTesla())
                    && isExactDimension(other, dimensionSquareMetre()))
                   || (isExactDimension(other, dimensionTesla())
                       && isExactDimension(*this, dimensionSquareMetre()))))
        {
            result.setCoherentSiDisplayUnit(QString(::unitName(UnitId::Weber)));
        } else if (!hasExplicitAngleFactorOperand
                   && ((isExactDimension(*this, dimensionPascal())
                    && isExactDimension(other, dimensionSquareMetre()))
                   || (isExactDimension(other, dimensionPascal())
                       && isExactDimension(*this, dimensionSquareMetre()))))
        {
            result.setCoherentSiDisplayUnit(QString(::unitName(UnitId::Newton)));
        } else if (((this->hasUnit() && Units::isExplicitAngleUnitName(this->unitName())
                     && isPureInverseTimeQuantity(other))
                    || (other.hasUnit() && Units::isExplicitAngleUnitName(other.unitName())
                        && isPureInverseTimeQuantity(*this))))
        {
            const Quantity& angle =
                this->hasUnit() && Units::isExplicitAngleUnitName(this->unitName())
                ? *this : other;
            result.setAnglePerSecondDisplayUnit(angle);
        } else if (this->hasUnit()
                   && other.hasUnit()
                   && !result.isDimensionless()
                   && !(isExactDimension(*this, dimensionMetre())
                        && isExactDimension(other, dimensionMetre()))) {
            result.setDisplayUnit(this->unit() * other.unit(),
                                  composeProductUnitName(this->unitName(), other.unitName()));
        } else if (!hasExplicitAngleFactorOperand
                   && ((isSteradianUnitName(n1)
                    && isExactDimension(other, dimensionCandela()))
                   || (isSteradianUnitName(n2)
                       && isExactDimension(*this, dimensionCandela()))))
        {
            // This mapping is unambiguous in this context: cd·sr is luminous flux.
            result.setCoherentSiDisplayUnit(QString(::unitName(UnitId::Lumen)));
        }
    }

    if (!result.hasUnit()) {
        if (this->isDimensionless() && other.hasUnit())
            copyDisplayUnit(other);
        else if (other.isDimensionless() && this->hasUnit())
            copyDisplayUnit(*this);
    }

    if (lhsExplicitAngleDimensionless && !other.isDimensionless()) {
        QString otherUnitName = other.unitName();
        if (otherUnitName.isEmpty()) {
            Quantity canonical(other);
            canonical.cleanDimension();
            Units::findUnit(canonical, false);
            otherUnitName = canonical.unitName();
        }
        if (isPureInverseTimeQuantity(other))
            result.setAnglePerSecondDisplayUnit(*this);
        else
            result.setDisplayUnit(this->unit() * other.unit(),
                                  composeProductUnitName(this->unitName(), otherUnitName));
    } else if (rhsExplicitAngleDimensionless && !this->isDimensionless()) {
        QString thisUnitName = this->unitName();
        if (thisUnitName.isEmpty()) {
            Quantity canonical(*this);
            canonical.cleanDimension();
            Units::findUnit(canonical, false);
            thisUnitName = canonical.unitName();
        }
        if (isPureInverseTimeQuantity(*this))
            result.setAnglePerSecondDisplayUnit(other);
        else
            result.setDisplayUnit(this->unit() * other.unit(),
                                  composeProductUnitName(other.unitName(), thisUnitName));
    }

    if (!result.hasUnit() && !result.isDimensionless()) {
        if (this->hasUnit()
            && !other.hasUnit()
            && !other.isDimensionless()
            && unitTextContainsExplicitAngleFactor(this->unitName()))
        {
            Quantity canonical(other);
            canonical.cleanDimension();
            Units::findUnit(canonical, false);
            if (canonical.hasUnit()) {
                result.setDisplayUnit(this->unit() * other.unit(),
                                      composeProductUnitName(this->unitName(),
                                                             canonical.unitName()));
            }
        } else if (other.hasUnit()
                   && !this->hasUnit()
                   && !this->isDimensionless()
                   && unitTextContainsExplicitAngleFactor(other.unitName()))
        {
            Quantity canonical(*this);
            canonical.cleanDimension();
            Units::findUnit(canonical, false);
            if (canonical.hasUnit()) {
                result.setDisplayUnit(this->unit() * other.unit(),
                                      composeProductUnitName(other.unitName(),
                                                             canonical.unitName()));
            }
        }
    }

    if (result.hasUnit()) {
        // Renaming keeps where the unit came from.
        const UnitOrigin origin = result.unitOrigin();
        const QString factorSimplified = simplifyRepeatedCompositeDisplayUnitFactors(result.unitName());
        if (factorSimplified != result.unitName())
            result.setDisplayUnit(result.unit(), factorSimplified);
        const QString simplified = simplifyExplicitAngleCompositeDisplayUnits(result.unitName());
        if (simplified != result.unitName())
            result.setDisplayUnit(result.unit(), simplified);
        result.setUnitOrigin(origin);
    }

    return result;
}

Quantity Quantity::operator*(const CNumber& other) const
{
    Quantity result(*this);
    result.setNumericValue(result.m_numericValue * other);
    return result;
}

Quantity Quantity::operator*(const HNumber& other) const
{
    return operator*(CNumber(other));
}

Quantity &Quantity::operator*=(const Quantity& other)
{
    return operator=(*this * other);
}

Quantity Quantity::operator/(const Quantity& other) const
{
    Quantity result = divideUnits(other);
    applySemanticFamilyRules(result, *this, other, true);
    result.setProductTypedUnit(*this, other, true);
    return result;
}

// The unit used for calculations. The typed unit is added by operator/.
Quantity Quantity::divideUnits(const Quantity& other) const
{
    if (isCollection() || other.isCollection()) {
        if ((!isCollection() && (hasUnit() || hasDimension()))
            || (!other.isCollection() && (other.hasUnit() || other.hasDimension())))
            return DMath::nan(InvalidDimension);
        if (other.isCollection() && !isCollection())
            return DMath::nan(NotImplemented);
        if (isCollection() && other.isCollection())
            return DMath::nan(NotImplemented);
        QVector<QVector<Quantity>> resultRows;
        for (int r = 0; r < m_matrix.size(); ++r) {
            QVector<Quantity> row;
            for (int c = 0; c < m_matrix.at(r).size(); ++c) {
                const Quantity& divisor = other.isCollection() ? other.m_matrix.at(r).at(c) : other;
                row.append(m_matrix.at(r).at(c) / divisor);
            }
            resultRows.append(row);
        }
        return resultRows.size() == 1 ? Quantity::list(resultRows.at(0)) : Quantity::matrix(resultRows);
    }

    if (combinesCalculationOnlyUnit(*this, other))
        return withoutCalculationOnlyUnit(*this).divideUnits(withoutCalculationOnlyUnit(other));

    Quantity result(*this);

    if (other.isDimensionless()
        && other.numericValue().isNearReal()
        && this->hasUnit()
        && affineTemperatureScaleFromDisplayUnitName(this->unitName()) != AffineTemperatureScale::None)
    {
        CNumber scaledBaseValue;
        if (tryAffineScaleByRealScalar(*this,
                                       HNumber(1) / other.numericValue().real,
                                       &scaledBaseValue))
        {
            result = *this;
            result.setNumericValue(scaledBaseValue);
            return result;
        }
    }

    result.setNumericValue(result.m_numericValue / other.m_numericValue);
    const auto isPureTimeQuantity = [](const Quantity& quantity) {
        QMap<UnitQuantity, Rational> dimension = quantity.getDimensionByQuantity();
        return dimension.size() == 1
               && dimension.contains(UnitQuantity::Time)
               && dimension.value(UnitQuantity::Time) == Rational(1);
    };
    const auto copyDisplayUnit = [&](const Quantity& source) {
        result.stripUnits();
        result.m_unit = new CNumber(source.unit());
        result.m_unitName = source.unitName();
        result.m_unitOrigin = source.unitOrigin();
    };
    const auto unitTextContainsExplicitAngleFactor = [](const QString& unitText) {
        if (unitText.isEmpty())
            return false;
        QString token;
        auto flushTokenIsAngle = [&]() {
            if (token.isEmpty())
                return false;
            QString base = token.trimmed();
            token.clear();
            while (!base.isEmpty()
                   && (UnicodeChars::isSuperscriptDigit(base.at(base.size() - 1))
                       || UnicodeChars::isSuperscriptSign(base.at(base.size() - 1))))
            {
                base.chop(1);
            }
            return !base.isEmpty() && Units::isExplicitAngleUnitName(base);
        };
        for (int i = 0; i < unitText.size(); ++i) {
            const QChar ch = unitText.at(i);
            const bool isUnitChar =
                UnicodeChars::isUnitIdentifierChar(ch)
                || UnicodeChars::isSuperscriptDigit(ch)
                || UnicodeChars::isSuperscriptSign(ch);
            if (isUnitChar) {
                token += ch;
                continue;
            }
            if (flushTokenIsAngle())
                return true;
        }
        return flushTokenIsAngle();
    };
    const auto firstExplicitAngleFactorToken = [](const QString& unitText) -> QString {
        if (unitText.isEmpty())
            return QString();
        QString token;
        const QString degreeName = ::unitName(UnitId::Degree);
        const QString degreeAlias = Units::degreeAliasSymbol();
        auto normalizeAngleToken = [&](const QString& rawToken) -> QString {
            QString normalized = rawToken.trimmed();
            if (normalized.isEmpty())
                return normalized;

            int suffixStart = normalized.size();
            while (suffixStart > 0) {
                const QChar ch = normalized.at(suffixStart - 1);
                if (!UnicodeChars::isSuperscriptDigit(ch)
                    && !UnicodeChars::isSuperscriptSign(ch))
                {
                    break;
                }
                --suffixStart;
            }
            QString base = normalized.left(suffixStart).trimmed();
            const QString exponentSuffix = normalized.mid(suffixStart);
            while (!base.isEmpty()
                   && (UnicodeChars::isSuperscriptDigit(base.at(base.size() - 1))
                       || UnicodeChars::isSuperscriptSign(base.at(base.size() - 1))))
            {
                base.chop(1);
            }
            if (!Units::isExplicitAngleUnitName(base))
                return QString();

            if (base.startsWith(UnicodeChars::DegreeSign))
                return degreeAlias + base.mid(1) + exponentSuffix;
            if (base.startsWith(degreeName)) {
                const int n = degreeName.size();
                if (base.size() == n || !base.at(n).isLetter())
                    return degreeAlias + base.mid(n) + exponentSuffix;
            }
            if (base.startsWith(degreeAlias))
                return base + exponentSuffix;
            return base + exponentSuffix;
        };
        auto flushToken = [&]() {
            if (token.isEmpty())
                return QString();
            QString raw = token;
            token.clear();
            return normalizeAngleToken(raw);
        };
        for (int i = 0; i < unitText.size(); ++i) {
            const QChar ch = unitText.at(i);
            const bool isUnitChar =
                UnicodeChars::isUnitIdentifierChar(ch)
                || UnicodeChars::isSuperscriptDigit(ch)
                || UnicodeChars::isSuperscriptSign(ch);
            if (isUnitChar) {
                token += ch;
                continue;
            }
            const QString factor = flushToken();
            if (!factor.isEmpty())
                return factor;
        }
        return flushToken();
    };
    if (!other.isDimensionless()) {
        result.stripUnits();
        auto i = other.m_dimension.constBegin();
        while (i != other.m_dimension.constEnd()) {
            const auto& exp = i.value();
            const auto& name = i.key();
            if (!result.m_dimension.contains(name))
                result.m_dimension[name] = Rational(0);
            result.m_dimension[name] -= exp;
            ++i;
        }
        result.cleanDimension();

        const UnitId u1 = unitIdForName(this->unitName());
        // Keep user-intended energy-per-geometry forms in their original domain
        // unless conversion is explicitly requested, to avoid context loss:
        // J/m² (energy/area) vs N/m (force/length), and
        // J/m³ (energy density) vs Pa (pressure).
        if (((this->hasUnit() && u1 == UnitId::Joule)
             || isExactDimension(*this, dimensionJoule()))
            && isExactDimension(other, dimensionSquareMetre()))
        {
            result.setCoherentSiDisplayUnit(unitPhrase(UnitPhraseId::JoulePerSquareMetre).toString());
            return result;
        }
        if (((this->hasUnit() && u1 == UnitId::Joule)
             || isExactDimension(*this, dimensionJoule()))
            && isExactDimension(other, dimensionCubicMetre()))
        {
            result.setCoherentSiDisplayUnit(unitPhrase(UnitPhraseId::JoulePerCubicMetre).toString());
            return result;
        }

        if (isExactDimension(*this, dimensionJoule())
            && isExactDimension(other, dimensionSecond()))
        {
            result.setCoherentSiDisplayUnit(QString(::unitName(UnitId::Watt)));
            return result;
        }

        // Preserve explicit angle-unit intent for angular-rate expressions,
        // even when the denominator unit has no own display token (e.g. minute).
        if (this->hasUnit()
            && Units::isExplicitAngleUnitName(this->unitName())
            && isPureTimeQuantity(other))
        {
            result.setAnglePerSecondDisplayUnit(*this);
            return result;
        }

        if (this->hasUnit() && other.hasUnit() && !result.isDimensionless()) {
            Quantity canonical(result);
            canonical.cleanDimension();
            Units::findUnit(canonical, false);
            const bool hasExplicitAngleFactorOperand =
                unitTextContainsExplicitAngleFactor(this->unitName())
                || unitTextContainsExplicitAngleFactor(other.unitName());
            if (hasExplicitAngleFactorOperand) {
                QString angleFactorToken =
                    firstExplicitAngleFactorToken(this->unitName());
                if (angleFactorToken.isEmpty())
                    angleFactorToken = firstExplicitAngleFactorToken(other.unitName());

                QString canonicalName = canonical.unitName();
                QString displayName;
                if (canonicalName.isEmpty()) {
                    displayName = angleFactorToken;
                } else if (unitTextContainsExplicitAngleFactor(canonicalName)) {
                    displayName = canonicalName;
                } else if (!angleFactorToken.isEmpty()) {
                    displayName = composeProductUnitName(angleFactorToken, canonicalName);
                } else {
                    displayName = canonicalName;
                }

                if (!displayName.isEmpty()) {
                    const CNumber displayUnitValue =
                        canonical.hasUnit()
                        ? canonical.unit()
                        : (this->unit() / other.unit());
                    result.setDisplayUnit(displayUnitValue, displayName);
                    return result;
                }
            }
            // A current has no composed name worth keeping (V/Ω, W/V).
            // Leave the result unnamed, like an ampere literal, so the
            // formatter shows A with a readable prefix and later products
            // cancel the same way they do for 1 A.
            if (isExactDimension(result, dimensionAmpere()))
                return result;
            const UnitId canonicalId =
                unitIdForName(canonical.unitName());
            if (isPreferredCanonicalDisplayUnit(canonicalId)
                || isPureTimeQuantity(result))
            {
                result.setDisplayUnit(canonical.unit(), canonical.unitName());
            } else if (isSpeedDimension(result.getDimensionByQuantity())) {
                QString speedUnitName;
                CNumber speedUnitValue;
                if (tryNamedSpeedDisplayUnit(this->unit() / other.unit(),
                                             &speedUnitName,
                                             &speedUnitValue))
                {
                    result.setDisplayUnit(speedUnitValue, speedUnitName);
                } else {
                    result.setDisplayUnit(this->unit() / other.unit(),
                                          composeQuotientUnitName(this->unitName(), other.unitName()));
                }
            } else {
                result.setDisplayUnit(this->unit() / other.unit(),
                                      composeQuotientUnitName(this->unitName(), other.unitName()));
            }
            return result;
        }

        if (!result.hasUnit()
            && !result.isDimensionless()
            && this->hasUnit()
            && !other.hasUnit()
            && unitTextContainsExplicitAngleFactor(this->unitName()))
        {
            Quantity canonicalResult(result);
            canonicalResult.cleanDimension();
            Units::findUnit(canonicalResult, false);

            QString angleFactorToken = firstExplicitAngleFactorToken(this->unitName());
            QString canonicalName = canonicalResult.unitName();
            QString displayName;
            if (canonicalName.isEmpty()) {
                displayName = angleFactorToken;
            } else if (unitTextContainsExplicitAngleFactor(canonicalName)) {
                displayName = canonicalName;
            } else if (!angleFactorToken.isEmpty()) {
                displayName = composeProductUnitName(angleFactorToken, canonicalName);
            } else {
                displayName = canonicalName;
            }

            if (!displayName.isEmpty()) {
                const CNumber displayUnitValue =
                    canonicalResult.hasUnit()
                    ? canonicalResult.unit()
                    : (this->unit() / other.unit());
                result.setDisplayUnit(displayUnitValue, displayName);
                return result;
            }
        }
    } else if (this->hasUnit()) {
        const bool divisorHasExplicitAngleUnit =
            other.hasUnit() && Units::isExplicitAngleUnitName(other.unitName());
        if (divisorHasExplicitAngleUnit) {
            result.setDisplayUnit(this->unit() / other.unit(),
                                  composeQuotientUnitName(this->unitName(), other.unitName()));
        } else {
            copyDisplayUnit(*this);
        }
    } else if (other.hasUnit()
               && Units::isExplicitAngleUnitName(other.unitName())
               && !result.isDimensionless())
    {
        Quantity canonicalNumerator(*this);
        canonicalNumerator.cleanDimension();
        Units::findUnit(canonicalNumerator, false);
        if (canonicalNumerator.hasUnit()) {
            result.setDisplayUnit(canonicalNumerator.unit() / other.unit(),
                                  composeQuotientUnitName(canonicalNumerator.unitName(),
                                                          other.unitName()));
        }
    }

    if (result.hasUnit()) {
        // Renaming keeps where the unit came from.
        const UnitOrigin origin = result.unitOrigin();
        const QString simplified = simplifyExplicitAngleCompositeDisplayUnits(result.unitName());
        if (simplified != result.unitName())
            result.setDisplayUnit(result.unit(), simplified);
        result.setUnitOrigin(origin);
    }

    return result;
}

Quantity Quantity::operator/(const HNumber& other) const
{
    return operator/(CNumber(other));
}

Quantity Quantity::operator/(const CNumber& other) const
{
    Quantity result(*this);
    result.setNumericValue(result.m_numericValue / other);
    result.cleanDimension();
    return result;
}

Quantity &Quantity::operator/=(const Quantity& other)
{
    return operator=(*this/other);
}

Quantity Quantity::operator%(const Quantity& other) const
{
    Quantity result(*this);
    result.setNumericValue(result.m_numericValue % other.m_numericValue);
    return result;
}

Quantity Quantity::operator&(const Quantity& other) const
{
    ENSURE_DIMENSIONLESS(*this);
    ENSURE_DIMENSIONLESS(other);
    Quantity result(*this);
    result.setNumericValue(result.m_numericValue & other.m_numericValue);
    return result;
}

Quantity &Quantity::operator&=(const Quantity& other)
{
    return operator=(*this & other);
}

Quantity Quantity::operator|(const Quantity& other) const
{
    ENSURE_DIMENSIONLESS(*this);
    ENSURE_DIMENSIONLESS(other);
    Quantity result(*this);
    result.setNumericValue(result.m_numericValue | other.m_numericValue);
    return result;
}

Quantity &Quantity::operator|=(const Quantity& other)
{
    return operator=(*this | other);
}

Quantity Quantity::operator^(const Quantity& other) const
{
    ENSURE_DIMENSIONLESS(*this);
    ENSURE_DIMENSIONLESS(other);
    Quantity result(*this);
    result.setNumericValue(result.m_numericValue ^ other.m_numericValue);
    return result;
}

Quantity &Quantity::operator^=(const Quantity& other)
{
    return operator=(*this ^ other);
}

Quantity Quantity::operator~() const
{
    ENSURE_DIMENSIONLESS(*this);
    Quantity result(*this);
    result.setNumericValue(~result.m_numericValue);
    return result;
}

Quantity Quantity::operator>>(const Quantity& other) const
{
    ENSURE_DIMENSIONLESS(*this);
    ENSURE_DIMENSIONLESS(other);
    Quantity result(*this);
    result.setNumericValue(result.m_numericValue >> other.m_numericValue);
    return result;
}

Quantity Quantity::operator<<(const Quantity& other) const
{
    ENSURE_DIMENSIONLESS(*this);
    ENSURE_DIMENSIONLESS(other);
    Quantity result(*this);
    result.setNumericValue(result.m_numericValue << other.m_numericValue);
    return result;
}

Quantity::Format::Format()
    : CNumber::Format()
{
}

Quantity::Format::Format(const CNumber::Format& other)
    : CNumber::Format(other)
{
}

Quantity::Format::Format(const HNumber::Format& other)
    : CNumber::Format(other)
{
}

Quantity::Format Quantity::Format::operator+(const Quantity::Format& other) const
{
    return Quantity::Format(CNumber::Format::operator+(static_cast<const CNumber::Format&>(other)));
}

void Quantity::Format::serialize(QJsonObject& json) const
{
    switch (mode) {
    case Mode::General:
        json["mode"] = QStringLiteral("General");
        break;
    case Mode::Fixed:
        json["mode"] = QStringLiteral("Fixed");
        break;
    case Mode::Scientific:
        json["mode"] = QStringLiteral("Scientific");
        break;
    case Mode::Engineering:
        json["mode"] = QStringLiteral("Engineering");
        break;
    case Mode::Sexagesimal:
        json["mode"] = QStringLiteral("Sexagesimal");
        break;
    case Mode::Null:
        break;
    }

    switch (base) {
    case Base::Binary:
        json["base"] = QStringLiteral("Binary");
        break;
    case Base::Octal:
        json["base"] = QStringLiteral("Octal");
        break;
    case Base::Hexadecimal:
        json["base"] = QStringLiteral("Hexadecimal");
        break;
    case Base::Decimal:
        json["base"] = QStringLiteral("Decimal");
        break;
    case Base::Null:
        break;
    }

    switch (notation) {
    case Notation::Cartesian:
        json["form"] = ComplexForm::toString(ComplexForm::Rectangular);
        break;
    case Notation::Polar:
        json["form"] = ComplexForm::toString(ComplexForm::Exponential);
        break;
    case Notation::Trigonometric:
        json["form"] = ComplexForm::toString(ComplexForm::Trigonometric);
        break;
    case Notation::Cis:
        json["form"] = ComplexForm::toString(ComplexForm::Cis);
        break;
    case Notation::PolarAngle:
        json["form"] = ComplexForm::toString(ComplexForm::Phasor);
        break;
    case Notation::Null:
    default:
        break;
    }

    if (precision != PrecisionNull)
        json["precision"] = precision;
    if (paddedBits != 0)
        json["padded_bits"] = paddedBits;
    if (forcedExponent != ForcedExponentNull)
        json["forced_exponent"] = forcedExponent;
}

Quantity::Format Quantity::Format::deSerialize(const QJsonObject& json)
{
    Format result;
    if (json.contains("mode")) {
        auto strMode = json["mode"].toString();
        if (strMode == "General")
            result.mode = Mode::General;
        else if (strMode == "Fixed")
            result.mode = Mode::Fixed;
        else if (strMode == "Scientific")
            result.mode = Mode::Scientific;
        else if (strMode == "Engineering")
            result.mode = Mode::Engineering;
        else if (strMode == "Sexagesimal")
            result.mode = Mode::Sexagesimal;
        else
            result.mode = Mode::Null;
    } else
        result.mode = Mode::Null;

    if (json.contains("base")) {
        auto strBase = json["base"].toString();
        if (strBase == "Binary")
            result.base = Base::Binary;
        else if (strBase == "Octal")
            result.base = Base::Octal;
        else if (strBase == "Decimal")
            result.base = Base::Decimal;
        else if (strBase == "Hexadecimal")
            result.base = Base::Hexadecimal;
        else
            result.base = Base::Null;
    } else
        result.base = Base::Null;

    if (json.contains("form")) {
        const char form = ComplexForm::fromString(json["form"].toString(), '\0');
        if (form == ComplexForm::Rectangular)
            result.notation = Notation::Cartesian;
        else if (form == ComplexForm::Exponential)
            result.notation = Notation::Polar;
        else if (form == ComplexForm::Trigonometric)
            result.notation = Notation::Trigonometric;
        else if (form == ComplexForm::Cis)
            result.notation = Notation::Cis;
        else if (form == ComplexForm::Phasor)
            result.notation = Notation::PolarAngle;
        else
            result.notation = Notation::Null;
    } else
        result.notation = Notation::Null;


    result.precision = json.contains("precision") ? json["precision"].toInt() : PrecisionNull;
    result.paddedBits = json.contains("padded_bits") ? json["padded_bits"].toInt() : 0;
    result.forcedExponent = json.contains("forced_exponent")
        ? json["forced_exponent"].toInt()
        : ForcedExponentNull;
    return result;
}

bool Quantity::Format::isNull() const
{
    return (mode == Mode::Null
        && base == Base::Null
        && precision == PrecisionNull
        && notation == Notation::Null
        && paddedBits == 0
        && forcedExponent == ForcedExponentNull);
}

// DMath
// =====

bool DMath::complexMode = true;

#define COMPLEX_WRAP_1(fct, arg) \
    (DMath::complexMode ? CMath::fct(arg) : CNumber(HMath::fct(arg.real)))

#define COMPLEX_WRAP_2(fct, arg1, arg2) \
    (DMath::complexMode ? CMath::fct(arg1, arg2) : CNumber(HMath::fct(arg1.real, arg2.real)))

#define COMPLEX_WRAP_3(fct, arg1, arg2, arg3) \
    (DMath::complexMode ? CMath::fct(arg1, arg2, arg3) : CNumber(HMath::fct(arg1.real, arg2.real, arg3.real)))

#define COMPLEX_WRAP_4(fct, arg1, arg2, arg3, arg4) \
    (DMath::complexMode ? CMath::fct(arg1, arg2, arg3, arg4) \
    : CNumber(HMath::fct(arg1.real, arg2.real, arg3.real, arg4.real)))

//  Wrappers for functions that are only defined for dimensionless arguments

// Mo argument.
#define WRAPPER_DMATH_0(fct) \
    Quantity DMath::fct() \
    { \
        return Quantity(CMath::fct()); \
    } \

// One argument.
#define WRAPPER_DMATH_1(fct) \
    Quantity DMath::fct(const Quantity& arg1) \
    { \
        ENSURE_DIMENSIONLESS(arg1); \
        return Quantity(COMPLEX_WRAP_1(fct, arg1.m_numericValue)); \
    }

// Two arguments.
#define WRAPPER_DMATH_2(fct) \
    Quantity DMath::fct(const Quantity& arg1, const Quantity& arg2) \
    { \
        ENSURE_DIMENSIONLESS(arg1); \
        ENSURE_DIMENSIONLESS(arg2); \
        return Quantity(COMPLEX_WRAP_2(fct, arg1.m_numericValue, arg2.m_numericValue)); \
    }

// Three arguments.
#define WRAPPER_DMATH_3(fct) \
    Quantity DMath::fct(const Quantity& arg1, const Quantity& arg2, const Quantity& arg3) \
    { \
        ENSURE_DIMENSIONLESS(arg1); \
        ENSURE_DIMENSIONLESS(arg2); \
        ENSURE_DIMENSIONLESS(arg3); \
        return Quantity(COMPLEX_WRAP_3(fct, arg1.m_numericValue, arg2.m_numericValue, arg3.m_numericValue)); \
    }

// Four arguments.
#define WRAPPER_DMATH_4(fct) \
    Quantity DMath::fct(const Quantity& arg1, const Quantity& arg2, const Quantity& arg3, const Quantity& arg4) \
    { \
        ENSURE_DIMENSIONLESS(arg1); \
        ENSURE_DIMENSIONLESS(arg2); \
        ENSURE_DIMENSIONLESS(arg3); \
        ENSURE_DIMENSIONLESS(arg4); \
        return Quantity(COMPLEX_WRAP_4(fct, arg1.m_numericValue, arg2.m_numericValue, arg3.m_numericValue, \
                                       arg4.m_numericValue)); \
    }

WRAPPER_DMATH_0(e)
WRAPPER_DMATH_0(pi)
WRAPPER_DMATH_0(phi)
WRAPPER_DMATH_0(i)

Quantity DMath::nan(Error error)
{
    return Quantity(CMath::nan(error));
}

WRAPPER_DMATH_1(rad2deg)
WRAPPER_DMATH_1(deg2rad)
WRAPPER_DMATH_1(rad2gon)
WRAPPER_DMATH_1(gon2rad)
WRAPPER_DMATH_1(integer)
WRAPPER_DMATH_1(frac)
WRAPPER_DMATH_1(floor)
WRAPPER_DMATH_1(ceil)
WRAPPER_DMATH_1(exp)
WRAPPER_DMATH_1(ln)
WRAPPER_DMATH_1(lg)
WRAPPER_DMATH_1(lb)
WRAPPER_DMATH_2(log)
WRAPPER_DMATH_1(sinh)
WRAPPER_DMATH_1(cosh)
WRAPPER_DMATH_1(tanh)
WRAPPER_DMATH_1(arsinh)
WRAPPER_DMATH_1(arcosh)
WRAPPER_DMATH_1(artanh)
WRAPPER_DMATH_1(sin)
WRAPPER_DMATH_1(cos)
WRAPPER_DMATH_1(tan)
WRAPPER_DMATH_1(cot)
WRAPPER_DMATH_1(sec)
WRAPPER_DMATH_1(csc)
WRAPPER_DMATH_1(arcsin)
WRAPPER_DMATH_1(arccos)
WRAPPER_DMATH_1(arctan)
WRAPPER_DMATH_2(arctan2)

WRAPPER_DMATH_2(factorial)
WRAPPER_DMATH_1(gamma)
WRAPPER_DMATH_1(lnGamma)
WRAPPER_DMATH_1(erf)
WRAPPER_DMATH_1(erfc)
WRAPPER_DMATH_1(erfi)

namespace {

// A value without a closed form is a numeric estimate, even when it rounds
// to a short number: zeta(1e9) shows as 1, but is above 1.
Quantity exactOrNumeric(const std::optional<Zeta::ExactValue>& exact, const CNumber& numeric)
{
    if (!exact) {
        Quantity result(numeric);
        if (!result.isNan())
            result.markApproximate();
        return result;
    }
    Quantity result(exact->value);
    if (!exact->expression.isEmpty())
        result.setExactExpression(exact->expression);
    return result;
}

}

Quantity DMath::zeta(const Quantity& s)
{
    ENSURE_DIMENSIONLESS(s);
    const CNumber& value = s.m_numericValue;
    const auto exact = value.isReal() && !value.isNan() ? Zeta::exactZeta(value.real) : std::nullopt;
    return exactOrNumeric(exact, exact ? CNumber() : COMPLEX_WRAP_1(zeta, value));
}

Quantity DMath::eta(const Quantity& s)
{
    ENSURE_DIMENSIONLESS(s);
    const CNumber& value = s.m_numericValue;
    const auto exact = value.isReal() && !value.isNan() ? Zeta::exactEta(value.real) : std::nullopt;
    return exactOrNumeric(exact, exact ? CNumber() : COMPLEX_WRAP_1(eta, value));
}

WRAPPER_DMATH_2(gcd)
WRAPPER_DMATH_2(lcm)
WRAPPER_DMATH_2(idiv)

Quantity DMath::round(const Quantity& n, int prec)
{
    ENSURE_DIMENSIONLESS(n);
    return DMath::complexMode ?
        CMath::round(n.numericValue(), prec) :
        CNumber(HMath::round(n.numericValue().real, prec));
}

Quantity DMath::trunc(const Quantity& n, int prec)
{
    ENSURE_DIMENSIONLESS(n);
    return DMath::complexMode ?
        CMath::trunc(n.numericValue(), prec)
        : CNumber(HMath::trunc(n.numericValue().real, prec));
}

WRAPPER_DMATH_2(nCr)
WRAPPER_DMATH_2(nPr)
WRAPPER_DMATH_3(binomialPmf)
WRAPPER_DMATH_3(binomialCdf)
WRAPPER_DMATH_2(binomialMean)
WRAPPER_DMATH_2(binomialVariance)
WRAPPER_DMATH_4(hypergeometricPmf)
WRAPPER_DMATH_4(hypergeometricCdf)
WRAPPER_DMATH_3(hypergeometricMean)
WRAPPER_DMATH_3(hypergeometricVariance)
WRAPPER_DMATH_2(poissonPmf)
WRAPPER_DMATH_2(poissonCdf)
WRAPPER_DMATH_1(poissonMean)
WRAPPER_DMATH_1(poissonVariance)

WRAPPER_DMATH_2(mask)
WRAPPER_DMATH_2(sgnext)
WRAPPER_DMATH_2(ashr)


WRAPPER_DMATH_3(decodeIeee754)
WRAPPER_DMATH_4(decodeIeee754)


Quantity DMath::multiplyByUnit(const Quantity& value, const Quantity& unit)
{
    if (!value.isInfinite())
        return value * unit;

    // Get the units and sign of the product using a finite value.
    Quantity finite(value);
    finite.m_symbolicExpression.clear();
    finite.m_numericValue = CNumber(1);
    Quantity result = finite * unit;
    if (result.isNan())
        return result;
    if (result.isCollection() || result.isZero() || !result.isReal())
        return nan(OutOfDomain);

    result.m_symbolicExpression = result.isNegative() ? (-value).m_symbolicExpression : value.m_symbolicExpression;
    result.m_numericValue = CMath::nan();
    return result;
}

static bool displaysExactRational(const QString& displayed, const QString& expression)
{
    const auto match = RegExpPatterns::integerOrFraction().match(expression);
    if (!match.hasMatch())
        return false;
    const HNumber number(displayed.toLatin1().constData());
    if (number.isNan())
        return false;
    const HNumber numerator(match.captured(1).toLatin1().constData());
    const HNumber denominator = match.capturedStart(2) < 0 ? HNumber(1)
        : HNumber(match.captured(2).toLatin1().constData());
    bool exact = false;
    const HNumber fraction = HMath::multiplyDivide(numerator, HNumber(1), denominator, &exact);
    return exact && number == fraction;
}

// Display order: an explicit target, a unit saved by an older version and a
// kept name such as N·m (or an approved simplification such as A for V/Ω)
// win in every mode. Then As typed and Both show the typed unit when it is
// valid for the dimension. Otherwise the unit for calculations is shown.
// Automatic SI prefixes and the notation come after this.
bool DMath::showTypedUnit(Quantity* q, const Quantity::Format& format)
{
    if (q->m_typedUnitState != TypedUnitState::Present)
        return false;
    if (runtimeResultUnits() == UnitDisplay::ResultUnitsSi) {
        q->setTypedUnitState(TypedUnitState::Absent);
        return false;
    }
    const UnitFactorList factors = TypedUnits::normalized(q->m_typedUnit->factors());
    q->setTypedUnitState(TypedUnitState::Absent);
    // A unit typed only as unprefixed SI units shows as in SI mode, which
    // also picks named units, readable prefixes and litres for it.
    const bool siForm = std::all_of(factors.cbegin(), factors.cend(), TypedUnits::isSiForm);
    if (siForm
        || format.mode == Quantity::Format::Mode::Sexagesimal
        || q->isUnitExplicit()
        || q->unitOrigin() == UnitOrigin::Semantic
        || factors.isEmpty()
        || !hasNonZeroDimension(q->m_dimension)
        || !sameCleanDimension(TypedUnits::dimension(factors), q->m_dimension)
        || (q->hasUnit() && Units::isAffineUnitName(q->unitName())))
    {
        return false;
    }
    const CNumber scale = TypedUnits::scale(factors);
    if (scale.isNan() || scale.isZero())
        return false;
    const QString name = TypedUnits::displayName(
        factors, runtimeUnitNegativeExponentStyle() == UnitDisplay::NegativeExponentSuperscript);
    // The same unit stays as it is, so an exact form of the value is kept.
    if (q->hasUnit() && q->unit() == scale && q->unitName() == name)
        return true;
    q->setDisplayUnit(scale, name);
    q->setUnitOrigin(UnitOrigin::Typed);
    return true;
}

bool DMath::needsSiLine(const Quantity& q)
{
    if (runtimeResultUnits() != UnitDisplay::ResultUnitsBoth || q.isCollection()
        || q.m_typedUnitState != TypedUnitState::Present)
    {
        return false;
    }
    const UnitFactorList typedFactors = TypedUnits::normalized(q.m_typedUnit->factors());
    Quantity shown(q);
    if (!showTypedUnit(&shown, q.format()))
        return false;
    // The SI unit: the unit for calculations, or the name that an unnamed
    // result gets. A name that cannot be read gets its own line to be safe;
    // equal lines are still shown once.
    UnitFactorList siFactors;
    const bool readable = q.hasUnit() ? cachedFactorsForUnitName(q.unitName(), &siFactors)
                                      : shownSiFactors(q, q.m_dimension, &siFactors);
    if (!readable)
        return true;
    return !TypedUnits::sameIgnoringPrefixes(typedFactors, siFactors);
}

QString DMath::format(Quantity q, Quantity::Format format, bool* approximate)
{
    if (approximate)
        *approximate = q.isApproximate();
    if (q.isSymbolic())
        return q.symbolicExpression();

    if (q.isCollection()) {
        const QString listStart(MathDsl::ListStart);
        const QString listEnd(MathDsl::ListEnd);
        QStringList rowTexts;
        for (const QVector<Quantity>& row : q.matrix()) {
            QStringList elementTexts;
            for (const Quantity& element : row) {
                bool elementApproximate = false;
                elementTexts << DMath::format(element, format, approximate ? &elementApproximate : nullptr);
                if (approximate)
                    *approximate |= elementApproximate;
            }
            rowTexts << (listStart + elementTexts.join(QStringLiteral("; ")) + listEnd);
        }
        if (q.isList())
            return rowTexts.value(0);
        return listStart + rowTexts.join(QStringLiteral("; ")) + listEnd;
    }

    format = q.format() + format;  // Left hand side operator takes priority.

    // Handle units. q is a copy, so a prefix chosen here is for display only
    // and never reaches later calculations. Prefixes are picked only for
    // plain decimal output (not sexagesimal), and only when the setting
    // allows it.
    const bool decimalOutput = format.base == Quantity::Format::Base::Null
        || format.base == Quantity::Format::Base::Decimal;
    const bool scalePrefixes = decimalOutput
        && format.mode != Quantity::Format::Mode::Sexagesimal
        && runtimeAutoScaleUnitPrefixes();
    showTypedUnit(&q, format);
    if (!q.hasUnit() && !q.isDimensionless()) {
        q.cleanDimension();
        Units::findUnit(q, scalePrefixes);
    }
    if (scalePrefixes && q.hasUnit() && !q.isUnitExplicit()) {
        CNumber readableUnit;
        QString readableUnitName;
        if (tryBestSiPrefixForScaledDisplayUnit(q, q, &readableUnit, &readableUnitName, &format))
            q.setDisplayUnit(readableUnit, readableUnitName);
    }
    const QString normalizedUnitName = normalizeDisplayUnitNameForOutput(q.unitName());
    const bool hasUnitSuffix = !normalizedUnitName.isEmpty();
    const bool compactDegreeSuffix = normalizedUnitName == QString(UnicodeChars::DegreeSign);
    const QString unit_name = hasUnitSuffix
        ? (compactDegreeSuffix ? normalizedUnitName : (QStringLiteral(" ") + normalizedUnitName))
        : QString();
    CNumber unit = q.unit();
    CNumber number = q.m_numericValue;

    number /= unit;
    if (number.isNearReal()) {
        HNumber affineValue;
        if (Units::tryConvertAffineFromBase(q.unitName(), number.real, &affineValue))
            number.real = affineValue;
    }

    bool rounded = false;
    QString result = CMath::format(number, format, approximate ? &rounded : nullptr);
    if (approximate) {
        if (!q.exactExpression().isEmpty())
            rounded = !displaysExactRational(result, q.exactExpression());
        *approximate |= rounded;
    }

    if (!number.real.isZero() && !number.imag.isZero() && hasUnitSuffix)
        result = "(" + result + ")";

    if (hasUnitSuffix)
        result.append(unit_name);

    return result;
}

Quantity DMath::real(const Quantity& x)
{
    Quantity result(x);
    result.setNumericValue(result.m_numericValue.real);
    return result;
}

Quantity DMath::imag(const Quantity& x)
{
    Quantity result(x);
    result.setNumericValue(result.m_numericValue.imag);
    return result;
}

Quantity DMath::conj(const Quantity& n)
{
    Quantity result = Quantity(n);
    // If in Real mode, just strip the imaginary part.
    result.setNumericValue(complexMode ?
        CMath::conj(result.m_numericValue)
        : CMath::real(result.m_numericValue));

    return result;
}

Quantity DMath::abs(const Quantity& n)
{
    Quantity result(n);
    result.setNumericValue(COMPLEX_WRAP_1(abs, n.m_numericValue));
    return result;
}

Quantity DMath::phase(const Quantity& n)
{
    return CMath::phase(n.numericValue());
}

Quantity DMath::sqrt(const Quantity& n)
{
    Quantity result(COMPLEX_WRAP_1(sqrt, n.m_numericValue));
    auto i = n.m_dimension.constBegin();
    while (i != n.m_dimension.constEnd()) {
        auto& exp = i.value();
        auto& name = i.key();
        result.modifyDimension(name, exp * Rational(1,2));
        ++i;
    }
    if (!raiseUnitFactors(n, Rational(1, 2), &result))
        keepUnitThroughPower(n, Rational(1, 2), &result);
    setPowerTypedUnit(n, Rational(1, 2), &result);
    return result;
}

Quantity DMath::hypot(const QVector<Quantity>& args)
{
    if (args.size() < 2)
        return nan(InvalidParamCount);

    const Quantity& first = args.first();
    bool commonUnit = first.hasUnit();
    // The common unit stays as written only when every argument asked for it.
    bool allExplicit = true;
    // The typed unit is kept only when every argument has the same one,
    // with the same prefixes.
    bool sameTypedUnit = true;
    bool hasInfinity = false;
    qsizetype nonzeroCount = 0;
    const HNumber* nonzeroValue = nullptr;
    int minExponent = std::numeric_limits<int>::max();
    int maxExponent = std::numeric_limits<int>::min();
    for (const Quantity& arg : args) {
        if (arg.isCollection())
            return nan(OutOfDomain);
        if (arg.isNan())
            return arg.error() == Success ? nan(NoOperand) : arg;
        const bool infinite = arg.isInfinite();
        if (!infinite && !arg.isReal())
            return nan(OutOfDomain);
        if (!arg.sameDimension(first))
            return nan(DimensionMismatch);

        commonUnit = commonUnit && sameUnitIdentity(arg, first);
        allExplicit = allExplicit && arg.isUnitExplicit();
        sameTypedUnit = sameTypedUnit && arg.typedUnitState() == first.typedUnitState()
            && (!first.typedUnit()
                || TypedUnits::sameNormalized(arg.typedUnit()->factors(), first.typedUnit()->factors()));
        hasInfinity = hasInfinity || infinite;
        const HNumber& value = arg.m_numericValue.real;
        if (!infinite && !value.isZero()) {
            nonzeroValue = &value;
            ++nonzeroCount;
            const int exponent = value.decimalExponent();
            minExponent = qMin(minExponent, exponent);
            maxExponent = qMax(maxExponent, exponent);
        }
    }

    const auto withUnits = [&](Quantity result) {
        if (!result.isNan()) {
            result.copyDimension(first);
            if (commonUnit && first.m_unit->isPositive() && !Units::isAffineUnitName(first.m_unitName)) {
                result.setDisplayUnit(*first.m_unit, first.m_unitName);
                if (allExplicit)
                    result.markUnitExplicit();
            }
            if (sameTypedUnit)
                result.copyTypedUnit(first);
            else
                result.setTypedUnitState(TypedUnitState::Unsupported);
        }
        return result;
    };

    if (hasInfinity)
        return withUnits(Quantity::infinity());
    if (nonzeroCount == 0)
        return withUnits(Quantity(0));
    if (nonzeroCount == 1)
        return withUnits(nonzeroValue->isNegative() ? -(*nonzeroValue) : *nonzeroValue);

    // Leave room for an extra digit from squaring and for the sum to grow.
    constexpr int sumGrowth = std::numeric_limits<qsizetype>::digits10 + 2;
    const int limit = HMath::maxDecimalExponent();
    const bool needsScaling = 2 * qint64(minExponent) < -limit - 1
        || 2 * qint64(maxExponent) + sumGrowth >= limit;
    // A power of ten keeps the input digits and puts the largest magnitude in [1, 10).
    const int scale = needsScaling ? maxExponent : 0;

    HNumber sum(0);
    {
        // Keep small terms through the sum before rounding the root.
        const HMath::ScopedExtraPrecision precision(16);
        for (const Quantity& arg : args) {
            const HNumber& value = arg.m_numericValue.real;
            if (value.isZero())
                continue;
            // A square below the scaled range is too small to affect the sum.
            if (needsScaling && 2 * (qint64(value.decimalExponent()) - scale) < -limit - 1)
                continue;
            if (scale == 0) {
                sum += value * value;
            } else {
                const HNumber scaled = HMath::scaleByPowerOfTen(value, -scale);
                sum += scaled * scaled;
            }
            if (sum.isNan())
                break;
        }
    }
    return withUnits(HMath::scaleByPowerOfTen(HMath::sqrt(sum), scale));
}

Quantity DMath::rule3(const Quantity& a, const Quantity& b, const Quantity& c)
{
    for (const Quantity* arg : {&a, &b, &c}) {
        if (arg->isCollection())
            return nan(OutOfDomain);
        if (arg->isNan())
            return arg->error() == Success ? nan(NoOperand) : *arg;
        if (!arg->isReal() && !arg->isInfinite())
            return nan(OutOfDomain);
    }
    if (a.isZero())
        return nan(ZeroDivide);
    if (!a.sameDimension(c))
        return nan(DimensionMismatch);

    // Use the shown value when scaling a temperature in Celsius or Fahrenheit.
    AffineTemperatureScale temperatureScale = AffineTemperatureScale::None;
    std::optional<HNumber> shownTemperature;
    if (!b.isInfinite() && Units::isAffineUnitName(b.m_unitName)) {
        shownTemperature.emplace();
        if (!tryAffineValueFromBase(b, &*shownTemperature, &temperatureScale))
            shownTemperature.reset();
    }
    const HNumber& bValue = shownTemperature ? *shownTemperature : b.m_numericValue.real;

    const auto withUnits = [&](Quantity result, bool exact = true) {
        if (result.isNan())
            return result;
        result.copyDimension(b);
        if (b.hasUnit()) {
            result.setDisplayUnit(*b.m_unit, b.m_unitName);
            if (b.unitOrigin() == UnitOrigin::Typed)
                result.setUnitOrigin(UnitOrigin::Typed);
        }
        result.copyTypedUnit(b);
        if (!exact || a.isApproximate() || b.isApproximate() || c.isApproximate())
            result.markApproximate();
        return result;
    };
    const auto scaledResult = [&](const HNumber& value, bool exact = true) {
        if (shownTemperature && !value.isNan()) {
            HNumber baseValue;
            tryAffineBaseFromValue(value, temperatureScale, &baseValue);
            return withUnits(baseValue, exact);
        }
        return withUnits(value, exact);
    };

    if (b.isInfinite() || c.isInfinite()) {
        if (a.isInfinite() || bValue.isZero() || c.isZero())
            return nan(OutOfDomain);
        const auto signIsNegative = [](const Quantity& value) {
            return value.m_symbolicExpression.startsWith(MathDsl::SubOpAl1);
        };
        const bool negativeB = b.isInfinite() ? signIsNegative(b) : bValue.isNegative();
        const bool negativeC = c.isInfinite() ? signIsNegative(c) : c.isNegative();
        const bool negativeNumerator = negativeB != negativeC;
        return withUnits(negativeNumerator != a.isNegative() ? -Quantity::infinity() : Quantity::infinity());
    }
    if (a.isInfinite() || bValue.isZero() || c.isZero())
        return scaledResult(0);

    bool exact;
    const HNumber result = HMath::multiplyDivide(bValue, c.m_numericValue.real,
                                                 a.m_numericValue.real, &exact);
    return scaledResult(result, exact);
}

Quantity DMath::cbrt(const Quantity& n)
{
    Quantity result(COMPLEX_WRAP_1(cbrt, n.m_numericValue));
    auto i = n.m_dimension.constBegin();
    while (i != n.m_dimension.constEnd()) {
        auto& exp = i.value();
        auto& name = i.key();
        result.modifyDimension(name, exp * Rational(1,3));
        ++i;
    }
    if (!raiseUnitFactors(n, Rational(1, 3), &result))
        keepUnitThroughPower(n, Rational(1, 3), &result);
    setPowerTypedUnit(n, Rational(1, 3), &result);
    return result;
}

Quantity DMath::root(const Quantity& n, const Quantity& x)
{
    ENSURE_DIMENSIONLESS(n);
    if (x.isCollection() || n.isCollection() || !n.isInteger() || !n.isPositive())
        return nan(OutOfDomain);

    const HNumber index = n.numericValue().real;
    if (!x.isDimensionless() && index > HNumber(std::numeric_limits<int>::max()))
        return nan(OutOfDomain);
    if (index == HNumber(1))
        return x;
    if (index == HNumber(2))
        return sqrt(x);
    if (index == HNumber(3) && x.isReal())
        return cbrt(x);

    const HNumber exponent = HNumber(1) / index;
    const CNumber value = x.numericValue();
    CNumber numericRoot;
    if (value.isReal()
        && (!value.isNegative() || (index % HNumber(2)) == HNumber(1))) {
        // Use the magnitude so odd roots stay real even in complex mode.
        const HNumber magnitude = HMath::raise(HMath::abs(value.real), exponent);
        numericRoot = value.isNegative() ? -magnitude : magnitude;
    } else {
        if (!complexMode)
            return nan(OutOfDomain);
        numericRoot = CMath::raise(value, CNumber(exponent));
    }

    Quantity result(numericRoot);
    if (!x.isDimensionless()) {
        const Rational dimensionExponent(1, index.toInt());
        for (auto i = x.m_dimension.constBegin(); i != x.m_dimension.constEnd(); ++i)
            result.modifyDimension(i.key(), i.value() * dimensionExponent);
        if (!raiseUnitFactors(x, dimensionExponent, &result))
            keepUnitThroughPower(x, dimensionExponent, &result);
        setPowerTypedUnit(x, dimensionExponent, &result);
    }
    return result;
}

Quantity DMath::raise(const Quantity& n1, int n)
{
    Quantity result;
    result.m_numericValue = complexMode ?
        CMath::raise(n1.m_numericValue, n)
        : CNumber(HMath::raise(n1.m_numericValue.real, n));
    auto i = n1.m_dimension.constBegin();
    while (i != n1.m_dimension.constEnd()) {
        auto& exp = i.value();
        auto& name = i.key();
        result.modifyDimension(name, exp * n);
        ++i;
    }
    if (n1.hasUnit() && n != 0 && !raiseUnitFactors(n1, Rational(n, 1), &result))
        raiseOtherUnit(n1, n, &result);
    setPowerTypedUnit(n1, Rational(n, 1), &result);
    return result;
}

Quantity DMath::raise(const Quantity& n1, const Quantity& n2)
{
    if (!n2.isDimensionless() || (!n1.isDimensionless() && !n2.isReal() && complexMode))
        return DMath::nan(InvalidDimension);

    // First get the new numeric value.
    Quantity result(COMPLEX_WRAP_2(raise, n1.m_numericValue, n2.m_numericValue));

    if (n1.isDimensionless()) {
        if (!n1.hasUnit())
            return result;
        const Rational exponent(n2.m_numericValue.real);
        if (abs(exponent.toHNumber() - n2.m_numericValue.real) < RATIONAL_TOL
            && exponent.denominator() == 1
            && exponent.numerator() != 0)
        {
            if (!raiseUnitFactors(n1, exponent, &result))
                raiseOtherUnit(n1, exponent.numerator(), &result);
        }
        return result;
    }

    // We can now assume that n1 has a dimension, but n2 is real.
    // Compute the new dimension: try to convert n2 to a Rational. If n2 is not
    // rational, return NaN.

    // For negative bases only allow odd denominators.
    Rational exponent(n2.m_numericValue.real);
    if (abs(exponent.toHNumber() - n2.m_numericValue.real) >= RATIONAL_TOL
       || (n1.isNegative() && exponent.denominator() % 2 == 0))
        return DMath::nan(OutOfDomain);

    // Compute new dimension.
    auto i = n1.m_dimension.constBegin();
    while (i != n1.m_dimension.constEnd()) {
        result.modifyDimension(i.key(), i.value()*exponent);
        ++i;
    }
    if (!raiseUnitFactors(n1, exponent, &result))
        keepUnitThroughPower(n1, exponent, &result);
    setPowerTypedUnit(n1, exponent, &result);
    return result;
}

Quantity DMath::sgn(const Quantity& x)
{
    return Quantity(CMath::sgn(x.m_numericValue));
}

Quantity DMath::encodeIeee754(const Quantity& val, const Quantity& exp_bits, const Quantity& significand_bits)
{
    ENSURE_DIMENSIONLESS(val);
    ENSURE_DIMENSIONLESS(exp_bits);
    ENSURE_DIMENSIONLESS(significand_bits);

    Quantity result(CMath::encodeIeee754(val.numericValue(), exp_bits.numericValue(), significand_bits.numericValue()));
    result.m_format = result.m_format + Quantity::Format::Fixed() + Quantity::Format::Hexadecimal();
    return result;
}

Quantity DMath::encodeIeee754(const Quantity& val, const Quantity& exp_bits, const Quantity& significand_bits,
                              const Quantity& exp_bias)
{
    ENSURE_DIMENSIONLESS(val);
    ENSURE_DIMENSIONLESS(exp_bits);
    ENSURE_DIMENSIONLESS(significand_bits);
    ENSURE_DIMENSIONLESS(exp_bias);

    Quantity result(CMath::encodeIeee754(val.numericValue(), exp_bits.numericValue(), significand_bits.numericValue(),
                                         exp_bias.numericValue()));
    result.m_format = result.m_format + Quantity::Format::Fixed() + Quantity::Format::Hexadecimal();
    return result;
}
