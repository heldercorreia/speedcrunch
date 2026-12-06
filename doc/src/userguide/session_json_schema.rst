.. meta::
   :description: Understand the SpeedCrunch session JSON schema for calculation history, variables, user functions, custom units and startup definitions.

Session JSON Schema
===================

SpeedCrunch session files are JSON objects with stored calculation history,
session-local variables, user functions, user units, and global user-definition
startup lines. Session files include a schema identifier so JSON editors and
SpeedCrunch can associate them with the current SpeedCrunch session format.

Schema
------

.. code-block:: json

   {
     "$schema": "https://json-schema.org/draft/2020-12/schema",
     "$id": "https://speedcrunch.org/schemas/session-v1.schema.json",
     "title": "SpeedCrunch Session",
     "type": "object",
     "required": [
       "$schema",
       "$id",
       "session",
       "limit",
       "history",
       "variables",
       "functions",
       "units",
       "globals"
     ],
     "additionalProperties": false,
     "properties": {
       "$schema": {
         "const": "https://json-schema.org/draft/2020-12/schema",
         "description": "JSON Schema dialect identifier"
       },
       "$id": {
         "const": "https://speedcrunch.org/schemas/session-v1.schema.json",
         "description": "Session schema identifier"
       },
       "session": {
         "type": "string",
         "minLength": 1
       },
       "limit": {
         "type": "integer",
         "minimum": 0,
         "description": "Maximum stored history entries for this session; 0 means unlimited."
       },
       "history": {
         "type": "array",
         "items": {
           "$ref": "#/$defs/historyEntry"
         }
       },
       "variables": {
         "type": "array",
         "items": {
           "$ref": "#/$defs/variable"
         }
       },
       "functions": {
         "type": "array",
         "items": {
           "$ref": "#/$defs/userFunction"
         }
       },
       "units": {
         "type": "array",
         "items": {
           "$ref": "#/$defs/userUnit"
         }
       },
       "globals": {
         "type": "array",
         "items": {
           "type": "string"
         }
       }
     },
     "$defs": {
       "historyEntry": {
         "type": "object",
         "required": [
           "xpr",
           "itp",
           "rst",
           "ctx",
           "edt"
         ],
         "additionalProperties": true,
         "properties": {
           "xpr": {
             "type": "string"
           },
           "itp": {
             "type": "string"
           },
           "rst": {
             "$ref": "#/$defs/quantity"
           },
           "ctx": {
             "$ref": "#/$defs/evaluationContext"
           },
           "edt": {
             "type": "integer"
           },
           "adj": {
             "type": "string",
             "description": "Expression line shown with automatic input adjustments on."
           },
           "prt": {
             "type": "array",
             "items": {
               "type": "string"
             }
           }
         }
       },
       "evaluationContext": {
         "type": "object",
         "required": [
           "lns",
           "cpx",
           "ang",
           "uxp",
           "rnd"
         ],
         "additionalProperties": true,
         "properties": {
           "lns": {
             "type": "object",
             "required": [
               "main",
               "ext"
             ],
             "additionalProperties": false,
             "properties": {
               "main": {
                 "$ref": "#/$defs/resultLineContext"
               },
               "ext": {
                 "type": "array",
                 "maxItems": 4,
                 "items": {
                   "$ref": "#/$defs/resultLineContext"
                 }
               }
             }
           },
           "cpx": {
             "type": "string",
             "enum": [
               "off",
               "i",
               "j"
             ]
           },
           "ang": {
             "type": "string",
             "minLength": 1,
             "maxLength": 1
           },
           "uxp": {
             "type": "string",
             "minLength": 1,
             "maxLength": 1
           },
           "rnd": {
             "type": "string",
             "minLength": 1,
             "maxLength": 1
           },
           "pfx": {
             "type": "boolean"
           },
           "rus": {
             "type": "string",
             "enum": [
               "s",
               "t",
               "b"
             ]
           },
           "rtz": {
             "type": "boolean"
           },
           "smp": {
             "type": "boolean"
           }
         }
       },
       "resultLineContext": {
         "type": "object",
         "required": [
           "ntn",
           "prc",
           "cpx"
         ],
         "additionalProperties": false,
         "properties": {
           "ntn": {
             "type": "string",
             "minLength": 1,
             "maxLength": 1
           },
           "prc": {
             "type": "integer"
           },
           "cpx": {
             "type": "string",
             "minLength": 1,
             "maxLength": 1
           }
         }
       },
       "variable": {
         "type": "object",
         "required": [
           "id",
           "qty"
         ],
         "additionalProperties": false,
         "properties": {
           "id": {
             "type": "string"
           },
           "qty": {
             "$ref": "#/$defs/quantity"
           },
           "dsc": {
             "type": "string"
           },
           "fmt": {
             "type": "string"
           }
         }
       },
       "userFunction": {
         "type": "object",
         "required": [
           "id",
           "args",
           "xpr"
         ],
         "additionalProperties": false,
         "properties": {
           "id": {
             "type": "string"
           },
           "args": {
             "type": "array",
             "items": {
               "type": "string"
             }
           },
           "xpr": {
             "type": "string"
           },
           "itp": {
             "type": "string"
           },
           "dsc": {
             "type": "string"
           },
           "opcodes": {
             "type": "array",
             "items": {
               "$ref": "#/$defs/opcode"
             }
           },
           "constants": {
             "type": "array",
             "items": {
               "$ref": "#/$defs/cNumber"
             }
           },
           "identifiers": {
             "type": "array",
             "items": {
               "type": "string"
             }
           }
         }
       },
       "opcode": {
         "type": "object",
         "required": [
           "t",
           "i"
         ],
         "additionalProperties": false,
         "properties": {
           "t": {
             "type": "integer"
           },
           "i": {
             "type": "integer"
           },
           "text": {
             "type": "string"
           }
         }
       },
       "userUnit": {
         "type": "object",
         "required": [
           "id",
           "qty"
         ],
         "additionalProperties": false,
         "properties": {
           "id": {
             "type": "string"
           },
           "qty": {
             "$ref": "#/$defs/quantity"
           },
           "xpr": {
             "type": "string"
           },
           "itp": {
             "type": "string"
           },
           "dsc": {
             "type": "string"
           }
         }
       },
       "quantity": {
         "type": "object",
         "required": [
           "val"
         ],
         "additionalProperties": true,
         "properties": {
           "val": {
             "type": "string"
           },
           "symbolic": {
             "type": "string"
           },
           "val_digits": {
             "type": "string"
           },
           "val_imag_digits": {
             "type": "string"
           },
           "exact_expression": {
             "type": "string"
           },
           "approximate": {
             "type": "boolean"
           },
           "dim": {
             "type": "object",
             "additionalProperties": {
               "type": "string"
             }
           },
           "unit": {
             "type": "object",
             "additionalProperties": true
           },
           "unit_name": {
             "type": "string"
           },
           "unit_explicit": {
             "type": "boolean"
           },
           "unit_origin": {
             "type": "string",
             "enum": [
               "unknown",
               "derived",
               "typed",
               "semantic",
               "explicit",
               "legacy"
             ]
           },
           "typed_unit": {
             "type": "array",
             "minItems": 1,
             "maxItems": 4,
             "items": {
               "$ref": "#/$defs/typedUnitFactor"
             }
           },
           "typed_unit_state": {
             "type": "string",
             "enum": [
               "discarded",
               "unsupported"
             ]
           },
           "format": {
             "type": "object",
             "additionalProperties": true
           }
         }
       },
       "typedUnitFactor": {
         "type": "object",
         "required": [
           "unit",
           "exp"
         ],
         "additionalProperties": false,
         "properties": {
           "unit": {
             "type": "string"
           },
           "prefix": {
             "type": "string"
           },
           "exp": {
             "type": "integer",
             "minimum": -9,
             "maximum": 9,
             "not": {
               "const": 0
             }
           }
         }
       },
       "cNumber": {
         "type": "object",
         "required": [
           "value"
         ],
         "additionalProperties": true,
         "properties": {
           "value": {
             "type": "string"
           }
         }
       }
     }
   }

