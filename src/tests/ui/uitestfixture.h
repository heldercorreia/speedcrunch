// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef SPEEDCRUNCH_UITESTFIXTURE_H
#define SPEEDCRUNCH_UITESTFIXTURE_H

#ifndef SPEEDCRUNCH_UI_TEST
#error UiTestFixture requires the SPEEDCRUNCH_UI_TEST build definition
#endif

#include "core/settings/settings.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

namespace UiTestFixture {

bool isWayland();
void waitForActivationToSettle();
bool activateWindow(QWidget* window);
void resetSettings();
int runWithApplication(int argc, char** argv, int (*runTest)(const QStringList&));
int runTestObject(QObject& test, const QStringList& arguments);

template<class Test>
int run(int argc, char** argv)
{
    return runWithApplication(argc, argv, [](const QStringList& arguments) {
        Test test;
        return runTestObject(test, arguments);
    });
}

} // namespace UiTestFixture

#endif
