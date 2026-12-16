// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "tests/ui/mainwindowtesthelpers.h"
#include "gui/settings/settingsdialog.h"
#include "core/format/numberformatter.h"
#include "base/mathdsl.h"
#include "base/processlaunch.h"
#include "core/session/userdefinitions.h"
#include "gui/help/diagnosticsdialog.h"
#include "gui/settings/fontdialogstyles.h"
#include "gui/settings/notationandprecisiondialog.h"
#include "gui/theme/tooltipstyleutils.h"
#include "gui/text/uilanguagefont.h"
#include "buildversion.h"

#include <QFontDatabase>
#include <QInputMethodEvent>
#include <QListView>
#include <QOperatingSystemVersion>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyleHints>
#include <QStringListModel>
#include <QTabBar>
#include <QToolButton>
#include <QToolTip>
#include <QTranslator>
#include <QTreeWidget>

using namespace MainWindowTestHelpers;

class TestSettingsUi : public QObject {
    Q_OBJECT

private slots:
    void loading_current_settings_does_not_rewrite_storage();
    void skip_clear_session_confirmation_is_shared_and_resets();
    void skip_clear_session_confirmation_survives_reload();
    void startup_editor_preferences_data();
    void startup_editor_preferences();
    void system_color_mode_persistence_data();
    void system_color_mode_persistence();
    void system_color_mode_actions_update_windows_and_preserve_theme();
    void system_color_mode_updates_native_palettes();
    void system_color_mode_refreshes_controls_without_platform_notifications();
    void system_color_mode_replaces_stale_fusion_palette_and_releases_override();
    void ui_font_covers_language_script_on_windows();
    void autocomplete_matches_function_descriptions_in_active_language();
    void trailing_zeroes_formatting_data();
    void trailing_zeroes_formatting();
    void trailing_zeroes_setting_survives_reload();
    void trailing_zeroes_action_updates_windows_and_keeps_history();
    void initTestCase();
    void init() { UiTestFixture::resetSettings(); }
    void about_box_shows_version_commit_qt_and_os_in_order();
    void about_box_identifies_source_commit();
    void about_box_keeps_credit_columns_and_scrolls_with_keyboard();
    void diagnostics_identifies_source_commit();
    void diagnostics_reports_opening_windows_angle_unit();
    void diagnostics_reports_process_launch_and_fonts();
    void update_checks_follow_build_option();
    void ui_test_fixture_resets_persisted_layout();
    void editing_input_digit_grouping_updates_all_open_editors();
    void editing_automatic_input_adjustments_updates_all_open_editors();
    void automatic_input_adjustments_space_operators_after_auto_ans_data();
    void automatic_input_adjustments_space_operators_after_auto_ans();
    void raw_input_preserves_auto_ans_setting_data();
    void raw_input_preserves_auto_ans_setting();
    void raw_input_preserves_multiline_paste_evaluation_data();
    void raw_input_preserves_multiline_paste_evaluation();
    void editing_cursor_blinking_updates_all_open_editors();
    void editing_escape_clears_editor_is_shared_and_resets_to_off();
    void escape_clears_editor_survives_settings_reload();
    void align_results_to_bottom_is_shared_and_resets_to_off();
    void inline_results_is_shared_and_resets_to_off();
    void comments_above_is_shared_and_resets_to_off();
    void accept_completion_with_enter_is_shared_and_resets_to_off();
    void accept_completion_with_enter_survives_settings_reload();
    void unit_completion_settings_survive_settings_reload();
    void user_unit_completion_starts_with_the_old_units_setting();
    void display_font_changes_update_all_sessions_and_windows_data();
    void display_font_changes_update_all_sessions_and_windows();
    void font_dialog_uses_platform_appropriate_options();
    void font_dialog_offers_synthesized_styles_of_single_face_families();
    void appearance_defaults_select_classic_styles();
    void appearance_presets_identify_saved_combinations_data();
    void appearance_presets_identify_saved_combinations();
    void appearance_presets_apply_to_all_windows_and_preserve_preferences();
    void appearance_presets_track_individual_changes_data();
    void appearance_presets_track_individual_changes();
    void appearance_presets_follow_settings_reset();
    void settings_reset_keeps_default_window_size();
    void appearance_presets_default_to_classic_on_first_launch_only_data();
    void appearance_presets_default_to_classic_on_first_launch_only();
    void appearance_presets_hybrid_mixes_classic_and_modern_choices();
    void manual_appearance_follows_docks_in_older_settings_data();
    void manual_appearance_follows_docks_in_older_settings();
    void tooltip_appearance_switches_result_preview_colors();
    void tooltip_appearance_switches_completion_popup_colors();
    void macos_system_constant_popup_search_stays_rounded_data();
    void macos_system_constant_popup_search_stays_rounded();
    void tooltip_popups_use_system_style_when_theme_is_empty();
    void session_close_button_tooltip_keeps_system_style();
    void system_tooltip_palette_follows_color_mode();
    void settings_reset_restores_persisted_defaults();
    void settings_reset_can_be_cancelled_data();
    void settings_reset_can_be_cancelled();
    void settings_reset_updates_all_windows_and_preserves_sessions();
    void settings_reset_restores_dock_column_orders();
    void manual_preserves_text_weights_and_emphasis();
    void calculation_settings_dialog_matches_notation_precision_layout();
    void definition_import_counts_and_overwrites_session_symbols();
    void definition_import_check_preserves_session_and_globals();
    void user_definitions_menu_opens_working_dialog_data();
    void user_definitions_menu_opens_working_dialog();
    void user_definitions_load_after_session_restore_data();
    void user_definitions_load_after_session_restore();
    void user_definitions_hint_follows_theme_contrast_data();
    void user_definitions_hint_follows_theme_contrast();
    void quit_shortcut_triggers_menu_action_from_editor_and_window();
    void notation_shortcuts_change_only_active_window_data();
    void notation_shortcuts_change_only_active_window();
};

void TestSettingsUi::loading_current_settings_does_not_rewrite_storage()
{
    PrivateSessionStorage storage;
    Settings* settings = Settings::instance();
    settings->colorScheme = QStringLiteral("Duskfox");
    settings->save();
    const QString path = Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini");
    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadWrite));
    const QByteArray original = file.readAll();
    const QDateTime timestamp = QDateTime::fromSecsSinceEpoch(1000000000);
    QVERIFY(file.setFileTime(timestamp, QFileDevice::FileModificationTime));
    file.close();
    const QDateTime before = QFileInfo(path).lastModified();
    settings->colorScheme.clear();
    settings->load();
    QCOMPARE(settings->colorScheme, QStringLiteral("Duskfox"));
    QCOMPARE(QFileInfo(path).lastModified(), before);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), original);
}

void TestSettingsUi::skip_clear_session_confirmation_is_shared_and_resets()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    Settings* settings = guard.settings;
    QVERIFY(!settings->skipClearSessionConfirmation);
    MainWindow first(false);
    MainWindow second(false);
    QAction* action = first.findChild<QAction*>(QStringLiteral("SkipClearSessionConfirmationAction"));
    QAction* secondAction = second.findChild<QAction*>(QStringLiteral("SkipClearSessionConfirmationAction"));
    QVERIFY(action && secondAction);
    QVERIFY(action->isCheckable());
    QVERIFY(!action->isChecked());
    Editor* editor = first.findChild<Editor*>();
    QVERIFY(editor);
    editor->setText(QStringLiteral("unfinished expression"));
    action->trigger();
    QVERIFY(settings->skipClearSessionConfirmation);
    QVERIFY(secondAction->isChecked());
    MainWindow third(false);
    QAction* thirdAction = third.findChild<QAction*>(QStringLiteral("SkipClearSessionConfirmationAction"));
    QVERIFY(thirdAction);
    QVERIFY(thirdAction->isChecked());
    secondAction->trigger();
    QVERIFY(!settings->skipClearSessionConfirmation);
    QVERIFY(!action->isChecked());
    QVERIFY(!thirdAction->isChecked());
    thirdAction->trigger();
    auto* reset = first.findChild<QAction*>(QStringLiteral("ResetAllSettingsAction"));
    QVERIFY(reset);
    QTimer::singleShot(0, &first, []() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::Yes)->click();
    });
    reset->trigger();
    QVERIFY(!settings->skipClearSessionConfirmation);
    for (QAction* preference : {action, secondAction, thirdAction})
        QVERIFY(!preference->isChecked());
    QCOMPARE(editor->text(), QStringLiteral("unfinished expression"));
}

void TestSettingsUi::skip_clear_session_confirmation_survives_reload()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    Settings* settings = guard.settings;
    QVERIFY(!settings->skipClearSessionConfirmation);
    for (bool enabled : {true, false}) {
        settings->skipClearSessionConfirmation = enabled;
        settings->save();
        settings->skipClearSessionConfirmation = !enabled;
        settings->load();
        QCOMPARE(settings->skipClearSessionConfirmation, enabled);
        MainWindow window(false);
        QAction* action = window.findChild<QAction*>(QStringLiteral("SkipClearSessionConfirmationAction"));
        QVERIFY(action);
        QCOMPARE(action->isChecked(), enabled);
    }
}

void TestSettingsUi::startup_editor_preferences_data()
{
    QTest::addColumn<bool>("highlighting");
    QTest::addColumn<bool>("grouping");
    QTest::addColumn<bool>("adjustments");
    for (bool highlighting : {false, true}) {
        for (bool grouping : {false, true}) {
            for (bool adjustments : {false, true}) {
                QTest::addRow("highlight-%d-group-%d-adjust-%d", highlighting, grouping, adjustments)
                    << highlighting << grouping << adjustments;
            }
        }
    }
}

void TestSettingsUi::startup_editor_preferences()
{
    QFETCH(bool, highlighting);
    QFETCH(bool, grouping);
    QFETCH(bool, adjustments);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    auto* settings = guard.settings;
    settings->syntaxHighlighting = highlighting;
    settings->inputDigitGrouping = grouping;
    settings->automaticInputAdjustments = adjustments;
    settings->numberFormatStyle = Settings::NumberFormatThreeDigitSpaceDot;
    settings->applyNumberFormatStyle();
    MainWindow window(false);
    Editor* editor = window.findChild<Editor*>();
    QVERIFY(editor);
    auto* groupingAction = window.findChild<QAction*>(QStringLiteral("InputDigitGroupingAction"));
    auto* adjustmentsAction = window.findChild<QAction*>(QStringLiteral("AutomaticInputAdjustmentsAction"));
    QVERIFY(groupingAction && adjustmentsAction);
    QCOMPARE(groupingAction->isChecked(), grouping);
    QCOMPARE(adjustmentsAction->isChecked(), adjustments);
    QCOMPARE(settings->syntaxHighlighting, highlighting);
    editor->setText(QStringLiteral("1000"));
    const auto hasGrouping = [editor]() {
        for (const auto& range : editor->document()->firstBlock().layout()->formats()) {
            if (range.format.hasProperty(SyntaxHighlighter::InputDigitSeparator))
                return true;
        }
        return false;
    };
    QCOMPARE(hasGrouping(), grouping);
    groupingAction->trigger();
    QCOMPARE(hasGrouping(), !grouping);
    QCOMPARE(editor->text(), QStringLiteral("1000"));
    adjustmentsAction->trigger();
    QCOMPARE(settings->automaticInputAdjustments, !adjustments);
    editor->clear();
    editor->setAutoCompletionEnabled(false);
    QTest::keyClicks(editor, "2^3");
    if (adjustments)
        QCOMPARE(editor->text(), QStringLiteral("2^3"));
    else
        QVERIFY(editor->text() != QStringLiteral("2^3"));
}

void TestSettingsUi::system_color_mode_persistence_data()
{
    QTest::addColumn<QVariant>("stored");
    QTest::addColumn<int>("expected");
    QTest::newRow("missing") << QVariant() << 0;
    QTest::newRow("follow-system") << QVariant(0) << 0;
    QTest::newRow("light") << QVariant(1) << 1;
    QTest::newRow("dark") << QVariant(2) << 2;
    QTest::newRow("negative") << QVariant(-1) << 0;
    QTest::newRow("unknown") << QVariant(3) << 0;
    QTest::newRow("invalid") << QVariant(QStringLiteral("invalid")) << 0;
}

void TestSettingsUi::system_color_mode_persistence()
{
    QFETCH(QVariant, stored);
    QFETCH(int, expected);
    Settings* settings = Settings::instance();
    QSettings persisted(Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini"),
                        QSettings::IniFormat);
    const QString key = QStringLiteral("SpeedCrunch/Display/SystemColorMode");
    if (stored.isValid())
        persisted.setValue(key, stored);
    else
        persisted.remove(key);
    persisted.sync();
    settings->load();
    QCOMPARE(int(settings->systemColorMode), expected);
    settings->save();
    persisted.sync();
    QCOMPARE(persisted.value(key).toInt(), expected);
    settings->systemColorMode = Settings::SystemColorModeDark;
    QVERIFY(settings->resetToDefaults());
    QCOMPARE(settings->systemColorMode, Settings::SystemColorModeFollowSystem);
}

void TestSettingsUi::system_color_mode_actions_update_windows_and_preserve_theme()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    const auto restoreMode = qScopeGuard([settings]() {
        settings->systemColorMode = Settings::SystemColorModeFollowSystem;
        MainWindow::initializeApplicationStyle();
    });
    settings->colorScheme = QStringLiteral("Tomorrow");
    MainWindow first(false);
    MainWindow second(false);
    auto* editor = first.findChild<Editor*>();
    auto* display = first.findChild<ResultDisplay*>();
    QVERIFY(editor);
    QVERIFY(display);
    editor->setText(QStringLiteral("12 + 34"));
    QVERIFY(QMetaObject::invokeMethod(&first, "evaluateEditorExpression", Qt::DirectConnection));
    editor->setText(QStringLiteral("56 + 78"));
    const QString history = display->toPlainText();
    const QColor editorBackground = editor->palette().color(QPalette::Base);
    const QColor displayBackground = display->palette().color(QPalette::Base);
    const QStringList labels {QStringLiteral("Follow System"), QStringLiteral("Light"),
                              QStringLiteral("Dark")};
    for (int mode : {1, 2, 0}) {
        auto* menu = first.findChild<QActionGroup*>(QStringLiteral("SystemColorModeActions"));
        QVERIFY(menu);
#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
        QSKIP("The system color mode needs Qt 6.8.");
#endif
        QAction* selected = nullptr;
        for (QAction* action : menu->actions()) {
            if (action->data().toInt() == mode)
                selected = action;
        }
        QVERIFY(selected);
        selected->trigger();
        QCOMPARE(int(settings->systemColorMode), mode);
        QCoreApplication::processEvents();
        MainWindow third(false);
        for (MainWindow* window : {&first, &second, &third}) {
            auto* choices = window->findChild<QActionGroup*>(QStringLiteral("SystemColorModeActions"));
            QVERIFY(choices);
            for (QAction* action : choices->actions())
                QCOMPARE(action->isChecked(), action->data().toInt() == mode);
        }
        QCOMPARE(settings->colorScheme, QStringLiteral("Tomorrow"));
        QCOMPARE(settings->menuAppearance, Settings::MenuAppearanceSpeedCrunch);
        QCOMPARE(settings->dockAppearance, Settings::DockAppearanceSpeedCrunch);
        QCOMPARE(settings->statusBarAppearance, Settings::StatusBarAppearanceSpeedCrunch);
        QCOMPARE(editor->text(), QStringLiteral("56 + 78"));
        QCOMPARE(display->toPlainText(), history);
        QCOMPARE(editor->palette().color(QPalette::Base), editorBackground);
        QCOMPARE(display->palette().color(QPalette::Base), displayBackground);
        QVERIFY(appDiagnosticsReport(QString()).contains(
            QStringLiteral("System color mode: ") + labels.at(mode) + QLatin1Char('\n')));
        settings->save();
        settings->systemColorMode = Settings::SystemColorModeFollowSystem;
        settings->load();
        QCOMPARE(int(settings->systemColorMode), mode);
    }
}

void TestSettingsUi::system_color_mode_updates_native_palettes()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    const QString platform = QGuiApplication::platformName();
    if (platform != QLatin1String("cocoa") && platform != QLatin1String("windows")) {
        QTest::qSkip("Requires native Windows or macOS appearance support", __FILE__, __LINE__);
        return;
    }
    if (QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Unknown) {
        QTest::qSkip("System color scheme unavailable, for example with a contrast theme",
                     __FILE__, __LINE__);
        return;
    }
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    const auto restoreMode = qScopeGuard([settings]() {
        settings->systemColorMode = Settings::SystemColorModeFollowSystem;
        MainWindow::initializeApplicationStyle();
    });
    const Qt::ColorScheme systemScheme = QGuiApplication::styleHints()->colorScheme();
    settings->menuAppearance = Settings::MenuAppearanceSystem;
    settings->dockAppearance = Settings::DockAppearanceSystem;
    settings->statusBarAppearance = Settings::StatusBarAppearanceSystem;
    settings->statusBarVisible = true;
    settings->constantsDockVisible = true;
    // A saved override must take effect before the first window is created.
    settings->systemColorMode = Settings::SystemColorModeDark;
    settings->save();
    settings->load();
    MainWindow::initializeApplicationStyle();
    QTRY_COMPARE(QGuiApplication::styleHints()->colorScheme(), Qt::ColorScheme::Dark);
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* menu = window.findChild<QActionGroup*>(QStringLiteral("SystemColorModeActions"));
    auto* dock = window.findChild<QDockWidget*>(QStringLiteral("ConstantsDock"));
    auto* status = window.findChild<QStatusBar*>();
    QVERIFY(menu);
    QVERIFY(dock);
    QVERIFY(status);
    const auto baseStyleName = []() {
        QStyle* style = QApplication::style();
        while (auto* proxy = qobject_cast<QProxyStyle*>(style))
            style = proxy->baseStyle();
        return style->objectName().toLower();
    };
    // Qt keeps the Vista style light, so SpeedCrunch uses Fusion in dark mode.
    QCOMPARE(baseStyleName() == QLatin1String("windowsvista"), false);
    for (int mode : {1, 2, 0}) {
        const Qt::ColorScheme expected = mode == 1 ? Qt::ColorScheme::Light
            : mode == 2 ? Qt::ColorScheme::Dark : systemScheme;
        for (QAction* action : menu->actions()) {
            if (action->data().toInt() == mode)
                action->trigger();
        }
        QTRY_COMPARE(QGuiApplication::styleHints()->colorScheme(), expected);
        QTRY_COMPARE(dock->palette().color(QPalette::Window).rgba(),
                     MenuStyle::systemPalette(dock).color(QPalette::Window).rgba());
        QTRY_COMPARE(status->palette().color(QPalette::Window).rgba(),
                     MenuStyle::systemPalette(status).color(QPalette::Window).rgba());
        QTRY_COMPARE(QApplication::palette().color(QPalette::Window).lightness() < 128,
                     expected == Qt::ColorScheme::Dark);
    }
    // Resetting settings must also remove a live override in every window.
    menu->actions().at(2)->trigger();
    QTimer::singleShot(0, []() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::Yes)->click();
    });
    QVERIFY(QMetaObject::invokeMethod(&window, "resetAllSettings", Qt::DirectConnection));
    QCOMPARE(settings->systemColorMode, Settings::SystemColorModeFollowSystem);
    QTRY_COMPARE(QGuiApplication::styleHints()->colorScheme(), systemScheme);
#else
    QTest::qSkip("Requires Qt 6.8 or newer", __FILE__, __LINE__);
#endif
}

void TestSettingsUi::system_color_mode_refreshes_controls_without_platform_notifications()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    class SuppressAppearanceNotifications : public QObject {
        bool eventFilter(QObject* object, QEvent* event) override
        {
            return qobject_cast<MainWindow*>(object)
                && (event->type() == QEvent::ApplicationPaletteChange
                    || event->type() == QEvent::ThemeChange);
        }
    } suppress;
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    const QPalette originalPalette = QApplication::palette();
    const auto restoreAppearance = qScopeGuard([settings, originalPalette]() {
        settings->systemColorMode = Settings::SystemColorModeFollowSystem;
        MainWindow::initializeApplicationStyle();
        QApplication::setPalette(originalPalette);
    });
    settings->dockAppearance = Settings::DockAppearanceSystem;
    settings->statusBarAppearance = Settings::StatusBarAppearanceSystem;
    settings->statusBarVisible = true;
    settings->constantsDockVisible = true;
    QPalette dark = originalPalette;
    dark.setColor(QPalette::Window, QColor("#202020"));
    dark.setColor(QPalette::WindowText, Qt::white);
    QApplication::setPalette(dark);
    MainWindow first(false);
    MainWindow second(false);
    first.show();
    second.show();
    QVERIFY(QTest::qWaitForWindowExposed(&first));
    QVERIFY(QTest::qWaitForWindowExposed(&second));
    QCoreApplication::processEvents();
    qApp->installEventFilter(&suppress);
    const auto removeFilter = qScopeGuard([&suppress]() { qApp->removeEventFilter(&suppress); });

    for (int mode : {1, 2, 0}) {
        const QColor background = mode == 1 ? QColor("#eeeeee") : QColor("#202020");
        QPalette source = originalPalette;
        source.setColor(QPalette::Window, background);
        source.setColor(QPalette::WindowText, mode == 1 ? Qt::black : Qt::white);
        QApplication::setPalette(source);
        QCoreApplication::processEvents();
        auto* menu = first.findChild<QActionGroup*>(QStringLiteral("SystemColorModeActions"));
        QVERIFY(menu);
        for (QAction* action : menu->actions()) {
            if (action->data().toInt() == mode)
                action->trigger();
        }
        QCOMPARE(int(settings->systemColorMode), mode);
        for (MainWindow* window : {&first, &second}) {
            auto* dock = window->findChild<QDockWidget*>(QStringLiteral("ConstantsDock"));
            auto* status = window->findChild<QStatusBar*>();
            QVERIFY(dock);
            QVERIFY(status);
            QTRY_COMPARE(dock->palette().color(QPalette::Window).rgba(), background.rgba());
            QTRY_COMPARE(status->palette().color(QPalette::Window).rgba(), background.rgba());
        }
    }
