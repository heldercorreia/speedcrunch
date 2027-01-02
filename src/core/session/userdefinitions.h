// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef CORE_USERDEFINITIONS_H
#define CORE_USERDEFINITIONS_H

#include <QList>

/*
{
  "$schema": "https://json-schema.org/draft/2020-12/schema",
  "$id": "https://speedcrunch.org/schemas/user-definitions.json",
  "title": "SpeedCrunch User Definitions",
  "type": "object",
  "required": ["startupDefinitions"],
  "additionalProperties": false,
  "properties": {
    "startupDefinitions": {
      "type": "array",
      "items": { "type": "string" }
    }
  }
}
*/

class Session;
class Settings;
class QString;

namespace UserDefinitions {
inline constexpr const char* kStartupDefinitionsJsonKey = "startupDefinitions";

enum class ImportMode { Apply, Check };

struct ImportResult {
    int variables = 0;
    int functions = 0;
    int units = 0;
    QList<int> ignoredLineNumbers;
};

ImportResult importInto(Session& session, const QString& text, bool overwriteExisting,
                        ImportMode mode = ImportMode::Apply);
void loadInto(Settings* settings);
// The file that loadInto() reads and saveFrom() writes.
QString filePath();
// Returns false and keeps the previous file if the definitions cannot be saved.
bool saveFrom(const Settings* settings);
}

#endif // CORE_USERDEFINITIONS_H
