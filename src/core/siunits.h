// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_SIUNITS_H
#define CORE_SIUNITS_H

class Quantity;

// The value of q to show in SI units, for the si function. Rules:
// - The typed unit is dropped, so the Result units setting has no effect.
// - A unit made only of SI units, with any prefix, stays: N·m never becomes
//   J, and 2 km stays 2 km.
// - Other units, such as mi, kph, h, L, eV, °C, ° or a user unit, give way to
//   the SI unit of the dimension, with named units such as J or Pa.
// - A plain number, a list or matrix, and a value whose dimension has no SI
//   unit (information) do not change.
// Only the display changes, never the value or its dimension. The formatter
// still picks readable prefixes when that setting is on.
Quantity toSiUnits(const Quantity& q);

#endif