#else
    QTest::qSkip("Requires Qt 6.8 or newer", __FILE__, __LINE__);
#endif
}

void TestSettingsUi::system_color_mode_replaces_stale_fusion_palette_and_releases_override()
{
    QtMenuPaletteGuard paletteSource;
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    class ModeStyle : public QProxyStyle {
    public:
        ModeStyle() : QProxyStyle(QStringLiteral("Fusion")) {}
        QPalette standardPalette() const override
        {
            QPalette palette = QProxyStyle::standardPalette();
            const bool dark = Settings::instance()->systemColorMode != Settings::SystemColorModeLight;
            palette.setColor(QPalette::Window, dark ? QColor("#202020") : QColor("#eeeeee"));
            palette.setColor(QPalette::WindowText, dark ? Qt::white : Qt::black);
            return palette;
        }
    };
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    QStyle* originalStyle = QApplication::style();
    const QPalette originalPalette = QApplication::palette();
    originalStyle->setParent(nullptr);
    QApplication::setStyle(new ModeStyle);
    const auto restoreAppearance = qScopeGuard([settings, originalStyle, originalPalette]() {
        settings->systemColorMode = Settings::SystemColorModeFollowSystem;
        MenuStyle::refresh();
        QApplication::setStyle(originalStyle);
        QApplication::setPalette(originalPalette);
    });
    QPalette desktop = originalPalette;
    desktop.setColor(QPalette::Window, QColor("#202020"));
    desktop.setColor(QPalette::WindowText, Qt::white);
    QApplication::setPalette(desktop);
    settings->menuAppearance = Settings::MenuAppearanceSystem;
    settings->dockAppearance = Settings::DockAppearanceSystem;
    settings->statusBarAppearance = Settings::StatusBarAppearanceSystem;
    settings->statusBarVisible = true;
    settings->constantsDockVisible = true;
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* menu = window.findChild<QActionGroup*>(QStringLiteral("SystemColorModeActions"));
    QMenu* viewMenu = menuWithTitle(window.menuBar(), QStringLiteral("&View"));
    auto* dock = window.findChild<QDockWidget*>(QStringLiteral("ConstantsDock"));
    auto* status = window.findChild<QStatusBar*>();
    QVERIFY(menu);
    QVERIFY(viewMenu);
    QVERIFY(dock);
    QVERIFY(status);
    auto* editor = window.findChild<Editor*>();
    auto* display = window.findChild<ResultDisplay*>();
    QVERIFY(editor);
    QVERIFY(display);
    const QColor editorBackground = editor->palette().color(QPalette::Base);
    const QColor displayBackground = display->palette().color(QPalette::Base);
    for (int mode : {1, 2, 1, 0}) {
        // Emulate GTK's stale cached palette while Fusion can generate the new mode.
        for (QAction* action : menu->actions()) {
            if (action->data().toInt() == mode)
                action->trigger();
        }
        const QColor expected = mode == 1 ? QColor("#eeeeee") : QColor("#202020");
        QTRY_COMPARE(QApplication::palette().color(QPalette::Window), expected);
        QTRY_COMPARE(viewMenu->palette().color(QPalette::Window), expected);
        QTRY_COMPARE(dock->palette().color(QPalette::Window), expected);
        QTRY_COMPARE(status->palette().color(QPalette::Window), expected);
        QCOMPARE(editor->palette().color(QPalette::Base), editorBackground);
        QCOMPARE(display->palette().color(QPalette::Base), displayBackground);
        QVERIFY(appDiagnosticsReport(QString()).contains(
            QStringLiteral("Application colors (background / text): ") + expected.name()
            + QStringLiteral(" / ") + QApplication::palette().color(QPalette::WindowText).name()));
    }
    QCOMPARE(QApplication::palette().resolveMask(), desktop.resolveMask());
    desktop.setColor(QPalette::Window, QColor("#eeeeee"));
    desktop.setColor(QPalette::WindowText, Qt::black);
    QApplication::setPalette(desktop);
    QTRY_COMPARE(dock->palette().color(QPalette::Window), QColor("#eeeeee"));
    QTRY_COMPARE(status->palette().color(QPalette::Window), QColor("#eeeeee"));
#else
    QTest::qSkip("Requires Qt 6.8 or newer", __FILE__, __LINE__);
#endif
}

void TestSettingsUi::ui_font_covers_language_script_on_windows()
{
#ifndef Q_OS_WIN
    QSKIP("Only Windows replaces the UI font for the language.", );
#else
    const QString family = QStringLiteral("Microsoft JhengHei UI");
    if (!QFontDatabase::hasFamily(family))
        QSKIP("Microsoft JhengHei UI is not installed.", );
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    const QString oldLanguage = settings->language;
    const QFont systemFont = QApplication::font();
    const QFont systemMenuFont = QApplication::font("QMenu");
    const QFont systemMenuBarFont = QApplication::font("QMenuBar");
    const QFont systemToolTipFont = QApplication::font("QTipLabel");
    settings->language = QStringLiteral("zh_TW");
    const auto restoreLanguage = qScopeGuard([settings, oldLanguage]() {
        settings->language = oldLanguage;
        UiLanguageFont::apply(oldLanguage);
    });

    // Segoe UI has no Chinese letters, and finding a fallback font for them
    // makes Qt open every installed font file.
    MainWindow window(false);
    QCOMPARE(QApplication::font().family(), family);
    QCOMPARE(QApplication::font().pointSizeF(), systemFont.pointSizeF());
    QCOMPARE(QApplication::font("QMenu").family(), family);
    QCOMPARE(QApplication::font("QMenu").pointSizeF(), systemMenuFont.pointSizeF());
    QCOMPARE(QApplication::font("QTipLabel").family(), family);
    // The window exists before the font changes. The menu bar must not
    // inherit its previous font, which Qt would only update later.
    QCOMPARE(window.menuBar()->font().family(), family);

    settings->language = QStringLiteral("en_US");
    emit window.languageChanged();
    QCOMPARE(QApplication::font(), systemFont);
    QCOMPARE(QApplication::font("QMenu"), systemMenuFont);
    QCOMPARE(QApplication::font("QMenuBar"), systemMenuBarFont);
    QCOMPARE(QApplication::font("QTipLabel"), systemToolTipFont);
    QCOMPARE(window.menuBar()->font().family(), systemMenuBarFont.family());

    // Widgets that already exist follow a later change too, including the
    // menu bar with its theme style sheet.
    settings->language = QStringLiteral("zh_TW");
    emit window.languageChanged();
    QCOMPARE(window.menuBar()->font().family(), family);
#endif
}

void TestSettingsUi::autocomplete_matches_function_descriptions_in_active_language()
{
    MainWindowStateGuard guard;
    guard.settings->language = QStringLiteral("en_US");
    guard.settings->functionsDockVisible = false;
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(!window.findChild<QWidget*>(QStringLiteral("FunctionsDock")));

    auto* editor = window.findChild<Editor*>();
    QVERIFY(editor);
    const QString fragment = QStringLiteral("quadra");
    const QString translatedChoice = QStringLiteral("sqrt:Raiz quadrada");
    QVERIFY(editor->matchFragment(QStringLiteral("root")).contains(QStringLiteral("sqrt:Square Root")));
    QVERIFY(!editor->matchFragment(fragment).contains(translatedChoice));

    guard.settings->language = QStringLiteral("pt_PT");
    emit window.languageChanged();
    QVERIFY(editor->matchFragment(fragment).contains(translatedChoice));
    QVERIFY(!editor->matchFragment(QStringLiteral("q")).contains(translatedChoice));
    QVERIFY(!editor->matchFragment(QStringLiteral("aiz")).contains(translatedChoice));
    QVERIFY(!editor->matchFragment(QStringLiteral("root")).contains(QStringLiteral("sqrt:Square Root")));

    const QString variable = QStringLiteral("zzquadra_probe");
    editor->evaluator()->setVariable(variable, Quantity(1));
    editor->setFocus();
    editor->setText(fragment);
    editor->setCursorPosition(fragment.size());
    QVERIFY(QMetaObject::invokeMethod(editor, "triggerAutoComplete", Qt::DirectConnection));
    auto* popup = editor->findChild<QTreeWidget*>(QStringLiteral("editorCompletionPopup"));
    QVERIFY(popup);
    QTRY_VERIFY(popup->isVisible());
    QVERIFY(popup->currentItem());
    QCOMPARE(popup->currentItem()->text(1), variable);
    const auto suggestions = popup->findItems(QStringLiteral("sqrt"), Qt::MatchExactly, 1);
    QCOMPARE(suggestions.size(), 1);
    popup->setCurrentItem(suggestions.constFirst());
    QTest::keyClick(editor, Qt::Key_Tab);
    QCOMPARE(editor->text(), QStringLiteral("sqrt()"));
    QCOMPARE(editor->textCursor().position(), 5);

    guard.settings->language = QStringLiteral("en_US");
    emit window.languageChanged();
    QVERIFY(editor->matchFragment(QStringLiteral("root")).contains(QStringLiteral("sqrt:Square Root")));
    QVERIFY(!editor->matchFragment(fragment).contains(translatedChoice));
}

void TestSettingsUi::trailing_zeroes_formatting_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<char>("notation");
    QTest::addColumn<int>("precision");
    QTest::addColumn<QString>("padded");
    QTest::addColumn<QString>("trimmed");
    auto row = [](const char* name, const char* expression, char notation, int precision,
                  const char* padded, const char* trimmed) {
        QTest::newRow(name) << QString::fromUtf8(expression) << notation << precision
                           << QString::fromUtf8(padded) << QString::fromUtf8(trimmed);
    };
    row("fixed", "3.14", 'f', 3, "3.140", "3.14");
    row("integer", "1200", 'f', 3, "1200.000", "1200");
    row("negative", "-3.14", 'f', 3, "-3.140", "-3.14");
    row("zero", "0", 'f', 3, "0", "0");
    row("round-to-zero", "0.0001", 'f', 3, "0.000", "0");
    row("rounding-carry", "1.9999", 'f', 3, "2.000", "2");
    row("keep-fractional-zeroes", "1.2003", 'f', 3, "1.200", "1.2");
    row("keep-internal-zeroes", "1.203", 'f', 3, "1.203", "1.203");
    row("zero-precision", "12.3", 'f', 0, "12", "12");
    row("automatic-precision", "3.14", 'f', -1, "3.14", "3.14");
    row("general", "3.14", 'g', 3, "3.140", "3.14");
    row("scientific", "1200", 'e', 3, "1.200e3", "1.2e3");
    row("scientific-negative-exponent", "0.0012", 'e', 3, "1.200e-3", "1.2e-3");
    row("scientific-exponent-zeroes", "1e20", 'e', 3, "1.000e20", "1e20");
    row("engineering", "1200", 'n', 3, "1.200e3", "1.2e3");
    row("engineering-integer", "100000", 'n', 2, "100.e3", "100e3");
    row("binary", "1.5", 'b', 4, "0b1.1000", "0b1.1");
    row("octal", "1.5", 'o', 4, "0o1.4000", "0o1.4");
    row("hexadecimal", "1.625", 'h', 4, "0x1.A000", "0x1.A");
    row("complex", "1.5+2.25j", 'f', 3, "1.500+2.250j", "1.5+2.25j");
    row("unit", "1.5[m]", 'f', 3, "1.500[m]", "1.5[m]");
    row("list", "{1.5; 20}", 'f', 3, "{1.500; 20.000}", "{1.5; 20}");
    row("rational", "1/2", 'r', 3, "1 / 2", "1 / 2");
    row("sexagesimal", "1.5[s]", 's', 3, "0:00:01.500", "0:00:01.5");
}

void TestSettingsUi::trailing_zeroes_formatting()
{
    QFETCH(QString, expression);
    QFETCH(char, notation);
    QFETCH(int, precision);
    QFETCH(QString, padded);
    QFETCH(QString, trimmed);
    Settings* settings = Settings::instance();
    settings->imaginaryUnit = 'j';
    settings->numberFormatStyle = Settings::NumberFormatNoGroupingDot;
    settings->applyNumberFormatStyle();
    DMath::complexMode = true;
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    evaluator.setExpression(expression);
    const Quantity value = evaluator.eval();
    QVERIFY2(evaluator.error().isEmpty(), qPrintable(evaluator.error()));
    auto formatted = [&]() {
        return NumberFormatter::format(value, notation, precision, true, ComplexForm::Rectangular)
            .replace(QChar(0x2212), QLatin1Char('-'));
    };
    QCOMPARE(formatted(), padded);
    settings->removeTrailingZeroes = true;
    QCOMPARE(formatted(), trimmed);
    settings->numberFormatStyle = Settings::NumberFormatNoGroupingComma;
    settings->applyNumberFormatStyle();
    QCOMPARE(formatted(), QString(trimmed).replace(QLatin1Char('.'), QLatin1Char(',')));
    // The setting affects presentation, including per-line precision overrides.
    settings->numberFormatStyle = Settings::NumberFormatNoGroupingDot;
    settings->applyNumberFormatStyle();
    settings->resultFormat = notation;
    settings->resultPrecision = precision;
    QCOMPARE(NumberFormatter::format(value).replace(QChar(0x2212), QLatin1Char('-')), trimmed);
    settings->removeTrailingZeroes = false;
    QCOMPARE(formatted(), padded);
}

void TestSettingsUi::trailing_zeroes_setting_survives_reload()
{
    Settings* settings = Settings::instance();
    QVERIFY(!settings->removeTrailingZeroes);
    for (bool enabled : {true, false}) {
        settings->removeTrailingZeroes = enabled;
        settings->save();
        settings->removeTrailingZeroes = !enabled;
        settings->load();
        QCOMPARE(settings->removeTrailingZeroes, enabled);
    }
}

void TestSettingsUi::trailing_zeroes_action_updates_windows_and_keeps_history()
{
    Settings::instance()->resultFormat = 'f';
    Settings::instance()->resultPrecision = 3;
    QList<QString> previews;
    MainWindow first(false);
    MainWindow second(false);
    QVERIFY(QMetaObject::invokeMethod(&first, "splitActivePaneRight"));
    QAction* action = first.findChild<QAction*>(QStringLiteral("RemoveTrailingZeroesAction"));
    QAction* secondAction = second.findChild<QAction*>(QStringLiteral("RemoveTrailingZeroesAction"));
    QVERIFY(action);
    QVERIFY(secondAction);
    QVERIFY(!action->isChecked());
    ResultDisplay* display = first.findChild<ResultDisplay*>();
    QVERIFY(display);
    Editor* historyEditor = editorForDisplay(display);
    QVERIFY(historyEditor);
    historyEditor->setText(QStringLiteral("3.14"));
    QVERIFY(QMetaObject::invokeMethod(&first, "evaluateEditorExpression"));
    const QString history = display->toPlainText();
    QVERIFY(history.contains(QStringLiteral("3.140")));

    const QList<Editor*> editors = first.findChildren<Editor*>() + second.findChildren<Editor*>();
    for (Editor* editor : editors) {
        editor->setAutoCalcEnabled(true);
        editor->setText(QStringLiteral("1+0.5"));
        connect(editor, &Editor::autoCalcMessageAvailable, &first,
                [&previews](const QString& text) { previews.append(text); });
    }
    action->trigger();
    QVERIFY(Settings::instance()->removeTrailingZeroes);
    QVERIFY(secondAction->isChecked());
    QTRY_VERIFY(previews.size() >= editors.size());
    for (const QString& preview : previews) {
        QVERIFY2(preview.contains(QStringLiteral("1.5")), qPrintable(preview));
        QVERIFY2(!preview.contains(QStringLiteral("1.500")), qPrintable(preview));
    }
    // The history keeps the lines that it was saved with.
    QCOMPARE(display->toPlainText(), history);
    MainWindow third(false);
    QAction* thirdAction = third.findChild<QAction*>(QStringLiteral("RemoveTrailingZeroesAction"));
    QVERIFY(thirdAction);
    QVERIFY(thirdAction->isChecked());
    secondAction->trigger();
    QVERIFY(!action->isChecked());
    QVERIFY(!thirdAction->isChecked());
    action->trigger();
    QTimer::singleShot(0, &first, []() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::Yes)->click();
    });
    QVERIFY(QMetaObject::invokeMethod(&first, "resetAllSettings"));
    QVERIFY(!Settings::instance()->removeTrailingZeroes);
    QVERIFY(!action->isChecked());
    QVERIFY(!secondAction->isChecked());
    QVERIFY(!thirdAction->isChecked());
    QCOMPARE(display->toPlainText(), history);
}

