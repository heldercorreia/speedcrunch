// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "tests/ui/mainwindowtesthelpers.h"
#include "tests/cases/numberformatcases.h"
#include "base/mathdsl.h"
#include "base/multiplicationsign.h"
#include "core/format/numberformatter.h"
#include "core/session/userdefinitions.h"
#include "gui/display/displayformatutils.h"
#include "gui/settings/keybindingspage.h"
#include "gui/settings/notationandprecisiondialog.h"
#include "gui/plots/plotcanvas.h"
#include "gui/plots/plotswidget.h"
#include "gui/settings/settingsdialog.h"
#include "gui/theme/themeappearance.h"

#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QFocusFrame>
#include <QFontMetricsF>
#include <QFormLayout>
#include <QGroupBox>
#include <QKeySequenceEdit>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QTabBar>
#include <QTabWidget>
#include <QStyleOption>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

using namespace MainWindowTestHelpers;

namespace {

SettingsDialog* visibleSettingsDialog()
{
    for (QWidget* widget : QApplication::topLevelWidgets()) {
        auto* dialog = qobject_cast<SettingsDialog*>(widget);
        if (dialog != nullptr && dialog->isVisible())
            return dialog;
    }
    return nullptr;
}

SettingsDialog* openSettingsDialog(MainWindow& window)
{
    QAction* action = window.findChild<QAction*>(QStringLiteral("SettingsDialogAction"));
    if (action == nullptr)
        return nullptr;
    action->trigger();
    return visibleSettingsDialog();
}

// Activation is asynchronous on some platforms.
bool activate(MainWindow& window)
{
    if (!UiTestFixture::activateWindow(&window))
        return false;
    return QTest::qWaitFor([&window]() { return QApplication::activeWindow() == &window; }, 2000);
}

QString withoutEscapes(QString text)
{
    return text.replace(QLatin1String("&&"), QLatin1String("&"));
}

QLabel* labelWithText(SettingsDialog* dialog, const QString& label)
{
    for (QLabel* candidate : dialog->findChildren<QLabel*>()) {
        if (withoutEscapes(candidate->text()) == label + QLatin1Char(':'))
            return candidate;
    }
    return nullptr;
}

QComboBox* comboForLabel(SettingsDialog* dialog, const QString& label)
{
    QLabel* candidate = labelWithText(dialog, label);
    return candidate ? qobject_cast<QComboBox*>(candidate->buddy()) : nullptr;
}

QCheckBox* checkBoxWithText(SettingsDialog* dialog, const QString& text)
{
    for (QCheckBox* candidate : dialog->findChildren<QCheckBox*>()) {
        if (withoutEscapes(candidate->text()) == text)
            return candidate;
    }
    return nullptr;
}

QPushButton* pushButtonWithText(QWidget* parent, const QString& text)
{
    for (QPushButton* candidate : parent->findChildren<QPushButton*>()) {
        if (withoutEscapes(candidate->text()) == text)
            return candidate;
    }
    return nullptr;
}

QPushButton* dialogButton(SettingsDialog* dialog, QDialogButtonBox::StandardButton button)
{
    auto* buttons = dialog->findChild<QDialogButtonBox*>(QStringLiteral("SettingsButtons"));
    return buttons ? buttons->button(button) : nullptr;
}

QStringList visibleSections(SettingsDialog* dialog)
{
    QStringList sections;
    auto* list = dialog->findChild<QListWidget*>(QStringLiteral("SettingsSections"));
    for (int row = 0; list != nullptr && row < list->count(); ++row) {
        if (!list->item(row)->isHidden())
            sections.append(list->item(row)->text());
    }
    return sections;
}

QStringList visibleTabs(QTabWidget* tabs)
{
    QStringList titles;
    for (int index = 0; tabs != nullptr && index < tabs->count(); ++index) {
        if (tabs->isTabVisible(index))
            titles.append(withoutEscapes(tabs->tabText(index)));
    }
    return titles;
}

QTabWidget* currentTabs(SettingsDialog* dialog)
{
    auto* pages = dialog->findChild<QStackedWidget*>(QStringLiteral("SettingsPages"));
    return pages ? qobject_cast<QTabWidget*>(pages->currentWidget()) : nullptr;
}

QString currentSection(SettingsDialog* dialog)
{
    auto* title = dialog->findChild<QLabel*>(QStringLiteral("SettingsSectionTitle"));
    return title ? title->text() : QString();
}

QAction* actionWithId(MainWindow& window, const QString& id)
{
    for (QAction* action : window.findChildren<QAction*>()) {
        if (action->property("keyBindingId").toString() == id)
            return action;
    }
    return nullptr;
}

QFont fontWithSize(const QString& family, qreal pointSize)
{
    QFont font(family);
    font.setPointSizeF(pointSize);
    return font;
}

// A family that a person could choose. Hidden system fonts start with a dot.
QString visibleFontFamily()
{
    for (const QString& family : QFontDatabase::families()) {
        if (!family.startsWith(QLatin1Char('.')))
            return family;
    }
    return QString();
}

double relativeLuminance(const QColor& color)
{
    const auto channel = [](double value) {
        return value <= 0.03928 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * channel(color.redF()) + 0.7152 * channel(color.greenF())
        + 0.0722 * channel(color.blueF());
}

double contrastRatio(const QColor& first, const QColor& second)
{
    const double lighter = qMax(relativeLuminance(first), relativeLuminance(second));
    const double darker = qMin(relativeLuminance(first), relativeLuminance(second));
    return (lighter + 0.05) / (darker + 0.05);
}

// Closes the dialog as the user does. The close button of the title bar asks
// the same way.
void closeLikeTheUser(QWidget* widget)
{
    QTest::keySequence(widget, QKeySequence::Close);
}

// Answers the next message box with the given button.
void answerMessageBox(QMessageBox::StandardButton answer, QString* text = nullptr)
{
    QTimer::singleShot(0, qApp, [answer, text]() {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(box);
        if (text != nullptr)
            *text = box->text();
        box->button(answer)->click();
    });
}

} // namespace

class TestSettingsDialogUi : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        // Native macOS alerts are invisible to activeModalWidget().
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    }
    void init() { UiTestFixture::resetSettings(); }
    void menus_hold_settings_and_window_choices();
    void dialog_lists_sections_and_tabs();
    void labels_use_sentence_case();
    void current_window_hints_are_readable_and_announced();
    void behavior_options_explain_themselves();
    void history_settings_apply_from_results_behavior();
    void scroll_edge_shadows_can_be_turned_off();
    void number_options_start_with_number_format();
    void changes_wait_for_apply_and_cancel_drops_them();
    void ok_applies_shared_settings_to_all_windows();
    void number_format_is_shared_and_refreshes_all_input_panes();
    void selected_decimal_separator_only_updates_calculator_input();
    void digit_group_spacing_follows_number_format_and_applies_everywhere();
    void digit_group_spacing_survives_settings_reload();
    void multiplication_sign_applies_to_typed_input();
    void multiplication_sign_survives_settings_reload();
    void style_presets_and_window_parts_follow_each_other();
    void plots_follow_dock_style();
    void keypad_section_changes_the_window_keypad();
    void export_layout_settings_apply_and_reload_data();
    void export_layout_settings_apply_and_reload();
    void export_section_sets_pdf_paper_orientation_and_resolution();
    void notation_and_precision_is_on_the_format_tab();
    void keep_large_results_in_fixed_point_applies_and_persists();
    void user_definitions_have_a_section_of_their_own();
    void user_definitions_report_a_failed_save();
    void user_definitions_line_numbers_match_the_docks();
    void theme_page_waits_for_apply_and_previews_the_font();
    void font_shows_a_readable_name_in_itself();
    void shortcuts_page_follows_apply_and_cancel();
    void current_window_options_follow_the_active_window();
    void pending_window_change_stays_with_its_window();
    void search_filters_sections_and_tabs_and_marks_matches();
    void search_finds_shortcuts_and_themes();
    void escape_clears_the_search_before_it_cancels();
    void closing_with_pending_changes_asks_first();
    void close_shortcut_closes_only_the_dialog();
    void reset_all_settings_lives_on_the_general_page();
    void closing_the_window_hands_the_dialog_over();
    void autocomplete_groups_built_in_and_user_names();
    void right_to_left_languages_mirror_the_dialog();
    void check_box_indicators_draw_where_the_layout_puts_them_data();
    void check_box_indicators_draw_where_the_layout_puts_them();
};

void TestSettingsDialogUi::menus_hold_settings_and_window_choices()
{
    MainWindowStateGuard guard;
    MainWindow window(false);
    QVERIFY(!menuWithTitle(window.menuBar(), QStringLiteral("Se&ttings")));

    // Settings... ends the Edit menu. On macOS, Qt moves it to the
    // application menu.
    QMenu* edit = menuWithTitle(window.menuBar(), QStringLiteral("&Edit"));
    QVERIFY(edit);
    QAction* settings = edit->actions().constLast();
    QCOMPARE(settings->objectName(), QStringLiteral("SettingsDialogAction"));
    QCOMPARE(settings->text(), QStringLiteral("&Settings..."));
    QCOMPARE(settings->menuRole(), QAction::PreferencesRole);
    QCOMPARE(settings->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_Comma));

    // The status bar and the Settings dialog have the angle mode and the
    // notation, so the View menu does not.
    QMenu* view = menuWithTitle(window.menuBar(), QStringLiteral("&View"));
    QVERIFY(view);
    const QList<QAction*> entries = view->actions();
    const int statusBar = entries.indexOf(actionWithId(window, QStringLiteral("viewStatusBar")));
    QVERIFY(statusBar >= 0);
    QVERIFY(entries.value(statusBar + 1)->isSeparator());
    QCOMPARE(entries.value(statusBar + 2), actionWithId(window, QStringLiteral("viewFormulaBook")));
    for (QAction* entry : entries) {
        QVERIFY(!entry->menu() || entry->menu()->title() != QStringLiteral("Angle &Mode"));
        QVERIFY(!entry->text().contains(QStringLiteral("Precision")));
    }

    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    QCOMPARE(dialog->target(), &window);
    QCOMPARE(dialog->windowTitle(), QStringLiteral("Settings"));
    QVERIFY(!dialog->isModal());
    QVERIFY(!dialog->testAttribute(Qt::WA_QuitOnClose));
#if defined(Q_OS_MACOS)
    // On macOS, it is a window of its own, like other settings windows. It is
    // not a dialog, because Qt makes dialogs panels, and macOS would bring the
    // calculator window back to the front after a file panel.
    QCOMPARE(dialog->parentWidget(), nullptr);
    QCOMPARE(dialog->windowType(), Qt::Window);
    QVERIFY(dialog->windowFlags().testFlag(Qt::WindowCloseButtonHint));
    QVERIFY(dialog->windowFlags().testFlag(Qt::WindowMinimizeButtonHint));
    QVERIFY(!dialog->windowFlags().testFlag(Qt::WindowMaximizeButtonHint));
#else
    QCOMPARE(dialog->parentWidget(), &window);
#endif
    // Opening it again shows the same dialog.
    QCOMPARE(openSettingsDialog(window), dialog);
    int dialogs = 0;
    for (QWidget* widget : QApplication::allWidgets())
        dialogs += qobject_cast<SettingsDialog*>(widget) != nullptr && widget->isVisible() ? 1 : 0;
    QCOMPARE(dialogs, 1);
    dialog->reject();
}

void TestSettingsDialogUi::dialog_lists_sections_and_tabs()
{
    MainWindowStateGuard guard;
    MainWindow window(false);
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    QCOMPARE(visibleSections(dialog), QStringList({QStringLiteral("General"),
                                                   QStringLiteral("Numbers & Angles"),
                                                   QStringLiteral("User Definitions"),
                                                   QStringLiteral("Results"),
                                                   QStringLiteral("Editing"),
                                                   QStringLiteral("Keypad"),
                                                   QStringLiteral("Docks"),
                                                   QStringLiteral("Appearance"),
                                                   QStringLiteral("Export"),
                                                   QStringLiteral("Shortcuts")}));
    auto* list = dialog->findChild<QListWidget*>(QStringLiteral("SettingsSections"));
    QVERIFY(list);
    // A section with one page of the same name shows no tab, so no name shows
    // twice. A page with a name of its own shows its tab.
    const QList<QStringList> tabs = {
        {QStringLiteral("General")},
        {QStringLiteral("Numbers & Angles")},
        {QStringLiteral("User Definitions")},
        {QStringLiteral("Format"), QStringLiteral("Units"), QStringLiteral("Complex Numbers"), QStringLiteral("Behavior")},
        {QStringLiteral("Input"), QStringLiteral("Autocomplete")},
        {QStringLiteral("Keypad")},
        {QStringLiteral("Bitfield")},
        {QStringLiteral("Theme"), QStringLiteral("Style")},
        {QStringLiteral("Layout")},
        {QStringLiteral("Shortcuts")}
    };
    const QString screenshots = qEnvironmentVariable("SPEEDCRUNCH_TEST_SETTINGS_SCREENSHOTS");
    for (int section = 0; section < tabs.size(); ++section) {
        list->setCurrentRow(section);
        QCOMPARE(currentSection(dialog), list->item(section)->text());
        QTabWidget* sectionTabs = currentTabs(dialog);
        QCOMPARE(visibleTabs(sectionTabs), tabs.at(section));
        QCOMPARE(sectionTabs->tabBar()->isVisibleTo(dialog),
                 tabs.at(section).size() > 1 || tabs.at(section).constFirst() != currentSection(dialog));
        for (int tab = 0; !screenshots.isEmpty() && tab < tabs.at(section).size(); ++tab) {
            sectionTabs->setCurrentIndex(tab);
            QCoreApplication::processEvents();
            QVERIFY(dialog->grab().save(QDir(screenshots).filePath(
                QStringLiteral("settings-%1-%2.png").arg(section).arg(tab))));
        }
    }
    // The footer has only the dialog's own buttons.
    auto* buttons = dialog->findChild<QDialogButtonBox*>(QStringLiteral("SettingsButtons"));
    QCOMPARE(buttons->buttons().size(), 4);
    QVERIFY(dialogButton(dialog, QDialogButtonBox::Help)->isVisible());
}

