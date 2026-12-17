// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "tests/ui/mainwindowtesthelpers.h"
#include "app/singleinstance.h"
#include "app/launchcontroller.h"
#include "app/platformactivation.h"

#include <QLocalSocket>
#include <QCryptographicHash>
#include <QProcess>
#include <QProcessEnvironment>
#include <QThread>
#include <QUuid>

#include <cstdio>

using namespace MainWindowTestHelpers;

#ifdef Q_OS_MACOS
bool dispatchMacReopenEvent();
#endif

namespace {
QString serverName()
{
    return QStringLiteral("speedcrunch-test-%1").arg(QUuid::createUuid().toString(QUuid::Id128));
}

QAction* launchAction(MainWindow& window, int choice)
{
    const QStringList names = {QStringLiteral("SubsequentLaunchActivateAction"),
                              QStringLiteral("SubsequentLaunchNewWindowAction"),
                              QStringLiteral("SubsequentLaunchNewTabAction")};
    return window.findChild<QAction*>(names.at(choice));
}

int mainWindowCount()
{
    int count = 0;
    for (QWidget* widget : QApplication::topLevelWidgets()) {
        if (qobject_cast<MainWindow*>(widget))
            ++count;
    }
    return count;
}
}

class TestLaunchUi : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { qRegisterMetaType<MainWindow*>("MainWindow*"); }
    void init() { UiTestFixture::resetSettings(); }
    void cleanup();
    void preference_persistence_data();
    void preference_persistence();
    void menu_is_exclusive_shared_and_resettable();
    void first_launch_shows_only_the_main_window();
    void initial_launch_ignores_preference_data();
    void initial_launch_ignores_preference();
    void launch_actions_data();
    void launch_actions();
    void launches_target_last_active_window_and_pane();
    void new_tabs_use_unique_names_across_windows_data();
    void new_tabs_use_unique_names_across_windows();
    void launches_wait_for_initial_window_and_session_restore();
    void launches_wait_for_modal_dialog();
    void activate_choice_handles_modal_dialog_immediately();
    void shutdown_discards_queued_launches();
    void normal_activation_does_not_create_sessions();
    void closing_first_of_several_windows_keeps_the_others_data();
    void closing_first_of_several_windows_keeps_the_others();
    void new_window_copies_the_window_it_opens_from_data();
    void new_window_copies_the_window_it_opens_from();
    void quit_saves_all_windows_after_primary_window_closes();
    void closing_last_window_quits_and_saves();
    void closing_last_window_process_helper();
    void request_encoding_data();
    void request_encoding();
    void invalid_requests_data();
    void invalid_requests();
    void ipc_preserves_every_request_and_metadata();
    void ipc_waits_for_complete_request_and_ignores_extra_lines();
    void ipc_rejects_shutdown();
    void secondary_instance_exits_after_acceptance();
    void retries_do_not_duplicate_launches();
    void busy_startup_keeps_single_instance();
    void startup_lock_is_released_on_close();
    void startup_lock_recovers_after_process_death();
    void ipc_lock_process_helper();
#ifdef Q_OS_WIN
    void startup_lock_excludes_legacy_lock_files();
#endif
    void activation_restores_minimized_window();
#ifdef Q_OS_MACOS
    void native_reopen_follows_preference_data();
    void native_reopen_follows_preference();
#endif
};

void TestLaunchUi::cleanup()
{
    // Locally owned windows have already left scope. Release windows created
    // by launch requests without invoking the application's Quit action.
    QList<QPointer<MainWindow>> windows;
    for (QWidget* widget : QApplication::topLevelWidgets()) {
        if (auto* window = qobject_cast<MainWindow*>(widget))
            windows.append(window);
    }
    for (const QPointer<MainWindow>& window : windows)
        delete window.data();
    qApp->setProperty("speedcrunchShutdownInProgress", false);
}

void TestLaunchUi::preference_persistence_data()
{
    QTest::addColumn<QVariant>("stored");
    QTest::addColumn<int>("expected");
    QTest::newRow("missing") << QVariant() << 0;
    QTest::newRow("activate") << QVariant(0) << 0;
    QTest::newRow("window") << QVariant(1) << 1;
    QTest::newRow("tab") << QVariant(2) << 2;
    QTest::newRow("negative") << QVariant(-1) << 0;
    QTest::newRow("unknown") << QVariant(3) << 0;
    QTest::newRow("invalid") << QVariant(QStringLiteral("invalid")) << 0;
}

