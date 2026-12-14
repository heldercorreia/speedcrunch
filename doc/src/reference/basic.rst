.. meta::
   :description: Look up SpeedCrunch functions for roots, logarithms, trigonometry, complex numbers, lists, matrices, dates and chemistry, with syntax and examples.

Basic Math Functions
====================

General
-------

.. function:: abs(x)

    Return the absolute value of ``x``, commonly written as \|x\|. When given a real number, it returns a non-negative real value. When given a complex number, it returns the modulus of the number.

    The argument can have a dimension.

    Example::

        abs(-3 meter)
        = 3 meter

        abs(4 + 3j)
        = 5

.. function:: sqrt(x)

    Return the square root of ``x``. Any complex number may be specified, yielding the complex root in the upper half plane.

    Alias: ``√(x)``.

    .. versionadded:: 1.0

    The argument may have a dimension.

.. function:: cbrt(x)

    Compute the third (cubic) root of ``x``. Negative real numbers yield a negative real cubic root::

        cbrt(-27)
        = -3

    This function accepts any complex input. The result will generally be the first complex root, i.e. the one with a phase between 0 and π/3. Real negative arguments however will still yield a real (negative) result. Use ``x^(1/3)`` to get the first complex root.

    .. versionadded:: 1.0

    .. versionchanged:: 1.2
        Removed the ``∛(x)`` alias. A typed or pasted ``∛`` still works, and results
        show ``cbrt``.

.. function:: root(n; x)

    Return the nth root of ``x``. Put the root index ``n`` first, followed by
    the value ``x``, as with the base and value in :func:`log`. The index must
    be a positive, dimensionless integer.

    For real inputs, return the real root whenever one exists. Negative real
    inputs with an odd index return a negative real root, as with :func:`cbrt`.
    Negative real inputs with an even index and non-real complex inputs return
    the principal complex root.

    Example::

        root(5; 32)
        = 2

        root(5; -32)
        = -2

        root(2; -16)
        = 4i

    The argument ``x`` may have a dimension. Its unit exponents are divided
    by ``n``. For dimensioned inputs, ``n`` must not exceed 2147483647::

        root(5; 32 [m^5])
        = 2 metre

    ``root(1; x)`` returns ``x`` unchanged. A zero, negative, fractional or
    complex index is rejected.

    Unlike ``x^(1/n)``, this function keeps odd roots of negative real inputs
    real even when complex numbers are enabled.

    .. seealso::
       | :func:`sqrt` (square root), :func:`cbrt` (cube root)

    .. versionadded:: 1.1

.. function:: rule3(a; b; c)

    Calculates the fourth quantity in a direct proportional relationship.
    If ``a`` corresponds to ``b``, the value for ``c`` is ``b*c/a``.
    Use real values and keep ``a`` nonzero. The first and third arguments must
    have the same dimensions. SpeedCrunch converts compatible units and keeps
    the dimensions of ``b``.

    If 100 grams of food have 250 kilocalories, 350 grams have 875 kilocalories.
    The units of ``a`` and ``c`` can differ, as in the second example.

    ::

        rule3(100[g]; 250[kcal]; 350[g]) = 875[kcal]
        rule3(1[kg]; 20; 250[g])        = 5

    In Rational notation, ``rule3(3; 7; 5)`` shows ``35/3``.

    If ``b`` is in Celsius or Fahrenheit, SpeedCrunch shows an error unless
    ``c`` and ``a`` are equal: these scales do not start at absolute zero,
    so ``rule3(2; 10[°C]; 6)`` could mean ``30[°C]`` or three times
    ``283.15[K]``. Convert ``b`` to kelvins first to scale an absolute
    temperature. Enter a temperature difference directly in kelvins. If
    ``a`` and ``c`` are temperatures, SpeedCrunch uses their values in
    kelvins for the ratio.

    For inverse proportionality, swap the first and third arguments. If 4
    workers take 6 hours at the same rate, 8 workers take 3 hours.

    ::

        rule3(8; 6[h]; 4) = 3[h]

    .. versionadded:: 1.3

.. function:: exp(x)

    Compute the natural exponential function.

    The argument must be dimensionless.

    .. seealso::
       | :func:`ln` (natural logarithm)

.. function:: ln(x)

    Compute the natural logarithm.

    Any non-zero number may be given. The result will be the principal value. The branch cut runs across the negative real axis. Nevertheless, in SpeedCrunch :func:`ln` is defined for negative real numbers as *ln(-x) = ln(\|x\|)) + πj*, extending the branch from the *upper* half-plane.

.. function:: log2(x)

    Compute the binary logarithm. The same complex-number rules apply as for :func:`ln`.

.. function:: log10(x)

    Compute the decimal logarithm. The same complex-number rules apply as for :func:`ln`.