void TestSettingsDialogUi::labels_use_sentence_case()
{
    MainWindowStateGuard guard;
    MainWindow window(false);
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    QStringList labels{QStringLiteral("Angle mode"), QStringLiteral("Number format"),
                       QStringLiteral("On subsequent launch"), QStringLiteral("Rounding mode"),
                       QStringLiteral("Style preset"), QStringLiteral("Status bar"), QStringLiteral("Zoom")};
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    // Older Qt cannot follow a chosen color mode.
    labels.append(QStringLiteral("System color mode"));
#endif
    for (const QString& label : std::as_const(labels))
        QVERIFY2(labelWithText(dialog, label), qPrintable(label));
    for (const QString& text : {QStringLiteral("Blinking cursor"), QStringLiteral("Auto-insert ans"),
                                QStringLiteral("Always on top"), QStringLiteral("Accept with Enter"),
                                QStringLiteral("Show results on one line"),
                                QStringLiteral("Comments above calculations")}) {
        if (text == QLatin1String("Always on top") && QGuiApplication::platformName() == QLatin1String("wayland"))
            continue;
        QVERIFY2(checkBoxWithText(dialog, text), qPrintable(text));
    }
}

void TestSettingsDialogUi::current_window_hints_are_readable_and_announced()
{
    MainWindowStateGuard guard;
    MainWindow window(false);
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    const QList<QLabel*> hints = dialog->findChildren<QLabel*>(QStringLiteral("SettingsCurrentWindowHint"));
    // Always on top, angle mode and keypad zoom.
    QCOMPARE(hints.size(), QGuiApplication::platformName() == QLatin1String("wayland") ? 2 : 3);
    for (QLabel* hint : hints) {
        QCOMPARE(hint->text(), QStringLiteral("Current window only"));
        // A disabled look would say that the option cannot change.
        QVERIFY(hint->isEnabled());
        QVERIFY(!hint->toolTip().isEmpty());
        const QColor text = hint->palette().color(QPalette::WindowText);
        const QColor background = hint->palette().color(QPalette::Window);
        QVERIFY2(contrastRatio(text, background) >= 4.5,
                 qPrintable(QStringLiteral("%1 on %2").arg(text.name(), background.name())));
    }
    // Screen readers read the explanation with the control.
    QComboBox* angle = comboForLabel(dialog, QStringLiteral("Angle mode"));
    QVERIFY(angle);
    QCOMPARE(angle->accessibleDescription(), hints.constFirst()->toolTip());
}

void TestSettingsDialogUi::behavior_options_explain_themselves()
{
    MainWindowStateGuard guard;
    MainWindow window(false);
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    QStringList toolTips;
    for (const QString& text : {QStringLiteral("Show live result preview"),
                                QStringLiteral("Simplify displayed expressions"),
                                QStringLiteral("Copy new results automatically"),
                                QStringLiteral("Skip clear history confirmation")}) {
        QCheckBox* check = checkBoxWithText(dialog, text);
        QVERIFY2(check, qPrintable(text));
        QVERIFY2(!check->toolTip().isEmpty(), qPrintable(text));
        QVERIFY2(check->toolTip() != text, qPrintable(text));
        QVERIFY2(!toolTips.contains(check->toolTip()), qPrintable(text));
        toolTips.append(check->toolTip());
    }
}

void TestSettingsDialogUi::history_settings_apply_from_results_behavior()
{
    MainWindowStateGuard guard;
    MainWindow window(false);
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    auto* search = dialog->findChild<QLineEdit*>(QStringLiteral("SettingsSearch"));
    QVERIFY(search);
    search->setText(QStringLiteral("hover highlighting"));
    QCOMPARE(currentSection(dialog), QStringLiteral("Results"));
    QCOMPARE(visibleTabs(currentTabs(dialog)), QStringList(QStringLiteral("Behavior")));

    Settings* settings = Settings::instance();
    const QList<QPair<QString, bool Settings::*>> options = {
        {QStringLiteral("Syntax highlighting"), &Settings::syntaxHighlighting},
        {QStringLiteral("Hover highlighting"), &Settings::hoverHighlightResults},
        {QStringLiteral("Align results to bottom"), &Settings::alignResultsToBottom},
        {QStringLiteral("Show results on one line"), &Settings::inlineResults},
        {QStringLiteral("Comments above calculations"), &Settings::commentsAbove},
    };
    QList<bool> previousValues;
    for (const auto& [label, setting] : options) {
        QCheckBox* check = checkBoxWithText(dialog, label);
        QVERIFY2(check && check->isVisible(), qPrintable(label));
        previousValues.append(settings->*setting);
        QCOMPARE(check->isChecked(), previousValues.constLast());
        check->click();
        QCOMPARE(settings->*setting, previousValues.constLast());
    }

    dialogButton(dialog, QDialogButtonBox::Apply)->click();
    for (int i = 0; i < options.size(); ++i)
        QCOMPARE(settings->*options.at(i).second, !previousValues.at(i));
}

void TestSettingsDialogUi::scroll_edge_shadows_can_be_turned_off()
{
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* display = window.findChild<ResultDisplay*>();
    QVERIFY(display);
    display->setPlainText(QStringLiteral("123456789012345678901234567890\n").repeated(200));
    QScrollBar* scrollbar = display->verticalScrollBar();
    QTRY_VERIFY(scrollbar->maximum() - scrollbar->minimum() > 2);
    const int scrollPosition = (scrollbar->minimum() + scrollbar->maximum()) / 2;
    scrollbar->setValue(scrollPosition);

    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    auto* search = dialog->findChild<QLineEdit*>(QStringLiteral("SettingsSearch"));
    QVERIFY(search);
    search->setText(QStringLiteral("scroll edge shadows"));
    QCOMPARE(currentSection(dialog), QStringLiteral("Results"));
    QCOMPARE(visibleTabs(currentTabs(dialog)), QStringList(QStringLiteral("Behavior")));
    auto* check = checkBoxWithText(dialog, QStringLiteral("Show scroll edge shadows"));
    auto* apply = dialogButton(dialog, QDialogButtonBox::Apply);
    QVERIFY(check && check->isVisible() && check->isChecked() && apply);

    const auto edges = [display]() {
        const QImage image = display->viewport()->grab().toImage();
        const int height = qRound(22 * image.devicePixelRatio());
        const int width = image.width() / 2;
        return qMakePair(image.copy(0, 0, width, height),
                         image.copy(0, image.height() - height, width, height));
    };
    const auto withShadows = edges();
    check->click();
    QVERIFY(settings->showResultScrollShadows);
    apply->click();
    QCOMPARE(scrollbar->value(), scrollPosition);
    const auto withoutShadows = edges();
    QVERIFY(withShadows.first != withoutShadows.first);
    QVERIFY(withShadows.second != withoutShadows.second);

    settings->showResultScrollShadows = true;
    settings->load();
    QVERIFY(!settings->showResultScrollShadows);

    check->click();
    apply->click();
    QCOMPARE(scrollbar->value(), scrollPosition);
    const auto restored = edges();
    QCOMPARE(restored.first, withShadows.first);
    QCOMPARE(restored.second, withShadows.second);
}

void TestSettingsDialogUi::number_options_start_with_number_format()
{
    MainWindowStateGuard guard;
    MainWindow window(false);
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    auto* sections = dialog->findChild<QListWidget*>(QStringLiteral("SettingsSections"));
    QVERIFY(sections);
    const auto matches = sections->findItems(QStringLiteral("Numbers & Angles"), Qt::MatchExactly);
    QCOMPARE(matches.size(), 1);
    sections->setCurrentItem(matches.constFirst());
    QComboBox* numberFormat = comboForLabel(dialog, QStringLiteral("Number format"));
    QComboBox* spacing = comboForLabel(dialog, QStringLiteral("Digit group spacing"));
    QComboBox* angle = comboForLabel(dialog, QStringLiteral("Angle mode"));
    QVERIFY(numberFormat && spacing && angle);
    QVERIFY(numberFormat->isVisible() && spacing->isVisible() && angle->isVisible());
    QVERIFY(numberFormat->mapTo(dialog, QPoint()).y() < spacing->mapTo(dialog, QPoint()).y());
    QVERIFY(spacing->mapTo(dialog, QPoint()).y() < angle->mapTo(dialog, QPoint()).y());
}

void TestSettingsDialogUi::changes_wait_for_apply_and_cancel_drops_them()
{
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    MainWindow window(false);
    QAction* action = window.findChild<QAction*>(QStringLiteral("CursorBlinkingAction"));
    QVERIFY(action);
    const bool blinking = settings->cursorBlinking;
    QCOMPARE(action->isChecked(), blinking);

    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    QCheckBox* check = checkBoxWithText(dialog, QStringLiteral("Blinking cursor"));
    QPushButton* apply = dialogButton(dialog, QDialogButtonBox::Apply);
    QVERIFY(check && apply);
    QCOMPARE(check->isChecked(), blinking);
    QVERIFY(!apply->isEnabled());

    check->setChecked(!blinking);
    QVERIFY(apply->isEnabled());
    QVERIFY(dialog->hasPendingChanges());
    QCOMPARE(settings->cursorBlinking, blinking);
    QCOMPARE(action->isChecked(), blinking);
    // Undoing the change leaves nothing to apply.
    check->setChecked(blinking);
    QVERIFY(!apply->isEnabled());
    check->setChecked(!blinking);

    apply->click();
    QCOMPARE(settings->cursorBlinking, !blinking);
    QCOMPARE(action->isChecked(), !blinking);
    QVERIFY(!apply->isEnabled());
    QVERIFY(dialog->isVisible());

    check->setChecked(blinking);
    QPointer<SettingsDialog> guardDialog(dialog);
    dialogButton(dialog, QDialogButtonBox::Cancel)->click();
    QVERIFY(!dialog->isVisible());
    QCOMPARE(settings->cursorBlinking, !blinking);
    QCOMPARE(action->isChecked(), !blinking);
    QTRY_VERIFY(guardDialog.isNull());

    // A new dialog starts from the applied settings.
    dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    QCOMPARE(checkBoxWithText(dialog, QStringLiteral("Blinking cursor"))->isChecked(), !blinking);
    dialog->reject();
}

void TestSettingsDialogUi::ok_applies_shared_settings_to_all_windows()
{
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    MainWindow first(false);
    MainWindow second(false);
    QCOMPARE(settings->resultRoundingMode, char(Settings::ResultRoundingHalfAwayFromZero));
    SettingsDialog* dialog = openSettingsDialog(first);
    QVERIFY(dialog);
    QComboBox* rounding = comboForLabel(dialog, QStringLiteral("Rounding mode"));
    QComboBox* language = comboForLabel(dialog, QStringLiteral("Language"));
    QCheckBox* trailingZeroes = checkBoxWithText(dialog, QStringLiteral("Remove trailing zeroes"));
    QVERIFY(rounding && language && trailingZeroes);
    QCOMPARE(rounding->currentText(), QStringLiteral("Nearest, Half Away (round)"));
    QCOMPARE(language->itemText(0), QStringLiteral("System Default"));
    const bool removeTrailingZeroes = settings->removeTrailingZeroes;

    rounding->setCurrentIndex(rounding->findText(QStringLiteral("Nearest, Half Even (roundeven)")));
    trailingZeroes->setChecked(!removeTrailingZeroes);
    QCOMPARE(settings->resultRoundingMode, char(Settings::ResultRoundingHalfAwayFromZero));
    dialogButton(dialog, QDialogButtonBox::Ok)->click();
    QVERIFY(!dialog->isVisible());
    QCOMPARE(settings->resultRoundingMode, char(Settings::ResultRoundingHalfEven));
    QCOMPARE(settings->removeTrailingZeroes, !removeTrailingZeroes);
    QVERIFY(actionWithId(first, QStringLiteral("settingsResultRoundingHalfEven"))->isChecked());
    QCOMPARE(second.findChild<QAction*>(QStringLiteral("RemoveTrailingZeroesAction"))->isChecked(),
             !removeTrailingZeroes);
}