void TestLaunchUi::preference_persistence()
{
    QFETCH(QVariant, stored);
    QFETCH(int, expected);
    QSettings persisted(Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini"), QSettings::IniFormat);
    const QString key = QStringLiteral("SpeedCrunch/General/SubsequentLaunchAction");
    if (stored.isValid())
        persisted.setValue(key, stored);
    else
        persisted.remove(key);
    persisted.sync();
    Settings* settings = Settings::instance();
    settings->load();
    QCOMPARE(int(settings->subsequentLaunchAction), expected);
    settings->save();
    persisted.sync();
    QCOMPARE(persisted.value(key).toInt(), expected);
    QVERIFY(settings->resetToDefaults());
    QCOMPARE(settings->subsequentLaunchAction, Settings::ActivateExistingWindow);
}

void TestLaunchUi::menu_is_exclusive_shared_and_resettable()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    MainWindow first(false);
    MainWindow second(false);
    QActionGroup* menu = first.findChild<QActionGroup*>(QStringLiteral("SubsequentLaunchActions"));
    QVERIFY(menu);
    QCOMPARE(menu->actions().size(), 3);
    QVERIFY(launchAction(first, 0)->isChecked());
    for (int choice : {1, 2, 0, 2}) {
        launchAction(first, choice)->trigger();
        QCOMPARE(int(guard.settings->subsequentLaunchAction), choice);
        guard.settings->load();
        QCOMPARE(int(guard.settings->subsequentLaunchAction), choice);
        for (int index = 0; index != 3; ++index) {
            QCOMPARE(launchAction(first, index)->isChecked(), index == choice);
            QCOMPARE(launchAction(second, index)->isChecked(), index == choice);
        }
    }
    MainWindow third(false);
    QVERIFY(launchAction(third, 2)->isChecked());
    QTimer::singleShot(0, &first, []() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->done(QMessageBox::Yes);
    });
    QVERIFY(QMetaObject::invokeMethod(&first, "resetAllSettings"));
    for (MainWindow* window : {&first, &second, &third}) {
        QVERIFY(launchAction(*window, 0)->isChecked());
        QVERIFY(!launchAction(*window, 2)->isChecked());
    }
}

void TestLaunchUi::first_launch_shows_only_the_main_window()
{
    PrivateSessionStorage storage;
    Settings* settings = Settings::instance();
    QSettings persisted(Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini"),
                        QSettings::IniFormat);
    persisted.clear();
    persisted.sync();
    QCOMPARE(persisted.status(), QSettings::NoError);
    settings->load();
    QCOMPARE(settings->numberFormatStyle, Settings::NumberFormatNoGroupingDot);
    MainWindow::initializeApplicationStyle();

    MainWindow window;
    // Close an unexpected modal dialog so its event loop cannot block the test.
    QTimer watchdog;
    connect(&watchdog, &QTimer::timeout, &window, []() {
        if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
            const QString message = QStringLiteral("Unexpected startup dialog \"%1\"").arg(dialog->windowTitle());
            QTest::qFail(qPrintable(message), __FILE__, __LINE__);
            dialog->reject();
        }
    });
    watchdog.start(20);
    window.showWhenReady();
    // The window shows after the session loads. On Wayland, it has no native
    // window before that, and waiting for exposure would end at once.
    QTRY_VERIFY(window.isVisible());
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QCoreApplication::processEvents();

    for (QWidget* widget : QApplication::topLevelWidgets()) {
        if (widget->isVisible() && widget->windowHandle() && widget->windowHandle()->isExposed())
            QVERIFY2(widget == &window, widget->metaObject()->className());
    }
}

void TestLaunchUi::initial_launch_ignores_preference_data()
{
    QTest::addColumn<int>("choice");
    for (int choice = 0; choice != 3; ++choice)
        QTest::addRow("%d", choice) << choice;
}

void TestLaunchUi::initial_launch_ignores_preference()
{
    QFETCH(int, choice);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    guard.settings->subsequentLaunchAction = Settings::SubsequentLaunchAction(choice);
    LaunchController controller;
    MainWindow window;
    window.show();
    controller.setInitialWindow(&window);
    QTRY_VERIFY(!MainWindow::sessionRestoreInProgress());
    QTest::qWait(30);
    QCOMPARE(mainWindowCount(), 1);
    QCOMPARE(tabBarForDisplay(window.findChild<ResultDisplay*>())->count(), 1);
}

void TestLaunchUi::launch_actions_data()
{
    QTest::addColumn<int>("choice");
    QTest::addColumn<int>("requests");
    for (int choice = 0; choice != 3; ++choice) {
        for (int requests : {1, 3})
            QTest::addRow("%d-%d", choice, requests) << choice << requests;
    }
}

void TestLaunchUi::launch_actions()
{
    QFETCH(int, choice);
    QFETCH(int, requests);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    guard.settings->subsequentLaunchAction = Settings::SubsequentLaunchAction(choice);
    LaunchController controller;
    MainWindow window(false);
    window.show();
    controller.setInitialWindow(&window);
    Editor* editor = window.findChild<Editor*>();
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    const Session* original = display->session();
    editor->setText(QStringLiteral("123 +"));
    QSignalSpy handled(&controller, &LaunchController::requestHandled);
    for (int index = 0; index != requests; ++index)
        controller.request();
    QTRY_COMPARE(handled.size(), requests);
    QCOMPARE(mainWindowCount(), choice == 1 ? requests + 1 : 1);
    QCOMPARE(tabBarForDisplay(display)->count(), choice == 2 ? requests + 1 : 1);
    QCOMPARE(original->editorText(), QStringLiteral("123 +"));
    if (choice == 0) {
        QCOMPARE(display->session(), original);
        QCOMPARE(editor->text(), QStringLiteral("123 +"));
    } else if (choice == 2) {
        QVERIFY(display->session() != original);
        QVERIFY(editor->text().isEmpty());
    }
    if (choice == 1) {
        for (QWidget* widget : QApplication::topLevelWidgets()) {
            auto* created = qobject_cast<MainWindow*>(widget);
            if (created && created != &window) {
                QCOMPARE(tabBarForDisplay(created->findChild<ResultDisplay*>())->count(), 1);
                QVERIFY(created->findChild<Editor*>()->text().isEmpty());
            }
        }
    }
}

