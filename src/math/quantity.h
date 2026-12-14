// SPDX-FileCopyrightText: 2016-2018, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef QUANTITY_H
#define QUANTITY_H

#include "cmath.h"
#include "hmath.h"
#include "base/errors.h"

#include <QMap>
#include <QSharedData>
#include <QVector>

#include <memory>

class CNumber;
class FactoredForm;
class HNumber;
class QJsonObject;
class QString;
class Rational;
enum class UnitQuantity;
class UnitProvenance;
struct UnitFactor;

// Where the unit used for calculations came from. It only chooses how a
// result is shown and never changes a calculation.
enum class UnitOrigin : quint8 {
    None, // No unit name.
    Unknown, // Saved without an origin, and not to be shown as stored.
    Derived, // Composed by arithmetic or picked for a dimension.
    Typed, // A typed unit, and whole powers of it.
    Semantic, // A kept name such as N·m, or an approved simplification.
    Explicit, // A conversion target, as in -> km/h.
    Legacy // Saved by an older version without a mark: shown as stored.
};

// The state of the unit a value was typed in (its provenance).
enum class TypedUnitState : quint8 {
    Absent, // Nothing typed: a plain number, or no typed units known.
    Present, // The typed unit is stored.
    Discarded, // Past the storage limits; never rebuilt by later steps.
    Unsupported // Angles, affine temperatures, user units and the like.
};

class DMath;
class Quantity;

Quantity operator*(const HNumber&, const Quantity&);
Quantity operator*(const CNumber&, const Quantity&);
Quantity operator/(const HNumber&, const Quantity&);
Quantity operator/(const CNumber&, const Quantity&);

class Quantity {
    friend class DMath;
    friend Quantity operator-(const Quantity&);
    friend Quantity operator-(const Quantity&, const Quantity&);
    friend bool operator>(const Quantity&, const Quantity&);
    friend bool operator<(const Quantity&, const Quantity&);
    friend bool operator>=(const Quantity&, const Quantity&);
    friend bool operator<=(const Quantity&, const Quantity&);
    friend bool operator==(const Quantity&, const Quantity&);
    friend bool operator!=(const Quantity&, const Quantity&);

public:
    Quantity();
    Quantity(const Quantity&);
    Quantity(Quantity&&) noexcept;
    Quantity(int);
    Quantity(const QJsonObject&);
    Quantity(const HNumber&);
    Quantity(const CNumber&);
    ~Quantity();

    static Quantity symbolic(const QString& expression);
    static Quantity infinity();
    bool isSymbolic() const { return !m_symbolicExpression.isEmpty(); }
    QString symbolicExpression() const;
    bool isInfinite() const;
    const QString& exactExpression() const { return m_exactExpression; }
    void setExactExpression(const QString& expression);
    bool isApproximate() const { return m_approximate; }
    void markApproximate();
    // The factored form that factor() gives. Display code shows it in place
    // of the value. Changing the value or its format drops it.
    const FactoredForm* factoredForm() const { return m_factoredForm.get(); }
    void setFactoredForm(std::shared_ptr<const FactoredForm> form) { m_factoredForm = std::move(form); }
    bool isNan() const;
    bool isZero() const;
    bool isReal() const;
    bool isPositive() const;
    bool isNegative() const;
    bool isInteger() const;
    bool isCollection() const;
    bool isList() const;
    bool isMatrix() const;
    int rows() const;
    int columns() const;
    int elementCount() const;
    QVector<Quantity> elements() const;
    QVector<QVector<Quantity>> matrix() const;
    static Quantity list(const QVector<Quantity>& elements);
    static Quantity matrix(const QVector<QVector<Quantity>>& rows);

    bool hasUnit() const;
    CNumber unit() const;
    QString unitName() const;
    CNumber numericValue() const;
    // A real, unitless scalar can be used without copying its numeric value.
    const HNumber* unitlessReal() const;
    Quantity& setDisplayUnit(const CNumber unit, const QString& name);
    // True when the unit came from an explicit conversion target (->), or
    // was saved by an older version without a mark. The formatter shows
    // such a unit as written and never picks another SI prefix for it.
    // Setting or stripping the unit clears the mark.
    bool isUnitExplicit() const;
    void markUnitExplicit() { setUnitOrigin(UnitOrigin::Explicit); }
    // False turns an explicit or legacy mark into Unknown.
    void setUnitExplicit(bool explicitUnit);
    UnitOrigin unitOrigin() const { return hasUnit() ? m_unitOrigin : UnitOrigin::None; }
    // Ignored for a quantity without a unit.
    void setUnitOrigin(UnitOrigin origin);

