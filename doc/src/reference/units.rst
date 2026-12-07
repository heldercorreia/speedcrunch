.. meta::
   :description: Convert units in SpeedCrunch, understand dimensional arithmetic and result formatting, and browse the built-in units for physics and engineering.

Units and Canonicalization
==========================

SpeedCrunch supports unit-aware arithmetic and conversions. Results are
dimensionally consistent and then formatted with readability-oriented
canonicalization rules.


.. _bare-units:

Bare Units
----------

.. versionadded:: 1.3

Write a unit after a number or a parenthesized expression. A space before the
unit is optional. For example, ``1cm + 3 mm`` gives ``13 mm``, and both
``(2+3)mg`` and ``(2+3) mg`` give ``5 mg``. SpeedCrunch reads the full
number and unit name. For example, ``1e3m`` means ``1e3[m]``.

* Use a space or ``*`` between unit factors. ``2m s`` and ``2m*s`` both mean
  ``2[m*s]``. ``2ms`` uses the single unit ``ms`` for milliseconds.
* Use ``/`` to divide units. Products and division bind from left to right.
  Both ``2kg/m s²`` and ``2kg/m*s²`` give ``2 kg·m⁻¹·s²``.
* Use parentheses to group units. ``2kg/(m·s²)`` means ``2[kg/(m·s²)]``,
  ``4 J/(kg K)`` means ``4[J/(kg K)]``, and ``10 (km/h)`` means
  ``10[km/h]``. A slash followed by a number or a group containing a
  quantity ends the unit suffix. ``60 km/h/2`` means ``60[km/h]/2``, and
  ``2m / (3s)`` means ``2[m] / (3[s])``.
* A power applies to the unit next to it. ``2m^2`` means ``2[m^2]``. To
  square the whole quantity, use ``(2m)^2``.

Unit symbols, aliases, and full names are case-sensitive. For example, ``2Pa``
uses pascals, ``2pA`` uses picoamperes, and ``2metre`` uses the full name for
meters. The same names work inside square brackets.

.. versionadded:: 1.3

   Built-in unit names accept US spellings such as ``meter``, ``kilometer``,
   and ``liter``. Most spelled-out names also accept plurals, including
   ``kilometres``, ``kilometers``, ``feet``, and ``square_inches``.
   Use them in calculations and conversion targets. For example,
   ``2 meters + 30 centimeters`` gives ``2.3 m``, and
   ``2 liters -> milliliters`` gives ``2000 mL``.
   The Units dock shows plural forms in the **Aliases** column.
   Autocomplete suggests the singular forms and symbols.

Assignments such as ``mg = 5`` define variables. When a bare unit name is
also a variable, SpeedCrunch checks which meaning works in the full
expression. If both meanings work, it highlights the name. After ``mg = 5``,
write ``3[mg]`` for three milligrams or ``3@mg`` for ``15``. A multiplication
sign before the first name also uses the variable. For example, ``2*m``
multiplies by the variable ``m``.

After ``mg = 34``, both ``2mg → [g]`` and ``2 mg → g`` give ``0.002 g``.
Only the unit meaning can convert to grams. If you set ``mg = 34[g]``
instead, both meanings can convert to grams and SpeedCrunch asks you to
choose one.

Each name in a compound suffix can be ambiguous. After ``h = 2``, write
``60 km/[h]`` or ``60[km/h]`` for 60 kilometers per hour. Write
``60 km/@h`` to divide 60 kilometers by the variable, giving 30 kilometers.

Conversion targets use units, even if a variable has the same name.
``5m -> cm`` gives ``500 cm`` after ``cm = 2``. In ``1in in km``, the
first ``in`` means inches and the second is the conversion operator.
``1in in in`` uses inches on both sides. After ``in = 5.7``, the source
still resolves to inches because the variable has no length unit.
``1[in] in in`` makes the source unit explicit. ``10*in in mm`` uses the
variable and gives a conversion error because the source has no length unit.


.. _unit-display-policy:

Display Policy
--------------

The formatter prefers meaningful derived units over full SI base expansion when
that improves readability. For example:

* ``[kg*m*s^(-2)]`` displays as ``[N]``
* ``[kg*m^2*s^(-2)]`` displays as ``[J]``
* ``[kg*m^(-1)*s^(-2)]`` displays as ``[Pa]``