Notes
-----

* ``$schema`` identifies the JSON Schema draft used by the session metadata.
  SpeedCrunch session files use
  ``https://json-schema.org/draft/2020-12/schema``.
* ``$id`` identifies the SpeedCrunch JSON Schema for the session format:
  ``https://speedcrunch.org/schemas/session-v1.schema.json``. Newer versions
  of SpeedCrunch can add optional keys to history entries, evaluation contexts
  and quantities without a new ``$id``, so older versions can still open the
  file. A reader must ignore keys that it does not know, and must give a
  missing optional key its default value.
* ``session`` stores the session name. Empty names are normalized to ``main``
  by SpeedCrunch.
* ``limit`` stores the calculation history limit for the session. A value of
  ``0`` means unlimited history.
* ``history`` stores saved calculations. The compact field names preserve the
  existing session file format: for example ``xpr`` is the expression, ``rst``
  is the result quantity, and ``ctx`` is the evaluation context.
* ``val`` in a quantity stores its value with a fixed number of decimals.
  When that loses digits, as for 3 km/h in m/s or for a very small number,
  ``val_digits`` stores every digit of the value in scientific form, such as
  ``8.3333e-1``, and ``val_imag_digits`` the imaginary part when it is not
  zero. SpeedCrunch then reads the value from these keys, so it shows the
  same results again. A reader that does not know them reads ``val``.