void TestSettingsDialogUi::number_format_is_shared_and_refreshes_all_input_panes()
{
    PrivateSessionStorage storage;
    Settings* settings = Settings::instance();
    const QString key = QStringLiteral("SpeedCrunch/General/NumberFormatStyle");
    QSettings persisted(Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini"),
                        QSettings::IniFormat);
    persisted.setValue(key, int(Settings::NumberFormatNoGroupingComma));
    persisted.sync();
    settings->load();
    QCOMPARE(settings->numberFormatStyle, Settings::NumberFormatNoGroupingComma);
    settings->inputDigitGrouping = true;

    MainWindow first(false);
    MainWindow second(false);
    QVERIFY(QMetaObject::invokeMethod(&first, "splitActivePaneRight", Qt::DirectConnection));
    const QList<Editor*> editors = first.findChildren<Editor*>() + second.findChildren<Editor*>();
    QCOMPARE(editors.size(), 3);
    const QString input = QStringLiteral("12345678.1234567");
    for (Editor* editor : editors)
        editor->setText(input);

    QPointer<SettingsDialog> dialog = openSettingsDialog(first);
    QVERIFY(dialog);
    const auto close = qScopeGuard([&dialog]() {
        if (dialog && dialog->isVisible())
            dialog->reject();
    });
    auto* sections = dialog->findChild<QListWidget*>(QStringLiteral("SettingsSections"));
    QVERIFY(sections);
    const auto matches = sections->findItems(QStringLiteral("Numbers & Angles"), Qt::MatchExactly);
    QCOMPARE(matches.size(), 1);
    sections->setCurrentItem(matches.constFirst());
    QComboBox* combo = comboForLabel(dialog, QStringLiteral("Number format"));
    QPushButton* apply = dialogButton(dialog, QDialogButtonBox::Apply);
    QVERIFY(combo && combo->isVisible() && apply);
    QCOMPARE(combo->currentText(), QStringLiteral("1234567,12345"));

    const Quantity sample(HNumber("1234567.12345"));
    for (const auto& format : NumberFormatCases::formats) {
        const QString example = QString::fromLatin1(format.example);
        const int index = combo->findText(example);
        QVERIFY2(index >= 0, format.example);
        const auto previous = settings->numberFormatStyle;
        combo->setCurrentIndex(index);
        QCOMPARE(settings->numberFormatStyle, previous);
        apply->click();
        QCOMPARE(settings->numberFormatStyle, format.style);
        QCOMPARE(DisplayFormatUtils::applyDigitGroupingForDisplay(NumberFormatter::format(sample, 'g')),
                 example);
    }

    const auto checkGrouping = [&](const QList<int>& expected) {
        for (Editor* editor : editors) {
            QList<int> positions;
            for (const auto& range : editor->document()->firstBlock().layout()->formats()) {
                if (range.format.hasProperty(SyntaxHighlighter::InputDigitSeparator)) {
                    for (int pos = range.start; pos < range.start + range.length; ++pos)
                        positions.append(pos);
                }
            }
            QCOMPARE(positions, expected);
            QCOMPARE(editor->text(), input);
        }
    };
    checkGrouping({0, 2, 4});
    combo->setCurrentIndex(combo->findText(QStringLiteral("1234567.12345")));
    apply->click();
    checkGrouping({});
    combo->setCurrentIndex(combo->findText(QStringLiteral("1_234_567.123_45")));
    apply->click();
    checkGrouping({1, 4, 11, 14});

    combo->setCurrentIndex(combo->findText(QStringLiteral("1234567.12345")));
    dialogButton(dialog, QDialogButtonBox::Cancel)->click();
    QCOMPARE(settings->numberFormatStyle, Settings::NumberFormatThreeDigitUnderscoreDotFraction);
    first.persistSessionAndSettingsForShutdown();
    persisted.sync();
    QCOMPARE(persisted.value(key).toInt(), int(Settings::NumberFormatThreeDigitUnderscoreDotFraction));
    settings->load();
    QCOMPARE(settings->numberFormatStyle, Settings::NumberFormatThreeDigitUnderscoreDotFraction);
}

void TestSettingsDialogUi::selected_decimal_separator_only_updates_calculator_input()
{
    PrivateSessionStorage storage;
    Settings* settings = Settings::instance();
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* editor = window.findChild<Editor*>();
    auto* display = window.findChild<ResultDisplay*>();
    QVERIFY(editor && display);
    editor->setAutoCalcEnabled(true);
    editor->setText(QStringLiteral("1"));
    editor->evaluate();
    editor->setText(QStringLiteral("2.5"));
    editor->evaluate();
    QCOMPARE(display->session()->historySize(), 2);
    editor->clear();
    QTest::keyClicks(editor, QStringLiteral("6.2+6,3"));
    QTRY_COMPARE(visibleResultPreviewText(window), QStringLiteral("= 12.5"));

    QPointer<SettingsDialog> dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([&dialog]() {
        if (dialog && dialog->isVisible())
            dialog->reject();
    });
    auto* format = comboForLabel(dialog, QStringLiteral("Number format"));
    auto* strict = checkBoxWithText(dialog, QStringLiteral("Use only the selected decimal separator"));
    auto* apply = dialogButton(dialog, QDialogButtonBox::Apply);
    QVERIFY(format && strict && apply);
    QVERIFY(!strict->isChecked());
    strict->setChecked(true);
    QCOMPARE(visibleResultPreviewText(window), QStringLiteral("= 12.5"));
    apply->click();
    QVERIFY(settings->useSelectedDecimalSeparatorOnly);
    QTRY_COMPARE(visibleResultPreviewText(window), QStringLiteral("invalid expression"));

    format->setCurrentIndex(format->findText(QStringLiteral("1234567,12345")));
    apply->click();
    strict->setChecked(false);
    dialogButton(dialog, QDialogButtonBox::Cancel)->click();

    editor->evaluate();
    QCOMPARE(display->session()->historySize(), 2);
    QCOMPARE(editor->text().remove(QChar::Space), QStringLiteral("6.2+6,3"));

    auto* clipboard = QApplication::clipboard();
    auto* previousClipboard = new QMimeData;
    if (const auto* mime = clipboard->mimeData()) {
        for (const QString& type : mime->formats())
            previousClipboard->setData(type, mime->data(type));
    }
    const auto restoreClipboard = qScopeGuard([&]() { clipboard->setMimeData(previousClipboard); });
    editor->clear();
    clipboard->setText(QStringLiteral("6,2+6,3"));
    editor->paste();
    editor->evaluate();
    QCOMPARE(display->session()->historySize(), 3);
    QCOMPARE(display->session()->peekHistoryEntry(2).result(), Quantity(HNumber("12.5")));

    QVERIFY(QMetaObject::invokeMethod(&window, "startHistoryEntryEdit", Q_ARG(int, 0)));
    editor->setText(QStringLiteral("4.5"));
    editor->evaluate();
    QCOMPARE(display->session()->peekHistoryEntry(0).result(), Quantity(1));
    editor->setText(QStringLiteral("4,5"));
    editor->evaluate();
    QCOMPARE(display->session()->peekHistoryEntry(0).result(), Quantity(HNumber("4.5")));
    QCOMPARE(display->session()->peekHistoryEntry(1).result(), Quantity(HNumber("2.5")));

    window.persistSessionAndSettingsForShutdown();
    settings->useSelectedDecimalSeparatorOnly = false;
    settings->load();
    QVERIFY(settings->useSelectedDecimalSeparatorOnly);
}

void TestSettingsDialogUi::digit_group_spacing_follows_number_format_and_applies_everywhere()
{
    PrivateSessionStorage storage;
    Settings* settings = Settings::instance();
    MainWindow first(false);
    MainWindow second(false);
    first.show();
    QVERIFY(QTest::qWaitForWindowExposed(&first));
    QVERIFY(QMetaObject::invokeMethod(&first, "splitActivePaneRight", Qt::DirectConnection));
    const QList<Editor*> editors = first.findChildren<Editor*>() + second.findChildren<Editor*>();
    QCOMPARE(editors.size(), 3);

    QPointer<SettingsDialog> dialog = openSettingsDialog(first);
    QVERIFY(dialog);
    const auto close = qScopeGuard([&dialog]() {
        if (dialog && dialog->isVisible())
            dialog->reject();
    });
    QComboBox* format = comboForLabel(dialog, QStringLiteral("Number format"));
    QComboBox* spacing = comboForLabel(dialog, QStringLiteral("Digit group spacing"));
    QPushButton* apply = dialogButton(dialog, QDialogButtonBox::Apply);
    QVERIFY(format && spacing && apply);
    QStringList choices;
    for (int index = 0; index < spacing->count(); ++index)
        choices.append(spacing->itemText(index));
    QCOMPARE(choices, (QStringList{QStringLiteral("Small Space"), QStringLiteral("Medium Space"),
                                   QStringLiteral("Large Space")}));
    QCOMPARE(spacing->currentText(), QStringLiteral("Medium Space"));

    // Only number formats with spaces use it, even before Apply.
    for (const auto& item : NumberFormatCases::formats) {
        const QString example = QString::fromLatin1(item.example);
        format->setCurrentIndex(format->findText(example));
        QCOMPARE(spacing->isEnabled(), example.contains(QLatin1Char(' ')));
    }
    format->setCurrentIndex(format->findText(QStringLiteral("1 234 567.12345")));
    apply->click();
    const QString input = QString::fromUtf8("1234567×2");
    for (Editor* editor : editors) {
        editor->setAutoCalcEnabled(true);
        editor->setText(input);
    }
    const QString preview = QStringLiteral("= 2 469 134");
    QTRY_COMPARE(visibleResultPreviewText(first), preview);

    const auto checkSpacing = [&](int percent) {
        for (Editor* editor : editors) {
            int gaps = 0;
            for (const auto& range : editor->document()->firstBlock().layout()->formats()) {
                if (!range.format.hasProperty(SyntaxHighlighter::InputDigitSeparator))
                    continue;
                ++gaps;
                QCOMPARE(range.format.fontLetterSpacing(),
                         QFontMetricsF(editor->font()).horizontalAdvance(QStringLiteral(" ")) * percent / 100);
            }
            QCOMPARE(gaps, 2);
            QCOMPARE(editor->text(), input);
        }
        QCOMPARE(visibleResultPreviewText(first), preview);
        QTextCursor cursor(first.findChild<QTextEdit*>(QStringLiteral("EditorStateText"))->document());
        for (int pos = 0; pos < preview.size(); ++pos) {
            cursor.setPosition(pos + 1);
            const QTextCharFormat format = cursor.charFormat();
            const bool changed = pos == 3 || pos == 7;
            QCOMPARE(format.hasProperty(QTextFormat::FontLetterSpacing), changed);
            if (changed)
                QCOMPARE(format.fontLetterSpacing(), qreal(percent));
        }
    };
    checkSpacing(80);
    spacing->setCurrentIndex(2);
    checkSpacing(80);
    apply->click();
    QCOMPARE(settings->digitGroupSpacing, Settings::DigitGroupSpacingLarge);
    checkSpacing(120);
    spacing->setCurrentIndex(0);
    apply->click();
    QCOMPARE(settings->digitGroupSpacing, Settings::DigitGroupSpacingSmall);
    checkSpacing(40);
    spacing->setCurrentIndex(1);
    apply->click();
    checkSpacing(80);

    // Results already in the history follow a later number format too.
    spacing->setCurrentIndex(2);
    apply->click();
    QVERIFY(QMetaObject::invokeMethod(&first, "evaluateEditorExpression"));
    QPointer<ResultDisplay> display;
    for (ResultDisplay* candidate : first.findChildren<ResultDisplay*>()) {
        if (candidate->toPlainText().contains(preview))
            display = candidate;
    }
    QVERIFY(display);
    const auto spacedPositions = [&display, &preview]() {
        QList<int> positions;
        for (QTextBlock block = display->document()->firstBlock(); block.isValid(); block = block.next()) {
            if (block.text() != preview)
                continue;
            for (const auto& range : block.layout()->formats()) {
                if (range.format.hasProperty(QTextFormat::FontLetterSpacing))
                    positions.append(range.start);
            }
        }
        return positions;
    };
    QCOMPARE(spacedPositions(), (QList<int>{3, 7}));
    format->setCurrentIndex(format->findText(QStringLiteral("1,234,567.12345")));
    apply->click();
    QVERIFY(spacedPositions().isEmpty());
    QVERIFY(display->toPlainText().contains(preview));
    QCOMPARE(settings->digitGroupSpacing, Settings::DigitGroupSpacingLarge);
    format->setCurrentIndex(format->findText(QStringLiteral("1 234 567.123 45")));
    apply->click();
    QCOMPARE(spacedPositions(), (QList<int>{3, 7}));

    spacing->setCurrentIndex(0);
    dialogButton(dialog, QDialogButtonBox::Cancel)->click();
    QCOMPARE(settings->digitGroupSpacing, Settings::DigitGroupSpacingLarge);
    QCOMPARE(spacedPositions(), (QList<int>{3, 7}));
}

