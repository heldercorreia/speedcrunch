.. meta::
   :description: Learn how to define variables, custom functions and units in SpeedCrunch, reuse calculation results, and convert between compatible units.

User-Defined Variables, Functions and Units
===========================================


.. _variables:

Variables
---------

When working on more sophisticated problems, you will likely find that you frequently need to access
results from previous computations. As we have already seen, you can simply recall results from the
result window. However, SpeedCrunch also offers another more powerful way: Variables. Variables allow
you to store and recall any value, by assigning it a name. Variables are defined using the :samp:`{variable}={value}` syntax::

    a = 5.123

You can attach a comment to the definition by appending ``?`` and text::

    a = 5.123 ? calibration value

This comment is displayed in the User Variables dock widget and in autocomplete suggestions.

Now you can access this value via the name ``a`` much like you would use a built-in constant like :const:`pi`.

Naturally, when assigning a value, the right-hand-side can be an arbitrarily complex expression::

    mass = 100+20
    = 120

    g = 9.81
    = 9.81

    weight = mass*g
    = 1177.2

    somethingelse = ln(sqrt(123) + ans)
    ≈ 7.08027102937165690787

As you see, using descriptive variable names can make the calculation history much more readable.


.. _user_functions:

User Functions
--------------
.. versionadded:: 0.12

Just as you can define your own variables, it is also possible to define your own functions. While SpeedCrunch comes with an extensive collection of built-in functions (:ref:`sc:functionindex`), defining
your own functions can be very useful when you find yourself repeating a similar computation over and over again.

Defining a custom function is similar to defining a variable::

    f(x) = 5*x+8

Function definitions can also include a trailing comment::

    f(x) = 5*x+8 ? affine transform

Like variable comments, this comment is shown in the Functions dock widget and in autocomplete suggestions.

You can now use the new function ``f`` just like any of the built-in ones::

    f(5)
    = 33

Functions with more arguments are possible as well; simply separate the parameters with a semicolon::

    f(x; y) = x*y + x

    f(2; 3)
    = 8



.. _units:

Units
-----
.. versionadded:: 0.12

SpeedCrunch includes a powerful system for units and unit conversions. It provides an extensive list of built-in units and easily allows you to define your own.

Square brackets attach units to the value on their left. See :ref:`bare-units`
for how to write units without brackets after a number or a parenthesized
expression.

.. code-block:: text

    5 [ft]
    = 1.524 [m]

If the left-hand side is parenthesized, the bracket applies to the whole parenthesized expression::

    (5+6)[ly]
    = 11 [ly]

For division written as ``a / b[U]``, the unit block stays with ``b`` when
the numerator already has a unit. This also applies when the numerator is a
variable or a function result::

    c = 299792458[m/s]
    c / 10[MHz]
    = 29.9792458 m

    299792458[m/s] / 10[MHz]
    = 29.9792458 m

With a scalar numerator, the trailing unit block applies to the quotient.
For example, ``1 / 4[lb]`` means ``(1 / 4)[lb]``, giving ``0.25 lb``.
A variable holding ``1`` follows the same rule.

Use parentheses to make either grouping explicit. ``a / (b[U])`` always
divides by the quantity ``b[U]``, while ``(a / b)[U]`` always applies the
unit block to the quotient.

To raise a quantity to a power, put the value and its unit inside parentheses::

    (2[m])²
    = 4 m²

    (2[m])^(-2)
    = 0.25 m⁻²

The power applies to both the value and the unit. Parentheses also let you
raise a compound expression to a power, such as ``(2[m]/1[m])^(-2) = 0.25``.
Input such as ``2[m]^2`` is rejected because it is ambiguous. Use ``(2[m])^2``
to square the whole quantity, or ``2[m^2]`` to enter two square metres.

By default SpeedCrunch converts the quantity into SI units::

    60[mi/h]
    = 26.8224 [m⋅s⁻¹]

Use ``->``, ``→``, or ``in`` to convert a value to a different unit.

.. code-block:: text

    50[yd] + 2[ft] in [cm]
    = 4632.96 [cm]

    10[kn] -> [km/h]
    = 18.52 [km/h]

Displayed value-unit formatting uses a narrow no-break space (U+202F) between
the numeric value and the unit block, for example ``1.23 [m]``. Input
accepts unit attachment with or without that separator (for example both
``1[m]`` and ``1 [m]``).

Result lines show values with units without brackets, as in ``1.23 m``.
The interpreted expression also keeps bare units unbracketed. For example,
``(2+3)ug`` is shown as ``(2 + 3) µg``. Brackets stay visible where you
entered them, as in ``→ [m]``. When you insert a result back into the
editor, for example by double-clicking it, SpeedCrunch uses bracketed units.