A quotient that gives a current displays in amperes, with a readable prefix:

* ``12[V] / 4[ohm]`` displays as ``3[A]``
* ``1[W] / 2[V]`` displays as ``500[mA]``

When a result is already expressed in a useful derived form, it is preserved:

* ``12[J]`` stays ``12[J]`` (not ``12[N⋅m]``)
* ``2[J] + 3[J]`` displays as ``5[J]``
* ``2[W*h]`` displays as ``2[Wh]``, not in joules
* ``1[Btu]`` stays ``1[Btu]`` instead of being converted to joules
* ``1[in]`` stays ``1[in]`` instead of being converted to metres

SpeedCrunch also avoids forcing a semantic choice when dimensions are
equivalent but context differs. A common example is ``N⋅m``: it can represent
torque, while ``J`` typically represents energy. Without an explicit conversion
request, SpeedCrunch preserves authored intent rather than silently replacing one
with the other.

When negative exponents appear together with positive ones, SpeedCrunch may
render denominator form for readability:

* ``C⁴⋅m⁴⋅J⁻³`` may display as ``C⁴⋅m⁴ / J³``

.. _power-energy-units:

Watt Hours, Ampere Hours, Volt-amperes and Vars
-----------------------------------------------

``Wh`` (exactly 3600 J), ``Ah`` (exactly 3600 C), ``VA`` and ``var`` take
every decimal SI prefix, as in ``mAh``, ``MWh``, ``kVA`` and ``kvar``. The
existing ``kWh`` is the same unit as before, so its names and saved sessions
do not change.

* A product of watts and hours is in watt hours, and of amperes and hours in
  ampere hours, with the prefix of the W or A: ``12[W] * 2[h]`` is
  ``24 Wh``, ``2[kW] * 3[h]`` is ``6 kWh`` and ``2[A] * 3[h]`` is ``6 Ah``.
  This holds in every result unit mode. The long name ``hour`` stays in
  seconds, as ``minute`` does, so ``12[W] * 2[hour]`` is ``86400 W⋅s``.
* ``VA`` and ``var`` have the dimension and scale of watts, but they are
  other quantities. A result shows them only when they were used, and never
  turns them into ``W`` or into each other: ``(3[var])^2 / [var]`` is
  ``9 var``, and ``[VA] * [h]`` is ``1 VA⋅h``, not ``Wh``. ``12[V] * 2[A]``
  stays ``24 W``.
* A product or quotient with ``VA`` or ``var`` never simplifies only because
  the dimensions match. It keeps all its units: ``(3[var])^2 / [VA]`` is
  ``9 var²⋅VA⁻¹``, ``[kWh] / [kVA]`` is ``1 kWh⋅kVA⁻¹`` and ``[W] / [VA]``
  is ``1 W⋅VA⁻¹``. Only the same unit cancels, with any prefix: ``[VA] /
  [VA]`` is ``1`` and ``[kVA] / [VA]`` is ``1000``. Volt-amperes divided by
  volts give amperes, and divided by amperes give volts, with any prefixes:
  ``2[VA] / [V]`` is ``2 A`` and ``2[kVA] / [A]`` is ``2 kV``. Vars never
  take these two rules: ``2[var] / [A]`` is ``2 var⋅A⁻¹``. These rules hold
  in every result unit mode.
* Watts, volt-amperes and vars cannot be added to or subtracted from each
  other, with any prefixes, as ``1[kW] + 1[kVA]`` would mix two quantities.
  The same holds for ``Hz`` and ``Bq``, and for ``Gy`` and ``Sv``:
  ``1[kHz] + 1[kBq]`` and ``1[mGy] - 1[mSv]`` are errors, while ``1[Hz] +
  1[kHz]`` is ``1.001 kHz``. Use an explicit conversion, such as ``1[var] ->
  [W]`` or ``1[kVA] -> [kvar]``, to change from one to another.
* Automatic SI prefixes apply as for other units: ``2500[mAh]`` shows as
  ``2.5 Ah``, ``1500[Wh]`` as ``1.5 kWh`` and ``1000[VA]`` as ``1 kVA``.