void TestSettingsDialogUi::digit_group_spacing_survives_settings_reload()
{
    Settings* settings = Settings::instance();
    QCOMPARE(settings->digitGroupSpacing, Settings::DigitGroupSpacingMedium);
    for (auto spacing : {Settings::DigitGroupSpacingSmall, Settings::DigitGroupSpacingLarge,
                         Settings::DigitGroupSpacingMedium}) {
        settings->digitGroupSpacing = spacing;
        settings->save();
        settings->digitGroupSpacing = Settings::DigitGroupSpacingMedium;
        settings->load();
        QCOMPARE(settings->digitGroupSpacing, spacing);
    }

    // Older versions stored 0 for no digit grouping. Bad values act the same.
    const QString key = QStringLiteral("SpeedCrunch/General/DigitGrouping");
    QSettings persisted(Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini"), QSettings::IniFormat);
    for (const QVariant& value : {QVariant(0), QVariant(-1), QVariant(4), QVariant(QStringLiteral("wide"))}) {
        settings->digitGroupSpacing = Settings::DigitGroupSpacingLarge;
        persisted.setValue(key, value);
        persisted.sync();
        settings->load();
        QCOMPARE(settings->digitGroupSpacing, Settings::DigitGroupSpacingMedium);
    }
    settings->digitGroupSpacing = Settings::DigitGroupSpacingLarge;
    QVERIFY(settings->resetToDefaults());
    QCOMPARE(settings->digitGroupSpacing, Settings::DigitGroupSpacingMedium);
}

void TestSettingsDialogUi::multiplication_sign_applies_to_typed_input()
{
    PrivateSessionStorage storage;
    Settings* settings = Settings::instance();
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    Editor* editor = window.findChild<Editor*>();
    QVERIFY(editor);

    QPointer<SettingsDialog> dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([&dialog]() {
        if (dialog && dialog->isVisible())
            dialog->reject();
    });
    QComboBox* sign = comboForLabel(dialog, QStringLiteral("Multiplication sign"));
    QPushButton* apply = dialogButton(dialog, QDialogButtonBox::Apply);
    QVERIFY(sign && apply);
    QStringList choices;
    for (int index = 0; index < sign->count(); ++index)
        choices.append(sign->itemText(index));
    QCOMPARE(choices, (QStringList{QStringLiteral("Auto"), QString::fromUtf8("·"),
                                   QString::fromUtf8("×")}));
    QCOMPARE(sign->currentIndex(), 0);

    const auto typed = [editor](const QString& keys) {
        editor->clear();
        editor->setFocus();
        QTest::keyClicks(editor, keys);
        return editor->text();
    };
    QCOMPARE(typed(QStringLiteral("2*3")), QString::fromUtf8("2 × 3"));
    QCOMPARE(typed(QStringLiteral("x*2")), QString::fromUtf8("x × 2"));
    const QString power = typed(QStringLiteral("2**3"));
    QCOMPARE(power, QString::fromUtf8("2³"));

    sign->setCurrentIndex(1);
    // The setting waits for Apply.
    QCOMPARE(settings->multiplicationSign, char(MultiplicationSign::Auto));
    apply->click();
    QCOMPARE(settings->multiplicationSign, char(MultiplicationSign::Dot));
    QCOMPARE(MultiplicationSign::runtimeStyle(), char(MultiplicationSign::Dot));
    QCOMPARE(typed(QStringLiteral("2*3")), QString::fromUtf8("2 · 3"));
    // Two signs still make a power.
    QCOMPARE(typed(QStringLiteral("2**3")), power);

    sign->setCurrentIndex(2);
    apply->click();
    QCOMPARE(settings->multiplicationSign, char(MultiplicationSign::Cross));
    QCOMPARE(typed(QString::fromUtf8("2·3")), QString::fromUtf8("2 × 3"));

    sign->setCurrentIndex(0);
    dialogButton(dialog, QDialogButtonBox::Cancel)->click();
    QCOMPARE(settings->multiplicationSign, char(MultiplicationSign::Cross));
}

void TestSettingsDialogUi::multiplication_sign_survives_settings_reload()
{
    Settings* settings = Settings::instance();
    QCOMPARE(settings->multiplicationSign, char(MultiplicationSign::Auto));
    for (char style : {MultiplicationSign::Dot, MultiplicationSign::Cross, MultiplicationSign::Auto}) {
        settings->multiplicationSign = style;
        settings->save();
        settings->multiplicationSign = MultiplicationSign::Auto;
        MultiplicationSign::setRuntimeStyle(MultiplicationSign::Auto);
        settings->load();
        QCOMPARE(settings->multiplicationSign, style);
        QCOMPARE(MultiplicationSign::runtimeStyle(), style);
    }

    // Bad values read as Auto.
    const QString key = QStringLiteral("SpeedCrunch/General/MultiplicationSign");
    QSettings persisted(Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini"), QSettings::IniFormat);
    for (const QVariant& value : {QVariant(0), QVariant(QStringLiteral("x")), QVariant(QStringLiteral("dc"))}) {
        settings->multiplicationSign = MultiplicationSign::Dot;
        persisted.setValue(key, value);
        persisted.sync();
        settings->load();
        QCOMPARE(settings->multiplicationSign, char(MultiplicationSign::Auto));
    }
    settings->multiplicationSign = MultiplicationSign::Cross;
    MultiplicationSign::setRuntimeStyle(MultiplicationSign::Cross);
    QVERIFY(settings->resetToDefaults());
    QCOMPARE(settings->multiplicationSign, char(MultiplicationSign::Auto));
    QCOMPARE(MultiplicationSign::runtimeStyle(), char(MultiplicationSign::Auto));
}

void TestSettingsDialogUi::style_presets_and_window_parts_follow_each_other()
{
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    settings->menuAppearance = Settings::MenuAppearanceSystem;
    settings->dockAppearance = Settings::DockAppearanceSystem;
    settings->statusBarAppearance = Settings::StatusBarAppearanceSystem;
    settings->toolTipAppearance = Settings::ToolTipAppearanceSystem;
    settings->keypadAppearance = Settings::KeypadAppearanceClassic;
    settings->editorDisplayStyle = Settings::EditorDisplayClassic;
    MainWindow window(false);
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    QComboBox* preset = comboForLabel(dialog, QStringLiteral("Style preset"));
    QComboBox* menus = comboForLabel(dialog, QStringLiteral("Menus"));
    QComboBox* docks = comboForLabel(dialog, QStringLiteral("Docks"));
    QComboBox* keypad = comboForLabel(dialog, QStringLiteral("Keypad"));
    QVERIFY(preset && menus && docks && keypad);
    // The user manual is a dock, so it has no style of its own.
    QVERIFY(!comboForLabel(dialog, QStringLiteral("User manual")));
    // The preset and all of its parts are on one tab.
    for (QComboBox* combo : {menus, docks, keypad})
        QCOMPARE(combo->parentWidget()->parentWidget(), preset->parentWidget()->parentWidget());
    QCOMPARE(preset->currentText(), QStringLiteral("Classic"));
    QCOMPARE(menus->currentText(), QStringLiteral("System"));

    preset->setCurrentIndex(preset->findText(QStringLiteral("Modern")));
    QCOMPARE(menus->currentText(), QStringLiteral("SpeedCrunch Theme"));
    QCOMPARE(docks->currentText(), QStringLiteral("SpeedCrunch Theme"));
    QCOMPARE(keypad->currentText(), QStringLiteral("Modern"));
    QCOMPARE(settings->menuAppearance, Settings::MenuAppearanceSystem);

    docks->setCurrentIndex(docks->findText(QStringLiteral("System")));
    QCOMPARE(preset->currentText(), QStringLiteral("Custom"));
    menus->setCurrentIndex(menus->findText(QStringLiteral("System")));
    keypad->setCurrentIndex(keypad->findText(QStringLiteral("Classic")));
    for (const QString& label : {QStringLiteral("Input and results"), QStringLiteral("Status bar"),
                                 QStringLiteral("Tooltips")})
        comboForLabel(dialog, label)->setCurrentIndex(0);
    QCOMPARE(preset->currentText(), QStringLiteral("Classic"));
    // Hybrid themes only the docks.
    docks->setCurrentIndex(docks->findText(QStringLiteral("SpeedCrunch Theme")));
    QCOMPARE(preset->currentText(), QStringLiteral("Hybrid"));
    preset->setCurrentIndex(preset->findText(QStringLiteral("Classic")));
    QCOMPARE(docks->currentText(), QStringLiteral("System"));
    preset->setCurrentIndex(preset->findText(QStringLiteral("Hybrid")));
    QCOMPARE(docks->currentText(), QStringLiteral("SpeedCrunch Theme"));
    QCOMPARE(menus->currentText(), QStringLiteral("System"));

    dialogButton(dialog, QDialogButtonBox::Apply)->click();
    QCOMPARE(settings->dockAppearance, Settings::DockAppearanceSpeedCrunch);
    QCOMPARE(settings->menuAppearance, Settings::MenuAppearanceSystem);
    QVERIFY(actionWithId(window, QStringLiteral("settingsAppearancePresetHybrid"))->isChecked());
    QCOMPARE(preset->currentText(), QStringLiteral("Hybrid"));
}

void TestSettingsDialogUi::plots_follow_dock_style()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    settings->dockAppearance = Settings::DockAppearanceSystem;
    settings->colorScheme = QStringLiteral("One Dark");
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QAction* showPlots = actionWithId(window, QStringLiteral("sessionNewPlot"));
    QVERIFY(showPlots);
    showPlots->trigger();
    auto* page = window.findChild<PlotsWidget*>();
    QVERIFY(page);
    auto* canvas = page->findChild<PlotCanvas*>();
    auto* group = page->findChild<QGroupBox*>();
    auto* scroll = page->findChild<QScrollArea*>();
    auto* error = page->findChild<QLabel*>(QStringLiteral("plotExpressionError"));
    QVERIFY(canvas && group && scroll && error);
    auto* remove = scroll->findChild<QToolButton*>();
    QVERIFY(remove);
    auto* checkBox = remove->parentWidget()->findChild<QCheckBox*>();
    QVERIFY(checkBox);
    const auto pixelAt = [group](const QImage& image, QWidget* widget, QPoint point) {
        return image.pixelColor((QPointF(widget->mapTo(group, point)) * image.devicePixelRatio()).toPoint()).rgb();
    };
    const auto verifySystemBackground = [&] {
        const QImage image = group->grab().toImage();
        const int rowY = checkBox->mapTo(group, checkBox->rect().center()).y();
        const QPoint rowMargin(qMax(3, scroll->x() / 2), rowY);
        const QRgb groupBackground = pixelAt(image, group, rowMargin);
        const QPoint controlGap(checkBox->geometry().right() + 1, checkBox->geometry().center().y());
        QCOMPARE(pixelAt(image, checkBox->parentWidget(), controlGap), groupBackground);
        QCOMPARE(pixelAt(image, remove, {2, remove->height() / 2}), groupBackground);
    };
    verifySystemBackground();
    const QColor systemBackground = canvas->palette().color(QPalette::Base);
    // A plot page is a session page, so it uses the result display color.
    const QColor themeBackground = ThemeAppearance::generatedSurfaceColors(settings).result.background;

    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    QComboBox* choice = comboForLabel(dialog, QStringLiteral("Docks"));
    auto* apply = dialogButton(dialog, QDialogButtonBox::Apply);
    QVERIFY(choice && apply);
    choice->setCurrentIndex(choice->findText(QStringLiteral("SpeedCrunch Theme")));
    apply->click();
    QCOMPARE(settings->dockAppearance, Settings::DockAppearanceSpeedCrunch);
    QCOMPARE(canvas->palette().color(QPalette::Base).rgb(), themeBackground.rgb());
    QVERIFY(!group->styleSheet().isEmpty());
    QVERIFY(!scroll->verticalScrollBar()->styleSheet().isEmpty());
    QTest::keyClick(page->findChild<QLineEdit*>(QStringLiteral("plotExpression")), Qt::Key_Return);
    const auto rows = page->findChildren<QLineEdit*>(QStringLiteral("plotExpression"));
    QCOMPARE(rows.size(), 2);
    for (const auto* row : rows)
        QVERIFY(!row->styleSheet().isEmpty());

    QCoreApplication::processEvents();
    const QImage image = group->grab().toImage();
    const int rowCenter = scroll->geometry().center().y();
    QCOMPARE(pixelAt(image, group, {qMax(3, scroll->x() / 2), rowCenter}), themeBackground.rgb());
    QCOMPARE(pixelAt(image, scroll->widget(), {1, 1}), themeBackground.rgb());
    QCOMPARE(pixelAt(image, remove, {2, remove->height() / 2}), themeBackground.rgb());
    QCOMPARE(pixelAt(image, error, error->rect().center()), themeBackground.rgb());

    settings->load();
    QCOMPARE(settings->dockAppearance, Settings::DockAppearanceSpeedCrunch);
    choice->setCurrentIndex(choice->findText(QStringLiteral("System")));
    apply->click();
    QCOMPARE(settings->dockAppearance, Settings::DockAppearanceSystem);
    QCOMPARE(canvas->palette().color(QPalette::Base).rgb(), systemBackground.rgb());
    QVERIFY(group->styleSheet().isEmpty());
    QVERIFY(scroll->verticalScrollBar()->styleSheet().isEmpty());
    for (const auto* row : rows)
        QVERIFY(row->styleSheet().isEmpty());
    QCoreApplication::processEvents();
    verifySystemBackground();

#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    if (QGuiApplication::platformName() == QStringLiteral("cocoa")) {
        QAction mode;
        const auto setMode = [&](Settings::SystemColorMode value) {
            mode.setData(value);
            return QMetaObject::invokeMethod(&window, "setSystemColorMode", Q_ARG(QAction*, &mode));
        };
        const auto originalMode = settings->systemColorMode;
        const auto restoreMode = qScopeGuard([&] { setMode(originalMode); });
        for (auto value : {Settings::SystemColorModeLight, Settings::SystemColorModeDark}) {
            QVERIFY(setMode(value));
            QTRY_COMPARE(canvas->palette().color(QPalette::Base).lightness() < 128,
                         value == Settings::SystemColorModeDark);
            verifySystemBackground();
        }
    }
#endif
}