void TestLaunchUi::launches_target_last_active_window_and_pane()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    guard.settings->subsequentLaunchAction = Settings::OpenNewTab;
    LaunchController controller;
    MainWindow first(false);
    MainWindow second(false);
    first.show();
    second.show();
    controller.setInitialWindow(&first);
    QVERIFY(QMetaObject::invokeMethod(&second, "splitActivePaneRight"));
    const QList<Editor*> editors = second.findChildren<Editor*>();
    QCOMPARE(editors.size(), 2);
    if (!UiTestFixture::activateWindow(&second))
        return;
    QTRY_COMPARE(QApplication::activeWindow(), static_cast<QWidget*>(&second));
    QTest::mouseClick(editors.last(), Qt::LeftButton);
    QTRY_VERIFY(editors.last()->hasFocus());
    ResultDisplay* target = editors.last()->parentWidget()->findChild<ResultDisplay*>();
    QVERIFY(target);
    QSignalSpy handled(&controller, &LaunchController::requestHandled);
    controller.request();
    QTRY_COMPARE(handled.size(), 1);
    QCOMPARE(qvariant_cast<MainWindow*>(handled.first().first()), &second);
    QCOMPARE(tabBarForDisplay(target)->count(), 2);
    QCOMPARE(tabBarForDisplay(first.findChild<ResultDisplay*>())->count(), 1);
}

void TestLaunchUi::launches_wait_for_initial_window_and_session_restore()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    {
        MainWindow saved(false);
        saved.findChild<Editor*>()->setText(QStringLiteral("saved +"));
        saved.persistSessionAndSettingsForShutdown();
    }
    guard.settings->subsequentLaunchAction = Settings::OpenNewTab;
    LaunchController controller;
    QSignalSpy handled(&controller, &LaunchController::requestHandled);
    controller.request();
    controller.request();
    QTest::qWait(20);
    QCOMPARE(handled.size(), 0);
    MainWindow restored;
    restored.show();
    controller.setInitialWindow(&restored);
    QVERIFY(MainWindow::sessionRestoreInProgress());
    QCOMPARE(handled.size(), 0);
    QTRY_COMPARE(handled.size(), 2);
    QVERIFY(!MainWindow::sessionRestoreInProgress());
    ResultDisplay* display = restored.findChild<ResultDisplay*>();
    QTabBar* tabs = tabBarForDisplay(display);
    QCOMPARE(tabs->count(), 3);
    tabs->setCurrentIndex(0);
    QCOMPARE(restored.findChild<Editor*>()->text(), QStringLiteral("saved +"));
}

void TestLaunchUi::launches_wait_for_modal_dialog()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    guard.settings->subsequentLaunchAction = Settings::OpenNewTab;
    LaunchController controller;
    MainWindow window(false);
    window.show();
    controller.setInitialWindow(&window);
    QDialog dialog(&window);
    dialog.setWindowModality(Qt::ApplicationModal);
    dialog.show();
    QTRY_COMPARE(QApplication::activeModalWidget(), &dialog);
    QSignalSpy handled(&controller, &LaunchController::requestHandled);
    controller.request();
    QTest::qWait(80);
    QCOMPARE(handled.size(), 0);
    dialog.accept();
    QTRY_COMPARE(handled.size(), 1);
    QCOMPARE(tabBarForDisplay(window.findChild<ResultDisplay*>())->count(), 2);
}

void TestLaunchUi::shutdown_discards_queued_launches()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    guard.settings->subsequentLaunchAction = Settings::OpenNewWindow;
    LaunchController controller;
    MainWindow window(false);
    window.show();
    controller.setInitialWindow(&window);
    QSignalSpy handled(&controller, &LaunchController::requestHandled);
    controller.request();
    qApp->setProperty("speedcrunchShutdownInProgress", true);
    controller.request();
    QTest::qWait(30);
    QCOMPARE(handled.size(), 0);
    QCOMPARE(mainWindowCount(), 1);
}

void TestLaunchUi::activate_choice_handles_modal_dialog_immediately()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    LaunchController controller;
    MainWindow window(false);
    window.show();
    controller.setInitialWindow(&window);
    QDialog dialog(&window);
    dialog.setWindowModality(Qt::ApplicationModal);
    dialog.show();
    QTRY_COMPARE(QApplication::activeModalWidget(), &dialog);
    QSignalSpy handled(&controller, &LaunchController::requestHandled);
    controller.request();
    QTRY_COMPARE(handled.size(), 1);
    QVERIFY(dialog.isVisible());
    QCOMPARE(tabBarForDisplay(window.findChild<ResultDisplay*>())->count(), 1);
}

void TestLaunchUi::normal_activation_does_not_create_sessions()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    guard.settings->subsequentLaunchAction = Settings::OpenNewWindow;
    LaunchController controller;
    MainWindow window(false);
    window.show();
    controller.setInitialWindow(&window);
    QEvent activate(QEvent::ApplicationActivate);
    QCoreApplication::sendEvent(qApp, &activate);
    window.activateWindow();
    QTest::qWait(30);
    QCOMPARE(mainWindowCount(), 1);
}