void TestSettingsUi::initTestCase()
{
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

void TestSettingsUi::settings_reset_restores_dock_column_orders()
{
    MainWindow first(false);
    MainWindow second(false);
    QList<QHeaderView*> headers;
    for (MainWindow* window : {&first, &second}) {
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        for (const char* setter : {"setConstantsDockVisible", "setFunctionsDockVisible",
                                  "setVariablesDockVisible", "setUserFunctionsDockVisible",
                                  "setUserUnitsDockVisible"}) {
            QVERIFY(QMetaObject::invokeMethod(window, setter, Qt::DirectConnection,
                                             Q_ARG(bool, true), Q_ARG(bool, false)));
        }
        for (QDockWidget* dock : window->findChildren<QDockWidget*>()) {
            QTreeWidget* table = dock->findChild<QTreeWidget*>();
            if (!table)
                continue;
            QHeaderView* header = table->header();
            header->moveSection(header->count() - 1, 0);
            headers.append(header);
        }
    }
    QCOMPARE(headers.size(), 10);
    QTimer::singleShot(0, &first, []() {
        auto* confirmation = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(confirmation);
        confirmation->button(QMessageBox::Yes)->click();
    });
    QVERIFY(QMetaObject::invokeMethod(&first, "resetAllSettings", Qt::DirectConnection));
    for (QHeaderView* header : headers) {
        for (int visual = 0; visual < header->count(); ++visual)
            QCOMPARE(header->logicalIndex(visual), visual);
    }
    Settings::instance()->load();
    QVERIFY(Settings::instance()->dockColumnOrdersJson.isEmpty());
    const QJsonArray windows = QJsonDocument::fromJson(Settings::instance()->sessionLayoutJson.toUtf8())
                                  .object().value(QStringLiteral("windows")).toArray();
    QCOMPARE(windows.size(), 2);
    for (const QJsonValue& window : windows) {
        const QJsonObject orders = window.toObject().value(QStringLiteral("dockColumnOrders")).toObject();
        QCOMPARE(orders.size(), 5);
        for (auto it = orders.begin(); it != orders.end(); ++it) {
            const QJsonArray order = it.value().toArray();
            for (int visual = 0; visual < order.size(); ++visual)
                QCOMPARE(order.at(visual).toInt(-1), visual);
        }
    }
}

// About leaves the commit line out when the build has no commit.
static QString expectedAboutCommitLine()
{
    if (QLatin1String(SPEEDCRUNCH_SOURCE_REVISION) == QLatin1String("unknown"))
        return QString();
    QString line = QStringLiteral("(" SPEEDCRUNCH_SOURCE_REVISION_SHORT ")");
    if (QLatin1String(SPEEDCRUNCH_SOURCE_STATE) == QLatin1String("dirty"))
        line += QStringLiteral(" (dirty)");
    return line;
}

static QStringList aboutBuildLines(const AboutBox& dialog)
{
    const auto* header = dialog.findChild<QWidget*>(QStringLiteral("AboutBuildInfo"));
    QStringList lines;
    if (header) {
        for (int i = 0; i < header->layout()->count(); ++i) {
            const auto* label = qobject_cast<QLabel*>(header->layout()->itemAt(i)->widget());
            if (label)
                lines.append(label->text());
        }
    }
    return lines;
}

void TestSettingsUi::about_box_shows_version_commit_qt_and_os_in_order()
{
    AboutBox dialog;
    QString applicationVersion = QStringLiteral("SpeedCrunch " SPEEDCRUNCH_VERSION);
#ifdef SPEEDCRUNCH_PORTABLE
    applicationVersion += QStringLiteral(" Portable");
#endif
#ifdef SPEEDCRUNCH_MICROSOFT_STORE
    applicationVersion += QStringLiteral(" (Microsoft Store)");
#endif
    QStringList expected{applicationVersion};
    const QString commitLine = expectedAboutCommitLine();
    if (!commitLine.isEmpty())
        expected << commitLine;
    const QString osName = QSysInfo::prettyProductName()
        .remove(QLatin1Char('(')).remove(QLatin1Char(')'));
    expected << QStringLiteral("Qt " QT_VERSION_STR) << osName;
    QCOMPARE(aboutBuildLines(dialog), expected);
}

void TestSettingsUi::about_box_identifies_source_commit()
{
    AboutBox dialog;
    const QStringList lines = aboutBuildLines(dialog);
    QVERIFY(!lines.isEmpty());
    const QString text = lines.join(QLatin1Char('\n'));
    const QString commitLine = expectedAboutCommitLine();
    if (commitLine.isEmpty())
        QVERIFY(!text.contains(QStringLiteral("(unknown)")));
    else
        QVERIFY(lines.contains(commitLine));
    QVERIFY(!text.contains(QStringLiteral("Commit: ")));
    QVERIFY(!text.contains(QStringLiteral(SPEEDCRUNCH_VERSION "-dev")));
}

void TestSettingsUi::about_box_keeps_credit_columns_and_scrolls_with_keyboard()
{
    AboutBox dialog;
    QFont font = dialog.font();
    font.setPixelSize(13);
    dialog.setFont(font);
    auto* scrollArea = dialog.findChild<QScrollArea*>(QStringLiteral("AboutContributors"));
    auto* header = dialog.findChild<QWidget*>(QStringLiteral("AboutBuildInfo"));
    auto* buttons = dialog.findChild<QDialogButtonBox*>();
    QVERIFY(scrollArea);
    QVERIFY(header);
    QVERIFY(buttons);
    const auto labels = scrollArea->findChildren<QLabel*>();
    const auto credit = [&labels](const QString& name) -> QLabel* {
        for (QLabel* label : labels) {
            if (label->text() == name)
                return label;
        }
        return nullptr;
    };
    const auto* first = credit(QStringLiteral("Alan Birtles"));
    const auto* second = credit(QStringLiteral("Alan Davies"));
    const auto* third = credit(QStringLiteral("Alejandro Villarreal"));
    const auto* last = credit(QStringLiteral("1100101"));
    QVERIFY(first && second && third && last);
    const auto position = [scrollArea](const QLabel* label) {
        return label->mapTo(scrollArea->widget(), QPoint());
    };
    const auto* helder = credit(QStringLiteral("Helder Correia"));
    const auto* helderYears = credit(QStringLiteral("2007-2026 (v0.8+)"));
    const auto* ariya = credit(QStringLiteral("Ariya Hidayat"));
    const auto* ariyaYears = credit(QStringLiteral("2004–2011 (v0.1-0.6)"));
    const auto* friendsHeading = credit(QStringLiteral("Friends"));
    const auto* coreHeading = credit(QStringLiteral("Core contributors"));
    QVERIFY(helder && helderYears && ariya && ariyaYears && friendsHeading && coreHeading);
    const auto labelRect = [&position](const QLabel* label) {
        return QRect(position(label), label->size());
    };
    const auto* felix = credit(QStringLiteral("Felix Krull"));
    const auto* felixYears = credit(QStringLiteral("2014–2023"));
    const auto* hadrien = credit(QStringLiteral("Hadrien Theveneau"));
    const auto* hadrienYears = credit(QStringLiteral("2015–2020"));
    const auto* alessandro = credit(QStringLiteral("Alessandro Portale"));
    const auto* alessandroYears = credit(QStringLiteral("2008–2014"));
    QVERIFY(felix && felixYears && hadrien && hadrienYears && alessandro && alessandroYears);

    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    for (const int width : {dialog.width(), 360, 840}) {
        dialog.resize(width, dialog.height());
        QTRY_COMPARE(scrollArea->widget()->width(), scrollArea->viewport()->width());
        QCOMPARE(position(first).y(), position(second).y());
        QCOMPARE(position(second).y(), position(third).y());
        QVERIFY(position(first).x() < position(second).x());
        QVERIFY(position(second).x() < position(third).x());
        QCOMPARE(position(felix).y(), position(hadrienYears).y());
        QVERIFY(position(felix).x() < position(felixYears).x());
        QVERIFY(position(felixYears).x() < position(hadrien).x());
        QVERIFY(position(hadrien).x() < position(hadrienYears).x());
        const int center = scrollArea->widget()->rect().center().x();
        QVERIFY(qAbs(labelRect(helder).united(labelRect(helderYears)).center().x() - center) <= 1);
        QVERIFY(qAbs(labelRect(ariya).united(labelRect(ariyaYears)).center().x() - center) <= 1);
        QVERIFY(qAbs(labelRect(coreHeading).center().x() - center) <= 1);
        QVERIFY(qAbs(labelRect(friendsHeading).center().x() - center) <= 1);
        for (const QLabel* label : labels)
            QVERIFY2(label->width() >= label->sizeHint().width(), qPrintable(label->text()));
        QCOMPARE(position(felix).x(), position(alessandro).x());
        QCOMPARE(position(felixYears).x(), position(alessandroYears).x());
        QCOMPARE(scrollArea->horizontalScrollBar()->maximum(), 0);
    }

    const QRect headerGeometry = header->geometry();
    const QRect buttonsGeometry = buttons->geometry();
    auto* scrollBar = scrollArea->verticalScrollBar();
    QVERIFY(scrollBar->maximum() > 0);
    QTest::keyClick(scrollArea, Qt::Key_PageDown);
    QTRY_VERIFY(scrollBar->value() > 0);
    QTest::keyClick(scrollArea, Qt::Key_End);
    QTRY_COMPARE(scrollBar->value(), scrollBar->maximum());
    QVERIFY(scrollArea->viewport()->rect().contains(
        QRect(last->mapTo(scrollArea->viewport(), QPoint()), last->size())));
    QCOMPARE(header->geometry(), headerGeometry);
    QCOMPARE(buttons->geometry(), buttonsGeometry);
    QTest::keyClick(scrollArea, Qt::Key_Home);
    QCOMPARE(scrollBar->value(), 0);
    QTest::keyClick(scrollArea, Qt::Key_Escape);
    QTRY_VERIFY(!dialog.isVisible());
}

void TestSettingsUi::diagnostics_identifies_source_commit()
{
    const QString report = appDiagnosticsReport(QString());
    const QStringList lines = report.split(QLatin1Char('\n'));
    QVERIFY(lines.contains(QStringLiteral("Source commit: " SPEEDCRUNCH_SOURCE_REVISION)));
    QVERIFY(lines.contains(QStringLiteral("Source tree: " SPEEDCRUNCH_SOURCE_STATE)));
    QVERIFY(!lines.first().contains(QStringLiteral("-dev")));
    const QString revision = QStringLiteral(SPEEDCRUNCH_SOURCE_REVISION);
    if (revision != QLatin1String("unknown")) {
        QCOMPARE(revision.size(), 40);
        QCOMPARE(revision.left(8), QStringLiteral(SPEEDCRUNCH_SOURCE_REVISION_SHORT));
    } else {
        QCOMPARE(QStringLiteral(SPEEDCRUNCH_SOURCE_REVISION_SHORT), QStringLiteral("unknown"));
    }
}

void TestSettingsUi::diagnostics_reports_opening_windows_angle_unit()
{
    MainWindow first(false);
    MainWindow second(false);
    QVERIFY(QMetaObject::invokeMethod(&first, "setAngleModeDegree", Qt::DirectConnection));
    QVERIFY(QMetaObject::invokeMethod(&second, "setAngleModeGradian", Qt::DirectConnection));

    const auto verifyReport = [](MainWindow& window, const QString& expectedLine) {
        QString report;
        QTimer::singleShot(0, &window, [&]() {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            if (const auto* text = dialog->findChild<QPlainTextEdit*>(QStringLiteral("DiagnosticsText")))
                report = text->toPlainText();
            dialog->reject();
        });
        QVERIFY(QMetaObject::invokeMethod(&window, "showDiagnosticsDialog", Qt::DirectConnection));
        QVERIFY2(report.split(QLatin1Char('\n')).contains(expectedLine), qPrintable(report));
    };

    verifyReport(first, QStringLiteral("Window angle unit: Degree"));
    verifyReport(second, QStringLiteral("Window angle unit: Gradian"));
}

void TestSettingsUi::diagnostics_reports_process_launch_and_fonts()
{
    const qint64 before = ProcessLaunch::elapsedNs();
    ProcessLaunch::recordMainEntry();
    const qint64 recorded = ProcessLaunch::mainEntryNs();
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
    QVERIFY(before >= 0);
    QVERIFY(recorded >= 0);
    // Linux counts the start time in clock ticks, so allow one tick of jitter.
    QVERIFY(recorded + 20000000 >= before);
#endif

    const QStringList lines = appDiagnosticsReport(QString()).split(QLatin1Char('\n'));
    const auto lineStartingWith = [&lines](const QString& prefix) {
        for (const QString& line : lines) {
            if (line.startsWith(prefix))
                return line.mid(prefix.size());
        }
        return QString();
    };
    const QString launch = lineStartingWith(QStringLiteral("Process launch to main(): "));
    if (recorded >= 0) {
        QVERIFY2(launch.endsWith(QStringLiteral(" ms")), qPrintable(launch));
        bool ok = false;
        launch.chopped(3).toDouble(&ok);
        QVERIFY(ok);
    } else {
        QCOMPARE(launch, QStringLiteral("unavailable"));
    }
    bool ok = false;
    const int families = lineStartingWith(QStringLiteral("Font families: ")).toInt(&ok);
    QVERIFY(ok);
    QCOMPARE(families, QFontDatabase::families().size());
#ifdef Q_OS_WIN
    const QString antialiasing = lineStartingWith(QStringLiteral("Font antialiasing: "));
    QVERIFY2(QStringList({QStringLiteral("default"), QStringLiteral("grayscale"), QStringLiteral("none")})
                 .contains(antialiasing),
             qPrintable(antialiasing));
    QVERIFY(!lineStartingWith(QStringLiteral("Font smoothing (system / at launch): ")).isEmpty());
#else
    QVERIFY(lineStartingWith(QStringLiteral("Font antialiasing: ")).isEmpty());
#endif
}

void TestSettingsUi::update_checks_follow_build_option()
{
    MainWindowStateGuard guard;
#ifndef SPEEDCRUNCH_ENABLE_UPDATE_CHECKS
    // A disabled build must work without the test-only launch-check bypass.
    qunsetenv("SPEEDCRUNCH_TEST_SKIP_UPDATE_CHECK");
#endif

    MainWindow window;
    QCoreApplication::processEvents();
    QVERIFY(QMetaObject::invokeMethod(&window, "retranslateText", Qt::DirectConnection));

    int checkerCount = 0;
    for (QObject* child : window.children()) {
        if (child->inherits("VersionCheck"))
            ++checkerCount;
    }

    QAction* updateAction = nullptr;
    const QString updateText = MainWindow::tr("Check for &Updates");
    for (QAction* action : window.findChildren<QAction*>()) {
        if (action->text() == updateText) {
            QVERIFY(!updateAction);
            updateAction = action;
        }
    }

#ifdef SPEEDCRUNCH_ENABLE_UPDATE_CHECKS
    QCOMPARE(checkerCount, 1);
    QVERIFY(updateAction);
    QVERIFY(updateAction->isEnabled());
    QVERIFY(window.metaObject()->indexOfSlot("checkForUpdates()") >= 0);
#else
    QCOMPARE(checkerCount, 0);
    QVERIFY(!updateAction);
    QCOMPARE(window.metaObject()->indexOfSlot("checkForUpdates()"), -1);
#endif
}

void TestSettingsUi::editing_input_digit_grouping_updates_all_open_editors()
{
    Settings::instance()->numberFormatStyle = Settings::NumberFormatThreeDigitSpaceDot;
    Settings::instance()->applyNumberFormatStyle();
    MainWindow first;
    MainWindow second;
    QAction* firstAction = first.findChild<QAction*>(QStringLiteral("InputDigitGroupingAction"));
    QAction* secondAction = second.findChild<QAction*>(QStringLiteral("InputDigitGroupingAction"));
    QVERIFY(firstAction);
    QVERIFY(secondAction);
    QVERIFY(firstAction->isCheckable());
    QVERIFY(firstAction->isChecked());
    QVERIFY(QMetaObject::invokeMethod(&first, "splitActivePaneRight", Qt::DirectConnection));
    const QList<Editor*> editors = first.findChildren<Editor*>() + second.findChildren<Editor*>();
    QVERIFY(editors.size() >= 3);
    for (Editor* editor : editors)
        editor->setText(QStringLiteral("1000"));
    for (bool enabled : {false, true}) {
        firstAction->trigger();
        QCOMPARE(Settings::instance()->inputDigitGrouping, enabled);
        QCOMPARE(secondAction->isChecked(), enabled);
        for (Editor* editor : editors) {
            bool hasGap = false;
            for (const auto& range : editor->document()->firstBlock().layout()->formats())
                hasGap |= range.format.hasProperty(SyntaxHighlighter::InputDigitSeparator);
            QCOMPARE(hasGap, enabled);
            QCOMPARE(editor->text(), QStringLiteral("1000"));
        }
    }
}

void TestSettingsUi::editing_automatic_input_adjustments_updates_all_open_editors()
{
    Settings::instance()->numberFormatStyle = Settings::NumberFormatThreeDigitSpaceDot;
    Settings::instance()->applyNumberFormatStyle();
    MainWindow first;
    MainWindow second;
    QAction* firstAction = first.findChild<QAction*>(QStringLiteral("AutomaticInputAdjustmentsAction"));
    QAction* secondAction = second.findChild<QAction*>(QStringLiteral("AutomaticInputAdjustmentsAction"));
    QVERIFY(firstAction);
    QVERIFY(secondAction);
    QVERIFY(firstAction->isCheckable());
    QVERIFY(firstAction->isChecked());
    QVERIFY(QMetaObject::invokeMethod(&first, "splitActivePaneRight", Qt::DirectConnection));
    const QList<Editor*> editors = first.findChildren<Editor*>() + second.findChildren<Editor*>();
    QVERIFY(editors.size() >= 3);
    for (Editor* editor : editors) {
        editor->setAutoCompletionEnabled(false);
        editor->setText(QStringLiteral("1000"));
        editor->setCursorPosition(4);
    }
    firstAction->trigger();
    QVERIFY(!Settings::instance()->automaticInputAdjustments);
    QVERIFY(!secondAction->isChecked());
    for (Editor* editor : editors) {
        QCOMPARE(editor->text(), QStringLiteral("1000"));
        QCOMPARE(editor->cursorPosition(), 4);
        bool hasSeparator = false;
        for (const auto& range : editor->document()->firstBlock().layout()->formats())
            hasSeparator |= range.format.hasProperty(SyntaxHighlighter::InputDigitSeparator);
        QVERIFY(hasSeparator);
        QTest::keyClicks(editor, "+2^3@");
        QCOMPARE(editor->text(), QStringLiteral("1000+2^3@"));
    }
    QVERIFY(QMetaObject::invokeMethod(&first, "splitActivePaneDown", Qt::DirectConnection));
    MainWindow third;
    QVERIFY(!third.findChild<QAction*>(QStringLiteral("AutomaticInputAdjustmentsAction"))->isChecked());
    for (MainWindow* window : {&first, &second, &third}) {
        for (Editor* editor : window->findChildren<Editor*>()) {
            editor->clear();
            QTest::keyClicks(editor, "2^3");
            QCOMPARE(editor->text(), QStringLiteral("2^3"));
        }
    }
    secondAction->trigger();
    QVERIFY(Settings::instance()->automaticInputAdjustments);
    for (MainWindow* window : {&first, &second, &third}) {
        QVERIFY(window->findChild<QAction*>(QStringLiteral("AutomaticInputAdjustmentsAction"))->isChecked());
        for (Editor* editor : window->findChildren<Editor*>()) {
            QCOMPARE(editor->text(), QStringLiteral("2^3"));
            editor->clear();
            QTest::keyClicks(editor, "2^3");
            QCOMPARE(editor->text(), QString::fromUtf8("2³"));
        }
    }
    firstAction->trigger();
    QAction* resetAction = first.findChild<QAction*>(QStringLiteral("ResetAllSettingsAction"));
    QVERIFY(resetAction);
    QTimer::singleShot(0, &first, []() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::Yes)->click();
    });
    resetAction->trigger();
    QVERIFY(Settings::instance()->automaticInputAdjustments);
    for (MainWindow* window : {&first, &second, &third})
        QVERIFY(window->findChild<QAction*>(QStringLiteral("AutomaticInputAdjustmentsAction"))->isChecked());
}

void TestSettingsUi::automatic_input_adjustments_space_operators_after_auto_ans_data()
{
    QTest::addColumn<QString>("key");
    QTest::addColumn<QString>("spacedOperator");
    QTest::addColumn<int>("result");
    QTest::addColumn<bool>("useInputMethod");

    const QString plus = MathDsl::buildWrappedToken(MathDsl::AddOp, MathDsl::AddWrap);
    QTest::newRow("plus") << QStringLiteral("+") << plus << 12 << false;
    QTest::newRow("plus-ime") << QStringLiteral("+") << plus << 12 << true;
    QTest::newRow("minus") << QStringLiteral("-")
        << MathDsl::buildWrappedToken(MathDsl::SubOp, MathDsl::SubWrapSp) << 8 << false;
    QTest::newRow("times") << QStringLiteral("*")
        << MathDsl::buildWrappedToken(MathDsl::MulCrossOp, MathDsl::MulCrossWrapSp) << 20 << false;
    QTest::newRow("divide") << QStringLiteral("/")
        << MathDsl::buildWrappedToken(MathDsl::DivOp, MathDsl::DivWrap) << 5 << false;
}

void TestSettingsUi::automatic_input_adjustments_space_operators_after_auto_ans()
{
    QFETCH(QString, key);
    QFETCH(QString, spacedOperator);
    QFETCH(int, result);
    QFETCH(bool, useInputMethod);

    Settings* settings = Settings::instance();
    settings->automaticInputAdjustments = true;
    settings->autoAns = true;
    settings->leaveLastExpression = false;
    MainWindow window;
    Editor* editor = window.findChild<Editor*>();
    QVERIFY(editor);
    editor->setAutoCompletionEnabled(false);

    QTest::keyClicks(editor, "5+5");
    QTest::keyClick(editor, Qt::Key_Return);
    QVERIFY(editor->text().isEmpty());
    QCOMPARE(editor->evaluator()->getVariable(QStringLiteral("ans")).value(), Quantity(10));

    if (useInputMethod) {
        QInputMethodEvent event;
        event.setCommitString(key);
        QApplication::sendEvent(editor, &event);
    } else {
        QTest::keyClicks(editor, key);
    }
    QCOMPARE(editor->text(), QStringLiteral("ans") + spacedOperator);
    QCOMPARE(editor->cursorPosition(), editor->text().size());

    QTest::keyClick(editor, Qt::Key_2);
    QTest::keyClick(editor, Qt::Key_Return);
    QVERIFY2(editor->evaluator()->error().isEmpty(), qPrintable(editor->evaluator()->error()));
    QCOMPARE(editor->evaluator()->getVariable(QStringLiteral("ans")).value(), Quantity(result));
}

void TestSettingsUi::raw_input_preserves_auto_ans_setting_data()
{
    QTest::addColumn<bool>("autoAns");
    QTest::newRow("auto-ans-enabled") << true;
    QTest::newRow("auto-ans-disabled") << false;
}

void TestSettingsUi::raw_input_preserves_auto_ans_setting()
{
    QFETCH(bool, autoAns);
    Settings::instance()->automaticInputAdjustments = false;
    Settings::instance()->autoAns = autoAns;
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QCoreApplication::processEvents();
    Editor* editor = window.findChild<Editor*>();
    QVERIFY(editor);
    editor->setAutoCompletionEnabled(false);
    editor->setText(QStringLiteral("2+3"));
    QTest::keyClick(editor, Qt::Key_Return);
    QVERIFY(editor->evaluator()->getVariable(QStringLiteral("ans")).value() == Quantity(5));
    editor->clear();
    QTest::keyClicks(editor, "+2");
    const QString entered = QString(MathDsl::AddOp) + MathDsl::Dig2;
    QCOMPARE(editor->text(), autoAns ? QStringLiteral("ans") + entered : entered);
    editor->clear();
    QVERIFY(QMetaObject::invokeMethod(&window, "insertTextIntoEditor", Qt::DirectConnection,
                                     Q_ARG(QString, QStringLiteral("@**+"))));
    QCOMPARE(editor->text(), QStringLiteral("@**+"));
    editor->setText(QStringLiteral("2^3"));
    QCOMPARE(editor->text(), QStringLiteral("2^3"));
    editor->evaluate();
    QCOMPARE(editor->evaluator()->error(), QString());
    QCOMPARE(NumberFormatter::format(editor->evaluator()->getVariable(QStringLiteral("ans")).value()),
             QStringLiteral("8"));
}

void TestSettingsUi::raw_input_preserves_multiline_paste_evaluation_data()
{
    QTest::addColumn<bool>("rawInput");
    QTest::newRow("automatic-editing") << false;
    QTest::newRow("raw-input") << true;
}

void TestSettingsUi::raw_input_preserves_multiline_paste_evaluation()
{
    QFETCH(bool, rawInput);
    Settings::instance()->automaticInputAdjustments = !rawInput;
    Settings::instance()->leaveLastExpression = false;
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QCoreApplication::processEvents();
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(display);
    Editor* editor = editorForDisplay(display);
    QVERIFY(editor);
    editor->setAutoCompletionEnabled(false);
    editor->clear();
    const int previousCount = display->session()->historySize();
    QSignalSpy started(editor, &Editor::bulkEvaluationStarted);
    QSignalSpy finished(editor, &Editor::bulkEvaluationFinished);
    QSignalSpy evaluated(editor, &Editor::returnPressed);
    const QString previousClipboard = QApplication::clipboard()->text();
    const auto restoreClipboard = qScopeGuard([&]() {
        QApplication::clipboard()->setText(previousClipboard);
    });
    QApplication::clipboard()->setText(QStringLiteral("2+3\n\n4*5\n2^3\n"));
    editor->paste();
    QCOMPARE(started.count(), 1);
    QCOMPARE(finished.count(), 1);
    QCOMPARE(evaluated.count(), 3);
    QCOMPARE(display->session()->historySize(), previousCount + 3);
    const QStringList expectedResults {QStringLiteral("5"), QStringLiteral("20"), QStringLiteral("8")};
    for (int i = 0; i < expectedResults.size(); ++i) {
        const HistoryEntry entry = display->session()->historyEntryAt(previousCount + i);
        QCOMPARE(NumberFormatter::format(entry.result()), expectedResults.at(i));
    }
    QCOMPARE(NumberFormatter::format(editor->evaluator()->getVariable(QStringLiteral("ans")).value()),
             expectedResults.last());
    QVERIFY(editor->text().isEmpty());
}