* ``kWh`` is the one exception: it is a unit of its own and never takes
  another prefix automatically, so ``6000[kWh]`` and ``2000[kW] * 3[h]``
  show as ``6000 kWh``, and ``0.5[kWh]`` stays ``0.5 kWh``. This holds in
  every result unit mode and in saved sessions. Use a conversion such as
  ``6000[kWh] -> [MWh]`` to show another prefix.
* A user unit saved in an older session with one of these names, such as
  ``VA``, keeps its own definition and wins over the built-in unit in that
  session. A result converted to it, as ``1[kW] -> VA``, is never taken for
  the built-in unit, even when the user unit has exactly the same scale; a
  prefixed name such as ``kVA`` still means the built-in unit.

.. versionadded:: 1.2

Unit Notation
-------------

In :menuselection:`Settings... --> Results --> Units`, the
``Unit Notation`` setting has two display styles:

* ``Exponential (m·s⁻¹)`` (default): keeps products with signed exponents,
  such as ``kg⋅m²⋅s⁻³``.
* ``Fractional (m/s)``: moves negative exponents to the denominator when there
  is at least one positive exponent, such as ``kg⋅m² / s³``.

This is a display preference only; numeric values and dimensions are unchanged.

.. _result-units:

Result Units
------------

In :menuselection:`Settings... --> Results --> Units`, the
``Result units`` setting chooses the unit that results show:

* ``SI``: the unit used for calculations, as in earlier versions. For example,
  ``23324[km] / [h]`` shows as ``6478.89 m⋅s⁻¹``.
* ``As typed``: the units that you typed. ``23324[km] / [h]`` shows as
  ``23324 km⋅h⁻¹``, ``2[km] * 3[m]`` as ``6 km⋅m`` and ``2[h] * 3[min]`` as
  ``6 h⋅min``.
* ``As typed and SI`` (default): the units that you typed, with the SI form on the next
  line when it is a different unit. ``23324[km] / [h]`` shows
  ``23324 km⋅h⁻¹`` and then ``6478.89 m⋅s⁻¹``. Units that differ only in
  their prefixes need no second line: ``2[km] * 3[m]`` shows only
  ``6 km⋅m``, not also ``6000 m²``. The same holds for registered units:
  ``1[mi] / [h]`` shows only ``1 mi⋅h⁻¹``, as ``mph`` is the same unit. An
  explicit conversion target never gets a second line.

Copying a result copies the first form. Extra result lines, such as a
hexadecimal line, use the first form too, with their own notation. Exports
show the same lines as the history.

These rules apply to ``As typed`` and ``As typed and SI``:

* Units of the same kind cancel, whatever their order: ``60[km] / [h] *
  30[min]`` shows as ``30 km``, and ``[km] * [m] / [cm]`` as ``100 km``.
  Registered units such as kph, mph, kn, Wh and Ah are split only to cancel:
  ``36[kph] * 2[h]`` shows as ``72 km``.
* A unit that you did not type is never chosen: ``36[km] / [h]`` shows as
  ``36 km⋅h⁻¹``, never as ``36 kph``. Sexagesimal input such as ``12:34``
  shows as before in every mode, as its unit was not typed.
* Hertz cancels with seconds: ``2[Hz] * 3[s] * [kg]`` shows in ``kg``. Units
  with the same dimension but another meaning, such as ``Hz`` and ``Bq``,
  ``Gy`` and ``Sv``, or ``J`` and ``N⋅m``, never cancel each other.
* Some units win in every mode: an explicit conversion target such as
  ``-> [km/h]``, a kept name such as ``N⋅m`` or ``W⋅s``, an approved
  simplification such as ``A`` for ``[V] / [ohm]`` or ``V`` for ``[kΩ] *
  [mA]``, a unit that a function picks, such as ``mol/L``, and temperatures in
  °C or °F and angles.
* A unit typed only as SI units without a prefix shows as in ``SI``, with its
  named units and readable prefixes: ``0.1[m]`` shows as ``100 mm`` and
  ``1[J] / 1[W]`` as ``1 s``. A result made only of SI units with prefixes
  shows the named SI unit when there is one: ``6[mJ] / 2[W]`` shows as
  ``3 ms``.
* Automatic SI prefixes and the notation still apply after this. A single
  typed unit such as ``km`` can take another prefix when the number is too
  large or small; a unit made of several units keeps its prefixes.