void TestLaunchUi::closing_first_of_several_windows_keeps_the_others_data()
{
    QTest::addColumn<bool>("closeLastTab");
    QTest::newRow("window") << false;
    QTest::newRow("last-tab") << true;
}

void TestLaunchUi::closing_first_of_several_windows_keeps_the_others()
{
    QFETCH(bool, closeLastTab);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    guard.settings->subsequentLaunchAction = Settings::OpenNewWindow;
    LaunchController controller;
    QPointer<MainWindow> first = new MainWindow(false);
    first->setAttribute(Qt::WA_DeleteOnClose, true);
    first->show();
    QVERIFY(QTest::qWaitForWindowExposed(first));
    controller.setInitialWindow(first);
    QCOMPARE(MainWindow::primaryWindow(), first.data());
    QSignalSpy handled(&controller, &LaunchController::requestHandled);
    controller.request();
    QTRY_COMPARE(handled.size(), 1);
    QPointer<MainWindow> second = handled.first().first().value<MainWindow*>();
    QVERIFY(second && second != first);
    first->findChild<Editor*>()->setText(QStringLiteral("1+1"));
    QVERIFY(QMetaObject::invokeMethod(first, "evaluateEditorExpression", Qt::DirectConnection));
    const QString sessionFile = QDir(QDir(Settings::getDataPath()).filePath(QStringLiteral("sessions")))
        .filePath(first->findChild<ResultDisplay*>()->session()->name() + QStringLiteral(".json"));

    // Closing the first window must not close the second window. The new
    // result in the first window must still be saved.
    if (closeLastTab)
        QVERIFY(QMetaObject::invokeMethod(first, "closeCurrentSession", Qt::DirectConnection));
    else
        QVERIFY(first->close());
    QTRY_VERIFY(first.isNull());
    QTRY_VERIFY(QFileInfo::exists(sessionFile));
    QVERIFY(second->isVisible());
    QCOMPARE(mainWindowCount(), 1);
    QVERIFY(!qApp->property("speedcrunchShutdownInProgress").toBool());
    QCOMPARE(MainWindow::primaryWindow(), second.data());
    const QJsonObject layout = QJsonDocument::fromJson(guard.settings->sessionLayoutJson.toUtf8()).object();
    QCOMPARE(layout.value(QStringLiteral("windows")).toArray().size(), 1);

    // The next launch uses the window that is still open.
    guard.settings->subsequentLaunchAction = Settings::OpenNewTab;
    controller.request();
    QTRY_COMPARE(handled.size(), 2);
    QCOMPARE(handled.last().first().value<MainWindow*>(), second.data());
    QTabBar* tabs = tabBarForDisplay(second->findChild<ResultDisplay*>());
    QCOMPARE(tabs->count(), 2);

    // The only open window stays open when all its tabs close.
    QVERIFY(QMetaObject::invokeMethod(second, "closeCurrentSession", Qt::DirectConnection));
    QVERIFY(QMetaObject::invokeMethod(second, "closeCurrentSession", Qt::DirectConnection));
    QVERIFY(second->isVisible());
    QCOMPARE(tabs->count(), 1);
    QVERIFY(!qApp->property("speedcrunchShutdownInProgress").toBool());
}

void TestLaunchUi::new_window_copies_the_window_it_opens_from_data()
{
    QTest::addColumn<bool>("maximized");
    QTest::newRow("small window without docks") << false;
    QTest::newRow("maximized window with docks") << true;
}

void TestLaunchUi::new_window_copies_the_window_it_opens_from()
{
    QFETCH(bool, maximized);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    Settings* settings = guard.settings;
    settings->keypadMode = Settings::KeypadModeDisabled;
    const auto openDocks = [](const MainWindow* window) {
        QStringList names;
        for (const QDockWidget* dock : window->findChildren<QDockWidget*>()) {
            if (!dock->isHidden())
                names.append(dock->objectName());
        }
        names.sort();
        return names;
    };

    // The last launch saved a maximized window with wide docks.
    MainWindow first(false);
    first.resize(700, 420);
    first.showMaximized();
    QVERIFY(QTest::qWaitForWindowExposed(&first));
    QTRY_VERIFY(first.isMaximized());
    for (const char* setter : {"setFormulaBookDockVisible", "setFunctionsDockVisible"})
        QVERIFY(QMetaObject::invokeMethod(&first, setter, Q_ARG(bool, true), Q_ARG(bool, false)));
    auto* functions = first.findChild<QDockWidget*>(QStringLiteral("FunctionsDock"));
    QVERIFY(functions);
    const int dockWidth = first.width() - 200;
    first.resizeDocks({functions}, {dockWidth}, Qt::Horizontal);
    QTRY_VERIFY(functions->width() > dockWidth - 60);

    settings->formulaBookDockVisible = false;
    settings->functionsDockVisible = false;
    MainWindow small(false);
    small.resize(496, 420);
    small.show();
    QVERIFY(QTest::qWaitForWindowExposed(&small));
    QVERIFY(openDocks(&small).isEmpty());

    settings->windowPositionSave = true;
    settings->windowGeometry = first.saveGeometry();
    settings->windowState = first.saveState(1);

    MainWindow* source = maximized ? &first : &small;
    const QPointer<MainWindow> copy = source->createNewSessionWindow();
    QVERIFY(copy);
    QVERIFY(QTest::qWaitForWindowExposed(copy));
    QTRY_COMPARE(copy->isMaximized(), maximized);
    QTRY_COMPARE(copy->size(), source->size());
    QCOMPARE(openDocks(copy), openDocks(source));
    if (maximized) {
        auto* copiedDock = copy->findChild<QDockWidget*>(QStringLiteral("FunctionsDock"));
        QVERIFY(copiedDock);
        QTRY_VERIFY2(qAbs(copiedDock->width() - functions->width()) <= 2,
                     qPrintable(QStringLiteral("%1 != %2").arg(copiedDock->width()).arg(functions->width())));
    }
    // Later layout passes must keep the size.
    QTest::qWait(300);
    QCOMPARE(copy->size(), source->size());
    copy->close();
}