void TestSettingsDialogUi::keypad_section_changes_the_window_keypad()
{
    MainWindowStateGuard guard;
    Settings::instance()->keypadVisible = false;
    MainWindow window(false);
    QAction* disabled = actionWithId(window, QStringLiteral("viewKeypadDisabled"));
    QAction* basic = actionWithId(window, QStringLiteral("viewKeypadBasicWide"));
    QVERIFY(disabled && basic);
    if (!disabled->isChecked())
        disabled->trigger();
    QVERIFY(disabled->isChecked());

    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    dialog->showOption(QStringLiteral("keypadZoom"));
    QCOMPARE(currentSection(dialog), QStringLiteral("Keypad"));
    // View > Keypad chooses the layout.
    QVERIFY(!labelWithText(dialog, QStringLiteral("Layout")));
    QComboBox* zoom = comboForLabel(dialog, QStringLiteral("Zoom"));
    QVERIFY(zoom);
    // The custom keypad is edited on the page itself, not in a dialog of its own.
    QVERIFY(!pushButtonWithText(dialog, QStringLiteral("Edit Custom Keypad...")));
    QWidget* customKeypad = dialog->findChild<QWidget*>(QStringLiteral("CustomKeypadPage"));
    QVERIFY(customKeypad && customKeypad->isVisible());
    // A hidden keypad keeps its zoom for the next time it shows.
    QVERIFY(zoom->isEnabled());
    zoom->setCurrentIndex(zoom->findText(QStringLiteral("150%")));
    dialogButton(dialog, QDialogButtonBox::Apply)->click();
    QVERIFY(actionWithId(window, QStringLiteral("viewKeypadZoom150"))->isChecked());
    QVERIFY(!dialog->hasPendingChanges());
    QVERIFY(disabled->isChecked());

    basic->trigger();
    dialog->refresh();
    QVERIFY(zoom->isEnabled());
    QCOMPARE(zoom->currentText(), QStringLiteral("150%"));
    zoom->setCurrentIndex(zoom->findText(QStringLiteral("75%")));
    dialogButton(dialog, QDialogButtonBox::Apply)->click();
    QVERIFY(actionWithId(window, QStringLiteral("viewKeypadZoom75"))->isChecked());
    QVERIFY(!dialog->hasPendingChanges());
}

void TestSettingsDialogUi::export_layout_settings_apply_and_reload_data()
{
    QTest::addColumn<bool>("savedOldDefaults");
    QTest::newRow("fresh") << false;
    QTest::newRow("saved-old-defaults") << true;
}

void TestSettingsDialogUi::export_layout_settings_apply_and_reload()
{
    QFETCH(bool, savedOldDefaults);
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    if (savedOldDefaults) {
        QSettings persisted(Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini"), QSettings::IniFormat);
        persisted.setValue(QStringLiteral("SpeedCrunch/Export/Comments"), 0);
        persisted.setValue(QStringLiteral("SpeedCrunch/Export/Separator"), 0);
        persisted.setValue(QStringLiteral("SpeedCrunch/Export/SingleLine"), false);
        persisted.sync();
        settings->load();
    }
    MainWindow window(false);
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    dialog->showPage(QStringLiteral("exportLayout"));
    QCOMPARE(currentSection(dialog), QStringLiteral("Export"));
    QCheckBox* title = checkBoxWithText(dialog, QStringLiteral("Show title"));
    QComboBox* comments = comboForLabel(dialog, QStringLiteral("Comments"));
    QComboBox* separator = comboForLabel(dialog, QStringLiteral("Separator"));
    QComboBox* calculations = comboForLabel(dialog, QStringLiteral("Calculations"));
    QCheckBox* numbers = checkBoxWithText(dialog, QStringLiteral("Show page numbers"));
    QVERIFY(title && comments && separator && calculations && numbers);
    QVERIFY(title->isChecked());
    QCOMPARE(comments->count(), 3);
    QCOMPARE(comments->currentText(), QStringLiteral("Above calculations"));
    QCOMPARE(separator->count(), 2);
    QCOMPARE(separator->currentText(), QStringLiteral("On"));
    QCOMPARE(calculations->currentText(), QStringLiteral("Single line"));
    QVERIFY(numbers->isChecked());

    title->click();
    comments->setCurrentIndex(comments->findText(QStringLiteral("Below calculations")));
    separator->setCurrentIndex(separator->findText(QStringLiteral("Off")));
    calculations->setCurrentIndex(calculations->findText(QStringLiteral("Multiline")));
    numbers->click();
    QVERIFY(settings->exportTitle);
    QCOMPARE(settings->exportComments, Settings::ExportComments::Above);
    QCOMPARE(settings->exportSeparator, Settings::ExportSeparator::On);
    QVERIFY(settings->exportSingleLine);
    QVERIFY(settings->exportPageNumbers);

    dialogButton(dialog, QDialogButtonBox::Apply)->click();
    QVERIFY(!dialog->hasPendingChanges());
    QVERIFY(!settings->exportTitle);
    QCOMPARE(settings->exportComments, Settings::ExportComments::Below);
    QCOMPARE(settings->exportSeparator, Settings::ExportSeparator::Off);
    QVERIFY(!settings->exportSingleLine);
    QVERIFY(!settings->exportPageNumbers);

    settings->exportTitle = true;
    settings->exportComments = Settings::ExportComments::Above;
    settings->exportSeparator = Settings::ExportSeparator::On;
    settings->exportSingleLine = true;
    settings->exportPageNumbers = true;
    settings->load();
    QVERIFY(!settings->exportTitle);
    QCOMPARE(settings->exportComments, Settings::ExportComments::Below);
    QCOMPARE(settings->exportSeparator, Settings::ExportSeparator::Off);
    QVERIFY(!settings->exportSingleLine);
    QVERIFY(!settings->exportPageNumbers);
}

void TestSettingsDialogUi::export_section_sets_pdf_paper_orientation_and_resolution()
{
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    QVERIFY(settings->pdfPageSize.isEmpty());
    QVERIFY(!settings->pdfLandscape);
    QCOMPARE(settings->pdfResolution, 300);
    MainWindow window(false);
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    dialog->showPage(QStringLiteral("exportLayout"));
    QCOMPARE(currentSection(dialog), QStringLiteral("Export"));
    QTabWidget* tabs = currentTabs(dialog);
    QCOMPARE(tabs->tabText(tabs->currentIndex()), QStringLiteral("Layout"));
    QComboBox* paper = comboForLabel(dialog, QStringLiteral("Paper size"));
    QComboBox* orientation = comboForLabel(dialog, QStringLiteral("Orientation"));
    QComboBox* resolution = comboForLabel(dialog, QStringLiteral("Resolution"));
    QVERIFY(paper && orientation && resolution);
    // Orientation sits between the paper size and the resolution in the PDF group.
    auto* group = qobject_cast<QGroupBox*>(orientation->parentWidget()->parentWidget());
    QVERIFY(group);
    QCOMPARE(group->title(), QStringLiteral("PDF"));
    auto* form = qobject_cast<QFormLayout*>(group->layout());
    QVERIFY(form);
    const auto row = [form](QWidget* combo) {
        int index = -1;
        QFormLayout::ItemRole role;
        form->getWidgetPosition(combo->parentWidget(), &index, &role);
        return index;
    };
    QVERIFY(row(paper) >= 0);
    QCOMPARE(row(orientation), row(paper) + 1);
    QCOMPARE(row(resolution), row(orientation) + 1);

    // Without a setting, the paper size is the usual one of the system locale.
    const QLocale locale;
    const auto paperName = [&locale](const QString& name, double width, double height, const QString& unit) {
        return QStringLiteral("%1 (%2 × %3 %4)")
            .arg(name, locale.toString(width), locale.toString(height), unit);
    };
    const QString a4 = paperName(QStringLiteral("A4"), 210, 297, QStringLiteral("mm"));
    const QString letter = paperName(QStringLiteral("Letter / ANSI A"), 8.5, 11, QStringLiteral("in"));
    const QString defaultPaper = QLocale::system().measurementSystem() == QLocale::ImperialUSSystem ? letter : a4;
    QCOMPARE(paper->currentText(), defaultPaper);
    QStringList papers;
    for (int index = 0; index < paper->count(); ++index)
        papers.append(paper->itemText(index));
    QCOMPARE(papers, QStringList({paperName(QStringLiteral("A3"), 297, 420, QStringLiteral("mm")), a4,
                                  paperName(QStringLiteral("A5"), 148, 210, QStringLiteral("mm")), letter,
                                  paperName(QStringLiteral("Legal"), 8.5, 14, QStringLiteral("in")),
                                  paperName(QStringLiteral("Tabloid / ANSI B"), 11, 17, QStringLiteral("in"))}));
    QCOMPARE(orientation->currentText(), QStringLiteral("Portrait"));
    QStringList orientations;
    for (int index = 0; index < orientation->count(); ++index)
        orientations.append(orientation->itemText(index));
    QCOMPARE(orientations, QStringList({QStringLiteral("Portrait"), QStringLiteral("Landscape")}));
    QCOMPARE(resolution->currentText(), QStringLiteral("300 dpi"));
    QStringList resolutions;
    for (int index = 0; index < resolution->count(); ++index)
        resolutions.append(resolution->itemText(index));
    QCOMPARE(resolutions, QStringList({QStringLiteral("72 dpi"), QStringLiteral("96 dpi"),
                                       QStringLiteral("150 dpi"), QStringLiteral("300 dpi"),
                                       QStringLiteral("600 dpi"), QStringLiteral("1200 dpi")}));

    // The changes wait for Apply, and then they are saved.
    paper->setCurrentIndex(papers.indexOf(paperName(QStringLiteral("Legal"), 8.5, 14, QStringLiteral("in"))));
    orientation->setCurrentIndex(orientations.indexOf(QStringLiteral("Landscape")));
    resolution->setCurrentIndex(resolutions.indexOf(QStringLiteral("1200 dpi")));
    QVERIFY(settings->pdfPageSize.isEmpty());
    QVERIFY(!settings->pdfLandscape);
    QCOMPARE(settings->pdfResolution, 300);
    dialogButton(dialog, QDialogButtonBox::Apply)->click();
    QVERIFY(!dialog->hasPendingChanges());
    QCOMPARE(settings->pdfPageSize, QStringLiteral("Legal"));
    QVERIFY(settings->pdfLandscape);
    QCOMPARE(settings->pdfResolution, 1200);
    QSettings persisted(Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini"), QSettings::IniFormat);
    QCOMPARE(persisted.value(QStringLiteral("SpeedCrunch/Export/PdfPageSize")).toString(), QStringLiteral("Legal"));
    QVERIFY(persisted.value(QStringLiteral("SpeedCrunch/Export/PdfLandscape")).toBool());
    QCOMPARE(persisted.value(QStringLiteral("SpeedCrunch/Export/PdfResolution")).toInt(), 1200);

    // Missing or unsupported values show the defaults.
    settings->pdfPageSize.clear();
    settings->pdfLandscape = false;
    settings->pdfResolution = 123;
    dialog->refresh();
    QCOMPARE(resolution->currentText(), QStringLiteral("300 dpi"));
    QCOMPARE(orientation->currentText(), QStringLiteral("Portrait"));
    QCOMPARE(paper->currentText(), defaultPaper);
    settings->load();
    dialog->refresh();
    QCOMPARE(resolution->currentText(), QStringLiteral("1200 dpi"));
    QCOMPARE(orientation->currentText(), QStringLiteral("Landscape"));
    QCOMPARE(paper->currentText(), paperName(QStringLiteral("Legal"), 8.5, 14, QStringLiteral("in")));

    // Choosing Portrait again turns landscape off.
    orientation->setCurrentIndex(orientations.indexOf(QStringLiteral("Portrait")));
    dialogButton(dialog, QDialogButtonBox::Apply)->click();
    QVERIFY(!settings->pdfLandscape);
    persisted.sync();
    QVERIFY(!persisted.value(QStringLiteral("SpeedCrunch/Export/PdfLandscape")).toBool());
}

void TestSettingsDialogUi::notation_and_precision_is_on_the_format_tab()
{
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    MainWindow window(false);
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    dialog->showPage(QStringLiteral("format"));
    QCOMPARE(currentSection(dialog), QStringLiteral("Results"));
    QCOMPARE(currentTabs(dialog)->tabText(currentTabs(dialog)->currentIndex()), QStringLiteral("Format"));
    auto* editor = dialog->findChild<ResultSlotsEditor*>();
    QVERIFY(editor && editor->isVisible());

    // The table comes first, then the Rounding group. The unit options
    // have the second tab.
    const auto top = [dialog](QWidget* widget) { return widget->mapTo(dialog, QPoint()).y(); };
    QLabel* rounding = labelWithText(dialog, QStringLiteral("Rounding mode"));
    QCheckBox* zeroes = checkBoxWithText(dialog, QStringLiteral("Remove trailing zeroes"));
    QLabel* sign = labelWithText(dialog, QStringLiteral("Multiplication sign"));
    QVERIFY(rounding && zeroes && sign);
    QVERIFY(top(editor) < top(rounding));
    QVERIFY(top(rounding) < top(zeroes));
    // The multiplication sign has a group of its own, below the Rounding group.
    QVERIFY(sign->isVisible());
    QVERIFY(top(zeroes) < top(sign));
    auto* signGroup = qobject_cast<QGroupBox*>(sign->parentWidget());
    QVERIFY(signGroup);
    QCOMPARE(signGroup->title(), QStringLiteral("Signs"));
    QVERIFY(!zeroes->isAncestorOf(sign) && !signGroup->isAncestorOf(zeroes));
    QCOMPARE(currentTabs(dialog)->tabText(1), QStringLiteral("Units"));
    QVERIFY(!labelWithText(dialog, QStringLiteral("Unit notation"))->isVisible());
    QComboBox* mainNotation = editor->findChildren<QComboBox*>().value(0);
    QVERIFY(mainNotation);

    // An extra line belongs to all windows.
    QCheckBox* extraLine = editor->findChildren<QCheckBox*>().value(2);
    QVERIFY(extraLine && extraLine->isEnabled());
    const bool extraEnabled = settings->secondaryResultEnabled;
    extraLine->setChecked(!extraEnabled);
    QVERIFY(dialog->hasPendingChanges());
    QVERIFY(!dialog->hasPendingCurrentWindowChanges());

    // The main line waits for Apply, like the other settings.
    mainNotation->setCurrentIndex(mainNotation->findData(QStringLiteral("e")));
    QVERIFY(dialog->hasPendingCurrentWindowChanges());
    QVERIFY(!actionWithId(window, QStringLiteral("settingsResultFormatScientific"))->isChecked());
    dialogButton(dialog, QDialogButtonBox::Apply)->click();
    QVERIFY(!dialog->hasPendingChanges());
    QCOMPARE(settings->resultFormat, 'e');
    QCOMPARE(settings->secondaryResultEnabled, !extraEnabled);
    QVERIFY(actionWithId(window, QStringLiteral("settingsResultFormatScientific"))->isChecked());

    // Cancel drops a change that waits.
    mainNotation->setCurrentIndex(mainNotation->findData(QStringLiteral("h")));
    dialogButton(dialog, QDialogButtonBox::Cancel)->click();
    QCOMPARE(settings->resultFormat, 'e');
}

void TestSettingsDialogUi::keep_large_results_in_fixed_point_applies_and_persists()
{
    PrivateSessionStorage storage;
    Settings* settings = Settings::instance();
    settings->resultFormat = 'g';
    settings->resultPrecision = 6;
    MainWindow window(false);
    auto* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    dialog->showPage(QStringLiteral("format"));
    auto* keepLargeFixed = checkBoxWithText(dialog, QStringLiteral("Keep large results in fixed-point"));
    auto* apply = dialogButton(dialog, QDialogButtonBox::Apply);
    QVERIFY(keepLargeFixed && apply);
    QVERIFY(!keepLargeFixed->isChecked());

    const Quantity large(HNumber("1234567890123456"));
    const QString scientific = QStringLiteral("1.234568e15");
    const QString fixed = QStringLiteral("1234567890123456.000000");
    QCOMPARE(NumberFormatter::format(large), scientific);
    keepLargeFixed->setChecked(true);
    QVERIFY(apply->isEnabled());
    QVERIFY(!dialog->hasPendingCurrentWindowChanges());
    QCOMPARE(NumberFormatter::format(large), scientific);

    apply->click();
    QVERIFY(!apply->isEnabled());
    QCOMPARE(NumberFormatter::format(large), fixed);
    QCOMPARE(NumberFormatter::format(large, 'e'), scientific);
    QCOMPARE(NumberFormatter::format(Quantity(HNumber("0.00000012"))),
             QStringLiteral("1.200000e") + MathDsl::SubOp + QLatin1Char('7'));

    keepLargeFixed->setChecked(false);
    dialogButton(dialog, QDialogButtonBox::Cancel)->click();
    QCOMPARE(NumberFormatter::format(large), fixed);
    settings->save();
    settings->keepLargeResultsInFixedPoint = false;
    settings->load();
    QVERIFY(settings->keepLargeResultsInFixedPoint);
}

void TestSettingsDialogUi::user_definitions_have_a_section_of_their_own()
{
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    // Applying saves the definitions in their own file.
    const QString path = QDir(Settings::getDataPath()).filePath(QStringLiteral("definitions.json"));
    QFile file(path);
    const bool hadFile = file.exists();
    QByteArray contents;
    if (hadFile && file.open(QIODevice::ReadOnly)) {
        contents = file.readAll();
        file.close();
    }
    const auto restoreFile = qScopeGuard([&]() {
        if (!hadFile) {
            QFile::remove(path);
        } else if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            file.write(contents);
            file.close();
        }
    });
    MainWindow window(false);
    // The window reads the definitions from their file when it starts.
    settings->startupUserDefinitions = QStringLiteral("sectionvalue=3");
    // The User Definitions... action opens the section.
    actionWithId(window, QStringLiteral("sessionImportUserDefinitions"))->trigger();
    SettingsDialog* dialog = visibleSettingsDialog();
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    QCOMPARE(currentSection(dialog), QStringLiteral("User Definitions"));
    auto* editor = dialog->findChild<QPlainTextEdit*>(QStringLiteral("UserDefinitionsEditor"));
    QVERIFY(editor && editor->isVisible());
    QCOMPARE(editor->toPlainText(), QStringLiteral("sectionvalue=3"));
    // The editor fills the page.
    QVERIFY(editor->height() > dialog->height() / 3);
    QVERIFY(pushButtonWithText(dialog, QStringLiteral("Validate")));
    // It has no Apply button of its own. The dialog's buttons apply it.
    QVERIFY(!pushButtonWithText(dialog->findChild<QWidget*>(QStringLiteral("UserDefinitionsPage")),
                                QStringLiteral("Apply")));
    // The note about the definitions is below the editor.
    QLabel* info = dialog->findChild<QLabel*>(QStringLiteral("UserDefinitionsInfo"));
    QVERIFY(info && info->isVisible());
    QVERIFY(info->mapTo(dialog, QPoint()).y() >= editor->mapTo(dialog, QPoint(0, editor->height())).y());
    editor->setPlainText(QStringLiteral("sectionvalue=4"));
    QVERIFY(dialog->hasPendingChanges());
    QVERIFY(!dialog->hasPendingCurrentWindowChanges());
    QCOMPARE(settings->startupUserDefinitions, QStringLiteral("sectionvalue=3"));
    // Correct definitions apply without a message.
    bool sawMessage = false;
    QTimer::singleShot(0, dialog, [&sawMessage]() {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            sawMessage = true;
            box->accept();
        }
    });
    dialogButton(dialog, QDialogButtonBox::Apply)->click();
    QCoreApplication::processEvents();
    QVERIFY(!sawMessage);
    QCOMPARE(settings->startupUserDefinitions, QStringLiteral("sectionvalue=4"));
    QVERIFY(!dialog->hasPendingChanges());

    // Definitions with errors keep the dialog open on their section, and the
    // other changes still apply.
    editor->setPlainText(QStringLiteral("sectionvalue=5\n1+"));
    const bool savePosition = settings->windowPositionSave;
    dialog->showOption(QStringLiteral("settingsBehaviorSaveWindowPositionOnExit"));
    QCOMPARE(currentSection(dialog), QStringLiteral("General"));
    QCheckBox* save = checkBoxWithText(dialog, QStringLiteral("Save window position on exit"));
    QVERIFY(save);
    save->click();
    QString messageSection;
    QString message;
    QTimer::singleShot(0, dialog, [&]() {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            messageSection = currentSection(dialog);
            message = box->informativeText();
            box->accept();
        }
    });
    dialogButton(dialog, QDialogButtonBox::Ok)->click();
    QVERIFY(dialog->isVisible());
    QCOMPARE(messageSection, QStringLiteral("User Definitions"));
    QVERIFY2(message.contains(QLatin1Char('2')), qPrintable(message));
    QCOMPARE(settings->windowPositionSave, !savePosition);
    QCOMPARE(settings->startupUserDefinitions, QStringLiteral("sectionvalue=4"));
    QVERIFY(dialog->hasPendingChanges());
    // The text cursor is on the first line with an error.
    QCOMPARE(editor->textCursor().blockNumber(), 1);
}