void TestSettingsUi::editing_cursor_blinking_updates_all_open_editors()
{
    MainWindow first;
    MainWindow second;
    QAction* firstAction = first.findChild<QAction*>(QStringLiteral("CursorBlinkingAction"));
    QAction* secondAction = second.findChild<QAction*>(QStringLiteral("CursorBlinkingAction"));
    QVERIFY(firstAction);
    QVERIFY(secondAction);
    QVERIFY(firstAction->isCheckable());
    QVERIFY(firstAction->isChecked());
    QVERIFY(QMetaObject::invokeMethod(&first, "splitActivePaneRight", Qt::DirectConnection));
    const QList<Editor*> editors = first.findChildren<Editor*>() + second.findChildren<Editor*>();
    QVERIFY(editors.size() >= 3);
    for (Editor* editor : editors)
        editor->setText(QStringLiteral("123"));
    firstAction->trigger();
    QVERIFY(!Settings::instance()->cursorBlinking);
    QVERIFY(!secondAction->isChecked());
    for (Editor* editor : editors) {
        QVERIFY(!editor->isCursorBlinkingEnabled());
        QCOMPARE(editor->text(), QStringLiteral("123"));
    }

    // Panes and windows opened after the change inherit the saved choice.
    QVERIFY(QMetaObject::invokeMethod(&first, "splitActivePaneDown", Qt::DirectConnection));
    MainWindow third;
    QVERIFY(!third.findChild<QAction*>(QStringLiteral("CursorBlinkingAction"))->isChecked());
    for (MainWindow* window : {&first, &second, &third}) {
        for (Editor* editor : window->findChildren<Editor*>())
            QVERIFY(!editor->isCursorBlinkingEnabled());
    }
    secondAction->trigger();
    QVERIFY(Settings::instance()->cursorBlinking);
    for (MainWindow* window : {&first, &second, &third}) {
        QVERIFY(window->findChild<QAction*>(QStringLiteral("CursorBlinkingAction"))->isChecked());
        for (Editor* editor : window->findChildren<Editor*>())
            QVERIFY(editor->isCursorBlinkingEnabled());
    }
    firstAction->trigger();
    QAction* resetAction = first.findChild<QAction*>(QStringLiteral("ResetAllSettingsAction"));
    QVERIFY(resetAction);
    QTimer::singleShot(0, &first, []() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::Yes)->click();
    });
    resetAction->trigger();
    for (MainWindow* window : {&first, &second, &third}) {
        QVERIFY(window->findChild<QAction*>(QStringLiteral("CursorBlinkingAction"))->isChecked());
        for (Editor* editor : window->findChildren<Editor*>())
            QVERIFY(editor->isCursorBlinkingEnabled());
    }
}

void TestSettingsUi::editing_escape_clears_editor_is_shared_and_resets_to_off()
{
    MainWindow first;
    MainWindow second;
    QAction* action = first.findChild<QAction*>(QStringLiteral("EscapeClearsEditorAction"));
    QAction* secondAction = second.findChild<QAction*>(QStringLiteral("EscapeClearsEditorAction"));
    QVERIFY(action);
    QVERIFY(secondAction);
    QVERIFY(action->isCheckable());
    QVERIFY(!action->isChecked());
    QVERIFY(!Settings::instance()->escapeClearsEditor);
    Editor* editor = first.findChild<Editor*>();
    QVERIFY(editor);
    editor->setText(QStringLiteral("123"));
    action->trigger();
    QVERIFY(Settings::instance()->escapeClearsEditor);
    QVERIFY(secondAction->isChecked());
    QCOMPARE(editor->text(), QStringLiteral("123"));
    MainWindow third;
    QAction* thirdAction = third.findChild<QAction*>(QStringLiteral("EscapeClearsEditorAction"));
    QVERIFY(thirdAction);
    QVERIFY(thirdAction->isChecked());
    secondAction->trigger();
    QVERIFY(!action->isChecked());
    QVERIFY(!thirdAction->isChecked());
    thirdAction->trigger();

    QAction* reset = first.findChild<QAction*>(QStringLiteral("ResetAllSettingsAction"));
    QVERIFY(reset);
    QTimer::singleShot(0, &first, []() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::Yes)->click();
    });
    reset->trigger();
    QVERIFY(!Settings::instance()->escapeClearsEditor);
    QVERIFY(!action->isChecked());
    QVERIFY(!secondAction->isChecked());
    QVERIFY(!thirdAction->isChecked());
    QCOMPARE(editor->text(), QStringLiteral("123"));
}

void TestSettingsUi::inline_results_is_shared_and_resets_to_off()
{
    Settings* settings = Settings::instance();
    QVERIFY(!settings->inlineResults);
    MainWindow first;
    MainWindow second;
    QVERIFY(QMetaObject::invokeMethod(&first, "splitActivePaneRight", Qt::DirectConnection));
    QAction* action = first.findChild<QAction*>(QStringLiteral("InlineResultsAction"));
    QAction* secondAction = second.findChild<QAction*>(QStringLiteral("InlineResultsAction"));
    QVERIFY(action);
    QVERIFY(secondAction);
    QVERIFY(action->isCheckable());
    QVERIFY(!action->isChecked());
    QCOMPARE(action->text(), QStringLiteral("Show Results on O&ne Line"));
    const auto displays = [&first, &second]() {
        return first.findChildren<ResultDisplay*>() + second.findChildren<ResultDisplay*>();
    };
    QVERIFY(displays().size() >= 3);
    for (ResultDisplay* display : displays())
        QVERIFY(!display->hasInlineResults());

    Editor* editor = first.findChild<Editor*>();
    QVERIFY(editor);
    editor->setText(QStringLiteral("120/8 ? note"));
    QVERIFY(QMetaObject::invokeMethod(&first, "evaluateEditorExpression"));
    ResultDisplay* display = nullptr;
    for (ResultDisplay* candidate : first.findChildren<ResultDisplay*>()) {
        if (candidate->toPlainText().contains(QStringLiteral("120 / 8")))
            display = candidate;
    }
    QVERIFY(display);
    const QString stacked = display->toPlainText();
    QVERIFY(stacked.contains(QStringLiteral("120 / 8 ? note\n= 15\n")));

    action->trigger();
    QVERIFY(settings->inlineResults);
    QVERIFY(secondAction->isChecked());
    for (ResultDisplay* each : displays())
        QVERIFY(each->hasInlineResults());
    QVERIFY(display->toPlainText().contains(QStringLiteral("120 / 8 = 15 ? note\n")));

    // New panes and windows follow the setting.
    QVERIFY(QMetaObject::invokeMethod(&second, "splitActivePaneDown", Qt::DirectConnection));
    MainWindow third;
    QAction* thirdAction = third.findChild<QAction*>(QStringLiteral("InlineResultsAction"));
    QVERIFY(thirdAction);
    QVERIFY(thirdAction->isChecked());
    QVERIFY(displays().size() >= 4);
    for (ResultDisplay* each : displays() + third.findChildren<ResultDisplay*>())
        QVERIFY(each->hasInlineResults());

    settings->save();
    settings->inlineResults = false;
    settings->load();
    QVERIFY(settings->inlineResults);

    secondAction->trigger();
    QVERIFY(!settings->inlineResults);
    QVERIFY(!action->isChecked());
    QVERIFY(!thirdAction->isChecked());
    for (ResultDisplay* each : displays() + third.findChildren<ResultDisplay*>())
        QVERIFY(!each->hasInlineResults());
    QCOMPARE(display->toPlainText(), stacked);
    thirdAction->trigger();

    QAction* reset = first.findChild<QAction*>(QStringLiteral("ResetAllSettingsAction"));
    QVERIFY(reset);
    QTimer::singleShot(0, &first, []() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::Yes)->click();
    });
    reset->trigger();
    QVERIFY(!settings->inlineResults);
    for (QAction* windowAction : {action, secondAction, thirdAction})
        QVERIFY(!windowAction->isChecked());
    for (ResultDisplay* each : displays() + third.findChildren<ResultDisplay*>())
        QVERIFY(!each->hasInlineResults());
    QCOMPARE(display->toPlainText(), stacked);
}

void TestSettingsUi::comments_above_is_shared_and_resets_to_off()
{
    Settings* settings = Settings::instance();
    QVERIFY(!settings->commentsAbove);
    MainWindow first;
    MainWindow second;
    QVERIFY(QMetaObject::invokeMethod(&first, "splitActivePaneRight", Qt::DirectConnection));
    QAction* action = first.findChild<QAction*>(QStringLiteral("CommentsAboveAction"));
    QAction* secondAction = second.findChild<QAction*>(QStringLiteral("CommentsAboveAction"));
    QVERIFY(action);
    QVERIFY(secondAction);
    QVERIFY(action->isCheckable());
    QVERIFY(!action->isChecked());
    QCOMPARE(action->text(), QStringLiteral("Comments &Above Calculations"));
    const auto displays = [&first, &second]() {
        return first.findChildren<ResultDisplay*>() + second.findChildren<ResultDisplay*>();
    };
    QVERIFY(displays().size() >= 3);
    for (ResultDisplay* display : displays())
        QVERIFY(!display->hasCommentsAbove());

    Editor* editor = first.findChild<Editor*>();
    QVERIFY(editor);
    editor->setText(QStringLiteral("120/8 ? note"));
    QVERIFY(QMetaObject::invokeMethod(&first, "evaluateEditorExpression"));
    ResultDisplay* display = nullptr;
    for (ResultDisplay* candidate : first.findChildren<ResultDisplay*>()) {
        if (candidate->toPlainText().contains(QStringLiteral("120 / 8")))
            display = candidate;
    }
    QVERIFY(display);
    const QString stacked = display->toPlainText();
    QVERIFY(stacked.contains(QStringLiteral("120 / 8 ? note\n= 15\n")));

    action->trigger();
    QVERIFY(settings->commentsAbove);
    QVERIFY(secondAction->isChecked());
    for (ResultDisplay* each : displays())
        QVERIFY(each->hasCommentsAbove());
    QVERIFY(display->toPlainText().contains(QStringLiteral("? note\n120 / 8\n= 15\n")));

    // The two layout settings work together and apart.
    QAction* inlineAction = first.findChild<QAction*>(QStringLiteral("InlineResultsAction"));
    QVERIFY(inlineAction);
    inlineAction->trigger();
    QVERIFY(display->toPlainText().contains(QStringLiteral("? note\n120 / 8 = 15\n")));
    action->trigger();
    QVERIFY(display->toPlainText().contains(QStringLiteral("120 / 8 = 15 ? note\n")));
    inlineAction->trigger();
    QCOMPARE(display->toPlainText(), stacked);
    action->trigger();

    // New panes and windows follow the setting.
    QVERIFY(QMetaObject::invokeMethod(&second, "splitActivePaneDown", Qt::DirectConnection));
    MainWindow third;
    QAction* thirdAction = third.findChild<QAction*>(QStringLiteral("CommentsAboveAction"));
    QVERIFY(thirdAction);
    QVERIFY(thirdAction->isChecked());
    QVERIFY(displays().size() >= 4);
    for (ResultDisplay* each : displays() + third.findChildren<ResultDisplay*>())
        QVERIFY(each->hasCommentsAbove());

    settings->save();
    settings->commentsAbove = false;
    settings->load();
    QVERIFY(settings->commentsAbove);

    secondAction->trigger();
    QVERIFY(!settings->commentsAbove);
    QVERIFY(!action->isChecked());
    QVERIFY(!thirdAction->isChecked());
    for (ResultDisplay* each : displays() + third.findChildren<ResultDisplay*>())
        QVERIFY(!each->hasCommentsAbove());
    QCOMPARE(display->toPlainText(), stacked);
    thirdAction->trigger();

    QAction* reset = first.findChild<QAction*>(QStringLiteral("ResetAllSettingsAction"));
    QVERIFY(reset);
    QTimer::singleShot(0, &first, []() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::Yes)->click();
    });
    reset->trigger();
    QVERIFY(!settings->commentsAbove);
    for (QAction* windowAction : {action, secondAction, thirdAction})
        QVERIFY(!windowAction->isChecked());
    for (ResultDisplay* each : displays() + third.findChildren<ResultDisplay*>())
        QVERIFY(!each->hasCommentsAbove());
    QCOMPARE(display->toPlainText(), stacked);
}

void TestSettingsUi::align_results_to_bottom_is_shared_and_resets_to_off()
{
    Settings* settings = Settings::instance();
    QVERIFY(!settings->alignResultsToBottom);
    MainWindow first;
    MainWindow second;
    QVERIFY(QMetaObject::invokeMethod(&first, "splitActivePaneRight", Qt::DirectConnection));
    QAction* action = first.findChild<QAction*>(QStringLiteral("AlignResultsToBottomAction"));
    QAction* secondAction = second.findChild<QAction*>(QStringLiteral("AlignResultsToBottomAction"));
    QVERIFY(action);
    QVERIFY(secondAction);
    QVERIFY(action->isCheckable());
    QVERIFY(!action->isChecked());
    const auto displays = [&first, &second]() {
        return first.findChildren<ResultDisplay*>() + second.findChildren<ResultDisplay*>();
    };
    QVERIFY(displays().size() >= 3);
    for (ResultDisplay* display : displays())
        QVERIFY(!display->isBottomAligned());

    action->trigger();
    QVERIFY(settings->alignResultsToBottom);
    QVERIFY(secondAction->isChecked());
    for (ResultDisplay* display : displays())
        QVERIFY(display->isBottomAligned());

    // New panes and windows follow the setting.
    QVERIFY(QMetaObject::invokeMethod(&second, "splitActivePaneDown", Qt::DirectConnection));
    MainWindow third;
    QAction* thirdAction = third.findChild<QAction*>(QStringLiteral("AlignResultsToBottomAction"));
    QVERIFY(thirdAction);
    QVERIFY(thirdAction->isChecked());
    QVERIFY(displays().size() >= 4);
    for (ResultDisplay* display : displays() + third.findChildren<ResultDisplay*>())
        QVERIFY(display->isBottomAligned());

    settings->save();
    settings->alignResultsToBottom = false;
    settings->load();
    QVERIFY(settings->alignResultsToBottom);

    secondAction->trigger();
    QVERIFY(!settings->alignResultsToBottom);
    QVERIFY(!action->isChecked());
    QVERIFY(!thirdAction->isChecked());
    for (ResultDisplay* display : displays() + third.findChildren<ResultDisplay*>())
        QVERIFY(!display->isBottomAligned());
    thirdAction->trigger();

    QAction* reset = first.findChild<QAction*>(QStringLiteral("ResetAllSettingsAction"));
    QVERIFY(reset);
    QTimer::singleShot(0, &first, []() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::Yes)->click();
    });
    reset->trigger();
    QVERIFY(!settings->alignResultsToBottom);
    for (QAction* windowAction : {action, secondAction, thirdAction})
        QVERIFY(!windowAction->isChecked());
    for (ResultDisplay* display : displays() + third.findChildren<ResultDisplay*>())
        QVERIFY(!display->isBottomAligned());
}

void TestSettingsUi::escape_clears_editor_survives_settings_reload()
{
    Settings* settings = Settings::instance();
    QVERIFY(!settings->escapeClearsEditor);
    for (bool enabled : {true, false}) {
        settings->escapeClearsEditor = enabled;
        settings->save();
        settings->escapeClearsEditor = !enabled;
        settings->load();
        QCOMPARE(settings->escapeClearsEditor, enabled);
    }
}

void TestSettingsUi::accept_completion_with_enter_is_shared_and_resets_to_off()
{
    MainWindow first;
    MainWindow second;
    QAction* action = first.findChild<QAction*>(QStringLiteral("AutoCompletionAcceptWithEnterAction"));
    QAction* secondAction = second.findChild<QAction*>(QStringLiteral("AutoCompletionAcceptWithEnterAction"));
    QVERIFY(action);
    QVERIFY(secondAction);
    QVERIFY(action->isCheckable());
    QVERIFY(!action->isChecked());
    QVERIFY(!Settings::instance()->autoCompletionAcceptWithEnter);
    Editor* editor = first.findChild<Editor*>();
    QVERIFY(editor);
    editor->setText(QStringLiteral("cos"));
    action->trigger();
    QVERIFY(Settings::instance()->autoCompletionAcceptWithEnter);
    QVERIFY(secondAction->isChecked());
    QCOMPARE(editor->text(), QStringLiteral("cos"));

    QVERIFY(QMetaObject::invokeMethod(&first, "splitActivePaneRight"));
    MainWindow third;
    QAction* thirdAction = third.findChild<QAction*>(QStringLiteral("AutoCompletionAcceptWithEnterAction"));
    QVERIFY(thirdAction);
    QVERIFY(thirdAction->isChecked());
    secondAction->trigger();
    QVERIFY(!Settings::instance()->autoCompletionAcceptWithEnter);
    QVERIFY(!action->isChecked());
    QVERIFY(!thirdAction->isChecked());
    thirdAction->trigger();

    QAction* reset = first.findChild<QAction*>(QStringLiteral("ResetAllSettingsAction"));
    QVERIFY(reset);
    QTimer::singleShot(0, &first, []() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::Yes)->click();
    });
    reset->trigger();
    QVERIFY(!Settings::instance()->autoCompletionAcceptWithEnter);
    QVERIFY(!action->isChecked());
    QVERIFY(!secondAction->isChecked());
    QVERIFY(!thirdAction->isChecked());
    QCOMPARE(editor->text(), QStringLiteral("cos"));
}

void TestSettingsUi::accept_completion_with_enter_survives_settings_reload()
{
    Settings* settings = Settings::instance();
    QVERIFY(!settings->autoCompletionAcceptWithEnter);
    for (bool enabled : {true, false}) {
        settings->autoCompletionAcceptWithEnter = enabled;
        settings->save();
        settings->autoCompletionAcceptWithEnter = !enabled;
        settings->load();
        QCOMPARE(settings->autoCompletionAcceptWithEnter, enabled);
    }
}

void TestSettingsUi::unit_completion_settings_survive_settings_reload()
{
    Settings* settings = Settings::instance();
    QVERIFY(settings->autoCompletionBuiltInUnits);
    QVERIFY(settings->autoCompletionUserUnits);
    for (bool builtIn : {true, false}) {
        settings->autoCompletionBuiltInUnits = builtIn;
        settings->autoCompletionUserUnits = !builtIn;
        settings->save();
        settings->autoCompletionBuiltInUnits = !builtIn;
        settings->autoCompletionUserUnits = builtIn;
        settings->load();
        QCOMPARE(settings->autoCompletionBuiltInUnits, builtIn);
        QCOMPARE(settings->autoCompletionUserUnits, !builtIn);
    }
}

void TestSettingsUi::user_unit_completion_starts_with_the_old_units_setting()
{
    Settings* settings = Settings::instance();
    for (bool enabled : {false, true}) {
        {
            QSettings persisted(Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini"),
                                QSettings::IniFormat);
            persisted.setValue(QStringLiteral("SpeedCrunch/General/AutoCompletionLongFormUnits"), enabled);
            persisted.remove(QStringLiteral("SpeedCrunch/General/AutoCompletionUserUnits"));
        }
        settings->load();
        QCOMPARE(settings->autoCompletionBuiltInUnits, enabled);
        QCOMPARE(settings->autoCompletionUserUnits, enabled);
    }
}

void TestSettingsUi::font_dialog_uses_platform_appropriate_options()
{
    const bool nativeDialogsDisabled = QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    const auto restoreDialogs = qScopeGuard([nativeDialogsDisabled]() {
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, nativeDialogsDisabled);
    });

    MainWindow window(false);
    const QString initialFont = Settings::instance()->displayFont;
    bool handledDialog = false;
    QFontDialog::FontDialogOptions actualOptions;
    QTimer::singleShot(0, &window, [&]() {
        auto* dialog = qobject_cast<QFontDialog*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        actualOptions = dialog->options();
        dialog->reject();
        handledDialog = true;
    });
    QVERIFY(QMetaObject::invokeMethod(&window, "showFontDialog", Qt::DirectConnection));
    QVERIFY(handledDialog);

    QFontDialog::FontDialogOptions expectedOptions;
#if defined(Q_OS_MACOS)
    if (QOperatingSystemVersion::current()
        >= QOperatingSystemVersion(QOperatingSystemVersion::MacOS, 27)) {
        expectedOptions |= QFontDialog::DontUseNativeDialog;
    }
#endif
    QCOMPARE(actualOptions, expectedOptions);
    QCOMPARE(Settings::instance()->displayFont, initialFont);
}

void TestSettingsUi::font_dialog_offers_synthesized_styles_of_single_face_families()
{
    // Like Lucida Console, this font has only a regular style, so the font
    // database lists no other style for it.
    QString family;
    for (const QString& candidate : QFontDatabase::families()) {
        const QStringList styles = QFontDatabase::styles(candidate);
        if (styles.size() == 1 && !QFontDatabase::isPrivateFamily(candidate)
            && !QFontDatabase::italic(candidate, styles.constFirst())
            && QFontDatabase::weight(candidate, styles.constFirst()) == QFont::Normal) {
            family = candidate;
            break;
        }
    }
    if (family.isEmpty())
        QSKIP("No installed font family has only a regular face.", );
    const QStringList synthesized{QStringLiteral("Bold"), QStringLiteral("Italic"),
                                  QStringLiteral("Bold Italic")};
    QCOMPARE(FontDialogStyles::synthesizedStyles(family), synthesized);

    const bool nativeDialogsDisabled = QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    const auto restoreDialogs = qScopeGuard([nativeDialogsDisabled]() {
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, nativeDialogsDisabled);
    });

    // 19 is not in the size list, so the dialog shows it only in the size box.
    // It is also not a default UI font size, which the dialog falls back to
    // when it loses the size.
    QFont initialFont(family, 19);
    initialFont.setBold(true);
    Settings::instance()->displayFont = initialFont.toString();
    MainWindow window(false);
    bool handledDialog = false;
    QTimer::singleShot(0, &window, [&]() {
        auto* dialog = qobject_cast<QFontDialog*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        const auto closeDialog = qScopeGuard([dialog]() {
            if (dialog->isVisible())
                dialog->reject();
        });
        const QList<QListView*> lists = dialog->findChildren<QListView*>(Qt::FindDirectChildrenOnly);
        QCOMPARE(lists.size(), 3);
        QListView* styleList = lists.at(1);
        auto* styleModel = qobject_cast<QStringListModel*>(styleList->model());
        QVERIFY(styleModel);
        QCOMPARE(styleModel->stringList(), QFontDatabase::styles(family) + synthesized);
        QVERIFY(lists.at(2)->model()->rowCount() > 0);

        // The saved bold font selects our Bold style, with the right size.
        QCOMPARE(styleList->currentIndex().data().toString(), QStringLiteral("Bold"));
        QFont current = dialog->currentFont();
        QCOMPARE(current.family(), family);
        QCOMPARE(current.weight(), QFont::Bold);
        QVERIFY(!current.italic());
        QCOMPARE(current.pointSize(), 19);

        const auto selectStyle = [&](const QString& style) {
            styleList->setCurrentIndex(styleModel->index(styleModel->stringList().indexOf(style)));
            return dialog->currentFont();
        };
        current = selectStyle(QFontDatabase::styles(family).constFirst());
        QCOMPARE(current.weight(), QFont::Normal);
        QVERIFY(!current.italic());
        QCOMPARE(current.pointSize(), 19);

        // Going from Regular to Bold leaves the font Qt builds unchanged.
        current = selectStyle(QStringLiteral("Bold"));
        QCOMPARE(current.weight(), QFont::Bold);
        QVERIFY(!current.italic());
        QCOMPARE(current.pointSize(), 19);

        current = selectStyle(QStringLiteral("Italic"));
        QCOMPARE(current.weight(), QFont::Normal);
        QVERIFY(current.italic());
        QCOMPARE(current.pointSize(), 19);
        static_cast<QDialog*>(dialog)->accept();
        handledDialog = true;
    });
    QVERIFY(QMetaObject::invokeMethod(&window, "showFontDialog", Qt::DirectConnection));
    QVERIFY(handledDialog);

    QFont savedFont;
    QVERIFY(savedFont.fromString(Settings::instance()->displayFont));
    QCOMPARE(savedFont.family(), family);
    QCOMPARE(savedFont.weight(), QFont::Normal);
    QVERIFY(savedFont.italic());
    QCOMPARE(savedFont.pointSize(), 19);
}

