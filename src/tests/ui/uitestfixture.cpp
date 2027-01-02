// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "tests/ui/uitestfixture.h"
#include "tests/testgroups.h"
#include "tests/offscreenplatform.h"

#include <QDir>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QMap>
#include <QSet>
#include <QSettings>
#include <QTemporaryDir>

#ifdef Q_OS_WIN
#include <objbase.h>
#endif

namespace UiTestFixture {

bool isWayland()
{
    // The same Linux binary can use either xcb or Wayland at runtime.
    return QGuiApplication::platformName().startsWith(QLatin1String("wayland"));
}

void waitForActivationToSettle()
{
    // Wayland compositors may activate a newly mapped window some time after
    // it is exposed. Let that land before a test moves activation elsewhere.
    if (!isWayland())
        return;
    QElapsedTimer total;
    QElapsedTimer stable;
    total.start();
    stable.start();
    QWidget* active = QApplication::activeWindow();
    while (stable.elapsed() < 250 && total.elapsed() < 2000) {
        QTest::qWait(25);
        if (QApplication::activeWindow() != active) {
            active = QApplication::activeWindow();
            stable.restart();
        }
    }
}

bool activateWindow(QWidget* window)
{
    window->activateWindow();
    if (isWayland() && !QTest::qWaitFor([window]() {
            return QApplication::activeWindow() == window
                && QGuiApplication::focusWindow() == window->windowHandle();
        }, 1000)) {
        QTest::qSkip("The Wayland compositor declines test window activation without native user input.",
                     __FILE__, __LINE__);
        return false;
    }
    return true;
}

class Application : public QApplication {
public:
    using QApplication::QApplication;