void TestSettingsDialogUi::user_definitions_report_a_failed_save()
{
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    const QString path = UserDefinitions::filePath();
    // A folder in place of the file makes saving fail for every user.
    const QString backup = path + QStringLiteral(".test-backup");
    const bool hadFile = QFile::exists(path);
    if (hadFile)
        QVERIFY(QFile::rename(path, backup));
    const auto restoreFile = qScopeGuard([&]() {
        QDir().rmdir(path);
        QFile::remove(path);
        if (hadFile)
            QFile::rename(backup, path);
    });
    settings->startupUserDefinitions = QStringLiteral("savedvalue=1");
    QVERIFY(UserDefinitions::saveFrom(settings));
    settings->startupUserDefinitions.clear();
    UserDefinitions::loadInto(settings);
    QCOMPARE(settings->startupUserDefinitions, QStringLiteral("savedvalue=1"));
    QVERIFY(QFile::remove(path));
    QVERIFY(QDir().mkpath(path));
    QVERIFY(!UserDefinitions::saveFrom(settings));

    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    actionWithId(window, QStringLiteral("sessionImportUserDefinitions"))->trigger();
    SettingsDialog* dialog = visibleSettingsDialog();
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    auto* editor = dialog->findChild<QPlainTextEdit*>(QStringLiteral("UserDefinitionsEditor"));
    QVERIFY(editor);
    editor->setPlainText(QStringLiteral("savedvalue=2"));
    dialogButton(dialog, QDialogButtonBox::Apply)->click();
    QTRY_VERIFY2(visibleResultPreviewText(window).contains(QStringLiteral("definitions.json")),
                 qPrintable(visibleResultPreviewText(window)));
}

void TestSettingsDialogUi::user_definitions_line_numbers_match_the_docks()
{
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    settings->constantsDockVisible = true;
    settings->dockAppearance = Settings::DockAppearanceSpeedCrunch;
    settings->sessionLayoutJson.clear();
    settings->windowState.clear();
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QCoreApplication::processEvents();
    auto* constants = window.findChild<QDockWidget*>(QStringLiteral("ConstantsDock"));
    QVERIFY(constants && constants->widget());
    const QColor dock = constants->widget()->palette().color(QPalette::Window);

    actionWithId(window, QStringLiteral("sessionImportUserDefinitions"))->trigger();
    SettingsDialog* dialog = visibleSettingsDialog();
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    auto* lineNumbers = dialog->findChild<QPlainTextEdit*>(QStringLiteral("UserDefinitionsLineNumbers"));
    QVERIFY(lineNumbers);
    const auto colors = [lineNumbers]() {
        const QRegularExpression pattern(QStringLiteral("background: (#[0-9a-f]+); color: (#[0-9a-f]+)"));
        const QRegularExpressionMatch match = pattern.match(lineNumbers->styleSheet());
        return std::make_pair(QColor(match.captured(1)), QColor(match.captured(2)));
    };
    QCOMPARE(colors().first.rgb(), dock.rgb());
    QVERIFY(contrastRatio(colors().second, colors().first) >= 4.5);

    // With system docks, the column uses the system colors.
    dialog->setValue(QStringLiteral("dockAppearance"), int(Settings::DockAppearanceSystem));
    dialogButton(dialog, QDialogButtonBox::Apply)->click();
    QCOMPARE(settings->dockAppearance, Settings::DockAppearanceSystem);
    QVERIFY(colors().first.rgb() != dock.rgb());
    QVERIFY(contrastRatio(colors().second, colors().first) >= 4.5);
}

void TestSettingsDialogUi::theme_page_waits_for_apply_and_previews_the_font()
{
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    settings->colorScheme = QStringLiteral("Duskfox");
    MainWindow window(false);
    // The Theme... action opens the theme page of the dialog.
    QVERIFY(QMetaObject::invokeMethod(&window, "showCustomThemeDialog", Qt::DirectConnection));
    SettingsDialog* dialog = visibleSettingsDialog();
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    QCOMPARE(currentSection(dialog), QStringLiteral("Appearance"));
    QCOMPARE(currentTabs(dialog)->tabText(currentTabs(dialog)->currentIndex()), QStringLiteral("Theme"));
    QWidget* page = dialog->findChild<QWidget*>(QStringLiteral("ThemeSettingsPage"));
    QVERIFY(page && page->isVisible());
    QVERIFY(labelWithText(dialog, QStringLiteral("Font")));
    QVERIFY(pushButtonWithText(page, QStringLiteral("Import...")));
    QVERIFY(pushButtonWithText(page, QStringLiteral("Export...")));

    auto* lightList = page->findChild<QListWidget*>(QStringLiteral("LightThemeList"));
    QVERIFY(lightList && lightList->count() > 0);
    QListWidgetItem* item = lightList->item(0);
    const QString scheme = item->data(Qt::UserRole).toString();
    QVERIFY(scheme != settings->colorScheme);
    lightList->setCurrentItem(item);
    item->setSelected(true);
    QVERIFY(dialog->hasPendingChanges());
    QVERIFY(dialogButton(dialog, QDialogButtonBox::Apply)->isEnabled());
    QCOMPARE(settings->colorScheme, QStringLiteral("Duskfox"));

    // The preview uses the font that waits for Apply too.
    const QString family = visibleFontFamily();
    QVERIFY(!family.isEmpty());
    dialog->setValue(QStringLiteral("displayFont"), QFont(family, 21).toString());
    auto* preview = page->findChild<QWidget*>(QStringLiteral("ThemePreview"));
    QVERIFY(preview);
    QPlainTextEdit* resultPreview = nullptr;
    for (QPlainTextEdit* edit : preview->findChildren<QPlainTextEdit*>()) {
        if (qobject_cast<Editor*>(edit) == nullptr)
            resultPreview = edit;
    }
    QVERIFY(resultPreview);
    QCOMPARE(resultPreview->font().family(), family);
    QCOMPARE(resultPreview->font().pointSizeF(), 21.0);

    dialogButton(dialog, QDialogButtonBox::Apply)->click();
    QCOMPARE(settings->colorScheme, scheme);
    QVERIFY(!dialog->hasPendingChanges());

    // Cancel drops a theme that waits.
    lightList->setCurrentItem(lightList->item(lightList->count() - 1));
    lightList->item(lightList->count() - 1)->setSelected(true);
    const QString pending = lightList->item(lightList->count() - 1)->data(Qt::UserRole).toString();
    if (pending != scheme)
        QVERIFY(dialog->hasPendingChanges());
    dialogButton(dialog, QDialogButtonBox::Cancel)->click();
    QCOMPARE(settings->colorScheme, scheme);
}