.. function:: log(n; x)

    Compute the logarithm of base ``n``. The same complex-number rules apply as for :func:`ln`.

.. function:: numval(x)

    Return the numerical value of quantity ``x``.

    For unitless values, this returns the value unchanged. For quantities with
    units, it returns the numerical value in the unit you typed, such as
    ``km`` or ``kW``. A new unit built from two units, such as ``km/s``, uses
    SI/base units, and a sum uses the coarsest unit of its operands.

    If ``x`` includes an explicit conversion target (``-> [unit]``), it returns
    the numerical value in that target unit.

    A prefix that SpeedCrunch picks only to make a result easier to read is
    never used: ``2000 [W]`` shows as ``2 kW``, but its numerical value stays
    ``2000``.

    Example::

        numval(3)
        = 3

        numval(3 [m/s])
        = 3

        numval(3 [km/s])
        = 3000

        numval(3 [km/s] -> [cm/s])
        = 300000

        numval(2000 [W])
        = 2000

        numval(2 [kW])
        = 2

        numval(0.5 [km])
        = 0.5

.. function:: datetime(unix_timestamp [; offset])

    .. versionadded:: 1.0

    Convert a Unix timestamp (seconds since 1970-01-01 00:00:00 UTC) into a
    numeric date/time value formatted as ``YYYYMMDD.HHMMSS``.

    If ``offset`` is omitted, the timestamp is converted using the local system
    timezone. If ``offset`` is provided, it is interpreted as hours offset to
    GMT/UTC (fractional offsets are supported), and conversion is performed in
    UTC after applying that offset.

    This function is the inverse of :func:`epoch` when using the same ``offset``.

    Example::

        datetime(1514761200; 1)
        = 20180101.000000

        datetime(1551464695; -3.5)
        = 20190301.145455

.. function:: epoch(yyyymmdd.hhmmss [; offset])

    .. versionadded:: 1.0

    Convert a numeric date/time value in ``YYYYMMDD.HHMMSS`` format to a Unix
    timestamp (seconds since 1970-01-01 00:00:00 UTC).

    If ``offset`` is omitted, the value is interpreted in the local system
    timezone. If ``offset`` is provided, it is interpreted as hours offset to
    GMT/UTC (fractional offsets are supported).

    This function is the inverse of :func:`datetime` when using the same ``offset``.

    Example::

        epoch(20180101.000000; 1)
        = 1514761200

        epoch(20190301.145455; -3.5)
        = 1551464695

.. function:: molmass(formula)

    Compute the molar mass of a chemical formula and return the result with
    dimension ``g/mol``.

    The ``formula`` argument is case-sensitive and supports either plain digits
    (for example ``C6H12O6``) or subscript digits (for example ``C₆H₁₂O₆``).
    Parsing fails for invalid formulas.

    Advanced chemical notation is not supported yet. For example, grouped or
    hydrated formulas such as ``K4[Fe(CN)6]·3H2O`` currently fail to parse.

    The element table follows the official IUPAC CIAAW 2021 abridged standard
    atomic weights.

    Example::

        molmass(C6H12O6)
        = 180.156 g/mol

.. function:: mass(mol; formula)

    Compute the mass of a substance amount and return the result with dimension
    ``g``.

    This function reuses :func:`molmass` internally and is equivalent to:
    ``mol * molmass(formula)``.

    The ``formula`` argument follows the same parsing rules as :func:`molmass`.

    Example::

        mass(1; C6H12O6)
        = 180.156 g

.. function:: molarity(n; V)

    Compute molarity as amount of substance divided by solution volume and
    return the result with dimension ``mol/L``.

    This function is equivalent to: ``n / V``.

    If ``n`` or ``V`` is dimensionless, SpeedCrunch interprets them as ``mol``
    and ``L``, respectively.

    Example::

        molarity(0.50; 1.00)
        = 0.5 mol/L

Lists and Matrices
------------------

.. versionadded:: 1.0

Lists are written with braces and semicolon-separated elements. Matrices are
written as a list of row lists. Only one-dimensional lists and two-dimensional
matrices are supported::

    mylist = {1; 2; 3; 4; 5}
    mat = {{1; 2; 3}; {4; 5; 6}}

The function-style notation ``list(...)`` is also accepted on input, for
example ``list(1; 2; 3)`` is equivalent to ``{1; 2; 3}``.

List and matrix results use the same spacing, for example ``{1; 2; 3}`` and
``{{1; 2}; {3; 4}}``.

List and matrix elements must be dimensionless. Units cannot be attached to
individual elements or to a list or matrix as a whole.

