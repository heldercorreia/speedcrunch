# Floatnum Module

This entire module was originally written by Wolf Lammen (`ookami1 <at> gmx <dot> de`) from 2007-2009.
Only occasional maintenance and extension changes have been performed by other authors since then.

## Purpose

`floatnum` is SpeedCrunch's decimal floating-point backend for high-precision and numerically stable
evaluation. The code in this directory provides:

- core number representation and primitive operations
- conversion and I/O helpers for decimal formats
- series/infrastructure helpers reused by multiple functions
- elementary and higher math functions implemented on top of the same engine

## File Roles

### Core and shared infrastructure

- `floatconfig.h`: compile-time configuration limits, constants, and feature toggles.
- `floatlong.h`, `floatlong.c`: fixed-width helper utilities used by low-level routines.
- `floatio.h`, `floatio.c`: digit-sequence and textual I/O support.
- `floatnum.h`, `floatnum.c`: central decimal floating-point type and primitive arithmetic/state handling.
- `floatconst.h`, `floatconst.c`: reusable mathematical constants and coefficient tables.
- `floatcommon.h`, `floatcommon.c`: common utility routines shared by most math operations.
- `floatconvert.h`, `floatconvert.c`: radix/format conversion routines between numeric forms.

### Series and building-block algorithms

- `floatseries.h`, `floatseries.c`: reusable series expansions used by transcendental functions.
- `floatipower.h`, `floatipower.c`: integer-power helpers.

### Function families

- `floatexp.h`, `floatexp.c`: exponential and related functions.
- `floatlog.h`, `floatlog.c`: logarithmic functions.
- `floattrig.h`, `floattrig.c`: trigonometric functions.
- `floatpower.h`, `floatpower.c`: generic power functions built from lower-level components.
- `floatgamma.h`, `floatgamma.c`: Gamma-related computations.
- `floaterf.h`, `floaterf.c`: error function and normal-distribution related integrals.
- `floatlogic.h`, `floatlogic.c`: logical/integer-like operations for `floatnum` values.
- `floathmath.h`, `floathmath.c`: high-level facade that combines multiple families.
- `floatincgamma.h`, `floatincgamma.c`: incomplete-gamma-related operations built on higher-level math.

## Practical Structure

- Base layer: `floatconfig`, `floatio`, `floatlong`, `floatnum`
- Shared math substrate: `floatconst`, `floatcommon`, `floatconvert`, `floatseries`, `floatipower`
- Specialized families: `floatexp`, `floatlog`, `floattrig`, `floatpower`, `floatgamma`, `floaterf`, `floatlogic`
- Orchestration/top-level composition: `floathmath`, then `floatincgamma`

## December 2026 update

Helder Correia updated the following routines in commit `e820f8b5`.

- [`floatconst.c`](floatconst.c)
  Initialization prepares Stirling coefficients and odd reciprocals for
  reuse in Gamma and the inverse tangent series. Pi/2 is derived from the
  full stored value of pi to improve accuracy near cosine zeros.
- [`floatexp.c`](floatexp.c)
  The exponential series now evaluates exp(x)-1 directly on a reduced
  argument and recovers the result by repeated doubling. Small exponents
  use this path directly. Powers of ten split the integer and fractional
  parts before multiplying by ln(10), which preserves the fractional
  digits for large exponents.
- [`floatgamma.c`](floatgamma.c)
  Gamma reuses Stirling coefficients and pairs factors during the shift
  to the asymptotic range. Positive integer arguments use a balanced
  product tree when it is faster, with small factors grouped into native
  integers. Extra precision before exponentiation and reduction of the
  fraction before reflection improve accuracy for large arguments and
  near negative integer poles.
- [`floathmath.c`](floathmath.c)
  The base-10 logarithm keeps the argument intact just below 1 to avoid
  cancellation. Hyperbolic cosine keeps guard digits before adding 1.
  Factorial preserves the distance to negative integer poles when
  forming x+1.
- [`floatlog.c`](floatlog.c)
  Logarithms handle powers of ten directly and use stored logarithms for
  selected single-digit significands. The reduction uses one fewer addition,
  and the reduced series uses Horner evaluation with stored reciprocals. Extra
  digits protect the log1p and inverse hyperbolic tangent calculations.
- [`floatseries.c`](floatseries.c)
  The arctangent and inverse hyperbolic tangent series use Horner
  evaluation with stored odd reciprocals and increase the working
  precision as terms gain significance. Cosine and hyperbolic cosine
  share a single argument scaling step and recover the result by squaring.
- [`floattrig.c`](floattrig.c)
  Inverse tangent uses nearby multiples of 1/16 to avoid repeated square
  roots. Sine uses a Taylor series at a reduced argument and recovers
  the result by tripling the angle. The sine-of-pi-times-x helper reduces
  the fractional part before multiplying by pi to retain accuracy near
  integers.

## Tests

This module has a dedicated test target, `testfloatnum`, focused on validating the `floatnum`
engine and related math routines.

- Test source: [`src/tests/testfloatnum.c`](../../tests/testfloatnum.c)