void TestSettingsDialogUi::font_shows_a_readable_name_in_itself()
{
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    // The name macOS gives its system font.
    settings->displayFont = QFont(QStringLiteral(".AppleSystemUIFont"), 17).toString();
    MainWindow window(false);
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    QLabel* label = labelWithText(dialog, QStringLiteral("Font"));
    QVERIFY(label);
    auto* value = qobject_cast<QLabel*>(label->buddy()->parentWidget()->findChild<QLabel*>());
    QVERIFY(value);
    QCOMPARE(value->text(), QStringLiteral("System Font, 17 pt"));

    const QString family = visibleFontFamily();
    QVERIFY(!family.isEmpty());
    dialog->setValue(QStringLiteral("displayFont"), fontWithSize(family, 12.5).toString());
    QCOMPARE(value->text(), QStringLiteral("%1, %2 pt").arg(family, QLocale().toString(12.5)));
    // The name shows in its font, at the size of the other texts.
    QCOMPARE(value->font().family(), family);
    QCOMPARE(value->font().pointSizeF(), QApplication::font().pointSizeF());
}

void TestSettingsDialogUi::shortcuts_page_follows_apply_and_cancel()
{
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    MainWindow window(false);
    // The Keyboard Shortcuts... action opens the Shortcuts page.
    actionWithId(window, QStringLiteral("settingsKeyBindings"))->trigger();
    SettingsDialog* dialog = visibleSettingsDialog();
    QVERIFY(dialog);
    QCOMPARE(currentSection(dialog), QStringLiteral("Shortcuts"));
    auto* page = dialog->findChild<KeyBindingsPage*>();
    QVERIFY(page && page->isVisible());
    // The list fills the page instead of scrolling inside it.
    QVERIFY(page->height() > dialog->height() / 2);

    auto* recorder = page->findChild<QKeySequenceEdit*>(QStringLiteral("ShortcutSequence.editorConstants"));
    QVERIFY(recorder);
    recorder->setKeySequence(QKeySequence(QStringLiteral("Ctrl+Alt+K")));
    QVERIFY(dialog->hasPendingChanges());
    QVERIFY(dialogButton(dialog, QDialogButtonBox::Apply)->isEnabled());
    dialogButton(dialog, QDialogButtonBox::Cancel)->click();
    QVERIFY(settings->keyBindings.isEmpty());

    actionWithId(window, QStringLiteral("settingsKeyBindings"))->trigger();
    dialog = visibleSettingsDialog();
    QVERIFY(dialog);
    page = dialog->findChild<KeyBindingsPage*>();
    QVERIFY(page);
    recorder = page->findChild<QKeySequenceEdit*>(QStringLiteral("ShortcutSequence.editorConstants"));
    QVERIFY(recorder->keySequence().isEmpty());
    recorder->setKeySequence(QKeySequence(QStringLiteral("Ctrl+Alt+K")));
    dialogButton(dialog, QDialogButtonBox::Ok)->click();
    QVERIFY(!dialog->isVisible());
    QCOMPARE(settings->keyBindings.value(QStringLiteral("editorConstants")),
             QStringList{QStringLiteral("Ctrl+Alt+K")});
}

void TestSettingsDialogUi::current_window_options_follow_the_active_window()
{
    MainWindowStateGuard guard;
    MainWindow first(false);
    MainWindow second(false);
    first.show();
    second.show();
    QVERIFY(QTest::qWaitForWindowExposed(&first));
    QVERIFY(QTest::qWaitForWindowExposed(&second));
    if (!activate(second))
        return;
    actionWithId(second, QStringLiteral("settingsAngleUnitTurn"))->trigger();
    if (!activate(first))
        return;
    actionWithId(first, QStringLiteral("settingsAngleUnitDegree"))->trigger();

    SettingsDialog* dialog = openSettingsDialog(first);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    QCOMPARE(dialog->target(), &first);
    QComboBox* angle = comboForLabel(dialog, QStringLiteral("Angle mode"));
    QVERIFY(angle);
    QCOMPARE(angle->currentText(), QStringLiteral("Degree"));

    if (!activate(second))
        return;
    QTRY_COMPARE(dialog->target(), &second);
    QCOMPARE(angle->currentText(), QStringLiteral("Turn"));
    angle->setCurrentIndex(angle->findText(QStringLiteral("Gradian")));
    dialogButton(dialog, QDialogButtonBox::Apply)->click();
    QCOMPARE(angle->currentText(), QStringLiteral("Gradian"));

    if (!activate(first))
        return;
    QTRY_COMPARE(dialog->target(), &first);
    QCOMPARE(angle->currentText(), QStringLiteral("Degree"));
    if (!activate(second))
        return;
    QTRY_COMPARE(dialog->target(), &second);
    QCOMPARE(angle->currentText(), QStringLiteral("Gradian"));
}

void TestSettingsDialogUi::pending_window_change_stays_with_its_window()
{
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    MainWindow first(false);
    MainWindow second(false);
    first.show();
    second.show();
    QVERIFY(QTest::qWaitForWindowExposed(&first));
    QVERIFY(QTest::qWaitForWindowExposed(&second));
    if (!activate(first))
        return;
    SettingsDialog* dialog = openSettingsDialog(first);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    QComboBox* angle = comboForLabel(dialog, QStringLiteral("Angle mode"));
    QCheckBox* autoAns = checkBoxWithText(dialog, QStringLiteral("Auto-insert ans"));
    auto* note = dialog->findChild<QLabel*>(QStringLiteral("SettingsOtherWindowNote"));
    QVERIFY(angle && autoAns && note);
    QVERIFY(!dialog->isOtherWindowNoteVisible());
    const QString startAngle = angle->currentText();
    QVERIFY(startAngle != QStringLiteral("Turn"));
    angle->setCurrentIndex(angle->findText(QStringLiteral("Turn")));
    const bool insertAns = settings->autoAns;
    autoAns->setChecked(!insertAns);
    QVERIFY(dialog->hasPendingCurrentWindowChanges());

    if (!activate(second))
        return;
    QTest::qWait(50);
    QCOMPARE(dialog->target(), &first);
    QCOMPARE(angle->currentText(), QStringLiteral("Turn"));
    // The dialog says why it does not show the window used last.
    QVERIFY(dialog->isOtherWindowNoteVisible());
    QVERIFY(note->text().contains(QStringLiteral("another SpeedCrunch window")));

    dialogButton(dialog, QDialogButtonBox::Apply)->click();
    QCOMPARE(settings->autoAns, !insertAns);
    // Now the dialog shows the window used last, which kept its own angle mode.
    QCOMPARE(dialog->target(), &second);
    QCOMPARE(angle->currentText(), startAngle);
    QVERIFY(!dialog->isOtherWindowNoteVisible());

    // Shared changes stay pending when the window changes.
    autoAns->setChecked(insertAns);
    if (!activate(first))
        return;
    QTRY_COMPARE(dialog->target(), &first);
    QCOMPARE(angle->currentText(), QStringLiteral("Turn"));
    QCOMPARE(autoAns->isChecked(), insertAns);
    QVERIFY(dialog->hasPendingChanges());
    QVERIFY(!dialog->isOtherWindowNoteVisible());
    dialog->reject();
    QCOMPARE(settings->autoAns, !insertAns);
}

void TestSettingsDialogUi::search_filters_sections_and_tabs_and_marks_matches()
{
    MainWindowStateGuard guard;
    MainWindow window(false);
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    auto* search = dialog->findChild<QLineEdit*>(QStringLiteral("SettingsSearch"));
    QVERIFY(search);
    QCOMPARE(search->placeholderText(), QStringLiteral("Search"));
    QCOMPARE(search->accessibleName(), QStringLiteral("Search settings"));
    QVERIFY(search->isClearButtonEnabled());
    const QStringList allSections = visibleSections(dialog);

    search->setText(QStringLiteral("tooltip"));
    QCOMPARE(visibleSections(dialog), QStringList(QStringLiteral("Appearance")));
    QCOMPARE(currentSection(dialog), QStringLiteral("Appearance"));
    QCOMPARE(visibleTabs(currentTabs(dialog)), QStringList(QStringLiteral("Style")));
    QLabel* tooltips = labelWithText(dialog, QStringLiteral("Tooltips"));
    QLabel* menus = labelWithText(dialog, QStringLiteral("Menus"));
    QVERIFY(tooltips->autoFillBackground());
    // A second mark besides the color.
    QVERIFY(tooltips->font().bold());
    QVERIFY(!menus->autoFillBackground());
    QVERIFY(!menus->font().bold());
    const QString screenshots = qEnvironmentVariable("SPEEDCRUNCH_TEST_SETTINGS_SCREENSHOTS");
    if (!screenshots.isEmpty()) {
        QCoreApplication::processEvents();
        QVERIFY(dialog->grab().save(QDir(screenshots).filePath(QStringLiteral("settings-search.png"))));
    }

    // Every word must match, but section and tab titles count too.
    search->setText(QStringLiteral("results complex"));
    QCOMPARE(visibleSections(dialog), QStringList(QStringLiteral("Results")));
    QCOMPARE(visibleTabs(currentTabs(dialog)), QStringList(QStringLiteral("Complex Numbers")));
    search->setText(QStringLiteral("autocomplete"));
    QCOMPARE(visibleSections(dialog), QStringList(QStringLiteral("Editing")));
    QCOMPARE(visibleTabs(currentTabs(dialog)), QStringList(QStringLiteral("Autocomplete")));
    search->setText(QStringLiteral("bitfield width"));
    QCOMPARE(visibleSections(dialog), QStringList(QStringLiteral("Docks")));
    QCOMPARE(visibleTabs(currentTabs(dialog)), QStringList(QStringLiteral("Bitfield")));
    QLabel* bitWidth = labelWithText(dialog, QStringLiteral("Bit width"));
    QVERIFY(bitWidth && bitWidth->font().bold());

    search->setText(QStringLiteral("MathML comments"));
    QCOMPARE(visibleSections(dialog), QStringList(QStringLiteral("Export")));
    QCOMPARE(visibleTabs(currentTabs(dialog)), QStringList(QStringLiteral("Layout")));
    search->setText(QStringLiteral("LaTeX page numbers"));
    QCOMPARE(visibleSections(dialog), QStringList(QStringLiteral("Export")));
    QVERIFY(checkBoxWithText(dialog, QStringLiteral("Show page numbers"))->autoFillBackground());
    search->setText(QStringLiteral("MathML page numbers"));
    QVERIFY(visibleSections(dialog).isEmpty());

    search->setText(QStringLiteral("no such setting"));
    QVERIFY(visibleSections(dialog).isEmpty());
    QCOMPARE(currentSection(dialog), QStringLiteral("No matching settings"));

    search->clear();
    QCOMPARE(visibleSections(dialog), allSections);
    QVERIFY(!tooltips->autoFillBackground());
    QVERIFY(!tooltips->font().bold());
    QCOMPARE(visibleTabs(currentTabs(dialog)).size(), currentTabs(dialog)->count());

    // Return in the search field moves to the first match instead of closing.
    search->setText(QStringLiteral("blinking"));
    search->setFocus();
    QTest::keyClick(search, Qt::Key_Return);
    QVERIFY(dialog->isVisible());
}

