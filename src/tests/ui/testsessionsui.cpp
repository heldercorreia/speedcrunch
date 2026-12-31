// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "tests/ui/mainwindowtesthelpers.h"
#include "tests/ui/startuploadstatistics.h"
#include "core/session/sessionstore.h"
#include "base/startupdiagnostics.h"
#include "math/units/units.h"
#include "gui/docks/sessionpanewidgets.h"
#include "gui/editor/editorcompletion.h"
#include "math/cnumberparser.h"
#include "math/rational.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QThread>

#include <algorithm>
#include <functional>

using namespace MainWindowTestHelpers;

namespace {

QByteArray invalidSessionPayload(const QString& name)
{
    QJsonObject json = sessionJson(name);
    json.insert(QLatin1String(SessionJsonKeys::Limit), QStringLiteral("invalid limit"));
    return QJsonDocument(json).toJson();
}

QByteArray sessionFileContents(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QString exportToFile(QAction* action, const QString& path)
{
    // These checks drive QFileDialog directly. The native save panel owns a
    // separate filename field, which may ignore programmatic changes.
    const bool nativeDialogsDisabled = QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    const auto restoreDialogMode = qScopeGuard([nativeDialogsDisabled]() {
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, nativeDialogsDisabled);
    });

    QString suffix;
    QTimer driver;
    QObject::connect(&driver, &QTimer::timeout, &driver, [&]() {
        auto* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
        if (!dialog || !dialog->isVisible())
            return;
        driver.stop();
        auto* fileNameEdit = dialog->findChild<QLineEdit*>(QStringLiteral("fileNameEdit"));
        if (!fileNameEdit) {
            dialog->reject();
            return;
        }
        suffix = dialog->defaultSuffix();
        // QFileDialog::selectFile() skips the filename field when it has focus.
        fileNameEdit->setText(path);
        static_cast<QDialog*>(dialog)->accept();
    });
    driver.start(0);
    action->trigger();
    return suffix;
}

void chooseTabContextAction(QTabBar* tabs, int index, const QStringList& path,
                            const std::function<void(QAction*)>& beforeTrigger = {})
{
    // Exercise QMenu::exec() and the selected action without mapping native
    // menus. Synthetic context clicks have no Wayland serial for popup grabs.
    class MenuEventFilter : public QObject {
    public:
        explicit MenuEventFilter(QWidget* owner) : m_owner(owner) {}
        QPointer<QMenu> rootMenu;

    private:
        bool eventFilter(QObject* receiver, QEvent* event) override
        {
            if (event->type() != QEvent::Polish)
                return false;
            auto* menu = qobject_cast<QMenu*>(receiver);
            if (menu == nullptr)
                return false;
            if (menu->parentWidget() == m_owner) {
                rootMenu = menu;
                menu->setAttribute(Qt::WA_DontShowOnScreen);
            }
            return false;
        }

        QWidget* m_owner;
    } menuEventFilter(tabs->window());
    qApp->installEventFilter(&menuEventFilter);
    QTimer selectAction;
    selectAction.setSingleShot(true);
    QObject::connect(&selectAction, &QTimer::timeout, tabs, [&]() {
        QMenu* menu = menuEventFilter.rootMenu;
        QVERIFY(menu);
        QPointer<QMenu> root = menu;
        const auto dismissMenu = qScopeGuard([root]() {
            if (root && root->isVisible())
                root->close();
        });
        for (int i = 0; i + 1 < path.size(); ++i) {
            QMenu* submenu = directSubmenuWithTitle(menu, path.at(i));
            QVERIFY(submenu);
            submenu->setAttribute(Qt::WA_DontShowOnScreen);
            menu->setActiveAction(submenu->menuAction());
            QTest::keyClick(menu, Qt::Key_Right);
            QTRY_VERIFY(submenu->isVisible());
            menu = submenu;
        }
        QAction* action = directMenuActionWithText(menu, path.last());
        QVERIFY(action);
        if (beforeTrigger)
            beforeTrigger(action);
        if (action->isEnabled()) {
            menu->setActiveAction(action);
            QTest::keyClick(menu, Qt::Key_Return);
        }
    });
    selectAction.start(0);
    const QPoint position = tabs->tabRect(index).center();
    QContextMenuEvent event(QContextMenuEvent::Mouse, position, tabs->mapToGlobal(position));
    QCoreApplication::sendEvent(tabs, &event);
}

} // namespace

class TestSessionsUi : public QObject {
    Q_OBJECT

public slots:
    void captureOpenedUrl(const QUrl& url) { m_capturedUrl = url; }

private slots:
    void initTestCase();
    void init() { UiTestFixture::resetSettings(); }
    void saved_number_parser_preserves_values_data();
    void saved_number_parser_preserves_values();
    void saved_real_parser_preserves_remainders_and_errors();
    void quantity_json_preserves_scalars_and_collections();
    void startup_statistics_average_runs_and_optional_phases();
    void startup_statistics_reject_invalid_runs();
    void restored_history_preserves_limits_and_merge_order_data();
    void restored_history_preserves_limits_and_merge_order();
    void restored_history_entries_replace_saved_fields();
    void restored_history_keeps_complex_and_quantity_results();
    void restored_functions_resolve_session_user_units();
    void restored_functions_resolve_global_user_units();
    void history_replay_keeps_context_answer_and_timestamp();
    void failed_history_replay_rolls_back_session();
    void history_move_and_insert_use_the_values_at_that_position();
    void history_rewrite_rejects_missing_dependencies_and_incompatible_units();
    void recovered_answer_uses_saved_context();
    void session_file_saves_commit_in_order_data();
    void session_file_saves_commit_in_order();
    void removing_session_file_cancels_pending_saves_data();
    void removing_session_file_cancels_pending_saves();
    void quantity_copies_preserve_shared_dimensions();
    void startup_deserialization_reports_history_phases();
    void deferred_history_round_trips_and_trims_without_loading();
    void startup_batched_timings_finish_after_flush();
    void startup_numeric_history_keeps_unit_registry_unloaded();
    void startup_applies_window_flags_before_polishing_panes_data();
    void startup_applies_window_flags_before_polishing_panes();
    void startup_initializes_only_requested_units();
    void startup_keeps_reused_pane_parented_data();
    void startup_keeps_reused_pane_parented();
    void startup_geometry_fallback_data();
    void startup_geometry_fallback();
    void startup_reuses_initial_pane_data();
    void startup_reuses_initial_pane();
    void startup_shows_restored_session_on_first_show_data();
    void startup_shows_restored_session_on_first_show();
    void startup_restores_drafts_without_autocomplete_data();
    void startup_restores_drafts_without_autocomplete();
    void startup_reads_hidden_tab_file_when_opened();
    void startup_keeps_unread_session_files_unchanged_data();
    void startup_keeps_unread_session_files_unchanged();
    void startup_keeps_rejected_legacy_file();
    void startup_hide_cancels_pending_show();
    void saved_window_ui_state_overrides_defaults_before_show();
    void visible_window_applies_restored_dock_and_keypad_layout();
    void always_on_top_toggles_preserve_window_geometry();
    void session_tab_context_menu_opens_on_right_click();
    void tab_context_reopen_recovers_only_regular_tabs_data();
    void tab_context_reopen_recovers_only_regular_tabs();
    void tab_context_privacy_targets_clicked_pane_data();
    void tab_context_privacy_targets_clicked_pane();
    void tab_context_split_targets_clicked_pane_data();
    void tab_context_split_targets_clicked_pane();
    void tab_context_clear_preserves_other_sessions_data();
    void tab_context_clear_preserves_other_sessions();
    void tab_context_delete_removes_only_selected_tab();
    void clear_session_commands_data();
    void clear_session_commands();
    void persisting_layout_captures_visible_scroll_positions_for_all_panes();
    void switching_session_tabs_preserves_each_editor_text();
    void session_tabs_show_full_name_tooltip_on_hover();
    void session_tab_navigation_shortcuts_switch_tabs();
    void new_tab_menu_action_and_shortcut_create_session_in_active_pane();
    void new_tab_menu_action_targets_focused_window_when_native_menu_uses_last_window_action();
    void new_session_window_menu_action_opens_minimal_window_with_fresh_session();
    void session_open_menu_action_uses_open_dialog();
    void session_clone_menu_action_follows_active_pane_data();
    void session_clone_menu_action_follows_active_pane();
    void session_commands_follow_floating_dock_owner_data();
    void session_commands_follow_floating_dock_owner();
    void session_open_sessions_folder_menu_action_opens_session_storage();
    void session_import_dialog_opens_valid_json_as_new_tab();
    void session_import_rejects_invalid_json_without_new_tab();
    void session_export_json_action_opens_dialog();
    void session_export_mathml_writes_selected_style_data();
    void session_export_mathml_writes_selected_style();
    void session_export_latex_writes_document();
    void session_export_pdf_uses_pdf_settings();
    void session_export_dialog_prefills_session_name_data();
    void session_export_dialog_prefills_session_name();
    void restore_closed_tab_shortcut_restores_last_closed_session_tab();
    void close_and_reopen_commands_preserve_regular_tabs_data();
    void close_and_reopen_commands_preserve_regular_tabs();
    void view_commands_split_and_close_active_pane_data();
    void view_commands_split_and_close_active_pane();
    void session_tabs_reorder_with_horizontal_drag();
    void session_tab_drop_moves_history_to_other_window_data();
    void session_tab_drop_moves_history_to_other_window();
    void startup_recovers_from_unreadable_selected_session_data();
    void startup_recovers_from_unreadable_selected_session();

private:
    QUrl m_capturedUrl;
};

void TestSessionsUi::startup_recovers_from_unreadable_selected_session_data()
{
    QTest::addColumn<QByteArray>("rejectedFile");
    QTest::addColumn<bool>("hasFallback");
    const QByteArray malformed = QByteArrayLiteral("invalid JSON");
    const QByteArray invalidPayload = invalidSessionPayload(QStringLiteral("Unreadable"));
    QTest::newRow("missing-without-fallback") << QByteArray() << false;
    QTest::newRow("corrupt-without-fallback") << malformed << false;
    QTest::newRow("invalid-payload-without-fallback") << invalidPayload << false;
    QTest::newRow("missing-with-hidden-fallback") << QByteArray() << true;
    QTest::newRow("corrupt-with-hidden-fallback") << malformed << true;
    QTest::newRow("invalid-payload-with-hidden-fallback") << invalidPayload << true;
}

void TestSessionsUi::startup_recovers_from_unreadable_selected_session()
{
    QFETCH(QByteArray, rejectedFile);
    QFETCH(bool, hasFallback);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    guard.settings->openPrivateTabOnStartup = false;
    const QString selected = QStringLiteral("Unreadable");
    const QString fallback = QStringLiteral("Fallback");
    QVERIFY(QDir().mkpath(QFileInfo(storage.path(selected)).path()));
    if (!rejectedFile.isEmpty())
        writeFile(storage.path(selected), rejectedFile);
    if (hasFallback)
        writeFile(storage.path(fallback), QJsonDocument(sessionJson(fallback)).toJson());
    QJsonObject savedWindow = startupSessionWindow(selected, QStringLiteral("saved"));
    if (hasFallback) {
        QJsonObject root = savedWindow.value(QStringLiteral("root")).toObject();
        QJsonArray tabs = root.value(QStringLiteral("tabs")).toArray();
        tabs.append(QJsonObject {{QStringLiteral("name"), fallback}});
        root.insert(QStringLiteral("tabs"), tabs);
        savedWindow.insert(QStringLiteral("root"), root);
    }
    guard.settings->sessionLayoutJson = QString::fromUtf8(QJsonDocument(QJsonObject {
        {QStringLiteral("scheme"), 1},
        {QStringLiteral("kind"), QStringLiteral("session-layout")},
        {QStringLiteral("windows"), QJsonArray {savedWindow}}
    }).toJson(QJsonDocument::Compact));
    MainWindow window;
    window.showWhenReady();
    QTRY_VERIFY(window.isVisible());
    QVERIFY(!MainWindow::sessionRestoreInProgress());
    const auto displays = window.findChildren<ResultDisplay*>();
    QCOMPARE(displays.size(), 1);
    ResultDisplay* display = displays.first();
    QCOMPARE(display->session()->name(), hasFallback ? fallback : QStringLiteral("Untitled-1"));
    QCOMPARE(display->session()->historySize(), hasFallback ? 1 : 0);
    QCOMPARE(tabBarForDisplay(display)->count(), 1);
    Editor* editor = editorForDisplay(display);
    QVERIFY(editor->text().isEmpty());
    if (!rejectedFile.isEmpty()) {
        editor->setText(QStringLiteral("2+3"));
        QTest::keyClick(editor, Qt::Key_Return);
        const QString autosavePath = storage.path(display->session()->name());
        const auto savedHistorySize = [&autosavePath]() {
            const QJsonObject json = QJsonDocument::fromJson(sessionFileContents(autosavePath)).object();
            return json.value(QLatin1String(SessionJsonKeys::History)).toArray().size();
        };
        QTRY_COMPARE(savedHistorySize(), hasFallback ? 2 : 1);
        QCOMPARE(sessionFileContents(storage.path(selected)), rejectedFile);
        window.persistSessionAndSettingsForShutdown();
        QCOMPARE(sessionFileContents(storage.path(selected)), rejectedFile);
    }
}

void TestSessionsUi::session_commands_follow_floating_dock_owner_data()
{
    QTest::addColumn<QString>("command");
    QTest::addColumn<bool>("shortcut");
    QTest::addColumn<bool>("searchFocus");
    for (bool searchFocus : {false, true}) {
        const QByteArray focus = searchFocus ? "search-" : "list-";
        QTest::addRow("%sclose-shortcut", focus.constData()) << QStringLiteral("close") << true << searchFocus;
        QTest::addRow("%sclose-menu", focus.constData()) << QStringLiteral("close") << false << searchFocus;
        QTest::addRow("%sreopen-shortcut", focus.constData()) << QStringLiteral("reopen") << true << searchFocus;
        QTest::addRow("%sreopen-menu", focus.constData()) << QStringLiteral("reopen") << false << searchFocus;
        QTest::addRow("%sclone-menu", focus.constData()) << QStringLiteral("clone") << false << searchFocus;
    }
}

void TestSessionsUi::session_commands_follow_floating_dock_owner()
{
    QFETCH(QString, command);
    QFETCH(bool, shortcut);
    QFETCH(bool, searchFocus);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    guard.settings->constantsDockVisible = true;
    guard.settings->autoCalc = false;
    MainWindow owner(false);
    MainWindow other(false);
    owner.show();
    other.show();
    if (!UiTestFixture::activateWindow(&owner))
        return;
    QVERIFY(QTest::qWaitForWindowExposed(&owner));
    Editor* editor = owner.findChild<Editor*>();
    QVERIFY(editor);
    editor->setFocus();
    QTRY_VERIFY(editor->hasFocus());
    QVERIFY(QMetaObject::invokeMethod(&owner, "showNewSessionDialog"));
    QVERIFY(QMetaObject::invokeMethod(&owner, "showNewSessionDialog"));
    ResultDisplay* display = owner.findChild<ResultDisplay*>();
    QTabBar* tabs = tabBarForDisplay(display);
    QVERIFY(tabs);
    editor->setText(QStringLiteral("111"));
    const QString closedName = display->session()->name();
    QVERIFY(QMetaObject::invokeMethod(&owner, "closeCurrentSession"));
    QCOMPARE(tabs->count(), 2);
    if (!UiTestFixture::activateWindow(&other))
        return;
    Editor* otherEditor = other.findChild<Editor*>();
    QVERIFY(otherEditor);
    otherEditor->setFocus();
    QTRY_VERIFY(otherEditor->hasFocus());
    QVERIFY(QMetaObject::invokeMethod(&other, "showNewPrivateSession"));
    otherEditor->setText(QStringLiteral("private draft"));
    ResultDisplay* otherDisplay = other.findChild<ResultDisplay*>();
    const Session* otherSession = otherDisplay->session();
    const QString otherName = otherSession->name();
    QTabBar* otherTabs = tabBarForDisplay(otherDisplay);
    QVERIFY(otherTabs);
    QCOMPARE(otherTabs->count(), 2);

    QDockWidget* dock = owner.findChild<QDockWidget*>(QStringLiteral("ConstantsDock"));
    QVERIFY(dock);
    dock->setFloating(true);
    dock->show();
    if (!UiTestFixture::activateWindow(dock))
        return;
    QWidget* control = searchFocus
        ? static_cast<QWidget*>(dock->findChild<QLineEdit*>())
        : static_cast<QWidget*>(dock->findChild<QTreeWidget*>());
    QVERIFY(control);
    control->setFocus();
    QTRY_VERIFY(control->hasFocus());
    QMenu* sessionMenu = menuWithTitle(other.menuBar(), QStringLiteral("&Session"));
    QVERIFY(sessionMenu);
    QAction* reopen = directMenuActionWithText(sessionMenu, QStringLiteral("Reopen Clo&sed Tab"));
    QVERIFY(reopen);
    QTRY_VERIFY(reopen->isEnabled());
    QAction* action = command == QLatin1String("reopen") ? reopen
        : directMenuActionWithText(sessionMenu, command == QLatin1String("close")
            ? QStringLiteral("&Close Tab") : QStringLiteral("Clo&ne..."));
    QVERIFY(action);
    if (command == QLatin1String("clone")) {
        auto* timer = new QTimer(&owner);
        timer->setInterval(20);
        connect(timer, &QTimer::timeout, &owner, [timer]() {
            auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
            if (!dialog || !dialog->isVisible())
                return;
            timer->stop();
            dialog->setTextValue(QStringLiteral("Dock clone"));
            dialog->accept();
        });
        timer->start();
    }
    if (shortcut) {
        const QKeyCombination key = command == QLatin1String("reopen")
            ? restoreClosedTabShortcut() : QKeySequence(QKeySequence::Close)[0];
        QTest::keyClick(control, key.key(), key.keyboardModifiers());
    } else {
        QMenu menu;
        menu.addAction(action);
        menu.popup(control->mapToGlobal(QPoint(10, 10)));
        menu.setActiveAction(action);
        QTest::keyClick(&menu, Qt::Key_Return);
    }
    QTRY_COMPARE(tabs->count(), command == QLatin1String("close") ? 1 : 3);
    if (command == QLatin1String("reopen")) {
        QCOMPARE(display->session()->name(), closedName);
        QCOMPARE(editor->text(), QStringLiteral("111"));
    } else if (command == QLatin1String("clone")) {
        QCOMPARE(display->session()->name(), QStringLiteral("Dock clone"));
        QVERIFY(!display->session()->isPrivate());
    }
    QCOMPARE(otherTabs->count(), 2);
    QCOMPARE(otherDisplay->session(), otherSession);
    QCOMPARE(otherSession->name(), otherName);
    QVERIFY(otherSession->isPrivate());
    QCOMPARE(otherEditor->text(), QStringLiteral("private draft"));
}

void TestSessionsUi::session_clone_menu_action_follows_active_pane_data()
{
    QTest::addColumn<bool>("privateTab");
    QTest::addColumn<bool>("foreignMenu");
    QTest::addColumn<bool>("accept");
    QTest::newRow("regular") << false << false << true;
    QTest::newRow("private") << true << false << true;
    QTest::newRow("regular-other-windows-menu") << false << true << true;
    QTest::newRow("private-other-windows-menu") << true << true << true;
    QTest::newRow("cancel") << false << false << false;
}

void TestSessionsUi::session_clone_menu_action_follows_active_pane()
{
    QFETCH(bool, privateTab);
    QFETCH(bool, foreignMenu);
    QFETCH(bool, accept);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    guard.settings->autoCalc = false;
    MainWindow window(false);
    MainWindow other(false);
    window.show();
    other.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    if (!UiTestFixture::activateWindow(&window))
        return;
    // The clone action targets the active window, so wait until it is ours.
    QTRY_COMPARE(QApplication::activeWindow(), static_cast<QWidget*>(&window));
    Editor* inactiveEditor = window.findChild<Editor*>();
    QVERIFY(inactiveEditor);
    inactiveEditor->setText(QStringLiteral("456"));
    QVERIFY(QMetaObject::invokeMethod(&window, "splitActivePaneRight"));
    if (privateTab)
        QVERIFY(QMetaObject::invokeMethod(&window, "showNewPrivateSession"));
    const QList<Editor*> editors = window.findChildren<Editor*>();
    QCOMPARE(editors.size(), 2);
    Editor* editor = editors.first() == inactiveEditor ? editors.last() : editors.first();
    QVERIFY(editor);
    ResultDisplay* display = editor->parentWidget()->findChild<ResultDisplay*>();
    QVERIFY(display);
    QTest::mouseClick(editor->viewport(), Qt::LeftButton);
    QTRY_VERIFY(editor->hasFocus());
    QCOMPARE(display->session()->isPrivate(), privateTab);
    editor->setText(QStringLiteral("clonevalue=123"));
    QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));
    editor->setText(QStringLiteral("clonevalue +"));
    const Session* source = display->session();
    const QString sourceName = source->name();
    QTabBar* tabs = tabBarForDisplay(display);
    QVERIFY(tabs);
    const int initialTabs = tabs->count();
    QMenu* menu = menuWithTitle((foreignMenu ? other : window).menuBar(), QStringLiteral("&Session"));
    QVERIFY(menu);
    QAction* clone = directMenuActionWithText(menu, QStringLiteral("Clo&ne..."));
    QVERIFY(clone);
    bool visitedDialog = false;
    const QString cloneName = QStringLiteral("Menu clone");
    QTimer cloneTimer;
    cloneTimer.setInterval(20);
    connect(&cloneTimer, &QTimer::timeout, &window, [&]() {
        auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
        if (!dialog || !dialog->isVisible())
            return;
        cloneTimer.stop();
        visitedDialog = true;
        dialog->setTextValue(cloneName);
        if (accept)
            dialog->accept();
        else
            dialog->reject();
    });
    cloneTimer.start();
    clone->trigger();
    cloneTimer.stop();
    QVERIFY(visitedDialog);
    QCOMPARE(tabs->count(), initialTabs + (accept ? 1 : 0));
    QCOMPARE(display->session()->name(), accept ? cloneName : sourceName);
    QCOMPARE(display->session()->isPrivate(), privateTab);
    QCOMPARE(display->session()->historySize(), 1);
    QVERIFY(display->session()->hasVariable(QStringLiteral("clonevalue")));
    QCOMPARE(editor->text(), QStringLiteral("clonevalue +"));
    QCOMPARE(source->name(), sourceName);
    QCOMPARE(source->historySize(), 1);
    QCOMPARE(source->editorText(), QStringLiteral("clonevalue +"));
    if (accept) {
        QVERIFY(display->session() != source);
        QCOMPARE(QFileInfo::exists(storage.path(cloneName)), !privateTab);
    }
    QCOMPARE(inactiveEditor->text(), QStringLiteral("456"));
    QVERIFY(other.findChild<Editor*>()->text().isEmpty());
}

void TestSessionsUi::initTestCase()
{
    // These tests drive QFileDialog widgets rather than external system panels.
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    // Fail before a file-operation test can open an unhandled error dialog.
    for (const QString& path : {Settings::getConfigPath(), Settings::getDataPath(),
                                Settings::getCachePath()}) {
        QVERIFY2(QDir().mkpath(path),
                 qPrintable(QStringLiteral("Cannot create test storage at %1").arg(path)));
        QTemporaryFile probe(QDir(path).filePath(QStringLiteral("storage-probe-XXXXXX")));
        QVERIFY2(probe.open(),
                 qPrintable(QStringLiteral("Cannot write test storage at %1: %2")
                                .arg(path, probe.errorString())));
    }
}

void TestSessionsUi::saved_number_parser_preserves_values_data()
{
    QTest::addColumn<QByteArray>("input");
    QTest::addColumn<QByteArray>("real");
    QTest::addColumn<QByteArray>("imaginary");
    QTest::addColumn<int>("realError");
    QTest::addColumn<int>("imaginaryError");
    QTest::addColumn<bool>("nullInput");
    const auto add = [](const char* name, const char* input, const char* real, const char* imaginary,
                        int realError = Success, int imaginaryError = Success) {
        QTest::newRow(name) << QByteArray(input) << QByteArray(real) << QByteArray(imaginary)
                           << realError << imaginaryError << (input == nullptr);
    };
    add("zero", "0", "0", "0");
    add("negative-zero", "-0", "0", "0");
    add("positive-zero", "+0", "0", "0");
    add("negative-decimal-zero", "-0.0", "0", "0");
    add("negative-exponent-zero", "-0.0e0", "0", "0");
    add("integer", "7", "7", "0");
    add("negative", "-7", "-7", "0");
    add("positive", "+7", "7", "0");
    add("fraction", ".5", "0.5", "0");
    add("positive-exponent", "1e3", "1000", "0");
    add("negative-exponent", "1e-3", "0.001", "0");
    add("large-exponent", "1e309", "1e309", "0");
    add("small-exponent", "1e-309", "1e-309", "0");
    add("complex-i", "1+2i", "1", "2");
    add("complex-j", "1-2j", "1", "-2");
    add("prefixed-i", "i2", "0", "2");
    add("postfixed-i", "2i", "0", "2");
    add("prefixed-j", "j2", "0", "2");
    add("postfixed-j", "2j", "0", "2");
    add("complex-prefixed-i", "1+i2", "1", "2");
    add("complex-prefixed-j", "1+j2", "1", "2");
    add("complex-exponents", "1e-3-2e4j", "0.001", "-20000");
    add("multiple-parts", "1+2+3i", "3", "3");
    add("missing-imaginary-value", "i", "0", "NaN", Success, IONoSignificand);
    add("negative-missing-imaginary-value", "-i", "NaN", "NaN", IONoSignificand, IONoSignificand);
    add("nan", "NaN", "NaN", "NaN");
    add("nan-suffix", "NaNj", "NaN", "NaN");
    add("lowercase-nan", "nan", "NaN", "NaN");
    add("inf", "inf", "0", "NaN", Success, IONoSignificand);
    add("infinity", "infinity", "0", "NaN", Success, IONoSignificand);
    add("empty", "", "NaN", "NaN");
    add("null", nullptr, "NaN", "NaN");
    add("missing-exponent", "1e", "NaN", "0", IOBadExp);
    add("missing-signed-exponent", "1E+", "NaN", "0", IOBadExp);
    add("leading-space", " 1", "NaN", "NaN");
    add("trailing-space", "1 ", "1", "0");
    add("trailing-text", "1garbage", "1", "0");
    add("invalid-tail", "1+garbage", "NaN", "NaN", NoOperand);
    add("comma-stops-number", "1,5", "1", "0");
    add("high-precision", "12345678901234567890.123456789012345678901234567890123456789",
        "12345678901234567890.123456789012345678901234567890123456789", "0");
}