void TestLaunchUi::quit_saves_all_windows_after_primary_window_closes()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    QPointer<MainWindow> first = new MainWindow(false);
    first->setAttribute(Qt::WA_DeleteOnClose, true);
    first->show();
    QVERIFY(QTest::qWaitForWindowExposed(first));
    QPointer<MainWindow> second = first->createNewSessionWindow(false);
    QPointer<MainWindow> third = first->createNewSessionWindow(false);
    QVERIFY(second && third);
    QCOMPARE(MainWindow::primaryWindow(), first.data());

    // Each time the primary window closes, the next open window becomes
    // the primary window.
    QVERIFY(first->close());
    QTRY_VERIFY(first.isNull());
    QCOMPARE(MainWindow::primaryWindow(), second.data());
    QVERIFY(second->close());
    QTRY_VERIFY(second.isNull());
    QCOMPARE(MainWindow::primaryWindow(), third.data());

    QPointer<MainWindow> fourth = third->createNewSessionWindow(false);
    QVERIFY(fourth);
    QStringList sessionFiles;
    for (MainWindow* window : {third.data(), fourth.data()}) {
        window->findChild<Editor*>()->setText(QStringLiteral("6*7"));
        QVERIFY(QMetaObject::invokeMethod(window, "evaluateEditorExpression", Qt::DirectConnection));
        const QString name = window->findChild<ResultDisplay*>()->session()->name();
        sessionFiles.append(storage.path(name));
        QVERIFY(!QFileInfo::exists(sessionFiles.last()));
    }

    // The new primary window must save all windows when the app quits.
    // Do not process events first, so the normal delayed save cannot run.
    QEvent quit(QEvent::Quit);
    QCoreApplication::sendEvent(qApp, &quit);
    for (const QString& file : std::as_const(sessionFiles))
        QVERIFY2(QFileInfo::exists(file), qPrintable(file));
    const QJsonObject layout = QJsonDocument::fromJson(guard.settings->sessionLayoutJson.toUtf8()).object();
    QCOMPARE(layout.value(QStringLiteral("windows")).toArray().size(), 2);
}

void TestLaunchUi::closing_last_window_quits_and_saves()
{
    // Quitting cannot be undone inside this process, so a child process
    // runs closing_last_window_process_helper().
    QProcess child;
    child.setProcessChannelMode(QProcess::MergedChannels);
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("SPEEDCRUNCH_TEST_LAST_WINDOW_CLOSE"), QStringLiteral("1"));
    child.setProcessEnvironment(environment);
    child.start(QCoreApplication::applicationFilePath(), {QStringLiteral("closing_last_window_process_helper")});
    QVERIFY(child.waitForStarted(3000));
    if (!child.waitForFinished(30000))
        child.kill();
    const QByteArray output = child.readAll();
    QVERIFY2(child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, output.constData());
    QVERIFY2(output.contains("PASS   : TestLaunchUi::closing_last_window_process_helper()"), output.constData());
}

