// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_FORMAT_FACTOREDFORMFORMAT_H
#define CORE_FORMAT_FACTOREDFORMFORMAT_H

#include <QString>

class Evaluator;
class FactoredForm;

namespace FactoredFormFormat {

// The product as math text, such as 2³ × 3² × 5. It is valid input, so it
// is also what the clipboard gets.
QString text(const FactoredForm& form, const Evaluator* evaluator);

// A comment line that names the factors without a proof, or an empty
// string for a complete factorization.
QString note(const FactoredForm& form);

} // namespace FactoredFormFormat

#endif // CORE_FORMAT_FACTOREDFORMFORMAT_H
