// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "core/unitprefixes.h"

#include "core/mathdsl.h"
#include "core/units.h"
#include "math/cmath.h"
#include "math/quantity.h"

#include <QList>
#include <QString>

#include <algorithm>

namespace {

struct DisplayCandidate {
    HNumber scale;
    QString name;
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
    const DisplayCandidate unprefixed{raiseToPower(baseValue.real, power), symbol + powerSuffix};
    candidates.append(unprefixed);
    for (const UnitPrefixSpec& prefix : siPrefixes()) {
        const bool engineering = prefix.power % 3 == 0;
        const bool smallAreaPrefix = power == 2 && (prefix.power == -1 || prefix.power == -2);
        if (!engineering && !smallAreaPrefix)
            continue;
        if (!unitPrefixPolicyAllows(policy, prefix))
            continue;
        // A typed prefix always stays a choice; the limits below are for
        // prefixes picked automatically.
        const bool typed = sourceUnit.typedPrefix && prefix.power == sourceUnit.typedPrefixPower;
        if (base == UnitId::Second && prefix.power > 0 && !typed)
            continue;
        // Mass never goes above kg; litres stay between µL and ML.
        if (base == UnitId::Gram && prefix.power > 3 && !typed)
            continue;
        if (base == UnitId::Litre && (prefix.power < -6 || prefix.power > 6) && !typed)
            continue;
        candidates.append({raiseToPower(baseValue.real * prefix.value.numericValue().real, power),
                           prefix.symbol + symbol + powerSuffix});
    }
    std::sort(candidates.begin(), candidates.end(),
              [](const DisplayCandidate& a, const DisplayCandidate& b) { return a.scale < b.scale; });
    int unprefixedIndex = -1;
    for (int i = 0; i < candidates.size(); ++i) {
        if (candidates.at(i).name == unprefixed.name)
            unprefixedIndex = i;
    }

    const auto shownIn = [&](int index) {
        const HNumber shown = magnitude / candidates.at(index).scale;
        return displayFormat ? HMath::roundForDisplay(shown, *displayFormat) : shown;
    };

    // The largest unit that keeps the shown value at 1 or more.
    int chosen = -1;
    for (int i = candidates.size() - 1; i >= 0; --i) {
        if (magnitude / candidates.at(i).scale >= HNumber(1)) {
            chosen = i;
            break;
        }
    }
    if (chosen < 0) {
        // Below the smallest unit: use it only if the shown value rounds up
        // to 1, otherwise show the unprefixed unit.
        chosen = shownIn(0) >= HNumber(1) ? 0 : unprefixedIndex;
    } else {
        // A value that rounds up to the next unit on screen moves to it.
        while (chosen + 1 < candidates.size()
               && shownIn(chosen) * candidates.at(chosen).scale >= candidates.at(chosen + 1).scale)
        {
            ++chosen;
        }
    }
    // Past the largest prefix the unprefixed unit is used; mass stays in kg.
    const HNumber rangeLimit = power == 2 ? HNumber(1000000) : HNumber(1000);
    if (chosen == candidates.size() - 1 && base != UnitId::Gram && shownIn(chosen) >= rangeLimit)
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