void TestSessionsUi::saved_number_parser_preserves_values()
{
    QFETCH(QByteArray, input);
    QFETCH(QByteArray, real);
    QFETCH(QByteArray, imaginary);
    QFETCH(int, realError);
    QFETCH(int, imaginaryError);
    QFETCH(bool, nullInput);
    const char* text = nullInput ? nullptr : input.constData();
    const CNumber fresh(text);
    CNumber reused(HNumber(99), HNumber(-99));
    CNumberParser parser(text);
    parser.parse(&reused);
    for (const CNumber* value : {&fresh, static_cast<const CNumber*>(&reused)}) {
        QCOMPARE(int(value->real.error()), realError);
        QCOMPARE(int(value->imag.error()), imaginaryError);
        const auto compareComponent = [](const HNumber& actual, const QByteArray& expected) {
            if (expected == "NaN") {
                QVERIFY(actual.isNan());
            } else {
                const HNumber number(expected.constData());
                QCOMPARE(actual, number);
                QCOMPARE(actual.isNegative(), number.isNegative());
            }
        };
        compareComponent(value->real, real);
        compareComponent(value->imag, imaginary);
    }
}

void TestSessionsUi::saved_real_parser_preserves_remainders_and_errors()
{
    const char* remainder = nullptr;
    const HNumber invalid = HMath::parse_str("invalid", &remainder);
    QVERIFY(invalid.isNan());
    QCOMPARE(invalid.error(), IONoSignificand);
    const HNumber real = HMath::parse_str("12.5rest", &remainder);
    QCOMPARE(real, HNumber("12.5"));
    QCOMPARE(real.error(), Success);
    QCOMPARE(QByteArray(remainder), QByteArray("rest"));
    const HNumber exponent = HMath::parse_str("1e-3+2j", &remainder);
    QCOMPARE(exponent, HNumber("0.001"));
    QCOMPARE(QByteArray(remainder), QByteArray("+2j"));
    const HNumber invalidExponent = HMath::parse_str("1e", &remainder);
    QVERIFY(invalidExponent.isNan());
    QCOMPARE(invalidExponent.error(), IOBadExp);
    QCOMPARE(HMath::parse_str("7.5", nullptr), HNumber("7.5"));
}

void TestSessionsUi::quantity_json_preserves_scalars_and_collections()
{
    QCOMPARE(Quantity::deSerialize(QJsonObject {}), Quantity(0));
    for (const QJsonValue& value : {QJsonValue(), QJsonValue(42), QJsonValue(QStringLiteral("invalid"))})
        QVERIFY(Quantity::deSerialize(QJsonObject {{QStringLiteral("val"), value}}).isNan());
    const Quantity comma = Quantity::deSerialize(QJsonObject {{QStringLiteral("val"), QStringLiteral("1,25-2,5j")}});
    QCOMPARE(comma.numericValue().real, HNumber("1.25"));
    QCOMPARE(comma.numericValue().imag, HNumber("-2.5"));

    Quantity length(42);
    length.modifyDimension(UnitQuantity::Length, Rational(1, 1));
    length.setDisplayUnit(CNumber("0.01"), QStringLiteral("centimetre"));
    length.setFormat(Quantity::Format::Binary() + Quantity::Format::Fixed());
    const QList<Quantity> values {
        Quantity(0), Quantity(-7), Quantity(CNumber("1+2j")),
        Quantity(HNumber("12345678901234567890.123456789012345678901234567890123456789")),
        length, Quantity::list({Quantity(1), length}),
        Quantity::matrix({{Quantity(1), Quantity(2)}, {length, Quantity(CNumber("3+4i"))}})
    };
    for (const Quantity& value : values) {
        QJsonObject saved;
        value.serialize(saved);
        const Quantity restored = Quantity::deSerialize(saved);
        QJsonObject actual;
        restored.serialize(actual);
        QCOMPARE(actual, saved);
    }
}

void TestSessionsUi::startup_statistics_average_runs_and_optional_phases()
{
    const auto phase = [](const QString& name, bool worker, double total, int calls) {
        return QJsonObject {
            {QStringLiteral("name"), name}, {QStringLiteral("worker"), worker},
            {QStringLiteral("totalMs"), total}, {QStringLiteral("startMs"), 1},
            {QStringLiteral("maxMs"), total / calls}, {QStringLiteral("calls"), calls}
        };
    };
    QJsonObject first {
        {QStringLiteral("workload"), QStringLiteral("baseline")},
        {QStringLiteral("preset"), QStringLiteral("classic")},
        {QStringLiteral("passed"), true}, {QStringLiteral("complete"), true},
        {QStringLiteral("elapsedMs"), 10}, {QStringLiteral("firstPaintMs"), 6},
        {QStringLiteral("phases"), QJsonArray {
            phase(QStringLiteral("Read"), false, 4, 2), phase(QStringLiteral("Read"), true, 8, 1)}}
    };
    QJsonObject second = first;
    second.insert(QStringLiteral("elapsedMs"), 30);
    second.insert(QStringLiteral("firstPaintMs"), 10);
    second.insert(QStringLiteral("windowWidth"), 640);
    second.insert(QStringLiteral("phases"), QJsonArray {
        phase(QStringLiteral("Read"), false, 8, 4), phase(QStringLiteral("Optional"), false, 6, 2)});
    const QJsonObject result = StartupLoadStatistics::summarize(QJsonArray {first, second});
    QCOMPARE(result.value(QStringLiteral("runs")).toInt(), 2);
    QCOMPARE(result.value(QStringLiteral("elapsedMs")).toDouble(), 20.0);
    QCOMPARE(result.value(QStringLiteral("firstPaintMs")).toDouble(), 8.0);
    QCOMPARE(result.value(QStringLiteral("representativeRun")).toInt(), 2);
    QCOMPARE(result.value(QStringLiteral("windowWidth")).toInt(), 640);
    QCOMPARE(result.value(QStringLiteral("samples")).toArray(), QJsonArray({first, second}));
    const QJsonObject elapsed = result.value(QStringLiteral("statistics")).toObject()
        .value(QStringLiteral("elapsedMs")).toObject();
    QCOMPARE(elapsed.value(QStringLiteral("min")).toDouble(), 10.0);
    QCOMPARE(elapsed.value(QStringLiteral("max")).toDouble(), 30.0);
    QCOMPARE(elapsed.value(QStringLiteral("stddev")).toDouble(), 10.0);
    const QJsonArray phases = result.value(QStringLiteral("phases")).toArray();
    QCOMPARE(phases.size(), 3);
    QCOMPARE(phases.at(0).toObject().value(QStringLiteral("totalMs")).toDouble(), 6.0);
    QCOMPARE(phases.at(0).toObject().value(QStringLiteral("calls")).toDouble(), 3.0);
    QCOMPARE(phases.at(0).toObject().value(QStringLiteral("maxMs")).toDouble(), 2.0);
    QCOMPARE(phases.at(1).toObject().value(QStringLiteral("totalMs")).toDouble(), 4.0);
    QVERIFY(phases.at(1).toObject().value(QStringLiteral("worker")).toBool());
    const QJsonObject optional = phases.at(2).toObject();
    QCOMPARE(optional.value(QStringLiteral("totalMs")).toDouble(), 3.0);
    QCOMPARE(optional.value(QStringLiteral("runsPresent")).toInt(), 1);
    QCOMPARE(optional.value(QStringLiteral("statistics")).toObject()
        .value(QStringLiteral("min")).toDouble(), 0.0);
    const QJsonObject single = StartupLoadStatistics::summarize(QJsonArray {first});
    QCOMPARE(single.value(QStringLiteral("statistics")).toObject()
        .value(QStringLiteral("elapsedMs")).toObject().value(QStringLiteral("stddev")).toDouble(), 0.0);
}

void TestSessionsUi::startup_statistics_reject_invalid_runs()
{
    QVERIFY(StartupLoadStatistics::summarize(QJsonArray {}).isEmpty());
    QVERIFY(StartupLoadStatistics::statistics(QVector<double> {}).isEmpty());
    const QJsonObject valid {
        {QStringLiteral("workload"), QStringLiteral("baseline")},
        {QStringLiteral("preset"), QStringLiteral("classic")},
        {QStringLiteral("passed"), true}, {QStringLiteral("complete"), true},
        {QStringLiteral("elapsedMs"), 10}, {QStringLiteral("firstPaintMs"), 6},
        {QStringLiteral("phases"), QJsonArray {}}
    };
    for (const QString& field : {QStringLiteral("passed"), QStringLiteral("complete")}) {
        QJsonObject invalid = valid;
        invalid.insert(field, false);
        QVERIFY(StartupLoadStatistics::summarize(QJsonArray {valid, invalid}).isEmpty());
    }
    for (const QString& field : {QStringLiteral("workload"), QStringLiteral("preset")}) {
        QJsonObject invalid = valid;
        invalid.insert(field, QStringLiteral("different"));
        QVERIFY(StartupLoadStatistics::summarize(QJsonArray {valid, invalid}).isEmpty());
    }
    for (const QString& field : {QStringLiteral("elapsedMs"), QStringLiteral("firstPaintMs")}) {
        QJsonObject invalid = valid;
        invalid.remove(field);
        QVERIFY(StartupLoadStatistics::summarize(QJsonArray {valid, invalid}).isEmpty());
        invalid.insert(field, -1);
        QVERIFY(StartupLoadStatistics::summarize(QJsonArray {valid, invalid}).isEmpty());
    }
    QJsonObject invalid = valid;
    invalid.remove(QStringLiteral("phases"));
    QVERIFY(StartupLoadStatistics::summarize(QJsonArray {valid, invalid}).isEmpty());
    QJsonObject phase {
        {QStringLiteral("name"), QStringLiteral("Read")}, {QStringLiteral("worker"), false},
        {QStringLiteral("totalMs"), 2}, {QStringLiteral("startMs"), 1},
        {QStringLiteral("maxMs"), 2}, {QStringLiteral("calls"), 1}
    };
    invalid.insert(QStringLiteral("phases"), QJsonArray {phase, phase});
    QVERIFY(StartupLoadStatistics::summarize(QJsonArray {valid, invalid}).isEmpty());
    phase.insert(QStringLiteral("totalMs"), -1);
    invalid.insert(QStringLiteral("phases"), QJsonArray {phase});
    QVERIFY(StartupLoadStatistics::summarize(QJsonArray {valid, invalid}).isEmpty());
}

void TestSessionsUi::session_file_saves_commit_in_order_data()
{
    QTest::addColumn<bool>("asyncSave");
    QTest::newRow("sync") << false;
    QTest::newRow("async") << true;
}

void TestSessionsUi::session_file_saves_commit_in_order()
{
    QFETCH(bool, asyncSave);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("session.json"));
    const QString samePath = dir.filePath(QStringLiteral("./session.json"));
    const QJsonObject newer = sessionJson(QStringLiteral("Newer"));
    auto writeResult = SessionStore::WriteResult::Saved;

    // The export has already opened its file when the newer save starts.
    const bool olderSaved = SessionStore::exportSessionJson(path, [&]() {
        if (asyncSave) {
            SessionStore::saveSessionAsync(newer, samePath);
            SessionStore::waitForAsyncSessionIo();
        } else {
            writeResult = SessionStore::writeSessionJsonToFile(newer, samePath);
        }
        return sessionJson(QStringLiteral("Older"));
    });

    QCOMPARE(writeResult, SessionStore::WriteResult::Saved);
    QVERIFY(!olderSaved);
    QCOMPARE(QJsonDocument::fromJson(sessionFileContents(path)).object(), newer);
}

void TestSessionsUi::removing_session_file_cancels_pending_saves_data()
{
    QTest::addColumn<bool>("fileExists");
    QTest::newRow("existing") << true;
    QTest::newRow("missing") << false;
}

void TestSessionsUi::removing_session_file_cancels_pending_saves()
{
    QFETCH(bool, fileExists);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("session.json"));
    const QJsonObject json = sessionJson(QStringLiteral("Session"));
    if (fileExists)
        QCOMPARE(SessionStore::writeSessionJsonToFile(json, path), SessionStore::WriteResult::Saved);

    bool removed = false;
    const bool saved = SessionStore::exportSessionJson(path, [&]() {
        removed = SessionStore::removeSessionFile(path);
        return json;
    });

    QVERIFY(removed);
    QVERIFY(!saved);
    QVERIFY(!QFileInfo::exists(path));
    QCOMPARE(SessionStore::writeSessionJsonToFile(json, path), SessionStore::WriteResult::Saved);
}

void TestSessionsUi::restored_history_preserves_limits_and_merge_order_data()
{
    QTest::addColumn<bool>("merge");
    QTest::addColumn<int>("limit");
    QTest::addColumn<int>("savedCount");
    QTest::addColumn<QStringList>("expected");
    QTest::newRow("replace-limited") << false << 3 << 5 << QStringList {"3", "4", "5"};
    QTest::newRow("replace-unlimited") << false << 0 << 5 << QStringList {"1", "2", "3", "4", "5"};
    QTest::newRow("replace-empty") << false << 3 << 0 << QStringList {};
    QTest::newRow("merge-wrapped") << true << 3 << 2 << QStringList {"105", "1", "2"};
    QTest::newRow("merge-over-limit") << true << 3 << 5 << QStringList {"3", "4", "5"};
    QTest::newRow("merge-reduce-limit") << true << 2 << 1 << QStringList {"105", "1"};
    QTest::newRow("merge-increase-limit") << true << 5 << 2 << QStringList {"103", "104", "105", "1", "2"};
    QTest::newRow("merge-unlimited") << true << 0 << 2 << QStringList {"103", "104", "105", "1", "2"};
    QTest::newRow("merge-empty") << true << 3 << 0 << QStringList {"103", "104", "105"};
}

void TestSessionsUi::restored_history_preserves_limits_and_merge_order()
{
    QFETCH(bool, merge);
    QFETCH(int, limit);
    QFETCH(int, savedCount);
    QFETCH(QStringList, expected);
    Session target;
    target.setName(QStringLiteral("Existing"));
    target.setHistoryLimit(3);
    target.setEditorText(QStringLiteral("unfinished"));
    for (int i = 101; i <= 105; ++i)
        target.addHistoryEntry(HistoryEntry(QString::number(i), Quantity(i)));
    const Session untouched(target);

    Session source;
    source.setName(QStringLiteral("Saved"));
    for (int i = 1; i <= savedCount; ++i) {
        HistoryEntry entry(QString::number(i), Quantity(i));
        entry.setRenderedLines({QString::number(i), QStringLiteral("= %1").arg(i)});
        source.addHistoryEntry(entry);
    }
    QJsonObject saved;
    source.serialize(saved);
    saved[QLatin1String(SessionJsonKeys::Limit)] = limit;
    QVERIFY(target.deSerialize(saved, merge));
    QCOMPARE(target.historyLimit(), limit);
    QCOMPARE(target.name(), merge ? QStringLiteral("Existing") : QStringLiteral("Saved"));
    QCOMPARE(target.editorText(), merge ? QStringLiteral("unfinished") : QString());
    QCOMPARE(target.historySize(), expected.size());
    for (int i = 0; i < expected.size(); ++i) {
        const HistoryEntry& entry = target.historyEntryAtRef(i);
        QCOMPARE(entry.expr(), expected.at(i));
        QCOMPARE(entry.result(), Quantity(expected.at(i).toInt()));
        if (expected.at(i).toInt() < 100)
            QCOMPARE(entry.renderedLines(), QStringList({expected.at(i), QStringLiteral("= ") + expected.at(i)}));
    }
    if (!expected.isEmpty())
        QCOMPARE(target.getVariable(QStringLiteral("ans")).value(), Quantity(expected.last().toInt()));
    QCOMPARE(untouched.historySize(), 3);
    QCOMPARE(untouched.historyEntryAtRef(0).expr(), QStringLiteral("103"));
    QCOMPARE(untouched.historyEntryAtRef(2).expr(), QStringLiteral("105"));

    target.addHistoryEntry(HistoryEntry(QStringLiteral("99"), Quantity(99)));
    expected.append(QStringLiteral("99"));
    while (limit > 0 && expected.size() > limit)
        expected.removeFirst();
    QJsonObject roundTrip;
    target.serialize(roundTrip);
    const QJsonArray entries = roundTrip.value(QLatin1String(SessionJsonKeys::History)).toArray();
    QCOMPARE(entries.size(), expected.size());
    for (int i = 0; i < entries.size(); ++i)
        QCOMPARE(HistoryEntry(entries.at(i).toObject()).expr(), expected.at(i));
}

void TestSessionsUi::restored_history_entries_replace_saved_fields()
{
    EvaluationContext context;
    context.extras.append(ResultLineContext {'e', 4, ComplexForm::Default});
    context.angle = 'd';
    HistoryEntry original(QStringLiteral("old"), Quantity(7), QStringLiteral("old interpreted"), context);
    original.setRenderedLines({QStringLiteral("old"), QStringLiteral("= 7")});
    original.setEditTimestamp(123);
    const QList<QJsonValue> results {
        QJsonValue(QJsonValue::Undefined), QJsonValue(QJsonValue::Null),
        QJsonValue(7), QJsonValue(QStringLiteral("invalid")), QJsonObject {}
    };
    for (const QJsonValue& result : results) {
        QJsonObject saved {{QLatin1String(SessionJsonKeys::HistoryEntry::EditTimestamp), 0}};
        if (!result.isUndefined())
            saved[QLatin1String(SessionJsonKeys::HistoryEntry::Result)] = result;
        const HistoryEntry fresh(saved);
        HistoryEntry reused(original);
        reused.deSerialize(saved);
        for (const HistoryEntry* entry : {&fresh, static_cast<const HistoryEntry*>(&reused)}) {
            QVERIFY(entry->expr().isEmpty());
            QVERIFY(entry->interpretedExpr().isEmpty());
            QVERIFY(!entry->hasContext());
            QVERIFY(entry->contextRef().extras.isEmpty());
            QCOMPARE(entry->contextRef().angle, 'r');
            QVERIFY(!entry->hasRenderedLines());
            QCOMPARE(entry->editTimestamp(), qint64(0));
            if (result.isObject())
                QCOMPARE(entry->result(), Quantity(0));
            else
                QVERIFY(entry->result().isNan());
        }
    }
    const qint64 before = QDateTime::currentMSecsSinceEpoch();
    HistoryEntry reused(original);
    reused.deSerialize(QJsonObject {});
    QVERIFY(reused.editTimestamp() >= before);
    QVERIFY(reused.editTimestamp() <= QDateTime::currentMSecsSinceEpoch());
}

void TestSessionsUi::restored_history_keeps_complex_and_quantity_results()
{
    Quantity length(42);
    length.modifyDimension(UnitQuantity::Length, Rational(1, 1));
    length.setDisplayUnit(CNumber(100), QStringLiteral("centimetre"));
    const QList<Quantity> values {
        Quantity(CNumber("1+2i")), length,
        Quantity::list({Quantity(1), Quantity(2)}),
        Quantity::matrix({{Quantity(1), Quantity(2)}, {Quantity(3), Quantity(4)}})
    };
    for (const Quantity& value : values) {
        HistoryEntry source(QStringLiteral("saved"), value, QStringLiteral("interpreted"));
        source.setRenderedLines({QStringLiteral("saved"), QStringLiteral("= saved result")});
        source.setEditTimestamp(17);
        QJsonObject saved;
        source.serialize(saved);
        HistoryEntry fresh(saved);
        HistoryEntry reused(QStringLiteral("old"), Quantity(99));
        reused.deSerialize(saved);
        QJsonObject freshJson;
        QJsonObject reusedJson;
        fresh.serialize(freshJson);
        reused.serialize(reusedJson);
        QCOMPARE(freshJson, saved);
        QCOMPARE(reusedJson, saved);
    }
}

void TestSessionsUi::restored_functions_resolve_session_user_units()
{
    Session source;
    Evaluator* evaluator = source.evaluator();
    for (const QString& expression : {QStringLiteral("[example]=10[K]"),
                                      QStringLiteral("kelvins(x)=x*1[K] in [example]")}) {
        evaluator->setExpression(expression);
        evaluator->eval();
        QVERIFY2(evaluator->error().isEmpty(), qPrintable(evaluator->error()));
    }
    QJsonObject saved;
    source.serialize(saved);

    Session restored;
    QVERIFY(restored.deSerialize(saved, false));
    QVERIFY(restored.hasUserUnit(QStringLiteral("example")));
    QVERIFY(restored.hasUserFunction(QStringLiteral("kelvins")));
}

void TestSessionsUi::restored_functions_resolve_global_user_units()
{
    Session source;
    Evaluator* evaluator = source.evaluator();
    for (const QString& expression : {QStringLiteral("[example]=10[K] ? Global User Unit"),
                                      QStringLiteral("kelvins(x)=x*1[K] in [example]")}) {
        evaluator->setExpression(expression);
        evaluator->eval();
        QVERIFY2(evaluator->error().isEmpty(), qPrintable(evaluator->error()));
    }
    QJsonObject saved;
    source.serialize(saved);
    QVERIFY(saved.value(QStringLiteral("units")).toArray().isEmpty());

    // Global definitions are applied only after the session is restored.
    Session restored;
    QVERIFY(restored.deSerialize(saved, false));
    QVERIFY(restored.hasUserFunction(QStringLiteral("kelvins")));
    QCOMPARE(restored.UserFunctionsToList().first().interpretedExpression(),
             source.UserFunctionsToList().first().interpretedExpression());
    evaluator = restored.evaluator();
    evaluator->setExpression(QStringLiteral("kelvins(2)"));
    evaluator->eval();
    QVERIFY(!evaluator->error().isEmpty());
    evaluator->setExpression(QStringLiteral("[example]=10[K] ? Global User Unit"));
    evaluator->eval();
    evaluator->setExpression(QStringLiteral("kelvins(20)"));
    const Quantity result = evaluator->eval();
    QVERIFY2(evaluator->error().isEmpty(), qPrintable(evaluator->error()));
    evaluator->setExpression(QStringLiteral("20[K]"));
    QCOMPARE(result, evaluator->eval());
}

void TestSessionsUi::history_replay_keeps_context_answer_and_timestamp()
{
    Settings& settings = *Settings::instance();
    ScopedEvaluationContext originalSettings(settings);
    settings.angleUnit = 'r';
    settings.multipleResultLinesEnabled = true;
    settings.secondaryResultEnabled = false;
    settings.tertiaryResultEnabled = true;
    settings.alternativeResultFormat = 'o';
    settings.secondaryResultPrecision = 7;
    settings.resultRoundingMode = Settings::ResultRoundingHalfAwayFromZero;
    setRuntimeResultRoundingMode(settings.resultRoundingMode);

    Session session;
    session.addVariable(Variable(QStringLiteral("ans"), Quantity(9), Variable::BuiltIn));
    Units::setRuntimeAngleMode('v');
    EvaluationContext degrees;
    degrees.angle = 'd';
    degrees.main.prec = 2;
    degrees.extras.append(ResultLineContext{'f', 3, ComplexForm::Default});
    degrees.round = Settings::ResultRoundingHalfEven;
    QList<HistoryEntry> entries {
        HistoryEntry(QStringLiteral("ans+1"), EvaluationContext{}),
        HistoryEntry(QStringLiteral("ans+sin(90)"), degrees)
    };
    entries[0].setEditTimestamp(101);
    entries[1].setEditTimestamp(202);

    int formatted = 0;
    QThread* const caller = QThread::currentThread();
    const auto replay = session.replayHistory(entries, 0, [&](HistoryEntry& entry, const Evaluator& evaluator) {
        QCOMPARE(QThread::currentThread(), caller);
        QCOMPARE(settings.angleUnit, entry.contextRef().angle);
        QCOMPARE(settings.resultPrecision, entry.contextRef().main.prec);
        QCOMPARE(runtimeResultRoundingMode(), entry.contextRef().round);
        QVERIFY(!entry.interpretedExpr().isEmpty());
        QCOMPARE(entry.interpretedExpr(), evaluator.interpretedExpression());
        entry.setRenderedLines({entry.interpretedExpr()});
        ++formatted;
    });

    QVERIFY2(replay.success, qPrintable(replay.error));
    QVERIFY(replay.hasAnswer);
    QCOMPARE(formatted, 2);
    QCOMPARE(session.historySize(), 2);
    QCOMPARE(session.historyEntryAtRef(0).result(), Quantity(10));
    QCOMPARE(session.historyEntryAtRef(0).editTimestamp(), 101);
    const HistoryEntry& last = session.historyEntryAtRef(1);
    QCOMPARE(last.result(), Quantity(11));
    QCOMPARE(last.editTimestamp(), 202);
    QCOMPARE(last.contextRef().extras.first().prec, 3);
    QCOMPARE(last.renderedLines(), QStringList{last.interpretedExpr()});
    QCOMPARE(session.getVariable(QStringLiteral("ans")).value(), Quantity(11));

    QCOMPARE(settings.angleUnit, 'r');
    QCOMPARE(Units::runtimeAngleMode(), 'v');
    QCOMPARE(runtimeResultRoundingMode(), Settings::ResultRoundingHalfAwayFromZero);
    QVERIFY(settings.multipleResultLinesEnabled);
    QVERIFY(!settings.secondaryResultEnabled);
    QVERIFY(settings.tertiaryResultEnabled);
    QCOMPARE(settings.alternativeResultFormat, 'o');
    QCOMPARE(settings.secondaryResultPrecision, 7);
}