Use the spelling shown in the built-in units list. Unit names are case-sensitive
and stay the same in every interface language. Write SI prefixes together with
the unit, as in ``cm`` or ``centimetre``.
For astronomical distances, ``pc`` supports positive SI-prefixed forms such as ``kpc`` and ``Mpc``.

Information units (bit/byte)
----------------------------

For the information dimension, SpeedCrunch supports both ``bit`` (short form ``b``)
and ``byte`` (short form ``B``).

Prefixes
^^^^^^^^

Positive SI prefixes are accepted for both families (for example ``kB``, ``MB``,
``kb``, ``Mb``), while negative SI prefixes are rejected.

Family mixing rules
^^^^^^^^^^^^^^^^^^^

When adding/subtracting information quantities, SpeedCrunch does not implicitly mix
bit-family and byte-family values. Use an explicit conversion if you want to switch
family::

    1[B] + 8[b]
    = error

    1[B] + (8[b] -> [B])
    = 2 [B]

Result unit selection
^^^^^^^^^^^^^^^^^^^^^

For sums, the result keeps the coarsest unit used in the expression, whatever
the size of the result::

    2[MB] + 3[PB] + 4[TB]
    = 3.004000002 [PB]

.. warning::

   Prefixes cannot be used on their own. Always attach them to a unit symbol.
   For instance, if you intend to express the unit 'newtons per centimeter', do not type ``[N / c m]``. Make the order explicit with ``[N / (cm)]``.

An important feature of SpeedCrunch's unit system is *dimensional checking*. Simply put, it prevents comparing apples and pears: if you try to convert ``[s]`` to ``[m]``, SpeedCrunch will complain, stating that the dimensions do not match. Indeed, the dimension of ``s`` is *time*, while ``m`` denotes a *length*, thus they cannot be compared, added, etc. When adding, multiplying, or otherwise manipulating units, SpeedCrunch will track the dimension and raise an error if it detects an invalid operation. For instance, if you type ``[m^2]``, the result will be a quantity with the dimension *length*\ :sup:`2` which can only be compared to other quantities with the same dimension. Currently, the available dimensions and their associated primitive units are:

* *Length*: ``m``
* *Mass*: ``kg``
* *Time*: ``s``
* *Electric current*: ``A``
* *Amount*: ``mol``
* *Luminous intensity*: ``cd``
* *Temperature*: ``K``
* *Information*: ``b``

Temperature conversions also support the affine scales ``degree_celsius`` (short form
``°C``) and ``degree_fahrenheit`` (short form ``°F``). The input aliases ``ºC``,
``˚C``, ``ºF`` and ``˚F`` are accepted and normalized to ``°C`` and ``°F``::

    77 [°F] -> [°C]
    = 25 [°C]

    25 [°C] -> [K]
    = 298.15 [K]

    298.15 [K] -> [°C]
    = 25 [°C]

    77 [°F] -> [°C]
    = 25 [°C]

A value in ``°C`` or ``°F`` is an absolute temperature. The difference of two such
values is a temperature difference, which SpeedCrunch shows in ``K``, also when the
scales are not the same. To move an absolute temperature up or down, add or subtract
a value in ``K``::

    50 [°C] - 10 [°C]
    = 40 [K]

    50 [°C] - 50 [°F]
    = 40 [K]

    20 [°C] + 5 [K]
    = 25 [°C]

    10 [°C] / (50 [°C] - 10 [°C])
    = 7.07875

The ``°C`` and ``°F`` scales do not start at absolute zero, so the sum of two such
values has no single meaning: ``5 [°C] + 3 [°C]`` could be 8 °C or 554.3 K. For the
same reason, a value in ``°C`` or ``°F`` cannot be multiplied or divided by a number
or a percentage. SpeedCrunch shows an error in these cases. To scale an absolute
temperature, convert it to ``K`` first. The functions ``mean``, ``average`` and
``median`` still work with these values, and give an absolute temperature::

    mean(5 [°C]; 3 [°C])
    = 4 [°C]

    mean(5 [°C]; 37.4 [°F])
    = 4 [°C]

    2 * (5 [°C] -> [K])
    = 556.3 [K]

A minus sign in front of a value in ``°C`` or ``°F`` is part of how the value is
written, so ``-(5 [°C])`` is -5 °C. Multiplying by -1 is still scaling, so
``-1 * 5 [°C]`` is an error.