Supported arithmetic operations are addition and subtraction between
same-shaped lists or matrices, multiplication by a scalar on either side,
division by a scalar on the right-hand side, and matrix multiplication for
compatible matrices. In matrix multiplication, a list can be used as a row
vector on the left when the right operand is a matrix. A list can also be used
as a row vector on the right when the left operand is a one-column matrix.
List-by-list multiplication is not supported. Matrix products with a single
result element return that scalar directly. Scalar addition/subtraction, scalar
divided by a list or matrix, elementwise multiplication, and elementwise
division are not supported::

    {1; 2; 3} + {4; 5; 6}
    = {5; 7; 9}

    2 * {{1; 2}; {3; 4}}
    = {{2; 4}; {6; 8}}

    {1; 2; 3} / 2
    = {0.5; 1; 1.5}

    {{1; 2}; {3; 4}} * {{5; 6}; {7; 8}}
    = {{19; 22}; {43; 50}}

    {1; 2; 3} * {{1}; {2}; {3}}
    = 14

    {{1}; {2}; {3}} * {4; 5; 6}
    = {{4; 5; 6}; {8; 10; 12}; {12; 15; 18}}

Functions of one value accept a list or matrix and apply to each element. The
result has the same shape. This covers the arithmetic, rounding, exponential,
logarithmic, trigonometric, hyperbolic, angle conversion, special, complex
number, number format, base conversion, bitwise and IEEE 754 functions of one
value. Any other arguments, like the precision of :func:`round`, apply to every
element. If one element gives an error, the whole call fails::

    sqrt({1; 4; 9})
    = {1; 2; 3}

    round({1.25; 3.14159}; 1)
    = {1.3; 3.1}

    hex({{255; 16}})
    = {{0xFF; 0x10}}

The aggregation and statistics functions :func:`count`, :func:`sum`,
:func:`prod`, :func:`min`, :func:`max`, :func:`average`, :func:`mean`, :func:`median`,
:func:`varp`, :func:`vars`, :func:`stdevp`, and :func:`stdevs` accept a list or
matrix as a single argument. Matrix inputs are flattened for these scalar
statistics. The ``p`` variants use population normalization (``n``); the ``s``
variants use sample normalization (``n-1``).

:func:`covp`, :func:`covs`, :func:`corrp`, and :func:`corrs` treat matrices
column-wise: rows are observations and columns are variables.

.. function:: dot(list1; list2)

    .. versionadded:: 1.0

    Return the dot product of two equal-length lists.

.. function:: cross(list1; list2)

    .. versionadded:: 1.0

    Return the cross product of two three-element lists.

.. function:: norm(list-or-matrix)

    .. versionadded:: 1.0

    Return the Euclidean norm of a list, or the Frobenius norm of a matrix.

.. function:: transpose(matrix)

    .. versionadded:: 1.0

    Return the transposed matrix.

.. function:: det(matrix)

    .. versionadded:: 1.0

    Return the determinant of a square matrix.

.. function:: inv(matrix)

    .. versionadded:: 1.0

    Return the inverse of a square matrix.

.. function:: trace(matrix)

    .. versionadded:: 1.0

    Return the sum of the diagonal of a square matrix.

.. function:: rank(matrix)

    .. versionadded:: 1.0

    Return the matrix rank.

.. function:: covp(matrix)

    .. versionadded:: 1.0

    Return the population covariance matrix. Rows are observations and columns
    are variables. This uses population normalization (``n``).

.. function:: covs(matrix)

    .. versionadded:: 1.0

    Return the sample covariance matrix. Rows are observations and columns are
    variables. This uses sample normalization (``n-1``).

.. function:: corrp(matrix)

    .. versionadded:: 1.0

    Return the population Pearson correlation matrix. Rows are observations and
    columns are variables. This is derived from :func:`covp`.

.. function:: corrs(matrix)

    .. versionadded:: 1.0

    Return the sample Pearson correlation matrix. Rows are observations and
    columns are variables. This is derived from :func:`covs`.

.. function:: flatten(matrix)

    .. versionadded:: 1.0

    Return all matrix elements as a single list in row-major order.

.. function:: rows(matrix)

    .. versionadded:: 1.0

    Return the row count.

.. function:: cols(matrix)

    .. versionadded:: 1.0

    Return the column count.

.. function:: shape(list-or-matrix)

    .. versionadded:: 1.0

    Return ``{n}`` for a list and ``{rows; cols}`` for a matrix.


.. _trigonometric:

Trigonometric & Inverse Trigonometric
-------------------------------------

For direct trigonometric input (:func:`sin`, :func:`cos`, :func:`tan`,
:func:`cot`, :func:`sec`, :func:`csc`), explicit angle units
(``rad``, ``degree``, ``gradian``/``grad``/``gon``, ``turn``, ``arcminute``,
``arcsecond``) override the global angle mode. Unitless values follow the
current angle mode.