void TestSessionsUi::failed_history_replay_rolls_back_session()
{
    Session session;
    session.addVariable(Variable(QStringLiteral("ans"), Quantity(42), Variable::BuiltIn));
    session.addVariable(Variable(QStringLiteral("localvalue"), Quantity(7)));
    session.setEditorText(QStringLiteral("Draft"));
    session.addHistoryEntry(HistoryEntry(QStringLiteral("6*7"), Quantity(42)));
    QJsonObject before;
    session.serialize(before);

    const EvaluationContext previous = EvaluationContext::fromSettings(*Settings::instance());
    EvaluationContext replayContext = previous;
    replayContext.angle = 'g';
    replayContext.round = Settings::ResultRoundingTowardZero;
    const QList<HistoryEntry> entries {
        HistoryEntry(QStringLiteral("newvalue=9"), replayContext),
        HistoryEntry(QStringLiteral("[metre]+[second]"), replayContext)
    };
    const auto replay = session.replayHistory(entries, 0);
    QVERIFY(!replay.success);
    QCOMPARE(replay.errorIndex, 1);
    QVERIFY(!replay.error.isEmpty());

    QJsonObject after;
    session.serialize(after);
    QCOMPARE(after, before);
    QCOMPARE(session.editorText(), QStringLiteral("Draft"));
    QCOMPARE(Settings::instance()->angleUnit, previous.angle);
    QCOMPARE(Settings::instance()->resultRoundingMode, previous.round);
}

void TestSessionsUi::history_move_and_insert_use_the_values_at_that_position()
{
    Session session;
    session.addVariable(Variable(QStringLiteral("externalvalue"), Quantity(3)));
    const EvaluationContext context = EvaluationContext::fromSettings(*Settings::instance());
    const QStringList expressions{
        QStringLiteral("? Initial comment"),
        QStringLiteral("wert_a = 2"),
        QStringLiteral("wert_b = externalvalue"),
        QStringLiteral("berechnung = wert_a + wert_b"),
        QStringLiteral("wert_a = 10")
    };
    for (const QString& expression : expressions) {
        Evaluator* evaluator = session.evaluator();
        evaluator->setExpression(expression);
        const Quantity result = evaluator->evalUpdateAns();
        QVERIFY2(evaluator->error().isEmpty(), qPrintable(evaluator->error()));
        session.addHistoryEntry(HistoryEntry(expression, result, evaluator->interpretedExpression(), context));
    }

    auto replay = session.moveHistoryEntry(4, 3);
    QVERIFY2(replay.success, qPrintable(replay.error));
    QCOMPARE(session.historyEntryAt(4).result(), Quantity(13));
    QCOMPARE(session.getVariable(QStringLiteral("ans")).value(), Quantity(13));

    replay = session.insertHistoryExpression(4, HistoryEntry(QStringLiteral("wert_b = ans * 2"), context));
    QVERIFY2(replay.success, qPrintable(replay.error));
    QCOMPARE(session.historyEntryAt(4).result(), Quantity(20));
    QCOMPARE(session.historyEntryAt(5).result(), Quantity(30));
    QCOMPARE(session.getVariable(QStringLiteral("externalvalue")).value(), Quantity(3));

    replay = session.insertHistoryExpression(5, HistoryEntry(QStringLiteral("? Explanation"), context));
    QVERIFY2(replay.success, qPrintable(replay.error));
    QVERIFY(session.historyEntryAt(5).result().isNan());
    replay = session.moveHistoryEntry(5, 6);
    QVERIFY2(replay.success, qPrintable(replay.error));
    QCOMPARE(session.historyEntryAt(6).expr(), QStringLiteral("? Explanation"));
    QCOMPARE(session.historyEntryAt(5).result(), Quantity(30));
    QCOMPARE(session.getVariable(QStringLiteral("ans")).value(), Quantity(30));
}

void TestSessionsUi::history_rewrite_rejects_missing_dependencies_and_incompatible_units()
{
    Session session;
    const EvaluationContext context = EvaluationContext::fromSettings(*Settings::instance());
    for (const QString& expression : {
             QStringLiteral("widthvalue = 2[metre]"),
             QStringLiteral("widthvalue + 3[metre]"),
             QStringLiteral("widthvalue = 10[second]")}) {
        Evaluator* evaluator = session.evaluator();
        evaluator->setExpression(expression);
        const Quantity result = evaluator->evalUpdateAns();
        QVERIFY2(evaluator->error().isEmpty(), qPrintable(evaluator->error()));
        session.addHistoryEntry(HistoryEntry(expression, result, evaluator->interpretedExpression(), context));
    }
    QJsonObject before;
    session.serialize(before);

    const auto missing = session.moveHistoryEntry(1, 0);
    QVERIFY(!missing.success);
    QCOMPARE(missing.errorIndex, 0);
    QVERIFY(!missing.error.isEmpty());
    const auto incompatible = session.moveHistoryEntry(2, 1);
    QVERIFY(!incompatible.success);
    QCOMPARE(incompatible.errorIndex, 2);
    QVERIFY(!incompatible.error.isEmpty());
    const auto insertion = session.insertHistoryExpression(
        1, HistoryEntry(QStringLiteral("widthvalue = 10[second]"), context));
    QVERIFY(!insertion.success);
    QCOMPARE(insertion.errorIndex, 2);

    QJsonObject after;
    session.serialize(after);
    QCOMPARE(after, before);
}

void TestSessionsUi::recovered_answer_uses_saved_context()
{
    Settings& settings = *Settings::instance();
    ScopedEvaluationContext originalSettings(settings);
    settings.angleUnit = 'r';
    settings.multipleResultLinesEnabled = false;
    settings.secondaryResultEnabled = true;
    settings.secondaryResultPrecision = 11;

    EvaluationContext context;
    context.angle = 'd';
    context.extras.append(ResultLineContext{'f', 2, ComplexForm::Default});
    const HistoryEntry entry(QStringLiteral("sin(90)"), CMath::nan(), QString(), context);
    QJsonObject savedEntry;
    entry.serialize(savedEntry);
    QJsonObject json = sessionJson(QStringLiteral("Recovered"));
    json.insert(QLatin1String(SessionJsonKeys::History), QJsonArray{savedEntry});

    Session session;
    QVERIFY(session.deSerialize(json, false));
    QCOMPARE(session.getVariable(QStringLiteral("ans")).value(), Quantity(1));
    QCOMPARE(settings.angleUnit, 'r');
    QVERIFY(!settings.multipleResultLinesEnabled);
    QVERIFY(settings.secondaryResultEnabled);
    QCOMPARE(settings.secondaryResultPrecision, 11);
}

void TestSessionsUi::quantity_copies_preserve_shared_dimensions()
{
    const QMap<UnitQuantity, Rational> empty;
    Quantity scalar(42);
    Quantity scalarCopy(scalar);
    Quantity assigned(7);
    assigned = scalar;
    QVERIFY(scalarCopy.getDimensionByQuantity().isSharedWith(empty));
    QVERIFY(assigned.getDimensionByQuantity().isSharedWith(empty));

    Quantity source(42);
    source.modifyDimension(UnitQuantity::Length, Rational(1, 1));
    const auto originalDimensions = source.getDimensionByQuantity();
    Quantity copy(source);
    assigned = source;
    QVERIFY(copy.getDimensionByQuantity().isSharedWith(originalDimensions));
    QVERIFY(assigned.getDimensionByQuantity().isSharedWith(originalDimensions));
    copy.modifyDimension(UnitQuantity::Time, Rational(-1, 1));
    QVERIFY(!source.getDimensionByQuantity().contains(UnitQuantity::Time));
    QVERIFY(!assigned.getDimensionByQuantity().contains(UnitQuantity::Time));
    copy.modifyDimension(UnitQuantity::Length, Rational(0, 1));
    QVERIFY(source.getDimensionByQuantity().contains(UnitQuantity::Length));
}

void TestSessionsUi::startup_deserialization_reports_history_phases()
{
    Session source;
    const QStringList lines {QStringLiteral("6*7"), QStringLiteral("= 42")};
    for (int i = 0; i < 3; ++i) {
        HistoryEntry entry(QStringLiteral("6*7"), Quantity(42), QStringLiteral("6*7"));
        entry.setRenderedLines(lines);
        source.addHistoryEntry(entry);
    }
    QJsonObject saved;
    source.serialize(saved);
    Session restored;

    StartupDiagnostics::begin();
    const auto stopDiagnostics = qScopeGuard([] {
        StartupDiagnostics::firstPaintFinished();
        StartupDiagnostics::finishWhenIdle();
    });
    for (int i = 0; i < 2; ++i)
        QVERIFY(restored.deSerialize(saved, false));
    // Restoring keeps the entries as JSON until something reads them.
    QVERIFY(restored.hasDeferredHistory());
    QCOMPARE(restored.historySize(), 3);
    const auto phaseCalls = [](const QString& name) {
        for (const auto& phase : StartupDiagnostics::snapshot().phases) {
            if (phase.name == name)
                return phase.calls;
        }
        return 0;
    };
    QCOMPARE(phaseCalls(QStringLiteral("Append restored history entry")), 0);
    QCOMPARE(restored.historyEntryAtRef(0).renderedLines(), lines);
    QVERIFY(!restored.hasDeferredHistory());
    StartupDiagnostics::firstPaintFinished();
    StartupDiagnostics::finishWhenIdle();
    const auto snapshot = StartupDiagnostics::snapshot();
    QVERIFY(snapshot.complete);
    QCOMPARE(phaseCalls(QStringLiteral("Load deferred session history")), 1);
    QCOMPARE(phaseCalls(QStringLiteral("Append restored history entry")), 3);
    const QStringList historyPhases {
        QStringLiteral("Initialize restored history entry"),
        QStringLiteral("Read saved history expressions"),
        QStringLiteral("Deserialize saved history result"),
        QStringLiteral("Deserialize saved history context"),
        QStringLiteral("Read saved history timestamp"),
        QStringLiteral("Read saved history display lines"),
        QStringLiteral("Append restored history entry")
    };
    for (const QString& name : historyPhases) {
        const auto phase = std::find_if(snapshot.phases.cbegin(), snapshot.phases.cend(),
                                       [&name](const auto& item) { return item.name == name; });
        QVERIFY2(phase != snapshot.phases.cend(), qPrintable(name));
        // Recovering ans also reads single entries during each restore.
        QVERIFY(phase->calls >= 3);
        QVERIFY(!phase->worker);
        QVERIFY(phase->firstStartNs >= 0);
        QVERIFY(phase->totalNs >= phase->longestNs);
    }
    QCOMPARE(restored.historySize(), 3);
    QCOMPARE(restored.historyEntryAtRef(0).renderedLines(), lines);
    QCOMPARE(restored.getVariable(QStringLiteral("ans")).value(), Quantity(42));
}

void TestSessionsUi::deferred_history_round_trips_and_trims_without_loading()
{
    Session source;
    source.setHistoryLimit(0);
    for (int i = 1; i <= 5; ++i)
        source.addHistoryEntry(HistoryEntry(QString::number(i), Quantity(i)));
    QJsonObject saved;
    source.serialize(saved);
    const QJsonArray savedHistory = saved.value(QLatin1String(SessionJsonKeys::History)).toArray();

    Session restored;
    QVERIFY(restored.deSerialize(saved, false));
    QVERIFY(restored.hasDeferredHistory());
    QCOMPARE(restored.historySize(), 5);
    QCOMPARE(restored.getVariable(QStringLiteral("ans")).value(), Quantity(5));

    // Saving writes the deferred entries back without converting them.
    QJsonObject unchanged;
    restored.serialize(unchanged);
    QCOMPARE(unchanged.value(QLatin1String(SessionJsonKeys::History)).toArray(), savedHistory);
    QVERIFY(restored.hasDeferredHistory());

    // A lower limit drops the oldest deferred entries, as it does for loaded ones.
    restored.setHistoryLimit(3);
    QVERIFY(restored.hasDeferredHistory());
    QCOMPARE(restored.historySize(), 3);
    QJsonObject trimmed;
    restored.serialize(trimmed);
    const QJsonArray trimmedHistory = trimmed.value(QLatin1String(SessionJsonKeys::History)).toArray();
    QCOMPARE(trimmedHistory.size(), 3);
    QCOMPARE(HistoryEntry(trimmedHistory.first().toObject()).expr(), QStringLiteral("3"));
    // Raising the limit again does not bring dropped entries back.
    restored.setHistoryLimit(0);
    QCOMPARE(restored.historySize(), 3);

    const Session copy(restored);
    QCOMPARE(copy.historySize(), 3);
    QCOMPARE(restored.historyEntryAtRef(0).expr(), QStringLiteral("3"));
    QVERIFY(!restored.hasDeferredHistory());
    restored.addHistoryEntry(HistoryEntry(QStringLiteral("6"), Quantity(6)));
    QCOMPARE(restored.historySize(), 4);
    QCOMPARE(restored.historyEntryAtRef(3).expr(), QStringLiteral("6"));
    QCOMPARE(copy.historyEntryAtRef(2).expr(), QStringLiteral("5"));
}

void TestSessionsUi::startup_batched_timings_finish_after_flush()
{
    StartupDiagnostics::begin();
    const auto stopDiagnostics = qScopeGuard([] {
        StartupDiagnostics::firstPaintFinished();
        StartupDiagnostics::finishWhenIdle();
    });
    {
        StartupDiagnostics::BatchedScope ignored("Outside startup timing batch");
    }
    {
        StartupDiagnostics::Batch outer;
        {
            StartupDiagnostics::BatchedScope timing("Nested startup timing batch");
        }
        {
            StartupDiagnostics::Batch inner;
            StartupDiagnostics::BatchedScope timing("Nested startup timing batch");
        }
        StartupDiagnostics::firstPaintFinished();
        StartupDiagnostics::finishWhenIdle();
        QVERIFY(StartupDiagnostics::isRecording());
    }
    StartupDiagnostics::finishWhenIdle();
    const auto snapshot = StartupDiagnostics::snapshot();
    QVERIFY(snapshot.complete);
    QCOMPARE(snapshot.phases.size(), 1);
    QCOMPARE(snapshot.phases.first().name, QStringLiteral("Nested startup timing batch"));
    QCOMPARE(snapshot.phases.first().calls, 2);
}

void TestSessionsUi::startup_numeric_history_keeps_unit_registry_unloaded()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    const QString name = QStringLiteral("NumericHistory");
    QVERIFY(QDir().mkpath(QFileInfo(storage.path(name)).path()));
    writeFile(storage.path(name), QJsonDocument(sessionJson(name)).toJson());
    guard.settings->autoCalc = false;
    guard.settings->sessionLayoutJson = QString::fromUtf8(QJsonDocument(QJsonObject {
        { QStringLiteral("scheme"), 1 },
        { QStringLiteral("kind"), QStringLiteral("session-layout") },
        { QStringLiteral("windows"), QJsonArray {startupSessionWindow(name, QStringLiteral("saved"))} }
    }).toJson());

    StartupDiagnostics::begin();
    const auto stopDiagnostics = qScopeGuard([] {
        StartupDiagnostics::firstPaintFinished();
        StartupDiagnostics::finishWhenIdle();
    });
    for (const QString& emptyName : {QString(), QStringLiteral(" \t\n")}) {
        HNumber output(123);
        QVERIFY(!Units::isAffineUnitName(emptyName));
        QVERIFY(!Units::tryConvertAffineToBase(emptyName, HNumber(42), &output));
        QCOMPARE(output, HNumber(123));
        QVERIFY(!Units::tryConvertAffineFromBase(emptyName, HNumber(42), &output));
        QCOMPARE(output, HNumber(123));
    }
    MainWindow window;
    window.showWhenReady();
    QTRY_VERIFY(window.isVisible());
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(display);
    QCOMPARE(display->session()->name(), name);
    QCOMPARE(display->session()->historySize(), 1);
    QVERIFY(display->toPlainText().contains(QStringLiteral("42")));
    for (const auto& phase : StartupDiagnostics::snapshot().phases)
        QVERIFY(phase.name != QLatin1String("Build built-in unit registry"));

    // The first temperature conversion must still initialize and use the units.
    HNumber temperature;
    QVERIFY(Units::tryConvertAffineToBase(QStringLiteral(" degC "), HNumber(0), &temperature));
    QCOMPARE(temperature, HNumber("273.15"));
    QVERIFY(Units::tryConvertAffineFromBase(QStringLiteral("degF"), temperature, &temperature));
    QCOMPARE(temperature, HNumber(32));
}

void TestSessionsUi::startup_applies_window_flags_before_polishing_panes_data()
{
    QTest::addColumn<bool>("alwaysOnTop");
    QTest::newRow("normal") << false;
    QTest::newRow("always-on-top") << true;
}

void TestSessionsUi::startup_applies_window_flags_before_polishing_panes()
{
    QFETCH(bool, alwaysOnTop);
    if (UiTestFixture::isWayland())
        QSKIP("Wayland does not support the always-on-top window setting", );
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    guard.settings->windowAlwaysOnTop = alwaysOnTop;
    class PanePolishObserver : public QObject {
    public:
        bool observed = false;
        bool flagAtFirstPolish = false;
        bool eventFilter(QObject* object, QEvent* event) override
        {
            if (!observed && event->type() == QEvent::Polish) {
                if (auto* display = qobject_cast<ResultDisplay*>(object)) {
                    observed = true;
                    flagAtFirstPolish = display->window()->windowFlags().testFlag(Qt::WindowStaysOnTopHint);
                }
            }
            return false;
        }
    } observer;
    qApp->installEventFilter(&observer);
    MainWindow window(false);
    QVERIFY(observer.observed);
    QCOMPARE(observer.flagAtFirstPolish, alwaysOnTop);
    QCOMPARE(window.windowFlags().testFlag(Qt::WindowStaysOnTopHint), alwaysOnTop);
    QVERIFY(!window.isVisible());
}

void TestSessionsUi::startup_initializes_only_requested_units()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    StartupDiagnostics::begin();
    const auto stopDiagnostics = qScopeGuard([] {
        StartupDiagnostics::firstPaintFinished();
        StartupDiagnostics::finishWhenIdle();
    });
    const QStringList identifiers = Evaluator::builtInUnitIdentifiers();
    QVERIFY(identifiers.contains(QStringLiteral("km")));
    QVERIFY(identifiers.contains(QStringLiteral("KiB")));
    QVERIFY(Units::isBuiltInUnitIdentifier(QStringLiteral("mrad")));
    QVERIFY(Units::tryGetBuiltInUnitValue(QStringLiteral("km"), nullptr));
    QVERIFY(Units::tryGetBuiltInUnitQuantity(QStringLiteral("mrad"), 'd', nullptr));
    for (const auto& phase : StartupDiagnostics::snapshot().phases)
        QVERIFY(phase.name != QLatin1String("Construct built-in unit value"));

    MainWindow window(false);
    Editor* editor = window.findChild<Editor*>();
    QVERIFY(editor);
    Session session;
    Evaluator* evaluator = session.evaluator();
    evaluator->setExpression(QStringLiteral("6*7"));
    QCOMPARE(evaluator->evalUpdateAns(), Quantity(42));
    QVERIFY(evaluator->error().isEmpty());
    editor->setText(QStringLiteral("kilo"));
    EditorCompletion* completion = editor->findChild<EditorCompletion*>();
    QVERIFY(completion);
    completion->showCompletion({QStringLiteral("kilometre:Kilometre")});
    QVERIFY(completion->isVisible());
    for (const auto& phase : StartupDiagnostics::snapshot().phases)
        QVERIFY(phase.name != QLatin1String("Initialize requested built-in unit"));

    evaluator->setExpression(QStringLiteral("2[km] in [m]"));
    const Quantity converted = evaluator->evalUpdateAns();
    QVERIFY2(evaluator->error().isEmpty(), qPrintable(evaluator->error()));
    QCOMPARE(converted.numericValue(), CNumber(2000));
    QVERIFY(converted.sameDimension(Units::metre()));
    for (const auto& phase : StartupDiagnostics::snapshot().phases) {
        QVERIFY(phase.name != QLatin1String("Materialize all built-in unit values"));
        QVERIFY(phase.name != QLatin1String("Prepare built-in unit display lookup"));
        QVERIFY(phase.name != QLatin1String("Apply angle mode to unit lookup"));
    }
}

void TestSessionsUi::startup_keeps_reused_pane_parented_data()
{
    QTest::addColumn<int>("layoutKind");
    QTest::newRow("tabs") << 0;
    QTest::newRow("nested-split") << 1;
    QTest::newRow("empty-split-before-pane") << 2;
}

void TestSessionsUi::startup_keeps_reused_pane_parented()
{
    QFETCH(int, layoutKind);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    const QString name = QStringLiteral("Retained");
    QVERIFY(QDir().mkpath(QFileInfo(storage.path(name)).path()));
    writeFile(storage.path(name), QJsonDocument(sessionJson(name)).toJson());
    QJsonObject windowState = startupSessionWindow(name, QStringLiteral("saved"));
    if (layoutKind != 0) {
        QJsonObject pane = windowState.value(QStringLiteral("root")).toObject();
        pane.insert(QStringLiteral("type"), QStringLiteral("pane"));
        QJsonObject nested {
            { QStringLiteral("type"), QStringLiteral("split") },
            { QStringLiteral("children"), QJsonArray {pane} }
        };
        if (layoutKind == 2)
            nested.insert(QStringLiteral("children"), QJsonArray());
        windowState.insert(QStringLiteral("root"), QJsonObject {
            { QStringLiteral("type"), QStringLiteral("split") },
            { QStringLiteral("children"), layoutKind == 2 ? QJsonArray {nested, pane} : QJsonArray {nested} }
        });
    }
    guard.settings->sessionLayoutJson = QString::fromUtf8(QJsonDocument(QJsonObject {
        { QStringLiteral("scheme"), 1 },
        { QStringLiteral("kind"), QStringLiteral("session-layout") },
        { QStringLiteral("windows"), QJsonArray {windowState} }
    }).toJson());
    class ParentObserver : public QObject {
    public:
        int detached = 0;
        int changes = 0;
        bool eventFilter(QObject* object, QEvent* event) override
        {
            if (event->type() == QEvent::ParentChange) {
                ++changes;
                if (!object->parent())
                    ++detached;
            }
            return false;
        }
    } observer;
    MainWindow window;
    QPointer<ResultDisplay> display = window.findChild<ResultDisplay*>();
    QPointer<QWidget> pane = paneWidgetForDisplay(display);
    QVERIFY(pane);
    pane->installEventFilter(&observer);
    window.showWhenReady();
    QTRY_VERIFY(display && display->session()->name() == name);
    QTRY_VERIFY(window.isVisible());
    QCOMPARE(observer.detached, 0);
    QCOMPARE(observer.changes, layoutKind == 1 ? 1 : 0);
    if (layoutKind == 2) {
        auto* splitter = qobject_cast<QSplitter*>(pane->parentWidget());
        QVERIFY(splitter);
        QCOMPARE(splitter->indexOf(pane), 1);
    }
    QCOMPARE(editorForDisplay(display)->text(), QStringLiteral("saved draft"));
    QCOMPARE(display->session()->historySize(), 1);
}

void TestSessionsUi::startup_geometry_fallback_data()
{
    QTest::addColumn<int>("geometryKind");
    QTest::newRow("saved") << 0;
    QTest::newRow("missing") << 1;
    QTest::newRow("corrupt") << 2;
    QTest::newRow("off-screen") << 3;
    QTest::newRow("maximized") << 4;
}

