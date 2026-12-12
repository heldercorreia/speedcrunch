// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "math/units/siunits.h"

#include "math/units/unitprovenance.h"
#include "math/units/units.h"
#include "math/quantity.h"
#include "math/rational.h"

#include <QMap>
#include <QString>

#include <algorithm>

namespace {

// True when every base quantity of the dimension has an SI unit. Plane and
// solid angles have the radian and the steradian.
bool hasSiUnit(const QMap<UnitQuantity, Rational>& dimension)
{
    for (auto it = dimension.constBegin(); it != dimension.constEnd(); ++it) {
        if (it.value().isZero())
            continue;
        switch (it.key()) {
        case UnitQuantity::Length:
        case UnitQuantity::Time:
        case UnitQuantity::Mass:
        case UnitQuantity::ElectricCurrent:
        case UnitQuantity::ThermodynamicTemperature:
        case UnitQuantity::AmountOfSubstance:
        case UnitQuantity::LuminousIntensity:
        case UnitQuantity::PlaneAngle:
        case UnitQuantity::SolidAngle:
            break;
        default:
            return false;
        }
    }
    return true;
}

bool isSiUnitName(const QString& name)
{
    UnitFactorList factors;
    return !Units::isAffineUnitName(name) && TypedUnits::factorsForUnitName(name, &factors)
        && TypedUnits::allCoherentSi(factors);
}

} // namespace

Quantity toSiUnits(const Quantity& q)
{
    Quantity result(q);
    if (result.typedUnitState() == TypedUnitState::Present)
        result.setTypedUnitState(TypedUnitState::Absent);
    if (result.isCollection() || result.isDimensionless())
        return result;
    const QMap<UnitQuantity, Rational> dimension = result.getDimensionByQuantity();
    if (!hasSiUnit(dimension))
        return result;

    if (!result.hasUnit() || !isSiUnitName(result.unitName())) {
        // Find the unit for a value of 1, never for the value itself:
        // findUnit names a speed of exactly 1 km/h kph.
        Quantity probe(CNumber(1));
        for (auto it = dimension.constBegin(); it != dimension.constEnd(); ++it)
            probe.modifyDimension(it.key(), it.value());
        Units::findUnit(probe, false);
        if (!probe.hasUnit())
            return result;
        result.setDisplayUnit(probe.unit(), probe.unitName());
    }

    // Later steps build on the unit shown, as if it was typed: si(36 kph) *
    // 2 s gives 20 m in As typed. Only a unit in its SI form is kept, as a
    // typed prefix would show differently from SI in some notations.
    UnitFactorList factors;
    if (TypedUnits::factorsForUnitName(result.unitName(), &factors)
        && std::all_of(factors.cbegin(), factors.cend(), TypedUnits::isSiForm))
    {
        result.setTypedUnit(factors);
    }
    return result;
}