* ``unit_explicit`` in a quantity is ``true`` when its unit came from an
  explicit conversion target such as ``-> W``. SpeedCrunch then shows that
  unit as written. Quantities saved by older versions have no
  ``unit_explicit`` field and keep showing their stored unit. In history,
  such a result keeps its unit only when a conversion target in its
  expression gives that same unit, as in ``2 * (2000 W -> W)``. A conversion
  elsewhere in the expression does not keep another unit, as in
  ``(2000 W -> W) / 1 V`` or ``(1 km -> m)^2``. SpeedCrunch can only guess
  this from the saved text, so when it is not sure, the result follows the
  display settings.
* ``unit_origin`` in a quantity records where its unit came from:
  ``typed`` for a unit as typed, ``derived`` for one made by a calculation,
  ``semantic`` for a kept name such as N·m or an approved simplification such
  as A for V/Ω or VA/V, ``explicit`` for a conversion target, ``unknown`` when
  that is not known, and ``legacy`` for a quantity saved by an older version,
  which is shown as stored. A unit made of several units with ``VA`` or
  ``var``, or with ``Hz`` and ``Bq`` or ``Gy`` and ``Sv``, such as ``W·VA⁻¹``
  or ``Hz·Bq⁻¹``, is saved in ``unit_name`` with the origin ``derived`` and
  read back unchanged. When ``unit_origin`` and
  ``unit_explicit`` disagree, ``unit_origin`` wins. Without ``unit_origin``,
  ``unit_explicit`` gives ``explicit`` or ``unknown``; without either, the
  origin is ``legacy``.
* ``typed_unit`` in a quantity stores the unit that its value was typed in,
  such as km/h for ``23324 km / h``, as a list of units with an optional
  prefix and a whole exponent: for example
  ``[{"unit": "metre", "prefix": "kilo", "exp": 1}, {"unit": "hour", "exp": -1}]``.
  The names are the registry names of units and prefixes, which do not change
  between releases. Kilowatt hours are saved as ``watt_hour`` with ``kilo``;
  the older ``kilowatt_hour`` is still read. Either way the result shows in
  ``kWh``, which never takes another prefix automatically, as for the unit
  name ``kWh``. It is only used to show results and never changes a value.
  ``typed_unit_state`` is ``discarded`` when the typed unit grew past four
  units or an exponent past 9, and ``unsupported`` when it cannot be stored,
  for example for angles, °C or user units. A quantity with the origin
  ``explicit`` and an ``unsupported`` typed unit, such as one converted to a
  user unit, is never taken for a built-in unit with the same name. A
  ``typed_unit`` with an unknown unit or prefix, a prefix the unit does not
  take, an exponent that is not a whole number from -9 to 9, more than four
  units, or another dimension than the quantity is read as ``unsupported``;
  the quantity itself is still read.
* ``pfx`` in an evaluation context records whether automatic SI prefix
  scaling was on when the history entry's lines were saved, and ``rus`` the
  result units setting: ``s`` for SI, ``t`` for as typed and ``b`` for as typed and SI.
  When either differs from the current setting, or is missing, SpeedCrunch
  shows the stored result again with the current settings. The saved lines
  and result do not change. Entries whose result has no unit leave both out,
  as these settings do not change them.
* ``rtz`` in an evaluation context is ``true`` when trailing zeroes were
  removed from the saved lines; it is left out otherwise. Like ``rnd``
  (rounding mode) and ``uxp`` (unit notation), it only changes how results
  look: when it differs from the current setting, SpeedCrunch shows the stored
  result again with the current setting, and the saved lines do not change.
* ``smp`` in an evaluation context is ``false`` when the saved lines were
  rendered without simplified expressions; it is left out otherwise, and a
  missing value means ``true``. Like ``rtz``, it only changes how results look:
  when it differs from the current setting, SpeedCrunch shows the stored result
  again with the current setting, and the saved lines do not change.
* ``variables``, ``functions``, and ``units`` store session-local user
  definitions. Definitions from global startup user definitions are stored in
  ``globals`` instead.