void TestSessionsUi::startup_geometry_fallback()
{
    QFETCH(int, geometryKind);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    QWidget source;
    source.setGeometry(100, 100, 700, 500);
    if (geometryKind == 3)
        source.move(-20000, -20000);
    if (geometryKind == 4)
        source.setWindowState(Qt::WindowMaximized);
    QByteArray geometry = source.saveGeometry();
    if (geometryKind == 1)
        geometry.clear();
    if (geometryKind == 2)
        geometry = QByteArrayLiteral("invalid geometry");
    const QString name = QStringLiteral("Geometry");
    QVERIFY(QDir().mkpath(QFileInfo(storage.path(name)).path()));
    writeFile(storage.path(name), QJsonDocument(sessionJson(name)).toJson());
    QJsonObject saved = startupSessionWindow(name, QStringLiteral("saved"));
    saved.insert(QStringLiteral("geometry"), QString::fromLatin1(geometry.toBase64()));
    guard.settings->windowGeometry.clear();
    guard.settings->keypadVisible = false;
    guard.settings->keypadMode = Settings::KeypadModeDisabled;
    guard.settings->sessionLayoutJson = QString::fromUtf8(QJsonDocument(QJsonObject {
        { QStringLiteral("scheme"), 1 },
        { QStringLiteral("kind"), QStringLiteral("session-layout") },
        { QStringLiteral("windows"), QJsonArray {saved} }
    }).toJson());
    MainWindow window;
    if (geometryKind == 0)
        QCOMPARE(window.size(), QSize(700, 500));
    if (geometryKind == 1 || geometryKind == 2)
        QCOMPARE(window.size(), QSize(640, 480));
    window.showWhenReady();
    QTRY_VERIFY(window.isVisible());
    QTRY_COMPARE(window.findChild<ResultDisplay*>()->session()->name(), name);
    if (geometryKind == 4) {
        QTRY_VERIFY(window.isMaximized());
    } else {
        const QSize expected = geometryKind == 1 || geometryKind == 2
            ? QSize(640, 480) : QSize(700, 500);
        QTRY_COMPARE(window.size(), expected);
        QVERIFY(QGuiApplication::primaryScreen()->availableGeometry().intersects(window.frameGeometry()));
    }
}

void TestSessionsUi::startup_reuses_initial_pane_data()
{
    QTest::addColumn<int>("layoutKind");
    QTest::addColumn<bool>("classic");
    const QStringList layouts { QStringLiteral("single"), QStringLiteral("tabs"),
        QStringLiteral("split"), QStringLiteral("nested"),
        QStringLiteral("missing-first-session") };
    for (int kind = 0; kind < layouts.size(); ++kind) {
        QTest::newRow(qPrintable(layouts.at(kind) + QStringLiteral("-modern"))) << kind << false;
        QTest::newRow(qPrintable(layouts.at(kind) + QStringLiteral("-classic"))) << kind << true;
    }
}

void TestSessionsUi::startup_shows_restored_session_on_first_show_data()
{
    QTest::addColumn<bool>("savedLayout");
    QTest::addColumn<bool>("savedSession");
    QTest::addColumn<bool>("alwaysOnTop");
    for (bool layout : {false, true}) {
        for (bool session : {false, true}) {
            if (!layout && session)
                continue;
            for (bool onTop : {false, true}) {
                QTest::addRow("layout-%d-session-%d-on-top-%d", layout, session, onTop)
                    << layout << session << onTop;
            }
        }
    }
}

void TestSessionsUi::startup_shows_restored_session_on_first_show()
{
    QFETCH(bool, savedLayout);
    QFETCH(bool, savedSession);
    QFETCH(bool, alwaysOnTop);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    Settings* settings = guard.settings;
    settings->openPrivateTabOnStartup = false;
    settings->windowAlwaysOnTop = alwaysOnTop;
    settings->windowOnfullScreen = false;
    settings->windowState.clear();
    settings->windowGeometry.clear();
    settings->sessionLayoutJson.clear();
    const QString name = savedLayout ? QStringLiteral("Saved-Startup") : QStringLiteral("Untitled-1");
    if (savedSession) {
        QVERIFY(QDir().mkpath(QFileInfo(storage.path(name)).path()));
        writeFile(storage.path(name), QJsonDocument(sessionJson(name)).toJson());
    }
    if (savedLayout) {
        settings->sessionLayoutJson = QString::fromUtf8(QJsonDocument(QJsonObject {
            { QStringLiteral("scheme"), 1 },
            { QStringLiteral("kind"), QStringLiteral("session-layout") },
            { QStringLiteral("windows"), QJsonArray { QJsonObject {
                { QStringLiteral("id"), QStringLiteral("saved") },
                { QStringLiteral("root"), QJsonObject {
                    { QStringLiteral("type"), QStringLiteral("tabs") },
                    { QStringLiteral("active"), name },
                    { QStringLiteral("tabs"), QJsonArray { QJsonObject {
                        { QStringLiteral("name"), name }
                    } } }
                } }
            } } }
        }).toJson(QJsonDocument::Compact));
    }
    class StartupWindow : public MainWindow {
    public:
        int showCount = 0;
        int firstHistorySize = -1;
        QString firstName;
        QString firstText;
    protected:
        void showEvent(QShowEvent* event) override
        {
            if (showCount++ == 0) {
                const auto* display = findChild<ResultDisplay*>();
                firstHistorySize = display->session()->historySize();
                firstName = display->session()->name();
                firstText = display->toPlainText();
            }
            MainWindow::showEvent(event);
        }
    };
    StartupDiagnostics::begin();
    const auto finishRecording = qScopeGuard([]() {
        StartupDiagnostics::firstPaintFinished();
        StartupDiagnostics::finishWhenIdle();
    });
    StartupWindow window;
    QVERIFY(!window.isVisible());
    window.showWhenReady();
    QVERIFY(!window.isVisible());
    QCOMPARE(window.showCount, 0);
    QTRY_VERIFY(window.isVisible());
    QCOMPARE(window.showCount, 1);
    QCOMPARE(window.firstHistorySize, savedSession ? 1 : 0);
    QCOMPARE(window.firstName, savedSession ? name : QStringLiteral("Untitled-1"));
    if (savedSession)
        QVERIFY(window.firstText.contains(QStringLiteral("42")));
    QCOMPARE(window.windowFlags().testFlag(Qt::WindowStaysOnTopHint),
             alwaysOnTop && !UiTestFixture::isWayland());
    int themeCalls = 0;
    const StartupDiagnostics::Phase* show = nullptr;
    const StartupDiagnostics::Phase* layout = nullptr;
    const StartupDiagnostics::Phase* system = nullptr;
    const auto snapshot = StartupDiagnostics::snapshot();
    for (const auto& phase : snapshot.phases) {
        if (phase.name == QLatin1String("Apply pane themes"))
            themeCalls += phase.calls;
        else if (phase.name == QLatin1String("Show native window and activate layout"))
            show = &phase;
        else if (phase.name == QLatin1String("Polish and lay out window before showing"))
            layout = &phase;
        else if (phase.name == QLatin1String("Show window in window system"))
            system = &phase;
    }
    QCOMPARE(themeCalls, 1);
    // Showing splits into laying out the window and the window system's show.
    QVERIFY(show);
    QVERIFY(layout);
    QVERIFY(system);
    QCOMPARE(layout->calls, 1);
    QCOMPARE(system->calls, 1);
    QVERIFY(layout->firstStartNs >= show->firstStartNs);
    QVERIFY(system->firstStartNs >= layout->firstStartNs + layout->totalNs);
    QVERIFY(layout->totalNs + system->totalNs <= show->totalNs);
}

void TestSessionsUi::startup_restores_drafts_without_autocomplete_data()
{
    QTest::addColumn<bool>("split");
    QTest::newRow("single-pane") << false;
    QTest::newRow("split-panes") << true;
}

void TestSessionsUi::startup_restores_drafts_without_autocomplete()
{
    QFETCH(bool, split);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    guard.settings->openPrivateTabOnStartup = false;
    guard.settings->windowPositionSave = true;
    const QString firstDraft = QStringLiteral("1 + si");
    const QString secondDraft = QStringLiteral("2 + co");
    {
        MainWindow saved(false);
        saved.show();
        QVERIFY(QTest::qWaitForWindowExposed(&saved));
        if (!UiTestFixture::activateWindow(&saved))
            return;
        Editor* first = saved.findChild<Editor*>();
        QVERIFY(first);
        first->setFocus();
        QTest::keyClicks(first, "1+si");
        QCOMPARE(first->text(), firstDraft);
        Editor* activeEditor = first;
        if (split) {
            QVERIFY(QMetaObject::invokeMethod(&saved, "splitActivePaneRight"));
            const auto editors = saved.findChildren<Editor*>();
            QCOMPARE(editors.size(), 2);
            Editor* second = editors.first() == first ? editors.last() : editors.first();
            second->setFocus();
            QTest::keyClicks(second, "2+co");
            QCOMPARE(second->text(), secondDraft);
            activeEditor = second;
        }
        auto* popup = activeEditor->findChild<QWidget*>(QStringLiteral("editorCompletionPopup"));
        QVERIFY(popup);
        QTRY_VERIFY(popup->isVisible());
        saved.persistSessionAndSettingsForShutdown();
    }
    class PopupWatcher : public QObject {
    public:
        bool shown = false;

    private:
        bool eventFilter(QObject* object, QEvent* event) override
        {
            if (event->type() == QEvent::Show
                && object->objectName() == QLatin1String("editorCompletionPopup")) {
                shown = true;
            }
            return false;
        }
    } watcher;
    qApp->installEventFilter(&watcher);
    class StartupWindow : public MainWindow {
        void showEvent(QShowEvent* event) override
        {
            MainWindow::showEvent(event);
            // A platform font change can arrive after the restored draft is in place.
            QTimer::singleShot(0, this, [this]() {
                for (Editor* editor : findChildren<Editor*>())
                    editor->increaseFontPointSize();
            });
        }
    } restored;
    restored.showWhenReady();
    QTRY_VERIFY(restored.isVisible());
    if (!UiTestFixture::activateWindow(&restored))
        return;
    QVERIFY(QTest::qWaitForWindowActive(&restored));
    const auto editors = restored.findChildren<Editor*>();
    QCOMPARE(editors.size(), split ? 2 : 1);
    QStringList drafts;
    for (Editor* editor : editors) {
        drafts.append(editor->text());
        QCOMPARE(editor->cursorPosition(), editor->text().size());
    }
    drafts.sort();
    QCOMPARE(drafts, split ? QStringList({firstDraft, secondDraft}) : QStringList({firstDraft}));
    auto* activeEditor = qobject_cast<Editor*>(restored.focusWidget());
    QVERIFY(activeEditor);
    auto* popup = activeEditor->findChild<QWidget*>(QStringLiteral("editorCompletionPopup"));
    QVERIFY(popup);
    QTest::qWait(100);
    QVERIFY(!watcher.shown);
    QVERIFY(!popup->isVisible());

    QTest::keyClick(activeEditor, Qt::Key_Backspace);
    QTRY_VERIFY(popup->isVisible());
}

void TestSessionsUi::startup_reads_hidden_tab_file_when_opened()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    Settings* settings = guard.settings;
    settings->openPrivateTabOnStartup = false;
    settings->windowState.clear();
    settings->windowGeometry.clear();
    settings->startupUserDefinitions = QStringLiteral("sharedvalue=99");
    UserDefinitions::saveFrom(settings);
    const QString shown = QStringLiteral("Shown-Tab");
    const QString hidden = QStringLiteral("Hidden-Tab");
    for (const QString& name : {shown, hidden}) {
        QVERIFY(QDir().mkpath(QFileInfo(storage.path(name)).path()));
        writeFile(storage.path(name), QJsonDocument(sessionJson(name)).toJson());
    }
    settings->sessionLayoutJson = QString::fromUtf8(QJsonDocument(QJsonObject {
        { QStringLiteral("scheme"), 1 },
        { QStringLiteral("kind"), QStringLiteral("session-layout") },
        { QStringLiteral("windows"), QJsonArray { QJsonObject {
            { QStringLiteral("id"), QStringLiteral("saved") },
            { QStringLiteral("root"), QJsonObject {
                { QStringLiteral("type"), QStringLiteral("tabs") },
                { QStringLiteral("active"), shown },
                { QStringLiteral("tabs"), QJsonArray {
                    QJsonObject { { QStringLiteral("name"), shown } },
                    QJsonObject { { QStringLiteral("name"), hidden } }
                } }
            } }
        } } }
    }).toJson(QJsonDocument::Compact));
    StartupDiagnostics::begin();
    const auto finishRecording = qScopeGuard([]() {
        StartupDiagnostics::firstPaintFinished();
        StartupDiagnostics::finishWhenIdle();
    });
    const auto phaseCalls = [](const char* name) {
        for (const auto& phase : StartupDiagnostics::snapshot().phases) {
            if (phase.name == QLatin1String(name))
                return phase.calls;
        }
        return 0;
    };
    MainWindow window;
    window.showWhenReady();
    QTRY_VERIFY(window.isVisible());
    auto* display = window.findChild<ResultDisplay*>();
    QVERIFY(display);
    QTRY_COMPARE(display->session()->name(), shown);
    QCoreApplication::processEvents();
    // Only the tab on screen reads its file and converts its saved history.
    QCOMPARE(phaseCalls("Read and parse session JSON"), 1);
    QCOMPARE(phaseCalls("Read unread session file"), 0);
    QCOMPARE(phaseCalls("Load deferred session history"), 1);
    QVERIFY(display->session()->hasVariable(QStringLiteral("sharedvalue")));

    QTabBar* tabBar = paneWidgetForDisplay(display)->findChild<QTabBar*>();
    QVERIFY(tabBar);
    QTRY_COMPARE(tabBar->count(), 2);
    QTest::mouseClick(tabBar, Qt::LeftButton, Qt::NoModifier, tabBar->tabRect(1).center());
    QTRY_COMPARE(display->session()->name(), hidden);
    QCOMPARE(phaseCalls("Read unread session file"), 1);
    QCOMPARE(phaseCalls("Load deferred session history"), 2);
    QCOMPARE(display->session()->historySize(), 1);
    QVERIFY(display->toPlainText().contains(QStringLiteral("42")));
    // Global definitions reach the session once its file is read.
    QVERIFY(display->session()->hasVariable(QStringLiteral("sharedvalue")));
    QCOMPARE(display->session()->getVariable(QStringLiteral("sharedvalue")).value(), Quantity(99));
}

void TestSessionsUi::startup_keeps_unread_session_files_unchanged_data()
{
    QTest::addColumn<QByteArray>("rejectedFile");
    QTest::newRow("malformed-json") << QByteArrayLiteral("{ not a session");
    QTest::newRow("invalid-payload") << invalidSessionPayload(QStringLiteral("Broken-Tab"));
}

void TestSessionsUi::startup_keeps_unread_session_files_unchanged()
{
    QFETCH(QByteArray, rejectedFile);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    Settings* settings = guard.settings;
    settings->openPrivateTabOnStartup = false;
    settings->windowState.clear();
    settings->windowGeometry.clear();
    const QString shown = QStringLiteral("Shown-Tab");
    const QString hidden = QStringLiteral("Hidden-Tab");
    const QString broken = QStringLiteral("Broken-Tab");
    const QHash<QString, QByteArray> savedFiles {
        // Saving writes compact JSON, so indented files show whether a file was rewritten.
        { shown, QJsonDocument(sessionJson(shown)).toJson(QJsonDocument::Indented) },
        { hidden, QJsonDocument(sessionJson(hidden)).toJson(QJsonDocument::Indented) },
        { broken, rejectedFile }
    };
    for (auto it = savedFiles.cbegin(); it != savedFiles.cend(); ++it) {
        QVERIFY(QDir().mkpath(QFileInfo(storage.path(it.key())).path()));
        writeFile(storage.path(it.key()), it.value());
    }
    const auto fileContents = [&storage](const QString& name) {
        return sessionFileContents(storage.path(name));
    };
    settings->sessionLayoutJson = QString::fromUtf8(QJsonDocument(QJsonObject {
        { QStringLiteral("scheme"), 1 },
        { QStringLiteral("kind"), QStringLiteral("session-layout") },
        { QStringLiteral("windows"), QJsonArray { QJsonObject {
            { QStringLiteral("id"), QStringLiteral("saved") },
            { QStringLiteral("root"), QJsonObject {
                { QStringLiteral("type"), QStringLiteral("tabs") },
                { QStringLiteral("active"), shown },
                { QStringLiteral("tabs"), QJsonArray {
                    QJsonObject { { QStringLiteral("name"), shown } },
                    QJsonObject { { QStringLiteral("name"), hidden } },
                    QJsonObject { { QStringLiteral("name"), broken } }
                } }
            } }
        } } }
    }).toJson(QJsonDocument::Compact));

    MainWindow window;
    window.showWhenReady();
    QTRY_VERIFY(window.isVisible());
    QTRY_VERIFY(!MainWindow::sessionRestoreInProgress());
    auto* display = window.findChild<ResultDisplay*>();
    QVERIFY(display);
    QTabBar* tabBar = paneWidgetForDisplay(display)->findChild<QTabBar*>();
    QVERIFY(tabBar);
    QTRY_COMPARE(tabBar->count(), 3);

    // A file that cannot be read leaves its tab empty and is never overwritten.
    QTest::mouseClick(tabBar, Qt::LeftButton, Qt::NoModifier, tabBar->tabRect(2).center());
    QTRY_COMPARE(display->session()->name(), broken);
    QVERIFY(display->session()->historyIsEmpty());
    QVERIFY(display->session()->isPrivate());
    Editor* editor = editorForDisplay(display);
    editor->setText(QStringLiteral("2+3"));
    QTest::keyClick(editor, Qt::Key_Return);
    QTRY_COMPARE(display->session()->historySize(), 1);
    QTest::mouseClick(tabBar, Qt::LeftButton, Qt::NoModifier, tabBar->tabRect(0).center());
    QTRY_COMPARE(display->session()->name(), shown);

    window.persistSessionAndSettingsForShutdown();
    // The shown session is saved again. The unread one keeps its file as it was.
    QCOMPARE(fileContents(hidden), savedFiles.value(hidden));
    QCOMPARE(fileContents(broken), savedFiles.value(broken));
    QVERIFY(fileContents(shown) != savedFiles.value(shown));
    const QJsonObject savedShown = QJsonDocument::fromJson(fileContents(shown)).object();
    QCOMPARE(savedShown.value(QLatin1String(SessionJsonKeys::History)).toArray().size(), 1);
}

void TestSessionsUi::startup_keeps_rejected_legacy_file()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    guard.settings->sessionLayoutJson.clear();
    guard.settings->openPrivateTabOnStartup = false;
    const QString legacyPath = QDir(Settings::getDataPath()).filePath(QStringLiteral("history.json"));
    const QByteArray rejectedFile = invalidSessionPayload(QStringLiteral("main"));
    writeFile(legacyPath, rejectedFile);

    MainWindow window;
    window.showWhenReady();
    QTRY_VERIFY(window.isVisible());
    QVERIFY(!MainWindow::sessionRestoreInProgress());
    const auto* display = window.findChild<ResultDisplay*>();
    QVERIFY(display && display->session()->historyIsEmpty());
    window.persistSessionAndSettingsForShutdown();
    QCOMPARE(sessionFileContents(legacyPath), rejectedFile);
}

void TestSessionsUi::startup_hide_cancels_pending_show()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    guard.settings->sessionLayoutJson.clear();
    MainWindow window;
    window.showWhenReady();
    window.hide();
    QTRY_VERIFY(!MainWindow::sessionRestoreInProgress());
    QVERIFY(!window.isVisible());
    window.show();
    QVERIFY(window.isVisible());
}

void TestSessionsUi::startup_reuses_initial_pane()
{
    QFETCH(int, layoutKind);
    QFETCH(bool, classic);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    Settings* settings = guard.settings;
    settings->editorDisplayStyle = classic ? Settings::EditorDisplayClassic : Settings::EditorDisplayModern;
    settings->openPrivateTabOnStartup = false;
    settings->windowState.clear();
    settings->windowGeometry.clear();
    const QString activeName = QStringLiteral("Saved-Active");
    const QString firstName = QStringLiteral("Saved-First");
    const QString otherName = QStringLiteral("Saved-Other");
    QVERIFY(QDir().mkpath(QFileInfo(storage.path(activeName)).path()));
    for (const QString& name : {activeName, firstName, otherName})
        writeFile(storage.path(name), QJsonDocument(sessionJson(name)).toJson());

    const auto savedPane = [](const QString& name) {
        return QJsonObject {
            { QStringLiteral("type"), QStringLiteral("pane") },
            { QStringLiteral("active"), name },
            { QStringLiteral("tabs"), QJsonArray { QJsonObject {
                { QStringLiteral("name"), name },
                { QStringLiteral("editor"), QJsonObject {
                    { QStringLiteral("text"), QStringLiteral("12+34") },
                    { QStringLiteral("cursor"), 3 }
                } }
            } } }
        };
    };
    QJsonObject root = savedPane(activeName);
    root.insert(QStringLiteral("type"), QStringLiteral("tabs"));
    if (layoutKind == 1) {
        QJsonArray tabs = root.value(QStringLiteral("tabs")).toArray();
        tabs.append(QJsonObject { { QStringLiteral("name"), otherName } });
        root.insert(QStringLiteral("tabs"), tabs);
    } else if (layoutKind >= 2) {
        QJsonObject firstPane = savedPane(layoutKind == 4
            ? QStringLiteral("Missing") : firstName);
        QJsonObject activePane = savedPane(activeName);
        if (layoutKind == 3) {
            firstPane = QJsonObject {
                { QStringLiteral("type"), QStringLiteral("split") },
                { QStringLiteral("orientation"), QStringLiteral("vertical") },
                { QStringLiteral("children"), QJsonArray { firstPane, savedPane(otherName) } },
                { QStringLiteral("sizes"), QJsonArray { 200, 100 } }
            };
        }
        root = QJsonObject {
            { QStringLiteral("type"), QStringLiteral("split") },
            { QStringLiteral("active"), activeName },
            { QStringLiteral("orientation"), QStringLiteral("horizontal") },
            { QStringLiteral("children"), QJsonArray { firstPane, activePane } },
            { QStringLiteral("sizes"), QJsonArray { 320, 480 } }
        };
    }
    settings->sessionLayoutJson = QString::fromUtf8(QJsonDocument(QJsonObject {
        { QStringLiteral("scheme"), 1 },
        { QStringLiteral("kind"), QStringLiteral("session-layout") },
        { QStringLiteral("windows"), QJsonArray { QJsonObject {
            { QStringLiteral("id"), QStringLiteral("saved") },
            { QStringLiteral("root"), root }
        } } }
    }).toJson(QJsonDocument::Compact));

    MainWindow window;
    QPointer<ResultDisplay> initialDisplay = window.findChild<ResultDisplay*>();
    QPointer<Editor> initialEditor = editorForDisplay(initialDisplay);
    QPointer<QWidget> initialPane = paneWidgetForDisplay(initialDisplay);
    QPointer<QTabBar> initialTabBar = tabBarForDisplay(initialDisplay);
    QVERIFY(initialDisplay && initialEditor && initialPane && initialTabBar);
    window.resize(960, 640);
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    const int expectedPanes = layoutKind == 2 ? 2 : layoutKind == 3 ? 3 : 1;
    QTRY_COMPARE(window.findChildren<Editor*>().size(), expectedPanes);
    const QString reusedSession = layoutKind == 2 || layoutKind == 3 ? firstName : activeName;
    QTRY_VERIFY(initialDisplay && initialDisplay->session()->name() == reusedSession);
    QVERIFY(initialEditor && initialPane && initialTabBar);
    QCOMPARE(editorForDisplay(initialDisplay), initialEditor.data());
    QCOMPARE(paneWidgetForDisplay(initialDisplay), initialPane.data());
    QCOMPARE(tabBarForDisplay(initialDisplay), initialTabBar.data());
    QVERIFY(initialEditor->isVisible());
    QCOMPARE(initialEditor->text(), QStringLiteral("12+34"));
    QCOMPARE(initialEditor->textCursor().position(), 3);
    QCOMPARE(initialTabBar->count(), layoutKind == 1 ? 2 : 1);

    const QList<ResultDisplay*> displays = window.findChildren<ResultDisplay*>();
    for (ResultDisplay* display : displays) {
        Editor* editor = editorForDisplay(display);
        QVERIFY(editor != nullptr);
        QCOMPARE(display->session()->historySize(), 1);
        QVERIFY(display->toPlainText().contains(QStringLiteral("42")));
        QTest::mouseClick(editor->viewport(), Qt::LeftButton);
        QTRY_VERIFY(editor->hasFocus());
        editor->setText(QStringLiteral("10+1"));
        QTest::keyClick(editor, Qt::Key_Return);
        QCOMPARE(display->session()->historySize(), 2);
        QVERIFY(display->toPlainText().contains(QStringLiteral("11")));
    }
    if (layoutKind == 1) {
        initialTabBar->setCurrentIndex(1);
        QCOMPARE(initialDisplay->session()->name(), otherName);
        initialTabBar->setCurrentIndex(0);
        QCOMPARE(initialDisplay->session()->name(), activeName);
        QCOMPARE(initialDisplay->session()->historySize(), 2);
    }
}