In *degrees*, *gradians*, or *turns* modes, SpeedCrunch removes whole
quarter turns from the argument without rounding before it computes the
function. Arguments of any size keep all their digits, as in
``sin(1e100) = -sin(80)`` in degrees, and multiples of a quarter turn give
exact results: ``sin(180) = 0``, while ``tan(90)`` gives a division by zero
error. An argument with an explicit angle unit counts in that unit, such as
``sin(1e76[deg])`` in degrees mode. An explicit unit that differs from the
angle mode is converted when SpeedCrunch reads it. The conversion is exact
between degrees, gradians, turns, arcminutes, and arcseconds, as long as
the result is a terminating decimal, as in ``1[gon] = 0.9`` degrees. A
conversion to or from radians involves π and keeps the working precision
relative to the size of the angle, so ``sin(1e76[deg])`` in radians mode
has only a few correct digits.

In *radians* mode, the periodicity is used up to about
\|x\|<10\ :sup:`77`. Larger real arguments give an error, because
π is only known to a limited number of digits.

.. function:: sin(x)

    Returns the sine of ``x``. The behavior depends on both the angle mode setting and on whether complex numbers are enabled.

    In *degrees*, *gradians*, or *turns* modes, the argument is assumed to be expressed in such that :func:`sin` is periodic with a period of 360 degrees, 400 gradians, or 1 turn, respectively: *sin(x) = sin(x+360)*, *sin(x) = sin(x+400)*, or *sin(x) = sin(x+1)*. Complex arguments are allowed only in *radians* mode, regardless of the corresponding setting.

    When *radians* are set as the angle mode, :func:`sin` will be 2π-periodic. The argument may be complex.

    For real arguments beyond approx. \|x\|>10\ :sup:`77` in *radians* mode, SpeedCrunch no longer recognizes the periodicity of the function and issues an error. The other angle modes have no such limit.

    The argument of :func:`sin` must be dimensionless.

    The inverse function is :func:`arcsin`.

    .. seealso::
        | :func:`cos`
        | :func:`tan`
        | :func:`cot`
        | :func:`arcsin`

.. function:: cos(x)

    Returns the cosine of ``x``. The behavior depends on both the angle mode setting and on whether complex numbers are enabled.

    In *degrees*, *gradians*, or *turns* modes, the argument is assumed to be expressed in such that :func:`cos` is periodic with a period of 360 degrees, 400 gradians, or 1 turn, respectively: *cos(x) = cos(x+360)*, *cos(x) = cos(x+400)*, or *cos(x) = cos(x+1)*. Complex arguments are allowed only in *radians* mode, regardless of the corresponding setting.

    When *radians* are set as the angle mode, :func:`cos` will be 2π-periodic. The argument may be complex.

    For real arguments beyond approx. \|x\|>10\ :sup:`77` in *radians* mode, SpeedCrunch no longer recognizes the periodicity of the function and issues an error. The other angle modes have no such limit.

    The argument of :func:`cos` must be dimensionless.

    The inverse function is :func:`arccos`.

    .. seealso::
        | :func:`sin`
        | :func:`tan`
        | :func:`cot`
        | :func:`sec`
        | :func:`arccos`

.. function:: cis(x)

    Return ``cos(x) + i·sin(x)``.

    Like :func:`sin` and :func:`cos`, explicit angle units
    (``rad``, ``degree``, ``gradian``/``grad``/``gon``, ``turn``,
    ``arcminute``, ``arcsecond``) override the global angle mode. Unitless
    values follow the current angle mode.

    Complex arguments are allowed only in *radians* mode. The argument must be
    dimensionless. As for :func:`sin` and :func:`cos`, real arguments from
    about 10\ :sup:`77` give an error in *radians* mode only.

    .. seealso::
        | :func:`sin`
        | :func:`cos`

.. function:: tan(x)

    Returns the tangent of ``x``. The behavior depends on both the angle mode setting and on whether complex numbers are enabled.

    In *degrees*, *gradians*, or *turns* modes, the argument is assumed to be expressed in such that :func:`tan` is periodic with a period of 360 degrees, 400 gradians, or 1 turn, respectively: *tan(x) = tan(x+360)*, *tan(x) = tan(x+400)*, or *tan(x) = tan(x+1)*. Complex arguments are allowed only in *radians* mode, regardless of the corresponding setting.

    When *radians* are set as the angle mode, :func:`tan` will be π-periodic. The argument may be complex.

    For real arguments beyond approx. \|x\|>10\ :sup:`77` in *radians* mode, SpeedCrunch no longer recognizes the periodicity of the function and issues an error. At the poles, such as ``tan(90)`` in degrees, it gives a division by zero error. In radians, π/2 is rounded, so ``tan(pi/2)`` gives an error for numerical instability.

    The argument of :func:`tan` must be dimensionless.

    The inverse function is :func:`arctan`.

    .. seealso::
        | :func:`cos`
        | :func:`sin`
        | :func:`cot`