void TestLaunchUi::closing_last_window_process_helper()
{
    if (qEnvironmentVariableIsEmpty("SPEEDCRUNCH_TEST_LAST_WINDOW_CLOSE")) {
        QTest::qSkip("Only run by closing_last_window_quits_and_saves", __FILE__, __LINE__);
        return;
    }
    QPointer<MainWindow> first = new MainWindow(false);
    first->setAttribute(Qt::WA_DeleteOnClose, true);
    first->show();
    QVERIFY(QTest::qWaitForWindowExposed(first));
    QPointer<MainWindow> second = first->createNewSessionWindow(false);
    QVERIFY(second);
    QVERIFY(first->close());
    QTRY_VERIFY(first.isNull());
    QCOMPARE(MainWindow::primaryWindow(), second.data());
    second->findChild<Editor*>()->setText(QStringLiteral("6*7"));
    QVERIFY(QMetaObject::invokeMethod(second, "evaluateEditorExpression", Qt::DirectConnection));
    const QString name = second->findChild<ResultDisplay*>()->session()->name();

    // Closing the last window must quit the app. If it does not, stop
    // after a few seconds with exit code 2.
    QTimer::singleShot(0, second, [second]() { second->close(); });
    QTimer::singleShot(5000, qApp, []() { QCoreApplication::exit(2); });
    QCOMPARE(QCoreApplication::exec(), 0);
    QVERIFY(qApp->property("speedcrunchShutdownInProgress").toBool());
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(second.isNull());

    // The settings file and the session file must be on disk for the
    // next start.
    const QString sessionFile = QDir(QDir(Settings::getDataPath()).filePath(QStringLiteral("sessions")))
        .filePath(name + QStringLiteral(".json"));
    QVERIFY2(QFileInfo::exists(sessionFile), qPrintable(sessionFile));
    QSettings saved(Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini"), QSettings::IniFormat);
    const QString layoutJson = saved.value(QStringLiteral("SpeedCrunch/Layout/SessionLayoutJson")).toString();
    const QJsonArray windows = QJsonDocument::fromJson(layoutJson.toUtf8()).object()
        .value(QStringLiteral("windows")).toArray();
    QCOMPARE(windows.size(), 1);
    QVERIFY(layoutJson.contains(name));
}

void TestLaunchUi::request_encoding_data()
{
    QTest::addColumn<QByteArray>("token");
    QTest::addColumn<QByteArray>("startupId");
    QTest::newRow("legacy") << QByteArray() << QByteArray();
    QTest::newRow("wayland") << QByteArray("token-with-spaces\"and\nnewlines") << QByteArray();
    QTest::newRow("x11") << QByteArray() << QByteArray("launcher_TIME1234");
    QTest::newRow("both") << QByteArray("token") << QByteArray("launcher_TIME4294967295");
}

void TestLaunchUi::request_encoding()
{
    QFETCH(QByteArray, token);
    QFETCH(QByteArray, startupId);
    const LaunchRequest request{token, startupId};
    const QByteArray message = request.encode();
    QVERIFY(message.endsWith('\n'));
    QCOMPARE(message.count('\n'), 1);
    LaunchRequest decoded;
    QVERIFY(LaunchRequest::decode(message, &decoded));
    QCOMPARE(decoded.activationToken, token);
    QCOMPARE(decoded.startupId, startupId);
    QCOMPARE(decoded.requestId, request.requestId);
    QVERIFY(LaunchRequest::decode(QByteArray("activate\n"), &decoded));
    QVERIFY(decoded.requestId.isEmpty());
}

void TestLaunchUi::invalid_requests_data()
{
    QTest::addColumn<QByteArray>("message");
    QTest::newRow("unknown") << QByteArray("new-window\n");
    QTest::newRow("malformed-json") << QByteArray("activate {\n");
    QTest::newRow("array") << QByteArray("activate []\n");
    QTest::newRow("wrong-token-type") << QByteArray("activate {\"token\":42}\n");
    QTest::newRow("oversized") << QByteArray(16385, 'x');
}

void TestLaunchUi::invalid_requests()
{
    QFETCH(QByteArray, message);
    LaunchRequest request;
    QVERIFY(!LaunchRequest::decode(message, &request));
}

void TestLaunchUi::ipc_preserves_every_request_and_metadata()
{
    SingleInstance server;
    const QString name = serverName();
    QCOMPARE(server.start(name, {}), SingleInstance::PrimaryInstance);
    QList<LaunchRequest> received;
    connect(&server, &SingleInstance::launchRequested, this,
            [&received](const LaunchRequest& request) { received.append(request); });
    QList<QLocalSocket*> clients;
    const auto cleanup = qScopeGuard([&clients]() { qDeleteAll(clients); });
    for (int index = 0; index != 3; ++index) {
        auto* client = new QLocalSocket;
        clients.append(client);
        client->connectToServer(name);
        QVERIFY(client->waitForConnected(1000));
        client->write(LaunchRequest{QByteArray::number(index), QByteArray("launcher_TIME123")}.encode());
        client->flush();
    }
    QTRY_COMPARE(received.size(), 3);
    for (int index = 0; index != 3; ++index) {
        QCOMPARE(received.at(index).activationToken, QByteArray::number(index));
        QCOMPARE(received.at(index).startupId, QByteArray("launcher_TIME123"));
        QTRY_VERIFY(clients.at(index)->canReadLine());
        QCOMPARE(clients.at(index)->readLine(), QByteArray("accepted\n"));
    }
}

void TestLaunchUi::ipc_waits_for_complete_request_and_ignores_extra_lines()
{
    SingleInstance server;
    const QString name = serverName();
    QCOMPARE(server.start(name, {}), SingleInstance::PrimaryInstance);
    int received = 0;
    connect(&server, &SingleInstance::launchRequested, this, [&received]() { ++received; });
    QLocalSocket client;
    client.connectToServer(name);
    QVERIFY(client.waitForConnected(1000));
    client.write("acti");
    client.flush();
    QTest::qWait(20);
    QCOMPARE(received, 0);
    client.write("vate\nactivate\n");
    client.flush();
    QTRY_COMPARE(received, 1);
    QTRY_VERIFY(client.canReadLine());
    QCOMPARE(client.readLine(), QByteArray("accepted\n"));
}

void TestLaunchUi::ipc_rejects_shutdown()
{
    SingleInstance server;
    const QString name = serverName();
    QCOMPARE(server.start(name, {}), SingleInstance::PrimaryInstance);
    int received = 0;
    connect(&server, &SingleInstance::launchRequested, this, [&received]() { ++received; });
    qApp->setProperty("speedcrunchShutdownInProgress", true);
    QLocalSocket client;
    client.connectToServer(name);
    QVERIFY(client.waitForConnected(1000));
    client.write("activate\n");
    client.flush();
    QTRY_VERIFY(client.canReadLine());
    QCOMPARE(client.readLine(), QByteArray("shutting-down\n"));
    QCOMPARE(received, 0);
}

void TestLaunchUi::secondary_instance_exits_after_acceptance()
{
    SingleInstance server;
    const QString name = serverName();
    QCOMPARE(server.start(name, {}), SingleInstance::PrimaryInstance);
    int received = 0;
    connect(&server, &SingleInstance::launchRequested, this, [&received]() { ++received; });
    SingleInstance::StartResult result = SingleInstance::ServerUnavailable;
    QThread* thread = QThread::create([&result, name]() {
        SingleInstance secondary;
        result = secondary.start(name, {QByteArray("forwarded-token"), {}});
    });
    const auto join = qScopeGuard([thread]() { thread->wait(); delete thread; });
    thread->start();
    QTRY_VERIFY(thread->isFinished());
    thread->wait();
    QCOMPARE(result, SingleInstance::SecondaryInstance);
    QCOMPARE(received, 1);
}

void TestLaunchUi::activation_restores_minimized_window()
{
    QWidget window;
    window.showMinimized();
    QVERIFY(window.isMinimized());
    activateLaunchWindow(&window, {});
    QVERIFY(!window.isMinimized());
    QVERIFY(window.isVisible());
}

void TestLaunchUi::retries_do_not_duplicate_launches()
{
    SingleInstance server;
    const QString name = serverName();
    QCOMPARE(server.start(name, {}), SingleInstance::PrimaryInstance);
    int received = 0;
    connect(&server, &SingleInstance::launchRequested, this, [&received]() { ++received; });
    const LaunchRequest request;
    for (int attempt = 0; attempt != 2; ++attempt) {
        QLocalSocket client;
        client.connectToServer(name);
        QVERIFY(client.waitForConnected(1000));
        client.write(request.encode());
        client.flush();
        QTRY_VERIFY(client.canReadLine());
        QCOMPARE(client.readLine(), QByteArray("accepted\n"));
    }
    QCOMPARE(received, 1);
}

void TestLaunchUi::busy_startup_keeps_single_instance()
{
    SingleInstance server;
    const QString name = serverName();
    QCOMPARE(server.start(name, {}), SingleInstance::PrimaryInstance);
    int received = 0;
    connect(&server, &SingleInstance::launchRequested, this, [&received]() { ++received; });
    SingleInstance::StartResult result = SingleInstance::ServerUnavailable;
    QThread* thread = QThread::create([&result, name]() {
        SingleInstance secondary;
        result = secondary.start(name, {});
    });
    const auto join = qScopeGuard([thread]() { thread->wait(); delete thread; });
    thread->start();
    // Hold the GUI thread past the first acknowledgment timeout, as a slow
    // initial window construction would. The retry must reach the same server.
    QTest::qSleep(1100);
    QTRY_VERIFY(thread->isFinished());
    thread->wait();
    QCOMPARE(result, SingleInstance::SecondaryInstance);
    QCOMPARE(received, 1);
}

void TestLaunchUi::startup_lock_is_released_on_close()
{
    const QString name = serverName();
    SingleInstance first;
    QCOMPARE(first.start(name, {}), SingleInstance::PrimaryInstance);
    first.close();
    first.close();
    SingleInstance replacement;
    QCOMPARE(replacement.start(name, {}), SingleInstance::PrimaryInstance);
}

void TestLaunchUi::ipc_lock_process_helper()
{
    const QString name = qEnvironmentVariable("SPEEDCRUNCH_TEST_LOCK_SERVER");
    if (name.isEmpty()) {
        QTest::qSkip("Only run by the process recovery test", __FILE__, __LINE__);
        return;
    }
    SingleInstance server;
    QCOMPARE(server.start(name, {}), SingleInstance::PrimaryInstance);
    // This is a process handshake. Qt logging may go to the Windows debugger.
    std::fputs("singleton-helper-ready\n", stdout);
    std::fflush(stdout);
    QEventLoop loop;
    QTimer::singleShot(10000, &loop, &QEventLoop::quit);
    loop.exec();
}

void TestLaunchUi::startup_lock_recovers_after_process_death()
{
    const QString name = serverName();
    QProcess child;
    child.setProcessChannelMode(QProcess::MergedChannels);
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("SPEEDCRUNCH_TEST_LOCK_SERVER"), name);
    child.setProcessEnvironment(environment);
    const auto stopChild = qScopeGuard([&child] {
        if (child.state() != QProcess::NotRunning) {
            child.kill();
            child.waitForFinished(3000);
        }
    });
    child.start(QCoreApplication::applicationFilePath(), {QStringLiteral("ipc_lock_process_helper")});
    QVERIFY(child.waitForStarted(3000));
    QByteArray output;
    const auto ready = [&] {
        output += child.readAll();
        return output.contains("singleton-helper-ready");
    };
    QTRY_VERIFY_WITH_TIMEOUT(ready(), 5000);
    child.kill();
    QVERIFY(child.waitForFinished(3000));
    SingleInstance replacement;
    QCOMPARE(replacement.start(name, {}), SingleInstance::PrimaryInstance);
}