void TestSessionsUi::always_on_top_toggles_preserve_window_geometry()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    const bool oldAlwaysOnTop = settings->windowAlwaysOnTop;
    const bool oldFullScreen = settings->windowOnfullScreen;
    const auto restoreWindowSettings = qScopeGuard([settings, oldAlwaysOnTop, oldFullScreen]() {
        settings->windowAlwaysOnTop = oldAlwaysOnTop;
        settings->windowOnfullScreen = oldFullScreen;
    });
    settings->windowAlwaysOnTop = false;
    settings->windowOnfullScreen = false;
    settings->sessionLayoutJson.clear();
    settings->windowState.clear();
    settings->windowGeometry.clear();

    MainWindow window(false);
    window.resize(640, 480);
    window.move(100, 100);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QCoreApplication::processEvents();

    QAction* alwaysOnTop = nullptr;
    for (QAction* action : window.findChildren<QAction*>()) {
        if (action->text() == QStringLiteral("Always on &Top")) {
            alwaysOnTop = action;
            break;
        }
    }
    QVERIFY(alwaysOnTop != nullptr);
    QVERIFY(!alwaysOnTop->isChecked());
    if (UiTestFixture::isWayland()) {
        // The application omits this action from menus on Wayland and leaves
        // it disconnected. It must not change the preference or window flags.
        QVERIFY(alwaysOnTop->associatedObjects().isEmpty());
        alwaysOnTop->trigger();
        QVERIFY(!settings->windowAlwaysOnTop);
        QVERIFY(!window.windowFlags().testFlag(Qt::WindowStaysOnTopHint));
        return;
    }
    QVERIFY(alwaysOnTop->isEnabled());
    const QRect originalFrame = window.frameGeometry();
    const QRect originalGeometry = window.geometry();
    const Qt::WindowFlags originalFlags = window.windowFlags();

    for (int toggle = 0; toggle < 10; ++toggle) {
        const bool enabled = toggle % 2 == 0;
        alwaysOnTop->trigger();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QCoreApplication::processEvents();

        QCOMPARE(alwaysOnTop->isChecked(), enabled);
        QCOMPARE(settings->windowAlwaysOnTop, enabled);
        QCOMPARE(window.windowFlags().testFlag(Qt::WindowStaysOnTopHint), enabled);
        QCOMPARE(window.windowFlags() & ~Qt::WindowStaysOnTopHint, originalFlags);
        QCOMPARE(window.frameGeometry(), originalFrame);
        QCOMPARE(window.geometry(), originalGeometry);
    }
}

void TestSessionsUi::saved_window_ui_state_overrides_defaults_before_show()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;

    settings->sessionLayoutJson.clear();
    settings->windowState.clear();
    settings->windowGeometry.clear();
    settings->constantsDockVisible = false;
    settings->functionsDockVisible = false;
    settings->historyDockVisible = false;
    settings->keypadMode = Settings::KeypadModeDisabled;
    settings->keypadVisible = false;
    settings->formulaBookDockVisible = false;
    settings->variablesDockVisible = false;
    settings->userFunctionsDockVisible = false;
    settings->userUnitsDockVisible = false;
    settings->bitfieldVisible = false;
    settings->statusBarVisible = false;

    QByteArray docklessWindowState;
    {
        MainWindow sourceWindow(false);
        docklessWindowState = sourceWindow.saveState(1);
    }
    QVERIFY(!docklessWindowState.isEmpty());

    QMainWindow compactGeometrySource;
    compactGeometrySource.resize(560, 380);
    const QSize compactSize = compactGeometrySource.size();
    const QByteArray compactGeometry = compactGeometrySource.saveGeometry();
    QVERIFY(!compactGeometry.isEmpty());

    QJsonObject tab {
        { QStringLiteral("name"), QStringLiteral("Missing session") },
        { QStringLiteral("file"), QStringLiteral("missing-window-ui-state.json") }
    };
    QJsonObject root {
        { QStringLiteral("type"), QStringLiteral("tabs") },
        { QStringLiteral("active"), QStringLiteral("Missing session") },
        { QStringLiteral("tabs"), QJsonArray({ tab }) }
    };
    QJsonObject savedWindow {
        { QStringLiteral("id"), QStringLiteral("window-0") },
        { QStringLiteral("active"), true },
        { QStringLiteral("root"), root },
        { QStringLiteral("statusBarVisible"), false },
        { QStringLiteral("keypadVisible"), false },
        { QStringLiteral("bitfieldVisible"), false },
        { QStringLiteral("windowState"),
          QString::fromLatin1(docklessWindowState.toBase64()) },
        { QStringLiteral("geometry"),
          QString::fromLatin1(compactGeometry.toBase64()) }
    };
    QJsonObject layout {
        { QStringLiteral("scheme"), 1 },
        { QStringLiteral("kind"), QStringLiteral("session-layout") },
        { QStringLiteral("activeWindow"), QStringLiteral("window-0") },
        { QStringLiteral("windows"), QJsonArray({ savedWindow }) }
    };
    settings->sessionLayoutJson = QString::fromUtf8(
        QJsonDocument(layout).toJson(QJsonDocument::Compact));

    // Deliberately conflicting defaults must never become the visible state of
    // a window that has its own saved UI record.
    settings->constantsDockVisible = true;
    settings->keypadMode = Settings::KeypadModeBasicWide;
    settings->keypadVisible = true;
    settings->statusBarVisible = true;

    MainWindow restoredWindow;

    QStatusBar* statusBar =
        restoredWindow.findChild<QStatusBar*>(QString(), Qt::FindDirectChildrenOnly);
    QDockWidget* constantsDock =
        restoredWindow.findChild<QDockWidget*>(QStringLiteral("ConstantsDock"));
    QVERIFY(statusBar == nullptr || statusBar->isHidden());
    QVERIFY(restoredWindow.findChild<Keypad*>() == nullptr);
    QVERIFY(constantsDock == nullptr);
    QCOMPARE(restoredWindow.size(), compactSize);
}

void TestSessionsUi::visible_window_applies_restored_dock_and_keypad_layout()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;

    settings->sessionLayoutJson.clear();
    settings->windowState.clear();
    settings->constantsDockVisible = false;
    settings->functionsDockVisible = false;
    settings->historyDockVisible = false;
    settings->keypadMode = Settings::KeypadModeBasicWide;
    settings->keypadVisible = true;
    settings->keypadZoomPercent = 100;
    settings->formulaBookDockVisible = false;
    settings->variablesDockVisible = false;
    settings->userFunctionsDockVisible = false;
    settings->userUnitsDockVisible = false;
    settings->bitfieldVisible = false;

    QByteArray docklessWindowState;
    {
        MainWindow sourceWindow(false);
        sourceWindow.show();
        QVERIFY(QTest::qWaitForWindowExposed(&sourceWindow));
        docklessWindowState = sourceWindow.saveState(1);
    }
    QVERIFY(!docklessWindowState.isEmpty());

    // Global settings describe the primary window. A secondary window can
    // restore after it is shown, and must replace that inherited dock state.
    settings->constantsDockVisible = true;

    MainWindow restoredWindow(false);
    restoredWindow.show();
    QVERIFY(QTest::qWaitForWindowExposed(&restoredWindow));
    QVERIFY(QTest::qWaitForWindowActive(&restoredWindow));

    QDockWidget* constantsDock =
        restoredWindow.findChild<QDockWidget*>(QStringLiteral("ConstantsDock"));
    QVERIFY(constantsDock != nullptr);
    QVERIFY(constantsDock->isVisible());
    QVERIFY(QMetaObject::invokeMethod(&restoredWindow,
                                      "restoreWindowLayoutState",
                                      Qt::DirectConnection,
                                      Q_ARG(QByteArray, docklessWindowState)));
    QVERIFY(!constantsDock->isVisible());

    QAction* restoredBasicAction =
        keypadModeAction(&restoredWindow, Settings::KeypadModeBasicWide);
    QVERIFY(restoredBasicAction != nullptr);
    QTRY_VERIFY(restoredBasicAction->isChecked());
    QVERIFY(restoredWindow.findChild<Keypad*>() != nullptr);
    QVERIFY(QMetaObject::invokeMethod(&restoredWindow,
                                      "restoreWindowKeypadZoom",
                                      Qt::DirectConnection,
                                      Q_ARG(int, 150)));
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    const QPointer<Keypad> restoredKeypad = restoredWindow.findChild<Keypad*>();
    QVERIFY(restoredKeypad);
    const QPushButton* basicSin = keypadButtonWithText(restoredKeypad, QStringLiteral("sin"));
    QVERIFY(basicSin != nullptr);
    QVERIFY(basicSin->isHidden());

    MainWindow secondaryWindow(false);
    secondaryWindow.show();
    QVERIFY(QTest::qWaitForWindowExposed(&secondaryWindow));
    QVERIFY(QMetaObject::invokeMethod(
        &secondaryWindow,
        "restoreWindowKeypadLayout",
        Qt::DirectConnection,
        Q_ARG(bool, true),
        Q_ARG(int, static_cast<int>(Settings::KeypadModeScientificNarrow))));
    QVERIFY(QMetaObject::invokeMethod(&secondaryWindow,
                                      "restoreWindowKeypadZoom",
                                      Qt::DirectConnection,
                                      Q_ARG(int, 200)));
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();

    QAction* secondaryScientificNarrowAction =
        keypadModeAction(&secondaryWindow, Settings::KeypadModeScientificNarrow);
    QVERIFY(secondaryScientificNarrowAction != nullptr);
    QTRY_VERIFY(secondaryScientificNarrowAction->isChecked());
    Keypad* secondaryKeypad = secondaryWindow.findChild<Keypad*>();
    QVERIFY(secondaryKeypad != nullptr);
    const QPushButton* scientificSin = keypadButtonWithText(secondaryKeypad, QStringLiteral("sin"));
    QVERIFY(scientificSin != nullptr);
    QVERIFY(scientificSin->isVisible());
    // The View menu follows the active window. Check the inactive keypad itself.
    QVERIFY(restoredKeypad);
    QCOMPARE(restoredWindow.findChild<Keypad*>(), restoredKeypad.data());

    restoredWindow.persistSessionAndSettingsForShutdown();
    const QJsonDocument savedLayout =
        QJsonDocument::fromJson(settings->sessionLayoutJson.toUtf8());
    QVERIFY(savedLayout.isObject());
    const QJsonArray savedWindows =
        savedLayout.object().value(QStringLiteral("windows")).toArray();
    QCOMPARE(savedWindows.size(), 2);
    bool savedBasicKeypad = false;
    bool savedScientificNarrowKeypad = false;
    for (const QJsonValue& value : savedWindows) {
        const QJsonObject window = value.toObject();
        QVERIFY(window.value(QStringLiteral("keypadVisible")).toBool(false));
        const int mode = window.value(QStringLiteral("keypadMode")).toInt(-1);
        const int zoomPercent =
            window.value(QStringLiteral("keypadZoomPercent")).toInt(-1);
        savedBasicKeypad = savedBasicKeypad
            || (mode == static_cast<int>(Settings::KeypadModeBasicWide)
                && zoomPercent == 150);
        savedScientificNarrowKeypad = savedScientificNarrowKeypad
            || (mode == static_cast<int>(Settings::KeypadModeScientificNarrow)
                && zoomPercent == 200);
    }
    QVERIFY(savedBasicKeypad);
    QVERIFY(savedScientificNarrowKeypad);

    QVERIFY(QMetaObject::invokeMethod(
        &secondaryWindow,
        "restoreWindowKeypadLayout",
        Qt::DirectConnection,
        Q_ARG(bool, false),
        Q_ARG(int, static_cast<int>(Settings::KeypadModeScientificNarrow))));
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();
    QVERIFY(secondaryWindow.findChild<Keypad*>() == nullptr);
    QAction* secondaryDisabledAction =
        keypadModeAction(&secondaryWindow, Settings::KeypadModeDisabled);
    QVERIFY(secondaryDisabledAction != nullptr);
    QTRY_VERIFY(secondaryDisabledAction->isChecked());
    QVERIFY(restoredKeypad);
    QCOMPARE(restoredWindow.findChild<Keypad*>(), restoredKeypad.data());

    QMainWindow compactGeometrySource;
    compactGeometrySource.resize(560, 380);
    compactGeometrySource.show();
    QVERIFY(QTest::qWaitForWindowExposed(&compactGeometrySource));
    const QSize compactSize = compactGeometrySource.size();
    const QByteArray compactGeometry = compactGeometrySource.saveGeometry();
    QVERIFY(!compactGeometry.isEmpty());

    settings->constantsDockVisible = true;
    settings->keypadMode = Settings::KeypadModeBasicWide;
    settings->windowState.clear();
    MainWindow compactWindow(false);
    compactWindow.resize(1000, 700);
    QDockWidget* compactConstantsDock =
        compactWindow.findChild<QDockWidget*>(QStringLiteral("ConstantsDock"));
    QVERIFY(compactConstantsDock != nullptr);
    QVERIFY(!compactConstantsDock->isHidden());
    QVERIFY(compactWindow.findChild<Keypad*>() != nullptr);

    QVERIFY(QMetaObject::invokeMethod(&compactWindow,
                                      "restoreWindowLayoutState",
                                      Qt::DirectConnection,
                                      Q_ARG(QByteArray, docklessWindowState)));
    QVERIFY(QMetaObject::invokeMethod(
        &compactWindow,
        "restoreWindowKeypadLayout",
        Qt::DirectConnection,
        Q_ARG(bool, false),
        Q_ARG(int, static_cast<int>(Settings::KeypadModeBasicWide))));
    QVERIFY(QMetaObject::invokeMethod(&compactWindow,
                                      "showRestoredWindow",
                                      Qt::DirectConnection,
                                      Q_ARG(QByteArray, compactGeometry)));

    QVERIFY(!compactWindow.isVisible());
    QTRY_VERIFY(compactWindow.isVisible());
    QVERIFY(QTest::qWaitForWindowExposed(&compactWindow));
    QTRY_VERIFY(!compactConstantsDock->isVisible());
    QTRY_VERIFY(compactWindow.findChild<Keypad*>() == nullptr);
    QTRY_COMPARE(compactWindow.size(), compactSize);
}

void TestSessionsUi::persisting_layout_captures_visible_scroll_positions_for_all_panes()
{
    Settings* appSettings = Settings::instance();
    struct SettingsGuard {
        Settings* settings;
        QByteArray oldSkipUpdateCheck;
        bool hadSkipUpdateCheck;
        QString oldSessionLayoutJson;
        bool oldConstantsDockVisible;
        bool oldFunctionsDockVisible;
        bool oldHistoryDockVisible;
        bool oldKeypadVisible;
        bool oldFormulaBookDockVisible;
        bool oldVariablesDockVisible;
        bool oldUserFunctionsDockVisible;
        bool oldUserUnitsDockVisible;
        bool oldBitfieldVisible;
        bool oldWindowPositionSave;

        ~SettingsGuard()
        {
            settings->sessionLayoutJson = oldSessionLayoutJson;
            settings->constantsDockVisible = oldConstantsDockVisible;
            settings->functionsDockVisible = oldFunctionsDockVisible;
            settings->historyDockVisible = oldHistoryDockVisible;
            settings->keypadVisible = oldKeypadVisible;
            settings->formulaBookDockVisible = oldFormulaBookDockVisible;
            settings->variablesDockVisible = oldVariablesDockVisible;
            settings->userFunctionsDockVisible = oldUserFunctionsDockVisible;
            settings->userUnitsDockVisible = oldUserUnitsDockVisible;
            settings->bitfieldVisible = oldBitfieldVisible;
            settings->windowPositionSave = oldWindowPositionSave;
            if (hadSkipUpdateCheck)
                qputenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK", oldSkipUpdateCheck);
            else
                qunsetenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK");
        }
    } guard {
        appSettings,
        qgetenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK"),
        qEnvironmentVariableIsSet("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK"),
        appSettings->sessionLayoutJson,
        appSettings->constantsDockVisible,
        appSettings->functionsDockVisible,
        appSettings->historyDockVisible,
        appSettings->keypadVisible,
        appSettings->formulaBookDockVisible,
        appSettings->variablesDockVisible,
        appSettings->userFunctionsDockVisible,
        appSettings->userUnitsDockVisible,
        appSettings->bitfieldVisible,
        appSettings->windowPositionSave
    };

    qputenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK", "1");

    appSettings->sessionLayoutJson.clear();
    appSettings->constantsDockVisible = false;
    appSettings->functionsDockVisible = false;
    appSettings->historyDockVisible = false;
    appSettings->keypadVisible = false;
    appSettings->formulaBookDockVisible = false;
    appSettings->variablesDockVisible = false;
    appSettings->userFunctionsDockVisible = false;
    appSettings->userUnitsDockVisible = false;
    appSettings->bitfieldVisible = false;
    appSettings->windowPositionSave = false;

    MainWindow window;
    window.resize(900, 500);
    window.show();
    QCoreApplication::processEvents();

    ResultDisplay* firstDisplay = window.findChild<ResultDisplay*>();
    Editor* firstEditor = window.findChild<Editor*>();
    QVERIFY(firstDisplay != nullptr);
    QVERIFY(firstEditor != nullptr);

    for (int i = 0; i < 80; ++i) {
        firstEditor->setText(QString::number(i));
        QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression", Qt::DirectConnection));
    }
    QCoreApplication::processEvents();

    QScrollBar* firstScrollBar = firstDisplay->verticalScrollBar();
    QVERIFY(firstScrollBar->maximum() > 30);
    firstScrollBar->setValue(10);
    QCOMPARE(firstScrollBar->value(), 10);

    QVERIFY(QMetaObject::invokeMethod(&window, "splitActivePaneRight", Qt::DirectConnection));
    QCoreApplication::processEvents();

    const QList<ResultDisplay*> displays = window.findChildren<ResultDisplay*>();
    QCOMPARE(displays.size(), 2);
    ResultDisplay* secondDisplay = displays.first() == firstDisplay ? displays.last() : displays.first();
    QWidget* secondPage = secondDisplay->parentWidget();
    Editor* secondEditor = secondPage ? secondPage->findChild<Editor*>(QString(), Qt::FindDirectChildrenOnly) : nullptr;
    QVERIFY(secondEditor != nullptr);

    for (int i = 0; i < 80; ++i) {
        secondEditor->setText(QString::number(i + 100));
        QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression", Qt::DirectConnection));
    }
    QCoreApplication::processEvents();

    QScrollBar* secondScrollBar = secondDisplay->verticalScrollBar();
    QVERIFY(secondScrollBar->maximum() > 30);
    secondScrollBar->setValue(15);
    QCOMPARE(secondScrollBar->value(), 15);

    firstEditor->setText(QStringLiteral("first pane draft"));
    firstEditor->setCursorPosition(5);
    secondEditor->setText(QStringLiteral("second pane draft"));
    secondEditor->setCursorPosition(6);

    firstScrollBar->setValue(22);
    QCOMPARE(firstScrollBar->value(), 22);

    window.persistSessionAndSettingsForShutdown();

    const QJsonDocument layoutDoc = QJsonDocument::fromJson(appSettings->sessionLayoutJson.toUtf8());
    QVERIFY(layoutDoc.isObject());
    const QJsonArray windows = layoutDoc.object().value(QStringLiteral("windows")).toArray();
    QCOMPARE(windows.size(), 1);
    const QJsonObject root = windows.first().toObject().value(QStringLiteral("root")).toObject();
    QList<int> scrollValues;
    appendPaneScrollValues(root, &scrollValues);

    QVERIFY(scrollValues.contains(22));
    QVERIFY(scrollValues.contains(15));

    QStringList editorTexts;
    appendPaneEditorTexts(root, &editorTexts);
    QVERIFY(editorTexts.contains(QStringLiteral("first pane draft")));
    QVERIFY(editorTexts.contains(QStringLiteral("second pane draft")));
}

void TestSessionsUi::switching_session_tabs_preserves_each_editor_text()
{
    Settings* appSettings = Settings::instance();
    struct SettingsGuard {
        Settings* settings;
        QByteArray oldSkipUpdateCheck;
        bool hadSkipUpdateCheck;
        QString oldSessionLayoutJson;
        bool oldConstantsDockVisible;
        bool oldFunctionsDockVisible;
        bool oldHistoryDockVisible;
        bool oldKeypadVisible;
        bool oldFormulaBookDockVisible;
        bool oldVariablesDockVisible;
        bool oldUserFunctionsDockVisible;
        bool oldUserUnitsDockVisible;
        bool oldBitfieldVisible;
        bool oldWindowPositionSave;

        ~SettingsGuard()
        {
            if (hadSkipUpdateCheck)
                qputenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK", oldSkipUpdateCheck);
            else
                qunsetenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK");
            settings->sessionLayoutJson = oldSessionLayoutJson;
            settings->constantsDockVisible = oldConstantsDockVisible;
            settings->functionsDockVisible = oldFunctionsDockVisible;
            settings->historyDockVisible = oldHistoryDockVisible;
            settings->keypadVisible = oldKeypadVisible;
            settings->formulaBookDockVisible = oldFormulaBookDockVisible;
            settings->variablesDockVisible = oldVariablesDockVisible;
            settings->userFunctionsDockVisible = oldUserFunctionsDockVisible;
            settings->userUnitsDockVisible = oldUserUnitsDockVisible;
            settings->bitfieldVisible = oldBitfieldVisible;
            settings->windowPositionSave = oldWindowPositionSave;
        }
    } guard {
        appSettings,
        qgetenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK"),
        qEnvironmentVariableIsSet("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK"),
        appSettings->sessionLayoutJson,
        appSettings->constantsDockVisible,
        appSettings->functionsDockVisible,
        appSettings->historyDockVisible,
        appSettings->keypadVisible,
        appSettings->formulaBookDockVisible,
        appSettings->variablesDockVisible,
        appSettings->userFunctionsDockVisible,
        appSettings->userUnitsDockVisible,
        appSettings->bitfieldVisible,
        appSettings->windowPositionSave
    };

    qputenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK", "1");
    appSettings->sessionLayoutJson.clear();
    appSettings->constantsDockVisible = false;
    appSettings->functionsDockVisible = false;
    appSettings->historyDockVisible = false;
    appSettings->keypadVisible = false;
    appSettings->formulaBookDockVisible = false;
    appSettings->variablesDockVisible = false;
    appSettings->userFunctionsDockVisible = false;
    appSettings->userUnitsDockVisible = false;
    appSettings->bitfieldVisible = false;
    appSettings->windowPositionSave = false;

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(display != nullptr);
    QWidget* pane = paneWidgetForDisplay(display);
    QTabBar* tabBar = pane ? pane->findChild<QTabBar*>() : nullptr;
    QVERIFY(tabBar != nullptr);

    Editor* editor = window.findChild<Editor*>();
    QVERIFY(editor != nullptr);
    editor->setText(QStringLiteral("first tab draft"));
    editor->setCursorPosition(5);
    QCoreApplication::processEvents();

    QVERIFY(QMetaObject::invokeMethod(&window, "showNewSessionDialog", Qt::DirectConnection));
    QCoreApplication::processEvents();
    QTRY_COMPARE(tabBar->count(), 2);
    QCOMPARE(tabBar->currentIndex(), 1);

    editor->setText(QStringLiteral("second tab draft"));
    editor->setCursorPosition(6);
    QCoreApplication::processEvents();

    QTest::mouseClick(tabBar, Qt::LeftButton, Qt::NoModifier, tabBar->tabRect(0).center());
    QCoreApplication::processEvents();
    QCOMPARE(editor->text(), QStringLiteral("first tab draft"));

    QTest::mouseClick(tabBar, Qt::LeftButton, Qt::NoModifier, tabBar->tabRect(1).center());
    QCoreApplication::processEvents();
    QCOMPARE(editor->text(), QStringLiteral("second tab draft"));
}

void TestSessionsUi::session_tabs_show_full_name_tooltip_on_hover()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;

    settings->sessionLayoutJson.clear();
    settings->windowState.clear();
    settings->windowGeometry.clear();
    settings->constantsDockVisible = false;
    settings->functionsDockVisible = false;
    settings->historyDockVisible = false;
    settings->keypadMode = Settings::KeypadModeDisabled;
    settings->keypadVisible = false;
    settings->formulaBookDockVisible = false;
    settings->variablesDockVisible = false;
    settings->userFunctionsDockVisible = false;
    settings->userUnitsDockVisible = false;
    settings->bitfieldVisible = false;

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QTabBar* tabBar = tabBarForDisplay(display);
    QVERIFY(tabBar != nullptr);

    QVERIFY(QMetaObject::invokeMethod(&window, "showNewSessionDialog", Qt::DirectConnection));
    QTRY_COMPARE(tabBar->count(), 2);
    QVERIFY(tabBar->isVisible());

    const QString fullName =
        QStringLiteral("A session name that is deliberately much too long to fit "
                       "inside the available tab label area at hover time");
    tabBar->setTabText(0, fullName);
    const QPoint hoverPos = tabBar->tabRect(0).center();
    QMouseEvent moveEvent(QEvent::MouseMove,
                          QPointF(hoverPos),
                          QPointF(tabBar->mapToGlobal(hoverPos)),
                          Qt::NoButton,
                          Qt::NoButton,
                          Qt::NoModifier);
    QCoreApplication::sendEvent(tabBar, &moveEvent);

    QFrame* toolTipPopup =
        tabBar->findChild<QFrame*>(QStringLiteral("sessionTabToolTipPopup"));
    QTRY_VERIFY(toolTipPopup != nullptr && toolTipPopup->isVisible());
    QLabel* toolTipLabel =
        toolTipPopup->findChild<QLabel*>(QStringLiteral("sessionTabToolTipPopupLabel"));
    QVERIFY(toolTipLabel != nullptr);
    QCOMPARE(toolTipLabel->text(), fullName);

    QVERIFY(toolTipPopup->palette().color(QPalette::Window).isValid());
    QVERIFY(toolTipPopup->palette().color(QPalette::WindowText).isValid());
    QVERIFY(toolTipPopup->styleSheet().contains(
        QStringLiteral("border-radius: %1px")
            .arg(UiConfig::CompletionPopupCornerRadius)));

    tabBar->setTabText(0, QStringLiteral("Short"));
    QCoreApplication::sendEvent(tabBar, &moveEvent);
    QTRY_VERIFY(!toolTipPopup->isVisible());
}

