.. meta::
   :description: Learn how SpeedCrunch saves plot expressions, colors, axis ranges, grids, and angle units in JSON.

.. _plot-json-schema:

Plot Session JSON Schema
========================

Each :ref:`plot <plots>` has a JSON file in the ``plots`` folder.
The file uses the same JSON Schema dialect as a calculation session and has
its own schema ID. The order of the rows in ``expressions`` is the order on
screen. The first row has index 0. An empty list opens with one blank row.

The angle unit codes are ``r`` for radians, ``d`` for degrees, ``g`` for gradians,
``t`` for turns, and ``v`` for revolutions. Axis bounds use the original
coordinates, even on a logarithmic axis. Polar grid angles are in turns.

Example
-------

.. code-block:: json

   {
     "$schema": "https://json-schema.org/draft/2020-12/schema",
     "$id": "https://speedcrunch.org/schemas/plot-v1.schema.json",
     "session": "Waves",
     "settings": { "angleUnit": "r" },
     "expressions": [
       { "expression": "sin(x)", "visible": true },
       { "expression": "cos(x)", "visible": true, "color": "#3070db", "lineWidth": 3 }
     ],
     "focusedExpression": 1,
     "view": { "grid": "cartesian" }
   }

Schema
------

.. code-block:: json

   {
     "$schema": "https://json-schema.org/draft/2020-12/schema",
     "$id": "https://speedcrunch.org/schemas/plot-v1.schema.json",
     "title": "SpeedCrunch Plot Session",
     "type": "object",
     "required": ["$schema", "$id", "session", "settings", "expressions", "focusedExpression", "view"],
     "properties": {
       "$schema": { "const": "https://json-schema.org/draft/2020-12/schema" },
       "$id": { "const": "https://speedcrunch.org/schemas/plot-v1.schema.json" },
       "session": { "type": "string", "minLength": 1 },
       "settings": {
         "type": "object",
         "required": ["angleUnit"],
         "properties": {
           "angleUnit": { "enum": ["r", "d", "g", "t", "v"] }
         }
       },
       "expressions": {
         "type": "array",
         "items": {
           "type": "object",
           "required": ["expression", "visible"],
           "properties": {
             "expression": { "type": "string" },
             "visible": { "type": "boolean" },
             "color": { "type": "string", "pattern": "^#[0-9a-fA-F]{6}$" },
             "lineWidth": { "type": "number", "minimum": 0.5, "maximum": 12 },
             "fillOpacity": { "type": "number", "minimum": 0, "maximum": 1 },
             "directionArrows": { "type": "boolean" },
             "startPoint": { "type": "boolean" },
             "endPoint": { "type": "boolean" },
             "polarRegion": { "type": "boolean" }
           }
         }
       },
       "focusedExpression": { "type": "integer", "minimum": 0 },
       "view": {
         "type": "object",
         "properties": {
           "range": {
             "type": "object",
             "required": ["xMin", "xMax", "yMin", "yMax"],
             "properties": {
               "xMin": { "type": "number" },
               "xMax": { "type": "number" },
               "yMin": { "type": "number" },
               "yMax": { "type": "number" }
             }
           },
           "xScale": { "const": "log10" },
           "yScale": { "const": "log10" },
           "equalAxes": { "type": "boolean", "default": true },
           "intersections": { "type": "boolean", "default": false },
           "grid": { "enum": ["cartesian", "polar"] },
           "polarGrid": {
             "type": "object",
             "properties": {
               "radialSpacing": { "const": "custom" },
               "radialStep": { "type": "number", "exclusiveMinimum": 0 },
               "radialStepText": { "type": "string" },
               "angularSpacing": { "const": "custom" },
               "angularStep": { "type": "number", "exclusiveMinimum": 0 },
               "angularStepNumerator": { "type": "integer" },
               "angularStepDenominator": { "type": "integer", "minimum": 1 },
               "circles": { "type": "boolean" },
               "rays": { "type": "boolean" },
               "radialLabels": { "type": "boolean" },
               "angularLabels": { "type": "boolean" }
             }
           }
         }
       }
     }
   }

SpeedCrunch leaves out settings that use their defaults. For example, a row
without ``lineWidth`` uses the default line thickness. An axis without a scale
uses a linear scale. A view without ``grid`` shows no grid.

.. versionadded:: 1.3