void TestSettingsUi::display_font_changes_update_all_sessions_and_windows_data()
{
    QTest::addColumn<QString>("operation");
    QTest::addColumn<int>("initialSize");
    QTest::addColumn<int>("expectedSize");
    QTest::newRow("accept-font-dialog") << QStringLiteral("accept") << 16 << 23;
    QTest::newRow("cancel-font-dialog") << QStringLiteral("cancel") << 16 << 16;
    QTest::newRow("increase-font-size") << QStringLiteral("increase") << 16 << 17;
    QTest::newRow("decrease-font-size") << QStringLiteral("decrease") << 16 << 15;
    QTest::newRow("maximum-font-size") << QStringLiteral("increase") << 96 << 96;
    QTest::newRow("minimum-font-size") << QStringLiteral("decrease") << 8 << 8;
}

void TestSettingsUi::display_font_changes_update_all_sessions_and_windows()
{
    QFETCH(QString, operation);
    QFETCH(int, initialSize);
    QFETCH(int, expectedSize);
    Settings* settings = Settings::instance();
    QFont initialFont;
    initialFont.setPointSize(initialSize);
    settings->displayFont = initialFont.toString();
    settings->autoCalc = false;
    const bool nativeDialogsDisabled = QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    const auto restoreDialogs = qScopeGuard([nativeDialogsDisabled]() {
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, nativeDialogsDisabled);
    });

    MainWindow first(false);
    MainWindow second(false);
    for (MainWindow* window : {&first, &second}) {
        QVERIFY(QMetaObject::invokeMethod(window, "splitActivePaneRight", Qt::DirectConnection));
        QVERIFY(QMetaObject::invokeMethod(window, "showNewSessionDialog", Qt::DirectConnection));
    }
    const QList<Editor*> editors = first.findChildren<Editor*>() + second.findChildren<Editor*>();
    const QList<ResultDisplay*> displays = first.findChildren<ResultDisplay*>() + second.findChildren<ResultDisplay*>();
    QCOMPARE(editors.size(), 4);
    QCOMPARE(displays.size(), 4);
    QMap<Editor*, QString> drafts;
    QMap<Editor*, int> cursors;
    QMap<ResultDisplay*, QString> results;
    for (Editor* editor : editors) {
        editor->setText(QStringLiteral("1234+56"));
        editor->setCursorPosition(3);
        drafts.insert(editor, editor->text());
        cursors.insert(editor, editor->cursorPosition());
    }
    for (ResultDisplay* display : displays) {
        Session* session = const_cast<Session*>(display->session());
        QVERIFY(session);
        session->addHistoryEntry(HistoryEntry(QStringLiteral("6*7"), Quantity(42)));
        display->refresh();
        results.insert(display, display->toPlainText());
    }

    QFont expectedFont = displays.constFirst()->font();
    expectedFont.setPointSize(expectedSize);
    if (operation == QLatin1String("accept") || operation == QLatin1String("cancel")) {
        bool handledDialog = false;
        QTimer::singleShot(0, &first, [&]() {
            auto* dialog = qobject_cast<QFontDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QFont chosenFont = expectedFont;
            chosenFont.setPointSize(23);
            chosenFont.setStyleName(QString());
            chosenFont.setBold(true);
            chosenFont.setItalic(true);
            dialog->setCurrentFont(chosenFont);
            if (operation == QLatin1String("accept")) {
                static_cast<QDialog*>(dialog)->accept();
                expectedFont = dialog->selectedFont();
            } else {
                dialog->reject();
            }
            handledDialog = true;
        });
        QVERIFY(QMetaObject::invokeMethod(&first, "showFontDialog", Qt::DirectConnection));
        QVERIFY(handledDialog);
        QCOMPARE(expectedFont.pointSize(), expectedSize);
    } else {
        // Exercise the editor signals used by Shift+Up and Shift+Down.
        const char* signal = operation == QLatin1String("increase")
            ? "shiftUpPressed" : "shiftDownPressed";
        QVERIFY(QMetaObject::invokeMethod(first.findChildren<Editor*>().constFirst(), signal,
                                         Qt::DirectConnection));
    }

    for (Editor* editor : editors) {
        QCOMPARE(editor->font(), expectedFont);
        QCOMPARE(editor->text(), drafts.value(editor));
        QCOMPARE(editor->cursorPosition(), cursors.value(editor));
    }
    for (ResultDisplay* display : displays) {
        QCOMPARE(display->font(), expectedFont);
        QCOMPARE(display->toPlainText(), results.value(display));
        QCOMPARE(display->session()->historySize(), 1);
    }
    QFont savedFont;
    QVERIFY(savedFont.fromString(settings->displayFont));
    QCOMPARE(savedFont, expectedFont);

    // Inactive tabs reuse their pane's widgets when selected.
    for (MainWindow* window : {&first, &second}) {
        int sessionCount = 0;
        for (ResultDisplay* display : window->findChildren<ResultDisplay*>()) {
            QTabBar* tabBar = tabBarForDisplay(display);
            QVERIFY(tabBar);
            sessionCount += tabBar->count();
            for (int index = 0; index < tabBar->count(); ++index)
                tabBar->setCurrentIndex(index);
        }
        QCOMPARE(sessionCount, 3);
        for (Editor* editor : window->findChildren<Editor*>())
            QCOMPARE(editor->font(), expectedFont);
        QVERIFY(QMetaObject::invokeMethod(window, "splitActivePaneDown", Qt::DirectConnection));
        for (ResultDisplay* display : window->findChildren<ResultDisplay*>())
            QCOMPARE(display->font(), expectedFont);
    }
    MainWindow third(false);
    // Qt can clear the style name while polishing a new widget.
    for (const QFont& font : {third.findChild<Editor*>()->font(),
                              third.findChild<ResultDisplay*>()->font()}) {
        QCOMPARE(font.family(), expectedFont.family());
        QCOMPARE(font.pointSizeF(), expectedFont.pointSizeF());
        QCOMPARE(font.weight(), expectedFont.weight());
        QCOMPARE(font.italic(), expectedFont.italic());
    }
    settings->save();
    settings->load();
    QVERIFY(savedFont.fromString(settings->displayFont));
    QCOMPARE(savedFont, expectedFont);
}

void TestSettingsUi::appearance_defaults_select_classic_styles()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    // Reset applies the Classic style preset, like a first launch.
    settings->menuAppearance = Settings::MenuAppearanceSpeedCrunch;
    settings->dockAppearance = Settings::DockAppearanceSpeedCrunch;
    settings->statusBarAppearance = Settings::StatusBarAppearanceSpeedCrunch;
    settings->toolTipAppearance = Settings::ToolTipAppearanceSpeedCrunch;
    settings->manualAppearance = Settings::ManualAppearanceSpeedCrunch;
    settings->editorDisplayStyle = Settings::EditorDisplayModern;
    settings->keypadAppearance = Settings::KeypadAppearanceModern;
    QVERIFY(settings->resetToDefaults());
    QCOMPARE(settings->menuAppearance, Settings::MenuAppearanceSystem);
    QCOMPARE(settings->dockAppearance, Settings::DockAppearanceSystem);
    QCOMPARE(settings->statusBarAppearance, Settings::StatusBarAppearanceSystem);
    QCOMPARE(settings->toolTipAppearance, Settings::ToolTipAppearanceSystem);
    QCOMPARE(settings->manualAppearance, Settings::ManualAppearanceSystem);
    QCOMPARE(settings->editorDisplayStyle, Settings::EditorDisplayClassic);
    QCOMPARE(settings->keypadAppearance, Settings::KeypadAppearanceClassic);

    MainWindow window(false);
    for (const QString& name : {QStringLiteral("MenuAppearanceActions"),
                                QStringLiteral("DockAppearanceActions"),
                                QStringLiteral("StatusBarAppearanceActions"),
                                QStringLiteral("ToolTipAppearanceActions"),
                                QStringLiteral("ManualAppearanceActions"),
                                QStringLiteral("EditorDisplayStyleActions"),
                                QStringLiteral("KeypadAppearanceActions")}) {
        auto* menu = window.findChild<QActionGroup*>(name);
        QVERIFY(menu);
        QVERIFY2(menu->actions().at(0)->isChecked(), qPrintable(name));
        QVERIFY2(!menu->actions().at(1)->isChecked(), qPrintable(name));
    }
}

void TestSettingsUi::appearance_presets_identify_saved_combinations_data()
{
    QTest::addColumn<int>("combination");
    for (int combination = 0; combination < 128; ++combination)
        QTest::newRow(qPrintable(QString::number(combination, 2))) << combination;
}

void TestSettingsUi::appearance_presets_identify_saved_combinations()
{
    QFETCH(int, combination);
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    const auto menus = combination & 1 ? Settings::MenuAppearanceSystem : Settings::MenuAppearanceSpeedCrunch;
    const auto docks = combination & 2 ? Settings::DockAppearanceSystem : Settings::DockAppearanceSpeedCrunch;
    const auto statusBar = combination & 4 ? Settings::StatusBarAppearanceSystem : Settings::StatusBarAppearanceSpeedCrunch;
    const auto editor = combination & 8 ? Settings::EditorDisplayClassic : Settings::EditorDisplayModern;
    const auto keypad = combination & 16 ? Settings::KeypadAppearanceClassic : Settings::KeypadAppearanceModern;
    const auto toolTips = combination & 32 ? Settings::ToolTipAppearanceSystem : Settings::ToolTipAppearanceSpeedCrunch;
    const auto manual = combination & 64 ? Settings::ManualAppearanceSystem : Settings::ManualAppearanceSpeedCrunch;
    settings->menuAppearance = menus;
    settings->dockAppearance = docks;
    settings->statusBarAppearance = statusBar;
    settings->editorDisplayStyle = editor;
    settings->keypadAppearance = keypad;
    settings->toolTipAppearance = toolTips;
    settings->manualAppearance = manual;
    settings->save();
    settings->load();

    MainWindow window(false);
    auto* presets = window.findChild<QActionGroup*>(QStringLiteral("AppearancePresetActions"));
    QVERIFY(presets);
    QCOMPARE(presets->actions().size(), 4);
    // Hybrid is Classic with SpeedCrunch-themed docks and user manual.
    QCOMPARE(presets->actions().at(0)->isChecked(), combination == 127);
    QCOMPARE(presets->actions().at(1)->isChecked(), combination == 0);
    QCOMPARE(presets->actions().at(2)->isChecked(), combination == 61);
    QCOMPARE(presets->actions().at(3)->isChecked(),
             combination != 0 && combination != 61 && combination != 127);
    QVERIFY(presets->actions().at(2)->isEnabled());
    QVERIFY(!presets->actions().at(3)->isEnabled());
    QCOMPARE(settings->menuAppearance, menus);
    QCOMPARE(settings->dockAppearance, docks);
    QCOMPARE(settings->statusBarAppearance, statusBar);
    QCOMPARE(settings->editorDisplayStyle, editor);
    QCOMPARE(settings->keypadAppearance, keypad);
    QCOMPARE(settings->toolTipAppearance, toolTips);
    QCOMPARE(settings->manualAppearance, manual);
}

void TestSettingsUi::appearance_presets_apply_to_all_windows_and_preserve_preferences()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    settings->colorScheme = QStringLiteral("Custom");
    settings->customColorSchemeJson = themeJsonString(
        QJsonObject{{QStringLiteral("background"), QStringLiteral("#213c31")}});
    settings->systemColorMode = Settings::SystemColorModeLight;
    settings->displayFont = QFont(QStringLiteral("Monospace"), 17).toString();
    settings->keypadMode = Settings::KeypadModeBasicWide;
    settings->keypadZoomPercent = 150;
    settings->statusBarVisible = false;
    MainWindow first(false);
    MainWindow second(false);
    QVERIFY(QMetaObject::invokeMethod(&second, "restoreWindowKeypadLayout", Qt::DirectConnection,
        Q_ARG(bool, false), Q_ARG(int, int(Settings::KeypadModeDisabled))));
    QAction zoomAction;
    zoomAction.setData(200);
    QVERIFY(QMetaObject::invokeMethod(&second, "setKeypadZoom", Qt::DirectConnection,
        Q_ARG(QAction*, &zoomAction)));
    const QString theme = settings->customColorSchemeJson;
    const QString font = settings->displayFont;
    QMap<QDockWidget*, QPair<Qt::DockWidgetArea, bool>> dockStates;
    for (MainWindow* window : {&first, &second}) {
        for (QDockWidget* dock : window->findChildren<QDockWidget*>())
            dockStates.insert(dock, qMakePair(window->dockWidgetArea(dock), dock->isHidden()));
    }

    for (int preset : {0, 1, 0, 1}) {
        auto* presets = (preset == 0 ? &first : &second)->findChild<QActionGroup*>(QStringLiteral("AppearancePresetActions"));
        QVERIFY(presets);
        presets->actions().at(preset)->trigger();
        for (MainWindow* window : {&first, &second}) {
            auto* choices = window->findChild<QActionGroup*>(QStringLiteral("AppearancePresetActions"));
            QVERIFY(choices->actions().at(preset)->isChecked());
            QVERIFY(!choices->actions().at(2)->isChecked());
            QVERIFY(!choices->actions().at(3)->isChecked());
            for (const QString& name : {QStringLiteral("MenuAppearanceActions"),
                                        QStringLiteral("DockAppearanceActions"),
                                        QStringLiteral("StatusBarAppearanceActions"),
                                        QStringLiteral("ToolTipAppearanceActions"),
                                        QStringLiteral("ManualAppearanceActions"),
                                        QStringLiteral("EditorDisplayStyleActions"),
                                        QStringLiteral("KeypadAppearanceActions")}) {
                auto* menu = window->findChild<QActionGroup*>(name);
                QVERIFY(menu);
                QVERIFY2(menu->actions().at(preset)->isChecked(), qPrintable(name));
                QVERIFY2(!menu->actions().at(1 - preset)->isChecked(), qPrintable(name));
            }
            QMenu* zoom = window->findChild<QMenu*>(QStringLiteral("KeypadZoomMenu"));
            QVERIFY(zoom);
            // View actions mirror the active window into every menu copy.
            QEvent activation(QEvent::WindowActivate);
            QApplication::sendEvent(window, &activation);
            QVERIFY(zoom->actions().at(window == &first ? 3 : 4)->isChecked());
            for (QDockWidget* dock : window->findChildren<QDockWidget*>()) {
                QVERIFY(dockStates.contains(dock));
                QCOMPARE(window->dockWidgetArea(dock), dockStates.value(dock).first);
                QCOMPARE(dock->isHidden(), dockStates.value(dock).second);
            }
        }
        QVERIFY(first.findChild<Keypad*>());
        QVERIFY(!second.findChild<Keypad*>());
        QCOMPARE(settings->keypadMode, Settings::KeypadModeBasicWide);
        QCOMPARE(settings->keypadZoomPercent, 200);
        QCOMPARE(settings->colorScheme, QStringLiteral("Custom"));
        QCOMPARE(settings->customColorSchemeJson, theme);
        QCOMPARE(settings->displayFont, font);
        QCOMPARE(settings->systemColorMode, Settings::SystemColorModeLight);
        QVERIFY(!settings->statusBarVisible);
        for (Editor* editor : first.findChildren<Editor*>())
            QCOMPARE(editor->font().pointSize(), 17);
    }
    settings->save();
    settings->load();
    MainWindow third(false);
    auto* presets = third.findChild<QActionGroup*>(QStringLiteral("AppearancePresetActions"));
    QVERIFY(presets);
    QVERIFY(presets->actions().at(1)->isChecked());
}

void TestSettingsUi::appearance_presets_track_individual_changes_data()
{
    QTest::addColumn<QString>("menuName");
    QTest::addColumn<int>("preset");
    for (const QString& name : {QStringLiteral("MenuAppearanceActions"),
                                QStringLiteral("DockAppearanceActions"),
                                QStringLiteral("StatusBarAppearanceActions"),
                                QStringLiteral("ToolTipAppearanceActions"),
                                QStringLiteral("ManualAppearanceActions"),
                                QStringLiteral("EditorDisplayStyleActions"),
                                QStringLiteral("KeypadAppearanceActions")}) {
        for (int preset : {0, 1})
            QTest::newRow(qPrintable(name + QString::number(preset))) << name << preset;
    }
}

void TestSettingsUi::appearance_presets_track_individual_changes()
{
    QFETCH(QString, menuName);
    QFETCH(int, preset);
    MainWindowStateGuard guard;
    MainWindow first(false);
    MainWindow second(false);
    auto* presets = first.findChild<QActionGroup*>(QStringLiteral("AppearancePresetActions"));
    QVERIFY(presets);
    presets->actions().at(preset)->trigger();
    auto* individual = second.findChild<QActionGroup*>(menuName);
    QVERIFY(individual);
    individual->actions().at(1 - preset)->trigger();
    // Hybrid needs both the docks and the user manual themed, so one change
    // from a preset always gives Custom.
    for (MainWindow* window : {&first, &second}) {
        auto* choices = window->findChild<QActionGroup*>(QStringLiteral("AppearancePresetActions"));
        QVERIFY(!choices->actions().at(0)->isChecked());
        QVERIFY(!choices->actions().at(1)->isChecked());
        QVERIFY(!choices->actions().at(2)->isChecked());
        QVERIFY(choices->actions().at(3)->isChecked());
    }
    individual->actions().at(preset)->trigger();
    for (MainWindow* window : {&first, &second}) {
        auto* choices = window->findChild<QActionGroup*>(QStringLiteral("AppearancePresetActions"));
        QVERIFY(choices->actions().at(preset)->isChecked());
        QVERIFY(!choices->actions().at(3)->isChecked());
    }
}

void TestSettingsUi::settings_reset_keeps_default_window_size()
{
    MainWindowStateGuard guard;
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    const QSize oldSize = window.size() + QSize(200, 150);
    window.resize(oldSize);
    QTRY_COMPARE(window.size(), oldSize);
    auto* reset = window.findChild<QAction*>(QStringLiteral("ResetAllSettingsAction"));
    QVERIFY(reset);
    QTimer::singleShot(0, &window, []() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::Yes)->click();
    });
    reset->trigger();
    const QSize defaultSize = window.size();
    QVERIFY(defaultSize != oldSize);

    // On Wayland, the compositor can send the old size after the reset, for
    // example when the window becomes active again after the confirmation.
    struct ResizeRecorder : QObject {
        QList<QSize> spontaneousSizes;
        bool eventFilter(QObject* object, QEvent* event) override
        {
            if (event->type() == QEvent::Resize && event->spontaneous())
                spontaneousSizes.append(static_cast<QWidget*>(object)->size());
            return QObject::eventFilter(object, event);
        }
    } recorder;
    window.installEventFilter(&recorder);
    // On X11, Qt joins window system replies that are still waiting. Without
    // this, the reply to the reset size and the reply to the old size become
    // one reply, and the window gets no Resize event.
    QGuiApplication::sync();
    window.windowHandle()->resize(oldSize);
    QTRY_VERIFY(recorder.spontaneousSizes.contains(oldSize));
    QTRY_COMPARE(window.size(), defaultSize);
}

void TestSettingsUi::appearance_presets_follow_settings_reset()
{
    MainWindowStateGuard guard;
    MainWindow first(false);
    MainWindow second(false);
    auto* presets = first.findChild<QActionGroup*>(QStringLiteral("AppearancePresetActions"));
    QVERIFY(presets);
    presets->actions().at(1)->trigger();
    auto* reset = first.findChild<QAction*>(QStringLiteral("ResetAllSettingsAction"));
    QVERIFY(reset);
    QTimer::singleShot(0, &first, []() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::Yes)->click();
    });
    reset->trigger();
    for (MainWindow* window : {&first, &second}) {
        auto* choices = window->findChild<QActionGroup*>(QStringLiteral("AppearancePresetActions"));
        // Reset applies the same Classic preset as a first launch.
        QVERIFY(choices->actions().at(0)->isChecked());
        QVERIFY(!choices->actions().at(1)->isChecked());
        QVERIFY(!choices->actions().at(2)->isChecked());
        QVERIFY(!choices->actions().at(3)->isChecked());
    }
}

void TestSettingsUi::appearance_presets_default_to_classic_on_first_launch_only_data()
{
    QTest::addColumn<bool>("firstLaunch");
    QTest::addColumn<bool>("emptyFile");
    // A new installation starts without a settings file, so the first load
    // also runs the legacy migration.
    QTest::newRow("first-launch") << true << true;
    // Reset All Settings keeps the current schema version in the file.
    QTest::newRow("after-reset") << true << false;
    QTest::newRow("existing-installation") << false << false;
}