A value in ``K`` does not remember where it came from. Added to or subtracted from a
value in ``°C`` or ``°F``, it counts as a temperature difference, also when it came
from converting an absolute temperature. In ``mean``, ``average``, ``median`` and
``geomean``, it counts as an absolute temperature. These functions show their result
on the scale of the first argument in ``°C`` or ``°F``. Functions that pick one of
the values, such as ``min``, ``max`` and ``median`` with an odd count, keep the unit
of that value::

    3 [°C] + (3 [°C] -> [K])
    = 279.15 [°C]

    median(5 [°C]; 37.4 [°F])
    = 4 [°C]

    average(5 [°C]; 10 [K])
    = -129.075 [°C]

In a product or a quotient with a unit, a value in ``°C`` or ``°F`` counts as its
absolute temperature in ``K``. Functions that round, such as ``round``, ``floor``,
``ceil``, ``trunc`` and ``roundeven``, work on the shown scale::

    5 [°C] * 3 [°C]
    = 76811.1225 [K²]

    5 [°C] * 2 [J/K]
    = 556.3 [J]

    round(5.4 [°C])
    = 5 [°C]

Defining a custom unit uses bracketed unit assignment::

    [earth_radius] = 6730[km]

    3.5[au] in [earth_radius]
    ≈ 77799.78416790490341753343 [earth_radius]

Conversion targets can use units and numbers, including a grouped expression.

.. code-block:: text

    10[m] in (1[yd] + 2[ft])
    ≈ 6.56167979002624671916 (1 yd + 2 ft)

Use unit symbols by default (for example ``m``, ``s``, ``B``, ``b``). Full
built-in names are accepted as an alternative input form.

Built-in short forms include:

* Length/astronomy: ``au`` (``astronomical_unit``), ``ly`` (``lightyear``),
  ``ls`` (``lightsecond``), ``lmin`` (``lightminute``), ``pc`` (``parsec``),
  ``in`` (``inch``), ``ft`` (``foot``).
* Time: ``min`` (``minute``), ``h`` (``hour``), ``cy`` (``century``).
* Angle: ``deg`` (``degree``), ``gon`` (``gradian``).
* Information: ``b`` (``bit``), ``B`` (``byte``).
* Other common aliases: ``u``/``Da`` (``atomic_mass_unit``), ``nmi`` (``nautical_mile``).
* CGS: ``dyn`` (``dyne``), ``Ba`` (``barye``), ``P`` (``poise``),
  ``St`` (``stokes``), ``Gal`` (``galileo``), ``G`` (``gauss``),
  ``Mx`` (``maxwell``), ``Oe`` (``oersted``).

For units that allow prefixes, the same short forms can be used in prefixed
form as well (for example ``kpc``, ``Mpc``, ``MB``, ``kb``).
Common examples include ``mm``, ``cm``, ``km``, ``mg``, ``kg``, ``mV``,
``kW``, ``MeV``, ``dL`` and ``dl``.

SI-accepted mass unit ``t`` (full name ``tonne``) is available and equals
``1000[kg]``::

    1[t] -> [kg]
    = 1000 [kg]

    1000[kg] -> [t]
    = 1 [t]

.. _user_units:

User Units
----------

You can define your own unit identifiers using square brackets on the left-hand side::

    [two_cubic_metres] = 2[m^3]
    [ten_metres] = 10[m]
    [cm_s] = [cm/s]

User unit definitions can also include a trailing comment::

    [cm_s] = [cm/s] ? centimeters per second

Like user variables and functions, comments are shown in the corresponding dock widget and in autocomplete suggestions.

.. _deleting_user_definitions:

Deleting User Definitions
-------------------------

.. function:: del(name1; name2; ...)

    .. versionadded:: 1.3

    Deletes one or more user functions, user variables and user units::

        x = 5
        f(t) = 2*t
        [ten_metres] = 10[m]
        del(x; f; [ten_metres])

    The parentheses are optional. Without them, separate the names with spaces or semicolons,
    as in ``del x f ten_metres`` or ``del x; f``.

    ``del`` has no result. When it succeeds, nothing is added to the history and ``ans`` does not change.

    Give each name without arguments or a value. A unit name does not need square brackets.
    If a user variable and a user unit have the same name, ``del(name)`` gives an error.
    Write ``@name`` to delete the variable or ``[name]`` to delete the unit.

    ``del`` must be the whole expression. Expressions such as ``1 + del(x)`` or ``y = del(x)``
    give an error. If a name is not a user definition, SpeedCrunch shows an error and deletes
    nothing. Built-in names, such as ``pi`` or ``[m]``, cannot be deleted. Neither can global user
    definitions. Change those in :menuselection:`Settings... --> User Definitions`.


Some of the built-in functions are able to handle arguments with a dimension. Refer to the documentation of a particular function for more information.