.. function:: cot(x)

    Returns the cotangent of ``x``. The behavior depends on both the angle mode setting and on whether complex numbers are enabled.

    In *degrees*, *gradians*, or *turns* modes, the argument is assumed to be expressed in such that :func:`cot` is periodic with a period of 360 degrees, 400 gradians, or 1 turn, respectively: *cot(x) = cot(x+360)*, *cot(x) = cot(x+400)*, or *cot(x) = cot(x+1)*. Complex arguments are allowed only in *radians* mode, regardless of the corresponding setting.

    When *radians* are set as the angle mode, :func:`cot` will be π-periodic. The argument may be complex.

    For real arguments beyond approx. \|x\|>10\ :sup:`77` in *radians* mode, SpeedCrunch no longer recognizes the periodicity of the function and issues an error. At the poles, such as ``cot(0)`` or ``cot(180)`` in degrees, it gives a division by zero error.

    The argument of :func:`cot` must be dimensionless.

    .. seealso::
        | :func:`cos`
        | :func:`sin`
        | :func:`tan`

.. function:: sec(x)

    Returns the secant of ``x``, defined as the reciprocal cosine of ``x``: *sec(x) = 1/cos(x)*. The behavior depends on both the angle mode setting and on whether complex numbers are enabled.

    In *degrees*, *gradians*, or *turns* modes, the argument is assumed to be expressed in such that :func:`sec` is periodic with a period of 360 degrees, 400 gradians, or 1 turn, respectively: *sec(x) = sec(x+360)*, *sec(x) = sec(x+400)*, or *sec(x) = sec(x+1)*. Complex arguments are allowed only in *radians* mode, regardless of the corresponding setting.

    When *radians* are set as the angle mode, :func:`sec` will be 2π-periodic. The argument may be complex.

    For real arguments beyond approx. \|x\|>10\ :sup:`77` in *radians* mode, SpeedCrunch no longer recognizes the periodicity of the function and issues an error.

    The argument of :func:`sec` must be dimensionless.

.. function:: csc(x)

    Returns the cosecant of ``x``, defined as the reciprocal sine of ``x``: *csc(x) = 1/sin(x)*. The behavior depends on both the angle mode setting and on whether complex numbers are enabled.

    In *degrees*, *gradians*, or *turns* modes, the argument is assumed to be expressed in such that :func:`csc` is periodic with a period of 360 degrees, 400 gradians, or 1 turn, respectively: *csc(x) = csc(x+360)*, *csc(x) = csc(x+400)*, or *csc(x) = csc(x+1)*. Complex arguments are allowed only in *radians* mode, regardless of the corresponding setting.

    When *radians* are set as the angle mode, :func:`csc` will be 2π-periodic. The argument may be complex.

    For real arguments beyond approx. \|x\|>10\ :sup:`77` in *radians* mode, SpeedCrunch no longer recognizes the periodicity of the function and issues an error.

    The argument of :func:`csc` must be dimensionless.


.. function:: arccos(x)

    Returns the inverse cosine of ``x``, such that *cos(arccos(x)) = x*. The behavior of the function depends on the angle mode setting.

    In *degrees*, *gradians*, or *turns* modes, :func:`arccos` takes a real argument from *[-1, 1]*, and the return value is in the range *[0, 180]*, *[0, 200]*, or *[0, 0.5]*, respectively. Real arguments outside *[-1, 1]* and complex numbers are allowed only in *radians* mode.

    When *radians* are set as the angle mode, :func:`arccos` maps an element from *[-1, 1]* to a value in *[0, π]* and may take any argument from the complex plane. *arccos(-1) = π* and *arccos(1) = 0* match the real-valued results.

    The argument of :func:`arccos` must be dimensionless.

    The inverse function is :func:`cos`.

.. function:: arcsin(x)

    Returns the inverse sine of ``x``, such that *sin(arcsin(x)) = x*. The behavior of the function depends on the angle mode setting.

    In *degrees*, *gradians*, or *turns* modes, :func:`arcsin` takes a real argument from *[-1, 1]*, and the return value is in the range *[-90, 90]*, *[-100, 100]*, or *[-0.25, 0.25]*, respectively. Real arguments outside *[-1, 1]* and complex numbers are allowed only in *radians* mode.

    When *radians* are set as the angle mode, :func:`arcsin` maps an element from *[-1, 1]* to a value in *[-π/2, π/2]* and may take any argument from the complex plane. *arcsin(-1) = -π/2* and *arcsin(1) = π/2* match the real-valued results.

    The argument of :func:`arcsin` must be dimensionless.

    The inverse function is :func:`sin`.