void TestSessionsUi::tab_context_reopen_recovers_only_regular_tabs_data()
{
    QTest::addColumn<bool>("privateTab");
    QTest::newRow("regular") << false;
    QTest::newRow("private") << true;
}

void TestSessionsUi::tab_context_reopen_recovers_only_regular_tabs()
{
    QFETCH(bool, privateTab);
    MainWindowStateGuard guard;
    MainWindow window(false);
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    Editor* editor = editorForDisplay(display);
    QTabBar* tabs = tabBarForDisplay(display);
    QVERIFY(editor && tabs);
    QVERIFY(QMetaObject::invokeMethod(&window, "showNewSessionDialog"));
    QVERIFY(QMetaObject::invokeMethod(&window,
        privateTab ? "showNewPrivateSession" : "showNewSessionDialog"));
    QCOMPARE(tabs->count(), 3);
    editor->setText(QStringLiteral("321"));
    const QString closedName = display->session()->name();
    chooseTabContextAction(tabs, 2, {QStringLiteral("Close Tab")});
    QTRY_COMPARE(tabs->count(), 2);
    bool canReopen = false;
    chooseTabContextAction(tabs, 0, {QStringLiteral("Reopen Closed Tab")},
        [&canReopen](QAction* action) { canReopen = action->isEnabled(); });
    QCOMPARE(canReopen, !privateTab);
    QCOMPARE(tabs->count(), privateTab ? 2 : 3);
    if (!privateTab) {
        QCOMPARE(display->session()->name(), closedName);
        QCOMPARE(editor->text(), QStringLiteral("321"));
    }
    chooseTabContextAction(tabs, 0, {QStringLiteral("Reopen Closed Tab")},
        [](QAction* action) { QVERIFY(!action->isEnabled()); });
}

void TestSessionsUi::tab_context_privacy_targets_clicked_pane_data()
{
    QTest::addColumn<bool>("privateTab");
    QTest::newRow("make-private") << false;
    QTest::newRow("keep") << true;
}

void TestSessionsUi::tab_context_privacy_targets_clicked_pane()
{
    QFETCH(bool, privateTab);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    MainWindow window(false);
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(QMetaObject::invokeMethod(&window,
        privateTab ? "showNewPrivateSession" : "showNewSessionDialog"));
    const Session* target = display->session();
    QTabBar* tabs = tabBarForDisplay(display);
    QVERIFY(tabs);
    Editor* editor = editorForDisplay(display);
    editor->setText(QStringLiteral("123"));
    QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));
    QVERIFY(QMetaObject::invokeMethod(&window, "splitActivePaneRight"));
    const QList<ResultDisplay*> displays = window.findChildren<ResultDisplay*>();
    QCOMPARE(displays.size(), 2);
    ResultDisplay* other = displays.first() == display ? displays.last() : displays.first();
    const Session* otherSession = other->session();
    editorForDisplay(other)->setText(QStringLiteral("456"));
    QTRY_VERIFY(editorForDisplay(other)->hasFocus());
    QTimer confirmationTimer;
    confirmationTimer.setInterval(20);
    bool confirmed = false;
    connect(&confirmationTimer, &QTimer::timeout, &window, [&]() {
        auto* confirmation = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (confirmation) {
            confirmed = true;
            confirmationTimer.stop();
            confirmation->done(QMessageBox::Yes);
        }
    });
    chooseTabContextAction(tabs, 1,
        {privateTab ? QStringLiteral("Keep") : QStringLiteral("Make Private...")},
        [&](QAction*) {
            if (!privateTab)
                confirmationTimer.start();
        });
    QCOMPARE(confirmed, !privateTab);
    QCOMPARE(display->session(), target);
    QCOMPARE(target->isPrivate(), !privateTab);
    QCOMPARE(target->historySize(), 1);
    QCOMPARE(QFileInfo::exists(storage.path(target->name())), privateTab);
    QCOMPARE(other->session(), otherSession);
    QVERIFY(!otherSession->isPrivate());
    QCOMPARE(editorForDisplay(other)->text(), QStringLiteral("456"));
}

void TestSessionsUi::tab_context_split_targets_clicked_pane_data()
{
    QTest::addColumn<QString>("direction");
    for (const QString& direction : {QStringLiteral("Left"), QStringLiteral("Right"),
                                    QStringLiteral("Up"), QStringLiteral("Down")})
        QTest::newRow(qPrintable(direction)) << direction;
}

void TestSessionsUi::tab_context_split_targets_clicked_pane()
{
    QFETCH(QString, direction);
    MainWindowStateGuard guard;
    MainWindow window(false);
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    Editor* first = editorForDisplay(display);
    QVERIFY(first);
    QVERIFY(QMetaObject::invokeMethod(&window, "showNewSessionDialog"));
    first->setText(QStringLiteral("11"));
    QVERIFY(QMetaObject::invokeMethod(&window, "splitActivePaneRight"));
    const QList<Editor*> originalEditors = window.findChildren<Editor*>();
    QCOMPARE(originalEditors.size(), 2);
    Editor* other = originalEditors.first() == first ? originalEditors.last() : originalEditors.first();
    other->setText(QStringLiteral("22"));
    QTRY_VERIFY(other->hasFocus());
    chooseTabContextAction(tabBarForDisplay(display), 1, {QStringLiteral("Split"), direction});
    QTRY_COMPARE(window.findChildren<Editor*>().size(), 3);
    Editor* added = nullptr;
    for (Editor* editor : window.findChildren<Editor*>()) {
        if (!originalEditors.contains(editor))
            added = editor;
    }
    QVERIFY(added);
    // The offscreen plugin leaves no active window after dismissing a submenu.
    window.activateWindow();
    QTRY_VERIFY(added->hasFocus());
    const QPoint firstPosition = first->mapTo(&window, first->rect().center());
    const QPoint addedPosition = added->mapTo(&window, added->rect().center());
    if (direction == QLatin1String("Left"))
        QVERIFY(addedPosition.x() < firstPosition.x());
    else if (direction == QLatin1String("Right"))
        QVERIFY(addedPosition.x() > firstPosition.x());
    else if (direction == QLatin1String("Up"))
        QVERIFY(addedPosition.y() < firstPosition.y());
    else
        QVERIFY(addedPosition.y() > firstPosition.y());
    QCOMPARE(first->text(), QStringLiteral("11"));
    QCOMPARE(other->text(), QStringLiteral("22"));
}

void TestSessionsUi::tab_context_clear_preserves_other_sessions_data()
{
    QTest::addColumn<bool>("confirm");
    QTest::addColumn<bool>("draftOnly");
    QTest::newRow("cancel") << false << false;
    QTest::newRow("confirm") << true << false;
    QTest::newRow("unfinished-expression") << true << true;
}

void TestSessionsUi::tab_context_clear_preserves_other_sessions()
{
    QFETCH(bool, confirm);
    QFETCH(bool, draftOnly);
    MainWindowStateGuard guard;
    guard.settings->autoCalc = false;
    const QString oldDefinitions = guard.settings->startupUserDefinitions;
    const QString definitionsPath = QDir(Settings::getDataPath()).filePath(QStringLiteral("definitions.json"));
    QFile definitionsFile(definitionsPath);
    const bool hadDefinitionsFile = definitionsFile.exists();
    QByteArray oldFileContents;
    if (hadDefinitionsFile) {
        QVERIFY(definitionsFile.open(QIODevice::ReadOnly));
        oldFileContents = definitionsFile.readAll();
        definitionsFile.close();
    }
    const auto restoreDefinitions = qScopeGuard([&]() {
        guard.settings->startupUserDefinitions = oldDefinitions;
        if (hadDefinitionsFile)
            writeFile(definitionsPath, oldFileContents);
        else
            QFile::remove(definitionsPath);
    });
    guard.settings->startupUserDefinitions = draftOnly ? QString() : QStringLiteral("sharedvalue=99");
    UserDefinitions::saveFrom(guard.settings);
    MainWindow window(false);
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    Editor* editor = editorForDisplay(display);
    QVERIFY(editor);
    const Session* target = display->session();
    if (!draftOnly)
        QVERIFY(target->hasVariable(QStringLiteral("sharedvalue")));
    if (!draftOnly) {
        for (const QString& expression : {QStringLiteral("localvalue=12"),
                                         QStringLiteral("localfunc(x)=x+1"),
                                         QStringLiteral("[localunit]=[metre]")}) {
            editor->setText(expression);
            QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));
        }
        QVERIFY(target->hasVariable(QStringLiteral("localvalue")));
        QCOMPARE(target->UserFunctionsToList().size(), 1);
        QCOMPARE(target->userUnitsToList().size(), 1);
    }
    const int historySize = target->historySize();
    editor->setText(QStringLiteral("unfinished +"));
    QVERIFY(QMetaObject::invokeMethod(&window, "showNewSessionDialog"));
    QVERIFY(QMetaObject::invokeMethod(&window, "splitActivePaneRight"));
    const QList<ResultDisplay*> displays = window.findChildren<ResultDisplay*>();
    QCOMPARE(displays.size(), 2);
    ResultDisplay* other = displays.first() == display ? displays.last() : displays.first();
    editorForDisplay(other)->setText(QStringLiteral("456"));
    QTRY_VERIFY(editorForDisplay(other)->hasFocus());
    bool confirmationShown = false;
    chooseTabContextAction(tabBarForDisplay(display), 0, {QStringLiteral("Clear History")},
        [&window, confirm, &confirmationShown](QAction*) {
            auto* timer = new QTimer(&window);
            timer->setInterval(20);
            connect(timer, &QTimer::timeout, &window, [timer, confirm, &confirmationShown]() {
                auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                if (!dialog || !dialog->isVisible())
                    return;
                timer->stop();
                confirmationShown = true;
                dialog->done(confirm ? QMessageBox::Yes : QMessageBox::No);
            });
            timer->start();
        });
    QVERIFY(confirmationShown);
    QCOMPARE(display->session(), target);
    QCOMPARE(target->historySize(), confirm ? 0 : historySize);
    QCOMPARE(editor->text(), confirm ? QString() : QStringLiteral("unfinished +"));
    if (!draftOnly) {
        QVERIFY(target->hasVariable(QStringLiteral("localvalue")));
        QCOMPARE(target->UserFunctionsToList().size(), 1);
        QCOMPARE(target->userUnitsToList().size(), 1);
        QVERIFY(target->hasVariable(QStringLiteral("sharedvalue")));
    }
    QCOMPARE(editorForDisplay(other)->text(), QStringLiteral("456"));
}

void TestSessionsUi::tab_context_delete_removes_only_selected_tab()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    guard.settings->autoCalc = false;
    MainWindow window(false);
    window.resize(1000, 700);
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    ResultDisplay* display = window.findChild<ResultDisplay*>();
    Editor* editor = editorForDisplay(display);
    QTabBar* tabs = tabBarForDisplay(display);
    QVERIFY(editor && tabs);
    const QString firstName = tabs->tabText(0);
    editor->setText(QStringLiteral("11 +"));
    window.createNewSessionTab();
    const QString deletedName = display->session()->name();
    editor->setText(QStringLiteral("22"));
    QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));
    QTRY_VERIFY(QFileInfo::exists(storage.path(deletedName)));
    window.createNewSessionTab();
    const QString lastName = display->session()->name();
    editor->setText(QStringLiteral("33 +"));
    QCOMPARE(tabs->count(), 3);
    QCOMPARE(tabs->tabText(1), deletedName);

    QVERIFY(QMetaObject::invokeMethod(&window, "splitActivePaneRight"));
    const auto displays = window.findChildren<ResultDisplay*>();
    QCOMPARE(displays.size(), 2);
    ResultDisplay* other = displays.first() == display ? displays.last() : displays.first();
    const QString otherName = other->session()->name();
    editorForDisplay(other)->setText(QStringLiteral("44 +"));

    QTimer confirm;
    confirm.setInterval(10);
    bool confirmed = false;
    bool restoreFirstPaneOnConfirm = false;
    connect(&confirm, &QTimer::timeout, &window, [&]() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (dialog == nullptr)
            return;
        confirm.stop();
        confirmed = true;
        dialog->done(QMessageBox::Yes);
        if (restoreFirstPaneOnConfirm)
            QVERIFY(QMetaObject::invokeMethod(&window, "activatePreviousChild"));
    });
    const auto deleteTab = [&](QTabBar* tabBar, int index) {
        confirmed = false;
        confirm.start();
        chooseTabContextAction(tabBar, index, {QStringLiteral("Delete")});
        confirm.stop();
        return confirmed;
    };

    QVERIFY(deleteTab(tabs, 1));
    QCOMPARE(tabs->count(), 2);
    QCOMPARE(tabs->tabText(0), firstName);
    QCOMPARE(tabs->tabText(1), lastName);
    QVERIFY(!QFileInfo::exists(storage.path(deletedName)));
    QCOMPARE(other->session()->name(), otherName);
    QCOMPARE(editorForDisplay(other)->text(), QStringLiteral("44 +"));

    tabs->setCurrentIndex(1);
    QCOMPARE(editor->text(), QStringLiteral("33 +"));
    QWidget* closeButton = tabs->tabButton(1, QTabBar::RightSide);
    QVERIFY(closeButton != nullptr);
    QTest::mouseClick(closeButton, Qt::LeftButton);
    QCOMPARE(tabs->count(), 1);
    QCOMPARE(tabs->tabText(0), firstName);
    QCOMPARE(editor->text(), QStringLiteral("11 +"));
    QCOMPARE(tabBarForDisplay(other)->tabText(0), otherName);

    // The window can restore focus to the first pane as the dialog closes.
    restoreFirstPaneOnConfirm = true;
    QVERIFY(deleteTab(tabBarForDisplay(other), 0));
    restoreFirstPaneOnConfirm = false;
    QCOMPARE(window.findChildren<ResultDisplay*>(), QList<ResultDisplay*> {display});
    QCOMPARE(tabs->count(), 1);
    QCOMPARE(tabs->tabText(0), firstName);
    QCOMPARE(editor->text(), QStringLiteral("11 +"));

    confirmed = false;
    confirm.start();
    QVERIFY(QMetaObject::invokeMethod(display, "deleteSessionRequested"));
    confirm.stop();
    QVERIFY(confirmed);
    QCOMPARE(tabs->count(), 1);
    QVERIFY(editor->text().isEmpty());
    QVERIFY(tabs->tabText(0) != lastName);
    QCOMPARE(display->session()->historySize(), 0);
}

void TestSessionsUi::clear_session_commands_data()
{
    QTest::addColumn<QString>("command");
    QTest::addColumn<int>("response");
    for (const char* command : {"editor-shortcut", "display-shortcut", "menu",
                                "tab-context", "display-request"}) {
        QTest::addRow("%s-confirm", command) << QString::fromLatin1(command) << int(QMessageBox::Yes);
        QTest::addRow("%s-cancel", command) << QString::fromLatin1(command) << int(QMessageBox::No);
        QTest::addRow("%s-escape", command) << QString::fromLatin1(command) << int(QMessageBox::Cancel);
        QTest::addRow("%s-skip", command) << QString::fromLatin1(command) << 0;
    }
}

void TestSessionsUi::clear_session_commands()
{
    QFETCH(QString, command);
    QFETCH(int, response);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    Settings* settings = guard.settings;
    settings->autoCalc = false;
    settings->skipClearSessionConfirmation = response == 0;
    settings->startupUserDefinitions = QStringLiteral("sharedvalue=99");
    UserDefinitions::saveFrom(settings);
    MainWindow otherWindow(false);
    Editor* otherWindowEditor = otherWindow.findChild<Editor*>();
    QVERIFY(otherWindowEditor);
    otherWindowEditor->setText(QStringLiteral("other window"));
    MainWindow window(false);
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    ResultDisplay* untouchedDisplay = window.findChild<ResultDisplay*>();
    QVERIFY(untouchedDisplay);
    Editor* untouchedEditor = editorForDisplay(untouchedDisplay);
    untouchedEditor->setText(QStringLiteral("other pane"));
    QVERIFY(QMetaObject::invokeMethod(&window, "splitActivePaneRight"));
    const auto displays = window.findChildren<ResultDisplay*>();
    QCOMPARE(displays.size(), 2);
    ResultDisplay* display = displays.first() == untouchedDisplay ? displays.last() : displays.first();
    Editor* editor = editorForDisplay(display);
    QVERIFY(editor);
    editor->setFocus();
    QTRY_VERIFY(editor->hasFocus());
    for (const QString& expression : {QStringLiteral("localvalue=12"),
                                     QStringLiteral("localfunc(x)=x+1"),
                                     QStringLiteral("[localunit]=[metre]")}) {
        editor->setText(expression);
        QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));
    }
    const Session* session = display->session();
    const int historySize = session->historySize();
    QVERIFY(historySize > 0);
    QVERIFY(session->hasVariable(QStringLiteral("localvalue")));
    QCOMPARE(session->UserFunctionsToList().size(), 1);
    QCOMPARE(session->userUnitsToList().size(), 1);
    editor->setText(QStringLiteral("unfinished +"));
    QAction* action = window.findChild<QAction*>(QStringLiteral("ClearSessionAction"));
    QVERIFY(action);
    QCOMPARE(action->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_L));
    QMenu* editMenu = menuWithTitle(window.menuBar(), QStringLiteral("&Edit"));
    QVERIFY(editMenu);
    QVERIFY(editMenu->actions().contains(action));

    bool confirmationShown = false;
    QTimer confirmationTimer;
    connect(&confirmationTimer, &QTimer::timeout, &window, [&]() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        confirmationTimer.stop();
        const auto closeDialog = qScopeGuard([dialog]() {
            if (dialog->isVisible())
                dialog->reject();
        });
        confirmationShown = true;
        QVERIFY(dialog->text().contains(QStringLiteral("Clear this session's calculations")));
        QCOMPARE(dialog->defaultButton(), dialog->button(QMessageBox::No));
        if (response == int(QMessageBox::Cancel))
            QTest::keyClick(dialog, Qt::Key_Escape);
        else
            dialog->done(response == 0 ? QMessageBox::No : response);
    });
    confirmationTimer.start(10);
    if (command.endsWith(QLatin1String("shortcut"))) {
        QWidget* focus = command.startsWith(QLatin1String("editor"))
            ? static_cast<QWidget*>(editor) : static_cast<QWidget*>(display);
        if (!UiTestFixture::activateWindow(&window))
            return;
        QTRY_COMPARE(QApplication::activeWindow(), static_cast<QWidget*>(&window));
        focus->setFocus();
        QTRY_VERIFY(focus->hasFocus());
        QTest::keyClick(focus, Qt::Key_L, Qt::ControlModifier);
    } else if (command == QLatin1String("menu")) {
        // Native menus can dispatch an action owned by another window.
        otherWindow.findChild<QAction*>(QStringLiteral("ClearSessionAction"))->trigger();
    } else if (command == QLatin1String("tab-context")) {
        QTabBar* tabs = tabBarForDisplay(display);
        QVERIFY(tabs);
        chooseTabContextAction(tabs, tabs->currentIndex(), {QStringLiteral("Clear History")});
    } else {
        QVERIFY(QMetaObject::invokeMethod(display, "clearSessionRequested"));
    }
    QCoreApplication::processEvents();
    QCOMPARE(confirmationShown, response != 0);
    const bool cleared = response == 0 || response == int(QMessageBox::Yes);
    QCOMPARE(display->session(), session);
    QCOMPARE(session->historySize(), cleared ? 0 : historySize);
    QCOMPARE(editor->text(), cleared ? QString() : QStringLiteral("unfinished +"));
    QVERIFY(session->hasVariable(QStringLiteral("localvalue")));
    QCOMPARE(session->UserFunctionsToList().size(), 1);
    QCOMPARE(session->userUnitsToList().size(), 1);
    QVERIFY(session->hasVariable(QStringLiteral("sharedvalue")));
    QCOMPARE(untouchedEditor->text(), QStringLiteral("other pane"));
    QCOMPARE(otherWindowEditor->text(), QStringLiteral("other window"));
}

void TestSessionsUi::session_tab_context_menu_opens_on_right_click()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    settings->sessionLayoutJson.clear();
    settings->windowState.clear();
    settings->windowGeometry.clear();
    settings->constantsDockVisible = false;
    settings->functionsDockVisible = false;
    settings->historyDockVisible = false;
    settings->keypadMode = Settings::KeypadModeDisabled;
    settings->keypadVisible = false;
    settings->formulaBookDockVisible = false;
    settings->variablesDockVisible = false;
    settings->userFunctionsDockVisible = false;
    settings->userUnitsDockVisible = false;
    settings->bitfieldVisible = false;
    settings->statusBarVisible = false;

    MainWindow window;
    window.resize(900, 500);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(display != nullptr);
    QTabBar* tabBar = tabBarForDisplay(display);
    QVERIFY(tabBar != nullptr);
    QVERIFY(QMetaObject::invokeMethod(&window, "showNewSessionDialog", Qt::DirectConnection));
    QVERIFY(QMetaObject::invokeMethod(&window, "showNewSessionDialog", Qt::DirectConnection));
    QTRY_COMPARE(tabBar->count(), 3);
    tabBar->show();
    QCoreApplication::processEvents();

    bool menuOpened = false;
    QTimer::singleShot(0, &window, [&]() {
        QMenu* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if (menu == nullptr)
            return;
        menuOpened = true;
        menu->close();
    });

    const QPoint tabPosition = tabBar->tabRect(0).center();
    QContextMenuEvent contextMenuEvent(QContextMenuEvent::Mouse,
                                       tabPosition,
                                       tabBar->mapToGlobal(tabPosition));
    QCoreApplication::sendEvent(tabBar, &contextMenuEvent);
    QTRY_VERIFY(menuOpened);
}

void TestSessionsUi::session_tab_navigation_shortcuts_switch_tabs()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;

    settings->sessionLayoutJson.clear();
    settings->windowState.clear();
    settings->windowGeometry.clear();
    settings->constantsDockVisible = false;
    settings->functionsDockVisible = false;
    settings->historyDockVisible = false;
    settings->keypadMode = Settings::KeypadModeDisabled;
    settings->keypadVisible = false;
    settings->formulaBookDockVisible = false;
    settings->variablesDockVisible = false;
    settings->userFunctionsDockVisible = false;
    settings->userUnitsDockVisible = false;
    settings->bitfieldVisible = false;
    settings->statusBarVisible = false;

    MainWindow window;
    window.resize(900, 500);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(display != nullptr);
    QTabBar* tabBar = tabBarForDisplay(display);
    QVERIFY(tabBar != nullptr);
    Editor* editor = editorForDisplay(display);
    QVERIFY(editor != nullptr);

    QVERIFY(QMetaObject::invokeMethod(&window, "showNewSessionDialog", Qt::DirectConnection));
    QVERIFY(QMetaObject::invokeMethod(&window, "showNewSessionDialog", Qt::DirectConnection));
    QCoreApplication::processEvents();
    QTRY_COMPARE(tabBar->count(), 3);

    tabBar->setCurrentIndex(0);
    if (!UiTestFixture::activateWindow(&window))
        return;
    QTRY_COMPARE(QApplication::activeWindow(), static_cast<QWidget*>(&window));
    editor->setFocus();
    QTRY_VERIFY(editor->hasFocus());
    QCOMPARE(tabBar->currentIndex(), 0);

    const QKeyCombination next = nextSessionTabShortcut();
    QTest::keyClick(editor, next.key(), next.keyboardModifiers());
    QTRY_COMPARE(tabBar->currentIndex(), 1);

    QTest::keyClick(editor, next.key(), next.keyboardModifiers());
    QTRY_COMPARE(tabBar->currentIndex(), 2);

    const QKeyCombination previous = previousSessionTabShortcut();
    QTest::keyClick(editor, previous.key(), previous.keyboardModifiers());
    QTRY_COMPARE(tabBar->currentIndex(), 1);
}