* A typed unit of more than four units, or with an exponent past 9, shows as
  in ``SI``, and so do user units and powers that are not whole, such as
  ``(1[km])^0.5``.

The setting changes the display only: :func:`numval`, :func:`round` and later
calculations are the same in every mode.

.. versionadded:: 1.2

.. function:: si(x)

    .. versionadded:: 1.2

    Show ``x`` in SI units, whatever the ``Result units`` setting, without
    changing the setting. Units that are not SI units, such as ``mi``,
    ``kph``, ``h``, ``L``, ``Btu``, ``eV``, ``°C`` or ``°``, give way to the SI
    unit of the dimension, with named units such as ``J`` and ``Pa``::

        si(1[mi])
        = 1.609344 km

        si(36[kph])
        = 10 m⋅s⁻¹

        si(1[Btu])
        = 1.05505585262 kJ

    Rules:

    * SI units stay, also with a prefix or a kept name: ``si(2[N] * 3[m])``
      shows ``6 N⋅m``, never ``6 J``.
    * Readable prefixes follow the ``Automatically scale SI prefixes``
      setting. With it off, ``si(1[mi])`` shows ``1609.344 m``.
    * Plain numbers, and units with no SI unit, such as ``KiB``, do not
      change.
    * The value stays the same, but ``si`` works like a conversion to the
      SI unit: :func:`numval` gives the value in that unit, so
      ``numval(si(1[mi]))`` is ``1609.344``, and later steps build on it. A
      later conversion such as ``si(1[mi]) -> [ft]`` still wins.
    * Notations and the other format functions still apply, as in
      ``eng(si(1[mi]))``.


Authored Units
--------------

SpeedCrunch preserves authored units that carry practical or domain meaning.
This includes accepted metric units and many non-SI units, such as ``tonne``,
``hectare``, ``inch``, ``foot``, ``Btu``, ``eV``, ``Eh``, ``bar``, ``atm``,
``psi``, ``Torr``, ``mmHg``, ``hp``, ``kWh``, ``bit``, and ``byte``.

For example:

* ``[tonne]`` displays as ``1 tonne``
* ``[ha]`` displays as ``1 ha``
* ``[Eh]`` displays as ``1 Eh``
* ``[Btu]`` displays as ``1 Btu``

This preservation affects display only. Explicit conversion still converts to
the requested target:

* ``[tonne] -> [kg]``
* ``[Btu] -> [J]``
* ``[in] -> [cm]``

Time units are handled specially because they also participate in
sexagesimal/time display. Use an explicit conversion target when you want a
particular time unit display.

A unit you type is the unit SpeedCrunch uses for later calculations, such as
:func:`numval` and :func:`round`. ``0.5[km]`` shows as ``500 m``, but its
numerical value stays ``0.5``. A new unit built from two units, such as
``23324[km] / [h]``, uses SI units for calculations; see
:ref:`result-units` for how it is shown.

A whole power of a typed unit keeps that unit: ``(2[km])^2`` is ``4 km²`` and
``sqrt(4[km²])`` is ``2 km``. A whole power of a unit made of several units
raises each of them, in every result unit mode: ``(2[N] * 3[m])^2`` is
``36 N²⋅m²``, ``(2[W] * 3[s])^2`` is ``36 W²⋅s²`` and
``sqrt((1[W])^2 / (1[VA])^2)`` is ``1 W⋅VA⁻¹``. Other powers, such as
``(1[km])^0.5``, use SI units. A typed cubic length such as ``1000[cm³]``
stays in ``cm³``; use ``-> [mL]`` or ``-> [L]`` for litres.

A computed volume without a unit of its own shows in these units:

* below ``1 µL``: ``m³``
* from ``1 µL`` up to but not including ``1 m³``: litres with a prefix, as in
  ``0.5[m^3]``, which shows as ``500 L``
* from ``1 m³`` up to but not including ``1000 m³``: ``m³`` (never ``kL``)
* from ``1000 m³`` up to but not including ``10⁶ m³``: ``ML``
* from ``10⁶ m³``: ``m³``

When adding or subtracting compatible units, the result keeps the coarsest
unit of the operands, whatever the size of the result. An operand without a
unit counts as its SI unit. This keeps later calculations independent of the
result's size:

