.. meta::
   :description: Draw functions, equations, inequalities, parametric and polar curves in SpeedCrunch, trace curves, and set axes, grids and logarithmic scales.

.. _plots:

Plots
=====

Choose :menuselection:`Session --> New Plot Tab` and enter an expression in ``x``, an
equation or inequality in ``x`` and ``y``, a parametric curve in ``t``, or a
polar curve in ``θ`` in the field. Press :kbd:`Enter` to insert a blank row
below the current expression. For example, enter ``sin(x)``, then add
``x^2 + y^2 = 1``, ``(cos(t); sin(t))`` and ``r = 1 + cos(θ)`` to the same chart. Plots recognizes the kind of each expression from what you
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
when several curves are visible. Press :kbd:`Up` or :kbd:`Down` to move the
focus to the same control in the row above or below. With the drag handle
focused, press :kbd:`Alt` (:kbd:`Option` on macOS) with :kbd:`Up` or
:kbd:`Down` to move the row.

Use ``x`` for the horizontal coordinate. An expression without ``=``, such
as ``sin(x)``, draws the curve ``y = sin(x)``. Writing ``y = sin(x)`` gives
the same curve. Call functions with an argument, such as ``sin(x)``.
Plots can use global variables and units from
:menuselection:`Settings... --> User Definitions`. They cannot use
``ans``, user functions, or local definitions from a calculation tab.

Plot sessions
-------------

Each plot has its own tab. Drag a tab to another pane or window to move it.
To compare two plots side by side, drag one tab to the side of a pane.
Use :menuselection:`Session --> Clone...` to try changes on a copy.
:menuselection:`Session --> Open...` lists saved plots and calculations.
Plot sessions are always saved. Private tabs are for calculations only.

A new plot starts with the window's angle unit. Click :guilabel:`Angle unit...`
on the chart toolbar to change it for **all expressions in this plot**.
For example, ``sin(90)`` is 1 in degrees. Changing the angle mode on the
status bar affects calculations and leaves existing plots alone.

* :menuselection:`Edit --> Clear Expressions` removes all rows and keeps the
  view and angle unit.
* :guilabel:`Reset pan and zoom` on the chart toolbar restores the default
  ranges for the current scales. It keeps expressions and grid settings.
* :menuselection:`Session --> Reset` clears the expressions and restores the
  settings of a new plot after you confirm.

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
  maximum. Both fields accept scientific notation, such as ``1e-2``. A linear
  axis stays within −100 and 100, and shows at least 0.02 and at most 200
  units. The smallest span gives −0.01 to 0.01 when centered at zero. See
  :ref:`plot-log-axes` for the limits of a logarithmic axis. The dialog
  explains invalid bounds so you can correct them. With :guilabel:`1:1` on,
  changing the range of one axis adjusts the other.
  :guilabel:`Restore Defaults` sets the fields to linear scales with bounds
  from −10 through 10, no grid, and the polar grid to its defaults. The chart
  shows each change as you make it. :guilabel:`Cancel` takes them all back.
* Use :guilabel:`Reset pan and zoom` to restore the default view. It starts with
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
-------------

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
------------------

Turn on :guilabel:`Intersections` to mark where enabled curves meet each
other and the axes in the visible chart. You can use Cartesian functions,
equations, inequality boundaries, parametric curves, and polar curves
together. The chart can show points where curves cross or just touch. It
also checks included endpoints and curves that reduce to a single point.
Plots saves your choice and lets you use :guilabel:`Trace` at the same time.

One curve is enough to find where it meets the axes. For example,
``x^2 - 2`` gets a marker at each of its two zeros and one at ``(0; -2)``.
An axis counts when its zero line is in view. A logarithmic scale has no
zero, so there is no axis to meet. A curve that runs along an axis has no
markers for the part they share.

Hover over a marker to read its coordinates. Click it to keep the readout
open. The readout shows the row number and color of each curve, and the
axes that go through the point. For parametric and polar curves, it also
shows the original parameter when available. Polar angles use the current
angle unit, and the radius keeps its sign. If two markers cover each other,
click again to cycle through them. With the chart focused, use :kbd:`Space`
or :kbd:`Shift+Space` to move between markers. Press :kbd:`Escape` or click
empty space to clear the readout.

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
-----------------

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
------------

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
------------------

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
----------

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
----------

:guilabel:`Fit curves` finds a view based on the enabled expressions.
:guilabel:`Reset pan and zoom` starts from the default ranges. Both keep the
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
----------------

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

A logarithmic axis shows values from 1e-100 to 1e100, at least 0.01 and at
most 12 decades at a time. A decade is the step from one power of ten to the
next. The default range of 0.01 through 100 spans four decades. 1e-6 through
1e6 is the widest view centered at 1, and about 0.9885 through 1.0116 the
narrowest one. In :guilabel:`Axes & grid...`, both bounds must be positive,
and the maximum must be at least 1.023293 (10^0.01) and at most 1e12 times
the minimum. The arrows of a field change a logarithmic bound by a decade.
The fields keep the precision of the bounds, so :guilabel:`OK` without a
change keeps the view as it is.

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

SpeedCrunch saves each plot as a :doc:`JSON file <plot_json_schema>` in
the ``plots`` folder next to ``sessions``. The file keeps the expressions
in order, including empty and unfinished rows, the last focused row, colors,
line styles, visibility, curve markers, angle unit, axes, grid settings, and
intersection mode. Choose :menuselection:`Session --> Open Plots Folder` to
see the files. Use :menuselection:`Session --> Export --> JSON` to save a
copy and :menuselection:`Session --> Import...` to open a copy.

The chart, controls, and autocomplete follow
:menuselection:`Settings... --> Appearance --> Style --> Docks`. The chart's
help popup follows :guilabel:`Tooltips` on the same tab.

.. versionadded:: 1.3
