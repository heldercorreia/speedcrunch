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
- Values that are not exact, such as ``sqrt(2)``, give an error.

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
irreducible factors with integer coefficients over the rational numbers::

    factor(x^2-9)           = (x − 3) · (x + 3)
    factor(x^2-2)           = x² − 2
    factor(x^3-8)           = (x − 2) · (x² + 2 · x + 4)
    factor(x^4-1)           = (x − 1) · (x + 1) · (x² + 1)
    factor(x^2-y^2)         = (x − y) · (x + y)
    factor(2a^2-4a*b+2b^2)  = 2 · (a − b)²
    factor(x^2/4-1)         = (1 / 4) · (x − 2) · (x + 2)

``x² − 2`` stays as it is: its roots ±√2 are not rational, so it has no
factors with rational coefficients.

A constant in front takes the common factor of the coefficients and the
sign, so each factor has integer coefficients without a common factor and
a positive first coefficient. Repeated factors get an exponent. The
factors come by degree, and then by their coefficients.

Polynomials can have any number of variables, with any names that
SpeedCrunch accepts, such as ``t``, ``R`` or ``α``. The coefficients must
be rational: ``i``, ``j``, ``π`` and ``e`` are constants, not variables,
and polynomials with these coefficients are not supported. The division by
a polynomial is allowed when it leaves no remainder, as in
``factor((x^2-1)/(x-1)) = x + 1``.

**Domain.** The optional domain ``Q`` names the rational numbers. Only
``Q`` is available, and it is also the default. Domain names are uppercase
letters, and they only count as a domain in this argument, so ``Q`` and
``R`` can still be variables.

**Variable.** A name in the second argument chooses the variable. It comes
first in the result, and its leading coefficient is positive::

    factor(y-x)        = −(x − y)
    factor(y-x; y)     = y − x
    factor(R^2-4; R; Q) = (R − 2) · (R + 2)

With two arguments, ``Q`` is the domain. Use three arguments to factor a
polynomial in a variable named ``Q``.

**Names with values.** As in other calculations, a name that holds a value
stands for that value. Only names without a value are variables. The named
variable is the exception: it stays a variable even when it has a value::

    x = 3
    factor(x^2-1)      = 2³
    factor(x^2-1; x)   = (x − 1) · (x + 1)

``ans`` and the parameters of a user function work the same way. A name
that holds a symbolic result, such as a factorization or a derivative,
stands for that expression, so ``factor(ans)`` gives the same factors again.
Unlike in :func:`diff`, names keep their values here, because a
factorization does not need a variable to work on.

The result is symbolic, like a derivative: numeric operations need a
numeric value, so ``factor(x^2-1) + 1`` gives an error.

**Methods and limits.** SpeedCrunch removes common factors and repeated
factors first. It factors one-variable polynomials modulo a prime, lifts
the factors with Hensel's method and combines them (Zassenhaus' method). It
factors polynomials in more variables by setting all but one variable to
small integers, lifting the factors as power series, and checking every
combination by exact division. All arithmetic is exact, and each factor is
proven irreducible. When the time limit of 30 seconds ends first, a comment
line says that some factors are not proven irreducible. Degrees up to 2000
in each variable and up to 20000 terms are accepted; large inputs with many
factors modulo every prime can take long.

A factorization that takes more than a moment shows a dialog with a
**Cancel** button. Live results show "too slow" instead of a partial
factorization.