* ``0.001[km] + 300[m]`` shows as ``301 m``, but its numerical value is
  ``0.301`` and ``round(0.001[km] + 300[m])`` is ``0 km``
* ``0.00000001[t] + 3.2[kg] + 2342.7[g]`` displays as ``0.00554271 t``
* ``30[min] + 45[min]`` displays as ``75 min``, and ``0.5[h] + 20[min]`` as
  ``0.8333… h``

Use an explicit conversion, such as ``-> [kg]`` or ``-> [min]``, to work in
another unit. Sexagesimal expressions keep their dedicated sexagesimal display
behavior. Temperatures, angles and information units keep their own rules.

For units that support SI prefixes, SpeedCrunch also uses a best-fit
engineering prefix when the unprefixed unit would make the displayed number
unnecessarily large or small. The chosen prefix aims to keep the numeric part
in a readable range, typically from ``1`` up to but not including ``1000``:

* ``1[ps]`` displays as ``1 ps``
* ``0.0001[s] + 0.89999[ms] + 1[ns] + 1[ps]`` displays as
  ``999.991001 µs``
* ``0.0001[s] + 0.899999[ms] + 1[ns] + 1[ps]`` displays as
  ``1.000000001 ms``
* ``0.0001[m] + 0.899999[mm] + 1[nm] + 1[pm]`` displays as
  ``1.000000001 mm``
* ``0.1[m]`` displays as ``100 mm``, not ``1 dm``
* ``0.01[m]`` displays as ``10 mm``, not ``1 cm``
* ``0.1[g]`` displays as ``100 mg``
* ``0.1[L]`` displays as ``100 mL``
* ``0.1[s]`` displays as ``100 ms``
* ``0.1[Pa]`` displays as ``100 mPa``

This prefix selection is not limited to time units. It applies to supported
SI-prefixable units across dimensions, while still respecting explicit
conversion targets requested with ``->`` or ``in``. The small SI prefixes
``d``, ``c``, ``da`` and ``h`` are accepted for input where supported, but
SpeedCrunch does not choose them automatically for result display. When you
type one of them, it is never replaced: ``250[cm]`` stays ``250 cm`` and
``1013.25[hPa]`` stays ``1013.25 hPa``. Other typed prefixes stay while the
value is in range and give way otherwise, as in ``2000[mA]``, which shows as
``2 A``.

The chosen prefix is for display only. A product with a plain number keeps
its unit for later calculations, so ``2000[W]`` shows as ``2 kW`` while
:func:`numval` and :func:`round` still work in watts. A unit requested with
``->`` or ``in`` is shown as written, also after multiplying by a number.

``1[mol] / 1[s]`` stays in moles per second; SpeedCrunch does not pick the
katal for it. A typed ``kat``, ``Gy`` or ``Sv`` keeps its name.

The ``Automatically scale SI prefixes`` setting in
:menuselection:`Settings... --> Results --> Units` turns this prefix
selection on or off. It is on by default. It changes only the display. With it off,
a typed unit shows as typed and other results use the SI unit without a
prefix. More rules:

* Mass never goes above ``kg`` automatically: ``2000[kg]`` stays
  ``2000 kg``. A typed larger prefix is still valid and stays while its value
  is in range: ``2[Mg]`` stays ``2 Mg``, but ``2000[Mg]`` shows as
  ``2000000 kg``. Powers of mass, such as ``kg²``, keep their unit. The same
  holds for other limits: SpeedCrunch never picks ``ks``, or a litre prefix
  below ``µL`` or above ``ML``, on its own, but a typed ``2[ks]`` stays.
* Areas also use ``c`` and ``d``, and their prefixes scale by the power:
  ``0.002[m^2]`` shows as ``20 cm²`` and ``5000000[m^2]`` as ``5 km²``.
  Volumes keep the ranges listed above.
* A value that rounds up on screen moves to the next prefix. At three
  decimal places, ``999.9996[mA]`` shows as ``1.000 A``, not
  ``1000.000 mA``.
* Past the largest or below the smallest prefix, the unit has no prefix.
* Complex values use their magnitude, with one prefix for both parts. At a
  prefix boundary, the size of the parts as shown on screen decides.
* Hexadecimal, octal, binary, sexagesimal and rational results never pick a
  prefix. A typed prefix stays. Extra result lines share the unit, and each
  picks its prefix by these rules for its own format.