    // The unit the value was typed in, for display only. Changing the unit
    // used for calculations never changes it; arithmetic carries it along.
    TypedUnitState typedUnitState() const { return m_typedUnitState; }
    // Null unless the state is Present.
    const UnitProvenance* typedUnit() const;
    // Present, Absent for an empty list, or Discarded past the limits.
    void setTypedUnit(const QVarLengthArray<UnitFactor, 8>& factors);
    // For Absent, Discarded and Unsupported; drops stored factors.
    void setTypedUnitState(TypedUnitState state);
    void copyTypedUnit(const Quantity& other);
    // For a unit that a function picks on purpose, such as mol/L: it is
    // shown in every result unit mode, and later steps build on it.
    void setSemanticDisplayUnit(const CNumber& unit, const QString& name);
    void stripUnits();
    bool hasDimension() const;
    bool isDimensionless() const;
    // True for a reading in °C or °F, which is an absolute temperature on a
    // scale that does not start at absolute zero. A value in K can be an
    // absolute temperature or a difference, so it is never one.
    bool isAffineTemperature() const;
    // True for the NaN of an ambiguous sum or scaling of °C or °F readings. It
    // has no dimension, so later steps pass it on instead of reporting a
    // dimension mismatch.
    bool hasAmbiguousTemperatureError() const;
    QMap<QString, Rational> getDimension() const;
    QMap<UnitQuantity, Rational> getDimensionByQuantity() const;
    void modifyDimension(const QString& key, const Rational& exponent);
    void modifyDimension(UnitQuantity key, const Rational& exponent);
    void copyDimension(const Quantity&);
    void clearDimension();
    bool sameDimension(const Quantity& other) const;
    void cleanDimension();

    void serialize(QJsonObject&) const;
    static Quantity deSerialize(const QJsonObject&);

    Error error() const;

    Quantity& operator=(const Quantity&);
    Quantity& operator=(Quantity&&) noexcept;
    Quantity operator+(const Quantity&) const;
    Quantity& operator+=(const Quantity&);
    Quantity& operator-=(const Quantity&);
    Quantity operator*(const Quantity&) const;
    Quantity operator*(const CNumber&) const;
    Quantity operator*(const HNumber&) const;
    Quantity& operator*=(const Quantity&);
    Quantity operator/(const Quantity&) const;
    Quantity operator/(const HNumber&) const;
    Quantity operator/(const CNumber&) const;
    Quantity& operator/=(const Quantity&);
    Quantity operator%(const Quantity&) const;
    Quantity operator&(const Quantity&) const;
    Quantity& operator&=(const Quantity&);
    Quantity operator|(const Quantity&) const;
    Quantity& operator|=(const Quantity&);
    Quantity operator^(const Quantity&) const;
    Quantity& operator^=(const Quantity&);
    Quantity operator~() const;
    Quantity operator>>(const Quantity&) const;
    Quantity operator<<(const Quantity&) const;

    class Format : public CNumber::Format {
    public:
        Format();
        Format(const CNumber::Format&);
        Format(const HNumber::Format&);
        Format operator+(const Format&) const;

        void serialize(QJsonObject&) const;
        static Format deSerialize(const QJsonObject&);
        bool isNull() const;
    };

    Format format() const { return m_format; }
    Quantity& setFormat(Format);

private:
    void setNumericValue(const CNumber& value);
    Quantity& setCoherentSiDisplayUnit(const QString& name);
    Quantity& setAnglePerSecondDisplayUnit(const Quantity& angle);
    Quantity multiplyUnits(const Quantity&) const;
    Quantity divideUnits(const Quantity&) const;
    void setProductTypedUnit(const Quantity& left, const Quantity& right, bool divide);
    void dropStaleTypedUnit();

    CNumber m_numericValue;
    QMap<UnitQuantity, Rational> m_dimension;
    CNumber* m_unit;
    QString m_unitName;
    Format m_format;
    QVector<QVector<Quantity>> m_matrix;
    QString m_symbolicExpression;
    QString m_exactExpression;
    std::shared_ptr<const FactoredForm> m_factoredForm;
    QExplicitlySharedDataPointer<const UnitProvenance> m_typedUnit;
    bool m_collectionIsMatrix;
    bool m_approximate = false;
    UnitOrigin m_unitOrigin = UnitOrigin::None;
    TypedUnitState m_typedUnitState = TypedUnitState::Absent;
};

/*
 * Math functions for quantities with dimensions
 */
class DMath {
public:
    static bool complexMode;

    static QString format(const Quantity, Quantity::Format = Quantity::Format(), bool* approximate = nullptr);
    // For display copies only. In the As typed and Both result unit modes,
    // shows q in the unit it was typed in, unless its unit is an explicit
    // target, a kept name or unknown to be safe. Then drops the typed unit,
    // so no later step picks it again. True when q shows its typed unit.
    // Does nothing in SI mode.
    static bool showTypedUnit(Quantity* q, const Quantity::Format& format);
    // True in the Both result unit mode when q shows a typed unit that
    // differs from its SI unit beyond prefixes, so the SI form needs a line
    // of its own. Checked before anything is formatted.
    static bool needsSiLine(const Quantity& q);
    static Quantity multiplyByUnit(const Quantity&, const Quantity& unit);

