// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_MAINWINDOW_LONGTASKRUNNER_H
#define GUI_MAINWINDOW_LONGTASKRUNNER_H

namespace LongTaskRunner {

// Runs slow evaluator work, such as factor(), on a worker thread. Work that
// takes more than a moment shows a progress dialog with a Cancel button.
void install();

} // namespace LongTaskRunner

#endif // GUI_MAINWINDOW_LONGTASKRUNNER_H
