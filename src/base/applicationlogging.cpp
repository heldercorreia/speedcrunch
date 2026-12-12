// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "base/applicationlogging.h"

namespace ApplicationLogging {

#ifdef QT_NO_DEBUG_OUTPUT
const bool debugEnabled = false;
#else
const bool debugEnabled = true;
#endif

#ifdef QT_NO_WARNING_OUTPUT
const bool warningsEnabled = false;
#else
const bool warningsEnabled = true;
#endif

} // namespace ApplicationLogging
