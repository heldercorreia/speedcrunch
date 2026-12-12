// SPDX-FileCopyrightText: 2007-2010, 2013-2016, 2018, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef CORE_SETTINGSSTORAGE_H
#define CORE_SETTINGSSTORAGE_H

class QSettings;
class QString;

namespace SettingsStorage {

QSettings* openLegacySettings(const QString& name);

} // namespace SettingsStorage

#endif