    // CONSTANTS
    static Quantity e();
    static Quantity phi();
    static Quantity pi();
    static Quantity nan(Error = Success);
    static Quantity i();
    // GENERAL MATH
    static Quantity rad2deg(const Quantity&);
    static Quantity deg2rad(const Quantity&);
    static Quantity rad2gon(const Quantity&);
    static Quantity gon2rad(const Quantity&);
    static Quantity abs(const Quantity&);
    static Quantity integer(const Quantity&);
    static Quantity frac(const Quantity&);
    static Quantity floor(const Quantity&);
    static Quantity ceil(const Quantity&);
    static Quantity gcd(const Quantity&, const Quantity&);
    static Quantity lcm(const Quantity&, const Quantity&);
    static Quantity idiv(const Quantity&, const Quantity&);
    static Quantity round(const Quantity&, int prec = 0);
    static Quantity trunc(const Quantity&, int prec = 0);
    static Quantity sqrt(const Quantity&);
    static Quantity hypot(const QVector<Quantity>&);
    static Quantity rule3(const Quantity& a, const Quantity& b, const Quantity& c);
    static Quantity cbrt(const Quantity&);
    static Quantity root(const Quantity& n, const Quantity& x);
    static Quantity raise(const Quantity&, int);
    static Quantity raise(const Quantity&, const Quantity&);
    static Quantity sgn(const Quantity&);
    // EXPONENTIAL FUNCTION AND RELATED
    static Quantity exp(const Quantity&);
    static Quantity ln(const Quantity&);
    static Quantity lg(const Quantity&);
    static Quantity lb(const Quantity&);
    static Quantity log(const Quantity& base, const Quantity&);
    static Quantity sinh(const Quantity&);
    static Quantity cosh(const Quantity&);
    static Quantity tanh(const Quantity&);
    static Quantity arsinh(const Quantity&);
    static Quantity arcosh(const Quantity&);
    static Quantity artanh(const Quantity&);
    // COMPLEX
    static Quantity real(const Quantity&);
    static Quantity imag(const Quantity&);
    static Quantity conj(const Quantity&);
    static Quantity phase(const Quantity&);
    // TRIGONOMETRY
    static Quantity sin(const Quantity&);
    static Quantity cos(const Quantity&);
    static Quantity tan(const Quantity&);
    static Quantity cot(const Quantity&);
    static Quantity sec(const Quantity&);
    static Quantity csc(const Quantity&);
    static Quantity arcsin(const Quantity&);
    static Quantity arccos(const Quantity&);
    static Quantity arctan(const Quantity&);
    static Quantity arctan2(const Quantity&, const Quantity & y);
    // HIGHER MATH FUNCTIONS
    static Quantity factorial(const Quantity& x, const Quantity& base = CNumber(1));
    static Quantity gamma(const Quantity&);
    static Quantity lnGamma(const Quantity&);
    static Quantity erf(const Quantity&);
    static Quantity erfc(const Quantity&);
    static Quantity erfi(const Quantity&);
    // Integers with a closed form keep it as the exact expression.
    static Quantity zeta(const Quantity&);
    static Quantity eta(const Quantity&);
    // PROBABILITY
    static Quantity nCr(const Quantity& n, const Quantity& k);
    static Quantity nPr(const Quantity& n, const Quantity& r);
    static Quantity binomialPmf(const Quantity& k, const Quantity& n, const Quantity& p);
    static Quantity binomialCdf(const Quantity& k, const Quantity& n, const Quantity& p);
    static Quantity binomialMean(const Quantity& n, const Quantity& p);
    static Quantity binomialVariance(const Quantity& n, const Quantity& p);
    static Quantity hypergeometricPmf(const Quantity& k, const Quantity& N, const Quantity& M, const Quantity& n);
    static Quantity hypergeometricCdf(const Quantity& k, const Quantity& N, const Quantity& M, const Quantity& n);
    static Quantity hypergeometricMean(const Quantity& N, const Quantity& M, const Quantity& n);
    static Quantity hypergeometricVariance(const Quantity& N, const Quantity& M, const Quantity& n);
    static Quantity poissonPmf(const Quantity& k, const Quantity& l);
    static Quantity poissonCdf(const Quantity& k, const Quantity& l);
    static Quantity poissonMean(const Quantity& l);
    static Quantity poissonVariance(const Quantity& l);
    // LOGIC
    static Quantity mask (const Quantity&, const Quantity& bits);
    static Quantity sgnext (const Quantity&, const Quantity& bits);
    static Quantity ashr(const Quantity&, const Quantity& bits);
    // IEEE-754 CONVERSION
    static Quantity decodeIeee754(const Quantity&, const Quantity& exp_bits, const Quantity& significand_bits);
    static Quantity decodeIeee754(const Quantity&, const Quantity& exp_bits, const Quantity& significand_bits,
                                  const Quantity& exp_bias);
    static Quantity encodeIeee754(const Quantity&, const Quantity& exp_bits, const Quantity& significand_bits);
    static Quantity encodeIeee754(const Quantity&, const Quantity& exp_bits, const Quantity& significand_bits,
                                  const Quantity& exp_bias);
};

#endif // QUANTITY_H