Prefix selection comes before the notation. In scientific notation mode, the
number then gets its power of ten:

* ``0.0000000001234234235234[m]`` displays as
  ``1.234234235234 × 10² pm``; with automatic prefix scaling off, it displays
  as ``1.234234235234 × 10⁻¹⁰ m``

Scientific notation displayed with a multiplication sign and superscript
exponent can be reused in unit expressions. For example,
``1 × 10⁻¹²[s]`` is interpreted like ``1e-12[s]`` and displays as ``1 ps``.


CGS Units
---------

SpeedCrunch includes common units of the centimetre–gram–second (CGS)
system: ``dyn`` (dyne), ``erg``, ``Ba`` (barye), ``P`` (poise), ``St``
(stokes), ``Gal`` (gal), ``G`` (gauss), ``Mx`` (maxwell) and ``Oe``
(oersted). Common prefixed forms also work, such as ``cP``, ``cSt``,
``mGal``, ``kG``, ``µG`` and ``kOe``.

* ``[dyn] -> [N]`` gives ``0.00001 N``
* ``1[dyn] * 1[cm] -> [erg]`` gives ``1 erg``
* ``[cSt] -> [mm^2/s]`` gives ``1 mm²⋅s⁻¹``
* ``1[T] -> [G]`` gives ``10000 G``
* ``1[erg] / 1[G] -> [J/T]`` gives ``0.001 J⋅T⁻¹``

Gauss, maxwell and oersted use their usual SI values: 1 G = 10⁻⁴ T,
1 Mx = 10⁻⁸ Wb and 1 Oe = 1000/(4π) A/m. So they work together with SI
units and constants. Formulas in Gaussian form, such as Coulomb's law
without ε₀, are not supported, and electrostatic CGS units such as the
statcoulomb are not included.

SpeedCrunch shows a CGS unit only when you use it. It never picks one by
itself for a result: ``0.00005[T]`` still displays as ``50 µT``.

Unit symbols are case-sensitive. ``G`` is gauss and ``g`` is gram, ``St`` is
stokes and ``st`` is stone. The long name of the gal is ``galileo``, and
there is no lowercase ``gal``, so it cannot be mistaken for a gallon.


Composed Units
--------------

For products and quotients, SpeedCrunch keeps authored composite structure where
possible, unless a clear canonical derived target is recognized.

Examples that canonicalize:

* ``V*A -> W``
* ``F*V -> C``
* ``V*s -> Wb``
* ``T*m^2 -> Wb``
* ``Pa*m^2 -> N``
* ``Pa*m^3 -> J``
* ``C*V -> J``
* ``J/s -> W``

Quotients that reduce to a duration use a time unit. For example,
``1[J] / 1[W]`` gives ``1 s``, and ``1[mJ] / 1[W]`` gives ``1 ms``.

When a product or quotient is rewritten in SI units, the numeric value includes
the prefixes and conversion factors from both operands. For example,
``150[MJ] / 1[s]`` gives ``150000000 W``, and ``2[kV] * 3[A]`` gives ``6000 W``.
The same rule applies to preserved SI forms such as ``N⋅m`` and ``W⋅s``:
``2[kW] * 3[ms]`` gives ``6 W⋅s``. These rules do not depend on the prefixes
of the units: ``2[kW] * 3[s]`` gives ``6000 W⋅s``, which takes no automatic
prefix, and ``2[kPa] * 3[cm^3]`` gives ``6 mJ``, as ``2[MPa] * 3[L]`` gives
``6 kJ``.

Unit symbols keep their case when shortened. For example, ``kT`` (kilotesla)
stays distinct from ``kt`` (knot), and ``fT`` (femtotesla) from ``ft`` (foot).

Examples that preserve composite intent:

* ``J*Pa`` remains a composed derived expression, because there is no single
  broadly expected named SI derived unit for this product and preserving the
  authored structure is more readable than base expansion.
* ``N*W`` remains a composed derived expression for the same reason: no common
  canonical named unit is generally expected by users for this product.
* ``W*h`` remains in ``W⋅h`` form because it is a common domain unit for energy
  usage; preserving ``h`` keeps the practical meaning users typically intend.