.. function:: arctan(x)

    Returns the inverse tangent of ``x``, such that *tan(arctan(x)) = x*. The behavior of the function depends on the angle mode setting.

    In *degrees*, *gradians*, or *turns* modes, :func:`arctan` takes any real argument, and the return value is in the range *[-90, 90]*, *[-100, 100]*, or *[-0.25, 0.25]*, respectively. Complex numbers are allowed only in *radians* mode.

    When *radians* are set as the angle mode, :func:`arctan` maps a real number to a value in *[-π/2, π/2]* and may take any argument from the complex plane, except for *+j* and *-j*.

    The argument of :func:`arctan` must be dimensionless.

    The inverse function is :func:`tan`.

.. function:: arctan2(x, y)

    Returns the angle formed by the vector *(x, y)* and the X axis. If the point *(x, y)* lies in the first quadrant (i.e. both *x > 0* and *y > 0* are true), it is given by *arctan(y/x)*. However, the function handles vectors in other quadrants as well.

    The behavior of the function depends on the angle mode setting. In *degrees*, *gradians*, or *turns* modes, this function returns a value in the range *]-180, 180]*, *]-200, 200]*, or *]-0.5, 0.5]*, respectively. When *radians* are set as the angle mode, the return value lies in the range *]-π, π]*.

    Unlike :func:`arctan` this function only accepts real arguments.

    The argument values must be dimensionless.


Hyperbolic & Inverse Hyperbolic
-------------------------------

.. function:: sinh(x)

    Return the hyperbolic sine of ``x``. Any complex number may be used as the argument.

    The argument must be dimensionless. Real results stay in range for
    \|x\| up to about 1.2·10\ :sup:`9`. Larger arguments give an overflow
    error.

    The inverse function is :func:`arsinh`.


.. function:: cosh(x)

    Return the hyperbolic cosine of ``x``. Any complex number may be used as the argument.

    The argument must be dimensionless. As for :func:`sinh`, larger real
    arguments than about 1.2·10\ :sup:`9` give an overflow error.

    The inverse function is :func:`arcosh`.


.. function:: tanh(x)

    Return the hyperbolic tangent of ``x``. Any complex number may be used as the argument.

    The argument must be dimensionless.

    For sufficiently large positive or negative real arguments, the result rounds
    to ``1`` or ``-1``, respectively, without a range error.

    The inverse function is :func:`artanh`.


.. function:: arsinh(x)

    Compute the area hyperbolic sine of ``x``, the inverse function to :func:`sinh`. *arsinh(x)* is the only solution to *sinh(y) = x*.

    The function is defined for any complex ``z`` as *arsinh(z) = ln[z + (z* :sup:`2` *+1)* :sup:`1/2` *]*.

    The function only accepts dimensionless arguments.


.. function:: arcosh(x)

    Compute the area hyperbolic cosine of ``x``, the inverse function to :func:`cosh`. *arcosh(x)* is the positive solution to *cosh(y) = x*. Except for *x=1*, the second solution to this equation will be given by *-arcosh(x)*.

    The function is defined for any complex ``z`` as *arcosh(z) = ln[z + (z* :sup:`2` *-1)* :sup:`1/2` *]*. For a real ``x`` from -1 to 1, the result is the purely imaginary *i·arccos(x)*, which needs complex numbers to be enabled.

    The function only accepts dimensionless arguments.


.. function:: artanh(x)

    Compute the area hyperbolic tangent of ``x``, the inverse function to :func:`tanh`. *artanh(x)* is the only solution to *tanh(y) = x*.

    This function accepts any argument except for -1 and +1. In the complex plane, it is defined as *artanh(z) = 1/2 \* ln[(1+z)/(1-z)]*.

    The function only accepts dimensionless arguments.


Special
-------

.. function:: erf(x)

    Compute the error function, evaluated in ``x``. The error function is closely related to the Gaussian cumulative density function.

    Note that currently only real arguments are allowed. Furthermore, the function only accepts dimensionless arguments.

    For \|x\| above about 13.3, the result differs from 1 or -1 only beyond
    the 78 digits of the working precision, so it shows as exactly 1 or -1.

.. function:: erfc(x)

    Compute the complementary error function, evaluated in ``x``. The complementary error function is defined by ``erfc(x) = 1 - erf(x)``.

    Note that currently only real arguments are allowed. Furthermore, the function only accepts dimensionless arguments.

    Unlike ``1 - erf(x)``, :func:`erfc` keeps all its digits for large
    ``x``, where it falls like ``exp(-x^2)``. Results for ``x`` above about
    35150 are out of range and give an underflow error. For negative ``x``
    below about -13.3, the result shows as exactly 2.