void TestSettingsUi::appearance_presets_default_to_classic_on_first_launch_only()
{
    QFETCH(bool, firstLaunch);
    QFETCH(bool, emptyFile);
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    {
        QSettings persisted(Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini"),
                            QSettings::IniFormat);
        persisted.clear();
        if (!emptyFile)
            persisted.setValue(QStringLiteral("ConfigVersion"), 1200);
        // An installation from before the presets saved other settings but
        // never its appearance, which then defaulted to Modern.
        if (!firstLaunch)
            persisted.setValue(QStringLiteral("SpeedCrunch/General/Language"), QStringLiteral("C"));
        persisted.sync();
        QCOMPARE(persisted.status(), QSettings::NoError);
    }
    // The second load checks that a first launch stored the preset.
    for (int launch = 0; launch < 2; ++launch) {
        settings->load();
        QCOMPARE(settings->menuAppearance,
                 firstLaunch ? Settings::MenuAppearanceSystem : Settings::MenuAppearanceSpeedCrunch);
        QCOMPARE(settings->dockAppearance,
                 firstLaunch ? Settings::DockAppearanceSystem : Settings::DockAppearanceSpeedCrunch);
        QCOMPARE(settings->statusBarAppearance,
                 firstLaunch ? Settings::StatusBarAppearanceSystem : Settings::StatusBarAppearanceSpeedCrunch);
        QCOMPARE(settings->toolTipAppearance,
                 firstLaunch ? Settings::ToolTipAppearanceSystem : Settings::ToolTipAppearanceSpeedCrunch);
        QCOMPARE(settings->manualAppearance,
                 firstLaunch ? Settings::ManualAppearanceSystem : Settings::ManualAppearanceSpeedCrunch);
        QCOMPARE(settings->editorDisplayStyle,
                 firstLaunch ? Settings::EditorDisplayClassic : Settings::EditorDisplayModern);
        QCOMPARE(settings->keypadAppearance,
                 firstLaunch ? Settings::KeypadAppearanceClassic : Settings::KeypadAppearanceModern);
    }
    MainWindow window(false);
    auto* presets = window.findChild<QActionGroup*>(QStringLiteral("AppearancePresetActions"));
    QVERIFY(presets);
    QCOMPARE(presets->actions().at(0)->isChecked(), firstLaunch);
    QCOMPARE(presets->actions().at(1)->isChecked(), !firstLaunch);
}

void TestSettingsUi::appearance_presets_hybrid_mixes_classic_and_modern_choices()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    MainWindow first(false);
    MainWindow second(false);
    auto* presets = first.findChild<QActionGroup*>(QStringLiteral("AppearancePresetActions"));
    QVERIFY(presets);
    presets->actions().at(0)->trigger();
    presets->actions().at(2)->trigger();
    QCOMPARE(settings->menuAppearance, Settings::MenuAppearanceSystem);
    QCOMPARE(settings->dockAppearance, Settings::DockAppearanceSpeedCrunch);
    QCOMPARE(settings->manualAppearance, Settings::ManualAppearanceSpeedCrunch);
    QCOMPARE(settings->statusBarAppearance, Settings::StatusBarAppearanceSystem);
    QCOMPARE(settings->toolTipAppearance, Settings::ToolTipAppearanceSystem);
    QCOMPARE(settings->editorDisplayStyle, Settings::EditorDisplayClassic);
    QCOMPARE(settings->keypadAppearance, Settings::KeypadAppearanceClassic);
    for (MainWindow* window : {&first, &second}) {
        auto* choices = window->findChild<QActionGroup*>(QStringLiteral("AppearancePresetActions"));
        QVERIFY(!choices->actions().at(0)->isChecked());
        QVERIFY(!choices->actions().at(1)->isChecked());
        QVERIFY(choices->actions().at(2)->isChecked());
        QVERIFY(!choices->actions().at(3)->isChecked());
        for (const QString& name : {QStringLiteral("DockAppearanceActions"),
                                    QStringLiteral("ManualAppearanceActions")}) {
            auto* themed = window->findChild<QActionGroup*>(name);
            QVERIFY(themed);
            QVERIFY2(themed->actions().at(1)->isChecked(), qPrintable(name));
        }
        for (const QString& name : {QStringLiteral("MenuAppearanceActions"),
                                    QStringLiteral("StatusBarAppearanceActions"),
                                    QStringLiteral("ToolTipAppearanceActions"),
                                    QStringLiteral("EditorDisplayStyleActions"),
                                    QStringLiteral("KeypadAppearanceActions")}) {
            auto* menu = window->findChild<QActionGroup*>(name);
            QVERIFY(menu);
            QVERIFY2(menu->actions().at(0)->isChecked(), qPrintable(name));
        }
    }
    settings->save();
    settings->load();
    MainWindow third(false);
    auto* restored = third.findChild<QActionGroup*>(QStringLiteral("AppearancePresetActions"));
    QVERIFY(restored);
    QVERIFY(restored->actions().at(2)->isChecked());
}

void TestSettingsUi::manual_appearance_follows_docks_in_older_settings_data()
{
    QTest::addColumn<int>("dockAppearance");
    QTest::newRow("system docks") << int(Settings::DockAppearanceSystem);
    QTest::newRow("themed docks") << int(Settings::DockAppearanceSpeedCrunch);
}

void TestSettingsUi::manual_appearance_follows_docks_in_older_settings()
{
    QFETCH(int, dockAppearance);
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    const bool systemDocks = dockAppearance == Settings::DockAppearanceSystem;
    {
        QSettings persisted(Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini"),
                            QSettings::IniFormat);
        // Settings from before the user manual style have no value for it.
        persisted.remove(QStringLiteral("SpeedCrunch/Display/ManualAppearance"));
        persisted.setValue(QStringLiteral("SpeedCrunch/Display/DockAppearance"), dockAppearance);
        persisted.sync();
        QCOMPARE(persisted.status(), QSettings::NoError);
    }
    settings->load();
    QCOMPARE(settings->manualAppearance,
             systemDocks ? Settings::ManualAppearanceSystem : Settings::ManualAppearanceSpeedCrunch);

    // Once saved, the user manual keeps its own choice.
    const Settings::ManualAppearance other = systemDocks
        ? Settings::ManualAppearanceSpeedCrunch : Settings::ManualAppearanceSystem;
    settings->manualAppearance = other;
    settings->save();
    settings->load();
    QCOMPARE(settings->manualAppearance, other);
    QCOMPARE(int(settings->dockAppearance), dockAppearance);
}

void TestSettingsUi::tooltip_appearance_switches_result_preview_colors()
{
    MainWindowStateGuard guard;
    MainWindow window(false);
    auto* popup = window.findChild<QWidget*>(QStringLiteral("EditorStatePopup"));
    QVERIFY(popup);
    auto* toolTips = window.findChild<QActionGroup*>(QStringLiteral("ToolTipAppearanceActions"));
    QVERIFY(toolTips);
    QCOMPARE(toolTips->actions().size(), 2);
    QVERIFY(toolTips->actions().at(1)->isChecked());
    auto* editor = window.findChild<Editor*>();
    QVERIFY(editor);
    editor->setAutoCalcEnabled(true);
    editor->setText(QStringLiteral("1+2"));
    const QString themed = popup->styleSheet();
    QVERIFY2(themed.contains(QStringLiteral("border-radius: %1px")
                                 .arg(UiConfig::ResultTooltipCornerRadius)),
             qPrintable(themed));

    toolTips->actions().at(0)->trigger();
    QCOMPARE(guard.settings->toolTipAppearance, Settings::ToolTipAppearanceSystem);
    QVERIFY2(popup->styleSheet().isEmpty(), qPrintable(popup->styleSheet()));
    // In dark mode the native palette replaces see-through macOS tooltip colors.
    const QPalette native = ToolTipStyleUtils::nativeToolTipPalette();
    QCOMPARE(popup->palette().color(QPalette::ToolTipBase),
             native.color(QPalette::ToolTipBase));
    QCOMPARE(popup->palette().color(QPalette::WindowText),
             native.color(QPalette::ToolTipText));

    toolTips->actions().at(1)->trigger();
    QCOMPARE(popup->styleSheet(), themed);
}

void TestSettingsUi::tooltip_appearance_switches_completion_popup_colors()
{
    MainWindowStateGuard guard;
    MainWindow window(false);
    window.resize(900, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    Editor* editor = window.findChild<Editor*>();
    QVERIFY(editor);
    const auto popupNamed = [](const QString& name) -> QWidget* {
        for (QWidget* widget : QApplication::allWidgets()) {
            if (widget->objectName() == name)
                return widget;
        }
        return nullptr;
    };
    auto* functions = qobject_cast<QTreeWidget*>(popupNamed(QStringLiteral("editorCompletionPopup")));
    QVERIFY(functions);
    const QColor themedBackground = functions->palette().color(QPalette::Base);
    const QString themedStyle = functions->styleSheet();
    QVERIFY2(themedStyle.contains(QStringLiteral("border-radius: %1px")
                                      .arg(UiConfig::CompletionPopupCornerRadius)),
             qPrintable(themedStyle));

#ifdef Q_OS_MACOS
    // The corners are drawn with smooth edges, not cut with a 1-bit mask.
    const auto checkSmoothCorners = [](QWidget* popup) {
        QVERIFY(popup->testAttribute(Qt::WA_TranslucentBackground));
        QVERIFY(popup->mask().isEmpty());
        const QImage image = popup->grab().toImage();
        QCOMPARE(image.pixelColor(0, 0).alpha(), 0);
        QCOMPARE(image.pixelColor(image.width() / 2, image.height() / 2).alpha(), 255);
        bool foundPartial = false;
        for (int i = 0; i < image.width() && i < image.height() && !foundPartial; ++i) {
            const int alpha = image.pixelColor(i, i).alpha();
            foundPartial = alpha > 0 && alpha < 255;
        }
        QVERIFY(foundPartial);
    };
#endif

    auto* toolTips = window.findChild<QActionGroup*>(QStringLiteral("ToolTipAppearanceActions"));
    QVERIFY(toolTips);
    toolTips->actions().at(0)->trigger();
    const QPalette system = QApplication::palette(functions);
    QVERIFY2(functions->styleSheet().isEmpty(), qPrintable(functions->styleSheet()));
    QCOMPARE(functions->palette().color(QPalette::Base), system.color(QPalette::Base));
    QCOMPARE(functions->palette().color(QPalette::Text), system.color(QPalette::Text));
#ifdef Q_OS_MACOS
    // Native macOS popups are rounded and show an inset, rounded selection.
    QCOMPARE(functions->frameShape(), QFrame::NoFrame);
    editor->setFocus();
    editor->setText(QStringLiteral("si"));
    editor->setCursorPosition(editor->text().size());
    QVERIFY(QMetaObject::invokeMethod(editor, "triggerAutoComplete", Qt::DirectConnection));
    QTRY_VERIFY(functions->isVisible() && functions->topLevelItemCount() > 0);
    functions->setCurrentItem(functions->topLevelItem(0));
    const QImage image = functions->viewport()->grab().toImage();
    const qreal ratio = image.devicePixelRatio();
    const QRect row = functions->visualItemRect(functions->topLevelItem(0));
    const int y = qRound(row.center().y() * ratio);
    // The selection uses the accent color, even when Qt treats the popup as inactive.
    const QList<QColor> selectionColors {
        functions->palette().color(QPalette::Active, QPalette::Accent)};
    QCOMPARE(functions->palette().color(QPalette::Inactive, QPalette::Highlight),
             selectionColors.first());
    // System colors can be stored with more precision than the 8-bit image.
    const auto isSelection = [&selectionColors](const QColor& pixel) {
        for (const QColor& color : selectionColors) {
            if (qAbs(pixel.red() - color.red()) <= 1 && qAbs(pixel.green() - color.green()) <= 1
                && qAbs(pixel.blue() - color.blue()) <= 1)
                return true;
        }
        return false;
    };
    QVERIFY(!isSelection(image.pixelColor(qRound(1 * ratio), y)));
    bool foundSelection = false;
    for (int x = 0; x < image.width() && !foundSelection; ++x)
        foundSelection = isSelection(image.pixelColor(x, y));
    QVERIFY(foundSelection);
    // The text starts inside the bar, not under its rounded end.
    QStyleOptionViewItem option;
    option.initFrom(functions->viewport());
    option.rect = functions->visualRect(functions->model()->index(0, 0));
    option.viewItemPosition = QStyleOptionViewItem::Beginning;
    option.features = QStyleOptionViewItem::HasDisplay;
    option.text = QStringLiteral("sin");
    const QRect textRect = functions->style()->subElementRect(QStyle::SE_ItemViewItemText,
                                                              &option, functions);
    QVERIFY2(textRect.left() >= option.rect.left() + 10,
             qPrintable(QStringLiteral("%1 vs %2").arg(textRect.left()).arg(option.rect.left())));
    checkSmoothCorners(functions);
    if (QTest::currentTestFailed())
        return;
    functions->hide();
    editor->setText(QString());
#else
    QCOMPARE(functions->palette().color(QPalette::Highlight), system.color(QPalette::Highlight));
    QCOMPARE(functions->frameShape(), QFrame::StyledPanel);
#endif

    editor->setFocus();
    QTest::keyClick(editor, Qt::Key_K, Qt::ControlModifier);
    QWidget* constants = nullptr;
    QTRY_VERIFY((constants = popupNamed(QStringLiteral("constantCompletionPopup"))) != nullptr
                && constants->isVisible());
    QVERIFY2(constants->styleSheet().isEmpty(), qPrintable(constants->styleSheet()));
    QCOMPARE(constants->palette().color(QPalette::Window),
             QApplication::palette(constants).color(QPalette::Window));
    auto* search = constants->findChild<QLineEdit*>();
    QVERIFY(search);
    QVERIFY2(search->styleSheet().isEmpty(), qPrintable(search->styleSheet()));
    auto* list = constants->findChild<QTreeWidget*>();
    QVERIFY(list);
    QVERIFY2(list->styleSheet().isEmpty(), qPrintable(list->styleSheet()));
#ifdef Q_OS_MACOS
    // The editor's stylesheet styles the list again, and the colors must stay.
    QCOMPARE(list->palette().color(QPalette::Inactive, QPalette::Highlight),
             list->palette().color(QPalette::Active, QPalette::Accent));
    QCOMPARE(list->palette().color(QPalette::Inactive, QPalette::HighlightedText),
             list->palette().color(QPalette::Active, QPalette::HighlightedText));
    checkSmoothCorners(constants);
    if (QTest::currentTestFailed())
        return;
#endif
    constants->hide();

    toolTips->actions().at(1)->trigger();
    QCOMPARE(functions->palette().color(QPalette::Base), themedBackground);
    QCOMPARE(functions->styleSheet(), themedStyle);
    QCOMPARE(functions->frameShape(), QFrame::NoFrame);
    QVERIFY(functions->autoFillBackground());
    QVERIFY(functions->viewport()->autoFillBackground());
}

void TestSettingsUi::macos_system_constant_popup_search_stays_rounded_data()
{
    QTest::addColumn<int>("mode");
    QTest::newRow("light") << int(Settings::SystemColorModeLight);
    QTest::newRow("dark") << int(Settings::SystemColorModeDark);
}

void TestSettingsUi::macos_system_constant_popup_search_stays_rounded()
{
#ifdef Q_OS_MACOS
    if (const QString reason = liquidGlassLineEditSkipReason(); !reason.isEmpty()) {
        QTest::qSkip(qPrintable(reason), __FILE__, __LINE__);
        return;
    }
    QFETCH(int, mode);
    MainWindowStateGuard guard;
    const auto restoreMode = qScopeGuard([&guard]() {
        guard.settings->systemColorMode = Settings::SystemColorModeFollowSystem;
        MainWindow::initializeApplicationStyle();
    });
    guard.settings->systemColorMode = static_cast<Settings::SystemColorMode>(mode);
    MainWindow::initializeApplicationStyle();
    guard.settings->toolTipAppearance = Settings::ToolTipAppearanceSystem;
    MainWindow window(false);
    window.resize(900, 600);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.raise();
    window.activateWindow();
    QVERIFY2(QTest::qWaitForWindowActive(&window),
             qPrintable(QStringLiteral("Cocoa window did not activate (application state %1)")
                        .arg(QGuiApplication::applicationState())));
    Editor* editor = window.findChild<Editor*>();
    QVERIFY(editor);
    editor->setFocus();
    QTest::keyClick(editor, Qt::Key_K, Qt::ControlModifier);
    QPointer<QWidget> popup;
    // Close the popup on failures too, before its window goes away.
    const auto closePopup = qScopeGuard([&popup]() {
        if (popup)
            popup->hide();
    });
    QTRY_VERIFY((popup = QApplication::activePopupWidget()) != nullptr);
    QCOMPARE(popup->objectName(), QStringLiteral("constantCompletionPopup"));
    auto* search = popup->findChild<QLineEdit*>(QStringLiteral("constantCompletionSearch"));
    QVERIFY(search);
    QTRY_VERIFY(search->hasFocus());
    verifyRoundedNativeLineEdit(search);
#endif
}

void TestSettingsUi::tooltip_popups_use_system_style_when_theme_is_empty()
{
    QWidget anchor;
    QLabel* label = nullptr;
    const QMargins margins(6, 4, 6, 4);
    QFrame* popup = ToolTipStyleUtils::createPopup(&anchor, QStringLiteral("testPopup"),
                                                   QStringLiteral("testPopupLabel"),
                                                   Qt::PlainText, &label, false, margins);
    QVERIFY(popup);
    QVERIFY(label);
    const ToolTipStyleUtils::PopupTheme themed {QColor(QStringLiteral("#203040")),
                                                QColor(QStringLiteral("#f0f0f0")),
                                                QColor(QStringLiteral("#405060")), 8};
    ToolTipStyleUtils::applyPopupTheme(popup, label, &anchor, themed);
    const QString themedStyle = popup->styleSheet();
    QVERIFY(themedStyle.contains(QStringLiteral("#203040")));

    ToolTipStyleUtils::applyPopupTheme(popup, label, &anchor, {});
    QVERIFY2(popup->styleSheet().isEmpty(), qPrintable(popup->styleSheet()));
    // In dark mode the native palette replaces see-through macOS tooltip colors.
    const QPalette native = ToolTipStyleUtils::nativeToolTipPalette();
    QCOMPARE(popup->palette().color(QPalette::ToolTipBase),
             native.color(QPalette::ToolTipBase));
    QCOMPARE(label->palette().color(QPalette::WindowText),
             native.color(QPalette::ToolTipText));
    QCOMPARE(popup->font(), QToolTip::font());

    ToolTipStyleUtils::applyPopupTheme(popup, label, &anchor, themed);
    QCOMPARE(popup->styleSheet(), themedStyle);
    QCOMPARE(popup->layout()->contentsMargins(), margins);
    QCOMPARE(popup->windowOpacity(), 1.0);
}

void TestSettingsUi::session_close_button_tooltip_keeps_system_style()
{
    MainWindowStateGuard guard;
    guard.settings->toolTipAppearance = Settings::ToolTipAppearanceSystem;
    MainWindow window(false);
    window.show();
    QCoreApplication::processEvents();

    auto* closeButton = window.findChild<QToolButton*>(QStringLiteral("SessionTabCloseButton"));
    QVERIFY(closeButton);
    auto* tabBar = qobject_cast<QTabBar*>(closeButton->parentWidget());
    QVERIFY(tabBar);
    QEvent enter(QEvent::Enter);
    QCoreApplication::sendEvent(closeButton, &enter);
    QCoreApplication::processEvents();
    auto* popup = tabBar->findChild<QFrame*>(QStringLiteral("sessionTabToolTipPopup"));
    QVERIFY(popup);
    const auto hidePopup = qScopeGuard([popup]() { popup->hide(); });
    QVERIFY(popup->isVisible());
    auto* label = popup->findChild<QLabel*>(QStringLiteral("sessionTabToolTipPopupLabel"));
    QVERIFY(label);

    // The tab strip styles its row. That rule must not reach the popup.
    const QImage image = popup->grab().toImage();
    QVERIFY(!image.isNull());
    const QPoint inside = label->geometry().topLeft() + QPoint(1, 1);
    QVERIFY(image.rect().contains(inside));
    QVERIFY2(image.pixelColor(inside).name()
                 != tabBar->palette().color(QPalette::Window).name(),
             qPrintable(image.pixelColor(inside).name()));
}

void TestSettingsUi::system_tooltip_palette_follows_color_mode()
{
    const QPalette original = QToolTip::palette();
    const auto restore = qScopeGuard([original]() { QToolTip::setPalette(original); });
    const QPalette system = QApplication::palette();
    const bool systemDark = system.color(QPalette::Window).lightness()
        < system.color(QPalette::WindowText).lightness();

    // macOS dark mode: a see-through white base with black text.
    QPalette translucent = original;
    translucent.setColor(QPalette::ToolTipBase, QColor(255, 255, 255, 64));
    translucent.setColor(QPalette::ToolTipText, Qt::black);
    QToolTip::setPalette(translucent);
    QPalette palette = ToolTipStyleUtils::nativeToolTipPalette();
    QCOMPARE(palette.color(QPalette::ToolTipBase), system.color(QPalette::Base));
    QCOMPARE(palette.color(QPalette::Window), system.color(QPalette::Base));
    QCOMPARE(palette.color(QPalette::ToolTipText), system.color(QPalette::Text));

    // A forced color mode: tooltip colors from the other mode.
    QPalette mismatched = original;
    mismatched.setColor(QPalette::ToolTipBase, systemDark ? QColor(255, 255, 220) : QColor(30, 30, 30));
    mismatched.setColor(QPalette::ToolTipText, systemDark ? Qt::black : Qt::white);
    QToolTip::setPalette(mismatched);
    palette = ToolTipStyleUtils::nativeToolTipPalette();
    QCOMPARE(palette.color(QPalette::ToolTipBase), system.color(QPalette::Base));
    QCOMPARE(palette.color(QPalette::ToolTipText), system.color(QPalette::Text));

    // Matching opaque colors stay as the platform gives them.
    QPalette matching = original;
    const QColor base = systemDark ? QColor(40, 40, 40) : QColor(255, 255, 220);
    const QColor text = systemDark ? QColor(Qt::white) : QColor(Qt::black);
    matching.setColor(QPalette::ToolTipBase, base);
    matching.setColor(QPalette::ToolTipText, text);
    QToolTip::setPalette(matching);
    palette = ToolTipStyleUtils::nativeToolTipPalette();
    QCOMPARE(palette.color(QPalette::ToolTipBase), base);
    QCOMPARE(palette.color(QPalette::ToolTipText), text);
}

void TestSettingsUi::settings_reset_restores_persisted_defaults()
{
    Settings* settings = Settings::instance();
    const QString path = Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini");
    QSettings persisted(path, QSettings::IniFormat);
    persisted.remove(QStringLiteral("SpeedCrunch"));
    persisted.sync();
    settings->load();
    settings->save();

    QMap<QString, QVariant> defaults;
    persisted.sync();
    for (const QString& key : persisted.allKeys())
        defaults.insert(key, persisted.value(key));

    settings->language = QStringLiteral("pt_PT");
    settings->autoAns = true;
    settings->autoCalc = false;
    settings->autoCompletion = false;
    settings->inputDigitGrouping = false;
    settings->numberFormatStyle = Settings::NumberFormatIndianCommaDot;
    settings->applyNumberFormatStyle();
    settings->resultFormat = 'h';
    settings->resultPrecision = 2;
    settings->imaginaryUnit = 'j';
    settings->resultRoundingMode = Settings::ResultRoundingHalfEven;
    settings->unitNegativeExponentStyle = Settings::UnitNegativeExponentFraction;
    settings->colorScheme = QStringLiteral("Custom");
    settings->customColorSchemeJson = QStringLiteral("{}");
    settings->menuAppearance = Settings::MenuAppearanceSpeedCrunch;
    settings->keypadMode = Settings::KeypadModeCustom;
    settings->keypadZoomPercent = 200;
    settings->customKeypad.buttons.clear();
    settings->windowGeometry = QByteArray("old geometry");
    settings->windowState = QByteArray("old dock layout");
    settings->sessionLayoutJson = QStringLiteral("{\"windows\":[]}");
    settings->startupUserDefinitions = QStringLiteral("saved_variable=7");
    settings->save();
    persisted.setValue(QStringLiteral("SpeedCrunch/General/HistoryNavigationWithUpDown"), false);
    persisted.setValue(QStringLiteral("SpeedCrunch/Format/Precision"), 3);
    persisted.setValue(QStringLiteral("UpdateCheck/TestMetadata"), 42);
    persisted.sync();

    QVERIFY(settings->resetToDefaults());
    settings->load();
    QCOMPARE(settings->startupUserDefinitions, QStringLiteral("saved_variable=7"));
    QCOMPARE(runtimeResultRoundingMode(), char(Settings::ResultRoundingHalfAwayFromZero));
    QCOMPARE(runtimeUnitNegativeExponentStyle(), char(Settings::UnitNegativeExponentSuperscript));
    settings->save();
    persisted.sync();
    defaults[QStringLiteral("SpeedCrunch/Layout/SessionLayoutJson")] = QStringLiteral("{\"windows\":[]}");
    defaults[QStringLiteral("UpdateCheck/TestMetadata")] = 42;
    QMap<QString, QVariant> actual;
    for (const QString& key : persisted.allKeys())
        actual.insert(key, persisted.value(key));
    QCOMPARE(actual, defaults);
}

void TestSettingsUi::settings_reset_can_be_cancelled_data()
{
    QTest::addColumn<bool>("useEscape");
    QTest::newRow("no-button") << false;
    QTest::newRow("escape") << true;
}

void TestSettingsUi::settings_reset_can_be_cancelled()
{
    QFETCH(bool, useEscape);
    Settings* settings = Settings::instance();
    settings->autoAns = true;
    settings->numberFormatStyle = Settings::NumberFormatIndianCommaDot;
    settings->applyNumberFormatStyle();
    MainWindow window;
    settings->save();
    QFile persisted(Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini"));
    QVERIFY(persisted.open(QIODevice::ReadOnly));
    const QByteArray before = persisted.readAll();
    persisted.close();
    QAction* action = window.findChild<QAction*>(QStringLiteral("ResetAllSettingsAction"));
    QVERIFY(action);
    QTimer::singleShot(0, &window, [useEscape]() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        QCOMPARE(dialog->defaultButton(), dialog->button(QMessageBox::No));
        if (useEscape)
            QTest::keyClick(dialog, Qt::Key_Escape);
        else
            dialog->button(QMessageBox::No)->click();
    });
    action->trigger();
    QVERIFY(settings->autoAns);
    QCOMPARE(settings->numberFormatStyle, Settings::NumberFormatIndianCommaDot);
    QVERIFY(persisted.open(QIODevice::ReadOnly));
    QCOMPARE(persisted.readAll(), before);
}

void TestSettingsUi::settings_reset_updates_all_windows_and_preserves_sessions()
{
    Settings* settings = Settings::instance();
    settings->autoAns = true;
    settings->autoCalc = false;
    settings->autoCompletion = false;
    settings->inputDigitGrouping = false;
    settings->syntaxHighlighting = false;
    settings->hoverHighlightResults = false;
    settings->numberFormatStyle = Settings::NumberFormatIndianCommaDot;
    settings->applyNumberFormatStyle();
    settings->resultFormat = 'h';
    settings->resultPrecision = 2;
    settings->imaginaryUnit = 'j';
    settings->angleUnit = 'd';
    settings->resultRoundingMode = Settings::ResultRoundingHalfEven;
    settings->unitNegativeExponentStyle = Settings::UnitNegativeExponentFraction;
    settings->keypadMode = Settings::KeypadModeScientificNarrow;
    settings->keypadZoomPercent = 200;
    settings->constantsDockVisible = true;
    settings->constantsDockSearchText = QStringLiteral("old filter");
    settings->menuAppearance = Settings::MenuAppearanceSpeedCrunch;
    settings->colorScheme = QStringLiteral("Terminal");
    QFont customFont;
    customFont.setPointSize(24);
    settings->displayFont = customFont.toString();
    MainWindow first(false);
    MainWindow second(false);
    auto* floatingConstants = first.findChild<QDockWidget*>(QStringLiteral("ConstantsDock"));
    QVERIFY(floatingConstants);
    floatingConstants->setFloating(true);
    QVERIFY(QMetaObject::invokeMethod(&first, "splitActivePaneRight", Qt::DirectConnection));
    const QList<Editor*> editors = first.findChildren<Editor*>() + second.findChildren<Editor*>();
    const QList<ResultDisplay*> displays = first.findChildren<ResultDisplay*>() + second.findChildren<ResultDisplay*>();
    QVERIFY(editors.size() >= 3);
    settings->startupUserDefinitions = QStringLiteral("saved_variable=7");
    QFile originalDefinitions(Settings::getDataPath() + QStringLiteral("/definitions.json"));
    const bool hadDefinitions = originalDefinitions.exists();
    QByteArray originalContents;
    if (hadDefinitions) {
        QVERIFY(originalDefinitions.open(QIODevice::ReadOnly));
        originalContents = originalDefinitions.readAll();
        originalDefinitions.close();
    }
    const auto restoreDefinitions = qScopeGuard([&]() {
        if (hadDefinitions)
            writeFile(originalDefinitions.fileName(), originalContents);
        else
            QFile::remove(originalDefinitions.fileName());
    });
    UserDefinitions::saveFrom(settings);
    QFile definitions(Settings::getDataPath() + QStringLiteral("/definitions.json"));
    QVERIFY(definitions.open(QIODevice::ReadOnly));
    const QByteArray savedDefinitions = definitions.readAll();
    definitions.close();
    QMap<const Session*, QJsonObject> histories;
    for (ResultDisplay* display : displays) {
        Session* session = const_cast<Session*>(display->session());
        QVERIFY(session);
        if (histories.contains(session))
            continue;
        session->addHistoryEntry(HistoryEntry(QStringLiteral("6*7"), Quantity(42)));
        session->addVariable(Variable(QStringLiteral("kept_variable"), Quantity(7)));
        QJsonObject entry;
        session->historyEntryAtRef(0).serialize(entry);
        histories.insert(session, entry);
    }
    QMap<ResultDisplay*, QString> displayTexts;
    for (ResultDisplay* display : displays) {
        display->refresh();
        displayTexts.insert(display, display->toPlainText());
    }
    for (Editor* editor : editors)
        editor->setText(QStringLiteral("1234567+8"));
    QMap<Editor*, QString> editorTexts;
    for (Editor* editor : editors)
        editorTexts.insert(editor, editor->text());

    QAction* action = first.findChild<QAction*>(QStringLiteral("ResetAllSettingsAction"));
    QVERIFY(action);
    QTimer::singleShot(0, &first, []() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::Yes)->click();
    });
    action->trigger();
    QCoreApplication::processEvents();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCOMPARE(topLevelMainWindows().size(), 2);
    QCOMPARE(settings->resultFormat, 'f');
    QCOMPARE(settings->resultPrecision, -1);
    QCOMPARE(settings->imaginaryUnit, 'i');
    QCOMPARE(settings->angleUnit, 'r');
    QCOMPARE(settings->numberFormatStyle, Settings::NumberFormatNoGroupingDot);
    QVERIFY(!settings->autoAns);
    QVERIFY(settings->autoCalc);
    QVERIFY(settings->autoCompletion);
    QVERIFY(settings->syntaxHighlighting);
    QVERIFY(settings->hoverHighlightResults);
    QCOMPARE(settings->menuAppearance, Settings::MenuAppearanceSystem);
    QCOMPARE(settings->colorScheme, QStringLiteral("One Dark"));
    QCOMPARE(CMath::imaginaryUnitSymbol(), QChar('i'));
    Keypad defaultKeypad(Keypad::LayoutModeScientificWide);
    // Reset applies the Classic style preset, like a first launch.
    defaultKeypad.setAppearance(Keypad::Classic);
    for (MainWindow* window : {&first, &second}) {
        QVERIFY(window->findChild<QAction*>(QStringLiteral("InputDigitGroupingAction"))->isChecked());
        for (QActionGroup* group : window->findChildren<QActionGroup*>()) {
            if (!group->isExclusive())
                continue;
            int checkedCount = 0;
            for (QAction* groupedAction : group->actions())
                checkedCount += groupedAction->isChecked() ? 1 : 0;
            QVERIFY(checkedCount <= 1);
        }
        auto* constants = window->findChild<ConstantsWidget*>();
        QVERIFY(constants);
        QVERIFY(constants->searchText().isEmpty());
        QVERIFY(window->findChild<QDockWidget*>(QStringLiteral("ConstantsDock"))->isHidden());
        QVERIFY(!window->findChild<QDockWidget*>(QStringLiteral("ConstantsDock"))->isFloating());
        auto* keypad = window->findChild<Keypad*>();
        QVERIFY(keypad);
        QCOMPARE(keypad->sizeHint(), defaultKeypad.sizeHint());
    }
    for (Editor* editor : editors) {
        QCOMPARE(editor->text(), editorTexts.value(editor));
        QCOMPARE(editor->font().pointSize(), QFont().pointSize());
    }
    for (ResultDisplay* display : displays) {
        QVERIFY(histories.contains(display->session()));
        QVERIFY(display->session()->hasVariable(QStringLiteral("kept_variable")));
        QCOMPARE(display->session()->historySize(), 1);
        QCOMPARE(display->toPlainText(), displayTexts.value(display));
        QJsonObject entry;
        display->session()->historyEntryAtRef(0).serialize(entry);
        QCOMPARE(entry, histories.value(display->session()));
    }
    QCOMPARE(settings->startupUserDefinitions, QStringLiteral("saved_variable=7"));
    QVERIFY(definitions.open(QIODevice::ReadOnly));
    QCOMPARE(definitions.readAll(), savedDefinitions);
    settings->load();
    QCOMPARE(settings->keypadMode, Settings::KeypadModeScientificWide);
    QCOMPARE(settings->keypadZoomPercent, 100);
    QCOMPARE(settings->numberFormatStyle, Settings::NumberFormatNoGroupingDot);
    QVERIFY(!settings->sessionLayoutJson.isEmpty());
    QVERIFY(QApplication::activeModalWidget() == nullptr);
    QCOMPARE(first.findChildren<Editor*>().size() + second.findChildren<Editor*>().size(), editors.size());
}