* ``km/h`` displays as ``kph`` and ``mi/h`` displays as
  ``mph`` instead of being expanded to ``m⋅s⁻¹``. Speed units are
  usually chosen for domain readability, so SpeedCrunch preserves common
  authored speed forms when they match a supported named unit.
* ``nmi/h`` displays as ``knot`` for the same reason.

Repeated factors cancel in the displayed unit. For example,
``1[B/h] * 1[h]`` gives ``1 B``, just like
``1[B/hour] * 1[hour]``.

Some equivalent unit forms remain distinct to preserve context.
``1 / (10[ms])`` gives ``100 s⁻¹`` because inverse time alone does not say
whether a quantity is a frequency (``Hz``) or a radioactive activity (``Bq``).
Likewise, ``1[W] * 1[s]`` stays ``1 W⋅s`` to retain the power-over-time form.
Use ``1 / (10[ms]) -> [Hz]`` or ``1[W] * 1[s] -> [J]`` to request those
specific units.

Units of two kinds with the same dimension keep both units when they meet,
even when the result has no dimension: ``[Hz] / [Bq]`` gives ``1 Hz⋅Bq⁻¹``
and ``[Gy] / [Sv]`` gives ``1 Gy⋅Sv⁻¹``. The same unit still cancels, with
any prefix: ``[kHz] / [Hz]`` gives ``1000``. Such a result keeps its unit in
later calculations, powers and saved sessions, and its value is the same
plain number: :func:`numval` of ``2[Hz] / [Bq]`` is ``2``.

Angular rates expressed per second also include the input time unit's
conversion factor. For example, ``120[rad] / 2[min]`` gives ``1 rad⋅s⁻¹``.

Dividing energy by area or volume keeps the ``J/m²`` or ``J/m³`` form.
For example, ``4[TJ/m^3]`` is expressed in joules per cubic metre, with a
numeric value of ``4000000000000``. Prefixes and scaled area or volume units
are included in the conversion. To keep a particular unit expression, use
an explicit target such as ``4[TJ/m^3] in [TJ/m^3]``.

Preserved display forms are still normal units. Use explicit conversion when
you want another expression:

* ``[km/h] -> [m/s]``
* ``[mph] -> [km/h]``


Conversions
-----------

Use explicit conversion to request a specific target unit expression:

* ``[N*m] -> [J]``
* ``[J/s] -> [W]``
* ``[V] -> [J/C]``
* ``10[m] in [cm]``

Use ``->``, ``→``, or ``in`` for unit conversion. The editor replaces
typed ``->`` with ``→`` followed by a space. Enter a bare target or type
square brackets to make it explicit. You can chain conversions. For
example, ``2km / h → m / s → km / h`` gives ``2 km·h⁻¹``.

.. versionchanged:: 1.3

   **Breaking change.** Names in conversion targets resolve only as units.
   In earlier versions, a variable could supply the scale if the target
   also contained a recognized unit name. For example, after ``cm = 2[m]``,
   ``10[m] -> cm`` used the variable's value of 2 meters as the scale.
   It now converts to centimeters and gives ``1000 cm``.

   To keep a custom scale, define a user unit with square brackets around
   the name. You can then use that name as a bare conversion target.

   .. code-block:: text

       [stride] = 2m
       10m -> stride
       = 5 stride

If no explicit conversion target is requested, SpeedCrunch applies the
canonicalization/display policy above.

.. _fuel-unit-conversions:

Fuel economy and consumption
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. versionadded:: 1.3

Use ``mpg_us`` for miles per US gallon, ``mpg_imp`` for miles per Imperial
gallon, and ``L100km`` for liters per 100 kilometers.

* ``65[mpg_us] -> [L100km]`` gives about ``3.619[L100km]``.
* ``5[L100km] -> [mpg_imp]`` gives about ``56.496[mpg_imp]``.
* ``65[mpg_us] -> [mpg_imp]`` gives about ``78.062[mpg_imp]``.

Use one of the named fuel units on each side to convert between miles per
gallon and liters per 100 kilometers. These conversions take the reciprocal,
so zero gives a division-by-zero error, infinity gives zero, and negative
values stay negative. Conversions between the two miles-per-gallon units
use a fixed multiplier. SpeedCrunch uses the exact unit definitions, so
Rational mode can show these results as fractions.

Built-in Units Table
--------------------

.. include:: units_table.rst