#ifdef Q_OS_WIN
void TestLaunchUi::startup_lock_excludes_legacy_lock_files()
{
    const QString name = serverName();
    const QByteArray hash = QCryptographicHash::hash(name.toUtf8(), QCryptographicHash::Sha256).toHex();
    QLockFile legacy(QDir::temp().filePath(
        QStringLiteral("speedcrunch-instance-%1.lock").arg(QString::fromLatin1(hash))));
    legacy.setStaleLockTime(0);
    SingleInstance server;
    QCOMPARE(server.start(name, {}), SingleInstance::PrimaryInstance);
    QVERIFY(!legacy.tryLock());
    QCOMPARE(legacy.error(), QLockFile::LockFailedError);
    server.close();
    QVERIFY(legacy.tryLock());
    SingleInstance::StartResult result = SingleInstance::ServerUnavailable;
    QThread* thread = QThread::create([&result, name] {
        SingleInstance contender;
        result = contender.start(name, {});
    });
    const auto join = qScopeGuard([thread] { thread->wait(); delete thread; });
    thread->start();
    // With no server to contact, a live older lock must block a new primary.
    QTRY_VERIFY_WITH_TIMEOUT(thread->isFinished(), 8000);
    QCOMPARE(result, SingleInstance::ServerUnavailable);
    legacy.unlock();
    QCOMPARE(server.start(name, {}), SingleInstance::PrimaryInstance);
}
#endif

