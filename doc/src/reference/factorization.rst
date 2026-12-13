.. meta::
   :description: Factorize integers into prime powers and polynomials into irreducible factors in SpeedCrunch.

Factorization
=============

.. function:: factorize(n)
              factorize(polynomial)
              factorize(polynomial; domain)
              factorize(polynomial; variable)
              factorize(polynomial; variable; domain)

    .. versionadded:: 1.3

    Splits a nonzero integer into powers of primes, or a polynomial into
    irreducible factors. You can also use ``factor()`` with the same
    arguments.

    The result shows the factors in SpeedCrunch syntax, so you can copy it
    back into the editor.

Integers
--------

An argument without variables is an integer to split into primes::

    factor(12)       = 2² × 3
    factor(360)      = 2³ × 3² × 5
    factor(1024)     = 2¹⁰
    factor(97)       = 97
    factor(-360)     = −1 × 2³ × 3² × 5
    factor(1)        = 1
    factor(-1)       = −1
    factor(2^128+1)  = 59649589127497217 × 5704689200685129054721

The primes come in increasing order, and a prime that divides more than
once gets an exponent. A negative integer starts with ``−1``.

The argument can be any expression with an exact integer value, such as
``2^128+1``, ``20!``, ``1.2e3`` or ``0x1F4``. SpeedCrunch calculates with
every digit, so integers with up to 4096 bits (about 1233 digits) work,
also beyond the precision of normal results.

The result is a normal number that shows its factors. Any calculation with
it uses its value, as in ``factor(360) + 1 = 361``, and ``factor(ans)``
gives the same factors again.

Errors:

- ``factor(0)``: zero has no prime factorization.
- ``factor(3.5)``, ``factor(π)``: the value must be an integer.
- ``factor(2+3i)``: complex numbers, so also Gaussian integers, are not
  factorized.
- ``factor(sqrt(2))``, ``factor(sin(1))``: the value must be an exact
  integer.

**Primes and proofs.** Every prime in the result is proven prime, unless a
comment line says otherwise. Below 3.3·10²⁴ the Miller-Rabin test with
fixed bases is a proof. For larger primes, SpeedCrunch looks for a
Pocklington or Brillhart-Lehmer-Selfridge proof, which needs the factors of
the prime minus one. When no proof is found in two seconds, the comment
calls the factor a *probable prime*. Such a number passed the Baillie-PSW
test, which no known composite number passes, but that is not a proof.

**Limits.** SpeedCrunch finds small factors by trial division and larger
ones with Pollard's rho method, Pollard's p−1 method and the elliptic curve
method. Factors with up to about 20 digits are usually found within a few
seconds. When the time limit of 30 seconds ends first, the result keeps the
unsplit part and a comment line says the factorization is incomplete. A
part that is not split is never called prime. Two large primes of similar
size, such as in a 60-digit product of two 30-digit primes, are usually out
of reach.

Polynomials
-----------

An argument with variables is a polynomial. SpeedCrunch splits it into
irreducible factors over a *domain*: the numbers that the coefficients of
the factors can use.

========  ==================  ==========================================
Domain    Numbers             Irreducible factors
========  ==================  ==========================================
``Q``     rational numbers    factors with rational coefficients
``R``     real numbers        degree 1, and degree 2 without real roots
``C``     complex numbers     degree 1
========  ==================  ==========================================

Without a domain, SpeedCrunch uses ``R`` when all coefficients are real,
and ``C`` when a coefficient is not real::

    factor(t^2-2)             = (t − √2) · (t + √2)
    factor(x^2+1)             = x² + 1
    factor(x^2-6x+7)          = (x − 3 − √2) · (x − 3 + √2)
    factor(x^3-2)             = (x − cbrt(2)) · (x² + cbrt(2) · x + cbrt(4))
    factor(x^4+1)             = (x² − √2 · x + 1) · (x² + √2 · x + 1)
    factor(x^4-4x^2+4)        = (x − √2)² · (x + √2)²
    factor(x^2-π^2)           = (x − π) · (x + π)
    factor(x^2-2y^2)          = (x − √2 · y) · (x + √2 · y)
    factor(x^3+y^3)           = (x + y) · (x² − x · y + y²)
    factor(x^2-2i*x-1)        = (x − i)²
    factor(x^2-(3+4i))        = (x − 2 − i) · (x + 2 + i)

