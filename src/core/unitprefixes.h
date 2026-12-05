// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef UNITPREFIXES_H
#define UNITPREFIXES_H

#include "math/hmath.h"

class CNumber;
class QString;
class Quantity;

// Picks the SI prefix that shows the value of result readably in the unit of
// source, as in 2000 W -> 2 kW. It is for display, and for naming prefixed
// literals such as kW; calculations never store its choice. Rules:
// - The largest prefix that keeps the shown value at 1 or more wins.
// - A typed engineering prefix stays while the value is in range. Typed c, d,
//   da and h are never replaced.
// - Area (m²) also uses c and d, and its prefixes scale by the power.
//   Volumes keep their own litre rules here.
// - Mass never goes above kg.
// - Complex values use their magnitude.
// - With displayFormat, a value that rounds up to the next prefix on screen
//   moves to that prefix, and the smallest prefix is used when a value just
//   below its range rounds up into it.
// Returns false when source's own unit is already the best choice.
bool tryBestSiPrefixForScaledDisplayUnit(const Quantity& source,
                                         const Quantity& result,
                                         CNumber* unit,
                                         QString* unitName,
                                         const HNumber::Format* displayFormat = nullptr);

#endif
