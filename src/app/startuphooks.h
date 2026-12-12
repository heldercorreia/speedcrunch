// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef APP_STARTUPHOOKS_H
#define APP_STARTUPHOOKS_H

class MainWindow;

// Code that runs main() in the same process, such as a startup benchmark, can
// set these before main() runs. The app itself leaves them empty.
namespace StartupHooks {

// Called once, after the first window is scheduled to show and before the
// event loop starts.
using MainWindowReady = void (*)(MainWindow& window);
inline MainWindowReady mainWindowReady = nullptr;

} // namespace StartupHooks

#endif // APP_STARTUPHOOKS_H