The domain decides what counts as a factor. Over ``Q``, the roots ±√2 of
``x² − 2`` are not rational, so ``x² − 2`` has no factors; over ``R`` it
splits. In the same way, ``x² + 1`` has no real roots, so it stays whole
over ``R`` and splits only over ``C``::

    factor(x^2-2; Q)          = x² − 2
    factor(x^2-2)             = (x − √2) · (x + √2)
    factor(x^2+1)             = x² + 1
    factor(x^2+1; C)          = (x − i) · (x + i)
    factor(x^4-1; C)          = (x − 1) · (x + 1) · (x − i) · (x + i)
    factor(x^2+y^2; C)        = (x − i · y) · (x + i · y)

The domain names ``Q``, ``R`` and ``C`` are uppercase ASCII letters. They
only count as a domain in this argument, so they can still be variables.

**Over Q.** Each factor has integer coefficients without a common factor
and a positive first coefficient; a constant in front takes the rest. The
coefficients must be rational::

    factor(x^2-9; Q)          = (x − 3) · (x + 3)
    factor(x^3-8; Q)          = (x − 2) · (x² + 2 · x + 4)
    factor(2a^2-4a*b+2b^2; Q) = 2 · (a − b)²
    factor(x^2/4-1; Q)        = (1 / 4) · (x − 2) · (x + 2)

**Over R and C.** SpeedCrunch first factors over ``Q``, and then splits
each factor with exact roots, never with decimal approximations:

- Square roots solve every factor of degree 2, also with nested roots
  such as ``√(−2 + 2 · √3)``.
- ``a·xⁿ + b``, the cyclotomic polynomials (the factors of ``xⁿ − 1``) and
  ``a·x⁴ + b·x² + c`` split with radicals when the needed cosines have a
  simple form.
- Other roots use :func:`rootof`. Over ``R``, a pair of complex roots gives
  the real quadratic factor ``x² − 2 · real(r) · x + abs(r)²``::

      factor(x^5-x-1)  = (x − rootof(x⁵ − x − 1;1)) ·
                         (x² − 2 · real(rootof(x⁵ − x − 1;4)) · x + abs²(rootof(x⁵ − x − 1;4))) ·
                         (x² − 2 · real(rootof(x⁵ − x − 1;2)) · x + abs²(rootof(x⁵ − x − 1;2)))

Polynomials in more variables split when this is possible in exact
terms: homogeneous polynomials such as ``x² − 2 · y²`` or ``x⁴ + y⁴``
split like their one-variable forms, and a polynomial of degree 2 in a
variable splits when the discriminant is a constant times a square. Each
remaining factor is proven irreducible over ``C`` (and so over ``R``) when
it has degree 1 in a variable, when its discriminant is no such square, or
when it has a smooth rational point. Not every polynomial with several
variables splits into factors of degree 1 and 2.

**Coefficients.** Over ``R`` the coefficients can use ``π``, ``e``, square
roots and other roots such as ``sqrt(2)``, ``cbrt(4)``, ``root(5; 3)`` and
``2^(1/3)``, and :func:`rootof`. Over ``C`` they can also use ``i`` and
``j``, which are the same number. Roots of the same number combine, so
``(x − cbrt(2)) · (x² + cbrt(2) · x + cbrt(4))`` multiplies back to
``x³ − 2``, and ``i`` and ``j`` cancel: ``x² + i − j`` is ``x²`` over
``R``. SpeedCrunch treats ``π`` and ``e`` as independent numbers, as is
usual, although this has not been proven.

