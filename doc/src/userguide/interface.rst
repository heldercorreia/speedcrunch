.. meta::
   :description: Explore SpeedCrunch's interface, function plots, session tabs and panes, calculation history, result formats, complex numbers, keyboard shortcuts and appearance settings.

User Interface
==============

Shortcut notation: :kbd:`Ctrl` means :kbd:`Ctrl` on Windows/Linux and
:kbd:`Cmd` on macOS. Platform-specific shortcuts spell out :kbd:`Cmd` when
they differ from this convention.

Widgets
-------

Apart from the main display, SpeedCrunch offers a number of extra panels, referred to as *widgets* here.
Most of them are dockable panels that can be moved around the main window and enabled or disabled via the
:menuselection:`View` menu.

Panels docked on the left or right fill the available height. Panels above
or below the display and keypad fit between the side panels.

Use the cross in a dock panel's title bar to hide the panel, or the square
to detach it into a floating window. Hidden panels can be shown again via
the :menuselection:`View` menu. Opening another panel leaves floating panels
in their own windows.

On Linux with Wayland, drag a floating panel by its title bar to move it.
Use its square button or double-click the title bar to attach it to the
main window again.

Drag a table's column headers to change their order. Each window keeps its
column order between launches, including for panels that are hidden.

* Expression Preview
    Open this panel from :menuselection:`View --> Expression Preview`.
    It follows the active editor and formats fractions, powers, roots,
    calculus, units, and matrices as you type. Empty boxes mark missing parts.
    Comments are skipped. Right-click the preview and choose
    :guilabel:`Copy as MathML` or :guilabel:`Copy as LaTeX` to copy the
    formatted expression for a document or another program.

* Plots
    Open :menuselection:`View --> Plots` to draw functions of ``x``,
    equations and inequalities in ``x`` and ``y``, parametric curves in
    ``t``, and polar curves in ``θ``. See :ref:`plots` for the plot controls
    and limits.

* Formula Book
    The formula book provides access to commonly used formulas and calculations. Simply insert
    a formula into the expression editor by clicking on it.

    You can help expanding the formula book by posting your requests to the `issue tracker <tracker_>`_.

* Constants
    The constants widget shows a large list of scientific constants (including CODATA-based entries),
    grouped by category and subcategory.

    The columns show each constant's name, value, and unit.
    Use the ``Domain`` and ``Subdomain`` selectors to narrow the list, or search by name or unit.
    Press :kbd:`Up` and :kbd:`Down` in the search field to select a result while continuing to type.
    Press :kbd:`Enter` or double-click an entry to insert its value and unit and return to the editor.
    The mathematical constants pi and Euler's number are inserted as ``π`` and ``e``.

* User Variables
    The variables widget lists all :ref:`user-defined variables <variables>`. Any of them can be inserted into the editor by double-clicking it.
    Additionally, it is possible to delete a variable by selecting it and pressing the :kbd:`Delete` key on your keyboard.

* Functions and User Functions
    Similar to the variables widget, these show built-in and :ref:`user-defined functions <user_functions>` respectively.

* Units
    The units widget lists all built-in units. The columns show each unit's
    name, symbol, and aliases, including US spellings and plural forms. Use the
    ``Quantity`` selector to show only the units of one quantity, such as
    ``Length``. Search by name, symbol, or alias. Turn on ``Include prefixed units``
    to list the prefixed forms of each unit, such as ``kilometre`` or ``kibibyte``.
    Press :kbd:`Enter` or double-click an entry to insert its symbol, for
    example ``[m]`` for ``metre``.

* User Units
    Similar to the user functions widget, this lists :ref:`user-defined units <user_units>`.
    Double-click inserts ``[name]`` in the editor, and the context menu supports edit/delete operations.

* Bit Field
    The bit field dock is designed to make working with binary numbers easier. It shows a field of 64 squares,
    each representing a bit in the current result. Any bit can be toggled by clicking its square; the resulting
    number is automatically inserted into the editor. Additional buttons allow you to shift, invert and reset all the bits at once.
    While the mouse cursor is hovering over the bit field, scrolling the mouse wheel will also shift the bits.

  .. _keypad:
