// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "math/units/unitprefixes.h"

#include "base/mathdsl.h"
#include "math/units/units.h"
#include "math/cmath.h"
#include "math/quantity.h"

#include <QList>
#include <QString>

#include <algorithm>

namespace {

struct DisplayCandidate {
    HNumber scale;
    QString name;
    bool automatic = true; // False for a typed prefix past the automatic limits.
};

// The unit of source, read as a base unit with a power and maybe a typed prefix.
struct SourceUnit {
    UnitId base = UnitId::Unknown;
    int power = 1;
    bool typedPrefix = false;
    int typedPrefixPower = 0;
};

bool readSourceUnit(const QString& name, SourceUnit* unit)
{
    const UnitId id = unitIdForName(name);
    switch (id) {
    case UnitId::CubicMetre:
    case UnitId::CubicMillimetre:
    case UnitId::CubicCentimetre:
    case UnitId::CubicDecimetre:
    case UnitId::CubicKilometre:
        return false; // Volumes keep their litre rules in Units::findUnit.
    case UnitId::SquareMetre:
    case UnitId::SquareKilometre:
    case UnitId::SquareMillimetre:
        unit->base = UnitId::Metre;
        unit->power = 2;
        unit->typedPrefix = id != UnitId::SquareMetre;
        unit->typedPrefixPower = id == UnitId::SquareKilometre ? 3
            : id == UnitId::SquareMillimetre ? -3 : 0;
        return true;
    case UnitId::Unknown:
        break;
    default:
        unit->base = id;
        return true;
    }

    // A typed prefix, also on an area such as km².
    QString core = name.trimmed();
    if (core.endsWith(MathDsl::Pow2)) {
        core.chop(1);
        unit->power = 2;
    }
    UnitId base = UnitId::Unknown;
    int prefixPower = 0;
    if (!Units::prefixedUnitIdentity(core, &base, &prefixPower)) {
        // An unprefixed area, as in metre².
        if (unit->power != 2 || unitIdForName(core) != UnitId::Metre)
            return false;
        unit->base = UnitId::Metre;
        return true;
    }
    if (unit->power == 2 && base != UnitId::Metre)
        return false;
    unit->base = base;
    unit->typedPrefix = true;
    unit->typedPrefixPower = prefixPower;
    return true;
}

HNumber magnitudeOf(const CNumber& value)
{
    if (value.isNearReal())
        return HMath::abs(value.real);
    return CMath::abs(value).real;
}

HNumber raiseToPower(const HNumber& value, int power)
{
    return power == 2 ? value * value : value;
}

} // namespace