void TestSettingsUi::ui_test_fixture_resets_persisted_layout()
{
    Settings* settings = Settings::instance();
    settings->sessionLayoutJson = QStringLiteral("{\"windows\":[{\"id\":\"stale-window\"}]}");
    settings->windowState = QByteArray("stale dock state");
    settings->keypadMode = Settings::KeypadModeScientificNarrow;
    settings->save();

    const QString root = QString::fromUtf8(qgetenv("SPEEDCRUNCH_UI_TEST_STORAGE"));
    QVERIFY(!root.isEmpty());
    for (const QString& path : {Settings::getConfigPath(), Settings::getDataPath(),
                                Settings::getCachePath()})
        QVERIFY(path.startsWith(root + QLatin1Char('/')));

    UiTestFixture::resetSettings();
    QVERIFY(settings->sessionLayoutJson.isEmpty());
    QVERIFY(settings->windowState.isEmpty());
    QVERIFY(!settings->windowPositionSave);
    QSettings persisted(Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini"),
                        QSettings::IniFormat);
    QVERIFY(!persisted.contains(QStringLiteral("SpeedCrunch/Layout/SessionLayoutJson")));

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QCoreApplication::processEvents();
    QCOMPARE(topLevelMainWindows().size(), 1);
    QVERIFY(QApplication::activeModalWidget() == nullptr);
}

void TestSettingsUi::manual_preserves_text_weights_and_emphasis()
{
    const QFont originalFont = QApplication::font();
    const auto restoreFont = qScopeGuard([originalFont]() {
        QApplication::setFont(originalFont);
    });
    QFont boldApplicationFont = originalFont;
    boldApplicationFont.setWeight(QFont::Bold);
    QApplication::setFont(boldApplicationFont);

    ManualWindow manual;
    manual.browser()->setHtml(QStringLiteral(
        "<h1>Heading</h1><p>Body text <strong>Bold emphasis</strong> "
        "<em>Italic emphasis</em> <a href=\"qrc:/manual/en_US/next.html\">Link</a></p>"));

    const auto textFont = [&manual](const QString& text) {
        return manual.browser()->document()->find(text).charFormat().font()
            .resolve(manual.browser()->document()->defaultFont());
    };
    QCOMPARE(textFont(QStringLiteral("Body text")).weight(), QFont::Normal);
    QCOMPARE(textFont(QStringLiteral("Link")).weight(), QFont::Normal);
    QCOMPARE(textFont(QStringLiteral("Heading")).weight(), QFont::Bold);
    QCOMPARE(textFont(QStringLiteral("Bold emphasis")).weight(), QFont::Bold);
    QVERIFY(textFont(QStringLiteral("Italic emphasis")).italic());
    QVERIFY(!textFont(QStringLiteral("Body text")).italic());
#ifdef Q_OS_MACOS
    QVERIFY(textFont(QStringLiteral("Body text")).styleStrategy() & QFont::NoSubpixelAntialias);
    QVERIFY(textFont(QStringLiteral("Bold emphasis")).styleStrategy() & QFont::NoSubpixelAntialias);
#endif
}

void TestSettingsUi::calculation_settings_dialog_matches_notation_precision_layout()
{
    EvaluationContext context;
    context.main.fmt = 'f';
    context.main.prec = 3;
    context.angle = 'd';
    context.extras.append(ResultLineContext{'e', 5, ComplexForm::Default});

    ResultSlotsDialog dialog(QStringLiteral("Calculation Settings"), context);
    QCOMPARE(dialog.windowTitle(), QStringLiteral("Calculation Settings"));

    const QList<QLabel*> labels = dialog.findChildren<QLabel*>();
    for (QLabel* label : labels)
        QVERIFY(label->text() != QStringLiteral("Angle Mode"));

    const EvaluationContext updated = dialog.evaluationContext(context);
    QCOMPARE(updated.angle, 'd');
    QCOMPARE(updated.main.fmt, 'f');
    QCOMPARE(updated.main.prec, 3);
    QCOMPARE(updated.extras.size(), 1);
    QCOMPARE(updated.extras.at(0).fmt, 'e');
    QCOMPARE(updated.extras.at(0).prec, 5);
}

void TestSettingsUi::definition_import_counts_and_overwrites_session_symbols()
{
    class DefinitionTranslator : public QTranslator {
    public:
        bool isEmpty() const override { return false; }
        QString translate(const char* context, const char* text, const char*, int) const override
        {
            if (qstrcmp(context, "MainWindow") == 0 && qstrcmp(text, "Global User Variable") == 0)
                return QStringLiteral("Translated variable label");
            return {};
        }
    } translator;
    QVERIFY(QCoreApplication::installTranslator(&translator));
    const auto restoreTranslator = qScopeGuard([&]() { QCoreApplication::removeTranslator(&translator); });
    auto& globals = GlobalSymbols::instance();
    const auto savedNames = globals.userDefinitionNames();
    const auto restoreGlobals = qScopeGuard([&]() { globals.restoreUserDefinitionNames(savedNames); });

    Session target;
    Evaluator* evaluator = target.evaluator();
    evaluator->setVariable(QStringLiteral("localdefinition"), Quantity(3));

    const auto withoutOverwrite = UserDefinitions::importInto(target, QStringLiteral(
        "localdefinition=4\n\n? Comment\naddeddefinition=2**3 ? Keep ** here\n1+1\n"
        "importedfunction(x;y)=x+y\n[importedunit]=2[metre]"), false);
    QCOMPARE(withoutOverwrite.variables, 1);
    QCOMPARE(withoutOverwrite.functions, 1);
    QCOMPARE(withoutOverwrite.units, 1);
    QCOMPARE(withoutOverwrite.ignoredLineNumbers, (QList<int>{1, 5}));
    QCOMPARE(evaluator->getVariable(QStringLiteral("localdefinition")).value(), Quantity(3));
    const Variable added = evaluator->getVariable(QStringLiteral("addeddefinition"));
    QCOMPARE(added.value(), Quantity(8));
    QCOMPARE(added.description(), QStringLiteral("Keep ** here %1 Translated variable label").arg(UnicodeChars::MiddleDot));

    const auto withOverwrite = UserDefinitions::importInto(target, QStringLiteral(
        "localdefinition=4\nlocaldefinition=5\nlocaldefinition=[metre]+[second]"), true);
    QCOMPARE(withOverwrite.variables, 2);
    QCOMPARE(withOverwrite.ignoredLineNumbers, QList<int>{3});
    QCOMPARE(evaluator->getVariable(QStringLiteral("localdefinition")).value(), Quantity(5));
    QVERIFY(evaluator->isGlobalUserVariable(QStringLiteral("localdefinition")));
    QVERIFY(!evaluator->hasVariable(QStringLiteral("addeddefinition")));
}

void TestSettingsUi::definition_import_check_preserves_session_and_globals()
{
    auto& globals = GlobalSymbols::instance();
    const auto savedNames = globals.userDefinitionNames();
    const auto restoreGlobals = qScopeGuard([&]() { globals.restoreUserDefinitionNames(savedNames); });
    Session target;
    const auto original = UserDefinitions::importInto(target, QStringLiteral(
        "protectedvariable=9\nprotectedfunction(x)=2*x\n[protectedunit]=3[metre]"), true);
    QVERIFY(original.ignoredLineNumbers.isEmpty());

    Evaluator* evaluator = target.evaluator();
    const QString expression = QStringLiteral("protectedvariable+ans");
    evaluator->setVariable(QStringLiteral("ans"), Quantity(17), Variable::BuiltIn);
    evaluator->setExpression(expression);
    target.setEditorText(expression);

    const auto checked = UserDefinitions::importInto(target, QStringLiteral(
        "checkedvariable=4\ncheckedfunction(x)=x+1\n[checkedunit]=[metre]\n1+1"),
        true, UserDefinitions::ImportMode::Check);
    QCOMPARE(checked.variables, 1);
    QCOMPARE(checked.functions, 1);
    QCOMPARE(checked.units, 1);
    QCOMPARE(checked.ignoredLineNumbers, QList<int>{4});

    QCOMPARE(target.editorText(), expression);
    QCOMPARE(evaluator->expression(), expression);
    QCOMPARE(evaluator->getVariable(QStringLiteral("ans")).value(), Quantity(17));
    QVERIFY(!evaluator->hasVariable(QStringLiteral("checkedvariable")));
    QVERIFY(!evaluator->hasUserFunction(QStringLiteral("checkedfunction")));
    QVERIFY(!evaluator->hasUserUnit(QStringLiteral("checkedunit")));
    QVERIFY(!globals.isUserVariable(QStringLiteral("checkedvariable")));
    QVERIFY(!globals.isUserFunction(QStringLiteral("checkedfunction")));
    QVERIFY(!globals.isUserUnit(QStringLiteral("checkedunit")));
    QVERIFY(globals.isUserVariable(QStringLiteral("protectedvariable")));
    QVERIFY(globals.isUserFunction(QStringLiteral("protectedfunction")));
    QVERIFY(globals.isUserUnit(QStringLiteral("protectedunit")));
    QCOMPARE(evaluator->getVariable(QStringLiteral("protectedvariable")).value(), Quantity(9));
}

void TestSettingsUi::user_definitions_menu_opens_working_dialog_data()
{
    QTest::addColumn<QString>("operation");
    QTest::newRow("cancel") << QStringLiteral("Cancel");
    QTest::newRow("validate") << QStringLiteral("Validate");
    QTest::newRow("apply") << QStringLiteral("Apply");
    QTest::newRow("ok") << QStringLiteral("OK");
    QTest::newRow("ok-with-errors") << QStringLiteral("OK with errors");
}