void TestSessionsUi::new_tab_menu_action_and_shortcut_create_session_in_active_pane()
{
    Settings* appSettings = Settings::instance();
    struct SettingsGuard {
        Settings* settings;
        QByteArray oldSkipUpdateCheck;
        bool hadSkipUpdateCheck;
        QString oldSessionLayoutJson;
        bool oldConstantsDockVisible;
        bool oldFunctionsDockVisible;
        bool oldHistoryDockVisible;
        bool oldKeypadVisible;
        bool oldFormulaBookDockVisible;
        bool oldVariablesDockVisible;
        bool oldUserFunctionsDockVisible;
        bool oldUserUnitsDockVisible;
        bool oldBitfieldVisible;
        bool oldWindowPositionSave;

        ~SettingsGuard()
        {
            if (hadSkipUpdateCheck)
                qputenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK", oldSkipUpdateCheck);
            else
                qunsetenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK");
            settings->sessionLayoutJson = oldSessionLayoutJson;
            settings->constantsDockVisible = oldConstantsDockVisible;
            settings->functionsDockVisible = oldFunctionsDockVisible;
            settings->historyDockVisible = oldHistoryDockVisible;
            settings->keypadVisible = oldKeypadVisible;
            settings->formulaBookDockVisible = oldFormulaBookDockVisible;
            settings->variablesDockVisible = oldVariablesDockVisible;
            settings->userFunctionsDockVisible = oldUserFunctionsDockVisible;
            settings->userUnitsDockVisible = oldUserUnitsDockVisible;
            settings->bitfieldVisible = oldBitfieldVisible;
            settings->windowPositionSave = oldWindowPositionSave;
        }
    } guard {
        appSettings,
        qgetenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK"),
        qEnvironmentVariableIsSet("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK"),
        appSettings->sessionLayoutJson,
        appSettings->constantsDockVisible,
        appSettings->functionsDockVisible,
        appSettings->historyDockVisible,
        appSettings->keypadVisible,
        appSettings->formulaBookDockVisible,
        appSettings->variablesDockVisible,
        appSettings->userFunctionsDockVisible,
        appSettings->userUnitsDockVisible,
        appSettings->bitfieldVisible,
        appSettings->windowPositionSave
    };

    qputenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK", "1");
    appSettings->sessionLayoutJson.clear();
    appSettings->constantsDockVisible = false;
    appSettings->functionsDockVisible = false;
    appSettings->historyDockVisible = false;
    appSettings->keypadVisible = false;
    appSettings->formulaBookDockVisible = false;
    appSettings->variablesDockVisible = false;
    appSettings->userFunctionsDockVisible = false;
    appSettings->userUnitsDockVisible = false;
    appSettings->bitfieldVisible = false;
    appSettings->windowPositionSave = false;

    MainWindow window;
    window.resize(900, 500);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(QTest::qWaitForWindowActive(&window));

    QVERIFY(QMetaObject::invokeMethod(&window, "splitActivePaneRight", Qt::DirectConnection));
    QCoreApplication::processEvents();

    const QList<ResultDisplay*> displays = window.findChildren<ResultDisplay*>();
    QCOMPARE(displays.size(), 2);
    ResultDisplay* firstDisplay = displays.at(0);
    ResultDisplay* secondDisplay = displays.at(1);
    QWidget* firstPane = paneWidgetForDisplay(firstDisplay);
    QWidget* secondPane = paneWidgetForDisplay(secondDisplay);
    QTabBar* firstTabBar = firstPane ? firstPane->findChild<QTabBar*>() : nullptr;
    QTabBar* secondTabBar = secondPane ? secondPane->findChild<QTabBar*>() : nullptr;
    QVERIFY(firstTabBar != nullptr);
    QVERIFY(secondTabBar != nullptr);
    QCOMPARE(firstTabBar->count(), 1);
    QCOMPARE(secondTabBar->count(), 1);

    QTest::mouseClick(secondDisplay->viewport(), Qt::LeftButton, Qt::NoModifier,
                      secondDisplay->viewport()->rect().center());
    QCoreApplication::processEvents();

    QMenu* sessionMenu = menuWithTitle(window.menuBar(), QStringLiteral("&Session"));
    QVERIFY(sessionMenu != nullptr);
    QAction* newTabAction = directMenuActionWithText(sessionMenu, QStringLiteral("New &Tab"));
    QVERIFY(newTabAction != nullptr);
    QVERIFY(directMenuActionWithText(sessionMenu, QStringLiteral("New Session")) == nullptr);

    newTabAction->trigger();
    QCoreApplication::processEvents();

    QCOMPARE(firstTabBar->count(), 1);
    QTRY_COMPARE(secondTabBar->count(), 2);
    QCOMPARE(secondTabBar->currentIndex(), 1);

    const QList<QKeySequence> bindings = QKeySequence::keyBindings(QKeySequence::AddTab);
    QVERIFY(!bindings.isEmpty());
    QVERIFY(newTabAction->shortcuts().contains(bindings.first()));
    const QKeyCombination shortcut = bindings.first()[0];
    QTest::keyClick(&window, shortcut.key(), shortcut.keyboardModifiers());
    QCoreApplication::processEvents();

    QCOMPARE(firstTabBar->count(), 1);
    QTRY_COMPARE(secondTabBar->count(), 3);
    QCOMPARE(secondTabBar->currentIndex(), 2);
}

void TestSessionsUi::new_tab_menu_action_targets_focused_window_when_native_menu_uses_last_window_action()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;

    settings->sessionLayoutJson.clear();
    settings->windowState.clear();
    settings->windowGeometry.clear();
    settings->constantsDockVisible = false;
    settings->functionsDockVisible = false;
    settings->historyDockVisible = false;
    settings->keypadVisible = false;
    settings->formulaBookDockVisible = false;
    settings->variablesDockVisible = false;
    settings->userFunctionsDockVisible = false;
    settings->userUnitsDockVisible = false;
    settings->bitfieldVisible = false;
    settings->statusBarVisible = true;
    settings->windowPositionSave = false;

    MainWindow firstWindow;
    firstWindow.resize(800, 500);

    MainWindow secondWindow;
    secondWindow.resize(800, 500);
    secondWindow.show();
    QVERIFY(QTest::qWaitForWindowExposed(&secondWindow));
    QVERIFY(QTest::qWaitForWindowActive(&secondWindow));

    ResultDisplay* firstDisplay = firstWindow.findChild<ResultDisplay*>();
    ResultDisplay* secondDisplay = secondWindow.findChild<ResultDisplay*>();
    QVERIFY(firstDisplay != nullptr);
    QVERIFY(secondDisplay != nullptr);
    Editor* firstEditor = editorForDisplay(firstDisplay);
    Editor* secondEditor = editorForDisplay(secondDisplay);
    QVERIFY(firstEditor != nullptr);
    QVERIFY(secondEditor != nullptr);
    QTabBar* firstTabBar = tabBarForDisplay(firstDisplay);
    QTabBar* secondTabBar = tabBarForDisplay(secondDisplay);
    QVERIFY(firstTabBar != nullptr);
    QVERIFY(secondTabBar != nullptr);
    QCOMPARE(firstTabBar->count(), 1);
    QCOMPARE(secondTabBar->count(), 1);

    QTest::mouseClick(secondDisplay->viewport(), Qt::LeftButton, Qt::NoModifier,
                      secondDisplay->viewport()->rect().center());
    QCoreApplication::processEvents();

    firstWindow.show();
    QVERIFY(QTest::qWaitForWindowExposed(&firstWindow));
    if (!UiTestFixture::activateWindow(&firstWindow))
        return;
    QEvent secondWindowDeactivate(QEvent::WindowDeactivate);
    QCoreApplication::sendEvent(&secondWindow, &secondWindowDeactivate);
    QEvent firstWindowActivate(QEvent::WindowActivate);
    QCoreApplication::sendEvent(&firstWindow, &firstWindowActivate);
    QCoreApplication::processEvents();

    QVERIFY(QMetaObject::invokeMethod(&firstWindow, "showNewSessionDialog", Qt::DirectConnection));
    QCoreApplication::processEvents();

    QTRY_COMPARE(firstTabBar->count(), 2);
    QCOMPARE(secondTabBar->count(), 1);

    QTRY_COMPARE(QApplication::activeWindow(), static_cast<QWidget*>(&firstWindow));
    firstEditor->setFocus(Qt::OtherFocusReason);
    QTRY_VERIFY(([firstEditor]() {
        QWidget* focused = QApplication::focusWidget();
        return focused == firstEditor
            || (focused != nullptr && focused->parentWidget() == firstEditor);
    }()));

    QMenu* secondSessionMenu = menuWithTitle(secondWindow.menuBar(), QStringLiteral("&Session"));
    QVERIFY(secondSessionMenu != nullptr);
    QAction* secondWindowNewTabAction =
        directMenuActionWithText(secondSessionMenu, QStringLiteral("New &Tab"));
    QVERIFY(secondWindowNewTabAction != nullptr);
    secondWindowNewTabAction->trigger();
    QCoreApplication::processEvents();

    QTRY_COMPARE(firstTabBar->count(), 3);
    QCOMPARE(secondTabBar->count(), 1);
}

void TestSessionsUi::new_session_window_menu_action_opens_minimal_window_with_fresh_session()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;

    settings->sessionLayoutJson.clear();
    settings->windowState.clear();
    settings->windowGeometry.clear();
    settings->constantsDockVisible = true;
    settings->functionsDockVisible = false;
    settings->historyDockVisible = false;
    settings->keypadMode = Settings::KeypadModeBasicWide;
    settings->keypadVisible = true;
    settings->formulaBookDockVisible = false;
    settings->variablesDockVisible = false;
    settings->userFunctionsDockVisible = false;
    settings->userUnitsDockVisible = false;
    settings->bitfieldVisible = true;
    settings->statusBarVisible = true;
    settings->windowPositionSave = false;

    MainWindow window;
    window.resize(1000, 700);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    ResultDisplay* sourceDisplay = window.findChild<ResultDisplay*>();
    QVERIFY(sourceDisplay != nullptr);
    QVERIFY(sourceDisplay->session() != nullptr);
    const QString sourceSessionName = sourceDisplay->session()->name();
    Editor* sourceEditor = editorForDisplay(sourceDisplay);
    QVERIFY(sourceEditor != nullptr);
    sourceEditor->setText(QStringLiteral("2+2"));
    QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression", Qt::DirectConnection));
    QCOMPARE(sourceDisplay->session()->historySize(), 1);

    QVERIFY(QMetaObject::invokeMethod(&window, "splitActivePaneRight", Qt::DirectConnection));
    QCoreApplication::processEvents();
    QTRY_COMPARE(window.findChildren<ResultDisplay*>().size(), 2);

    QMenu* sessionMenu = menuWithTitle(window.menuBar(), QStringLiteral("&Session"));
    QVERIFY(sessionMenu != nullptr);
    QAction* newWindowAction =
        directMenuActionWithText(sessionMenu, QStringLiteral("New &Window"));
    QVERIFY(newWindowAction != nullptr);
    QVERIFY(directMenuActionWithText(sessionMenu, QStringLiteral("New &Window with New Session")) == nullptr);

    const QList<MainWindow*> windowsBefore = topLevelMainWindows();
    QPointer<MainWindow> createdWindow;
    newWindowAction->trigger();
    QTRY_VERIFY(([&]() {
        for (MainWindow* candidate : topLevelMainWindows()) {
            if (!windowsBefore.contains(candidate) && candidate->isVisible()) {
                createdWindow = candidate;
                return true;
            }
        }
        return false;
    }()));

    QTest::qWait(300);
    QCoreApplication::processEvents();

    const QList<ResultDisplay*> createdDisplays = createdWindow->findChildren<ResultDisplay*>();
    QCOMPARE(createdDisplays.size(), 1);
    QVERIFY(createdWindow->findChildren<QDockWidget*>().isEmpty());
    QVERIFY(createdWindow->findChild<Keypad*>() == nullptr);
    QCOMPARE(createdWindow->size(), QSize(640, 480));
    QStatusBar* statusBar =
        createdWindow->findChild<QStatusBar*>(QString(), Qt::FindDirectChildrenOnly);
    QVERIFY(statusBar != nullptr);
    QVERIFY(statusBar->isVisible());
    QVERIFY(window.findChild<QDockWidget*>(QStringLiteral("ConstantsDock"))->isVisible());
    QVERIFY(window.findChild<Keypad*>() != nullptr);

    ResultDisplay* createdDisplay = createdDisplays.constFirst();
    const Session* session = createdDisplay->session();
    QVERIFY(session != nullptr);
    QCOMPARE(session->historySize(), 0);
    QVERIFY(session->name() != sourceSessionName);

    QTabBar* createdTabBar = tabBarForDisplay(createdDisplay);
    QVERIFY(createdTabBar != nullptr);
    QCOMPARE(createdTabBar->count(), 1);
    QCOMPARE(createdTabBar->tabText(0), session->name());

    createdWindow->close();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QTRY_VERIFY(createdWindow == nullptr);
}

void TestSessionsUi::session_open_menu_action_uses_open_dialog()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;

    settings->sessionLayoutJson.clear();
    settings->windowState.clear();
    settings->windowGeometry.clear();
    settings->constantsDockVisible = false;
    settings->functionsDockVisible = false;
    settings->historyDockVisible = false;
    settings->keypadVisible = false;
    settings->formulaBookDockVisible = false;
    settings->variablesDockVisible = false;
    settings->userFunctionsDockVisible = false;
    settings->userUnitsDockVisible = false;
    settings->bitfieldVisible = false;

    MainWindow window;
    window.resize(900, 500);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(QTest::qWaitForWindowActive(&window));

    QMenu* sessionMenu = menuWithTitle(window.menuBar(), QStringLiteral("&Session"));
    QVERIFY(sessionMenu != nullptr);
    QAction* openAction = directMenuActionWithText(sessionMenu, QStringLiteral("&Open..."));
    QVERIFY(openAction != nullptr);
    const QList<QKeySequence> openKeyBindings = QKeySequence::keyBindings(QKeySequence::Open);
    QVERIFY(!openKeyBindings.isEmpty());
    QVERIFY(directMenuActionWithText(sessionMenu, QStringLiteral("&Load...")) == nullptr);

    bool shortcutOpenedDialog = false;
    QTimer::singleShot(0, &window, [&shortcutOpenedDialog]() {
        shortcutOpenedDialog = rejectActiveDialogWithTitle(QStringLiteral("Open Session"));
    });
    const QKeyCombination shortcut = openKeyBindings.constFirst()[0];
    QTest::keyClick(&window, shortcut.key(), shortcut.keyboardModifiers());
    QVERIFY(shortcutOpenedDialog);

    bool menuActionOpenedDialog = false;
    QTimer::singleShot(0, &window, [&menuActionOpenedDialog]() {
        menuActionOpenedDialog = rejectActiveDialogWithTitle(QStringLiteral("Open Session"));
    });
    openAction->trigger();
    QVERIFY(menuActionOpenedDialog);
}

void TestSessionsUi::session_open_sessions_folder_menu_action_opens_session_storage()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;

    settings->sessionLayoutJson.clear();
    settings->windowState.clear();
    settings->windowGeometry.clear();
    settings->constantsDockVisible = false;
    settings->functionsDockVisible = false;
    settings->historyDockVisible = false;
    settings->keypadVisible = false;
    settings->formulaBookDockVisible = false;
    settings->variablesDockVisible = false;
    settings->userFunctionsDockVisible = false;
    settings->userUnitsDockVisible = false;
    settings->bitfieldVisible = false;

    MainWindow window;
    window.resize(900, 500);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QMenu* sessionMenu = menuWithTitle(window.menuBar(), QStringLiteral("&Session"));
    QVERIFY(sessionMenu != nullptr);
    QAction* openSessionsFolderAction =
        directMenuActionWithText(sessionMenu, QStringLiteral("Open Sessions &Folder"));
    QVERIFY(openSessionsFolderAction != nullptr);

    m_capturedUrl = QUrl();
    QDesktopServices::setUrlHandler(QStringLiteral("file"), this, "captureOpenedUrl");
    auto urlHandlerCleanup = qScopeGuard([]() {
        QDesktopServices::unsetUrlHandler(QStringLiteral("file"));
    });

    openSessionsFolderAction->trigger();

    QTRY_VERIFY(m_capturedUrl.isValid());
    QCOMPARE(m_capturedUrl.scheme(), QStringLiteral("file"));

    const QString expectedPath =
        QDir(Settings::getDataPath()).filePath(QStringLiteral("sessions"));
    QCOMPARE(QDir::cleanPath(m_capturedUrl.toLocalFile()), QDir::cleanPath(expectedPath));
    QVERIFY(QDir(expectedPath).exists());
}

void TestSessionsUi::session_import_dialog_opens_valid_json_as_new_tab()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;

    settings->sessionLayoutJson.clear();
    settings->windowState.clear();
    settings->windowGeometry.clear();
    settings->constantsDockVisible = false;
    settings->functionsDockVisible = false;
    settings->historyDockVisible = false;
    settings->keypadMode = Settings::KeypadModeDisabled;
    settings->keypadVisible = false;
    settings->formulaBookDockVisible = false;
    settings->variablesDockVisible = false;
    settings->userFunctionsDockVisible = false;
    settings->userUnitsDockVisible = false;
    settings->bitfieldVisible = false;
    settings->statusBarVisible = false;

    QTemporaryDir temporaryDirectory;
    QVERIFY(temporaryDirectory.isValid());
    const QString importedName =
        QStringLiteral("Imported Session %1").arg(QUuid::createUuid().toString(QUuid::Id128));
    const QString importFilePath = QDir(temporaryDirectory.path()).filePath(QStringLiteral("imported.json"));
    writeFile(importFilePath, QJsonDocument(sessionJson(importedName)).toJson(QJsonDocument::Compact));
    const QString savedImportPath = QDir(QDir(Settings::getDataPath()).filePath(QStringLiteral("sessions")))
        .filePath(importedName + QStringLiteral(".json"));
    auto savedImportCleanup = qScopeGuard([savedImportPath]() {
        QFile::remove(savedImportPath);
    });

    MainWindow window;
    window.resize(900, 500);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(display != nullptr);
    QTabBar* tabBar = tabBarForDisplay(display);
    QVERIFY(tabBar != nullptr);
    QCOMPARE(tabBar->count(), 1);

    QMenu* sessionMenu = menuWithTitle(window.menuBar(), QStringLiteral("&Session"));
    QVERIFY(sessionMenu != nullptr);
    QAction* importAction = directMenuActionWithText(sessionMenu, QStringLiteral("&Import..."));
    QVERIFY(importAction != nullptr);

    bool sawImportDialog = false;
    QElapsedTimer dialogWait;
    dialogWait.start();
    QTimer dialogDriver;
    connect(&dialogDriver, &QTimer::timeout, &window, [&]() {
        QFileDialog* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
        if (dialog == nullptr || !dialog->isVisible())
            return;

        if (dialogWait.elapsed() > 5000) {
            dialog->reject();
            return;
        }
        sawImportDialog = dialog->windowTitle() == QStringLiteral("Import Session")
            && dialog->acceptMode() == QFileDialog::AcceptOpen
            && dialog->fileMode() == QFileDialog::ExistingFile
            && dialog->defaultSuffix() == QStringLiteral("json");
        if (QLineEdit* fileNameEdit = dialog->findChild<QLineEdit*>(QStringLiteral("fileNameEdit")))
            fileNameEdit->setText(importFilePath);
        static_cast<QDialog*>(dialog)->accept();
    });
    dialogDriver.start(20);
    importAction->trigger();
    dialogDriver.stop();
    QVERIFY(sawImportDialog);

    QTRY_COMPARE(tabBar->count(), 2);
    QCOMPARE(tabBar->tabText(tabBar->currentIndex()), importedName);
    QVERIFY(display->session() != nullptr);
    QCOMPARE(display->session()->name(), importedName);
    QCOMPARE(display->session()->historySize(), 1);
    QCOMPARE(display->session()->historyEntryAtRef(0).expr(), QStringLiteral("6*7"));
}

void TestSessionsUi::session_import_rejects_invalid_json_without_new_tab()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;

    settings->sessionLayoutJson.clear();
    settings->windowState.clear();
    settings->windowGeometry.clear();
    settings->constantsDockVisible = false;
    settings->functionsDockVisible = false;
    settings->historyDockVisible = false;
    settings->keypadMode = Settings::KeypadModeDisabled;
    settings->keypadVisible = false;
    settings->formulaBookDockVisible = false;
    settings->variablesDockVisible = false;
    settings->userFunctionsDockVisible = false;
    settings->userUnitsDockVisible = false;
    settings->bitfieldVisible = false;
    settings->statusBarVisible = false;

    QTemporaryDir temporaryDirectory;
    QVERIFY(temporaryDirectory.isValid());
    const QString importFilePath = QDir(temporaryDirectory.path()).filePath(QStringLiteral("not-session.json"));
    writeFile(importFilePath, QByteArray("1+1\n"));

    MainWindow window;
    window.resize(900, 500);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(display != nullptr);
    QTabBar* tabBar = tabBarForDisplay(display);
    QVERIFY(tabBar != nullptr);
    QCOMPARE(tabBar->count(), 1);

    QMenu* sessionMenu = menuWithTitle(window.menuBar(), QStringLiteral("&Session"));
    QVERIFY(sessionMenu != nullptr);
    QAction* importAction = directMenuActionWithText(sessionMenu, QStringLiteral("&Import..."));
    QVERIFY(importAction != nullptr);

    const bool nativeDialogsDisabled = QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    const auto restoreDialogMode = qScopeGuard([nativeDialogsDisabled]() {
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, nativeDialogsDisabled);
    });

    bool sawImportDialog = false;
    bool sawImportError = false;
    QElapsedTimer dialogWait;
    dialogWait.start();
    QTimer dialogDriver;
    connect(&dialogDriver, &QTimer::timeout, &window, [&]() {
        QDialog* modal = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (dialogWait.elapsed() > 5000) {
            if (modal != nullptr)
                modal->reject();
            return;
        }
        if (auto* dialog = qobject_cast<QFileDialog*>(modal)) {
            if (!sawImportDialog) {
                sawImportDialog = dialog->windowTitle() == QStringLiteral("Import Session")
                    && dialog->defaultSuffix() == QStringLiteral("json");
                if (QLineEdit* fileNameEdit = dialog->findChild<QLineEdit*>(QStringLiteral("fileNameEdit")))
                    fileNameEdit->setText(importFilePath);
            }
            static_cast<QDialog*>(dialog)->accept();
        } else if (auto* messageBox = qobject_cast<QMessageBox*>(modal)) {
            sawImportError = messageBox->text().contains(QStringLiteral("not valid JSON"));
            messageBox->accept();
        }
    });
    dialogDriver.start(20);
    importAction->trigger();
    dialogDriver.stop();
    QVERIFY(sawImportDialog);
    QVERIFY(sawImportError);
    QCOMPARE(tabBar->count(), 1);
}

void TestSessionsUi::session_export_json_action_opens_dialog()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;

    settings->sessionLayoutJson.clear();
    settings->windowState.clear();
    settings->windowGeometry.clear();
    settings->constantsDockVisible = false;
    settings->functionsDockVisible = false;
    settings->historyDockVisible = false;
    settings->keypadVisible = false;
    settings->formulaBookDockVisible = false;
    settings->variablesDockVisible = false;
    settings->userFunctionsDockVisible = false;
    settings->userUnitsDockVisible = false;
    settings->bitfieldVisible = false;

    MainWindow window;
    window.resize(900, 500);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QMenu* sessionMenu = menuWithTitle(window.menuBar(), QStringLiteral("&Session"));
    QVERIFY(sessionMenu != nullptr);

    QMenu* exportMenu = directSubmenuWithTitle(sessionMenu, QStringLiteral("&Export"));
    QVERIFY(exportMenu != nullptr);
    QAction* jsonAction = directMenuActionWithText(exportMenu, QStringLiteral("JSON"));
    QVERIFY(jsonAction != nullptr);

    bool sawJsonDialog = false;
    QTimer dialogDriver;
    connect(&dialogDriver, &QTimer::timeout, &window, [&]() {
        QFileDialog* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
        if (dialog == nullptr || !dialog->isVisible())
            return;

        dialogDriver.stop();
        const QStringList files = dialog->selectedFiles();
        const QString selectedFile = files.isEmpty() ? QString() : files.constFirst();
        const QFileInfo fileInfo(selectedFile);
        sawJsonDialog = dialog->windowTitle() == QStringLiteral("Export session as JSON")
            && dialog->defaultSuffix() == QStringLiteral("json")
            && fileInfo.suffix() == QStringLiteral("json")
            && QDir::cleanPath(fileInfo.absolutePath()) == QDir::cleanPath(QDir::homePath());
        dialog->reject();
    });
    dialogDriver.start(20);
    jsonAction->trigger();
    QVERIFY(sawJsonDialog);
}

void TestSessionsUi::session_export_dialog_prefills_session_name_data()
{
    QTest::addColumn<QString>("exportSlot");
    QTest::addColumn<QString>("extension");
    QTest::addColumn<QString>("sessionName");
    QTest::addColumn<QString>("baseName");

    for (const auto& format : {qMakePair(QStringLiteral("exportJson"), QStringLiteral("json")),
                               qMakePair(QStringLiteral("exportHtml"), QStringLiteral("html")),
                               qMakePair(QStringLiteral("exportLatex"), QStringLiteral("tex")),
                               qMakePair(QStringLiteral("exportPdf"), QStringLiteral("pdf")),
                               qMakePair(QStringLiteral("exportPlainText"), QStringLiteral("txt"))}) {
        QTest::newRow(qPrintable(format.second + QStringLiteral("-named")))
            << format.first << format.second << QStringLiteral("Project notes") << QStringLiteral("Project notes");
        QTest::newRow(qPrintable(format.second + QStringLiteral("-sanitized")))
            << format.first << format.second << QStringLiteral("Budget/2026: Q4") << QStringLiteral("Budget_2026_ Q4");
    }
}

void TestSessionsUi::session_export_mathml_writes_selected_style_data()
{
    QTest::addColumn<bool>("useCurrentTheme");
    QTest::newRow("print-friendly") << false;
    QTest::newRow("current-theme") << true;
}