The result follows the imaginary unit setting: with ``j`` chosen, it
shows ``(x − j) · (x + j)``.

**Variable.** A name in the second argument chooses the variable. It comes
first in the result, and its leading coefficient is positive::

    factor(y-x)          = −(x − y)
    factor(y-x; y)       = y − x
    factor(R^2-4; R; Q)  = (R − 2) · (R + 2)

With two arguments, ``Q``, ``R`` or ``C`` is the domain. Use three
arguments to factor a polynomial in a variable with one of these names.

**Names with values.** As in other calculations, a name that holds a value
stands for that value. Only names without a value are variables. The named
variable is the exception: it stays a variable even when it has a value::

    x = 3
    factor(x^2-1)      = 2³
    factor(x^2-1; x)   = (x − 1) · (x + 1)

``ans`` and the parameters of a user function work the same way. A name
that holds a symbolic result, such as a factorization or a derivative,
stands for that expression. Unlike in :func:`diff`, names keep their values
here, because a factorization does not need a variable to work on.

**Results.** A result is symbolic, like a derivative: numeric operations
need a numeric value, so ``factor(x^2-1) + 1`` gives an error. The copied
result is valid input, and factoring a result again gives the same factors:
``factor(ans)``, a variable that holds the result and ``factor(factor(p;
C))`` keep the domain of the first result. Typed text has no domain, so
``factor((x − i) · (x + i))`` is ``x² + 1`` over ``R``.

The result shows roots as ``√2`` and ``√(1 + √2)``. Type them with
parentheses, as ``√(2)`` or ``sqrt(2)``: without them, ``√2`` is a name.

**Methods and limits.** SpeedCrunch removes common factors and repeated
factors first. It factors one-variable polynomials modulo a prime, lifts
the factors with Hensel's method and combines them (Zassenhaus' method). It
factors polynomials in more variables by setting all but one variable to
small integers, lifting the factors as power series, and checking every
combination by exact division. Over ``C`` with coefficients that use ``i``,
it factors over ``Q(i)`` with Trager's method. Roots of :func:`rootof` are
isolated exactly: real roots with Sturm sequences, the others numerically
and then proven with inclusion disks. All arithmetic is exact.

Each factor is proven irreducible unless a comment line says otherwise.
This happens when the time limit of 30 seconds ends first, and for factors
that SpeedCrunch cannot split in exact terms, such as ``x³ − π`` or factors
of degree 3 or more whose coefficients have roots. Degrees up to 2000 in
each variable and up to 20000 terms are accepted; large inputs with many
factors modulo every prime can take long.

Errors:

- ``factor(x^2+i; R)``: over ``R`` the coefficients must be real.
- ``factor(x^2-sqrt(2); Q)``: over ``Q`` the coefficients must be rational.
- ``factor(sin(x))``, ``factor(x^(1/2))``, ``factor(1/x)``: the argument
  must be a polynomial.
- ``factor(x-x)``: zero cannot be factorized.

A factorization that takes more than a moment shows a dialog with a
**Cancel** button. Live results show "too slow" instead of a partial
factorization.

Roots of polynomials
--------------------

.. function:: rootof(polynomial; index)

    .. versionadded:: 1.3

    The root with the given index of a polynomial in one variable with
    rational coefficients. Each distinct root has one index, from 1: the
    real roots come first in increasing order, then the other roots by real
    part and then by imaginary part. A conjugate pair shares its real part,
    so the root with the negative imaginary part comes first::

        rootof(x^2-2; 1)     ≈ −1.4142135623730950488
        rootof(x^2-2; 2)     ≈ 1.4142135623730950488
        rootof(x^5-x-1; 1)   ≈ 1.16730397826141868426
        rootof(x^2+1; 1)     ≈ −1i

    The root is exact: :func:`factorize` uses it for roots without a simpler
    form, and the result reads back the same root. Its value is rounded to
    the working precision. Names in the polynomial are always variables,
    even when they hold values.