void TestSettingsUi::user_definitions_menu_opens_working_dialog()
{
    QFETCH(QString, operation);
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    settings->sessionLayoutJson.clear();
    settings->windowState.clear();
    settings->windowGeometry.clear();

    const QString oldDefinitions = settings->startupUserDefinitions;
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
        settings->startupUserDefinitions = oldDefinitions;
        if (hadDefinitionsFile)
            writeFile(definitionsPath, oldFileContents);
        else
            QFile::remove(definitionsPath);
    });
    Q_UNUSED(restoreDefinitions);

    const QString original = QStringLiteral("dialogexisting=7");
    // The last line has an error.
    const QString withError = QStringLiteral("dialogvalue=42\ndialogfunction(x)=x+1\n[dialogunit]=[metre]\n1+1");
    const bool keepsError = operation == QLatin1String("Validate") || operation == QLatin1String("OK with errors");
    const QString edited = keepsError ? withError : withError.section(QLatin1Char('\n'), 0, 2);
    settings->startupUserDefinitions = original;
    UserDefinitions::saveFrom(settings);
    QVERIFY2(QFileInfo::exists(definitionsPath), qPrintable(definitionsPath));

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(display != nullptr);
    const Evaluator* evaluator = display->session()->evaluator();
    QVERIFY(evaluator->hasVariable(QStringLiteral("dialogexisting")));

    // The Settings dialog opens the editor through this action.
    QAction* action = nullptr;
    for (QAction* candidate : window.findChildren<QAction*>()) {
        if (candidate->property("keyBindingId").toString() == QLatin1String("sessionImportUserDefinitions"))
            action = candidate;
    }
    QVERIFY(action != nullptr);
    QCOMPARE(action->text(), QStringLiteral("User &Definitions..."));

    // The action opens the User Definitions section of the Settings dialog.
    action->trigger();
    SettingsDialog* dialog = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets()) {
        if (auto* candidate = qobject_cast<SettingsDialog*>(widget); candidate && candidate->isVisible())
            dialog = candidate;
    }
    QVERIFY(dialog != nullptr);
    const auto closeDialog = qScopeGuard([dialog]() {
        if (dialog->isVisible())
            dialog->reject();
    });
    QPlainTextEdit* editor = dialog->findChild<QPlainTextEdit*>(QStringLiteral("UserDefinitionsEditor"));
    QPlainTextEdit* lineNumbers = dialog->findChild<QPlainTextEdit*>(QStringLiteral("UserDefinitionsLineNumbers"));
    QDialogButtonBox* buttons = dialog->findChild<QDialogButtonBox*>(QStringLiteral("SettingsButtons"));
    QVERIFY(editor != nullptr && editor->isVisible());
    QVERIFY(lineNumbers != nullptr);
    QVERIFY(buttons != nullptr);
    QCOMPARE(editor->toPlainText(), original);
    editor->setPlainText(edited);
    QCOMPARE(lineNumbers->toPlainText(), keepsError ? QStringLiteral("1\n2\n3\n4") : QStringLiteral("1\n2\n3"));

    bool visitedResults = false;
    if (operation == QLatin1String("Cancel")) {
        buttons->button(QDialogButtonBox::Cancel)->click();
    } else if (operation == QLatin1String("OK")) {
        buttons->button(QDialogButtonBox::Ok)->click();
    } else if (operation == QLatin1String("OK with errors")) {
        // OK checks the definitions first. Errors keep the dialog open.
        QTimer::singleShot(0, dialog, [&]() {
            QMessageBox* message = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            QVERIFY(message != nullptr);
            const auto closeMessage = qScopeGuard([message]() { message->accept(); });
            Q_UNUSED(closeMessage);
            QCOMPARE(message->icon(), QMessageBox::Warning);
            QVERIFY(message->informativeText().contains(QLatin1Char('4')));
            visitedResults = true;
        });
        buttons->button(QDialogButtonBox::Ok)->click();
        QVERIFY(dialog->isVisible());
        QVERIFY(dialog->hasPendingChanges());
        QCOMPARE(editor->textCursor().blockNumber(), 3);
        buttons->button(QDialogButtonBox::Cancel)->click();
    } else if (operation == QLatin1String("Apply")) {
        buttons->button(QDialogButtonBox::Apply)->click();
        QVERIFY(dialog->isVisible());
        QVERIFY(evaluator->hasVariable(QStringLiteral("dialogvalue")));
        QCOMPARE(settings->startupUserDefinitions, edited);
        buttons->button(QDialogButtonBox::Ok)->click();
    } else {
        // Validate tries the definitions without applying them.
        QTimer::singleShot(0, dialog, [&]() {
            QMessageBox* results = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            QVERIFY(results != nullptr);
            const auto closeResults = qScopeGuard([results]() { results->accept(); });
            Q_UNUSED(closeResults);
            QVERIFY(results->text().contains(QStringLiteral("Imported variables: 1")));
            QVERIFY(results->text().contains(QStringLiteral("Imported functions: 1")));
            QVERIFY(results->text().contains(QStringLiteral("Imported units: 1")));
            QVERIFY(results->text().contains(QStringLiteral("Line numbers with errors: 4")));
            visitedResults = true;
        });
        QPushButton* validate = dialog->findChild<QPushButton*>(QStringLiteral("ValidateUserDefinitionsButton"));
        QVERIFY(validate != nullptr);
        validate->click();
        QVERIFY(dialog->isVisible());
        QVERIFY(!evaluator->hasVariable(QStringLiteral("dialogvalue")));
        QCOMPARE(settings->startupUserDefinitions, original);
        buttons->button(QDialogButtonBox::Cancel)->click();
    }
    QCOMPARE(visitedResults, keepsError);

    const bool saved = operation == QLatin1String("OK") || operation == QLatin1String("Apply");
    QCOMPARE(evaluator->hasVariable(QStringLiteral("dialogvalue")), saved);
    QCOMPARE(evaluator->hasUserFunction(QStringLiteral("dialogfunction")), saved);
    QCOMPARE(evaluator->hasUserUnit(QStringLiteral("dialogunit")), saved);
    QCOMPARE(evaluator->hasVariable(QStringLiteral("dialogexisting")), !saved);
    QCOMPARE(settings->startupUserDefinitions, saved ? edited : original);
    UserDefinitions::loadInto(settings);
    QCOMPARE(settings->startupUserDefinitions, saved ? edited : original);
}

void TestSettingsUi::user_definitions_load_after_session_restore_data()
{
    QTest::addColumn<QString>("layoutKind");
    QTest::newRow("single-session") << QStringLiteral("single");
    QTest::newRow("tabs") << QStringLiteral("tabs");
    QTest::newRow("split-panes") << QStringLiteral("split");
    QTest::newRow("multiple-windows") << QStringLiteral("windows");
}

void TestSettingsUi::user_definitions_load_after_session_restore()
{
    QFETCH(QString, layoutKind);
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    Settings* settings = guard.settings;
    const QString oldDefinitions = settings->startupUserDefinitions;
    const auto restoreDefinitions = qScopeGuard([&]() {
        settings->startupUserDefinitions = oldDefinitions;
    });
    settings->startupUserDefinitions.clear();
    settings->sessionLayoutJson.clear();
    settings->openPrivateTabOnStartup = false;
    settings->variablesDockVisible = true;
    settings->userFunctionsDockVisible = true;
    settings->userUnitsDockVisible = true;

    const QStringList names = layoutKind == QLatin1String("single")
        ? QStringList { QStringLiteral("Untitled-1") }
        : QStringList { QStringLiteral("Saved-A"), QStringLiteral("Saved-B") };
    QVERIFY(QDir().mkpath(QFileInfo(storage.path(names.first())).absolutePath()));
    for (const QString& name : names) {
        Session saved;
        QVERIFY(saved.deSerialize(sessionJson(name), false));
        Evaluator* evaluator = saved.evaluator();
        for (const QString& expression : {QStringLiteral("startupvalue=7"),
                                         QStringLiteral("startupfunction(x)=x+1"),
                                         QStringLiteral("[startupunit]=2[metre]"),
                                         QStringLiteral("localonly=19")}) {
            evaluator->setExpression(expression);
            evaluator->setAllowGlobalUserDefinitionsOverride(true);
            evaluator->eval();
            QVERIFY2(evaluator->error().isEmpty(), qPrintable(evaluator->error()));
        }
        evaluator->setAllowGlobalUserDefinitionsOverride(false);
        QJsonObject json;
        saved.serialize(json);
        const QString path = layoutKind == QLatin1String("single")
            ? QDir(Settings::getDataPath()).filePath(QStringLiteral("history.json"))
            : storage.path(name);
        writeFile(path, QJsonDocument(json).toJson());
    }

    if (layoutKind != QLatin1String("single")) {
        QJsonObject first = startupSessionWindow(names.first(), QStringLiteral("first"));
        const QJsonObject second = startupSessionWindow(names.last(), QStringLiteral("second"));
        QJsonArray windows;
        if (layoutKind == QLatin1String("windows")) {
            windows = QJsonArray { first, second };
        } else {
            QJsonObject firstRoot = first.value(QStringLiteral("root")).toObject();
            const QJsonObject secondRoot = second.value(QStringLiteral("root")).toObject();
            if (layoutKind == QLatin1String("tabs")) {
                QJsonArray tabs = firstRoot.value(QStringLiteral("tabs")).toArray();
                tabs.append(secondRoot.value(QStringLiteral("tabs")).toArray().first());
                firstRoot.insert(QStringLiteral("tabs"), tabs);
            } else {
                firstRoot.insert(QStringLiteral("type"), QStringLiteral("pane"));
                QJsonObject secondPane = secondRoot;
                secondPane.insert(QStringLiteral("type"), QStringLiteral("pane"));
                firstRoot = QJsonObject {
                    { QStringLiteral("type"), QStringLiteral("split") },
                    { QStringLiteral("orientation"), QStringLiteral("horizontal") },
                    { QStringLiteral("active"), names.first() },
                    { QStringLiteral("children"), QJsonArray { firstRoot, secondPane } }
                };
            }
            first.insert(QStringLiteral("root"), firstRoot);
            windows.append(first);
        }
        settings->sessionLayoutJson = QString::fromUtf8(QJsonDocument(QJsonObject {
            { QStringLiteral("scheme"), 1 },
            { QStringLiteral("kind"), QStringLiteral("session-layout") },
            { QStringLiteral("activeWindow"), QStringLiteral("first") },
            { QStringLiteral("windows"), windows }
        }).toJson());
    }

    settings->startupUserDefinitions = QStringLiteral(
        "startupvalue=42\nstartupfunction(x)=2*x\n[startupunit]=3[metre]");
    UserDefinitions::saveFrom(settings);
    MainWindow restored;
    const auto cleanupWindows = qScopeGuard([&]() {
        for (MainWindow* window : topLevelMainWindows()) {
            if (window != &restored)
                delete window;
        }
    });
    restored.show();
    QTRY_COMPARE(topLevelMainWindows().size(), layoutKind == QLatin1String("windows") ? 2 : 1);
    QStringList checkedNames;
    for (MainWindow* window : topLevelMainWindows()) {
        QTRY_COMPARE(window->findChild<ResultDisplay*>()->session()->historySize(), 1);
        const int paneCount = layoutKind == QLatin1String("split") ? 2 : 1;
        QCOMPARE(window->findChildren<ResultDisplay*>().size(), paneCount);
        for (ResultDisplay* display : window->findChildren<ResultDisplay*>()) {
            QTabBar* tabs = tabBarForDisplay(display);
            QVERIFY(tabs);
            for (int index = 0; index < tabs->count(); ++index) {
                tabs->setCurrentIndex(index);
                Session* session = const_cast<Session*>(display->session());
                checkedNames.append(session->name());
                QCOMPARE(session->historySize(), 1);
                Evaluator* evaluator = session->evaluator();
                const QStringList expressions {
                    QStringLiteral("startupvalue"), QStringLiteral("startupfunction(startupvalue)"),
                    QStringLiteral("[startupunit]/[metre]"), QStringLiteral("localonly"),
                    QStringLiteral("ans")
                };
                const QList<int> expected { 42, 84, 3, 19, 42 };
                for (int i = 0; i < expressions.size(); ++i) {
                    evaluator->setExpression(expressions.at(i));
                    const Quantity result = evaluator->eval();
                    QVERIFY2(evaluator->error().isEmpty(), qPrintable(evaluator->error()));
                    QCOMPARE(result, Quantity(expected.at(i)));
                }
                evaluator->setExpression(QStringLiteral("startupvalue=1"));
                evaluator->eval();
                QVERIFY(!evaluator->error().isEmpty());
            }
        }
        VariableListWidget* variables = window->findChild<VariableListWidget*>();
        UserFunctionListWidget* functions = window->findChild<UserFunctionListWidget*>();
        UserUnitListWidget* units = window->findChild<UserUnitListWidget*>();
        QVERIFY(variables);
        QVERIFY(functions);
        QVERIFY(units);
        const QList<QPair<QWidget*, QString>> panels {
            { variables, QStringLiteral("startupvalue") },
            { functions, QStringLiteral("startupfunction") },
            { units, QStringLiteral("startupunit") }
        };
        for (const auto& panel : panels) {
            QWidget* parent = panel.first->parentWidget();
            while (parent && !qobject_cast<QDockWidget*>(parent))
                parent = parent->parentWidget();
            auto* dock = qobject_cast<QDockWidget*>(parent);
            QVERIFY(dock);
            dock->show();
            dock->raise();
            QTRY_VERIFY(panel.first->isVisible());
            QTreeWidget* list = panel.first->findChild<QTreeWidget*>();
            QVERIFY(list);
            QTRY_VERIFY(!list->findItems(panel.second, Qt::MatchContains).isEmpty());
        }
    }
    checkedNames.sort();
    QStringList expectedNames = names;
    expectedNames.sort();
    QCOMPARE(checkedNames, expectedNames);
}

void TestSettingsUi::user_definitions_hint_follows_theme_contrast_data()
{
    QTest::addColumn<QColor>("background");
    QTest::addColumn<QColor>("changedBackground");
    QTest::newRow("dark-to-light") << QColor(QStringLiteral("#222134")) << QColor(QStringLiteral("#f7f4e8"));
    QTest::newRow("light-to-dark") << QColor(QStringLiteral("#f7f4e8")) << QColor(QStringLiteral("#222134"));
}

void TestSettingsUi::user_definitions_hint_follows_theme_contrast()
{
    QFETCH(QColor, background);
    QFETCH(QColor, changedBackground);
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    settings->sessionLayoutJson.clear();
    settings->windowState.clear();
    settings->windowGeometry.clear();
    settings->colorScheme = QStringLiteral("Custom");
    settings->customColorSchemeJson = themeJsonString(QJsonObject{
        {QStringLiteral("background"), background.name()}
    });

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    bool visitedDialog = false;
    // The editor is a section of the Settings dialog, which does not block.
    const auto checkEditor = [&]() {
        SettingsDialog* dialog = nullptr;
        for (QWidget* widget : QApplication::topLevelWidgets()) {
            if (auto* candidate = qobject_cast<SettingsDialog*>(widget); candidate && candidate->isVisible())
                dialog = candidate;
        }
        QVERIFY(dialog != nullptr);
        const auto closeDialog = qScopeGuard([dialog]() { dialog->reject(); });
        Q_UNUSED(closeDialog);
        QPlainTextEdit* editor = dialog->findChild<QPlainTextEdit*>(QStringLiteral("UserDefinitionsEditor"));
        QVERIFY(editor != nullptr);
        editor->clear();
        QVERIFY(!editor->placeholderText().isEmpty());

        const auto verifyHint = [editor](const QColor& expectedBackground) {
            const auto luminance = [](const QColor& color) {
                const auto linear = [](double channel) {
                    return channel <= 0.04045 ? channel / 12.92
                        : std::pow((channel + 0.055) / 1.055, 2.4);
                };
                return 0.2126 * linear(color.redF())
                    + 0.7152 * linear(color.greenF())
                    + 0.0722 * linear(color.blueF());
            };
            QCOMPARE(editor->palette().color(QPalette::Active, QPalette::Base), expectedBackground);
            for (const QPalette::ColorGroup group : {QPalette::Active,
                                                    QPalette::Inactive,
                                                    QPalette::Disabled}) {
                const QColor base = editor->palette().color(group, QPalette::Base);
                const QColor hint = editor->palette().color(group, QPalette::PlaceholderText);
                const double baseLuminance = luminance(base);
                const double hintLuminance = luminance(hint);
                const double contrast = (qMax(baseLuminance, hintLuminance) + 0.05)
                    / (qMin(baseLuminance, hintLuminance) + 0.05);
                QVERIFY2(contrast >= 7.0, qPrintable(QStringLiteral("Hint contrast is %1:1").arg(contrast)));
                QCOMPARE(hint.alpha(), 255);
                QCOMPARE(editor->viewport()->palette().color(group, QPalette::PlaceholderText), hint);

                // The text cursor uses the Text color.
                const QColor text = editor->palette().color(group, QPalette::Text);
                const double textLuminance = luminance(text);
                const double textContrast = (qMax(baseLuminance, textLuminance) + 0.05)
                    / (qMin(baseLuminance, textLuminance) + 0.05);
                QVERIFY2(textContrast >= 7.0,
                         qPrintable(QStringLiteral("Text contrast is %1:1").arg(textContrast)));
                QCOMPARE(editor->viewport()->palette().color(group, QPalette::Text), text);
            }
        };
        verifyHint(background);
        settings->customColorSchemeJson = themeJsonString(QJsonObject{
            {QStringLiteral("background"), changedBackground.name()}
        });
        QVERIFY(QMetaObject::invokeMethod(&window, "colorSchemeChanged", Qt::DirectConnection));
        verifyHint(changedBackground);
        visitedDialog = true;
    };
    QVERIFY(QMetaObject::invokeMethod(&window, "showUserDefinitionsImportDialog", Qt::DirectConnection));
    checkEditor();
    QVERIFY(visitedDialog);
}

void TestSettingsUi::notation_shortcuts_change_only_active_window_data()
{
    QTest::addColumn<bool>("statusBarVisible");
    QTest::newRow("status-bar-shown") << true;
    QTest::newRow("status-bar-hidden") << false;
}

void TestSettingsUi::notation_shortcuts_change_only_active_window()
{
    QFETCH(bool, statusBarVisible);
    MainWindowStateGuard guard;
    guard.settings->sessionLayoutJson.clear();
    guard.settings->windowState.clear();
    guard.settings->windowGeometry.clear();
    guard.settings->statusBarVisible = statusBarVisible;
    guard.settings->resultFormat = 'r';

    MainWindow first(false);
    MainWindow second(false);
    for (MainWindow* window : {&first, &second}) {
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QCOMPARE(window->statusBar()->isVisible(), statusBarVisible);
    }
    QSignalSpy firstChanges(&first, &MainWindow::resultFormatChanged);
    QSignalSpy secondChanges(&second, &MainWindow::resultFormatChanged);

    const QList<QPair<Qt::Key, char>> shortcuts {
        {Qt::Key_F2, 'g'}, {Qt::Key_F3, 'f'}, {Qt::Key_F4, 'n'}, {Qt::Key_F5, 'e'},
        {Qt::Key_F7, 'o'}, {Qt::Key_F8, 'h'}, {Qt::Key_F9, 's'}, {Qt::Key_F10, 'b'}
    };
    for (MainWindow* window : {&first, &second}) {
        window->raise();
        if (!UiTestFixture::activateWindow(window))
            return;
        QTRY_COMPARE(QApplication::activeWindow(), static_cast<QWidget*>(window));
        Editor* editor = window->findChild<Editor*>();
        QVERIFY(editor);
        editor->setFocus();
        QTRY_VERIFY(editor->hasFocus());
        QSignalSpy& activeChanges = window == &first ? firstChanges : secondChanges;
        QSignalSpy& inactiveChanges = window == &first ? secondChanges : firstChanges;
        const qsizetype inactiveCount = inactiveChanges.count();
        for (const auto& shortcut : shortcuts) {
            const qsizetype activeCount = activeChanges.count();
            QTest::keyClick(editor, shortcut.first);
            QCOMPARE(guard.settings->resultFormat, shortcut.second);
            QCOMPARE(activeChanges.count(), activeCount + 1);
            QCOMPARE(inactiveChanges.count(), inactiveCount);
        }
    }
}

void TestSettingsUi::quit_shortcut_triggers_menu_action_from_editor_and_window()
{
    MainWindowStateGuard guard;
    guard.settings->sessionLayoutJson.clear();
    guard.settings->windowState.clear();
    guard.settings->windowGeometry.clear();

    MainWindow window;
    window.show();
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QMenu* sessionMenu = menuWithTitle(window.menuBar(), QStringLiteral("&Session"));
    QVERIFY(sessionMenu != nullptr);
    QAction* quitAction = directMenuActionWithText(sessionMenu, QStringLiteral("&Quit"));
    QVERIFY(quitAction != nullptr);
    QCOMPARE(quitAction->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_Q));
    for (QShortcut* shortcut : window.findChildren<QShortcut*>())
        QVERIFY(!shortcut->keys().contains(quitAction->shortcut()));

    // Observe shortcut dispatch without terminating the test application.
    QVERIFY(quitAction->disconnect(qApp));
    QSignalSpy triggered(quitAction, &QAction::triggered);

    Editor* editor = window.findChild<Editor*>();
    QVERIFY(editor != nullptr);
    editor->setFocus();
    QTRY_VERIFY(editor->hasFocus());
    QTest::keyClick(editor, Qt::Key_Q, Qt::ControlModifier);
    QCOMPARE(triggered.count(), 1);

    window.setFocus();
    QTest::keyClick(&window, Qt::Key_Q, Qt::ControlModifier);
    QCOMPARE(triggered.count(), 2);
}

int main(int argc, char** argv)
{
    return UiTestFixture::run<TestSettingsUi>(argc, argv);
}

#include "testsettingsui.moc"
