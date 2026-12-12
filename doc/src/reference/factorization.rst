.. meta::
   :description: Factorize integers into prime powers in SpeedCrunch.

Factorization
=============

.. function:: factorize(n)

    .. versionadded:: 1.3

    Splits a nonzero integer into powers of primes. You can also use
    ``factor()`` with the same arguments.

    Examples::

        factor(12)       = 2² × 3
        factor(360)      = 2³ × 3² × 5
        factor(1024)     = 2¹⁰
        factor(97)       = 97
        factor(-360)     = −1 × 2³ × 3² × 5
        factor(1)        = 1
        factor(-1)       = −1
        factor(2^128+1)  = 59649589127497217 × 5704689200685129054721

    The primes come in increasing order, and a prime that divides more
    than once gets an exponent. A negative integer starts with ``−1``.

    The argument can be any expression with an exact integer value, such
    as ``2^128+1``, ``20!``, ``1.2e3`` or ``0x1F4``. Names that hold a
    value, ``ans`` and the parameters of a user function stand for their
    values. SpeedCrunch calculates with every digit of the argument, so
    integers with up to 4096 bits (about 1233 digits) work, also beyond
    the precision of normal results.

    The result is a normal number. It shows its factors, and the display
    text is valid input, so you can copy it back into the editor. Any
    calculation with the result uses its value, as in
    ``factor(360) + 1 = 361``. ``factor(ans)`` gives the same factors
    again.

    Errors:

    - ``factor(0)``: zero has no prime factorization.
    - ``factor(3.5)``, ``factor(π)``: the value must be an integer.
    - ``factor(2+3i)``: complex numbers, so also Gaussian integers, are
      not factorized.
    - Units, and values that are not exact, such as ``sqrt(2)``, give an
      error.

    **Primes and proofs.** Every prime in the result is proven prime,
    unless a comment line says otherwise. Below 3.3·10²⁴ the Miller-Rabin
    test with fixed bases is a proof. For larger primes, SpeedCrunch
    looks for a Pocklington or Brillhart-Lehmer-Selfridge proof, which
    needs the factors of the prime minus one. When no proof is found in
    two seconds, the comment calls the factor a *probable prime*. Such a
    number passed the Baillie-PSW test, which no known composite number
    passes, but that is not a proof.

    **Limits.** SpeedCrunch finds small factors by trial division and
    larger ones with Pollard's rho method, Pollard's p−1 method and the
    elliptic curve method. Factors with up to about 20 digits are usually
    found within a few seconds. When the time limit of 30 seconds ends
    first, the result keeps the unsplit part and a comment line says the
    factorization is incomplete. A part that is not split is never called
    prime. Two large primes of similar size, such as in a 60-digit product
    of two 30-digit primes, are usually out of reach.

    A factorization that takes more than a moment shows a dialog with a
    **Cancel** button. Live results show "too slow" instead of a partial
    factorization.