void TestSettingsDialogUi::search_finds_shortcuts_and_themes()
{
    MainWindowStateGuard guard;
    MainWindow window(false);
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    auto* search = dialog->findChild<QLineEdit*>(QStringLiteral("SettingsSearch"));
    auto* shortcuts = dialog->findChild<KeyBindingsPage*>();
    QWidget* themes = dialog->findChild<QWidget*>(QStringLiteral("ThemeSettingsPage"));
    QVERIFY(search && shortcuts && themes);

    // Rows of the shortcut list match like options.
    search->setText(QStringLiteral("zoom in"));
    QVERIFY(visibleSections(dialog).contains(QStringLiteral("Shortcuts")));
    auto* tree = shortcuts->findChild<QTreeWidget*>(QStringLiteral("ShortcutActions"));
    int visibleRows = 0;
    for (QTreeWidgetItemIterator it(tree); *it; ++it)
        visibleRows += (*it)->parent() != nullptr && !(*it)->isHidden() ? 1 : 0;
    QVERIFY(visibleRows >= 1);
    QVERIFY(visibleRows < 5);

    // The page title shows the whole list.
    search->setText(QStringLiteral("shortcuts"));
    QCOMPARE(visibleSections(dialog), QStringList(QStringLiteral("Shortcuts")));
    visibleRows = 0;
    for (QTreeWidgetItemIterator it(tree); *it; ++it)
        visibleRows += (*it)->parent() != nullptr && !(*it)->isHidden() ? 1 : 0;
    QVERIFY(visibleRows > 20);

    // Theme names match too.
    auto* darkList = themes->findChild<QListWidget*>(QStringLiteral("DarkThemeList"));
    QVERIFY(darkList && darkList->count() > 1);
    const QString name = darkList->item(1)->text();
    search->setText(name);
    QVERIFY(visibleSections(dialog).contains(QStringLiteral("Appearance")));
    QVERIFY(!darkList->item(1)->isHidden());
    int hiddenThemes = 0;
    for (int row = 0; row < darkList->count(); ++row)
        hiddenThemes += darkList->item(row)->isHidden() ? 1 : 0;
    QVERIFY(hiddenThemes > 0);
    search->clear();
    for (int row = 0; row < darkList->count(); ++row)
        QVERIFY(!darkList->item(row)->isHidden());

    // So do the parts of the custom keypad editor.
    for (const QString& text : {QStringLiteral("custom keypad"), QStringLiteral("copy preset"),
                                QStringLiteral("keypad columns")}) {
        search->setText(text);
        QVERIFY2(visibleSections(dialog).contains(QStringLiteral("Keypad")), qPrintable(text));
    }
    search->clear();
}

void TestSettingsDialogUi::escape_clears_the_search_before_it_cancels()
{
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    MainWindow window(false);
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    if (!UiTestFixture::activateWindow(dialog))
        return;
    QCheckBox* check = checkBoxWithText(dialog, QStringLiteral("Blinking cursor"));
    const bool blinking = settings->cursorBlinking;
    check->setChecked(!blinking);
    auto* search = dialog->findChild<QLineEdit*>(QStringLiteral("SettingsSearch"));
    search->setFocus();
    search->setText(QStringLiteral("blinking"));
    QTest::keyClick(search, Qt::Key_Escape);
    QVERIFY(search->text().isEmpty());
    QVERIFY(dialog->isVisible());
    QVERIFY(dialog->hasPendingChanges());
    // On an empty search, Escape cancels as in any dialog.
    QTest::keyClick(search, Qt::Key_Escape);
    QVERIFY(!dialog->isVisible());
    QCOMPARE(settings->cursorBlinking, blinking);
}

void TestSettingsDialogUi::closing_with_pending_changes_asks_first()
{
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    MainWindow window(false);
    const bool blinking = settings->cursorBlinking;
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    checkBoxWithText(dialog, QStringLiteral("Blinking cursor"))->setChecked(!blinking);

    // Closing the window asks. Cancel keeps it open with the change.
    QString question;
    answerMessageBox(QMessageBox::Cancel, &question);
    closeLikeTheUser(dialog);
    QCOMPARE(question, QStringLiteral("Apply the changes before closing?"));
    QVERIFY(dialog->isVisible());
    QVERIFY(dialog->hasPendingChanges());

    answerMessageBox(QMessageBox::Apply);
    closeLikeTheUser(dialog);
    QVERIFY(!dialog->isVisible());
    QCOMPARE(settings->cursorBlinking, !blinking);

    // Discard drops the change.
    dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    checkBoxWithText(dialog, QStringLiteral("Blinking cursor"))->setChecked(blinking);
    answerMessageBox(QMessageBox::Discard);
    closeLikeTheUser(dialog);
    QVERIFY(!dialog->isVisible());
    QCOMPARE(settings->cursorBlinking, !blinking);

    // Without changes, and when the application closes it, nothing asks.
    dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    checkBoxWithText(dialog, QStringLiteral("Blinking cursor"))->setChecked(blinking);
    dialog->close();
    QVERIFY(!dialog->isVisible());
    QCOMPARE(settings->cursorBlinking, !blinking);
}

void TestSettingsDialogUi::close_shortcut_closes_only_the_dialog()
{
    MainWindowStateGuard guard;
    MainWindow window(false);
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    // On macOS, the menu bar gives the key to Close Tab unless the dialog
    // takes it first.
    QKeyCombination close = QKeySequence(QKeySequence::Close)[0];
    QKeyEvent override(QEvent::ShortcutOverride, close.key(), close.keyboardModifiers());
    override.ignore();
    QCoreApplication::sendEvent(dialog->findChild<QLineEdit*>(QStringLiteral("SettingsSearch")), &override);
    QVERIFY(override.isAccepted());
    QTest::keyClick(dialog, close.key(), close.keyboardModifiers());
    QVERIFY(!dialog->isVisible());
}

void TestSettingsDialogUi::reset_all_settings_lives_on_the_general_page()
{
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    const bool blinking = settings->cursorBlinking;
    settings->autoAns = !settings->autoAns;
    const bool changedAutoAns = settings->autoAns;
    MainWindow window(false);
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    QPushButton* reset = pushButtonWithText(dialog, QStringLiteral("Reset All Settings..."));
    QVERIFY(reset);
    dialog->showOption(QStringLiteral("settingsResetAll"));
    QCOMPARE(currentSection(dialog), QStringLiteral("General"));
    auto* buttons = dialog->findChild<QDialogButtonBox*>(QStringLiteral("SettingsButtons"));
    QVERIFY(!buttons->buttons().contains(reset));

    // A reset also drops the changes that wait.
    checkBoxWithText(dialog, QStringLiteral("Blinking cursor"))->setChecked(!blinking);
    answerMessageBox(QMessageBox::Yes);
    reset->click();
    QVERIFY(!dialog->hasPendingChanges());
    QCOMPARE(settings->autoAns, !changedAutoAns);
    QCOMPARE(settings->cursorBlinking, blinking);
}

void TestSettingsDialogUi::closing_the_window_hands_the_dialog_over()
{
    MainWindowStateGuard guard;
    MainWindow first(false);
    MainWindow second(false);
    SettingsDialog* dialog = openSettingsDialog(first);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    QCOMPARE(dialog->target(), &first);
    first.close();
#if defined(Q_OS_MACOS)
    QCOMPARE(dialog->parentWidget(), nullptr);
#else
    QCOMPARE(dialog->parentWidget(), &second);
#endif
    QCOMPARE(dialog->target(), &second);
    QVERIFY(dialog->isVisible());
}

void TestSettingsDialogUi::autocomplete_groups_built_in_and_user_names()
{
    MainWindow window(false);
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    dialog->showOption(QStringLiteral("settingsBehaviorAutoCompletionUserUnits"));
    QCoreApplication::processEvents();

    QList<int> tops;
    for (const QString& label : {
             QStringLiteral("Built-in functions"), QStringLiteral("Built-in variables"),
             QStringLiteral("Built-in units"), QStringLiteral("User functions"),
             QStringLiteral("User variables"), QStringLiteral("User units")}) {
        QCheckBox* box = checkBoxWithText(dialog, label);
        QVERIFY2(box, qPrintable(label));
        QVERIFY2(box->isVisible(), qPrintable(label));
        QVERIFY2(box->isChecked(), qPrintable(label));
        tops.append(box->mapTo(dialog, QPoint()).y());
    }
    const int rowStep = tops.at(1) - tops.at(0);
    QVERIFY(rowStep > 0);
    QCOMPARE(tops.at(2) - tops.at(1), rowStep);
    QVERIFY(tops.at(3) - tops.at(2) > rowStep);
    QCOMPARE(tops.at(4) - tops.at(3), rowStep);
    QCOMPARE(tops.at(5) - tops.at(4), rowStep);

    const Settings* settings = Settings::instance();
    checkBoxWithText(dialog, QStringLiteral("User units"))->click();
    dialogButton(dialog, QDialogButtonBox::Apply)->click();
    QVERIFY(settings->autoCompletionBuiltInUnits);
    QVERIFY(!settings->autoCompletionUserUnits);
    checkBoxWithText(dialog, QStringLiteral("User units"))->click();
    checkBoxWithText(dialog, QStringLiteral("Built-in units"))->click();
    dialogButton(dialog, QDialogButtonBox::Apply)->click();
    QVERIFY(!settings->autoCompletionBuiltInUnits);
    QVERIFY(settings->autoCompletionUserUnits);
}

void TestSettingsDialogUi::right_to_left_languages_mirror_the_dialog()
{
    MainWindowStateGuard guard;
    Settings::instance()->language = QStringLiteral("ar");
    MainWindow window(false);
    SettingsDialog* dialog = openSettingsDialog(window);
    QVERIFY(dialog);
    const auto close = qScopeGuard([dialog]() { dialog->reject(); });
    QCOMPARE(dialog->layoutDirection(), Qt::RightToLeft);
    QCoreApplication::processEvents();
    auto* list = dialog->findChild<QListWidget*>(QStringLiteral("SettingsSections"));
    auto* pages = dialog->findChild<QStackedWidget*>(QStringLiteral("SettingsPages"));
    QVERIFY(list && pages);
    // The section list moves to the right of the pages.
    QVERIFY(list->mapTo(dialog, QPoint()).x() > pages->mapTo(dialog, QPoint()).x());
    const QString screenshots = qEnvironmentVariable("SPEEDCRUNCH_TEST_SETTINGS_SCREENSHOTS");
    if (!screenshots.isEmpty())
        QVERIFY(dialog->grab().save(QDir(screenshots).filePath(QStringLiteral("settings-arabic.png"))));
}

void TestSettingsDialogUi::check_box_indicators_draw_where_the_layout_puts_them_data()
{
    QTest::addColumn<Qt::LayoutDirection>("direction");
    QTest::newRow("left-to-right") << Qt::LeftToRight;
    QTest::newRow("right-to-left") << Qt::RightToLeft;
}

void TestSettingsDialogUi::check_box_indicators_draw_where_the_layout_puts_them()
{
    // The macOS style draws native indicators at the origin of the widget,
    // wherever Qt places them, for example on the right of a right-to-left
    // check box.
    QFETCH(Qt::LayoutDirection, direction);
    MainWindowStateGuard guard;
    // The window installs the application style.
    MainWindow window(false);
    QWidget host;
    host.setLayoutDirection(direction);
    auto* layout = new QVBoxLayout(&host);
    auto* box = new QCheckBox(QStringLiteral("Always on top"), &host);
    box->setChecked(true);
    layout->addWidget(box);
    auto* list = new QListWidget(&host);
    for (int row = 0; row < 3; ++row) {
        auto* item = new QListWidgetItem(list);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(row == 1 ? Qt::Unchecked : Qt::Checked);
    }
    layout->addWidget(list);
    host.show();
    QVERIFY(QTest::qWaitForWindowExposed(&host));

    // Whether anything other than the background was drawn in the rectangle.
    const auto drawsIn = [](const QPixmap& pixmap, const QRect& rect, const QColor& background) {
        const QImage image = pixmap.toImage();
        const qreal ratio = pixmap.devicePixelRatio();
        const QRect pixels(QPoint(qRound(rect.left() * ratio), qRound(rect.top() * ratio)),
                           QPoint(qRound((rect.right() + 1) * ratio) - 1,
                                  qRound((rect.bottom() + 1) * ratio) - 1));
        for (int y = pixels.top(); y <= pixels.bottom(); ++y) {
            for (int x = pixels.left(); x <= pixels.right(); ++x) {
                const QColor color = image.pixelColor(x, y);
                if (qAbs(color.red() - background.red()) + qAbs(color.green() - background.green())
                        + qAbs(color.blue() - background.blue()) > 60) {
                    return true;
                }
            }
        }
        return false;
    };

    QStyleOptionButton option;
    option.initFrom(box);
    option.text = box->text();
    option.state |= QStyle::State_On;
    const QRect indicator = box->style()->subElementRect(QStyle::SE_CheckBoxIndicator, &option, box);
    const QPixmap boxImage = box->grab();
    QVERIFY2(drawsIn(boxImage, indicator, box->palette().color(QPalette::Window)),
             qPrintable(QStringLiteral("No indicator in %1,%2 %3x%4 of a %5 wide check box")
                            .arg(indicator.x()).arg(indicator.y())
                            .arg(indicator.width()).arg(indicator.height()).arg(box->width())));

    const QString screenshots = qEnvironmentVariable("SPEEDCRUNCH_TEST_SETTINGS_SCREENSHOTS");
    if (!screenshots.isEmpty() && UiTestFixture::activateWindow(&host)) {
        // Show the focus ring too. macOS shows it on check boxes only with
        // keyboard navigation, so attach one.
        box->setFocus(Qt::TabFocusReason);
        auto* focusFrame = new QFocusFrame(&host);
        focusFrame->setWidget(box);
        focusFrame->show();
        QTest::qWait(200);
        QVERIFY(host.grab().save(QDir(screenshots).filePath(
            QStringLiteral("indicators-%1.png").arg(QTest::currentDataTag()))));
    }

    // Items without text show only their indicator, in their own row.
    const QPixmap listImage = list->viewport()->grab();
    for (int row = 0; row < list->count(); ++row) {
        const QRect rowRect = list->visualItemRect(list->item(row));
        QVERIFY2(drawsIn(listImage, rowRect, list->palette().color(QPalette::Base)),
                 qPrintable(QStringLiteral("No indicator in row %1").arg(row)));
    }
}

int main(int argc, char** argv)
{
    return UiTestFixture::run<TestSettingsDialogUi>(argc, argv);
}

#include "testsettingsdialogui.moc"