bool tryBestSiPrefixForScaledDisplayUnit(const Quantity& source,
                                         const Quantity& result,
                                         CNumber* unit,
                                         QString* unitName,
                                         const HNumber::Format* displayFormat)
{
    // A zero has no size to pick a prefix for, so it keeps its unit.
    if (!source.hasUnit()
        || !source.unit().isNearReal()
        || source.unit().real.isNearZero()
        || result.numericValue().isNan()
        || result.numericValue().isZero())
    {
        return false;
    }
    if (Units::isExplicitAngleUnitName(source.unitName()))
        return false;

    SourceUnit sourceUnit;
    if (!readSourceUnit(source.unitName(), &sourceUnit))
        return false;
    // Typed c, d, da and h are never replaced.
    if (sourceUnit.typedPrefix && sourceUnit.typedPrefixPower % 3 != 0)
        return false;

    const UnitId base = sourceUnit.base;
    const int power = sourceUnit.power;
    const int policy = unitPrefixPolicy(base);
    if (!(policy & AllDecimalSiPrefixes))
        return false;
    const QString symbol = unitSiPrefixBaseSymbol(base);
    const CNumber baseValue = unitSiPrefixBaseValue(base);
    if (symbol.isEmpty() || !baseValue.isNearReal() || baseValue.real.isNearZero())
        return false;
    const QString powerSuffix = power == 2 ? QString(MathDsl::Pow2) : QString();
    const HNumber magnitude = magnitudeOf(result.numericValue());

    // An unprefixed metre that is just below 1 stays, as in 0.05 m.
    if (!sourceUnit.typedPrefix && power == 1 && base == UnitId::Metre) {
        const HNumber shown = magnitude / source.unit().real;
        if (shown < HNumber(1) && shown >= HNumber("0.001"))
            return false;
    }

    QList<DisplayCandidate> candidates;
    const DisplayCandidate unprefixed{raiseToPower(baseValue.real, power), symbol + powerSuffix, true};
    candidates.append(unprefixed);
    for (const UnitPrefixSpec& prefix : siPrefixes()) {
        const bool engineering = prefix.power % 3 == 0;
        const bool smallAreaPrefix = power == 2 && (prefix.power == -1 || prefix.power == -2);
        if (!engineering && !smallAreaPrefix)
            continue;
        if (!unitPrefixPolicyAllows(policy, prefix))
            continue;
        // These limits are for prefixes picked automatically: mass never goes
        // above kg, litres stay between µL and ML, and time has no ks. A typed
        // prefix past them stays a choice while its value is in range.
        const bool automatic = !(base == UnitId::Second && prefix.power > 0)
            && !(base == UnitId::Gram && prefix.power > 3)
            && !(base == UnitId::Litre && (prefix.power < -6 || prefix.power > 6));
        const bool typed = sourceUnit.typedPrefix && prefix.power == sourceUnit.typedPrefixPower;
        if (!automatic && !typed)
            continue;
        candidates.append({raiseToPower(baseValue.real * prefix.value.numericValue().real, power),
                           prefix.symbol + symbol + powerSuffix, automatic});
    }
    std::sort(candidates.begin(), candidates.end(),
              [](const DisplayCandidate& a, const DisplayCandidate& b) { return a.scale < b.scale; });
    int unprefixedIndex = -1;
    for (int i = 0; i < candidates.size(); ++i) {
        if (candidates.at(i).name == unprefixed.name)
            unprefixedIndex = i;
    }

    // The size the display shows in a unit. The display rounds the real and
    // imaginary parts on their own, so the size comes from the rounded parts.
    const CNumber value = result.numericValue();
    const bool realValue = value.isNearReal();
    const auto shownIn = [&](int index) {
        const HNumber& scale = candidates.at(index).scale;
        if (!displayFormat)
            return magnitude / scale;
        const HNumber re = HMath::roundForDisplay(value.real / scale, *displayFormat);
        if (realValue)
            return HMath::abs(re);
        const HNumber im = HMath::roundForDisplay(value.imag / scale, *displayFormat);
        return HMath::sqrt(re * re + im * im);
    };
    // Whether the shown size reaches limit. For a size of 1 or more, display
    // rounding adds at most one unit of the leading digit (rounding up with no
    // decimals), so the rounded size is at most twice the exact size. Such a
    // value below half the limit can never reach it, which saves formatting
    // most values. Smaller sizes always use the real rounding.
    const auto shownReaches = [&](int index, const HNumber& limit) {
        const HNumber exact = magnitude / candidates.at(index).scale;
        if (exact >= HNumber(1) && exact * HNumber(2) < limit)
            return false;
        return shownIn(index) >= limit;
    };

    // The largest unit that keeps the shown value at 1 or more.
    const HNumber rangeLimit = power == 2 ? HNumber(1000000) : HNumber(1000);
    const auto largestAtLeastOne = [&](bool automaticOnly) {
        for (int i = candidates.size() - 1; i >= 0; --i) {
            if (automaticOnly && !candidates.at(i).automatic)
                continue;
            if (magnitude / candidates.at(i).scale >= HNumber(1))
                return i;
        }
        return -1;
    };
    int chosen = largestAtLeastOne(false);
    // A typed prefix past the automatic limits, such as Mg, stays only while
    // its value is in range: 2000 Mg shows as 2000000 kg.
    if (chosen >= 0 && !candidates.at(chosen).automatic
        && magnitude / candidates.at(chosen).scale >= rangeLimit)
    {
        chosen = largestAtLeastOne(true);
    }
    if (chosen < 0) {
        // Below the smallest unit: use it only if the shown value rounds up
        // to 1, otherwise show the unprefixed unit.
        chosen = shownReaches(0, HNumber(1)) ? 0 : unprefixedIndex;
    } else {
        // A value that rounds up to the next unit on screen moves to it. A
        // typed prefix past the automatic limits takes it only in range.
        while (chosen + 1 < candidates.size()
               && shownReaches(chosen, candidates.at(chosen + 1).scale / candidates.at(chosen).scale)
               && (candidates.at(chosen + 1).automatic || !shownReaches(chosen + 1, rangeLimit)))
        {
            ++chosen;
        }
    }
    // Past the largest automatic prefix the unprefixed unit is used; mass
    // stays in kg.
    int largestAutomatic = -1;
    for (int i = 0; i < candidates.size(); ++i) {
        if (candidates.at(i).automatic)
            largestAutomatic = i;
    }
    if (chosen == largestAutomatic && base != UnitId::Gram && shownReaches(chosen, rangeLimit))
        chosen = unprefixedIndex;
    if (chosen < 0)
        return false;

    const DisplayCandidate& best = candidates.at(chosen);
    if (best.scale == source.unit().real)
        return false;
    if (unit)
        *unit = CNumber(best.scale);
    if (unitName)
        *unitName = best.name;
    return true;
}
