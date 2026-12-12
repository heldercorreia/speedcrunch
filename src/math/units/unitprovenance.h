// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_UNITPROVENANCE_H
#define CORE_UNITPROVENANCE_H

#include <QMap>
#include <QSharedData>
#include <QVarLengthArray>
#include <QtGlobal>

class CNumber;
class QJsonArray;
class QString;
class Rational;
enum class PrefixId;
enum class UnitId;
enum class UnitQuantity;

// One factor of the unit that a value was typed in: a built-in unit, its
// prefix and a whole exponent, as in km² or h⁻¹. Square and cubic units are
// stored as powers of their length unit, and the kilogram as the gram with
// kilo, so that the same unit always has the same factor.
struct UnitFactor {
    UnitId unit;
    PrefixId prefix; // PrefixId::Unknown for a unit without a prefix.
    int exponent;
};

bool operator==(const UnitFactor& a, const UnitFactor& b);
inline bool operator!=(const UnitFactor& a, const UnitFactor& b) { return !(a == b); }

using UnitFactorList = QVarLengthArray<UnitFactor, 8>;

// The unit that a value was typed in, kept for display only. It never
// changes a value, a dimension or the unit used for calculations. It is
// never changed after it is made, so copies of a quantity share it.
class UnitProvenance : public QSharedData {
public:
    // Limits of what is stored, not of what can be calculated. A typed unit
    // past them is discarded, never shortened.
    static constexpr int MaxFactors = 4;
    static constexpr int MaxExponent = 9;

    // Null when the list is empty or past the limits.
    static UnitProvenance* create(const UnitFactorList& factors);

    int size() const { return m_size; }
    UnitFactor at(int index) const;
    UnitFactorList factors() const;

private:
    UnitProvenance() = default;

    struct PackedFactor {
        quint16 unit;
        quint8 prefix;
        qint8 exponent;
    };
    PackedFactor m_factors[MaxFactors] = {};
    quint8 m_size = 0;
};

namespace TypedUnits {

enum class LiteralKind {
    Factor, // A unit that can be part of a typed unit.
    Neutral, // A dimensionless unit such as %, which only scales the value.
    Unsupported // Angles, affine temperatures and units without a scale.
};

// The typed unit of a built-in unit identifier, such as km or kph.
LiteralKind literalFactor(const QString& identifier, UnitFactor* factor);

// Multiplies or divides two typed units. Factors of the same unit and prefix
// add their exponents; other cancellations wait for normalized(), so the
// result does not depend on the order of the factors.
UnitFactorList product(const UnitFactorList& left, const UnitFactorList& right, bool divide);

// Raises a typed unit to a power. False when an exponent would not be whole.
bool power(const UnitFactorList& factors, const Rational& exponent, UnitFactorList* result);

// Cancels factors of the same kind on opposite sides. The order is fixed:
// the same unit with another prefix first (the closest prefix wins), then
// units of the same family, such as hours and minutes. A registered unit
// such as kph is split into km and h only when that lets a factor cancel.
UnitFactorList normalized(const UnitFactorList& factors);

bool withinLimits(const UnitFactorList& factors);

// True when both have the same normalized factors in any order.
bool sameNormalized(const UnitFactorList& a, const UnitFactorList& b);

// True when two units differ only in their prefixes, as km and m, or km·m
// and m². Registered units such as mph are split first, so mph and mi/h are
// the same, but N·m and J, or km/h and m/s, are not.
bool sameIgnoringPrefixes(const UnitFactorList& a, const UnitFactorList& b);

// True when every factor is an SI unit, with any prefix.
bool allCoherentSi(const UnitFactorList& factors);

// True for an SI unit in its SI form: without a prefix, or kg for mass.
bool isSiForm(const UnitFactor& factor);

// The dimension of the typed unit. Empty for a dimensionless one.
QMap<UnitQuantity, Rational> dimension(const UnitFactorList& factors);

// The factors of a unit name used for calculations, such as newton metre or
// joule / metre². False when a part is not a built-in unit.
bool factorsForUnitName(const QString& unitName, UnitFactorList* factors);

// Plain text such as km·h⁻¹, in the stored order, with prefix and unit
// symbols (or names for units without a symbol).
QString text(const UnitFactorList& factors);

// The name a result shows for a normalized typed unit: units with positive
// exponents first, then the others, either as km·h⁻¹ (superscript style) or
// as km/h (fraction style).
QString displayName(const UnitFactorList& factors, bool superscriptStyle);

// The exact scale of a typed unit in SI units: the product of the registry
// scales of its units and prefixes, never taken from a value.
CNumber scale(const UnitFactorList& factors);

// Session form: [{"unit": "metre", "prefix": "kilo", "exp": 1}, ...], with
// the stable registry names of units and prefixes.
QJsonArray toJson(const UnitFactorList& factors);
// False when the JSON is not a valid typed unit.
bool fromJson(const QJsonArray& json, UnitFactorList* factors);

} // namespace TypedUnits

#endif // CORE_UNITPROVENANCE_H