.. function:: erfi(x)

    Compute the imaginary error function, evaluated in ``x``. It is defined by ``erfi(x) = -i*erf(i*x)``, and it grows like ``exp(x^2)``. Results for \|x\| above about 35150 are out of range and give an overflow error.

    Note that currently only real arguments are allowed. Furthermore, the function only accepts dimensionless arguments.

.. function:: eta(s)

    Evaluates the Dirichlet eta function, often written *η(s)*. It is the
    alternating series ``eta(s) = 1 - 1/2^s + 1/3^s - 1/4^s + ...``, and it
    is defined for every real and complex ``s``, also where the series
    diverges. It is related to the Riemann zeta function by
    ``eta(s) = (1 - 2^(1-s))*zeta(s)``, but unlike :func:`zeta` it has no
    pole: ``eta(1)`` is ``ln(2)``. Near ``s = 1`` and near the other zeros of
    ``1 - 2^(1-s)``, at ``s = 1 + 2*pi*i*k/ln(2)``, the result keeps its
    digits.

    At integers with a closed form, the result is exact, for example
    ``eta(2) = π²/12``, ``eta(-3) = -1/8``, and ``eta(-2) = 0``. See
    :func:`zeta` for how these are shown.

    The function only accepts dimensionless arguments.

.. function:: gamma(x)

    Evaluates the gamma function (frequently denoted by the Greek letter Γ). The gamma function is an analytic extension to the factorial operation which is defined on real numbers as well. The relation between factorial and the gamma function is given by *Γ(n) = (n - 1)!*.

    Note that currently only real arguments are allowed. Furthermore, the function only accepts dimensionless arguments.

    The function is undefined at zero and the negative integers, which give
    an error. Results are out of range for ``x`` above about 7.2·10\ :sup:`7`,
    which gives an overflow error, and for negative ``x`` below about
    -7.2·10\ :sup:`7`, which gives an underflow error. Use :func:`lngamma`
    for larger arguments.

    The computation of the factorial operation is in fact implemented via :func:`gamma`. This means that in SpeedCrunch, factorials of non-integer numbers are allowed.

.. function:: lngamma(x)

    Computes ``ln(abs(gamma(x)))``. As the gamma function grows extremely quickly, it is sometimes easier to work with its logarithm instead. :func:`lngamma` allows much larger arguments that would otherwise overflow :func:`gamma`.

    Note that currently only real arguments are allowed. Furthermore, the function only accepts dimensionless arguments.

.. function:: zeta(s)

    Evaluates the Riemann zeta function, often written *ζ(s)*. For a real
    part of ``s`` above 1, it is the sum ``zeta(s) = 1 + 1/2^s + 1/3^s + ...``,
    and it extends to every other real and complex ``s`` except ``s = 1``,
    where it has a pole and gives a division by zero error. Close to the pole,
    ``zeta(s)`` behaves like *1/(s-1)*. The function is zero at the negative
    even integers, and its other zeros lie in the strip where the real part of
    ``s`` is from 0 to 1.

    At integers with a closed form, the result is exact:

    * the positive even integers give a rational multiple of a power of π,
      such as ``zeta(2) = π²/6`` and ``zeta(4) = π⁴/90``,
    * ``zeta(0) = -1/2``, the negative odd integers give fractions, such as
      ``zeta(-1) = -1/12`` and ``zeta(-3) = 1/120``,
    * the negative even integers give exactly 0.

    These values come from the Bernoulli numbers. An exact result shows its
    closed form on a line of its own above the decimal value, and a fraction
    shows in the *Rational* result format. Closed forms with more digits than
    a result shows, and further arithmetic on an exact result, give decimal
    values. The positive odd integers, such as ``zeta(3)``, have no known
    closed form.

    All results use the full working precision. The cost grows with the
    imaginary part of ``s``: arguments with an imaginary part above about
    10\ :sup:`5` give an error because the calculation would take too long.
    For a real part of ``s`` above about 10\ :sup:`10`, the result is 1. For
    large negative real parts, the result quickly grows beyond the number
    range and gives an overflow error.

    The function only accepts dimensionless arguments.


Complex Numbers
---------------

The complex-form functions in this section format one result in a specific
complex representation. They override the global
:menuselection:`Settings... --> Results --> Complex Numbers --> Complex form` setting for
that result only.

Complex numbers can also be entered in phasor notation as ``r ∠ θ``. This is
equivalent to ``r * cis(θ)``: the left operand is the magnitude, and the right
operand is the phase angle. Unitless phases follow the global angle mode, while
explicit angle units override it.

When the angle mode is *radians*, complex forms display simple phase multiples
of ``pi`` symbolically, for example ``cis(pi / 2)``, ``exp(i · pi / 2)``, or
``1 ∠ (pi / 2)``. Other angle modes display numeric phase values; exponential
form continues to use radians.