void TestSessionsUi::session_export_mathml_writes_selected_style()
{
    QFETCH(bool, useCurrentTheme);
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* editor = window.findChild<Editor*>();
    QVERIFY(editor);
    editor->setText(QStringLiteral("1 / 4 ? keep & escape"));
    QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));

    QMenu* sessionMenu = menuWithTitle(window.menuBar(), QStringLiteral("&Session"));
    QVERIFY(sessionMenu);
    QMenu* exportMenu = directSubmenuWithTitle(sessionMenu, QStringLiteral("&Export"));
    QVERIFY(exportMenu);
    QMenu* mathMlMenu = directSubmenuWithTitle(exportMenu, QStringLiteral("&MathML"));
    QVERIFY(mathMlMenu);
    QAction* action = directMenuActionWithText(mathMlMenu, useCurrentTheme
        ? QStringLiteral("&Current Theme") : QStringLiteral("&Print-friendly"));
    QVERIFY(action);

    QTemporaryDir output;
    QVERIFY(output.isValid());
    const QString path = output.filePath(QStringLiteral("MathML export.html"));
    QCOMPARE(exportToFile(action, path), QStringLiteral("html"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray html = file.readAll();
    QVERIFY(html.contains("<mfrac>"));
    QVERIFY(html.contains("keep &amp; escape"));
    QCOMPARE(html.contains("--background: #"), useCurrentTheme);
}

void TestSessionsUi::session_export_latex_writes_document()
{
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* editor = window.findChild<Editor*>();
    QVERIFY(editor);
    editor->setText(QStringLiteral("1 / 4 ? keep & escape"));
    QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));

    QMenu* sessionMenu = menuWithTitle(window.menuBar(), QStringLiteral("&Session"));
    QVERIFY(sessionMenu);
    QMenu* exportMenu = directSubmenuWithTitle(sessionMenu, QStringLiteral("&Export"));
    QVERIFY(exportMenu);
    QAction* action = directMenuActionWithText(exportMenu, QStringLiteral("&LaTeX"));
    QVERIFY(action);

    QTemporaryDir output;
    QVERIFY(output.isValid());
    const QString path = output.filePath(QStringLiteral("LaTeX export.tex"));
    QCOMPARE(exportToFile(action, path), QStringLiteral("tex"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QString latex = QString::fromUtf8(file.readAll());
    QVERIFY(latex.startsWith(QStringLiteral("\\documentclass{article}\n")));
    QVERIFY2(latex.contains(QStringLiteral("\\frac{1}{4}")), qPrintable(latex));
    QVERIFY(latex.contains(QStringLiteral("\nkeep \\& escape\n")));
    QVERIFY(latex.endsWith(QStringLiteral("\\end{document}\n")));
}

void TestSessionsUi::session_export_pdf_uses_pdf_settings()
{
    Settings* settings = Settings::instance();
    const QString oldPageSize = settings->pdfPageSize;
    const bool oldLandscape = settings->pdfLandscape;
    const int oldResolution = settings->pdfResolution;
    const auto restore = qScopeGuard([&]() {
        settings->pdfPageSize = oldPageSize;
        settings->pdfLandscape = oldLandscape;
        settings->pdfResolution = oldResolution;
    });
    settings->pdfPageSize = QStringLiteral("Legal");
    settings->pdfLandscape = true;
    settings->pdfResolution = 600;

    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* editor = window.findChild<Editor*>();
    QVERIFY(editor);
    editor->setText(QStringLiteral("1 / 4 ? keep & escape"));
    QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));

    QMenu* sessionMenu = menuWithTitle(window.menuBar(), QStringLiteral("&Session"));
    QVERIFY(sessionMenu);
    QMenu* exportMenu = directSubmenuWithTitle(sessionMenu, QStringLiteral("&Export"));
    QVERIFY(exportMenu);
    // PDF follows the other formats.
    QCOMPARE(exportMenu->actions().constLast()->text(), QStringLiteral("&PDF"));
    QAction* action = directMenuActionWithText(exportMenu, QStringLiteral("&PDF"));
    QVERIFY(action);

    QTemporaryDir output;
    QVERIFY(output.isValid());
    const QString path = output.filePath(QStringLiteral("PDF export.pdf"));
    QCOMPARE(exportToFile(action, path), QStringLiteral("pdf"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray pdf = file.readAll();
    QVERIFY(pdf.startsWith("%PDF-"));
    // The name after the family depends on the font engine: Regular on
    // macOS and Linux, the style and weight with DirectWrite on Windows.
    QVERIFY(pdf.contains("/BaseFont /STIXTwoMath-"));
    // Legal paper is 8.5 by 14 inches, and landscape turns it on its side.
    const QRegularExpression legal(QStringLiteral(R"(/MediaBox \[0 0 1008(\.0+)? 612(\.0+)?\])"));
    QVERIFY(QString::fromLatin1(pdf).contains(legal));
}

void TestSessionsUi::session_export_dialog_prefills_session_name()
{
    QFETCH(QString, exportSlot);
    QFETCH(QString, extension);
    QFETCH(QString, sessionName);
    QFETCH(QString, baseName);

    MainWindowStateGuard guard;
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(display != nullptr);
    Session* session = const_cast<Session*>(display->session());
    QVERIFY(session != nullptr);
    const QString originalName = session->name();
    const auto restoreName = qScopeGuard([session, originalName]() { session->setName(originalName); });
    session->setName(sessionName);

    bool sawDialog = false;
    QString suggestedFileName;
    QString defaultSuffix;
    QString selectedName;
    QFileDialog::AcceptMode acceptMode = QFileDialog::AcceptOpen;
    QTimer dialogDriver;
    connect(&dialogDriver, &QTimer::timeout, &window, [&]() {
        QFileDialog* dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
        if (dialog == nullptr || !dialog->isVisible())
            return;

        dialogDriver.stop();
        // Let the export dialog's filename-selection timer run first.
        QTimer::singleShot(0, dialog, [&, dialog]() {
            sawDialog = true;
            const QStringList files = dialog->selectedFiles();
            if (!files.isEmpty())
                suggestedFileName = QFileInfo(files.constFirst()).fileName();
            defaultSuffix = dialog->defaultSuffix();
            acceptMode = dialog->acceptMode();
            if (QLineEdit* fileNameEdit = dialog->findChild<QLineEdit*>(QStringLiteral("fileNameEdit")))
                selectedName = fileNameEdit->selectedText();
            dialog->reject();
        });
    });
    dialogDriver.start(20);
    QVERIFY(QMetaObject::invokeMethod(&window, qPrintable(exportSlot), Qt::DirectConnection));
    QVERIFY(sawDialog);
    QCOMPARE(suggestedFileName, baseName + QLatin1Char('.') + extension);
    QCOMPARE(defaultSuffix, extension);
    QCOMPARE(acceptMode, QFileDialog::AcceptSave);
    QCOMPARE(selectedName, baseName);
}

void TestSessionsUi::close_and_reopen_commands_preserve_regular_tabs_data()
{
    QTest::addColumn<bool>("privateTab");
    QTest::addColumn<bool>("shortcut");
    QTest::addColumn<bool>("foreignMenu");
    QTest::newRow("regular-menu") << false << false << false;
    QTest::newRow("regular-shortcut") << false << true << false;
    QTest::newRow("private-menu") << true << false << false;
    QTest::newRow("private-shortcut") << true << true << false;
    QTest::newRow("regular-other-window") << false << false << true;
    QTest::newRow("private-other-window") << true << false << true;
}

void TestSessionsUi::close_and_reopen_commands_preserve_regular_tabs()
{
    QFETCH(bool, privateTab);
    QFETCH(bool, shortcut);
    QFETCH(bool, foreignMenu);
    MainWindowStateGuard guard;
    MainWindow window(false);
    MainWindow other(false);
    other.show();
    QVERIFY(QTest::qWaitForWindowExposed(&other));
    window.show();
    if (!UiTestFixture::activateWindow(&window))
        return;
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    Editor* editor = editorForDisplay(display);
    QTabBar* tabs = tabBarForDisplay(display);
    QVERIFY(editor && tabs);
    QMenu* menu = menuWithTitle((foreignMenu ? other : window).menuBar(), QStringLiteral("&Session"));
    QVERIFY(menu);
    QAction* close = directMenuActionWithText(menu, QStringLiteral("&Close Tab"));
    QAction* reopen = directMenuActionWithText(menu, QStringLiteral("Reopen Clo&sed Tab"));
    QVERIFY(close && reopen);
    QVERIFY(!reopen->isEnabled());
    QVERIFY(QMetaObject::invokeMethod(&window,
        privateTab ? "showNewPrivateSession" : "showNewSessionDialog", Qt::DirectConnection));
    QTRY_COMPARE(tabs->count(), 2);
    editor->setFocus();
    QTRY_VERIFY(editor->hasFocus());
    editor->setText(QStringLiteral("321"));
    const QString name = display->session()->name();
    if (shortcut) {
        const QKeyCombination key = QKeySequence(QKeySequence::Close)[0];
        QTest::keyClick(&window, key.key(), key.keyboardModifiers());
    } else {
        close->trigger();
    }
    QTRY_COMPARE(tabs->count(), 1);
    QCOMPARE(reopen->isEnabled(), !privateTab);
    if (!UiTestFixture::activateWindow(&other))
        return;
    QTRY_COMPARE(QApplication::activeWindow(), static_cast<QWidget*>(&other));
    other.findChild<Editor*>()->setFocus();
    QTRY_VERIFY(other.findChild<Editor*>()->hasFocus());
    QTRY_VERIFY(!reopen->isEnabled());
    if (!UiTestFixture::activateWindow(&window))
        return;
    QTRY_COMPARE(QApplication::activeWindow(), static_cast<QWidget*>(&window));
    editor->setFocus();
    QTRY_VERIFY(editor->hasFocus());
    QCOMPARE(reopen->isEnabled(), !privateTab);
    if (shortcut) {
        const QKeyCombination key = restoreClosedTabShortcut();
        QTest::keyClick(&window, key.key(), key.keyboardModifiers());
    } else if (foreignMenu) {
        reopen->trigger();
    } else if (!privateTab) {
        // Exercise a real popup dismissal before the queued restore runs.
        menu->popup(window.mapToGlobal(QPoint(20, 20)));
        menu->setActiveAction(reopen);
        QTest::keyClick(menu, Qt::Key_Return);
    }
    QTRY_COMPARE(tabs->count(), privateTab ? 1 : 2);
    if (!privateTab) {
        QCOMPARE(display->session()->name(), name);
        QCOMPARE(editor->text(), QStringLiteral("321"));
    }
    QVERIFY(!reopen->isEnabled());
}

void TestSessionsUi::view_commands_split_and_close_active_pane_data()
{
    QTest::addColumn<QString>("direction");
    for (const QString& direction : {QStringLiteral("&Left"), QStringLiteral("&Right"),
                                    QStringLiteral("&Up"), QStringLiteral("&Down")})
        QTest::newRow(qPrintable(direction)) << direction;
}

void TestSessionsUi::view_commands_split_and_close_active_pane()
{
    QFETCH(QString, direction);
    MainWindowStateGuard guard;
    MainWindow window(false);
    window.resize(900, 600);
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    Editor* first = window.findChild<Editor*>();
    QVERIFY(first);
    first->setFocus();
    QTRY_VERIFY(first->hasFocus());
    first->setText(QStringLiteral("11"));
    QMenu* view = menuWithTitle(window.menuBar(), QStringLiteral("&View"));
    QVERIFY(view);
    QMenu* split = directSubmenuWithTitle(view, QStringLiteral("S&plit"));
    QVERIFY(split);
    QAction* action = directMenuActionWithText(split, direction);
    QAction* close = directMenuActionWithText(view, QStringLiteral("Close Pa&ne"));
    QVERIFY(action && close);
    action->trigger();
    QTRY_COMPARE(window.findChildren<Editor*>().size(), 2);
    const QList<Editor*> editors = window.findChildren<Editor*>();
    Editor* added = editors.first() == first ? editors.last() : editors.first();
    QTRY_VERIFY(added->hasFocus());
    const QPoint firstPosition = first->mapTo(&window, first->rect().center());
    const QPoint addedPosition = added->mapTo(&window, added->rect().center());
    if (direction == QLatin1String("&Left"))
        QVERIFY(addedPosition.x() < firstPosition.x());
    else if (direction == QLatin1String("&Right"))
        QVERIFY(addedPosition.x() > firstPosition.x());
    else if (direction == QLatin1String("&Up"))
        QVERIFY(addedPosition.y() < firstPosition.y());
    else
        QVERIFY(addedPosition.y() > firstPosition.y());
    added->setText(QStringLiteral("22"));
    close->trigger();
    QTRY_COMPARE(window.findChildren<Editor*>().size(), 1);
    QCOMPARE(window.findChild<Editor*>(), first);
    QCOMPARE(first->text(), QStringLiteral("11"));
}

void TestSessionsUi::restore_closed_tab_shortcut_restores_last_closed_session_tab()
{
    Settings* appSettings = Settings::instance();
    struct SettingsGuard {
        Settings* settings;
        QByteArray oldSkipUpdateCheck;
        bool hadSkipUpdateCheck;
        QString oldSessionLayoutJson;
        bool oldConstantsDockVisible;
        bool oldFunctionsDockVisible;
        bool oldHistoryDockVisible;
        bool oldKeypadVisible;
        bool oldFormulaBookDockVisible;
        bool oldVariablesDockVisible;
        bool oldUserFunctionsDockVisible;
        bool oldUserUnitsDockVisible;
        bool oldBitfieldVisible;
        bool oldWindowPositionSave;

        ~SettingsGuard()
        {
            if (hadSkipUpdateCheck)
                qputenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK", oldSkipUpdateCheck);
            else
                qunsetenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK");
            settings->sessionLayoutJson = oldSessionLayoutJson;
            settings->constantsDockVisible = oldConstantsDockVisible;
            settings->functionsDockVisible = oldFunctionsDockVisible;
            settings->historyDockVisible = oldHistoryDockVisible;
            settings->keypadVisible = oldKeypadVisible;
            settings->formulaBookDockVisible = oldFormulaBookDockVisible;
            settings->variablesDockVisible = oldVariablesDockVisible;
            settings->userFunctionsDockVisible = oldUserFunctionsDockVisible;
            settings->userUnitsDockVisible = oldUserUnitsDockVisible;
            settings->bitfieldVisible = oldBitfieldVisible;
            settings->windowPositionSave = oldWindowPositionSave;
        }
    } guard {
        appSettings,
        qgetenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK"),
        qEnvironmentVariableIsSet("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK"),
        appSettings->sessionLayoutJson,
        appSettings->constantsDockVisible,
        appSettings->functionsDockVisible,
        appSettings->historyDockVisible,
        appSettings->keypadVisible,
        appSettings->formulaBookDockVisible,
        appSettings->variablesDockVisible,
        appSettings->userFunctionsDockVisible,
        appSettings->userUnitsDockVisible,
        appSettings->bitfieldVisible,
        appSettings->windowPositionSave
    };

    qputenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK", "1");
    appSettings->sessionLayoutJson.clear();
    appSettings->constantsDockVisible = false;
    appSettings->functionsDockVisible = false;
    appSettings->historyDockVisible = false;
    appSettings->keypadVisible = false;
    appSettings->formulaBookDockVisible = false;
    appSettings->variablesDockVisible = false;
    appSettings->userFunctionsDockVisible = false;
    appSettings->userUnitsDockVisible = false;
    appSettings->bitfieldVisible = false;
    appSettings->windowPositionSave = false;

    MainWindow window;
    window.resize(900, 500);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(QTest::qWaitForWindowActive(&window));

    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(display != nullptr);
    QWidget* pane = paneWidgetForDisplay(display);
    QTabBar* tabBar = pane ? pane->findChild<QTabBar*>() : nullptr;
    QVERIFY(tabBar != nullptr);
    Editor* editor = window.findChild<Editor*>();
    QVERIFY(editor != nullptr);

    const QKeyCombination shortcut = restoreClosedTabShortcut();
    QTest::keyClick(&window, shortcut.key(), shortcut.keyboardModifiers());
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->count(), 1);

    editor->setText(QStringLiteral("first tab draft"));
    editor->setCursorPosition(editor->text().size());
    QCoreApplication::processEvents();

    QVERIFY(QMetaObject::invokeMethod(&window, "showNewSessionDialog", Qt::DirectConnection));
    QCoreApplication::processEvents();
    QTRY_COMPARE(tabBar->count(), 2);
    QCOMPARE(tabBar->currentIndex(), 1);

    editor->setText(QStringLiteral("second tab draft"));
    editor->setCursorPosition(editor->text().size());
    QCoreApplication::processEvents();

    QVERIFY(QMetaObject::invokeMethod(&window, "closeCurrentSession", Qt::DirectConnection));
    QCoreApplication::processEvents();
    QTRY_COMPARE(tabBar->count(), 1);
    QCOMPARE(editor->text(), QStringLiteral("first tab draft"));

    QTest::keyClick(&window, shortcut.key(), shortcut.keyboardModifiers());
    QCoreApplication::processEvents();
    QTRY_COMPARE(tabBar->count(), 2);
    QCOMPARE(tabBar->currentIndex(), 1);
    QCOMPARE(editor->text(), QStringLiteral("second tab draft"));

    QTest::keyClick(&window, shortcut.key(), shortcut.keyboardModifiers());
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->count(), 2);
    QCOMPARE(tabBar->currentIndex(), 1);
    QCOMPARE(editor->text(), QStringLiteral("second tab draft"));
}

void TestSessionsUi::session_tabs_reorder_with_horizontal_drag()
{
    Settings* appSettings = Settings::instance();
    struct SettingsGuard {
        Settings* settings;
        QByteArray oldSkipUpdateCheck;
        bool hadSkipUpdateCheck;
        QString oldSessionLayoutJson;
        bool oldConstantsDockVisible;
        bool oldFunctionsDockVisible;
        bool oldHistoryDockVisible;
        bool oldKeypadVisible;
        bool oldFormulaBookDockVisible;
        bool oldVariablesDockVisible;
        bool oldUserFunctionsDockVisible;
        bool oldUserUnitsDockVisible;
        bool oldBitfieldVisible;
        bool oldWindowPositionSave;

        ~SettingsGuard()
        {
            settings->sessionLayoutJson = oldSessionLayoutJson;
            settings->constantsDockVisible = oldConstantsDockVisible;
            settings->functionsDockVisible = oldFunctionsDockVisible;
            settings->historyDockVisible = oldHistoryDockVisible;
            settings->keypadVisible = oldKeypadVisible;
            settings->formulaBookDockVisible = oldFormulaBookDockVisible;
            settings->variablesDockVisible = oldVariablesDockVisible;
            settings->userFunctionsDockVisible = oldUserFunctionsDockVisible;
            settings->userUnitsDockVisible = oldUserUnitsDockVisible;
            settings->bitfieldVisible = oldBitfieldVisible;
            settings->windowPositionSave = oldWindowPositionSave;
            if (hadSkipUpdateCheck)
                qputenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK", oldSkipUpdateCheck);
            else
                qunsetenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK");
        }
    } guard {
        appSettings,
        qgetenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK"),
        qEnvironmentVariableIsSet("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK"),
        appSettings->sessionLayoutJson,
        appSettings->constantsDockVisible,
        appSettings->functionsDockVisible,
        appSettings->historyDockVisible,
        appSettings->keypadVisible,
        appSettings->formulaBookDockVisible,
        appSettings->variablesDockVisible,
        appSettings->userFunctionsDockVisible,
        appSettings->userUnitsDockVisible,
        appSettings->bitfieldVisible,
        appSettings->windowPositionSave
    };

    qputenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK", "1");

    appSettings->sessionLayoutJson.clear();
    appSettings->constantsDockVisible = false;
    appSettings->functionsDockVisible = false;
    appSettings->historyDockVisible = false;
    appSettings->keypadVisible = false;
    appSettings->formulaBookDockVisible = false;
    appSettings->variablesDockVisible = false;
    appSettings->userFunctionsDockVisible = false;
    appSettings->userUnitsDockVisible = false;
    appSettings->bitfieldVisible = false;
    appSettings->windowPositionSave = false;

    MainWindow window;
    window.resize(900, 500);
    window.show();
    QCoreApplication::processEvents();

    QVERIFY(QMetaObject::invokeMethod(&window, "showNewSessionDialog", Qt::DirectConnection));
    QVERIFY(QMetaObject::invokeMethod(&window, "showNewSessionDialog", Qt::DirectConnection));
    QCoreApplication::processEvents();

    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(display != nullptr);
    QWidget* pane = paneWidgetForDisplay(display);
    QTabBar* tabBar = pane ? pane->findChild<QTabBar*>() : nullptr;
    QVERIFY(tabBar != nullptr);
    QVERIFY(tabBar->isVisible());
    QCOMPARE(tabBar->count(), 3);

    const auto dragTab = [tabBar](int from, int to) {
        const QPoint start = tabBar->tabRect(from).center();
        const QPoint end = to == 0
            ? QPoint(tabBar->tabRect(0).left() + 1, tabBar->tabRect(0).center().y())
            : QPoint(tabBar->tabRect(to).right() - 2, tabBar->tabRect(to).center().y());

        sendTabDragMouseEvent(tabBar, QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
        const int step = qMax(1, qAbs(end.x() - start.x()) / 6);
        if (end.x() >= start.x()) {
            for (int x = start.x(); x <= end.x(); x += step)
                sendTabDragMouseEvent(tabBar, QEvent::MouseMove, QPoint(x, start.y()), Qt::NoButton, Qt::LeftButton);
        } else {
            for (int x = start.x(); x >= end.x(); x -= step)
                sendTabDragMouseEvent(tabBar, QEvent::MouseMove, QPoint(x, start.y()), Qt::NoButton, Qt::LeftButton);
        }
        sendTabDragMouseEvent(tabBar, QEvent::MouseMove, end, Qt::NoButton, Qt::LeftButton);
        sendTabDragMouseEvent(tabBar, QEvent::MouseButtonRelease, end, Qt::LeftButton, Qt::NoButton);
    };

    const QString firstTab = tabBar->tabText(0);
    dragTab(0, 2);
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->tabText(tabBar->count() - 1), firstTab);

    dragTab(tabBar->count() - 1, 0);
    QCoreApplication::processEvents();
    QCOMPARE(tabBar->tabText(0), firstTab);
}

void TestSessionsUi::session_tab_drop_moves_history_to_other_window_data()
{
    QTest::addColumn<bool>("dropOnPane");
    QTest::newRow("tab-bar") << false;
    QTest::newRow("pane") << true;
}

void TestSessionsUi::session_tab_drop_moves_history_to_other_window()
{
    QFETCH(bool, dropOnPane);
    MainWindowStateGuard guard;
    guard.settings->sessionLayoutJson.clear();

    MainWindow source(false);
    source.show();
    QVERIFY(QTest::qWaitForWindowExposed(&source));
    source.createNewSessionTab();
    auto* sourceDisplay = source.findChild<ResultDisplay*>();
    auto* sourceTabs = dynamic_cast<SessionPaneWidgets::SessionTabBar*>(tabBarForDisplay(sourceDisplay));
    auto* sourceEditor = editorForDisplay(sourceDisplay);
    QVERIFY(sourceDisplay && sourceTabs && sourceEditor);
    QCOMPARE(sourceTabs->count(), 2);

    const QString movedName = sourceTabs->tabText(sourceTabs->currentIndex());
    sourceEditor->setText(QStringLiteral("2+3"));
    QTest::keyClick(sourceEditor, Qt::Key_Return);
    QTRY_COMPARE(sourceDisplay->session()->historySize(), 1);
    const QString draft = QStringLiteral("1234");
    sourceEditor->setText(draft);

    MainWindow target(false);
    target.show();
    QVERIFY(QTest::qWaitForWindowExposed(&target));
    auto* targetDisplay = target.findChild<ResultDisplay*>();
    auto* targetTabs = dynamic_cast<SessionPaneWidgets::SessionTabBar*>(tabBarForDisplay(targetDisplay));
    QVERIFY(targetDisplay && targetTabs);
    QCOMPARE(targetTabs->count(), 1);

    if (dropOnPane) {
        auto* pane = dynamic_cast<SessionPaneWidgets::SessionPane*>(paneWidgetForDisplay(targetDisplay));
        QVERIFY(pane && pane->sessionTabDroppedOnPane);
        const QPoint center = targetDisplay->mapTo(pane, targetDisplay->rect().center());
        pane->sessionTabDroppedOnPane(sourceTabs, movedName, center);
    } else {
        QVERIFY(targetTabs->sessionTabDropped);
        targetTabs->sessionTabDropped(sourceTabs, movedName, targetTabs->count());
    }

    QCOMPARE(sourceTabs->count(), 1);
    QVERIFY(sourceDisplay->session()->name() != movedName);
    QCOMPARE(targetTabs->count(), 2);
    QCOMPARE(targetTabs->tabText(targetTabs->currentIndex()), movedName);
    QCOMPARE(targetDisplay->session()->name(), movedName);
    QCOMPARE(targetDisplay->session()->historySize(), 1);
    Editor* targetEditor = editorForDisplay(targetDisplay);
    QVERIFY(targetEditor);
    QCOMPARE(targetEditor->text(), draft);
    QVERIFY(QMetaObject::invokeMethod(targetEditor, "historyBack"));
    QCOMPARE(targetEditor->text(), Editor::historyExpressionForInput(
        targetDisplay->session()->peekHistoryEntry(0).expr()));
    QVERIFY(QMetaObject::invokeMethod(targetEditor, "historyForward"));
    QCOMPARE(targetEditor->text(), draft);
}

int main(int argc, char** argv)
{
    return UiTestFixture::run<TestSessionsUi>(argc, argv);
}

#include "testsessionsui.moc"