* Keypad
    The on-screen keypad provides clickable input for common operations and symbols. It supports multiple presets
    and a custom layout, so you can adapt it to your workflow. You can also adjust the keypad zoom level for better
    readability or touch area on touchscreens. For fast and full-featured input, SpeedCrunch's keyboard interface is still recommended.

    Available entries in :menuselection:`View --> Keypad` are:

    * ``Basic``
    * ``Scientific (wide)`` (**default**)
    * ``Scientific (narrow)``
    * ``Custom``
    * ``Disable`` (shown as ``Disabled`` when selected)

    Each window keeps its own layout.

    :guilabel:`Custom` selects your saved custom layout. To create or edit
    that layout, use :menuselection:`Settings... --> Keypad --> Custom Keypad`.
    You can edit it while any keypad layout is selected, even when
    the keypad is disabled.

    ``DEL`` deletes the character before the cursor. Both scientific layouts
    also include ``C``, which clears the expression. Custom layouts saved with
    the older ``⌫`` and ``⌧`` labels switch to these labels automatically, and
    the older ``xʸ`` and ``ⁿ√`` labels switch to ``x^y`` and ``root``.

    Both scientific layouts include ``ln`` for the natural logarithm and
    ``log10`` for the common (base-10) logarithm. These buttons insert
    ``ln(`` and ``log10(``, respectively. Copying a scientific preset into a
    custom layout uses the same labels and function names.

    Since version 1.2, both scientific layouts show ``root`` for the nth root
    in place of the cube-root button. It inserts ``root(`` so you can enter
    a root index and a value, for example ``root(5; 32)``. Copying either
    scientific preset into a custom layout includes this button.

    The scientific layouts also include ``x²``, which inserts ``^2``, and
    ``;`` to separate function arguments. These replace the ``x`` and ``x=``
    shortcuts in version 1.1. Related buttons sit together: ``√`` and ``x²``,
    ``x^y`` and ``root``, ``E`` and ``exp``, ``ln`` and ``log10``, and each
    trigonometric function with its inverse.

    Available entries in :menuselection:`Settings... --> Keypad --> Zoom` are:

    * ``50%``
    * ``75%``
    * ``100%`` (**default**)
    * ``150%``
    * ``200%``

    The zoom level scales the keypad buttons, including their text. Each window
    keeps its own zoom level. You can change it while the keypad is disabled,
    and the keypad uses it when it shows again.
    You can also right-click the keypad and choose :menuselection:`Zoom`.

    The :guilabel:`Custom Keypad` group in :menuselection:`Settings... --> Keypad`
    sets the number of rows and columns and configures each button.
    For each position in the grid, you can set:

    * The button label shown in the keypad
    * The button behavior: ``Insert text``, ``Backspace``, ``Clear expression``, or ``Evaluate expression``
    * The text to insert (for ``Insert text`` behavior)

    To start from a built-in layout, choose ``Basic``, ``Scientific (wide)``, or
    ``Scientific (narrow)`` in the :guilabel:`Preset` selector, then click
    :guilabel:`Copy Preset`. This replaces the table, including any edits you
    have made. Selecting a preset alone does not change the table.

    Double-click a :guilabel:`Label` or :guilabel:`Text` cell to edit it. The
    label is what you see on the button, while the text is what the button
    inserts into the expression. Long values are shortened in the table.
    Hover over a cell to see its full value, or open it for editing.
    Resizing the grid keeps buttons at positions that still fit. Positions
    outside the new grid are removed, and new positions start empty.
    Like other settings, your changes wait until you click :guilabel:`Apply`
    or :guilabel:`OK`. Then SpeedCrunch saves the layout and selects
    :guilabel:`Custom` in the active window. Other windows that show the custom
    layout show the new one too. :guilabel:`Cancel` discards the changes and
    leaves the current layout selected.

    Custom keypad settings are saved and restored automatically.
    Unicode labels and inserted text are preserved.

    You can also right-click directly on the keypad to choose a layout,
    change the zoom level, or choose :guilabel:`Edit Custom Keypad` to open
    the custom keypad settings.

    .. versionadded:: 1.0

    .. versionchanged:: 0.11
       The keypad was removed in SpeedCrunch 0.11; however, it was added back in 0.12.

* History
    The history widget lists all previous inputs. Double-click a line to recall it. Note that the main result display also provides this functionality.

* Main Menu
    Toggle the main menu bar visibility via :menuselection:`View --> Main Menu`.
    This option is available on Windows and Linux.
    On macOS, this option is not available because the application menu is managed by the system menu bar (outside the window), so SpeedCrunch cannot hide it like on Windows and Linux.
    On Windows and Linux, when the top main menu is hidden, a navigable Main Menu
    (mirroring the top menu structure) is available from the right-click context
    menu on the result-display.

    .. versionadded:: 1.0

.. _tracker: https://speedcrunch.org/issues.html


.. _plots:

Plots
-----

Choose :menuselection:`View --> Plots` and enter an expression in ``x``, an
equation or inequality in ``x`` and ``y``, a parametric curve in ``t``, or a
polar curve in ``θ`` in the field. For example, enter ``sin(x)``, then use
:guilabel:`Add Expression` to add ``x^2 + y^2 = 1``, ``(cos(t); sin(t))``
and ``r = 1 + cos(θ)`` to the same chart. Plots recognizes the kind of each expression from what you
type, so all kinds share one chart, its axes and its controls. Each row has a
color dot that matches its curve. Click the dot to choose :guilabel:`Color…`
for the curve, set the :guilabel:`Fill Opacity` of its regions, 30% at first,
or set its :guilabel:`Line Thickness`, 2 px at first. For a parametric or
polar curve, the menu has :guilabel:`Show Direction Arrows`,
:guilabel:`Show Start Point` and :guilabel:`Show End Point` instead of
:guilabel:`Fill Opacity`, all off at first (see :ref:`plot-parametric-curves`
and :ref:`plot-polar-curves`). :guilabel:`Reset to Defaults` brings
back the default appearance.
At 0%, a region shows only its boundary. Clear the checkbox to hide a curve, or use the cross at the end of
the row to remove the expression. Focusing a field highlights its curve
when several curves are visible.

Use ``x`` for the horizontal coordinate. An expression without ``=``, such
as ``sin(x)``, draws the curve ``y = sin(x)``. Writing ``y = sin(x)`` gives
the same curve. Plots use the angle unit from the session used to evaluate
the plot. Moving focus to another session pane by itself keeps the current
curves in view. Call functions with an argument, such as ``sin(x)``.
Plots can use global user variables and units from
:menuselection:`Settings... --> User Definitions`. Variables, functions, and
units defined only in a session, and ``ans``, are not available in Plots,
because the plot expressions are shared by all sessions. Add a value to the
global user definitions to plot it.

An equation with one ``=`` draws all the points where both sides are equal,
also where neither ``x`` nor ``y`` is alone on one side. Examples:

* ``x^2 + y^2 = 1`` and ``x^2 / 9 + y^2 / 4 = 1`` draw closed curves.
* ``x^2 - y^2 = 1`` and ``x * y = 1`` draw curves in two parts.
* ``x = 3`` draws a vertical line.
* ``sin(x) + sin(y) = 0`` draws lines that cross each other.
* ``x^2 + y^2 = 0`` draws a single point, and ``(y - x)^2 = 0`` draws a line,
  even though the two sides never change order there.
* ``0 = 0`` and ``x - x = 0`` fill the whole chart with a light shade of the
  curve color, without lines, because every point solves them, while
  ``x - x = 1`` has no solution.
* An equation that holds on a whole area fills it and draws its edges as an
  inequality does: solid where the points on the edge solve the equation,
  and dashed where they do not. ``floor(x) = 0`` fills the strip from
  ``x = 0`` to ``x = 1``, with a solid edge at ``x = 0``, where ``floor(x)``
  is 0, and a dashed edge at ``x = 1``, where it is 1. ``x/x = 1`` fills the
  whole chart except the dashed line ``x = 0``, where ``x/x`` has no value.
  ``ln(4 - x^2 - y^2) = ln(4 - x^2 - y^2)`` fills the same disk as
  ``x^2 + y^2 < 4``, with a dashed circle, because ``ln(0)`` has no value,
  and ``sqrt(x) = sqrt(x)`` fills the same region as ``x >= 0``, with a solid
  edge, because ``sqrt(0)`` is 0.

An inequality with one of ``<``, ``<=``, ``>``, or ``>=`` fills the region
where it holds. ``≤`` and ``≥`` work as well. The boundary is dashed where
it is not part of the region, as for ``<`` and ``>``, and solid where it
is, as for ``<=`` and ``>=``. Examples:

* ``x^2 + y^2 < 4`` fills the inside of a circle, with a dashed boundary.
* ``y >= sin(x)`` fills everything above the sine curve, with a solid
  boundary.
* ``x * y > 1`` fills two regions, one for each part of the hyperbola.
* ``y < sqrt(x)`` fills only where ``x`` is not negative, because
  ``sqrt(x)`` has no value there. A region never covers points where one of
  the sides has no value. Each side needs a real value on its own, so
  ``sqrt(x) <= sqrt(x)`` fills only where ``x`` is not negative too, also
  with complex numbers, where the two sides would cancel.
* Where a region ends because the values end, that edge is part of its
  boundary. It is solid where the points on it are part of the region, as
  at ``x = 0`` below the origin for ``y < sqrt(x)``, because ``sqrt(0)`` has
  a value, and dashed where they are not, as at ``x = 0`` for
  ``ln(x) <= ln(x)``, because ``ln(0)`` has none. Between the samples of the
  chart, as on the circle of ``ln(4 - x^2 - y^2) <= ln(4 - x^2 - y^2)``, an
  edge is dashed where the sides seem to grow without bound toward it, as
  ``ln`` does. Where they settle at a value instead, the edge itself could
  still have no value, so it shows no line. A line without values inside a region,
  as ``x = 0`` for ``x/x > 0``, is left out of it and shows dashed.
* ``x^2 + y^2 > 0`` fills the whole chart except the origin, which shows as
  an open circle. ``x^2 + y^2 <= 0`` shows only the origin, as a dot.
* A line where both sides are equal is a boundary only where the solutions
  change there. ``-(y - x)^2 <= 0`` and ``(y - x)^2 >= 0`` fill the whole
  chart without a line, ``(y - x)^2 > 0`` fills it with the dashed line
  ``y = x`` left out, and ``(y - x)^2 <= 0`` draws only that line, solid.

Inequalities can form a chain of any length, such as ``-1 < x < 1`` or
``0 < x < y < x + y < 5``. A chain fills the region where each operand
compares with the next one as the sign between them says, so
``a < b <= c > d`` means ``a < b`` and ``b <= c`` and ``c > d``. A chain can
mix ``<`` with ``<=``, ``<=`` with ``≤``, and signs that point either way.
Only the parts of the boundaries that bound the region show. Each part is
dashed where the region leaves it out and solid where the region includes
it. Where a strict and an inclusive comparison share a boundary, the
boundary is dashed, and the points on it are left out. Examples:

* ``-1 < x <= 1`` fills a vertical strip, with a dashed left side and a
  solid right side.
* ``1 ≤ x^2 + y^2 < 4`` fills a ring with a solid inner circle and a dashed
  outer circle.
* ``0 < x < y < 2`` fills a triangle.
* ``0 < x > -1`` fills the same region as ``x > 0``, without a line at
  ``x = -1``.
* ``-1 < 1/x < 1`` fills two regions, left of ``x = -1`` and right of
  ``x = 1``, without a line at ``x = 0``.
* ``1 <= x <= 1`` draws the line ``x = 1``, and ``0 <= x <= 0 <= y <= 0``
  draws only the origin. ``1 < x <= 1`` and ``2 < x < 1`` have no solution.
* A comparison that never changes holds everywhere or nowhere. So
  ``0 < x < 1 < 2`` fills the same strip as ``0 < x < 1``, and
  ``0 < x < 1 > 2`` has no solution. ``x <= x`` always holds and ``x < x``
  never does, so ``0 < x <= x < 1`` fills that strip too, and
  ``0 < x < x < 1`` has no solution.

A comparison counts as one that never changes only when neither side uses
``x`` or ``y``, or when both sides are written the same way, as in
``x <= x``. Values that are only the same at the points the chart samples do
not count. A comparison that is zero everywhere in another way, as in
``0 < x <= 1 + x - 1 < 1``, is sampled like any other: the region is still
right away from its edges, but those edges may not show, and the fill may
stop a few pixels short of them.

A chain that holds only at single points shows such a point where it lies
on a sample of the chart, as the origin does for ``0 <= x <= 0 <= y <= 0``.
A point between the samples can go unnoticed when the chain pins ``x`` and
``y`` with separate comparisons, as ``0.3 <= x <= 0.3 <= y <= 0.3`` does,
because the chart cannot follow the sharp corner there along both axes at
once. Lines between the samples, such as for ``1.3 <= x <= 1.3``, show.

A comparison has a value only where both of its sides have a real value. An
infinite value is not one, while a value too large for the chart keeps its
sign. A chain holds only where all of its comparisons hold, so a point is
part of its region only where every operand has a real value. ``=`` does not form chains, so ``x = y = 1`` and ``0 < x = 1`` show
an error, and so does a sign without an expression on each side.

Equations, inequalities and chains can be joined with ``and``, ``or`` and
``xor``, and turned around with ``not``. ``∧``, ``∨``, ``⊻`` and ``¬`` work as
well. ``not`` binds tightest, then ``and``, then ``xor``, then ``or``, and
every sign such as ``<`` binds tighter than all of them. So
``x > 0 and y > 0 or x < -1`` means ``(x > 0 and y > 0) or (x < -1)``, and
``not x > 0`` means ``not (x > 0)``. Use parentheses, nested as deep as you
like, to choose another order. The plot fills the region where the whole
expression holds, and draws only the boundaries of that region: dashed where
the region leaves them out and solid where it keeps them. Examples:

* ``(x > 0 and y > 0) or (x < 0 and y < 0)`` fills two opposite quadrants.
* ``x^2 + y^2 < 9 and not (-1 < x < 1 and -1 < y < 1)`` fills a disk with a
  square hole. The edge of the hole is solid, because ``not`` keeps it.
* ``((x - 2)^2 + y^2 < 4 or (x + 2)^2 + y^2 < 4) and -1 < y < 1`` fills the
  parts of two disks inside a strip.
* ``x > 0 or (x > 1 and y > 1)`` fills ``x > 0`` only, without lines at
  ``x = 1`` or ``y = 1``, because they lie inside the region.
* ``x < 1 or x > 1`` fills the whole chart except the dashed line ``x = 1``,
  while ``x <= 1 or x >= 1`` fills all of it.
* ``not (not (x^2 + y^2 < 4))`` fills the same disk as ``x^2 + y^2 < 4``.

An equation in such an expression draws the parts of its curve that count:
solid where the expression holds on the curve but not next to it, and dashed
where it holds next to the curve but not on it. Examples:

* ``x^2 + y^2 = 4 and ((x > 0 and y > 0) or (x < 0 and y < 0))`` draws two
  arcs of the circle.
* ``x^2 + y^2 < 4 and not y = 0`` fills a disk with a dashed line left out
  along ``y = 0``.
* ``x^2 + y^2 = 4 and y = x`` shows only the two points where the circle and
  the line cross, as dots, and ``x^2 + y^2 = 4 and not y = x`` shows the
  circle with an open circle at each of those points.

An equation can stand for a point, a curve, an area, the whole plane or
nothing, in such an expression too. ``x - x = 0 and x^2 + y^2 < 4`` fills
the disk with its dashed circle, and ``floor(x) = 0 and 0 < y < 2`` fills the
rectangle from ``x = 0`` to ``x = 1``, with a solid left side, where
``floor(x)`` is 0, and dashed other sides.

A comparison without a value, because one of its sides has none, is
undefined, neither true nor false. ``and`` is false where one side is false,
also where the other is undefined, ``or`` is true where one side is true,
``not`` keeps undefined undefined, and ``xor`` is undefined where a side is.
Only points where the whole expression is true are solutions. So
``x < 0 or sqrt(x) > 2`` fills ``x < 0`` and ``x > 4``, both with dashed
edges, ``x < 0 or sqrt(x) >= 0`` fills the whole chart without inner lines,
``not (sqrt(x) > 2)`` fills ``0 <= x <= 4`` with two solid edges,
``x >= 0 and sqrt(x) < 2`` fills ``0 <= x < 4``, and
``x < 0 and sqrt(x) > 2`` has no solution. ``not`` never adds points where
a value is missing. A name that does not exist, as in ``x > 0 or y < z``
without a ``z``, shows an error instead. An ``and``,
``or`` or ``xor`` needs an equation or inequality on each side, and ``not``
needs one after it. ``(x > 0) (y > 0)``, ``x > 0 and y`` and ``sin(x > 0) < 1``
show an error, because a condition cannot be part of a calculation. The
words ``and``, ``or``, ``xor`` and ``not`` always join conditions in Plots,
which have no functions of these names.

Each inequality has its own color, so several of them can overlap. The
shift operators ``<<`` and ``>>`` and the conversion arrow ``->`` are not
inequalities.

The style of every boundary comes from the solutions alone, whatever makes
it: a sign, ``and``, ``or``, ``xor``, ``not``, a pole, a jump or the end of the
values. A boundary is solid where its points are solutions, dashed where
they are not, and missing where the solutions do not change across it. A
pole or a jump bounds a region only where the region changes there. ``y <
1/x`` has a dashed line at ``x = 0`` as well as along the curve, because the
region changes across the pole and ``1/0`` has no value, while ``-1 < 1/x <
1`` has no line there. The points on the sides of the steps of ``floor(x)``
take the value of the next step, so those sides are solid for
``y < floor(x)`` and dashed for ``y > floor(x)``.

The chart finds the style of a boundary from samples near it, and some
boundaries need more than that:

* A jump of a side between the samples, such as at ``x = 1.3`` for
  ``floor(x - 0.3) <= 0``, could have either value at the jump itself, and
  the samples cannot tell which. Such a part of the boundary shows no line,
  rather than a wrong style. A jump on a line of the chart's samples, as at
  whole ``x`` for ``floor(x)``, shows with its style.
* An edge between the samples is dashed where the sides seem to grow
  without bound toward it. The chart judges this from a few samples near
  the edge, so it is a rule of thumb, not a proof: sides that grow fast but
  stop just short of the edge look the same.
* At the end of the values between the samples, sides that settle at a
  value say nothing about the edge itself: ``sqrt(x - 0.3)`` has a value at
  ``x = 0.3``, but ``sqrt(x - 0.3)/sqrt(x - 0.3)`` has none. Such an edge
  shows no line. So ``sqrt(x - 0.3) = sqrt(x - 0.3)``, which includes
  ``x = 0.3``, and ``sqrt(x - 0.3)/sqrt(x - 0.3) = 1``, which does not, look
  the same, though their solutions differ. The circle of
  ``sqrt(4 - x^2 - y^2) = sqrt(4 - x^2 - y^2)`` has no line either, apart
  from where it meets the samples, as on the axes. An edge on a line of the
  chart's samples, as at ``x = 0`` for ``sqrt(x) = sqrt(x)``, shows with its
  style.
* A line or a point without values between the samples, as ``x = 0.3`` for
  ``(x - 0.3)/(x - 0.3) = 1``, can go unnoticed, so it shows no gap and no
  line.

In an equation or inequality, ``y`` is the vertical coordinate, like ``x``.
It replaces a global user variable named ``y``, while expressions without a
relation still use that variable. If the samples find no solution in the visible range, Plots
shows a message below the expression rows. A solution that lies between the
samples can still go unnoticed, so the message is not a proof that there is
none.

Only exact zeros of the difference between the two sides count as solutions.
Multiplying both sides by a number other than zero, as in
``1e400 * (x^2 + y^2 - 1) = 0`` or ``1e-400 * (x^2 + y^2 - 1) = 0``, draws
the same curve as ``x^2 + y^2 = 1``, even past the range of the numbers that
the chart works with. For an inequality, a negative factor turns the
relation, so ``-2 * (x^2 + y^2) > -2`` fills the same disk as
``x^2 + y^2 < 1``. In a chain, each comparison counts at its own scale, so
``-1e400 < 1e400 * x < 1e400`` fills the same strip as ``-1 < x < 1``, and
a steep comparison next to a flat one, as in ``0 < x < 1e10 * y`` or
``0 < x < 1e400 * y``, still shows all of its boundary. Each comparison
measures its values against its own first value, so values more than about
300 powers of ten apart within one comparison keep only their sign, while
two comparisons can differ in size as much as they like.
A small value is not zero: ``1e-30 = 0`` and ``x^2 + y^2 + 1e-30 = 0`` have
no solution, and neither does ``exp(-1000) = 0``, although its left side is
too small for the 32 digits of the samples to show. In each view, the chart
measures values against the first value other than zero that it finds.
Values more than about 300 powers of ten above or below that one keep only
their sign. So the loss depends on where that first value lies, not only on
how far apart the largest and smallest values are: values that span less
than 600 powers of ten can still lose their size when the first one lies
near one end, and a pan or zoom can change the first value. Where values
lose their size, as in ``exp(1000 * x) * (x^2 + y^2 - 1) = 0``, Plots cannot
always tell where they change sign, and it says that some values are too
large.

Plots accept only the built-in functions listed below.

* ``abs``, ``cbrt``, ``ceil``, ``floor``, ``frac``, ``int``, ``sgn``,
  ``sqrt``, ``round``, ``roundeven``, and ``trunc``
* ``max`` and ``min``, as in ``max(x; 0)``
* ``exp``, ``ln``, ``log10``, and ``log2``
* ``sin``, ``cos``, ``tan``, ``cot``, ``sec``, ``csc``, ``arcsin``,
  ``arccos``, ``arctan``, and ``arctan2``
* ``erf``, ``erfc``, ``erfi``, ``gamma``, and ``lngamma``

Plots suggest these functions when autocomplete and :guilabel:`Built-in functions`
are enabled under :menuselection:`Settings... --> Editing --> Autocomplete`,
as well as ``t`` in a parametric curve, ``θ`` in a polar curve, and ``r`` at
the start of an expression.
Press :kbd:`Tab` or :kbd:`Enter` to accept a suggestion. The cursor moves
inside the parentheses so you can enter the argument. Press :kbd:`Escape`
to dismiss the list. With :guilabel:`Automatic input adjustments` enabled
under :menuselection:`Settings... --> Editing --> Input`, typing ``x*2``
changes it to ``x×2``, typing ``x**2`` gives ``x²``, and typing ``<=`` or
``>=`` gives ``≤`` or ``≥``. In a polar curve, typing ``theta`` gives ``θ``
as soon as you type the next character, such as ``)``, ``;`` or a space.

The floating toolbar in the upper-right corner of the chart holds the view
and inspection tools. Hover over a button to see its name.

To move around the chart:

* Drag inside the chart to pan. Scroll inside the chart to zoom around the
  pointer.
* :guilabel:`1:1` (:guilabel:`Equal axis scaling`) gives one unit the same
  length on both axes. With two logarithmic axes, it gives each decade the
  same length. It is on by default, and Plots saves your choice. When the
  axes use different scales, the button is disabled until both use the
  same scale again.
* With :guilabel:`1:1` off or disabled, scroll over the bottom labels to zoom
  on X only or over the left labels to zoom on Y only. Inside the chart, hold
  :kbd:`Shift` while scrolling for X or :kbd:`Alt` (:kbd:`Option` on macOS)
  for Y.
* Click the chart or reach it with :kbd:`F6` (:guilabel:`Focus Next Control`
  by default), then use the arrow keys to pan and :kbd:`+` or :kbd:`-`
  to zoom.
* Use :guilabel:`Axes & grid...` to choose the :guilabel:`Scale` of each axis,
  :guilabel:`Linear` or :guilabel:`Logarithmic`, and to enter its minimum and
  maximum. Both fields accept scientific notation, such as ``1e-12``.
  The smallest span depends on how closely the plot can sample at those
  coordinates. For example, an axis can show a much smaller span near zero
  than near ``1e12``. See :ref:`plot-log-axes` for the limits of a logarithmic
  axis. The dialog explains invalid bounds so you can correct them. With
  :guilabel:`1:1` on, changing the range of one axis adjusts the other.
  :guilabel:`Restore Defaults` sets the fields to linear scales with bounds
  from −10 through 10, no grid, and the polar grid to its defaults. The chart
  shows each change as you make it. :guilabel:`Cancel` takes them all back.
* Use :guilabel:`Reset view` to restore the default view. It starts with
  −10 through 10 on a linear axis and 0.01 through 100 on a logarithmic one.
* Use :guilabel:`Fit curves` to fit the enabled expressions. The view adds
  5% space on each side where the axis limits allow it. See :ref:`plot-fit-curves`.
* Use :guilabel:`Type` in the :guilabel:`Grid` group of
  :guilabel:`Axes & grid...` to choose the grid behind the curves:
  :guilabel:`None` (the default), :guilabel:`Cartesian`, which draws lines at
  the axis labels, or :guilabel:`Polar`, which draws circles around the origin
  and rays from it (see :ref:`plot-polar-grid`). On a logarithmic axis, a
  Cartesian grid also has a line at each decade and, where there is room,
  fainter lines between them.

Plots draws real numbers without units. Values that are undefined or
complex leave gaps. Values too large for the chart lie past its edge, and
values too small to tell from zero count as zero: they lie on the X axis,
and a logarithmic Y axis does not show them. Random functions are
rejected. The chart samples expressions at points
across the visible range, and adds points where the curve bends, near poles
and jumps, and where the function stops having values. It samples again
after each pan, zoom, or resize. Very fast oscillations may still need a
closer view. At a pole, such as ``1/x`` at zero or ``tan(x)``, each side of
the curve runs to the edge of the chart, and no line joins the two sides.
Jumps, such as the steps of ``floor`` and ``ceil``, have no vertical line
between the two sides either, because the function has no values there.
Steep curves without a jump, such as ``arctan(1000*x)``, stay joined. Plots
uses 32 significant digits for sample calculations.

Equations are sampled on a grid of small cells, which get smaller near the
curve until they are about one pixel across, and points of the curve are
found on their edges. The grid follows the size of the chart and the scale
of each axis. A sign change across a pole or a jump, such as in
``tan(x) - y = 0`` or ``floor(x) - y = 0``, gives no line. Very long curves,
such as ``sin(x) + sin(y) = 0`` in the widest view, use bigger cells, so a
closer view shows more detail. Bigger cells check their edges for places
where a curve crosses itself, so its branches still meet there. Where the
crossings lie closer together than the cells, some can still show as small
loops, so zoom in to see them clearly. Equations that take long to calculate
also get bigger cells, so that the chart is ready within a few seconds.
Where the cells stay much bigger than a pixel, a note below the expression
rows says that sampling reached its limit and that some details of the curve
may be missing. If an equation still runs out of time, Plots keeps the curve
that it shows and says that the curve is not complete.
Subtracting nearly equal large values can lose detail even when the
result is small enough to fit in the chart. If an expression takes too
long to sample, Plots shows a message below the expression rows.

.. _plot-tracing:

Trace a Curve
~~~~~~~~~~~~~

Turn on :guilabel:`Trace`, then move the pointer near a curve. A ring shows
where you can click to select it. Move the pointer along the curve to read
its coordinates. Click another curve to switch, or click empty space to
clear the selection. If curves overlap, open the color menu on the expression
row and choose :guilabel:`Trace Curve`.

With the chart focused, press :kbd:`Left` or :kbd:`Right` to move along the
curve. Hold :kbd:`Shift` for a larger step. A function moves along ``x``,
and a parametric or polar curve moves along its original parameter. An
implicit curve follows the current contour and stops at breaks or junctions
where the chart cannot tell which way to continue. Press :kbd:`Escape` in
the chart or turn off :guilabel:`Trace` to leave this mode.

The readout shows ``x`` and ``y`` in Cartesian coordinates with any grid.
It also shows ``t`` for parametric curves and ``θ`` and ``r`` for polar
curves and polar inequality boundaries. The angle uses the current angle
unit. A polar curve keeps the sign of its radius. A polar inequality uses
a nonnegative radius, and its angle is undefined at the origin. The dashed
guides point toward zero on each linear axis.

Right-click the marker or readout to copy a value, or choose
:guilabel:`Copy Coordinates` to copy the pair ``(x; y)``. You can also
press :kbd:`Shift+F10` while the chart has focus. Values in the
readout are rounded. Copied values keep more digits, and the traced position
is still a numerical result.

For inequalities, trace the outline of the region. A dashed boundary has
points that the inequality excludes. The readout marks these as excluded.
Trace checks where the sides of a comparison are equal. It also checks
whether the positive X axis forms a boundary of a polar inequality. Other
domain edges can have no trace point. The filled interior has no trace point.

Drag to pan or scroll to zoom while tracing. If the point goes off the
chart, its marker hides until the point comes back into view. Trace uses
the parts of the curve that Plots was able to sample. It stops at gaps,
open endpoints, and parts where it cannot find a valid mathematical point.

Find Intersections
~~~~~~~~~~~~~~~~~~

Turn on :guilabel:`Intersections` to mark where enabled curves meet in
the visible chart. You can use Cartesian functions, equations, inequality
boundaries, parametric curves, and polar curves together. The chart can
show points where curves cross or just touch. It also checks included
endpoints and curves that reduce to a single point. Plots saves your
choice and lets you use :guilabel:`Trace` at the same time.

Hover over a marker to read its coordinates. Click it to keep the readout
open. The readout shows the row number and color of each curve. For
parametric and polar curves, it also shows the original parameter when
available. Polar angles use the current angle unit, and the radius keeps
its sign. If two markers cover each other, click again to cycle through
them. With the chart focused, use :kbd:`Space` or :kbd:`Shift+Space` to
move between markers. Press :kbd:`Escape` or click empty space to clear
the readout.

Right-click a marker or its readout, or press :kbd:`Shift+F10` in the
chart. Choose :guilabel:`Copy Coordinates` for ``(x; y)``, or copy one
coordinate, a parameter, or all values. Copied numbers may keep more
digits than the readout. The coordinates are numerical estimates.

For an inequality, the markers show where its outline meets another
curve. The outline can follow an equation, a jump, or the edge of a
function's domain. The readout shows whether the complete expression
includes or excludes the point, or has no value there. For example,
the boundary of ``floor(x) > 0`` includes ``x = 1``. An equation that
fills an area, such as ``floor(x) = 0``, does not give isolated
intersection markers for that area.

When curves follow the same path for part of the view, Plots can report
an overlap and still mark isolated intersections elsewhere.

Plots updates intersections as you edit expressions or change the view.
A selected point hides when it leaves the chart and returns when it is
visible again. Plots uses the parts of curves it can sample and checks
possible intersections against the original expressions. Sampling limits
and numerical precision can hide points, especially close to a gap or
where curves nearly touch. A jump or domain edge may have no marker if
Plots cannot tell which side contains the point. If Plots cannot verify a point, it leaves out
the marker. A limit message means that some intersections may be missing.

.. _plot-parametric-curves:

Parametric Curves
~~~~~~~~~~~~~~~~~

A parametric curve gives both coordinates of its points as expressions in
the parameter ``t``. Write the two coordinates in parentheses, ``x`` first,
separated by ``;``, and add the interval of ``t`` after another ``;`` if you
like:

* ``(cos(t); sin(t))`` draws the unit circle.
* ``(3*cos(t); 2*sin(t))`` draws an ellipse.
* ``(t*cos(t); t*sin(t)); 0 <= t <= 6*pi`` draws a spiral of three turns.
* ``(t; t^2); -5 <= t <= 5`` draws a part of a parabola.
* ``(2; t); -5 <= t <= 5`` draws a vertical line, and ``(2; 3)`` draws a
  single point.

A coordinate can call functions with several arguments, as in
``(max(t; 0); sin(t)); -pi <= t <= pi``. Only the ``;`` outside the
parentheses of the coordinates separates them. Plots has no ``param()``
function: the pair itself makes a curve. The pair must start the expression,
so ``2 * (t; t)`` is not a curve.

The interval has ``t`` alone between two bounds, with ``<`` or ``<=`` on each
side, as in ``0 <= t < 2*pi``, or with both signs turned around, as in
``5 >= t > -5``. ``≤`` and ``≥`` work as well, and so does ``π``, as in
``0 ≤ t ≤ 2π``. The bounds can be any calculation with constants and global
variables, such as ``-pi``, ``1e-12`` or ``2*a``, but not with ``t``. They
must be finite real numbers without units, with the lower bound first. Equal
bounds draw one point, when both signs are ``<=``. The interval belongs to the
curve: zooming, panning and :guilabel:`Fit curves` never change it.

Without an interval, ``t`` runs over one full turn of the angle unit:
``0 ≤ t ≤ 2π`` in radians, ``0 ≤ t ≤ 360`` in degrees, ``0 ≤ t ≤ 400`` in
gradians, and ``0 ≤ t ≤ 1`` in turns. So ``(cos(t); sin(t))`` draws a full
circle in every angle unit, and it follows a change of the angle unit. The
tooltip of the field shows the interval. An interval you write stays as you
wrote it: ``0 <= t <= 90`` is a quarter turn in degrees, but about 14 turns in
radians.

A condition after the coordinate pair can select several parts of a curve.
For example, ``(t; t^2); (10 <= t <= 12) or (20 <= t <= 22)`` draws two
separate arcs. Use ``and`` for conditions that must both hold, ``or`` for
either, ``xor`` for exactly one, and ``not`` to reverse a condition. An
equality such as ``t = 2`` can select a single point.

Plots uses direct comparisons between ``t`` and fixed numbers to find
possible intervals. It combines all the bounds in the condition. If every
possible interval has finite bounds, Plots searches each interval, even
outside the default turn. If Plots cannot establish a finite search range,
it searches one full turn in the active angle unit. For example,
``(cos(t); sin(t)); sin(t) > 0.5`` searches the default turn and draws its
upper arc.

The whole condition decides which parts of those intervals to draw. A
comparison without a real value cannot select a point on its own. Another
comparison can still decide the result, as in
``t < 0 or sqrt(t) > 0.5``, which is true for negative ``t``. Plots says
when the condition includes no points in the search range. If it cannot
check part of the range, it leaves that part out and shows a separate
message. Set the start and end markers to see which ends of the drawn
parts are included.

``t`` belongs to the curve. It hides a global variable named ``t`` and never
changes it, and other global variables keep working. When one of them
changes, the curve follows. ``x`` and ``y`` are the coordinates of the curve,
so a curve cannot use them. Outside a curve, ``t`` is only a global variable.

Plots samples a curve over its interval of ``t``, not over the visible range,
and adds samples where the curve turns, loops, jumps or runs off toward a
pole, until the line is within half a pixel of the curve. Each sample of
``t`` gives one point, in the order of ``t``. No line joins points across a
value of ``t`` without a point, such as ``t = 0`` for ``(t; 1/t)``, across a
jump, as for ``(floor(t); t)``, or across a pole, as for ``(tan(t); t)``, and
the last point never joins the first one. Very fast curves, such as
``(cos(1000*t); sin(1000*t))``, and curves that turn without end, such as
``(sin(1/t); cos(1/t)); 0 < t <= 1`` as ``t`` gets close to 0, can need more
samples than one pass allows. Plots then leaves out the parts that it could
not follow, rather than join their points with lines that the curve may never
take, and says below the expression rows that sampling reached its limit and
that some details may be missing. Like any sampling, it can miss a detail that
lies between its samples.

:guilabel:`Show Direction Arrows` adds arrows that point the way ``t`` grows,
spread evenly along the curve on the screen. :guilabel:`Show Start Point` and
:guilabel:`Show End Point` mark the ends of the curve: a filled dot where the
interval includes the end, as for ``<=``, and an open circle where it does not,
as for ``<``. An end without a point has no mark. An open circle only leaves
out that value of ``t``: where the curve passes the same point at another
``t``, the curve still shows inside the circle. Arrows and marks keep their
size when you zoom.

On a logarithmic axis, a curve shows only its points above zero on that
axis, with no line across the points that it cannot show.

.. _plot-polar-curves:

Polar Curves
~~~~~~~~~~~~

A polar curve gives the distance ``r`` of its points from the origin as an
expression in the angle ``θ``. Write ``r =`` and the expression, and add the
interval of ``θ`` after a ``;`` if you like:

* ``r = 2`` draws a circle of radius 2 around the origin.
* ``r = 2*cos(θ)`` draws a circle of radius 1 through the origin, around
  ``(1; 0)``.
* ``r = sin(3*θ)`` draws a rose of three petals, and ``r = sin(2*θ)`` one of
  four.
* ``r = 1 + cos(θ)`` draws a cardioid, and ``r = 1 + 2*cos(θ)`` a limaçon
  with an inner loop.
* ``r = θ; 0 <= θ <= 6*pi`` draws a spiral of three turns, and
  ``r = exp(0.1*θ); -4*pi <= θ <= 4*pi`` a logarithmic spiral.

The point of the curve at ``θ`` is ``(r cos(θ); r sin(θ))``. An angle of 0
points along the positive X axis, and larger angles turn counterclockwise.
The angle follows the angle unit, both in the expression for ``r`` and in
where the point lies. A negative ``r`` puts the point on the other side of
the origin, so ``r = -2`` draws the same circle as ``r = 2``, and ``r = θ;
-2*pi <= θ <= 2*pi`` draws a spiral on both sides. Where ``r`` is 0, the
curve passes through the origin without a break, and ``r = 0`` draws a single
point there.

``θ`` and ``theta`` are the same angle, and both can appear in one curve. With
automatic input adjustments on, a typed ``theta`` becomes ``θ`` when you type
the next character. Pasted text and saved expressions keep their spelling.
Names that only contain ``theta``, such as ``theta1`` or ``mytheta``, stay as
they are. A standalone expression that starts with ``r`` and ``=`` is a polar
curve, including ``r = 2``, which does not use ``θ``. Use the form
``r = f(θ)`` for a curve. Use a :ref:`polar inequality <plot-polar-inequalities>`
to shade a region.

The interval works as for a parametric curve, with ``θ`` in place of ``t``:
``θ`` alone between two bounds, as in ``0 <= θ <= 4*pi``, ``0 ≤ θ ≤ 4π``,
``0 < θ <= pi`` or ``4*pi >= θ >= 0``. The bounds can use constants and global
variables, but not ``θ``, and must be finite real numbers without units, with
the lower bound first. Equal bounds draw a single point when both signs are
``<=``, and nothing when either sign is ``<``. Intervals can cover negative
angles and many turns, as in ``0 <= θ <= 20*pi``. Without an interval, ``θ``
runs over one full turn of the angle unit: ``0 ≤ θ ≤ 2π`` in radians,
``0 ≤ θ ≤ 360`` in degrees, ``0 ≤ θ ≤ 400`` in gradians, and ``0 ≤ θ ≤ 1`` in
turns. So ``r = cos(3*θ)`` draws the same rose in every angle unit, and it
follows a change of the angle unit. The tooltip of the field shows the
interval. Bounds you write keep their values in every angle unit, so
``0 <= θ <= 90`` is a quarter turn in degrees but about 14 turns in radians.

``θ`` belongs to the curve. It hides global variables named ``θ`` or
``theta`` and never changes them, and other global variables keep working.
When one of them changes, the curve follows. ``r`` is the radius that the
curve gives, not a variable. A polar curve cannot use ``r`` after its ``=``,
not even a global variable named ``r``, so give such a variable another name
to use it in a polar curve. Other kinds of expressions can still use it.
``x`` and ``y`` are the coordinates of the curve, so a polar curve cannot use
them either.

Polar curves share the chart with the other expressions: its axes, grid,
:guilabel:`1:1` setting and view. A polar curve never turns on :guilabel:`1:1`
or changes the grid, so a circle looks round only when :guilabel:`1:1` is on.
To see distances and angles behind any curves, choose the :ref:`polar grid
<plot-polar-grid>`. Plots samples a polar curve over its interval of ``θ``
exactly as it samples a parametric curve, with the same limits and safeguards
(see :ref:`plot-parametric-curves`). Each sample computes ``r`` once. No line
joins points across angles without a point, as for ``r = sqrt(cos(θ))``, across
a pole, as for ``r = 1/θ`` at ``θ = 0`` or ``r = tan(θ)``, or across a jump, as
for ``r = floor(θ)``. Very fast curves, such as ``r = sin(4096*θ)``, and curves
that oscillate without end, such as ``r = sin(1/θ); 0 < θ <= 1``, can need more
samples than one pass allows. Plots then leaves out the parts it could not
follow, and says below the expression rows that sampling reached its limit and
that some details may be missing.

:guilabel:`Show Direction Arrows` points the way ``θ`` grows, also where ``r``
is negative. :guilabel:`Show Start Point` and :guilabel:`Show End Point` mark
the ends of the interval, as for a parametric curve: a filled dot for ``<=``,
an open circle for ``<``, and no mark where the curve has no point, as at
the start of ``r = 1/θ; 0 < θ <= 8*pi``, which runs off past the edge of the
chart. On a logarithmic axis, a polar curve shows only its points above zero
on that axis. The scale applies to ``x`` and ``y``, never to ``r`` or ``θ``.

.. _plot-polar-inequalities:

Polar Inequalities
~~~~~~~~~~~~~~~~~~

Enter an inequality with ``r``, ``θ``, or ``theta`` in a Plots expression
row to shade a region. The examples below use radians.

* ``r < 2`` shades a disc with a dashed outline. ``2 >= r`` includes the
  outline and draws it solid.
* ``1 < r <= 3`` shades an annulus. Its inner circle is dashed and its
  outer circle is solid.
* ``θ <= pi/4`` shades a 45-degree sector. Use
  ``1 < r < 3 and pi/4 < θ < pi/2`` for an annular sector.
* ``r <= 1 + cos(θ)`` fills a cardioid. ``r <= abs(sin(4*θ))`` fills
  an eight-petal rose. ``r <= cos(3*θ)`` shades only the three lobes where
  the bound is nonnegative.
* ``r < 1 or 2 < r < 3`` shades a disc and a separate annulus.
  ``r < 3 and not (r < 1)`` includes the inner circle.

Both coordinates can appear anywhere in a calculation, as in
``r^2 + θ^2 < 4``. Comparisons, chains, parentheses, and the Boolean
operators ``not``, ``and``, ``xor``, and ``or`` work as in Cartesian
inequalities. A joined condition can contain an equality, as in
``r = 2 and θ <= pi/2``, which gives an arc. Standalone polar equations
use the curve form ``r = f(θ)``. With automatic input adjustments on,
the editor can replace a typed ``theta`` with ``θ``. Pasted text keeps
its spelling.

**The radius of a region point is always nonnegative.** It is the distance
from the origin, calculated from the point's Cartesian coordinates. Thus
``r < -2`` shades nothing. A polar curve can use a negative radius, so
``r = -2`` still draws a circle of radius 2.

The angle starts at zero on the positive X axis and increases
counterclockwise. Its interval includes zero and ends just before one full
turn. A full turn is ``2*pi`` radians, ``360`` degrees, ``400`` gradians,
or ``1`` in turns or revolutions. Bounds keep their written values when
you change angle units. To cross zero, use
``θ >= 7*pi/4 or θ <= pi/4``. The chain ``7*pi/4 < θ < pi/4`` is empty,
and ``θ < 4*pi`` includes every defined angle.

At the origin, ``r = 0`` and the angle is undefined. So ``r <= 0``
includes just the origin. An angular comparison there has no value.
A Boolean condition can still decide if the point belongs, as in
``r = 0 or θ < pi/4``, which includes the origin.

A condition that uses bare ``x`` or ``y`` stays Cartesian. In it, any
bare polar name must be a defined global variable. In a polar condition,
bare ``r``, ``θ``, and ``theta`` are local to the plot. Prefix a name
with ``@`` to use the global variable instead. Older saved conditions
that used these names only as global constants keep that meaning, even
if a global name is later deleted. Editing the condition applies the plot
rules above. Undo restores the bindings of the saved text.

The chart uses the same region with any grid, any axis scale, and either
setting of :guilabel:`1:1`. A logarithmic axis shows the part of the region
with positive coordinates on that axis. :guilabel:`Fit curves` uses the
region's Cartesian extent, from any view. :guilabel:`Trace` and :guilabel:`Intersections`
work on the sampled outline. A line along the positive X axis appears only
where the region has a boundary there.

Plots checks how far the boundary of a region like ``r < 1 + cos(θ)``
extends along rays and tests how much the outline bends on screen. For
other regions or when this check cannot confirm an outline, Plots samples
points across the chart. Either method can miss detail in very thin regions,
near singularities, or where values change very fast. Where the samples
cannot tell what belongs to the region, Plots leaves that part blank. A
sampling limit message means some detail may be missing. Zoom in to inspect
fine detail.
You can shade an integration domain to check its bounds and shape before
setting up an integral. The shaded plot gives no area or integral value.

.. _plot-polar-grid:

Polar Grid
~~~~~~~~~~

Click :guilabel:`Axes & grid...` and choose :guilabel:`Polar` in
:guilabel:`Type` to draw circles around the origin of the plot, at whole
multiples of one distance, and rays from the origin, at whole multiples of one
angle. The ray at 0 points along the positive X axis, and angles grow
counterclockwise. The labels show the distances in the units of the axes and
the angles in the angle unit.

The grid works with every kind of expression: functions, equations,
inequalities, parametric curves and polar curves. Choosing a grid never changes
the expressions, their curves or the view, and entering a polar curve never
chooses a grid.

With :guilabel:`1:1` on, the circles look round and the rays have their true
angles on the screen. With it off, the axes can have different scales. The
grid then stays true to the numbers on the axes: the circles look like
ellipses, and each ray still passes through the points at its angle. Turn
:guilabel:`1:1` on yourself if you want round circles. The polar grid does not
change it.

The grid belongs to the origin, not to the middle of the chart. When you move
the view away from the origin, you see the parts of the circles and rays that
cross it.

The :guilabel:`Polar Grid` section of :guilabel:`Axes & grid...` has its settings.
It shows while :guilabel:`Type` is :guilabel:`Polar`:

* :guilabel:`Radial spacing` sets the distance between circles.
  :guilabel:`Automatic` chooses 1, 2 or 5 times a power of ten that suits the
  zoom and the size of the chart. :guilabel:`Custom` keeps the distance in
  :guilabel:`Value` at every zoom. It can be a calculation, such as ``0.5``,
  ``π``, ``1/3`` or ``1e-12``, and must be above 0.
* :guilabel:`Angular spacing` sets the angle between rays.
  :guilabel:`Automatic` uses 30 degrees around the origin, or more in a small
  chart, and smaller angles in views away from it. :guilabel:`Custom` keeps
  the angle in :guilabel:`Value`. It is in the current angle unit, such as
  ``π/8`` in radians, ``22.5`` in degrees, ``25`` in gradians or ``1/16`` in
  turns, and must be above 0 and at most one full turn. An angle that does not
  divide a full turn keeps its own multiples: 100 degrees gives rays at 0,
  100, 200 and 300 degrees.
* :guilabel:`Radial circles`, :guilabel:`Angular rays`,
  :guilabel:`Radial labels` and :guilabel:`Angular labels` show or hide each
  part. Labels show only with their lines: without :guilabel:`Radial circles`,
  :guilabel:`Radial labels` is off, and without :guilabel:`Angular rays`,
  :guilabel:`Angular labels` is off. Each keeps its choice for when its lines
  show again.

When you change the angle unit, the rays stay where they are. Their labels, and
the custom angle in :guilabel:`Axes & grid...`, show the same angles in the new
unit: 30 in degrees becomes π/6 in radians. Angles in radians show as parts of
π where they are simple ones, and angles in turns as fractions.

Distances are labeled along the positive X axis where the view shows it, and
along another line from the origin where it does not. Circles that do not cross
that line in view have no label. Very large and very small
distances show as powers of ten, such as 2 × 10⁻¹². When you type
:guilabel:`Radial spacing` as a part of π, such as ``π/2``, the labels show
parts of π too, in every angle unit: π/2, π, 3π/2. A decimal number, such as
``3.14159``, keeps decimal labels. Labels that would cover each other, or the
numbers on the axes, are left out. Where a ray lies on the X or Y axis of the
chart, you see the axis instead of the ray.

When custom spacing would draw lines too close together, the chart shows only
some of them, such as every tenth. Zooming in shows more circles. Rays always
meet at the origin, so only some of them start there: the others fade in
farther out, where there is room between them. Very large charts leave more
room between lines, so that they stay fast. Your setting stays as it is, and a
line always lies at a multiple of it.

The polar grid needs linear axes. With a logarithmic axis, the chart shows no
grid and says why, and the polar grid returns when both axes are linear again.

.. _plot-fit-curves:

Fit Curves
~~~~~~~~~~

:guilabel:`Fit curves` finds a view based on the enabled expressions.
:guilabel:`Reset view` starts from the default ranges. Both keep the
current scales and can expand the view to match :guilabel:`1:1`.

* A function with a detected finite domain can fit both axes. Most other
  functions keep the current X range and fit Y. For simple periodic
  functions such as ``sin(x)``, Plots tries to show one or two full periods
  near zero in the current angle unit. Near a pole, it may leave extreme
  values outside the view so the rest of the curve is easier to see.
* For a parametric curve, Plots samples its whole interval of ``t`` and fits
  both axes to the points it finds, including the turns of each coordinate
  between samples. Near a pole, it leaves the extreme values outside the view,
  as for a function. A polar curve fits the same way, over its interval of
  ``θ``. The view fits the points of the curve, not its radius or its angles,
  so ``r = 2`` fits from −2 to 2 on both axes, and an interval of several
  turns fits the points of all of them.
* For equations and inequalities, Plots checks several ranges, including
  beyond the current view. It fits the closed curves and regions it finds,
  including separate parts. If a curve keeps going, the view shows a
  section of it. For an open region such as ``x^2+y^2>4``, the view fits its
  boundary. If the search finds no useful bounds, the view stays as it is.
* On a logarithmic axis, only values above zero count. The extra space
  is measured in powers of ten. For example, a fitted range that spans
  two decades gets one tenth of a decade on each side, where limits allow.
  When more than 12 decades are needed, the axis can show only part of
  that range. The fit favors the upper end unless the current range has
  to be kept for another curve.

The search uses a limited number of samples. It can miss small, distant,
or fast-changing parts. A fit shows the parts the search found, and other
solutions may exist. Changing an expression or moving the view stops a fit
in progress.

.. _plot-log-axes:

Logarithmic Axes
~~~~~~~~~~~~~~~~

Each axis has its own scale, so a chart can be linear on both axes, have a
logarithmic Y axis (semi-log Y), a logarithmic X axis (semi-log X), or be
logarithmic on both axes (log-log). Both axes are linear at first. Choose
the scale of each axis in :guilabel:`Axes & grid...`.

A logarithmic axis uses base 10. Each power of ten, such as 0.01, 0.1, 1, 10
and 100, takes the same distance on the screen. The scale changes only where
the chart places points. Expressions still get and give the same values as
on a linear axis, so ``x^2`` means the same on every scale, and the axis
labels show those values, not their logarithms. Some curves become straight
lines:

* On log-log axes, a power such as ``x^2``, ``x^3``, ``1/x`` or ``sqrt(x)``
  is a straight line whose slope is its exponent, and ``x * y = 1`` is a
  falling line.
* With a logarithmic Y axis, ``10^x`` and ``exp(x)`` are straight lines.
* With a logarithmic X axis, ``log10(x)`` and ``ln(x)`` are straight lines.

A logarithmic axis shows only values above zero. Zero, negative values and
values without a real value have no place on it. The chart never takes the
absolute value of a coordinate, never moves it to a small value above zero,
and never changes an expression to fit the scale. So:

* A curve shows only its parts with values above zero, and no line joins
  them. With a logarithmic Y axis, ``sin(x)`` shows only the arcs above zero,
  ``abs(x)`` and ``x^2`` show two separate branches, each running down past
  the bottom edge as the value gets close to zero, and ``-x`` or ``0`` show
  nothing. When a function has values in view but none of them is above
  zero, a message below the expression rows says that the axis shows only
  values above 0. Other problems keep their own messages: a function with no
  real values at all, a name that does not exist, or a function that takes
  too long. A value above zero that is too small for the chart, as for
  ``exp(-1000)``, lies far below the view, so it shows nothing and gives no
  message.
* An equation or inequality uses ``x`` and ``y`` with the values they have,
  and fills only the part of the region that the axes can show. On log-log
  axes, ``x^2 + y^2 < 4`` fills the part of the disk above zero on both axes,
  ``x > 0 and y > 0`` and ``0 = 0`` fill the whole chart, and ``x <= 0`` has
  no solution in view. ``x = 0`` and ``x = -1`` draw nothing on a logarithmic
  X axis.
* Where a region reaches the edge of the chart, or the values close to zero
  that the axis cannot show, it has no line there. Real boundaries keep their
  styles: ``1 < x <= 100`` has a dashed edge at ``x = 1`` and a solid one at
  ``x = 100``.
* The axis through zero shows only where the other axis can show zero. With
  a logarithmic X axis, the horizontal axis at ``y = 0`` can show, but no
  vertical axis at ``x = 0``. On log-log axes, neither shows. The labels at
  the left and bottom edges always show.

A logarithmic axis shows values from 1e-100 to 1e100 and up to 12 decades at
a time. A decade is the step from one power of ten to the next. The default
range of 0.01 through 100 spans four decades, and 1e-6 through 1e6 is the
widest view centered at 1. In :guilabel:`Axes & grid...`, both bounds must be
positive and the maximum must be greater than the minimum. The smallest
span depends on the precision of the logarithmic scale at those bounds.
The arrows of a field change a logarithmic bound by a decade. The fields
keep the precision of the bounds, so :guilabel:`OK` without a change keeps
the view as it is.

Zooming and panning work in decades on a logarithmic axis. Zooming keeps the
value under the pointer in place and changes how many decades the axis shows.
Panning multiplies both bounds by the same factor, so the axis keeps the same
number of decades. Both stop at the limits without a jump, and keep the
number of decades there. Each axis keeps its own limits, so a chart with one
linear and one logarithmic axis stops each axis at its own limits.

When you change an axis to a logarithmic scale, the other axis stays as it
is. An axis whose bounds are both above zero, and suit the limits, keeps
them. Otherwise it shows the part of its view above zero, at most 12 decades
below its maximum, or four decades below the maximum when the view reached
zero. So −10 through 10 becomes 0.001 through 10. If no part of the view is
above zero, the axis shows 0.01 through 100. When you change an axis back to
a linear scale, it keeps its bounds if they suit a linear axis, and otherwise
takes the nearest view that does.

The grid choices :guilabel:`None` and :guilabel:`Cartesian` work with every
combination of scales. The :ref:`polar grid <plot-polar-grid>` needs two linear
axes. The Cartesian grid of a logarithmic axis has a line at each power of ten.
Where there is room, fainter lines mark 2 to 9 times each power of ten. Labels
show powers of ten, skipping some decades where they would be too close, or
also 2 and 5, or 2 to 9, times each power of ten where there is room. When the
axis shows less than a decade, the labels go at even steps, as on a linear
axis, with at least two labels.

The labels of a logarithmic axis write every value as a power of ten, with a
raised exponent: 10\ :sup:`−3`, 10\ :sup:`−2`, 10\ :sup:`−1`, 1,
10\ :sup:`1`, 10\ :sup:`2` and so on, from 10\ :sup:`−100` to
10\ :sup:`100`. Only 10\ :sup:`0` shows as 1. A label between the powers of
ten puts a number from 1 to 10 in front of the power, as in
2 × 10\ :sup:`−3` for 0.002, 5 × 10\ :sup:`1` for 50 and
2.5 × 10\ :sup:`3` for 2500. It leaves out a factor of 1, so 1000 shows as
10\ :sup:`3`, and the power where the exponent is 0, so 2 shows as 2.

When a logarithmic axis shows less than a decade, its labels share one power
of ten, which the axis shows once as a multiplier, such as ×10\ :sup:`100`.
Each label is then a number to multiply by it: 0.998, 0.999 and 1 with
×10\ :sup:`100` mean 9.98 × 10\ :sup:`99`, 9.99 × 10\ :sup:`99` and
10\ :sup:`100`. The power is the one nearest to the middle of the view, on
the logarithmic scale, so the numbers stay between 0.1 and 10. Around 1 the
power is 10\ :sup:`0`, so the axis shows no multiplier, and the labels are
the values themselves, such as 0.998, 1, 1.002 and 1.004. The labels have
just enough digits to tell neighbors apart, with no extra zeros at the end,
and none is ever rounded to 0. The multiplier of the X axis is right of the
end of the axis, and that of the Y axis at the top of its labels. A view
always gets the same labels and multipliers, however you reached it. While
you pan, the multiplier changes only where the middle of the view passes
halfway between two powers of ten, as at about 3.16 or 31.6. Over a decade
or more, the labels show powers of ten again. When the X axis shows less
than a decade, the chart leaves room for its multiplier right of the graph.

A label that does not fit beside the chart, or would overlap another one or
a multiplier, is left out rather than cut short. The labels of a logarithmic
Y axis can take up to half of a narrow chart, so that they show in full. A
linear axis keeps its usual labels.

Labels use the radix character of the app settings. They have a notation of
their own, which the result format settings do not change. The bounds in
:guilabel:`Axes & grid...` and in the saved settings are always the values
themselves, in their usual decimal or scientific notation, such as ``0.001``
or ``1e-50``, never numbers to multiply by a power of ten.

The chart samples a logarithmic axis evenly in decades, so a wide view gets
as many samples in its smallest decade as in its largest. Each sample is a
power of ten, and the chart passes it to the expression with 17 significant
digits, as on a linear axis. Equations and inequalities compare their two
sides as they are, not their logarithms, so their limits on large and small
values stay the same as on a linear axis.

SpeedCrunch saves the expressions, their visibility, colors, fill
opacities, and line thicknesses, the axis scales and ranges, the grid
choice, and the polar grid settings in app settings between launches.
The chart, controls, and autocomplete follow
:menuselection:`Settings... --> Appearance --> Style --> Docks`. The chart's
help popup follows :guilabel:`Tooltips` on the same tab.

.. versionadded:: 1.3


Session Tabs and Panes
----------------------

New blank tabs receive an ``Untitled-XXX`` name that is not already used in any
open window, including by empty tabs that have not been saved.

When a pane contains more than one session, SpeedCrunch shows a tab bar above
the result display. Click a tab to switch sessions, drag tabs horizontally to
reorder them within the pane, or drag a tab away from the tab bar to move it to
another pane. Dropping a dragged tab outside the current window creates a new
window for that session; dropping it on a pane in another SpeedCrunch window
moves it there.
Use :menuselection:`Session --> Rename...` to rename the active session.
You can also double-click its tab, choose :menuselection:`Rename...`
from the tab context menu, or choose :menuselection:`Session --> Rename...`
from the result display context menu.
Choose :menuselection:`Session --> Clone...` to copy the active session under
a new name, including its unfinished expression. This command is also available
as :menuselection:`Clone...` in the tab context menu and
:menuselection:`Session --> Clone...` in the result display context menu.
Use :menuselection:`Session --> New Window` to open a blank
session in a new window that copies the current window and dock layout.
Closing a window closes only that window. SpeedCrunch exits when you close the
last window or choose :menuselection:`Session --> Quit`, and its next start
restores the windows that were open at that moment.
Choose :menuselection:`Session --> Close Tab` to close the active tab, or
:menuselection:`Session --> Reopen Closed Tab` to restore the last ordinary tab
you closed. Private tabs cannot be reopened.
Closing a window's last tab also closes the window. In the only open window,
SpeedCrunch opens a blank tab instead.
Both commands are also available from the tab context menu.
When a floating dock has focus, session commands apply to its window.
Use :menuselection:`View --> Split` to add a pane in any direction, and
:menuselection:`View --> Close Pane` to close the active pane.
The tab context menu also provides :menuselection:`Split` and
:menuselection:`Close Pane`.

Choose :menuselection:`Edit --> Clear History` or press :kbd:`Ctrl+L`
(:kbd:`Cmd+L` on macOS) to clear the active session's calculations and unfinished
expression. Session variables, functions, and units are kept.
The tab context menu's :menuselection:`Clear History` command does the same for that tab.
SpeedCrunch asks for confirmation by default. To skip this dialog, check
:menuselection:`Settings... --> Results --> Behavior --> Skip clear history confirmation`.
Choose :menuselection:`Session --> Reset` to clear the calculation history, current
expression, and session variables, functions, and units. Reset always asks for
confirmation. Global user definitions are kept.
:menuselection:`Delete` in the tab context menu removes the session itself
after confirmation.
When SpeedCrunch restores multiple windows after a restart, each window keeps
its own dock layout, dock visibility, keypad visibility, layout and zoom,
and—when window position saving is enabled—its own size and position.


Private Sessions
----------------

Use :menuselection:`Session --> New Private Tab` or :kbd:`Ctrl+Shift+N`
(:kbd:`Cmd+Shift+N` on macOS) to open a session that stays in memory.
Private sessions are named ``Private-1``, ``Private-2``, and so on,
using the first available number. A shield icon marks their tabs. The window
title also identifies the active private session, even after you rename it.
The tab bar is hidden when a private session is the only session in a single
pane, just as it is for an ordinary session.

Private sessions do not save their history, unfinished expressions, variables,
functions, or units automatically. They are excluded from the workspace
restored at the next launch. Closing a private session discards its contents,
and it cannot be reopened with the Restore Closed Tab shortcut. Copying and
explicit export remain available. Cloning a private session creates another
private session.

Choose :menuselection:`Session --> Keep` to save a private
session, including its current contents. It receives the first available
``Untitled-XXX`` name and behaves like an ordinary session from then on.

Choose :menuselection:`Session --> Make Private...` to convert an ordinary
session. SpeedCrunch asks for confirmation before deleting its saved JSON file.
Its contents stay open under the first available ``Private-XXX`` name until you
close it or exit. If the file cannot be deleted, the session remains ordinary.
If a private session cannot be saved during conversion, it remains private.

These actions are also available from the tab and result display context menus.
In the result display, open the :guilabel:`Session` submenu and choose
:guilabel:`Keep` or :guilabel:`Make Private...`.
Privacy belongs to the session, so renaming it does not change whether it is
saved. Ordinary sessions can remain open alongside private ones.

Enable :menuselection:`Settings... --> General --> Open a private tab on startup`
to open and focus a fresh private tab whenever SpeedCrunch starts. This option
is off by default. Saved ordinary sessions are restored as usual, with one new
private tab in the active window, even when several windows are restored.
An empty active ``Untitled-XXX`` session is used for the private tab instead of
opening an extra ordinary tab. Sessions with history, unfinished expressions,
or their own definitions stay open. When there are no sessions to restore,
SpeedCrunch starts with just the private tab. Opening another window while
the app is running still creates an ordinary session.

.. versionadded:: 1.1


Expression Editor Features
--------------------------

Turn off :menuselection:`Settings... --> Editing --> Input --> Automatic input adjustments`
to enter text without automatic text adjustments or character restrictions.

With automatic adjustments enabled, you can subtract a negative number by
typing ``3--2``, which gives ``5``. For unit conversion, use ``->`` or ``in``.
Typing ``->`` inserts ``→`` followed by a space.

The expression editor provides some advanced features:

* Undo and redo
    Choose :menuselection:`Edit --> Undo` or :menuselection:`Edit --> Redo`.
    Press :kbd:`Ctrl+Z` to undo the last edit. On Windows/Linux, use
    :kbd:`Ctrl+Shift+Z` or :kbd:`Ctrl+Y` to redo it. On macOS, use
    :kbd:`Cmd+Shift+Z`. Each key press is a separate undo step.
    Automatic changes made by that key, such as inserting a closing bracket
    or converting an exponent to superscript, are undone together. Text
    committed through an input method is undone as a single edit.

    :menuselection:`Edit --> Cut` cuts selected input text. Copy also works on
    selected result text. These actions are disabled when unavailable.
    :menuselection:`Edit --> Wrap in Parentheses` wraps the selected input, or
    the whole expression if nothing is selected.

* Automatic closing parentheses and square brackets
    Typing ``(`` or ``[`` with no text selected inserts the matching closing
    character only when the cursor is at the end of the expression or only
    whitespace follows it. The cursor stays between the pair. If non-whitespace
    text follows the cursor, only the opening character is inserted.

* Autocompletion
    Type part of a variable, function, or unit name to see suggestions.
    Unit symbols and singular names, including prefixed forms and US spellings,
    are available with or without square brackets and in conversion targets.
    Typing part of a plural also finds the singular unit. For example,
    typing ``2 fee`` suggests ``foot``.
    Choosing a standalone unit inserts it in square brackets.
    Autocomplete ignores case. With two or more characters, it can match
    anywhere in a name. Names that start with what you typed come first.
    Within each group, suggestions with matching case rank higher.

    With two or more characters, you can also match the start of any word
    in a built-in function's description in the current language. In Portuguese,
    typing ``quadra`` suggests ``sqrt`` (Raiz quadrada).
    Name matches appear first, and accepting a suggestion inserts the function name.

    The popup appears below the editor, aligned with the start of the name
    being completed. It appears above the editor when there is insufficient
    space below and shifts horizontally to stay on screen.
    The list becomes shorter and scrollable when needed to avoid covering the editor.
    On Wayland with Qt 6.6 or later, the compositor chooses below or above according to the available screen space.
    With older Qt versions on Wayland, the list stays within the application window.
    Alignment follows the visible text even when the expression wraps or scrolls. Press :kbd:`Tab` to insert the current
    suggestion. Pressing :kbd:`Enter` evaluates the expression by default. If you explicitly navigate the popup with arrow/page/home/end keys or click a
    suggestion with the mouse, then :kbd:`Enter` accepts that selected suggestion.
    Enable :menuselection:`Settings... --> Editing --> Autocomplete --> Accept with Enter`
    to accept the current suggestion with :kbd:`Enter` immediately, without
    first using the arrow keys. Pressing :kbd:`Escape` dismisses the autocomplete popup.

* Function signature tooltip
    While typing a function call, the live result area can show the function signature (parameter list). The parameter currently being edited is highlighted.
    This also works for user-defined functions. Pressing :kbd:`Escape` will dismiss the tooltip.

* Quick constant insertion
    Press :kbd:`Ctrl+K` (:kbd:`Cmd+K` on macOS) to search the same constants as the constants widget (see above).
    If your system already uses that shortcut, choose another one for
    :guilabel:`Search Constants` in :menuselection:`Settings... --> Shortcuts`.
    Type a name or unit to filter the list. Each result shows its unit beside the name using the theme's unit color.
    Press :kbd:`Up` and :kbd:`Down` to select a result. Press :kbd:`Tab` or :kbd:`Enter`, or click a result, to insert it and return to the editor.
    :kbd:`Shift+Tab` moves focus backward. With no matches, :kbd:`Tab` leaves the popup open.
    Press :kbd:`Escape` to cancel. Search text does not change the expression.
    The list follows the cursor's horizontal position and uses the same below-or-above placement rules as autocompletion.

    .. versionadded:: 1.1
       Search in the quick constant popup and select dock search results with :kbd:`Up` and :kbd:`Down`.

  .. _context-help:
* Context help
    Pressing :kbd:`F1` will show the manual page for the function under the cursor, providing quick access to detailed
    usage information for a function. Pressing :kbd:`Escape` will dismiss the manual window again.

* Selection results
    If :menuselection:`Settings... --> Results --> Behavior --> Show live result preview` is enabled, selecting a partial expression in the expression editor or in the result display will show you the result of the selected expression.
    You can dismiss this preview by pressing :kbd:`Escape` or by clicking the :guilabel:`×` button at the top-right corner of the preview.


Import/Export
-------------

SpeedCrunch automatically stores your sessions and lets you restore them with :menuselection:`Session --> Open`.
Use :menuselection:`Session --> Open Sessions Folder` to open the folder where SpeedCrunch stores these session files
when you want to back them up or clean them up manually.
You can also export the current session as JSON (:menuselection:`Session --> Export --> JSON`) and later import it
with :menuselection:`Session --> Import`. The data is stored in a SpeedCrunch-specific file format. [#f1]_ While the
session files are human-readable, they are designed for use by SpeedCrunch. If you want to export your calculations
to work on them in another program or hand them to a colleague, the other export options are preferable.

Import validates the selected JSON file as a SpeedCrunch session and opens it as a new tab. If the file is not valid
SpeedCrunch session JSON, SpeedCrunch shows an error and leaves the current session unchanged.

You can export the session as HTML (:menuselection:`Session --> Export --> HTML`). The resulting file will consist of the contents of the result
display and can be viewed in any web browser. This feature can also be used to print a SpeedCrunch session by printing the exported
HTML document. Since the syntax highlighting and color scheme are maintained in the HTML output, it is recommended to select a color scheme
with a white background (e.g. *Standard*) prior to exporting if you intend to print the document.

:menuselection:`Session --> Export --> MathML` saves the full calculation history
as an HTML file with formatted math and plain-text comments. Pick
:guilabel:`Print-friendly` for a white page or :guilabel:`Current Theme` to use
your SpeedCrunch colors.

:menuselection:`Session --> Export --> LaTeX` saves the full calculation history
as a LaTeX document that you can compile or paste into your own documents.
The document uses the ``amsmath`` and ``amssymb`` packages. Comments with
uncommon symbols or in some alphabets may need XeLaTeX or LuaLaTeX.

:menuselection:`Session --> Export --> PDF` saves the full calculation history
as a PDF document, ready to print or share. The math uses the STIX Two Math
font, like the Expression Preview dock. The font goes into the file. Choose
the paper size, orientation and resolution in the :guilabel:`PDF` group under
:menuselection:`Settings... --> Export --> Layout`. Some Linux distributions build
SpeedCrunch to use the STIX Two Math font of the system. If that font is not
installed, SpeedCrunch says so and does not export.

Use :menuselection:`Settings... --> Export --> Layout` to change the layout of
PDF, MathML, and LaTeX exports.

The final, most basic option is to export your session as a plain text file (:menuselection:`Session --> Export --> Plain text`).
In contrast to the HTML export option, the syntax highlighting will be lost.

User Definitions
++++++++++++++++++++++++

.. versionadded:: 1.0

To define user variables, user functions and user units that are loaded globally, use
:menuselection:`Settings... --> User Definitions`.
:menuselection:`User Definitions...` opens the same section.

This section provides:

* A multi-line editor (one definition per line), with syntax highlighting and line numbers.
* A short note below the editor: all sessions load these definitions, and they
  replace session definitions with the same name.
* :guilabel:`Validate` to test the definitions without applying them.

Like other settings, the definitions wait until you click :guilabel:`Apply` or
:guilabel:`OK` in the Settings dialog. :guilabel:`Cancel` drops your changes.

:guilabel:`Apply` and :guilabel:`OK` test the definitions first. If a line has
an error, SpeedCrunch does not apply the definitions and the dialog stays open
on this section. A message names the lines with errors, and the text cursor
moves to the first one. The other changes in the dialog still apply. An invalid
definition is an error, and so is a variable definition that evaluates to
``NaN``.

:guilabel:`Validate` reports:

* Imported variable count
* Imported function count
* Imported unit count
* Line numbers with errors

When SpeedCrunch loads saved definitions that have errors, for example from an
older version, it ignores the lines with errors.


Settings
--------

SpeedCrunch's behavior can be customized to a large degree in the Settings
dialog. This section explains the settings that are available.

The Settings Dialog
+++++++++++++++++++

Choose :menuselection:`Edit --> Settings...` or press :kbd:`Ctrl+,` to open the
Settings dialog. On macOS, the command is :menuselection:`SpeedCrunch -->
Settings...` and the shortcut is :kbd:`Cmd+,`. The angle mode, the notation and
the precision, which you may change often, are also in the status bar.

The list on the left shows the sections of the dialog: :guilabel:`General`,
:guilabel:`Numbers & Angles`, :guilabel:`User Definitions`, :guilabel:`Results`,
:guilabel:`Editing`,
:guilabel:`Keypad`, :guilabel:`Appearance`, :guilabel:`Export`, and
:guilabel:`Shortcuts`. Some
sections have tabs. This manual writes the place of a setting as a path that
starts with the command that opens the dialog, for example
:menuselection:`Settings... --> Editing --> Input --> Auto-insert ans`. A
section without tabs has no tab in the path, for example
:menuselection:`Settings... --> Numbers & Angles --> Angle mode`.

Type in the search field above the list to find a setting. Only the sections and
tabs with a matching setting stay visible, and the matching settings are
highlighted in bold. The search also finds keyboard shortcuts and themes by
name. Press :kbd:`Enter` to move to the first match, and :kbd:`Esc` to clear
the search.

Changes wait until you click :guilabel:`Apply` or :guilabel:`OK`. This includes
a new theme, new keyboard shortcuts, and changes to the custom keypad.
:guilabel:`Cancel` and :kbd:`Esc` drop the changes made since the last click on
:guilabel:`Apply`. If you close the
window in another way, for example with :kbd:`Ctrl+W` (:kbd:`Cmd+W` on macOS),
SpeedCrunch asks whether to apply the waiting changes first.

Most settings apply to all windows. Settings marked
:guilabel:`Current window only`, such as :guilabel:`Angle mode` and the keypad
:guilabel:`Zoom`, belong to each window. So does the main result line on the
:guilabel:`Format` tab, marked with an asterisk that points to the note
under its table. The dialog can
stay open while you work. It always shows the settings of the window you used
last. A change to one of these settings stays with its window until you apply it
or cancel it, even if you move to another window. The dialog then says that it
still shows the other window.

.. versionadded:: 1.3
   The Settings dialog. The settings were in submenus of the
   :menuselection:`Settings` menu before, and the theme, the keyboard
   shortcuts and the custom keypad had dialogs of their own.

Resetting Settings
++++++++++++++++++

Click :menuselection:`Settings... --> General --> Reset All Settings...` to
restore the default preferences. SpeedCrunch asks for confirmation before making any changes.
The reset applies to all open windows immediately and is saved for the next
launch. It includes appearance, editing options, number and result formats,
language, keyboard shortcuts, and window preferences, including dock visibility
and keypad settings.

Your calculation history, open session tabs and panes, and user definitions are
kept. Existing calculations keep their recorded result formats. New calculations
and live previews use the default settings.

.. versionadded:: 1.1

Result Display Interactions
+++++++++++++++++++++++++++

The result display supports mouse-driven interactions for navigation and editing.

* Scroll to bottom
    When you scroll away from the bottom, a down-arrow button appears in the
    lower-right corner of the result area, beside the scrollbar. Click it to
    return to the latest calculation. The button hides when you reach the bottom.

* Right-click context menu
    Right-clicking an expression/calculation block in the result display opens a context menu
    for that specific block.
    The :guilabel:`Copy` submenu starts with :guilabel:`Selection` to copy the
    selected text. :guilabel:`Select All` selects all text in the display.
    Open the :guilabel:`Copy` submenu and choose :guilabel:`Calculation`
    to copy all displayed lines of the calculation at once, including the
    expression, any simplification, and every result format.
    The lines are copied as plain text in the order shown, without the blank
    line between calculations. :guilabel:`Expression` and
    :guilabel:`Result` let you copy either part separately.
    :guilabel:`Remove` offers :guilabel:`This Calculation`,
    :guilabel:`All Calculations Above`, and :guilabel:`All Calculations Below`.
    This menu includes an entry to toggle the main menu bar visibility.
    Use its :guilabel:`Split` submenu to add a pane to the left, right, above,
    or below the current pane.
    :guilabel:`New Tab` and :guilabel:`New Private Tab` create sessions directly.
    The :guilabel:`Session` submenu starts with :guilabel:`Open...`,
    :guilabel:`Import...`, and :guilabel:`Export`. It also groups actions to
    duplicate, rename, change privacy, clear, delete, or close the current session.

    .. versionadded:: 1.0

    The :guilabel:`Copy` submenu also offers :guilabel:`Calculation as Single Line` to
    join all displayed lines of the calculation with spaces, for example
    ``120 / 8 = 15``.

    .. versionadded:: 1.1

    :guilabel:`Calculation as MathML` and :guilabel:`Calculation as LaTeX` copy
    the calculation as formatted math, without its comments. For example,
    ``120 / 8 = 15`` becomes ``\frac{120}{8} = 15`` in LaTeX. As with
    :guilabel:`Calculation as Single Line`, all results follow the expression
    on one line. LaTeX is copied without math delimiters such as ``$``, and
    uses commands from the ``amsmath`` and ``amssymb`` packages.

* Hover highlighting of calculation blocks
    When :menuselection:`Settings... --> Appearance --> History --> Hover highlighting` is enabled, moving the mouse over
    the result display highlights the calculation block under the cursor.
    The highlighted block also shows quick-action icons for deleting, editing, and copying.

    .. versionadded:: 1.0

* History rewriting from highlighted blocks
    From the hovered/highlighted calculation block, you can re-edit an earlier expression and apply it
    as a history rewrite. SpeedCrunch then recalculates all expressions below that edited entry.

    .. versionadded:: 1.0

* Calculation settings from highlighted blocks
    The calculation settings action opens a tabular layout with one mandatory
    ``Main Line`` row and four optional extra result-line rows. The table
    shows line enablement, notation, and decimal places together so the stored
    calculation context can be adjusted before SpeedCrunch
    recalculates the affected history.

.. _result_format:

Notation
+++++++++++++

This section allows selecting the result notation to use (for example in
:menuselection:`Settings... --> Results --> Format` or from the
status-bar notation selector). You can select one of the following options.
On first launch, the default is :menuselection:`Automatic decimal`.

* :menuselection:`Automatic decimal`
    Use fixed-point decimal form for most results; values with exponent larger than 14 or smaller than -9 are shown in
    scientific notation. With a finite precision setting, very small values may switch to scientific notation earlier.
* :menuselection:`Fixed-point decimal`
    Display results in fixed-point decimal form. For excessively
    large or small numbers, this format may still fall back to scientific notation.
* :menuselection:`Engineering decimal`
    Display results in engineering notation. This is a variant of :ref:`scientific notation <scientific_notation>` in which
    the exponent is divisible by three.
* :menuselection:`Scientific decimal`
    Display results in :ref:`normalized scientific notation <scientific_notation>`.
* :menuselection:`Rational`
    Try to display real results as fractions (for example, ``1/3``) using continued-fraction approximation with bounded denominator. If no close match is found, results are displayed in decimal form.
    For common trigonometric and inverse-trigonometric results, SpeedCrunch prefers
    symbolic exact forms such as ``pi/2``, ``7⋅pi/6``, ``1/2``, ``sqrt(2)/2``,
    and ``sqrt(3)/3``.
    Example::

        arcsin(1)
        = pi/2

        sin(45)    (angle mode = degree)
        = √(2)/2

        arcsin(sqrt(3)/22)
        ≈ 0.07881114207211010205

    .. versionadded:: 1.0
* :menuselection:`Binary`
    Display results as binary numbers, i.e. in base-2.
* :menuselection:`Octal`
    Display all results as octal numbers, i.e. in base-8.
* :menuselection:`Hexadecimal`
    Display all results as hexadecimal numbers, i.e. in base-16.
* :menuselection:`Sexagesimal`
    Display dimensionless and time results as :ref:`sexagesimal values <sexagesimal_values>`, i.e. with minutes and seconds. All other results are displayed in fixed-point decimal form.

    .. versionadded:: 1.0

.. _result_markers:

A result line starts with ``=`` when it shows the value exactly. It starts
with ``≈`` when the shown digits are rounded or the value is a numerical
estimate. The notation and the number of decimal places can change the sign.
For example, ``1/4`` shows ``= 0.25`` with two decimal places and ``≈ 0.3``
with one.

In any decimal notation, SpeedCrunch adds a line with an exact form when it
finds one for common trigonometric results, :ref:`Geometry calculations
<geometry-exact-results>`, sums and products. The exact form comes before
a rounded decimal result. For example, in radian mode::

    cos(pi/6)
    = √(3) / 2
    ≈ 0.86602540378443864676

    arctan(1)
    = π / 4 rad
    ≈ 0.78539816339744830962

If the result itself is a numerical estimate, the exact form also starts
with ``≈`` and comes after the estimate.
In :menuselection:`Rational`, SpeedCrunch uses the exact form for the result
line when one is available.

Angle Mode
++++++++++

Select the angular unit to be used in calculations. For functions that operate on angles, notably the
:ref:`trigonometric functions <trigonometric>` like :func:`sin` or :func:`cos`, this setting
determines the angle format of the arguments.

* :menuselection:`Radian`
    Use radians for angles. A full circle corresponds to an angle of 2π radians.
* :menuselection:`Degree`
    Use degrees for angles. A full circle corresponds to an angle of 360°.
* :menuselection:`Gradian`
    Use gradians for angles. A full circle corresponds to an angle of 400 gradians.

    .. versionadded:: 1.0

* :menuselection:`Turn`
    Use turns for angles. A full circle corresponds to an angle of 1 turn.
* :menuselection:`Revolution`
    Use revolutions for angles. A full circle corresponds to an angle of
    1 revolution.

    .. versionadded:: 1.0
    
.. _complex_numbers:

Complex Numbers
+++++++++++++++

Choose a result form via :menuselection:`Settings... --> Results --> Complex Numbers --> Complex form`
and a symbol via :menuselection:`Settings... --> Results --> Complex Numbers --> Imaginary unit`.
Complex numbers are always enabled.

* :menuselection:`Imaginary unit --> i`
    Use ``i`` as the imaginary unit symbol.
* :menuselection:`Imaginary unit --> j`
    Use ``j`` as the imaginary unit symbol.
* :menuselection:`Complex form --> Rectangular`
    Display complex results in rectangular form.
* :menuselection:`Complex form --> Exponential`
    Display complex results in exponential form.
* :menuselection:`Complex form --> Trigonometric`
    Display complex results in trigonometric form.
* :menuselection:`Complex form --> Cis`
    Display complex results in cis form.
* :menuselection:`Complex form --> Phasor`
    Display complex results in phasor form.

When the angle mode is set to radians, simple phase multiples of ``pi`` are
shown symbolically in these complex forms. Other angle modes show their numeric
phase values.

.. _radix_character:

Number Format
+++++++++++++

Choose how decimal numbers are displayed and interpreted via
:menuselection:`Settings... --> Numbers & Angles --> Number format`.

This shared setting controls result formatting and, when
:menuselection:`Settings... --> Editing --> Input --> Group digits in input` is enabled,
digit grouping in the input field.

.. versionadded:: 1.0

On first launch, SpeedCrunch opens the main window and uses a dot decimal
separator with no digit grouping (``1234567.12345``).

A manually entered grouped number such as ``1,234,567`` keeps its grouping
marks in the input field, even with this default format selected.

Additional options let you choose:

* no digit grouping with dot or comma decimal separator
* SI grouping with space separators (integer and fractional grouped in 3s)
* 3-digit grouping with comma, dot, space, or underscore
* Indian/South Asian 3-2-2 grouping with comma separators

Some options include grouped fractional digits; those are separate explicit
choices.

For number formats that group digits with spaces, choose a small, medium, or
large space in
:menuselection:`Settings... --> Numbers & Angles --> Digit group spacing`.
A medium space has the width of a normal space. The choice changes the input
field, the live preview, and all results in the history that contain grouped
digits. It only affects how numbers look, so copied text keeps normal spaces.
With any other number format selected, the option is not available, and
earlier results that contain spaces show them at their normal width.

.. versionadded:: 1.3
   The :guilabel:`Digit group spacing` option.

The apostrophe (``'``), commonly used as a thousands separator in some
locales and contexts (for example Switzerland, Liechtenstein, and some
technical writing in Austria/Germany), is intentionally not offered because
SpeedCrunch reserves it for :ref:`sexagesimal notation <sexagesimal_values>`.

For input, SpeedCrunch remains permissive across styles to support
copy/paste from other applications. In clear mixed-separator cases, it
accepts the number and normalizes it by ignoring non-digit grouping
characters as needed.

When a single comma or dot could be either a decimal point or a grouping
mark, the selected decimal separator takes priority. In any dot-decimal
format, ``1,234`` means ``1234`` and ``1.234`` means ``1.234``. This also
applies to ``1234567.12345``, which displays numbers without grouping.
In comma-decimal formats, the roles are reversed. A grouping mark must
separate one to three leading digits from a group of three digits.
For numbers with only one comma or dot, the selected decimal mark remains
a decimal point regardless of how many digits follow it. The other mark is
also accepted as a decimal point when the number does not match the
thousands-grouping pattern. With ``1234567.12345`` selected, for example,
``1,2``, ``35,6``, ``987,1``, and ``2,34567`` mean ``1.2``, ``35.6``,
``987.1``, and ``2.34567``. These inputs are accepted without changing their
commas in the editor.
This applies to every number format, including styles that display spaces,
underscores, or fractional grouping. Accepted decimal values are displayed
with the selected decimal separator and grouping pattern. For example,
``2,34567`` has the same value in every format, but appears as ``2.345 67``
with ``1 234 567.123 45`` selected or ``2,345.67`` with
``1.234.567,123.45`` selected.
With a dot-decimal format selected, ``0,123`` means ``123``. Leading zeroes
do not change the grouping rule. In contrast, ``1234,567`` means
``1234.567`` because four leading digits do not form a conventional single
thousands group. Comma-decimal formats apply the same rules with the marks
reversed.
These rules also apply when pasting a number or entering scientific notation.
Clear mixed-separator input such as ``1.000,23`` is accepted as ``1000.23``
when it does not also match the selected fractional-grouping format.

When input contains both commas and dots and has two possible readings,
SpeedCrunch assumes the fractional part is not grouped unless the selected
format explicitly groups fractional digits with those marks. For example,
with ``1234567.12345``
selected, ``1.000,000 * 2`` means ``1000 * 2`` and gives ``2000``.
The same applies to ``1,000.000 * 2``.

For formats that group fractional digits with commas or dots, valid input in
the selected format takes priority. With ``1,234,567.123,45`` selected,
``1.234,56`` means ``1.23456``. With ``1.234.567,123.45`` selected,
``1,234.56`` has that same value. Other formats read these inputs as
``1234.56``. Spaces can separate groups on either side of the decimal point,
for example ``1 234.567 89`` means ``1234.56789``.

With ``1,234,567.123,45`` selected, ``1.000,000 * 2`` instead gives ``2``
because the comma groups fractional digits. The matching case with
``1.234.567,123.45`` selected is ``1,000.000 * 2``, which also gives ``2``.

Repeated commas or dots used for integer grouping must follow three-digit
grouping or Indian 3-2-2 grouping. Empty groups are rejected. For example,
``1,2,3``, ``1.2.3``, and ``1,,234`` report an error instead of having their
punctuation removed. Spaces remain permissive, so ``12 34`` and ``1 2 3``
mean ``1234`` and ``123`` respectively.

The editor keeps commas and dots as you type or paste them, even when they
differ from the selected format. The interpreted expression and results use
the selected number format. Digit grouping in the editor can add visual
separators, but does not replace punctuation you enter.

The interpreted expression keeps leading and trailing zeroes from the input.
With ``1234567.12345`` selected, ``0,123`` is shown as ``0123`` and evaluates
to ``123``. With ``1234567,12345`` selected, the same input is shown as
``0,123`` and evaluates to ``0,123``. Scientific notation keeps its exponent
in the interpreted expression, using the selected decimal and grouping marks.

History Size Limit
++++++++++++++++++

This setting controls how calculation history is stored for the active session.
It is available from :menuselection:`Session --> History Size Limit...`.

Calculation history in ordinary sessions is saved automatically when a session
changes and restored on the next launch. Private sessions keep history only
while they are open.

The history size limit sets the maximum number of stored history entries for
that session. By default, SpeedCrunch keeps up to 1000 entries per session and
automatically removes the oldest ones when this limit is exceeded. When a
calculation fills the last available history slot, SpeedCrunch warns that future
calculations will remove the oldest calculation from that session. Set the value
to ``0`` to disable the limit for the active session.

.. versionadded:: 1.0


General
+++++++

These settings are in :menuselection:`Settings... --> General`. They control
the language, the start of SpeedCrunch and its windows.

* :guilabel:`On subsequent launch`
    Choose what happens when you launch SpeedCrunch while it is already running.
    :menuselection:`Activate Existing Window` is the default.
    :menuselection:`Open New Window` opens a blank session in another window.
    Each window closes on its own, and SpeedCrunch keeps running until you
    close the last one.
    :menuselection:`Open New Tab` opens a blank session in the most recently
    active calculator window, using its active pane if the window is split.
    The choice applies to all windows and is saved between launches.

    This setting works on Windows, macOS, and Linux with X11 or Wayland.
    On macOS, reopening the app from Finder or clicking its Dock icon also
    follows this choice. Switching between apps or clicking an existing window
    does not create a window or tab. On other desktops, the launcher or taskbar
    action must launch the application again to use this setting.

    If SpeedCrunch is not running, it starts normally and restores saved
    sessions regardless of this choice. Requests received during restoration
    wait until it finishes. If a modal dialog is open, finish or dismiss it
    before SpeedCrunch creates the requested window or tab. The desktop's
    focus policy still determines whether a window can come to the foreground.
* :guilabel:`Open a private tab on startup`
    Open and focus a fresh private tab after restoring saved sessions. If there
    are no sessions to restore, or the active session is an empty
    ``Untitled-XXX`` tab, start without an extra ordinary tab. This option is off
    by default.
* :guilabel:`Save window position on exit`
    Controls if the window position is saved and restored.
* :guilabel:`Always on top`
    Keep the SpeedCrunch window on top of other windows. This option is hidden on
    Wayland (non-X11 Linux desktop sessions), because many Wayland compositors do
    not honor it reliably. It remains available on Windows, macOS, and Linux X11
    sessions.


Results
+++++++

These settings are in :menuselection:`Settings... --> Results`, on the
:guilabel:`Format`, :guilabel:`Units`, :guilabel:`Complex Numbers` and
:guilabel:`Behavior` tabs. They control result output and post-evaluation
behavior. On the :guilabel:`Format` tab, the :guilabel:`Result Lines` group
holds the notation and precision of each line, and the :guilabel:`Rounding`
group holds :guilabel:`Rounding mode` and :guilabel:`Remove trailing zeroes`.
The :guilabel:`Units` tab holds :guilabel:`Unit notation`,
:guilabel:`Result units` and :guilabel:`Automatically scale SI prefixes`.

* :guilabel:`Show live result preview`
    If set, SpeedCrunch will display partial results as you type your expression as well
    as results when selecting a partial expression in the editor.

* Notation and precision
    The table in the :guilabel:`Result Lines` group has one mandatory
    ``Main Line`` row and four optional extra result-line rows. Each row has
    columns for enabling the line, notation, and decimal places. Extra lines
    are ignored unless their row is enabled.

    The main line belongs to the current window, like the notation and
    precision selectors in the status bar. All windows share the extra lines.
    Applying a change updates the current editor previews (live/selection)
    without rewriting already displayed calculation history.

* :guilabel:`Remove trailing zeroes`
    Hide trailing fractional zeroes after rounding to the selected decimal
    places. For example, at three decimal places, ``3.140`` becomes ``3.14``
    and ``12.000`` becomes ``12``. This option is off by default and applies
    to the main and extra result lines. Changing it changes new results and
    editor previews; the history keeps the lines that each calculation was
    saved with.

    .. versionadded:: 1.1

* :guilabel:`Rounding mode`
    Choose how displayed results are rounded when formatting to a finite number
    of digits. The default is :menuselection:`Nearest, Half Away (round)`.
    Available modes are:
    :menuselection:`Nearest, Half Away (round)`,
    :menuselection:`Nearest, Half Even (roundeven)`,
    :menuselection:`Toward Zero (trunc)`,
    :menuselection:`Round Up (ceil)`,
    :menuselection:`Round Down (floor)`.

    * :menuselection:`Nearest, Half Away (round)`
        Round to nearest; ties increase magnitude. This matches the
        :func:`round` function.
        Example at 1 fractional digit: ``2.250 -> 2.3``,
        ``-2.250 -> -2.3``.
    * :menuselection:`Nearest, Half Even (roundeven)`
        Round to nearest; ties go to the nearest even last kept digit. This is
        Banker's rounding and matches the :func:`roundeven` function.
        Example at 1 fractional digit: ``2.250 -> 2.2``,
        ``2.350 -> 2.4``, ``-2.250 -> -2.2``.
    * :menuselection:`Toward Zero (trunc)`
        Discard extra digits without rounding up. This matches the
        :func:`trunc` function.
        Example at 1 fractional digit: ``2.290 -> 2.2``,
        ``-2.290 -> -2.2``.
    * :menuselection:`Round Up (ceil)`
        Always round upward. This matches the :func:`ceil` function.
        Example at 1 fractional digit: ``2.210 -> 2.3``,
        ``-2.210 -> -2.2``.
    * :menuselection:`Round Down (floor)`
        Always round downward. This matches the :func:`floor` function.
        Example at 1 fractional digit: ``2.290 -> 2.2``,
        ``-2.210 -> -2.3``.

    This setting affects result formatting (including live previews), not the
    numeric value of expressions. Use the named function in parentheses when a
    calculation must apply the same rounding strategy explicitly. Changing it
    changes new results and editor previews; the history keeps the lines that
    each calculation was saved with.

* :guilabel:`Complex form` and :guilabel:`Imaginary unit`
    Configure the complex result form and imaginary unit. See :ref:`complex_numbers`.

* :guilabel:`Unit notation`
    Configure whether unit results use exponential notation, such as
    ``m·s⁻¹``, or fractional notation, such as ``m/s``. The default is
    exponential. Changing it changes new results and editor previews; the
    history keeps the lines that each calculation was saved with.
* :guilabel:`Result units`
    Choose the unit that results show: :guilabel:`SI` for the unit used for
    calculations, :guilabel:`As typed` for the units that you typed, such as
    ``23324 km⋅h⁻¹`` for ``23324[km] / [h]``, or
    :guilabel:`As typed and SI`, the default, which adds the SI form on the
    next line when it is a different unit. It changes only the display, never
    a value or later calculations. Changing it changes new results and editor
    previews; the history keeps the lines that each calculation was saved
    with. See :ref:`result-units` for the rules.

    .. versionadded:: 1.2
* :guilabel:`Automatically scale SI prefixes`
    Show unit results with a readable SI prefix, such as ``2 kW`` for
    ``2000[W]``. This option is on by default. It changes only the display:
    :func:`numval`, :func:`round` and later calculations use the same unit
    either way. Turn it off to see the typed unit, or the SI unit without a
    prefix. Changing it changes new results and editor previews; the history
    keeps the lines that each calculation was saved with.
    See :ref:`unit-display-policy` for the rules.

    .. versionadded:: 1.2
* :guilabel:`Copy new results automatically`
    Automatically copy each newly evaluated result to the clipboard.
* :guilabel:`Skip clear history confirmation`
    Clear the history and unfinished expression without asking for confirmation.
    Session variables, functions, and units are kept. This applies to
    :menuselection:`Edit --> Clear History`, :kbd:`Ctrl+L` (:kbd:`Cmd+L`
    on macOS), and the clear commands in the tab and result display context
    menus. This option is off by default and is shared by all windows.
* :guilabel:`Simplify displayed expressions`
    When enabled (default), SpeedCrunch adds an extra symbolic line before
    numeric results, simplifying the interpreted expression for readability
    (for example, combining repeated factors into powers, collecting like
    terms, also inside parentheses, and folding simple constant terms). For
    example, ``(2 cos(pi) + 4 cos(pi)) / 2`` simplifies to ``3 · cos(π)``.
    This interpreted line also makes implicit-multiplication
    association explicit. Disable this option to keep only the unsimplified
    interpreted expression and numeric results. Changing it changes new
    results and editor previews; the history keeps the lines that each
    calculation was saved with.

    An extra line appears only when there is a useful reduction. For example,
    ``ans / 9`` stays as written instead of becoming ``1 / 9 · ans``.

    Entering the expression ``2.1 − 1 cos(pi)^2 cos(pi) 5 cos pi  / −cos^2(pi) + 3.4``
    gives the following interpretation and simplification:

    .. code-block:: text

      2.1 − 1 ⋅ cos²(π) ⋅ cos(π) ⋅ 5 ⋅ cos(π) / (−cos²(π)) + 3.4
      = 5 ⋅ cos²(π) + 5.5
      = 10.5

    .. versionadded:: 1.0


Editing
+++++++

These settings are in :menuselection:`Settings... --> Editing`, on the
:guilabel:`Input` and :guilabel:`Autocomplete` tabs.

* :guilabel:`Automatic input adjustments`
    Automatically replace operators, adjust spacing, insert closing brackets,
    convert powers to superscripts, and restrict input to valid characters.
    Turn it off to keep typed and pasted characters as entered.
    Tab still accepts the selected completion. Digit grouping
    and automatic insertion of ``ans`` follow their own settings. Pasting
    several lines evaluates each expression as usual.
    Invalid expressions can be entered, but still report an error when evaluated.

    This option is enabled by default. Changes apply to all open
    editors and are saved between launches. Switching modes leaves existing
    text unchanged.

    The :ref:`Plots dock <plots>` uses this option for typed operators and
    superscript powers.

    .. versionadded:: 1.1

.. _automatic_result_reuse:

* :guilabel:`Auto-insert ans`
    If a new expression starts with ``+``, ``-``, ``*``, or ``/``, SpeedCrunch inserts ``ans`` first.
    For example, type ``+3`` and you get ``ans+3``. This option is off by default.
* :guilabel:`Group digits in input`
    Group digits as you type, using the separator and grouping pattern selected
    in :menuselection:`Settings... --> Numbers & Angles --> Number format`. For example, ``1000``
    appears as ``1 000`` with a space grouping format or ``1,000`` with a comma
    grouping format. This option is enabled by default. A number format with
    no grouping adds no separators.

    Integer digits are grouped in threes for decimal and octal numbers,
    or in fours for binary and hexadecimal numbers. The Indian format uses
    3-2-2 grouping. Fractional digits are grouped only when the selected format
    includes fractional grouping. Scientific exponents are left unchanged.
    The separators only affect how the input looks, so copying the expression
    keeps the original text.

    This setting works even when syntax highlighting is disabled.

    .. versionadded:: 1.1

* :guilabel:`Blinking cursor`
    Make the cursor blink in the expression editor. This option is enabled
    by default. Turn it off for a steady cursor. Changes apply
    to all open session panes and windows, and the choice is saved between
    launches.

    .. versionadded:: 1.1

* :guilabel:`Escape clears editor`
    Press :kbd:`Escape` to clear the focused expression editor. If a popup or
    result preview is open, Escape dismisses it first. Press Escape again to
    clear the expression. Cancelling a history edit still works as usual.
    This option is off by default and is saved between launches. Changes apply
    to all session panes and windows.

    .. versionadded:: 1.1

* :guilabel:`Keep expression after evaluation`
    If selected, the entered expression remains in the editor after evaluating it.

* :guilabel:`Autocomplete`
    Controls how suggestions are accepted and which names appear in editor
    autocompletion.

    * ``Accept with Enter`` lets :kbd:`Enter` insert the current suggestion
      without first selecting it with the arrow keys. It is off by default.
      When no autocomplete popup is open, Enter still evaluates the expression.
      Tab always accepts the current suggestion. The setting is saved between
      launches and applies to all session panes and windows.

      .. versionadded:: 1.1

    The following suggestion categories are all enabled by default:

    * ``Built-in functions`` includes built-in function names.
    * ``Built-in variables`` includes built-in constant names.
    * ``Units`` includes spelled-out unit names (for example, ``meter``).
    * ``User functions`` includes user-defined function names.
    * ``User variables`` includes user-defined variable names.

    Outside unit brackets, each suggestion is marked with a letter for its
    kind: *f* for functions, *x* for variables and *k* for built-in
    constants. Unit suggestions inside ``[ ]`` have no marker.

    .. versionadded:: 1.0

* :guilabel:`Up/down arrow history`
    Controls whether :kbd:`Up` and :kbd:`Down` in the editor navigate history:

    * ``Never`` always moves the cursor inside the editor.
    * ``Always`` (default) always navigates history.
    * ``Only for Single-Line Expressions`` navigates history only when the
      expression fits in one visual line; otherwise, it moves the cursor.

    .. versionadded:: 1.0

User Interface Settings
+++++++++++++++++++++++

These settings are in :menuselection:`Settings... --> Appearance`, on the
:guilabel:`Theme`, :guilabel:`Style` and :guilabel:`History` tabs.

* :menuselection:`Settings... --> Appearance --> Theme`
    Choose the theme. Themes are listed in :guilabel:`Light Themes` and
    :guilabel:`Dark Themes` groups. Selecting a theme updates the preview
    at once, and the new theme waits for :guilabel:`Apply` or :guilabel:`OK`
    like the other settings. The preview also shows a new
    :guilabel:`Font` before you apply it. When no saved theme preference
    exists, as on first launch, SpeedCrunch uses the *One Dark* theme.

    The :guilabel:`Preview` area shows representative result-display and
    editor content so that syntax-highlighting, result, and background colors
    are visible while editing. The selected ``background`` color generates
    nearby OKLCH surface colors for the expression editor and surrounding
    application chrome, followed by progressively offset surface colors for
    dock titles, dock controls and table headers, dock search and content
    areas, pane splitters, and scrollbars. It also generates the
    primary/accent color unless the theme specifies a ``primary`` color.

    Text on generated surfaces, including docks and popups, targets a contrast
    ratio of at least 10:1 against its own background. SpeedCrunch keeps a tint
    from the theme where possible. If a surface cannot reach that ratio, it
    uses black or white, whichever gives better contrast.

    The :guilabel:`Colors` area provides per-role color selection buttons showing
    both the ``#RRGGBB`` value and the actual color. Changing any color creates a
    custom theme based on the current selection. Apply it like any theme.

    The tab also includes:

    * :guilabel:`Import...` to copy a theme JSON file into SpeedCrunch's
      user theme directory and refresh the theme lists;
    * :guilabel:`Export...` to save the current theme as JSON in the same user
      theme directory.

    Import and export write their files at once, even before you click
    :guilabel:`Apply`. They refuse theme names that collide with built-in
    themes. Import asks for confirmation before overwriting an existing custom
    theme.

    SpeedCrunch also supports loading additional theme files from the following
    directory:

    * Windows: :file:`C:/Users/<USERNAME>/AppData/Roaming/SpeedCrunch/color-schemes/`
    * Linux/Unix: :file:`~/.local/share/SpeedCrunch/color-schemes/`
    * Linux (Flatpak): :file:`~/.var/app/org.speedcrunch.SpeedCrunch/data/SpeedCrunch/color-schemes/`
    * OS X: :file:`~/Library/Application Support/SpeedCrunch/color-schemes/`
    * Portable version (any OS): :file:`color-schemes` subdirectory in the
      application directory.

    Theme files use JSON and map role names to color values. Supported role names are:
    ``number``, ``parens``, ``list``, ``unit``, ``result``, ``comment``,
    ``function``, ``operator``, ``variable``, ``separator``, ``background``,
    and optional ``primary``. The editor surface and scrollbar colors are
    generated from ``background``.
    For the full schema, see :doc:`theme_json_schema`.

    .. versionadded:: 1.0
       The :menuselection:`Theme...` dialog, including live preview and JSON import/export.

    .. versionchanged:: 1.3
       The theme dialog became the :guilabel:`Theme` tab of the Settings dialog.

* :menuselection:`Settings... --> Appearance --> Style --> Style preset`
    Apply a set of appearance choices in one step:

    * :guilabel:`Classic` uses the system appearance for menus, docks, the
      user manual, the status bar, and tooltips, with Classic input, results,
      and keypad styles.
      It gives SpeedCrunch an appearance similar to version 0.12.
    * :guilabel:`Modern` uses the SpeedCrunch theme for menus, docks, the
      user manual, the status bar, and tooltips, with Modern input, results,
      and keypad styles.
    * :guilabel:`Hybrid` matches :guilabel:`Classic`, except that docks and the
      user manual use the SpeedCrunch theme.

    The list shows which preset matches the individual style settings. It shows
    :guilabel:`Custom` when no preset matches. :guilabel:`Custom` is an
    indicator, not a selectable preset. Changing an individual setting updates
    the preset automatically, including when you restore a matching
    combination by hand.

    Presets apply to all windows. They keep the selected color
    theme, System Color Mode, fonts, keypad layouts and zoom levels, dock
    positions, and visibility choices.

    SpeedCrunch starts with :guilabel:`Classic` the first time it runs, and
    :guilabel:`Reset All Settings...` applies it again. Existing settings
    stay as they are when you upgrade, so earlier installations keep their
    appearance. SpeedCrunch identifies the matching preset without changing
    your appearance.

    .. versionadded:: 1.2

* :menuselection:`Settings... --> Appearance --> Theme --> System color mode`
    Choose the light or dark appearance for controls that use the system style:

    * :guilabel:`Follow System` (the default) follows the operating system's
      current appearance, including automatic light and dark changes.
    * :guilabel:`Light` keeps the system controls light.
    * :guilabel:`Dark` keeps the system controls dark.

    It affects menus, docks, and the status bar when their appearance is set to
    :guilabel:`System`, along with other native controls and dialogs. It does not
    change the selected SpeedCrunch theme or the Input and Results appearance.

    Windows 10's native control style has no dark version. While the appearance
    is dark there, SpeedCrunch draws its controls and dialogs with Qt's Fusion
    style instead. Menus, panels and lists keep the native sizes and spacing,
    and shortcut letters are still underlined only after pressing :kbd:`Alt`.

    A system high-contrast accessibility theme may take precedence over the
    selected light or dark mode, depending on platform support.

    .. versionadded:: 1.2

* :menuselection:`Settings... --> Appearance --> Style --> Menus`
    Choose how menus look:

    * :guilabel:`System` uses the system's menu colors and styling,
      including highlighted and disabled items. With :guilabel:`Follow System`
      selected under :menuselection:`System Color Mode`, menus follow changes
      to the system theme while SpeedCrunch is running.
    * :guilabel:`SpeedCrunch Theme` uses the selected SpeedCrunch
      theme for menu backgrounds and text, including highlighted items.
      Menu icons also follow the theme's text colors. In popup menus, disabled
      labels, shortcut hints, and icons appear dimmed.

    This setting applies to the menu bar shown inside the application window,
    dropdown menus, context menus, and dropdown lists in attached and floating
    docks that use the SpeedCrunch theme. Closed dropdown controls follow the
    :menuselection:`Docks` setting.
    The macOS system menu bar keeps its native appearance.
    Popup menus drawn by Qt can look slightly different from native macOS menus.
    On GNOME, popup menus use the GTK theme's popup hover colors when GTK is
    available and System Color Mode is set to :guilabel:`Follow System`.
    Otherwise they use Qt's system palette.
    The choice applies to all SpeedCrunch windows and is saved between launches.

    Selections in the expression editor and result display use the SpeedCrunch
    theme. Dock list selections follow the :menuselection:`Docks` setting.

* :menuselection:`Settings... --> Appearance --> Style --> Docks`
    Choose how attached and floating docks look, including their title bars:

    * :guilabel:`System` uses the system's colors and widget styles for lists,
      search fields, dropdown controls, scrollbars, dock title bars, and the tabs
      used to switch between overlapping docks.
      Close and float buttons use the system style. Dropdown lists also
      use the system appearance, regardless of the :menuselection:`Menus` choice.
      The Formula Book and bitfield use system colors as well. Formula and
      navigation links use the system link color directly. On bits use the system
      selection colors, with a separate hover color for off bits.
    * :guilabel:`SpeedCrunch Theme` uses the selected SpeedCrunch
      theme for dock content, title bars, and tabs, including list selections and
      search fields.

    The Plots chart and controls follow this setting. The choice applies to all
    SpeedCrunch windows and is saved between launches. With :guilabel:`Follow System`
    selected under :menuselection:`System Color Mode`, system colors follow changes
    to the system theme while SpeedCrunch is running.

    .. versionadded:: 1.1

* :menuselection:`Settings... --> Appearance --> Style --> Status bar`
    Choose how the status bar looks:

    * :guilabel:`System` uses the system's palette and widget styles for the
      status bar, its labels, and its buttons. With :guilabel:`Follow System`
      selected under :menuselection:`System Color Mode`, colors follow changes
      to the system theme while SpeedCrunch is running.
    * :guilabel:`SpeedCrunch Theme` uses the selected SpeedCrunch
      theme for the status bar background and text.

    The choice applies to all SpeedCrunch windows and is saved
    between launches. Popup menus follow the :menuselection:`Menus` setting.
    Show or hide the status bar with :menuselection:`View --> Status Bar`.

    .. versionadded:: 1.1

* :menuselection:`Settings... --> Appearance --> Style --> Tooltips`
    Choose how tooltips and popup lists look. This includes the current result,
    function hints, the function and constant lists in the input field, and the
    tooltips in the keypad, session tabs, results, and docks:

    * :guilabel:`System` uses the system style. The tooltips and lists look
      like those in other apps, and they change when the system theme changes.
    * :guilabel:`SpeedCrunch Theme` uses the colors of the
      selected SpeedCrunch theme.

    The change applies to all SpeedCrunch windows. SpeedCrunch keeps
    it the next time it starts.

    .. versionadded:: 1.2

* :menuselection:`Settings... --> Appearance --> Style --> Input and results`
    Choose the layout of the expression editor and result display:

    * :guilabel:`Modern` uses a rounded input box with compact
      padding and a small gap around it. History aligns with the left edge of
      the box.
    * :guilabel:`Classic` uses a compact, full-width editor directly below the
      results and a small history gutter. All editors use the Modern input
      background color across the whole input area. Text and editor popups
      share a small inset from the edge, with enough space below
      the input for rounded window corners. A top line marks the active pane,
      using the same thickness and accent color as the Modern outline.
      This line is hidden when there is only one window and one pane,
      regardless of how many session tabs it contains.
      Vertical pane dividers remain visible through the input area.

    Both styles keep the same editing features, including input that grows as
    expressions wrap. The input grows to five visible lines, then scrolls to
    keep the cursor in view. Line spacing follows the selected font.
    The choice applies to every window and pane and is saved
    between launches.

    .. versionadded:: 1.1

* :menuselection:`Settings... --> Appearance --> Theme --> Font`
    Select the font to use for the expression editor and result display.
    The dialog shows the name of the font in the font itself. The macOS
    system font shows as :guilabel:`System Font`. On macOS 27 and later,
    SpeedCrunch uses Qt's font dialog.

* :menuselection:`Settings... --> Appearance --> Style --> Keypad`
    Choose the shape and spacing of the keypad buttons:

    * :guilabel:`Classic` uses shallow rectangular buttons with smaller gaps,
      similar to the keypad in SpeedCrunch 0.12.
    * :guilabel:`Modern` keeps the larger square buttons.

    The choice applies to all windows and is saved between launches.
    It works with every preset and custom keypad. Each window keeps its own
    layout, selected from :menuselection:`View --> Keypad`, and zoom level,
    selected from :menuselection:`Settings... --> Keypad --> Zoom`.

    .. versionadded:: 1.1

* :menuselection:`Settings... --> Appearance --> History --> Syntax highlighting`
    Enable or disable syntax highlighting.
* :menuselection:`Settings... --> Appearance --> History --> Hover highlighting`
    Enable or disable hover highlighting.
* :menuselection:`Settings... --> Appearance --> History --> Align results to bottom`
    Show calculations just above the expression editor, so the latest result
    stays close to where you type. New calculations are still added below
    older ones, and the history moves up as it grows. When the result display
    is full, it scrolls as usual. The option is off by default.

    .. versionadded:: 1.3
* :menuselection:`Settings... --> Appearance --> History --> Show results on one line`
    In history, show the expression and all result formats on the same line,
    for example ``120 / 8 = 15``. Live previews also show all result formats
    on one line. Long lines still wrap. In history, a comment moves to the end
    of the row unless :menuselection:`Comments Above Calculations` is on.
    A blank line still separates the calculations. Double-click a part of the
    row to use it, as you would double-click a line.
    :menuselection:`Copy --> Calculation` in the context menu and the
    HTML and plain text exports use the rows. Saved sessions and the MathML,
    LaTeX and PDF exports do not change. The option is off by default.

    .. versionadded:: 1.3
* :menuselection:`Settings... --> Appearance --> History --> Comments above calculations`
    Show the comment of an expression on its own line above the calculation,
    so it reads like a heading. For example, ``120/8 ? rent per week`` shows
    ``? rent per week`` on the first line and ``120 / 8`` below it. This
    works with and without :menuselection:`Show results on one line`.
    A calculation that is only a comment does not change. Double-click the
    comment line to use the whole expression with its comment, as you would
    double-click the expression. :menuselection:`Copy --> Calculation` and
    the HTML and plain text exports include the comment line. Saved sessions
    and the MathML, LaTeX and PDF exports do not change. The option is off by
    default.

    .. versionadded:: 1.3
* :menuselection:`Settings... --> General --> Language`
    Select the user interface language.

Export Settings
+++++++++++++++

In :menuselection:`Settings... --> Export --> Layout`, the
:guilabel:`PDF, MathML, and LaTeX` group has these settings.

* :guilabel:`Show title` shows the session name at the top. It is on by default.
* :guilabel:`Comments` appear above the calculation by default. You can put
  them below the calculation or hide them.
* :guilabel:`Separator` adds a line before each entry. It is on by default.
* :guilabel:`Calculations` puts the expression and its results on one line by
  default. Choose :guilabel:`Multiline` to use more than one line.

:guilabel:`Show page numbers` is in the :guilabel:`PDF and LaTeX` group.
It is on by default.

.. versionadded:: 1.3

The :guilabel:`PDF` group on the :guilabel:`Layout` tab has three settings.

* :guilabel:`Paper size`
    The paper size of the PDF: A3, A4, A5, Letter, Legal or Tabloid. By
    default, SpeedCrunch uses Letter when the system uses US units, and A4
    in other places.

    .. versionadded:: 1.3
* :guilabel:`Orientation`
    :guilabel:`Portrait` pages are taller than they are wide.
    :guilabel:`Landscape` pages are wider than they are tall, so long
    calculations have more room. The default is :guilabel:`Portrait`.

    .. versionadded:: 1.3
* :guilabel:`Resolution`
    The resolution of the PDF, from 72 to 1200 dpi. The PDF keeps text and
    math as text and lines, not as pixels, so they stay sharp at any
    resolution. A higher resolution places them more exactly. The default is
    300 dpi.

    .. versionadded:: 1.3


Help
----

* :menuselection:`Help --> User Manual`
    Open the offline manual. Use the search field at the top to search the
    whole manual, then select a result to open that section. On macOS, the
    Help menu search also finds manual sections.

    To find text on the current page, press :kbd:`Ctrl+F` (:kbd:`Command+F` on
    macOS). Use :guilabel:`Next` and :guilabel:`Previous` to move between matches.

* :menuselection:`Help --> App Diagnostics`
    Show system information and app settings. Use :guilabel:`Copy to Clipboard`
    to share the report when reporting a problem.

* :menuselection:`Help --> About SpeedCrunch`
    Show the SpeedCrunch version, the short source commit hash in parentheses,
    the Qt version, and the operating system and its version, in that order. Portable builds
    display ``Portable`` next to the SpeedCrunch version. Builds made from a source
    archive without Git information leave out the commit hash.

* :menuselection:`Help --> Check for Updates`
    Trigger an update check and show information when a newer version is available.
    Update checks are enabled in official SpeedCrunch builds. Other distributors
    can choose whether to enable them. When enabled, this menu entry is available
    and SpeedCrunch also checks for updates after the window first paints,
    at most once a week.
    Each network request has a five-second deadline, including redirects.
    Receiving data does not extend that deadline.
    Oversized update responses are rejected before their contents are parsed
    or saved.
    Closing a window requests that its update worker stop. Cleanup finishes
    in the background, without making the window wait for network setup.
    See :file:`BUILDING.md` at the repository root for build options and
    package provider guidance.

    .. versionadded:: 1.0


Keyboard Shortcuts
------------------

Choose :menuselection:`Settings... --> Shortcuts` to change keyboard
shortcuts. Type in the search field of the Settings dialog to find an action by
its name, its menu category, or the shortcut shown in the list. Click an action's box in the :guilabel:`Custom` column, then press the keys
you want to use. You can also double-click the action to focus its box.
Recording finishes after a short pause or when you move to another box.
Click :guilabel:`Apply` or :guilabel:`OK` to save your changes.

The :guilabel:`Default` column shows the original bindings. The
:guilabel:`Custom` boxes show :guilabel:`Use default` until you change an action's
shortcut. They show :guilabel:`Disabled` when you explicitly clear the binding.
Notation and precision shortcuts are grouped under :guilabel:`Settings / Results`
in the list. :guilabel:`Settings...` itself is under :guilabel:`Edit`.

Each action can have one custom shortcut. A shortcut may be a single key
combination or a sequence of up to four combinations, such as :kbd:`Ctrl+K`
followed by :kbd:`Ctrl+C`. Some existing defaults have alternatives, such as
:kbd:`Ctrl+N` and :kbd:`Ctrl+T` for a new tab. Those alternatives remain available
until you assign a custom shortcut to that action.

If a shortcut is already assigned, SpeedCrunch lists the conflicting actions.
Choose :guilabel:`Reassign` to remove their conflicting bindings and use the
shortcut for the selected action. Sequences also conflict when one begins with
the complete shortcut of another action. Other bindings for those actions are
kept. SpeedCrunch cannot detect shortcuts that the operating system or another
application intercepts before they reach it.

Open the menu beside an action's box and choose :guilabel:`Disable Shortcut`
to leave it without a binding, or :guilabel:`Restore Default` to restore its
original shortcuts. Clearing a custom shortcut with the box's clear button
also disables it. Use :guilabel:`Restore All Defaults` to restore every shortcut.
Changes take effect in all open windows when you click :guilabel:`Apply` or
:guilabel:`OK`, and are
saved for later launches. :guilabel:`Cancel` discards changes made since the last
click on :guilabel:`Apply`.
:menuselection:`Settings... --> General --> Reset All Settings...` also
restores the default shortcuts.

The configurable actions include session commands, clipboard and editing
commands, dock visibility, keypad presets and zoom, pane splitting, tab
navigation, focus navigation, selected calculation settings, and manual help.
The expression editor also provides these actions:

* :guilabel:`Search Constants`.
* :guilabel:`Previous History Expression` and :guilabel:`Next History Expression`.
  Their default arrow keys follow :menuselection:`Settings... --> Editing --> Input --> Up/down arrow history`. A custom shortcut recalls history directly.
* :guilabel:`Zoom In` and :guilabel:`Zoom Out`, also available in the
  :menuselection:`View` menu.
* Result scrolling by page or line, and scrolling to the first or last result.

The expression editor actions work while the expression editor has focus.
Evaluation with :kbd:`Enter`, ordinary cursor movement, text selection, and
popup controls keep their usual keys. For example, :kbd:`Escape` still dismisses
a popup, and its arrow keys still move through the suggestions. Appearance
preferences and other settings without configurable shortcuts remain available
from their menus.

The following list shows the default shortcuts. On macOS, the dialog displays
the native Command and other modifier symbols.

.. versionadded:: 1.2
   Configurable keyboard shortcuts.

Editing
+++++++
* :kbd:`Ctrl+O`
    Open session.
* :kbd:`Ctrl+Q`
    Quit SpeedCrunch (:kbd:`Cmd+Q` on macOS).
* :kbd:`Ctrl+N`
    Create a new session in the current session pane.
* :kbd:`Ctrl+T` (:kbd:`Cmd+T` on macOS)
    Create a new session tab in the current session pane.
* :kbd:`Ctrl+Shift+N` (:kbd:`Cmd+Shift+N` on macOS)
    Create a new private tab in the current session pane.
* :kbd:`Ctrl+Shift+T` (:kbd:`Cmd+Shift+T` on macOS)
    Reopen the most recently closed session tab.
* :kbd:`Ctrl+W` (:kbd:`Cmd+W` on macOS)
    Close the active session tab.
* :kbd:`Ctrl+L` (:kbd:`Cmd+L` on macOS)
    Clear the active session's history and unfinished expression, keeping its
    variables, functions, and units. Ask for confirmation unless
    :menuselection:`Settings... --> Results --> Behavior --> Skip clear history confirmation`
    is checked.
* :kbd:`Ctrl+C`
    Copy selected text to clipboard.
* :kbd:`Ctrl+R`
    Copy last result to clipboard.
* :kbd:`Ctrl+V`
    Paste from clipboard.
* :kbd:`Ctrl+A`
    Select entire expression.
* :kbd:`Ctrl+(` or :kbd:`Ctrl+)`
    Wrap the current selection in parentheses. If no text is selected, the entire expression is wrapped.

Session Tabs
++++++++++++

* :kbd:`Cmd+Alt+Left` and :kbd:`Cmd+Alt+Right` (macOS)
    Move to the previous or next session tab or pane.
* :kbd:`Ctrl+Page Up` and :kbd:`Ctrl+Page Down` (Windows/Linux)
    Move to the previous or next session tab or pane.

Widgets and Docks
+++++++++++++++++

* :kbd:`Ctrl+1`
    Show/hide formula book.
* :kbd:`Ctrl+2`
    Show/hide constants widget.
* :kbd:`Ctrl+3`
    Show/hide functions widgets.
* :kbd:`Ctrl+4`
    Show/hide variables widget.
* :kbd:`Ctrl+5`
    Show/hide user functions widget.
* :kbd:`Ctrl+6`
    Show/hide user units widget.
* :kbd:`Ctrl+7`
    Show/hide history widget.
* :kbd:`Ctrl+8`
    Show/hide bit field dock.
* :kbd:`Ctrl+9`
    Show/hide units widget.
* :kbd:`Ctrl+B`
    Show/hide the status bar.
    The status bar provides quick selectors for the angle mode, the notation,
    and the precision, which the Settings dialog also changes. On narrow
    windows, selectors that
    do not fully fit are hidden automatically. Status bar visibility is set
    separately for each window; the main menu always shows and changes the
    setting for the active window. Angle mode, notation, and precision selections
    are also retained separately for each window.

Scrolling
+++++++++

* :kbd:`Page Up` and :kbd:`Page Down`
    Scroll the result window page-wise.
* :kbd:`Shift+Page Up` and :kbd:`Shift+Page Down`
    Scroll the result window line-wise.
* :kbd:`Cmd+Page Up` and :kbd:`Cmd+Page Down` (macOS)
    Scroll to the top or bottom of the result window.

Focus Navigation
++++++++++++++++

* :kbd:`F6` and :kbd:`Shift+F6`
    Move focus forward or backward between the expression editor and visible dock controls.
    Focus navigation applies to the current window, including its floating docks.


Notation
++++++++

* :kbd:`F2`
    Set result notation to automatic decimal.
* :kbd:`F3`
    Set result notation to fixed-point decimal.
* :kbd:`F4`
    Set result notation to engineering decimal.
* :kbd:`F5`
    Set result notation to scientific decimal.
* :kbd:`F7`
    Set result notation to octal.
* :kbd:`F8`
    Set result notation to hexadecimal.
* :kbd:`F9`
    Set result notation to sexagesimal.
* :kbd:`F10`
    Set result notation to binary.

    .. versionadded:: 1.0
    
Various
+++++++

* :kbd:`F1`
    Show context help (dismiss with :kbd:`Escape`).

    .. versionadded:: 0.12

* :kbd:`F11`
    Toggle full screen.
* :kbd:`Ctrl` + mouse wheel, :kbd:`Shift` + mouse wheel, or :kbd:`Shift+Up` and :kbd:`Shift+Down`
    Change the font size.
    The keyboard bindings can be changed with :guilabel:`Zoom In` and
    :guilabel:`Zoom Out` in :menuselection:`Settings... --> Shortcuts`.
* :kbd:`Ctrl+Shift` + mouse wheel
    Change the window opacity.

    .. versionadded:: 0.12


.. rubric:: Footnotes

.. [#f1] Starting with SpeedCrunch 0.12, the session format is based on `JSON <json_>`_. Previous
         versions used a simple custom text format.

.. _json: http://json.org/