    bool notify(QObject* receiver, QEvent* event) override
    {
        if (receiver != nullptr && receiver->isWidgetType() && event->spontaneous()
            && (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease)) {
            const auto* key = static_cast<QKeyEvent*>(event);
            if (key->timestamp() == 0 && key->nativeScanCode() == 0
                && key->nativeVirtualKey() == 0 && key->nativeModifiers() == 0) {
                // QtTest marks synthetic widget keys as spontaneous. Qt's
                // AT-SPI bridge can queue them for asynchronous delivery.
                // sendEvent keeps test input synchronous and dispatches shortcuts.
                return QCoreApplication::sendEvent(receiver, event);
            }
        }
        return QApplication::notify(receiver, event);
    }
};

void resetSettings()
{
    QSettings persisted(Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini"),
                        QSettings::IniFormat);
    // A current installation with Modern appearance and no previous state.
    const QString display = QStringLiteral("SpeedCrunch/Display/");
    static const QMap<QString, int> defaults {
        {QStringLiteral("ConfigVersion"), 1200},
        {display + QStringLiteral("MenuAppearance"), int(Settings::MenuAppearanceSpeedCrunch)},
        {display + QStringLiteral("DockAppearance"), int(Settings::DockAppearanceSpeedCrunch)},
        {display + QStringLiteral("StatusBarAppearance"), int(Settings::StatusBarAppearanceSpeedCrunch)},
        {display + QStringLiteral("ToolTipAppearance"), int(Settings::ToolTipAppearanceSpeedCrunch)},
        {display + QStringLiteral("EditorDisplayStyle"), int(Settings::EditorDisplayModern)},
        {display + QStringLiteral("KeypadAppearance"), int(Settings::KeypadAppearanceModern)}
    };
    bool matchesDefaults = persisted.allKeys().size() == defaults.size();
    for (auto it = defaults.cbegin(); matchesDefaults && it != defaults.cend(); ++it)
        matchesDefaults = persisted.value(it.key()).toString() == QString::number(it.value());
    if (!matchesDefaults) {
        persisted.clear();
        for (auto it = defaults.cbegin(); it != defaults.cend(); ++it)
            persisted.setValue(it.key(), it.value());
        persisted.sync();
    }
    if (persisted.status() != QSettings::NoError)
        qFatal("Cannot reset isolated UI test settings.");
    Settings* settings = Settings::instance();
    settings->load();
    settings->windowPositionSave = false;
}

int runSelected(QObject& test, const QStringList& arguments, bool offscreen)
{
    const QStringList names = arguments.mid(2);
    QSet<QString> selected(names.begin(), names.end());
    if (selected.isEmpty() || selected.size() != names.size()) {
        qCritical("UI test groups need a non-empty list of unique test functions.");
        return 1;
    }

    QStringList group {arguments.first()};
    for (const QMetaMethod& method : TestGroups::testMethods(test)) {
        const QString function = QString::fromLatin1(method.name());
        const bool runsOffscreen = selected.remove(function);
        if (runsOffscreen == offscreen)
            group.append(function);
    }
    if (!selected.isEmpty()) {
        qCritical() << "Unknown UI test functions:" << selected;
        return 1;
    }
    if (group.size() == 1) {
        qCritical("UI test group has no test functions.");
        return 1;
    }
    return QTest::qExec(&test, group);
}

#ifdef Q_OS_WIN
// Keeps COM running for the whole test process. The windows platform plugin
// does this in the application, but the offscreen plugin does not. There, the
// file dialog's worker thread can be the only COM user, so COM shuts down when
// the dialog closes. Qt then crashes in QLocale::uiLanguages(), because it
// still holds a cached WinRT factory from an unloaded DLL.
class ComLifetime {
public:
    ComLifetime() : m_result(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) {}
    ~ComLifetime()
    {
        if (SUCCEEDED(m_result))
            CoUninitialize();
    }
    Q_DISABLE_COPY_MOVE(ComLifetime)

private:
    HRESULT m_result;
};
#endif

int runWithApplication(int argc, char** argv, int (*runTest)(const QStringList&))
{
#ifdef Q_OS_WIN
    const ComLifetime comLifetime;
#endif
    QTemporaryDir storage(QDir::tempPath() + QStringLiteral("/speedcrunch-ui-test-XXXXXX"));
    if (!storage.isValid()) {
        qCritical("Cannot create temporary application storage for UI tests.");
        return 1;
    }
    qputenv("SPEEDCRUNCH_UI_TEST_STORAGE", storage.path().toUtf8());
    qputenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK", "1");
    TestPlatform::useOffscreenByDefault();
    Application app(argc, argv);
    for (const QString& path : {Settings::getConfigPath(), Settings::getDataPath(),
                                Settings::getCachePath()}) {
        if (!QDir().mkpath(path)) {
            qCritical("Cannot create UI test storage at %s.", qPrintable(path));
            return 1;
        }
    }
    resetSettings();

    return runTest(QCoreApplication::arguments());
}

int runTestObject(QObject& test, const QStringList& arguments)
{
    const QString mode = arguments.value(1);
    if (mode == QLatin1String("--offscreen-cases") || mode == QLatin1String("--native-cases")) {
        const bool offscreen = mode == QLatin1String("--offscreen-cases");
        if (offscreen != (QGuiApplication::platformName() == QLatin1String("offscreen"))) {
            qCritical("UI test group is running on the wrong platform plugin.");
            return 1;
        }
        return runSelected(test, arguments, offscreen);
    }
#ifdef SPEEDCRUNCH_PARALLEL_UI_TESTS
    // Elsewhere, every group runs on the platform plugin of the session.
    if (mode == QLatin1String("--test-group")) {
        const bool native = arguments.value(2) == QLatin1String("native");
        if (QGuiApplication::platformName() != (native ? QLatin1String("cocoa") : QLatin1String("offscreen"))) {
            qCritical("UI test group is running on the wrong platform plugin.");
            return 1;
        }
    }
#endif
    return TestGroups::run(test, arguments);
}

} // namespace UiTestFixture