.. function:: real(x)
              re(x)

    Return the real part of a complex number ``x``.

    The argument may have a dimension. The Expression Preview and the
    MathML, LaTeX and PDF exports show both names as an upright Re.

.. function:: imag(x)
              im(x)

    Return the imaginary part of a complex number ``x``.

    The argument may have a dimension. The Expression Preview and the
    MathML, LaTeX and PDF exports show both names as an upright Im.

.. function:: conj(x)

    .. versionadded:: 1.0

    Return the complex conjugate of a complex number ``x``.

    This function accepts any real or complex input.

.. function:: phase(x)

    Returns the phase (angle) of a complex number ``x``. The unit of the angle corresponds to the current angle mode.

    The argument may have a dimension.

    .. seealso::
       | :func:`abs` (absolute value)

.. function:: rectform(x)

    Format the complex number ``x`` in rectangular form, i.e. the form
    *a + b u*, where ``u`` is the currently selected imaginary-unit symbol
    (``i`` or ``j``).

    This corresponds to
    :menuselection:`Settings... --> Results --> Complex Numbers --> Complex form --> Rectangular`.

.. function:: trigform(x)

    Format the complex number ``x`` in trigonometric form, shown as
    *r(cos ɸ + u sin ɸ)*, where ``u`` is the selected imaginary-unit symbol
    (``i`` or ``j``). The angle ɸ follows the global angle mode.

    This corresponds to
    :menuselection:`Settings... --> Results --> Complex Numbers --> Complex form --> Trigonometric`.

.. function:: expform(x)

    Format the complex number ``x`` in exponential form, shown as
    *r e* :sup:`uɸ`, where ``u`` is the selected imaginary-unit symbol
    (``i`` or ``j``), and ɸ is in radians.

    This corresponds to
    :menuselection:`Settings... --> Results --> Complex Numbers --> Complex form --> Exponential`.

.. function:: cisform(x)

    Format the complex number ``x`` in cis form, shown as *r cis(ɸ)*. The
    angle ɸ follows the global angle mode.

    This corresponds to
    :menuselection:`Settings... --> Results --> Complex Numbers --> Complex form --> Cis`.

.. function:: phasorform(x)

    Format the complex number ``x`` in phasor form, shown as *r ∠ ɸ*. The
    angle ɸ follows the global angle mode.

    This output format is related to phasor input notation: ``r ∠ θ`` enters a
    complex number from magnitude ``r`` and phase ``θ``.

    This corresponds to
    :menuselection:`Settings... --> Results --> Complex Numbers --> Complex form --> Phasor`.


Various
-------

.. function:: sgn(x)

    For *x >= 0*, return +1. For *x < 0*, return -1.

.. function:: radians(x)

    Convert the angle ``x`` into radians. Independently of the angle mode setting, this function will assume that ``x`` is given in degrees and return ``pi*x/180``.

    The function accepts real arguments that are either dimensionless (interpreted
    as degrees) or explicitly tagged with an angle unit in ``[]`` (for example
    ``[rad]``, ``[degree]``, ``[gradian]``, ``[turn]``, ``[arcminute]``,
    ``[arcsecond]``).

    With explicit unit blocks, the equivalent conversion is ``x[deg] -> [rad]``.

.. function:: degrees(x)

    Convert the angle ``x`` into degrees. Independently of the angle mode setting, this function will assume that ``x`` is given in radians and return ``180*x/pi``.

    The function accepts real arguments that are either dimensionless (interpreted
    as radians) or explicitly tagged with an angle unit in ``[]``.

    With explicit unit blocks, the equivalent conversion is ``x[rad] -> [deg]``.

.. function:: gradians(x)

    .. versionadded:: 1.0

    Convert the angle ``x`` into gradians. Independently of the angle mode setting, this function will assume that ``x`` is given in radians and return ``200*x/pi``.

    The function accepts real arguments that are either dimensionless (interpreted
    as radians) or explicitly tagged with an angle unit in ``[]``.

    With explicit unit blocks, the equivalent conversion is ``x[rad] -> [grad]``.

.. function:: turns(x)

    .. versionadded:: 1.0

    Convert the angle ``x`` into turns. Independently of the angle mode setting, this function will assume that ``x`` is given in radians and return ``x/(2*pi)``.

    The function accepts real arguments that are either dimensionless (interpreted
    as radians) or explicitly tagged with an angle unit in ``[]``.

    With explicit unit blocks, the equivalent conversion is ``x[rad] -> [turn]``.

.. function:: int(x)

    Returns the integer part of ``x``, effectively rounding it towards zero.

    The function only accepts real, dimensionless arguments.

.. function:: frac(x)

    Returns the fractional (non-integer) part of ``x``, given by ``frac(x) = x - int(x)``.

    The function only accepts real, dimensionless arguments.