#ifdef Q_OS_MACOS
void TestLaunchUi::native_reopen_follows_preference_data()
{
    initial_launch_ignores_preference_data();
}

void TestLaunchUi::native_reopen_follows_preference()
{
    QFETCH(int, choice);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    guard.settings->subsequentLaunchAction = Settings::SubsequentLaunchAction(choice);
    LaunchController controller;
    MainWindow window(false);
    window.show();
    controller.setInitialWindow(&window);
    QSignalSpy handled(&controller, &LaunchController::requestHandled);
    QVERIFY(dispatchMacReopenEvent());
    QVERIFY(dispatchMacReopenEvent());
    QTRY_COMPARE(handled.size(), 2);
    QCOMPARE(mainWindowCount(), choice == 1 ? 3 : 1);
    QCOMPARE(tabBarForDisplay(window.findChild<ResultDisplay*>())->count(), choice == 2 ? 3 : 1);
}
#endif

void TestLaunchUi::new_tabs_use_unique_names_across_windows_data()
{
    QTest::addColumn<bool>("subsequentLaunch");
    QTest::newRow("subsequent-launch") << true;
    QTest::newRow("new-tab-action") << false;
}

void TestLaunchUi::new_tabs_use_unique_names_across_windows()
{
    QFETCH(bool, subsequentLaunch);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    guard.settings->subsequentLaunchAction = Settings::OpenNewTab;
    LaunchController controller;
    MainWindow first(false);
    first.show();
    controller.setInitialWindow(&first);
    MainWindow* second = first.createNewSessionWindow();
    QVERIFY(second);
    const auto deleteSecond = qScopeGuard([second]() { delete second; });
    QVERIFY(QTest::qWaitForWindowExposed(&first));
    // Mutter does not focus a new window that has no activation token.
    if (!UiTestFixture::isWayland())
        QVERIFY(QTest::qWaitForWindowActive(second));
    else if (!UiTestFixture::activateWindow(second))
        return;
    QSignalSpy handled(&controller, &LaunchController::requestHandled);
    int expectedTabs = 2;
    int expectedRequests = 0;
    for (int round = 0; round != 3; ++round) {
        for (MainWindow* window : {&first, second}) {
            if (!UiTestFixture::activateWindow(window))
                return;
            // Native Windows activation can precede Qt's WindowActivate event.
            QTRY_COMPARE(QApplication::activeWindow(), static_cast<QWidget*>(window));
            if (subsequentLaunch) {
                controller.request();
                ++expectedRequests;
                QTRY_COMPARE(handled.size(), expectedRequests);
                QCOMPARE(qvariant_cast<MainWindow*>(handled.last().first()), window);
            } else {
                QVERIFY(QMetaObject::invokeMethod(window, "showNewSessionDialog"));
            }
            ++expectedTabs;
            QSet<QString> names;
            int tabs = 0;
            for (MainWindow* owner : {&first, second}) {
                QTabBar* bar = tabBarForDisplay(owner->findChild<ResultDisplay*>());
                QVERIFY(bar);
                for (int index = 0; index != bar->count(); ++index) {
                    const QString name = bar->tabText(index);
                    QVERIFY2(!names.contains(name.toCaseFolded()), qPrintable(name));
                    names.insert(name.toCaseFolded());
                    // Empty tabs have no session file to reserve their name.
                    QVERIFY(!QFileInfo::exists(storage.path(name)));
                    ++tabs;
                }
            }
            QCOMPARE(tabs, expectedTabs);
        }
    }
}

int main(int argc, char** argv)
{
    return UiTestFixture::run<TestLaunchUi>(argc, argv);
}

#include "testlaunchui.moc"
