// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef MATH_ALGEBRA_INTEGERFACTORIZATION_H
#define MATH_ALGEBRA_INTEGERFACTORIZATION_H

#include "math/algebra/bigint.h"
#include "math/algebra/workcontrol.h"

#include <vector>

namespace Algebra {

// How much is known about a factor.
enum class PrimeCertainty {
    Proven,    // prime, with a proof (deterministic test or certificate)
    Probable,  // passed the Baillie-PSW test, but no proof was found
    Composite  // composite, but no factor was found in time
};

struct PrimePower {
    BigInt base;
    int exponent = 1;
    PrimeCertainty certainty = PrimeCertainty::Proven;
};

struct IntegerFactorization {
    int sign = 1;
    // Sorted by base. Composite entries are unfactored cofactors.
    std::vector<PrimePower> factors;
    // Set when work stopped before every composite was split.
    StopReason stopReason = StopReason::None;

    bool isComplete() const;
    bool hasProbablePrimes() const;
    // The product of all factors with the sign.
    BigInt product() const;
};

namespace IntegerFactorizer {

// Inputs above this size are refused. Larger values cannot be shown in
// a useful way, and every test gets slow.
constexpr std::size_t MaxBits = 4096;
// Used when the caller gives no deadline, so no call runs unbounded.
constexpr std::chrono::milliseconds DefaultTimeLimit{30000};
// Each primality proof stops after this, and the factor stays probable.
constexpr std::chrono::milliseconds ProofTimeLimit{2000};

// The primality status of n >= 2, with a proof when one can be found in
// time. Never claims Proven without a proof.
PrimeCertainty primality(const BigInt& n, WorkControl& control);

// Baillie-PSW: true for every prime; no composite that passes is known.
bool isProbablePrime(const BigInt& n);
// Deterministic for n < 3317044064679887385961981 (Sorenson and Webster).
bool isProvenPrimeSmall(const BigInt& n, bool* decided);

// Factorizes a nonzero integer. Stops early when the control says so and
// keeps the unsplit parts as Composite factors. Throws WorkStopped only
// for cancellation.
IntegerFactorization factorize(const BigInt& n, WorkControl& control);

// The smallest primes, for trial division.
const std::vector<std::uint32_t>& smallPrimes();

} // namespace IntegerFactorizer

} // namespace Algebra

#endif // MATH_ALGEBRA_INTEGERFACTORIZATION_H
