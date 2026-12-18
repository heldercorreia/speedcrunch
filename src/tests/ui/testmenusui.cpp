// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "tests/ui/mainwindowtesthelpers.h"
#include "core/help/manualserver.h"
#include "base/unicodechars.h"
#include "gui/docks/dockliststyle.h"
#include "gui/help/diagnosticsdialog.h"
#include "gui/settings/settingsdialog.h"

#include <QRegularExpression>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextTable>

using namespace MainWindowTestHelpers;

namespace {

ManualWidget* openManual(MainWindow& window)
{
    if (!QMetaObject::invokeMethod(&window, "showManual"))
        return nullptr;
    return window.findChild<ManualWidget*>();
}

bool showWindow(MainWindow& window)
{
    window.resize(900, 600);
    window.show();
    return QTest::qWaitForWindowExposed(&window);
}

struct ManualExampleColors {
    bool foundExample = false;
    bool foundResultColor = false;
};

// Looks for an example box with the given fill, and for result text in it.
ManualExampleColors manualExampleColors(const ManualWidget* manual, const QColor& fill,
                                        const QColor& resultColor)
{
    ManualExampleColors found;
    const QTextDocument* document = manual->browser()->document();
    for (QTextBlock block = document->begin(); block.isValid(); block = block.next()) {
        QTextCursor cursor(block);
        QTextTable* table = cursor.currentTable();
        if (table == nullptr
            || table->cellAt(cursor).format().background().color().name() != fill.name())
            continue;
        found.foundExample = true;
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            if (it.fragment().charFormat().foreground().color().name() == resultColor.name())
                found.foundResultColor = true;
        }
    }
    return found;
}

QAction* manualTestAction(MainWindow& window, const QString& id)
{
    for (QAction* action : window.findChildren<QAction*>()) {
        if (action->property("keyBindingId").toString() == id)
            return action;
    }
    return nullptr;
}

QColor schemeShade(const QString& schemeName, int shade)
{
    const QColor base = ColorScheme::loadByName(schemeName).colorForRole(ColorScheme::Background);
    return generateOklchShades(base, UiConfig::Shade600 + 1, themePolarityForBackground(base))
        .value(shade);
}

bool clickManualLink(QTextBrowser* browser, const QString& label)
{
    QTextCursor link = browser->document()->find(label);
    if (link.isNull())
        return false;
    link.setPosition(link.selectionStart() + 1);
    browser->setTextCursor(link);
    browser->ensureCursorVisible();
    const QPoint position = browser->cursorRect(link).center();
    if (browser->anchorAt(position).isEmpty())
        return false;
    QTest::mouseClick(browser->viewport(), Qt::LeftButton, Qt::NoModifier, position);
    return true;
}

} // namespace

class TestMenusUi : public QObject {
    Q_OBJECT

private:
    Q_INVOKABLE void recordExternalLink(const QUrl& url) { m_externalLink = url; }
    QUrl m_externalLink;

private slots:
    void initTestCase();
    void init() { UiTestFixture::resetSettings(); }
    void diagnostics_identifies_appimage_builds();
    void help_menu_opens_manual_faq();
    void settings_help_opens_settings_section();
    void context_help_opens_functions_and_constants();
    void manual_search_opens_result_and_reports_no_matches();
    void manual_clicks_focus_search_outside_links_data();
    void manual_clicks_focus_search_outside_links();
    void manual_search_field_matches_the_formula_book_data();
    void manual_search_field_matches_the_formula_book();
    void manual_find_wraps_and_reports_no_matches();
    void manual_style_variables_fall_back_to_style_sheet_defaults();
    void manual_style_sheet_gets_every_color_from_the_app();
    void manual_follows_color_scheme_and_dock_style_data();
    void manual_follows_color_scheme_and_dock_style();
    void manual_follows_color_scheme_changes();
    void manual_follows_dock_style_changes();
    void help_menu_shows_manual_or_brings_it_to_front();
    void view_menu_toggles_manual();
    void escape_closes_manual_and_returns_to_editor();
    void manual_copies_its_own_selection();
    void manual_opens_wide_enough_and_keeps_chosen_width();
    void manual_keeps_section_in_place_when_resized();
    void manual_state_survives_relaunch_in_each_window();
    void manual_state_survives_without_a_saved_workspace();
    void menu_title_changes_keep_overflow_receivers_valid();
    void menu_bar_keeps_themed_contrast_with_platform_palette_data();
    void menu_bar_keeps_themed_contrast_with_platform_palette();
    void menu_bar_extension_button_stays_visible_data();
    void menu_bar_extension_button_stays_visible();
    void menu_appearance_defaults_to_theme_and_persists();
    void menu_bar_restores_native_painting_after_theme_switch_data();
    void menu_bar_restores_native_painting_after_theme_switch();
    void system_menus_restore_style_polished_foreground_and_hover_colors_data();
    void system_menus_restore_style_polished_foreground_and_hover_colors();
    void gtk_menus_use_hover_colors_instead_of_the_list_accent_data();
    void gtk_menus_use_hover_colors_instead_of_the_list_accent();
    void dock_dropdowns_follow_menu_appearance_data();
    void dock_dropdowns_follow_menu_appearance();
    void system_dropdowns_use_the_native_popup_selection_palette_data();
    void system_dropdowns_use_the_native_popup_selection_palette();
    void macos_system_menus_use_cocoa_style_and_selection_colors();
    void editor_context_menu_paints_system_background_data();
    void editor_context_menu_paints_system_background();
    void menu_appearance_switches_all_windows_without_changing_other_controls();
    void classic_preset_restores_nested_menu_colors_data();
    void classic_preset_restores_nested_menu_colors();
    void system_menus_preserve_platform_roles_and_follow_palette_changes_data();
    void system_menus_preserve_platform_roles_and_follow_palette_changes();
    void precision_menu_editor_uses_system_colors();
    void dock_context_menus_follow_menu_theme_data();
    void dock_context_menus_follow_menu_theme();
    void precision_menu_editor_uses_themed_colors_data();
    void precision_menu_editor_uses_themed_colors();
    void menu_theme_cache_keeps_bar_and_popup_colors_separate();
    void menu_theme_cache_reloads_named_themes_on_refresh();
    void menu_theme_cache_follows_the_fallback_palette();
    void themed_menu_icons_preserve_shape_and_follow_item_state_data();
    void themed_menu_icons_preserve_shape_and_follow_item_state();
    void context_menu_icons_follow_theme_changes_data();
    void context_menu_icons_follow_theme_changes();
    void disabled_menu_icons_keep_visible_state_data();
    void disabled_menu_icons_keep_visible_state();
    void disabled_context_menu_labels_are_dimmed_data();
    void disabled_context_menu_labels_are_dimmed();
    void themed_menu_labels_leave_room_for_shortcuts();
};

void TestMenusUi::diagnostics_identifies_appimage_builds()
{
    const bool reportsAppImage = appDiagnosticsReport(QString()).contains(
        QStringLiteral("\nDistribution: AppImage\n"));
#ifdef SPEEDCRUNCH_APPIMAGE
    QVERIFY(reportsAppImage);
#else
    QVERIFY(!reportsAppImage);
#endif
}

void TestMenusUi::help_menu_opens_manual_faq()
{
    MainWindow window;
    QVERIFY(showWindow(window));
    Settings::instance()->language = QStringLiteral("de_DE");
    QMenu* help = menuWithTitle(window.menuBar(), MainWindow::tr("&Help"));
    QVERIFY(help);
    QAction* faq = directMenuActionWithText(help, MainWindow::tr("FA&Q"));
    QVERIFY(faq);

    faq->trigger();
    auto* manual = window.findChild<ManualWidget*>();
    QVERIFY(manual);
    QVERIFY(manual->isVisible());
    QCOMPARE(manual->browser()->source().scheme(), QStringLiteral("qrc"));
    QCOMPARE(manual->browser()->source().path(), QStringLiteral("/manual/en_US/faq.html"));
    QCOMPARE(manual->browser()->source().fileName(), QStringLiteral("faq.html"));
    QCOMPARE(manual->browser()->documentTitle(), QStringLiteral("Frequently Asked Questions"));

    manual->browser()->home();
    QCOMPARE(manual->browser()->source().fileName(), QStringLiteral("introduction.html"));
    faq->trigger();
    QVERIFY(manual);
    QCOMPARE(manual->browser()->source().fileName(), QStringLiteral("faq.html"));

    auto* browser = manual->browser();
    browser->home();
    QVERIFY(clickManualLink(browser, QStringLiteral("Frequently Asked Questions (FAQ)")));
    QCOMPARE(browser->source().fileName(), QStringLiteral("faq.html"));
    QVERIFY(QDir(Settings::getCachePath() + QStringLiteral("/manual")).entryList(QDir::Files).isEmpty());

    QDesktopServices::setUrlHandler(QStringLiteral("https"), this, "recordExternalLink");
    const auto removeUrlHandler = qScopeGuard([]() {
        QDesktopServices::unsetUrlHandler(QStringLiteral("https"));
    });
    QVERIFY(clickManualLink(browser, QStringLiteral("speedcrunch.org")));
    QCOMPARE(m_externalLink, QUrl(QStringLiteral("https://speedcrunch.org")));
    QCOMPARE(browser->source().fileName(), QStringLiteral("faq.html"));

    browser->home();
    const QUrl image(QStringLiteral("_static/file.png"));
    const QVariant asset = browser->document()->resource(QTextDocument::ImageResource, image);
    QVERIFY(!QImage::fromData(asset.toByteArray()).isNull() || !asset.value<QImage>().isNull());
}

void TestMenusUi::settings_help_opens_settings_section()
{
    MainWindow window;
    QAction* settingsAction = window.findChild<QAction*>(QStringLiteral("SettingsDialogAction"));
    QVERIFY(settingsAction);
    settingsAction->trigger();
    auto* dialog = qobject_cast<SettingsDialog*>(QApplication::activeModalWidget());
    if (!dialog) {
        for (QWidget* widget : QApplication::topLevelWidgets()) {
            dialog = qobject_cast<SettingsDialog*>(widget);
            if (dialog && dialog->isVisible())
                break;
        }
    }
    QVERIFY(dialog);
    const auto closeDialog = qScopeGuard([dialog]() { dialog->close(); });
    auto* buttons = dialog->findChild<QDialogButtonBox*>();
    QVERIFY(buttons);
    auto* help = buttons->button(QDialogButtonBox::Help);
    QVERIFY(help && help->isVisible());
    help->click();

    auto* manual = window.findChild<ManualWidget*>();
    QVERIFY(manual);
    QVERIFY(!window.findChild<QDockWidget*>(QStringLiteral("ManualDock"))->isHidden());
    QCOMPARE(manual->browser()->source().fileName(), QStringLiteral("interface.html"));
    QCOMPARE(manual->browser()->source().fragment(), QStringLiteral("settings"));
}

void TestMenusUi::context_help_opens_functions_and_constants()
{
    MainWindow window;
    window.show();
    QAction* contextHelp = manualTestAction(window, QStringLiteral("contextHelp"));
    QVERIFY(contextHelp);
    auto* editor = window.findChild<Editor*>();
    QVERIFY(editor);
    ManualWidget* manual = nullptr;

    if (!UiTestFixture::activateWindow(&window))
        return;
    editor->setText(QStringLiteral("lim(x; 0)"));
    editor->setFocus();
    QTRY_VERIFY(editor->hasFocus());
    contextHelp->trigger();
    manual = window.findChild<ManualWidget*>();
    QVERIFY(manual);
    QVERIFY(manual->isVisible());
    QCOMPARE(manual->browser()->source().fileName(), QStringLiteral("calculus.html"));
    QCOMPARE(manual->browser()->source().fragment(), QStringLiteral("sc.lim"));
    QVERIFY(manual->browser()->verticalScrollBar()->value() > 0);

    if (!UiTestFixture::activateWindow(&window))
        return;
    QTRY_VERIFY(manual->browser()->hasFocus());
    editor->setText(QString(UnicodeChars::Pi));
    // The dock keeps its new focus for a moment.
    QVERIFY(QTest::qWaitFor([editor]() {
        editor->setFocus();
        return editor->hasFocus();
    }));
    contextHelp->trigger();
    QCOMPARE(manual->browser()->source().fileName(), QStringLiteral("constants.html"));
    QCOMPARE(manual->browser()->source().fragment(), QString(QStringLiteral("sc.") + UnicodeChars::Pi));
}

void TestMenusUi::manual_clicks_focus_search_outside_links_data()
{
    QTest::addColumn<bool>("floating");
    QTest::newRow("docked") << false;
    QTest::newRow("floating") << true;
}

void TestMenusUi::manual_clicks_focus_search_outside_links()
{
    QFETCH(bool, floating);

    MainWindow window(false, MainWindow::WindowLayout::Minimal);
    QVERIFY(showWindow(window));
    auto* manual = openManual(window);
    auto* dock = window.findChild<QDockWidget*>(QStringLiteral("ManualDock"));
    QVERIFY(dock && manual);
    dock->setFloating(floating);
    if (floating)
        dock->resize(450, 480);

    QWidget* host = dock->window();
    QVERIFY(QTest::qWaitForWindowExposed(host));
    if (!UiTestFixture::activateWindow(host))
        return;
    QVERIFY(QTest::qWaitForWindowActive(host));

    auto* page = manual->browser();
    auto* search = manual->searchField();
    auto* results = manual->findChild<QTextBrowser*>(QStringLiteral("manualSearchResults"));
    QVERIFY(results);
    const auto click = [host](QWidget* widget, const QPoint& pos) {
        QTest::mouseClick(host->windowHandle(), Qt::LeftButton, Qt::NoModifier, widget->mapTo(host, pos));
        // Let the main window replay the click's focus target.
        QTest::qWait(80);
    };
    const auto textPoint = [](QTextBrowser* browser, const QString& text) {
        QTextCursor cursor = browser->document()->find(text);
        if (cursor.isNull())
            return QPoint(-1, -1);
        cursor.setPosition(cursor.selectionStart() + 1);
        browser->setTextCursor(cursor);
        browser->ensureCursorVisible();
        return browser->cursorRect(cursor).center();
    };

    const QPoint heading = textPoint(page, QStringLiteral("Introduction"));
    QVERIFY(page->viewport()->rect().contains(heading));
    QVERIFY(page->anchorAt(heading).isEmpty());
    click(page->viewport(), heading);
    QCOMPARE(QApplication::focusWidget(), search);

    const QPoint faq = textPoint(page, QStringLiteral("Frequently Asked Questions (FAQ)"));
    QVERIFY(page->viewport()->rect().contains(faq));
    QVERIFY(!page->anchorAt(faq).isEmpty());
    click(page->viewport(), faq);
    QCOMPARE(page->source().fileName(), QStringLiteral("faq.html"));
    QVERIFY(!search->hasFocus());

    search->setText(QStringLiteral("lim()"));
    QVERIFY(results->isVisible());
    results->setFocus();
    const QPoint margin(2, 2);
    QVERIFY(results->anchorAt(margin).isEmpty());
    click(results->viewport(), margin);
    QCOMPARE(QApplication::focusWidget(), search);
    QTest::keyClick(host->windowHandle(), Qt::Key_Backspace);
    QCOMPARE(search->text(), QStringLiteral("lim("));

    search->setText(QStringLiteral("lim()"));
    const QPoint result = textPoint(results, QStringLiteral("lim(expression; point)"));
    QVERIFY(results->viewport()->rect().contains(result));
    QVERIFY(!results->anchorAt(result).isEmpty());
    click(results->viewport(), result);
    QCOMPARE(page->source().fragment(), QStringLiteral("sc.lim"));
    QVERIFY(!search->hasFocus());
}

void TestMenusUi::manual_search_opens_result_and_reports_no_matches()
{
    MainWindow window;
    QVERIFY(showWindow(window));
    ManualWidget* manual = openManual(window);
    QVERIFY(manual);
    auto* query = manual->findChild<QLineEdit*>(QStringLiteral("manualSearchField"));
    auto* results = manual->findChild<QTextBrowser*>(QStringLiteral("manualSearchResults"));
    QVERIFY(query && results);
    // Results appear while typing and replace the page.
    QTest::keyClicks(query, QStringLiteral("LIM()"));
    QVERIFY(results->isVisible());
    QVERIFY(!manual->browser()->isVisible());
    QVERIFY(results->toPlainText().contains(QStringLiteral("Computes the limit")));
    // Opening a result clears the search.
    QVERIFY(clickManualLink(results, QStringLiteral("lim(expression; point)")));
    QVERIFY(query->text().isEmpty());
    QVERIFY(manual->browser()->isVisible());
    QCOMPARE(manual->browser()->source().fragment(), QStringLiteral("sc.lim"));

    query->setText(QStringLiteral("white dwarf retirement plan"));
    QCOMPARE(results->toPlainText().trimmed(), ManualWidget::tr("No results found."));
    query->clear();
    QCOMPARE(manual->browser()->source().fragment(), QStringLiteral("sc.lim"));
    QVERIFY(manual->browser()->isVisible());

    query->setText(QStringLiteral("  "));
    QVERIFY(manual->browser()->isVisible());
    query->setText(QStringLiteral("limit"));
    QVERIFY(results->isVisible());
    QTest::keyClick(query, Qt::Key_Escape);
    QVERIFY(query->text().isEmpty());
    QVERIFY(manual->browser()->isVisible());
}

void TestMenusUi::manual_search_field_matches_the_formula_book_data()
{
    QTest::addColumn<int>("dockAppearance");
    QTest::newRow("system") << int(Settings::DockAppearanceSystem);
    QTest::newRow("theme") << int(Settings::DockAppearanceSpeedCrunch);
}

void TestMenusUi::manual_search_field_matches_the_formula_book()
{
    QFETCH(int, dockAppearance);
    Settings::instance()->dockAppearance = static_cast<Settings::DockAppearance>(dockAppearance);
    MainWindow window;
    QVERIFY(showWindow(window));
    struct Field {
        QRect geometry;
        QString hint;
        bool hasClearButton = false;
        QImage image;
        QImage imageWithText;
    };
    // Show each dock at the same size, and keep the focus out of the field.
    const auto fieldIn = [](QDockWidget* dock) {
        auto* edit = dock->findChild<QLineEdit*>();
        edit->clearFocus();
        Field field;
        field.geometry = QRect(edit->mapTo(dock->widget(), QPoint()), edit->size());
        field.hint = edit->placeholderText();
        field.hasClearButton = edit->isClearButtonEnabled();
        field.image = edit->grab().toImage();
        edit->setText(QStringLiteral("area"));
        // The clear button fades in.
        QTest::qWait(400);
        field.imageWithText = edit->grab().toImage();
        edit->clear();
        return field;
    };
    QVERIFY(QMetaObject::invokeMethod(&window, "setFormulaBookDockVisible", Q_ARG(bool, true),
                                      Q_ARG(bool, false)));
    auto* bookDock = window.findChild<QDockWidget*>(QStringLiteral("BookDock"));
    QVERIFY(bookDock);
    QVERIFY(openManual(window));
    auto* manualDock = window.findChild<QDockWidget*>(QStringLiteral("ManualDock"));
    QVERIFY(manualDock);
    QVERIFY(window.tabifiedDockWidgets(bookDock).contains(manualDock));
    QTest::qWait(150);
    const Field manual = fieldIn(manualDock);
    // Only the find bar has buttons, and it is hidden.
    for (const QPushButton* button : manualDock->findChildren<QPushButton*>())
        QVERIFY(!button->isVisible());
    bookDock->raise();
    QTRY_VERIFY(!DockListStyle::dockIsOffScreen(&window, bookDock));
    QTest::qWait(150);
    const Field book = fieldIn(bookDock);
    QCOMPARE(manual.hint, book.hint);
    QCOMPARE(manual.hint, QStringLiteral("Search"));
    QVERIFY(manual.hasClearButton && book.hasClearButton);
    QCOMPARE(manual.geometry, book.geometry);
    QCOMPARE(manual.image, book.image);
    QCOMPARE(manual.imageWithText, book.imageWithText);
}

void TestMenusUi::manual_find_wraps_and_reports_no_matches()
{
    MainWindow window;
    QVERIFY(showWindow(window));
    ManualWidget* manual = openManual(window);
    QVERIFY(manual);
    if (!UiTestFixture::activateWindow(&window))
        return;
    const char resultFormat = Settings::instance()->resultFormat;
    auto* page = manual->browser();
    auto* find = manual->findChild<QLineEdit*>(QStringLiteral("manualFindField"));
    auto* status = manual->findChild<QLabel*>(QStringLiteral("manualFindStatus"));
    QVERIFY(find && status);
    page->setFocus();
    QTRY_VERIFY(page->hasFocus());
    QTest::keySequence(page, QKeySequence::Find);
    QVERIFY(find->isVisible());
    QVERIFY(find->hasFocus());
    find->setText(QStringLiteral("SpeedCrunch"));
    QCOMPARE(page->extraSelections().size(), 1);
    const int first = page->extraSelections().first().cursor.selectionStart();
    QTest::keySequence(find, QKeySequence::FindNext);
    QCOMPARE(page->extraSelections().size(), 1);
    QVERIFY(page->extraSelections().first().cursor.selectionStart() != first);
    QTest::keySequence(find, QKeySequence::FindPrevious);
    QCOMPARE(page->extraSelections().first().cursor.selectionStart(), first);
    // F3 also sets the fixed decimal notation outside the manual.
    QCOMPARE(Settings::instance()->resultFormat, resultFormat);

    find->setText(QStringLiteral("syntax-highlighted scrollable display"));
    QCOMPARE(page->extraSelections().size(), 1);
    const int onlyMatch = page->extraSelections().first().cursor.selectionStart();
    QTest::keySequence(find, QKeySequence::FindNext);
    QCOMPARE(page->extraSelections().first().cursor.selectionStart(), onlyMatch);
    find->setText(QStringLiteral("white dwarf retirement plan"));
    QVERIFY(page->extraSelections().isEmpty());
    QCOMPARE(status->text(), ManualWidget::tr("No matches"));
    QTest::keyClick(find, Qt::Key_Escape);
    QVERIFY(!find->isVisible());
    QVERIFY(manual->isVisible());
}

void TestMenusUi::manual_style_variables_fall_back_to_style_sheet_defaults()
{
    const QString styleSheet = QStringLiteral(
        ":root {\n"
        "    --text: #111111;\n"
        "    --link: #0000ff;\n"
        "}\n"
        "body { color: var(--text); }\n"
        "a { color: var( --link ); }\n"
        "p { color: var(--missing); }\n");
    const QString resolved = ManualWidget::resolveStyleVariables(
        styleSheet, {{QStringLiteral("link"), QStringLiteral("#ff0000")}});
    QVERIFY(!resolved.contains(QStringLiteral(":root")));
    QVERIFY(!resolved.contains(QStringLiteral("var(")));
    QVERIFY(resolved.contains(QStringLiteral("body { color: #111111; }")));
    QVERIFY(resolved.contains(QStringLiteral("a { color: #ff0000; }")));
    QVERIFY(resolved.contains(QStringLiteral("p { color: ; }")));
}

void TestMenusUi::manual_style_sheet_gets_every_color_from_the_app()
{
    ManualServer* server = ManualServer::instance();
    const QUrl home = server->homePage();
    QVERIFY(home.isValid());
    const QString styleSheet =
        QString::fromUtf8(server->fileData(home.resolved(QUrl(QStringLiteral("_static/manual.css")))));
    QVERIFY(styleSheet.contains(QStringLiteral("var(--page-bg)")));

    ManualWidget::ThemeColors colors;
    colors.background = QColor(QStringLiteral("#20242b"));
    colors.foreground = QColor(QStringLiteral("#e6e6e6"));
    colors.link = QColor(QStringLiteral("#61afef"));
    colors.exampleBackground = QColor(QStringLiteral("#282c34"));
    colors.exampleForeground = QColor(QStringLiteral("#abb2bf"));
    const QHash<QString, QString> variables = ManualWidget::styleVariables(colors, QApplication::font());
    // Skip the comment at the top, which mentions var(--name).
    const QString rules = styleSheet.mid(styleSheet.indexOf(QStringLiteral("*/")));
    static const QRegularExpression reference(QStringLiteral(R"(var\(--([a-z0-9-]+)\))"));
    QStringList names;
    for (auto it = reference.globalMatch(rules); it.hasNext();)
        names.append(it.next().captured(1));
    QVERIFY(names.contains(QStringLiteral("sc-result")));
    for (const QString& name : names)
        QVERIFY2(!variables.value(name).isEmpty(), qPrintable(name));
}

void TestMenusUi::manual_follows_color_scheme_and_dock_style_data()
{
    QTest::addColumn<QString>("schemeName");
    QTest::addColumn<int>("dockAppearance");
    QTest::newRow("One Dark, SpeedCrunch Theme")
        << QStringLiteral("One Dark") << int(Settings::DockAppearanceSpeedCrunch);
    QTest::newRow("Solarized Light, SpeedCrunch Theme")
        << QStringLiteral("Solarized Light") << int(Settings::DockAppearanceSpeedCrunch);
    QTest::newRow("One Dark, System")
        << QStringLiteral("One Dark") << int(Settings::DockAppearanceSystem);
}

void TestMenusUi::manual_follows_color_scheme_and_dock_style()
{
    QFETCH(QString, schemeName);
    QFETCH(int, dockAppearance);
    Settings* settings = Settings::instance();
    settings->colorScheme = schemeName;
    settings->dockAppearance = static_cast<Settings::DockAppearance>(dockAppearance);
    const bool systemDocks = settings->dockAppearance == Settings::DockAppearanceSystem;

    MainWindow window;
    QVERIFY(showWindow(window));
    ManualWidget* manual = openManual(window);
    QVERIFY(manual);

    const QColor pageFill = systemDocks
        ? MenuStyle::systemPalette(manual).color(QPalette::Base)
        : schemeShade(schemeName, UiConfig::DockBackgroundShade);
    QCOMPARE(manual->browser()->palette().color(QPalette::Base).name(), pageFill.name());
    QCOMPARE(manual->themeColors().background.name(), pageFill.name());
    const QString scrollBarStyle = manual->browser()->verticalScrollBar()->styleSheet();
    if (systemDocks)
        QVERIFY(scrollBarStyle.isEmpty());
    else
        QVERIFY(scrollBarStyle.contains(pageFill.name()));

    // Examples look like the result display with every dock style.
    manual->openPage(manual->browser()->source().resolved(QUrl(QStringLiteral("userguide/first_steps.html"))));
    QCOMPARE(manual->browser()->source().fileName(), QStringLiteral("first_steps.html"));
    const QColor exampleFill = schemeShade(schemeName, UiConfig::ResultDisplayShade);
    const QColor resultColor = ColorScheme::loadByName(schemeName).colorForRole(ColorScheme::Result);
    const ManualExampleColors examples = manualExampleColors(manual, exampleFill, resultColor);
    QVERIFY(examples.foundExample);
    QVERIFY(examples.foundResultColor);
}

void TestMenusUi::manual_follows_color_scheme_changes()
{
    Settings* settings = Settings::instance();
    settings->colorScheme = QStringLiteral("One Dark");
    settings->dockAppearance = Settings::DockAppearanceSpeedCrunch;

    MainWindow window;
    QVERIFY(showWindow(window));
    ManualWidget* manual = openManual(window);
    QVERIFY(manual);
    manual->openPage(manual->browser()->source().resolved(QUrl(QStringLiteral("userguide/first_steps.html"))));
    QVERIFY(manualExampleColors(manual, schemeShade(QStringLiteral("One Dark"), UiConfig::ResultDisplayShade),
                                QColor(QStringLiteral("#98c379"))).foundExample);

    const QString lightScheme = QStringLiteral("Solarized Light");
    settings->colorScheme = lightScheme;
    window.colorSchemeChanged();
    QCOMPARE(manual->browser()->palette().color(QPalette::Base).name(),
             schemeShade(lightScheme, UiConfig::DockBackgroundShade).name());
    // The page loads its style sheet again with the new colors.
    QCOMPARE(manual->browser()->source().fileName(), QStringLiteral("first_steps.html"));
    const ManualExampleColors examples = manualExampleColors(
        manual, schemeShade(lightScheme, UiConfig::ResultDisplayShade),
        ColorScheme::loadByName(lightScheme).colorForRole(ColorScheme::Result));
    QVERIFY(examples.foundExample);
    QVERIFY(examples.foundResultColor);
}

void TestMenusUi::manual_follows_dock_style_changes()
{
    const QString schemeName = QStringLiteral("One Dark");
    Settings* settings = Settings::instance();
    settings->colorScheme = schemeName;
    MainWindow window;
    QVERIFY(showWindow(window));
    ManualWidget* manual = openManual(window);
    QVERIFY(manual);
    QTextBrowser* page = manual->browser();
    auto* search = manual->findChild<QLineEdit*>(QStringLiteral("manualSearchField"));
    auto* button = manual->findChild<QPushButton*>(); // In the find bar.
    QVERIFY(search && button);
    const QColor themedPage = schemeShade(schemeName, UiConfig::DockBackgroundShade);
    const auto trigger = [&window](const char* id) {
        QAction* action = manualTestAction(window, QString::fromLatin1(id));
        if (action == nullptr)
            qFatal("Missing action %s", id);
        action->trigger();
    };
    const auto verifyStyle = [&](bool themed) {
        const QColor expected = themed
            ? themedPage : MenuStyle::systemPalette(page).color(QPalette::Base);
        QCOMPARE(page->palette().color(QPalette::Base).name(), expected.name());
        QCOMPARE(manual->themeColors().background.name(), expected.name());
        QCOMPARE(page->verticalScrollBar()->styleSheet().isEmpty(), !themed);
        QCOMPARE(search->styleSheet().isEmpty(), !themed);
        QCOMPARE(button->styleSheet().isEmpty(), !themed);
    };
    verifyStyle(true);
    trigger("settingsAppearancePresetClassic");
    verifyStyle(false);
    // Hybrid themes only the docks.
    trigger("settingsAppearancePresetHybrid");
    verifyStyle(true);
    trigger("settingsDockAppearanceSystem");
    verifyStyle(false);
    trigger("settingsDockAppearanceSpeedCrunch");
    verifyStyle(true);
}

void TestMenusUi::help_menu_shows_manual_or_brings_it_to_front()
{
    MainWindow window;
    QVERIFY(showWindow(window));
    QMenu* help = menuWithTitle(window.menuBar(), MainWindow::tr("&Help"));
    QMenu* view = menuWithTitle(window.menuBar(), MainWindow::tr("&View"));
    QVERIFY(help && view);
    QAction* open = directMenuActionWithText(help, MainWindow::tr("User &Manual"));
    QAction* toggle = directMenuActionWithText(view, MainWindow::tr("User &Manual"));
    QVERIFY(open && toggle);
    QVERIFY(!open->isCheckable());
    QVERIFY(toggle->isCheckable());
    QVERIFY(!toggle->isChecked());
    QVERIFY(!window.findChild<QDockWidget*>(QStringLiteral("ManualDock")));

    open->trigger();
    auto* dock = window.findChild<QDockWidget*>(QStringLiteral("ManualDock"));
    QVERIFY(dock);
    QVERIFY(dock->isVisible());
    QCOMPARE(dock->windowTitle(), QStringLiteral("User Manual"));
    QVERIFY(toggle->isChecked());

    // Put another dock in front of it.
    QVERIFY(QMetaObject::invokeMethod(&window, "setFormulaBookDockVisible", Q_ARG(bool, true),
                                      Q_ARG(bool, false)));
    auto* book = window.findChild<QDockWidget*>(QStringLiteral("BookDock"));
    QVERIFY(book);
    QVERIFY(window.tabifiedDockWidgets(book).contains(dock));
    QTRY_VERIFY(DockListStyle::dockIsOffScreen(&window, dock));
    auto* page = window.findChild<ManualWidget*>()->browser();
    page->setSource(ManualServer::instance()->faqPage());
    open->trigger();
    QTRY_VERIFY(!DockListStyle::dockIsOffScreen(&window, dock));
    QVERIFY(DockListStyle::dockIsOffScreen(&window, book));
    // It keeps the page that was open.
    QCOMPARE(page->source().fileName(), QStringLiteral("faq.html"));
    QVERIFY(toggle->isChecked());

    // The entry never hides the manual.
    open->trigger();
    QVERIFY(!dock->isHidden());
    QVERIFY(!DockListStyle::dockIsOffScreen(&window, dock));

    dock->close();
    QVERIFY(dock->isHidden());
    QVERIFY(!toggle->isChecked());
    open->trigger();
    QTRY_VERIFY(!DockListStyle::dockIsOffScreen(&window, dock));
    QVERIFY(toggle->isChecked());

    dock->setFloating(true);
    open->trigger();
    QVERIFY(dock->isFloating());
    QVERIFY(dock->isVisible());
    QCOMPARE(window.findChildren<ManualWidget*>().size(), 1);
}

void TestMenusUi::view_menu_toggles_manual()
{
    MainWindow window;
    QVERIFY(showWindow(window));
    QMenu* view = menuWithTitle(window.menuBar(), MainWindow::tr("&View"));
    QVERIFY(view);
    QAction* toggle = directMenuActionWithText(view, MainWindow::tr("User &Manual"));
    QVERIFY(toggle);
    toggle->trigger();
    auto* dock = window.findChild<QDockWidget*>(QStringLiteral("ManualDock"));
    QVERIFY(dock);
    QVERIFY(dock->isVisible());
    QVERIFY(toggle->isChecked());
    toggle->trigger();
    QVERIFY(dock->isHidden());
    QVERIFY(!toggle->isChecked());
    toggle->trigger();
    QVERIFY(dock->isVisible());
    QVERIFY(toggle->isChecked());
}

void TestMenusUi::escape_closes_manual_and_returns_to_editor()
{
    MainWindow window;
    QVERIFY(showWindow(window));
    auto* editor = window.findChild<Editor*>();
    QAction* contextHelp = manualTestAction(window, QStringLiteral("contextHelp"));
    QVERIFY(editor && contextHelp);
    if (!UiTestFixture::activateWindow(&window))
        return;
    editor->setText(QStringLiteral("cos(2)"));
    editor->setFocus();
    QTRY_VERIFY(editor->hasFocus());
    for (const bool floating : {false, true}) {
        contextHelp->trigger();
        auto* manual = window.findChild<ManualWidget*>();
        auto* dock = window.findChild<QDockWidget*>(QStringLiteral("ManualDock"));
        QVERIFY(manual && dock);
        if (floating) {
            dock->setFloating(true);
            if (!UiTestFixture::activateWindow(dock))
                return;
            manual->setFocus();
        }
        QTRY_VERIFY(manual->browser()->hasFocus());
        QCOMPARE(manual->browser()->source().fragment(), QStringLiteral("sc.cos"));

        // The first Escape leaves the search results.
        manual->searchManual(QStringLiteral("limit"));
        QTest::keyClick(manual->findChild<QTextBrowser*>(QStringLiteral("manualSearchResults")), Qt::Key_Escape);
        QVERIFY(manual->browser()->isVisible());
        QVERIFY(!dock->isHidden());
        QTest::keyClick(manual->browser(), Qt::Key_Escape);
        QVERIFY(dock->isHidden());
        QTRY_VERIFY(editor->hasFocus());
        QCOMPARE(editor->text(), QStringLiteral("cos(2)"));
    }
}

void TestMenusUi::manual_copies_its_own_selection()
{
    MainWindow window;
    QVERIFY(showWindow(window));
    // A selected result enables the copy command of the main window.
    auto* editor = window.findChild<Editor*>();
    auto* results = window.findChild<ResultDisplay*>();
    QVERIFY(editor && results);
    editor->setText(QStringLiteral("6*7"));
    QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression", Qt::DirectConnection));
    results->selectAll();
    QVERIFY(results->textCursor().hasSelection());
    ManualWidget* manual = openManual(window);
    QVERIFY(manual);
    if (!UiTestFixture::activateWindow(&window))
        return;
    QTextBrowser* page = manual->browser();
    page->setFocus();
    QTRY_VERIFY(page->hasFocus());
    QVERIFY(manualTestAction(window, QStringLiteral("editCopy"))->isEnabled());
    const QTextCursor selection = page->document()->find(QStringLiteral("SpeedCrunch"));
    QVERIFY(!selection.isNull());
    page->setTextCursor(selection);
    QApplication::clipboard()->clear();
    QTest::keySequence(page, QKeySequence::Copy);
    QTRY_COMPARE(QApplication::clipboard()->text(), QStringLiteral("SpeedCrunch"));
    QTest::keySequence(page, QKeySequence::SelectAll);
    QVERIFY(page->textCursor().selectedText().size() > 100);
}

void TestMenusUi::manual_opens_wide_enough_and_keeps_chosen_width()
{
    Settings::instance()->keypadMode = Settings::KeypadModeDisabled;
    MainWindow window;
    window.resize(500, 450);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    // Small screens can leave less room.
    const bool roomy = window.screen()->availableGeometry().width() >= 1200;
    const auto isReadable = [&window, roomy]() {
        auto* manual = window.findChild<ManualWidget*>();
        return roomy ? manual->missingContentWidth() == 0 : manual->width() > 300;
    };
    QVERIFY(openManual(window));
    auto* dock = window.findChild<QDockWidget*>(QStringLiteral("ManualDock"));
    QVERIFY(dock);
    QTRY_VERIFY(isReadable());
    // The dock and the window grow in several steps.
    QTest::qWait(100);

    const int narrow = 260;
    window.resizeDocks({dock}, {narrow}, Qt::Horizontal);
    QTRY_COMPARE(dock->width(), narrow);
    dock->close();
    QVERIFY(dock->isHidden());
    QVERIFY(openManual(window));
    QTest::qWait(50);
    QCOMPARE(dock->width(), narrow);

    // Reset All Settings also forgets the width and the open page.
    auto* page = window.findChild<ManualWidget*>()->browser();
    page->setSource(ManualServer::instance()->faqPage());
    auto* reset = window.findChild<QAction*>(QStringLiteral("ResetAllSettingsAction"));
    QVERIFY(reset);
    QTimer::singleShot(0, &window, []() {
        auto* dialog = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(dialog);
        dialog->button(QMessageBox::Yes)->click();
    });
    reset->trigger();
    QVERIFY(dock->isHidden());
    QCOMPARE(page->source().fileName(), QStringLiteral("introduction.html"));
    // The default keypad leaves no room for the dock on a small screen.
    QVERIFY(QMetaObject::invokeMethod(&window, "restoreWindowKeypadLayout", Qt::DirectConnection,
        Q_ARG(bool, false), Q_ARG(int, int(Settings::KeypadModeDisabled))));
    QVERIFY(openManual(window));
    QTRY_VERIFY(isReadable());
}

void TestMenusUi::manual_keeps_section_in_place_when_resized()
{
    MainWindow window;
    QVERIFY(showWindow(window));
    ManualWidget* manual = openManual(window);
    QVERIFY(manual);
    auto* dock = window.findChild<QDockWidget*>(QStringLiteral("ManualDock"));
    QVERIFY(dock);
    dock->setFloating(true);
    dock->resize(620, 480);
    QTextBrowser* page = manual->browser();
    QTRY_COMPARE(dock->width(), 620);
    const QUrl url = ManualServer::instance()->urlForKeyword(QStringLiteral("lim"));
    QVERIFY(url.isValid());
    manual->openPage(url);
    const auto headingTop = [page]() {
        return page->cursorRect(page->document()->find(QStringLiteral("lim(expression; point)"))).top();
    };
    const int top = headingTop();
    QVERIFY2(top >= 0 && top < 60, qPrintable(QString::number(top)));
    for (const int width : {300, 260, 420, 620}) {
        dock->resize(width, 480);
        QTRY_COMPARE(dock->width(), width);
        QVERIFY2(qAbs(headingTop() - top) <= 2,
                 qPrintable(QStringLiteral("%1: %2 != %3").arg(width).arg(headingTop()).arg(top)));
    }

    // A short page at its start stays at its start.
    manual->openPage(ManualServer::instance()->homePage());
    page->verticalScrollBar()->setValue(0);
    dock->resize(300, 480);
    QTRY_COMPARE(dock->width(), 300);
    QCOMPARE(page->verticalScrollBar()->value(), 0);
}

void TestMenusUi::manual_state_survives_relaunch_in_each_window()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    Settings* settings = guard.settings;
    settings->keypadMode = Settings::KeypadModeDisabled;
    settings->windowPositionSave = true;
    const auto lineTop = [](QTextBrowser* browser, const QString& text) {
        const QTextCursor line = browser->document()->find(text);
        return line.isNull() ? -10000 : browser->cursorRect(line).top();
    };
    const auto resultsOf = [](ManualWidget* manual) {
        return manual->findChild<QTextBrowser*>(QStringLiteral("manualSearchResults"));
    };
    const auto searchOf = [](ManualWidget* manual) {
        return manual->findChild<QLineEdit*>(QStringLiteral("manualSearchField"));
    };
    const QString deepLine = QStringLiteral("Restore All Defaults");
    const QString resultLine = QStringLiteral("cos(x)");
    int deepLineTop = 0;
    int resultLineTop = 0;
    int firstWidth = 0;
    {
        MainWindow first(false);
        MainWindow second(false);
        MainWindow third(false);
        for (MainWindow* window : {&first, &second, &third})
            QVERIFY(showWindow(*window));
        // Deep in the longest page.
        ManualWidget* manual = openManual(first);
        QVERIFY(manual);
        QTest::qWait(150);
        const QUrl home = ManualServer::instance()->homePage();
        manual->openPage(home.resolved(QUrl(QStringLiteral("userguide/interface.html"))));
        QTextBrowser* page = manual->browser();
        page->document()->size();
        page->verticalScrollBar()->setValue(page->verticalScrollBar()->value() + lineTop(page, deepLine) - 40);
        deepLineTop = lineTop(page, deepLine);
        QCOMPARE(deepLineTop, 40);
        firstWidth = page->width();

        // Another page, with search results in front of it.
        manual = openManual(second);
        QVERIFY(manual);
        QTest::qWait(150);
        manual->openPage(ManualServer::instance()->urlForKeyword(QStringLiteral("lim")));
        searchOf(manual)->setText(QStringLiteral("limit"));
        QTextBrowser* results = resultsOf(manual);
        QCOMPARE(results->verticalScrollBar()->value(), 0);
        results->verticalScrollBar()->setValue(lineTop(results, resultLine) - 10);
        // Another search starts at its first result.
        searchOf(manual)->setText(QStringLiteral("unit"));
        QCOMPARE(results->verticalScrollBar()->value(), 0);
        searchOf(manual)->setText(QStringLiteral("limit"));
        results->verticalScrollBar()->setValue(lineTop(results, resultLine) - 10);
        resultLineTop = lineTop(results, resultLine);
        QCOMPARE(resultLineTop, 10);
        // The third window never opens the manual.
        first.persistSessionAndSettingsForShutdown();
    }

    for (int launch = 0; launch < 3; ++launch) {
        settings->sessionLayoutJson.clear();
        settings->load();
        QJsonObject layout = QJsonDocument::fromJson(settings->sessionLayoutJson.toUtf8()).object();
        const QJsonArray windows = layout.value(QStringLiteral("windows")).toArray();
        QCOMPARE(windows.size(), 3);
        const auto restoreWindow = [&](int index) {
            const QJsonObject record = windows.at(index).toObject();
            layout.insert(QStringLiteral("windows"), QJsonArray{record});
            layout.insert(QStringLiteral("activeWindow"), record.value(QStringLiteral("id")));
            settings->sessionLayoutJson = QString::fromUtf8(QJsonDocument(layout).toJson(QJsonDocument::Compact));
            return std::make_unique<MainWindow>();
        };
        const auto first = restoreWindow(0);
        const auto second = restoreWindow(1);
        const auto third = restoreWindow(2);
        for (MainWindow* window : {first.get(), second.get(), third.get()}) {
            window->show();
            QVERIFY(QTest::qWaitForWindowExposed(window));
        }
        auto* firstManual = first->findChild<ManualWidget*>();
        auto* secondManual = second->findChild<ManualWidget*>();
        QVERIFY(firstManual && secondManual);
        QVERIFY(!third->findChild<ManualWidget*>());
        QTest::qWait(300);
        // The second launch leaves the manual behind another tab.
        if (launch == 2)
            QVERIFY(openManual(*first));
        if (launch != 1) {
            QCOMPARE(firstManual->browser()->source().fileName(), QStringLiteral("interface.html"));
            // Another width would move the line by wrapping the text above it.
            QTRY_COMPARE(firstManual->browser()->width(), firstWidth);
            QTRY_VERIFY2(qAbs(lineTop(firstManual->browser(), deepLine) - deepLineTop) <= 2,
                         qPrintable(QString::number(lineTop(firstManual->browser(), deepLine))));
        }
        QVERIFY(searchOf(firstManual)->text().isEmpty());
        QVERIFY(!resultsOf(firstManual)->isVisible());

        QCOMPARE(searchOf(secondManual)->text(), QStringLiteral("limit"));
        QTRY_VERIFY(resultsOf(secondManual)->isVisible());
        QTRY_VERIFY2(qAbs(lineTop(resultsOf(secondManual), resultLine) - resultLineTop) <= 2,
                     qPrintable(QString::number(lineTop(resultsOf(secondManual), resultLine))));
        QCOMPARE(secondManual->browser()->source().fragment(), QStringLiteral("sc.lim"));

        // A window that never used the manual starts at its first page.
        ManualWidget* thirdManual = openManual(*third);
        QVERIFY(thirdManual);
        QCOMPARE(thirdManual->browser()->source().fileName(), QStringLiteral("introduction.html"));
        QVERIFY(searchOf(thirdManual)->text().isEmpty());
        third->findChild<QDockWidget*>(QStringLiteral("ManualDock"))->close();
        if (launch == 0) {
            QVERIFY(QMetaObject::invokeMethod(first.get(), "setFormulaBookDockVisible", Q_ARG(bool, true),
                                              Q_ARG(bool, false)));
            QTRY_VERIFY(DockListStyle::dockIsOffScreen(first.get(),
                first->findChild<QDockWidget*>(QStringLiteral("ManualDock"))));
        }
        // Closing the results shows the page where it was.
        if (launch == 2) {
            searchOf(secondManual)->clear();
            QTRY_VERIFY(secondManual->browser()->isVisible());
            const int top = lineTop(secondManual->browser(), QStringLiteral("lim(expression; point)"));
            QVERIFY2(top >= 0 && top < 60, qPrintable(QString::number(top)));
        }
        first->persistSessionAndSettingsForShutdown();
    }
}

void TestMenusUi::manual_state_survives_without_a_saved_workspace()
{
    MainWindowStateGuard guard;
    PrivateSessionStorage storage;
    {
        MainWindow window(false);
        QVERIFY(showWindow(window));
        ManualWidget* manual = openManual(window);
        QVERIFY(manual);
        manual->openPage(ManualServer::instance()->faqPage());
        manual->searchManual(QStringLiteral("limit"));
        window.persistSessionAndSettingsForShutdown();
    }
    // Windows that show only private tabs have no workspace record.
    guard.settings->load();
    guard.settings->sessionLayoutJson.clear();
    MainWindow restored;
    auto* manual = restored.findChild<ManualWidget*>();
    QVERIFY(manual);
    QCOMPARE(manual->browser()->source().fileName(), QStringLiteral("faq.html"));
    auto* search = manual->findChild<QLineEdit*>(QStringLiteral("manualSearchField"));
    QCOMPARE(search->text(), QStringLiteral("limit"));

    // New windows do not share it.
    const std::unique_ptr<MainWindow> opened(restored.createNewSessionWindow(false));
    QVERIFY(opened);
    manual = openManual(*opened);
    QVERIFY(manual);
    QCOMPARE(manual->browser()->source().fileName(), QStringLiteral("introduction.html"));
}

void TestMenusUi::menu_title_changes_keep_overflow_receivers_valid()
{
    class Window : public QMainWindow {
    public:
        int titleChanges = 0;
        void actionEvent(QActionEvent* event) override
        {
            if (event->type() == QEvent::ActionChanged)
                ++titleChanges;
            QMainWindow::actionEvent(event);
        }
    } window;
    QMenuBar* bar = window.menuBar();
    bar->setNativeMenuBar(false);
    bar->setFixedWidth(256);
    bar->setFixedHeight(bar->fontMetrics().height() + 16);
    QMenu* menu = new QMenu(QString(), &window);
    QMenu* other = new QMenu(QString(), &window);
    bar->addMenu(menu);
    bar->addMenu(other);
    // Match the extra shortcut registration used by MainWindow::createMenus.
    window.addActions(bar->actions());
    window.resize(256, 120);
    window.show();
    QCoreApplication::processEvents();
    QCOMPARE(menu->menuAction()->associatedObjects().size(), 2);

    const QString longTitle = QStringLiteral("A menu title much wider than the available space ").repeated(4);
    for (const QString& title : {longTitle, QStringLiteral("Short"), longTitle,
                                 QStringLiteral("&Session"), longTitle}) {
        const int previousChanges = window.titleChanges;
        MenuStyle::setTitle(menu, title);
        QCOMPARE(menu->title(), title);
        QVERIFY(window.titleChanges > previousChanges);
        const auto receivers = menu->menuAction()->associatedObjects();
        QVERIFY(receivers.contains(bar));
        QVERIFY(receivers.contains(&window));
        if (title == longTitle) {
            bool hasOverflowMenu = false;
            for (QObject* receiver : receivers) {
                if (auto* overflow = qobject_cast<QMenu*>(receiver)) {
                    QVERIFY(overflow->actions().contains(menu->menuAction()));
                    hasOverflowMenu = true;
                }
            }
            QVERIFY(hasOverflowMenu);
        }
    }
}

void TestMenusUi::disabled_context_menu_labels_are_dimmed_data()
{
    QTest::addColumn<QString>("styleName");
    QTest::addColumn<QString>("background");
    for (const QString& style : {QStringLiteral("Fusion"), QStringLiteral("Windows")}) {
        QTest::newRow(qPrintable(style + QStringLiteral("-dark"))) << style << QStringLiteral("#232136");
        QTest::newRow(qPrintable(style + QStringLiteral("-light"))) << style << QStringLiteral("#e5eee8");
    }
}

void TestMenusUi::disabled_context_menu_labels_are_dimmed()
{
    QFETCH(QString, styleName);
    QFETCH(QString, background);
    MainWindowStateGuard guard;
    guard.settings->menuAppearance = Settings::MenuAppearanceSpeedCrunch;
    guard.settings->colorScheme = QStringLiteral("Custom");
    guard.settings->customColorSchemeJson = themeJsonString(
        QJsonObject{{QStringLiteral("background"), background}});
    QScopedPointer<QStyle> style(QStyleFactory::create(styleName));
    QVERIFY(style != nullptr);
    QMenu menu;
    menu.setStyle(style.data());
    menu.setFont(QFont(menu.font().family(), 16));
    QPixmap glyph(16, 16);
    glyph.fill(Qt::transparent);
    QPainter painter(&glyph);
    painter.fillRect(QRect(3, 3, 10, 10), Qt::black);
    painter.end();
    const QIcon original(glyph);
    QAction* action = menu.addAction(original, QStringLiteral("Copy selected expression\tCtrl+C"));
    menu.ensurePolished();
    MenuStyle::apply(&menu);
    menu.popup(QPoint(20, 20));
    QCoreApplication::processEvents();
    const auto coverage = [&](const QImage& image, const QRect& rect) {
        const QColor foreground = menu.palette().color(QPalette::WindowText);
        const QColor fill = menu.palette().color(QPalette::Window);
        const int dr = foreground.red() - fill.red();
        const int dg = foreground.green() - fill.green();
        const int db = foreground.blue() - fill.blue();
        const int distance = dr * dr + dg * dg + db * db;
        qreal maximum = 0;
        const QRect bounded = imageRectForWidgetRect(image, rect).intersected(image.rect());
        for (int y = bounded.top(); y <= bounded.bottom(); ++y) {
            for (int x = bounded.left(); x <= bounded.right(); ++x) {
                const QColor pixel = image.pixelColor(x, y);
                const qreal value = qreal((pixel.red() - fill.red()) * dr
                    + (pixel.green() - fill.green()) * dg + (pixel.blue() - fill.blue()) * db) / distance;
                maximum = qMax(maximum, value);
            }
        }
        return maximum;
    };
    const QRect row = menu.actionGeometry(action);
    const int shortcutWidth = menu.fontMetrics().horizontalAdvance(QStringLiteral("Ctrl+C")) + 20;
    const QRect label = row.adjusted(36, 2, -shortcutWidth, -2);
    const QRect shortcut(row.right() - shortcutWidth + 4, row.top() + 2,
                         shortcutWidth - 12, row.height() - 4);
    const QImage enabled = menu.grab().toImage();
    for (const QRect& rect : {label, shortcut})
        QVERIFY(coverage(enabled, rect) > 0.8);
    action->setEnabled(false);
    const QImage disabled = menu.grab().toImage();
    for (const QRect& rect : {label, shortcut}) {
        const qreal disabledCoverage = coverage(disabled, rect);
        QVERIFY2(disabledCoverage > 0.25 && disabledCoverage < 0.65,
                 qPrintable(QStringLiteral("Disabled text coverage: %1").arg(disabledCoverage)));
    }
    action->setEnabled(true);
    const QImage restored = menu.grab().toImage();
    for (const QRect& rect : {label, shortcut})
        QVERIFY(coverage(restored, rect) > 0.8);
    menu.hide();
    guard.settings->menuAppearance = Settings::MenuAppearanceSystem;
    MenuStyle::refresh();
    QCOMPARE(action->icon().cacheKey(), original.cacheKey());
}

void TestMenusUi::themed_menu_labels_leave_room_for_shortcuts()
{
    // Emulate Windows 11, which sizes menu items more tightly than the
    // Windows layout Qt uses to draw style sheet menus.
    class CompactMenuStyle : public QProxyStyle {
    public:
        CompactMenuStyle() : QProxyStyle(QStringLiteral("Fusion")) {}
        QSize sizeFromContents(ContentsType type, const QStyleOption* option, const QSize& size,
                               const QWidget* widget) const override
        {
            QSize result = QProxyStyle::sizeFromContents(type, option, size, widget);
            if (type == CT_MenuItem)
                result.setWidth(size.width() + 24);
            return result;
        }
    };
    MainWindowStateGuard guard;
    guard.settings->menuAppearance = Settings::MenuAppearanceSpeedCrunch;
    QStyle* originalStyle = QApplication::style();
    originalStyle->setParent(nullptr);
    QApplication::setStyle(new CompactMenuStyle);
    const auto restoreStyle = qScopeGuard([originalStyle]() {
        QApplication::setStyle(originalStyle);
    });
    // The window installs its application-wide proxy around the compact style.
    MainWindow window(false);
    QMenu menu;
    QAction* action = menu.addAction(QStringLiteral("Copy the last result\tCtrl+R"));
    MenuStyle::apply(&menu);
    QVERIFY(!menu.styleSheet().isEmpty());
    menu.popup(QPoint(20, 20));
    QCoreApplication::processEvents();
    const QImage image = menu.grab().toImage();
    const QRect row = imageRectForWidgetRect(image, menu.actionGeometry(action)).intersected(image.rect());
    const QColor fill = image.pixelColor(row.left() + 1, row.center().y());
    const auto inked = [&](int x) {
        for (int y = row.top() + 2; y <= row.bottom() - 2; ++y) {
            const QColor pixel = image.pixelColor(x, y);
            if (qAbs(pixel.red() - fill.red()) + qAbs(pixel.green() - fill.green())
                    + qAbs(pixel.blue() - fill.blue()) > 96)
                return true;
        }
        return false;
    };
    int first = -1;
    int last = -1;
    for (int x = row.left(); x <= row.right(); ++x) {
        if (inked(x)) {
            if (first < 0)
                first = x;
            last = x;
        }
    }
    QVERIFY(first >= 0);
    int widestGap = 0;
    int gap = 0;
    for (int x = first; x <= last; ++x) {
        gap = inked(x) ? 0 : gap + 1;
        widestGap = qMax(widestGap, gap);
    }
    menu.hide();
    // Word spaces are much narrower than the label-to-shortcut spacing.
    QVERIFY2(widestGap >= 10 * image.devicePixelRatio(),
             qPrintable(QStringLiteral("Widest gap: %1 px").arg(widestGap)));
}

void TestMenusUi::disabled_menu_icons_keep_visible_state_data()
{
    QTest::addColumn<QString>("background");
    QTest::addColumn<bool>("sourceFadesDisabled");
    QTest::addColumn<qreal>("scale");
    for (const bool dark : {false, true}) {
        for (const bool sourceFadesDisabled : {false, true}) {
            for (const qreal scale : {1.0, 1.25, 2.0}) {
                const QByteArray name = QStringLiteral("dark-%1-native-fade-%2-scale-%3")
                    .arg(dark).arg(sourceFadesDisabled).arg(scale).toLatin1();
                QTest::newRow(name.constData())
                    << (dark ? QStringLiteral("#232136") : QStringLiteral("#e5eee8"))
                    << sourceFadesDisabled << scale;
            }
        }
    }
}

void TestMenusUi::disabled_menu_icons_keep_visible_state()
{
    QFETCH(QString, background);
    QFETCH(bool, sourceFadesDisabled);
    QFETCH(qreal, scale);
    MainWindowStateGuard guard;
    guard.settings->menuAppearance = Settings::MenuAppearanceSpeedCrunch;
    guard.settings->colorScheme = QStringLiteral("Custom");
    guard.settings->customColorSchemeJson = themeJsonString(
        QJsonObject{{QStringLiteral("background"), background}});
    QIcon source;
    for (const QIcon::Mode mode : {QIcon::Normal, QIcon::Disabled}) {
        QPixmap glyph(32, 32);
        glyph.setDevicePixelRatio(2.0);
        glyph.fill(Qt::transparent);
        QPainter painter(&glyph);
        // Windows font icons use an opaque gray tint. Other engines can
        // reduce opacity, which must survive recoloring without another fade.
        const QColor color = mode == QIcon::Disabled
            ? QColor(128, 128, 128, sourceFadesDisabled ? 96 : 255) : QColor(Qt::black);
        painter.fillRect(QRect(3, 3, 10, 10), color);
        painter.end();
        source.addPixmap(glyph, mode);
    }
    QMenu menu;
    QAction* action = menu.addAction(source, QStringLiteral("Copy"));
    action->setIconVisibleInMenu(true);
    menu.ensurePolished();
    MenuStyle::apply(&menu);
    const QImage enabled = action->icon().pixmap(QSize(16, 16), scale, QIcon::Normal).toImage();
    const QImage disabled = action->icon().pixmap(QSize(16, 16), scale, QIcon::Disabled).toImage();
    const QPoint center(disabled.width() / 2, disabled.height() / 2);
    QCOMPARE(enabled.pixelColor(center).alpha(), 255);
    QCOMPARE(disabled.pixelColor(center).alpha(), sourceFadesDisabled ? 96 : 128);
    QCOMPARE(disabled.pixelColor(0, 0).alpha(), 0);
    const auto composite = [&](const QImage& glyph) {
        QImage surface(glyph.size(), QImage::Format_ARGB32_Premultiplied);
        surface.setDevicePixelRatio(glyph.devicePixelRatio());
        surface.fill(menu.palette().color(QPalette::Window));
        QPainter painter(&surface);
        painter.drawImage(QPointF(), glyph);
        return surface;
    };
    const QColor enabledPixel = composite(enabled).pixelColor(center);
    const QColor disabledPixel = composite(disabled).pixelColor(center);
    const QColor fill = menu.palette().color(QPalette::Window);
    QVERIFY(disabledPixel != enabledPixel);
    QVERIFY(qAbs(qGray(disabledPixel.rgb()) - qGray(fill.rgb()))
            < qAbs(qGray(enabledPixel.rgb()) - qGray(fill.rgb())));
    action->setEnabled(false);
    menu.popup(QPoint(20, 20));
    QCoreApplication::processEvents();
    const QImage rendered = menu.grab().toImage();
    const QRect row = imageRectForWidgetRect(rendered, menu.actionGeometry(action));
    const QRect iconArea(row.x(), row.y(), qRound(24 * rendered.devicePixelRatio()), row.height());
    QVERIFY(firstPixelMatchingColor(rendered, iconArea, disabledPixel, 4) != QPoint(-1, -1));
    action->setEnabled(true);
    const QImage restored = menu.grab().toImage();
    QVERIFY(firstPixelMatchingColor(restored, iconArea, enabledPixel, 4) != QPoint(-1, -1));
    menu.hide();
    guard.settings->menuAppearance = Settings::MenuAppearanceSystem;
    MenuStyle::refresh();
    QCOMPARE(action->icon().cacheKey(), source.cacheKey());
}

void TestMenusUi::themed_menu_icons_preserve_shape_and_follow_item_state_data()
{
    QTest::addColumn<int>("mode");
    QTest::addColumn<bool>("checked");
    QTest::addColumn<qreal>("scale");
    for (const QIcon::Mode mode : {QIcon::Normal, QIcon::Active, QIcon::Selected, QIcon::Disabled}) {
        for (const bool checked : {false, true}) {
            for (const qreal scale : {1.0, 1.25, 2.0}) {
                const QByteArray name = QStringLiteral("mode-%1-checked-%2-scale-%3")
                    .arg(int(mode)).arg(checked).arg(scale).toLatin1();
                QTest::newRow(name.constData()) << int(mode) << checked << scale;
            }
        }
    }
}

void TestMenusUi::themed_menu_icons_preserve_shape_and_follow_item_state()
{
    QFETCH(int, mode);
    QFETCH(bool, checked);
    QFETCH(qreal, scale);
    const auto iconMode = static_cast<QIcon::Mode>(mode);
    const auto state = checked ? QIcon::On : QIcon::Off;
    QIcon source;
    for (const QIcon::State sourceState : {QIcon::Off, QIcon::On}) {
        QPixmap mask(32, 32);
        mask.setDevicePixelRatio(2.0);
        mask.fill(Qt::transparent);
        QPainter painter(&mask);
        painter.fillRect(sourceState == QIcon::On ? QRect(3, 2, 4, 12) : QRect(2, 3, 12, 4), Qt::black);
        painter.fillRect(QRect(10, 10, 3, 3), QColor(0, 0, 0, 128));
        painter.end();
        for (const QIcon::Mode sourceMode : {QIcon::Normal, QIcon::Active, QIcon::Selected, QIcon::Disabled})
            source.addPixmap(mask, sourceMode, sourceState);
    }
    const qint64 sourceKey = source.cacheKey();
    const QPixmap original = source.pixmap(QSize(16, 16), scale, iconMode, state);
    QPalette palette;
    palette.setColor(QPalette::Active, QPalette::WindowText, QColor("#ecf4fa"));
    palette.setColor(QPalette::Disabled, QPalette::WindowText, QColor("#a9afb9"));
    palette.setColor(QPalette::Active, QPalette::HighlightedText, QColor("#292035"));
    const QIcon themed = MenuStyle::themedIcon(source, palette);
    const QPixmap actual = themed.pixmap(QSize(16, 16), scale, iconMode, state);
    QCOMPARE(actual.size(), original.size());
    QCOMPARE(actual.devicePixelRatio(), original.devicePixelRatio());
    const QColor expected = palette.color(iconMode == QIcon::Disabled ? QPalette::Disabled : QPalette::Active,
        iconMode == QIcon::Active || iconMode == QIcon::Selected ? QPalette::HighlightedText : QPalette::WindowText);
    const QImage image = actual.toImage();
    const QImage mask = original.toImage();
    int opaquePixels = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor pixel = image.pixelColor(x, y);
            QCOMPARE(pixel.alpha(), mask.pixelColor(x, y).alpha());
            if (pixel.alpha() == 255) {
                QCOMPARE(pixel, expected);
                ++opaquePixels;
            }
        }
    }
    QVERIFY(opaquePixels > 0);
    QImage painted(actual.size(), QImage::Format_ARGB32_Premultiplied);
    painted.setDevicePixelRatio(actual.devicePixelRatio());
    painted.fill(Qt::transparent);
    QPainter painter(&painted);
    themed.paint(&painter, QRect(QPoint(), actual.deviceIndependentSize().toSize()), Qt::AlignCenter, iconMode, state);
    painter.end();
    QCOMPARE(painted, image.convertToFormat(QImage::Format_ARGB32_Premultiplied));
    QCOMPARE(source.cacheKey(), sourceKey);
    QCOMPARE(source.pixmap(QSize(16, 16), scale, iconMode, state).toImage(), mask);
    QVERIFY(MenuStyle::themedIcon(QIcon(), palette).isNull());
}

void TestMenusUi::context_menu_icons_follow_theme_changes_data()
{
    QTest::addColumn<QString>("styleName");
    QTest::addColumn<bool>("classic");
    QTest::newRow("fusion-modern") << QStringLiteral("Fusion") << false;
    QTest::newRow("fusion-classic") << QStringLiteral("Fusion") << true;
    QTest::newRow("windows-modern") << QStringLiteral("Windows") << false;
    QTest::newRow("windows-classic") << QStringLiteral("Windows") << true;
}

void TestMenusUi::context_menu_icons_follow_theme_changes()
{
    QFETCH(QString, styleName);
    QFETCH(bool, classic);
    MainWindowStateGuard guard;
    guard.settings->menuAppearance = Settings::MenuAppearanceSystem;
    guard.settings->colorScheme = QStringLiteral("Custom");
    guard.settings->editorDisplayStyle = classic ? Settings::EditorDisplayClassic : Settings::EditorDisplayModern;
    QScopedPointer<QStyle> style(QStyleFactory::create(styleName));
    QVERIFY(style != nullptr);
    Editor editor;
    editor.insert(QStringLiteral("123"));
    editor.selectAll();
    QScopedPointer<QMenu> menu(editor.createStandardContextMenu());
    menu->setStyle(style.data());
    menu->ensurePolished();
    MenuStyle::apply(menu.data());
    QAction* copy = menu->findChild<QAction*>(QStringLiteral("edit-copy"));
    QVERIFY(copy != nullptr);
    copy->setIconVisibleInMenu(true);
    const QIcon native = copy->icon();
    // Supply a glyph on offscreen platforms without native icons.
    QPixmap glyph(16, 16);
    glyph.fill(Qt::transparent);
    QPainter painter(&glyph);
    painter.fillRect(QRect(4, 3, 8, 10), Qt::black);
    painter.end();
    if (copy->icon().isNull())
        copy->setIcon(QIcon(glyph));
    const QIcon original = copy->icon();
    const auto verify = [&](QAction* action) {
        QVERIFY(!action->icon().isNull());
        for (const QIcon::Mode mode : {QIcon::Normal, QIcon::Active, QIcon::Selected, QIcon::Disabled}) {
            const QImage image = action->icon().pixmap(QSize(16, 16), mode).toImage();
            const QColor expected = menu->palette().color(mode == QIcon::Disabled ? QPalette::Disabled : QPalette::Active,
                mode == QIcon::Active || mode == QIcon::Selected ? QPalette::HighlightedText : QPalette::WindowText);
            QVERIFY(firstPixelMatchingColor(image, image.rect(), expected, 4) != QPoint(-1, -1));
        }
        menu->popup(QPoint(20, 20));
        QCoreApplication::processEvents();
        for (const bool selected : {false, true}) {
            menu->setActiveAction(selected ? action : nullptr);
            const QImage rendered = menu->grab().toImage();
            const qreal dpr = rendered.devicePixelRatio();
            const QRect row = menu->actionGeometry(action);
            const QRect iconArea(qRound(row.x() * dpr), qRound(row.y() * dpr),
                                 qRound(qMin(24, row.width()) * dpr), qRound(row.height() * dpr));
            QVERIFY(firstPixelMatchingColorBlend(rendered, iconArea,
                menu->palette().color(selected ? QPalette::HighlightedText : QPalette::WindowText),
                menu->palette().color(QPalette::Window), 4)
                != QPoint(-1, -1));
        }
        menu->setActiveAction(nullptr);
        menu->hide();
    };
    for (const QString& background : {QStringLiteral("#232136"), QStringLiteral("#e5eee8")}) {
        guard.settings->menuAppearance = Settings::MenuAppearanceSpeedCrunch;
        guard.settings->customColorSchemeJson = themeJsonString(
            QJsonObject{{QStringLiteral("background"), background}});
        MenuStyle::refresh();
        QCoreApplication::processEvents();
        verify(copy);
        const qint64 themedKey = copy->icon().cacheKey();
        MenuStyle::apply(menu.data());
        QCOMPARE(copy->icon().cacheKey(), themedKey);
        QIcon replacement(glyph);
        copy->setIcon(replacement);
        verify(copy);
        QAction* added = menu->addAction(QIcon(glyph), QStringLiteral("Later action"));
        added->setIconVisibleInMenu(true);
        verify(added);
        guard.settings->menuAppearance = Settings::MenuAppearanceSystem;
        MenuStyle::refresh();
        QCOMPARE(copy->icon().cacheKey(), replacement.cacheKey());
        copy->setIcon(original);
    }
    if (!native.isNull())
        QCOMPARE(copy->icon().cacheKey(), native.cacheKey());
}

void TestMenusUi::menu_theme_cache_keeps_bar_and_popup_colors_separate()
{
    MainWindowStateGuard guard;
    guard.settings->menuAppearance = Settings::MenuAppearanceSpeedCrunch;
    guard.settings->colorScheme = QStringLiteral("Custom");
    QMenu popup;
    QMenuBar bar;
    bar.setNativeMenuBar(false);
    for (const QColor base : {QColor("#232136"), QColor("#e5eee8")}) {
        guard.settings->customColorSchemeJson = themeJsonString(
            QJsonObject{{QStringLiteral("background"), base.name()}});
        MenuStyle::apply(&popup);
        MenuStyle::apply(&bar);
        const auto shades = generateOklchShades(base, 6, themePolarityForBackground(base));
        QCOMPARE(popup.palette().color(QPalette::Window), shades.at(UiConfig::DockHeaderShade));
        QCOMPARE(bar.palette().color(QPalette::Window), shades.at(UiConfig::WindowBackgroundShade));
        QCOMPARE(popup.palette().color(QPalette::Highlight), shades.at(UiConfig::DockUnfocusedSelectedItemShade));
        QCOMPARE(bar.palette().color(QPalette::Highlight), popup.palette().color(QPalette::Highlight));
        QMenu override;
        const QColor overrideFill("#123456");
        MenuStyle::setThemeColors(&override, overrideFill, Qt::white, Qt::blue, Qt::white);
        QCOMPARE(override.palette().color(QPalette::Window), overrideFill);
        MenuStyle::apply(&popup);
        MenuStyle::apply(&bar);
        QCOMPARE(popup.palette().color(QPalette::Window), shades.at(UiConfig::DockHeaderShade));
        QCOMPARE(bar.palette().color(QPalette::Window), shades.at(UiConfig::WindowBackgroundShade));
    }
}

void TestMenusUi::menu_theme_cache_reloads_named_themes_on_refresh()
{
    MainWindowStateGuard guard;
    guard.settings->menuAppearance = Settings::MenuAppearanceSpeedCrunch;
    guard.settings->colorScheme = QStringLiteral("Menu cache test");
    const QString directory = ColorScheme::fileSystemSearchPaths().first();
    QVERIFY(QDir().mkpath(directory));
    const QString path = QDir(directory).filePath(guard.settings->colorScheme + QStringLiteral(".json"));
    const auto removeTheme = qScopeGuard([&]() { QFile::remove(path); });
    QMenu popup;
    for (const QColor base : {QColor("#232136"), QColor("#e5eee8")}) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        const QByteArray json = themeJsonString(
            QJsonObject{{QStringLiteral("background"), base.name()}}).toUtf8();
        QCOMPARE(file.write(json), qint64(json.size()));
        file.close();
        MenuStyle::refresh();
        MenuStyle::apply(&popup);
        const auto shades = generateOklchShades(base, 6, themePolarityForBackground(base));
        QCOMPARE(popup.palette().color(QPalette::Window), shades.at(UiConfig::DockHeaderShade));
    }
}

void TestMenusUi::menu_theme_cache_follows_the_fallback_palette()
{
    MainWindowStateGuard guard;
    guard.settings->menuAppearance = Settings::MenuAppearanceSpeedCrunch;
    guard.settings->colorScheme = QStringLiteral("Custom");
    guard.settings->customColorSchemeJson = themeJsonString(QJsonObject());
    const QPalette original = QApplication::palette();
    const auto restorePalette = qScopeGuard([&]() {
        QApplication::setPalette(original);
        MenuStyle::refresh();
    });
    QMenu popup;
    for (const QColor base : {QColor("#232136"), QColor("#e5eee8")}) {
        QPalette palette = original;
        palette.setColor(QPalette::Base, base);
        QApplication::setPalette(palette);
        MenuStyle::apply(&popup);
        const auto shades = generateOklchShades(base, 6, themePolarityForBackground(base));
        QCOMPARE(popup.palette().color(QPalette::Window), shades.at(UiConfig::DockHeaderShade));
    }
}

void TestMenusUi::initTestCase()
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

void TestMenusUi::menu_bar_keeps_themed_contrast_with_platform_palette_data()
{
    QTest::addColumn<bool>("darkPlatform");
    QTest::addColumn<QString>("background");
    QTest::newRow("dark-desktop-dark-theme") << true << QStringLiteral("#232136");
    QTest::newRow("light-desktop-dark-theme") << false << QStringLiteral("#232136");
    QTest::newRow("dark-desktop-light-theme") << true << QStringLiteral("#e5eee8");
    QTest::newRow("light-desktop-light-theme") << false << QStringLiteral("#e5eee8");
}

void TestMenusUi::menu_bar_keeps_themed_contrast_with_platform_palette()
{
    QFETCH(bool, darkPlatform);
    QFETCH(QString, background);
    MainWindowStateGuard guard;
    guard.settings->menuAppearance = Settings::MenuAppearanceSpeedCrunch;
    guard.settings->colorScheme = QStringLiteral("Custom");
    guard.settings->customColorSchemeJson = themeJsonString(
        QJsonObject{{QStringLiteral("background"), background}});

    MainWindow window;
    QMenuBar* bar = window.menuBar();
    bar->setNativeMenuBar(false);
    QPalette platformPalette = QApplication::palette();
    for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive,
                                            QPalette::Disabled}) {
        platformPalette.setColor(group, QPalette::Window,
                                 darkPlatform ? QColor("#1e1e1e") : QColor("#efefef"));
        platformPalette.setColor(group, QPalette::WindowText,
                                 darkPlatform ? QColor("#eff0f1") : QColor("#232629"));
        platformPalette.setColor(group, QPalette::ButtonText,
                                 platformPalette.color(group, QPalette::WindowText));
    }
    auto* platformStyle = new MenuBarPaletteTestStyle(platformPalette);
    platformStyle->setParent(bar);
    bar->setStyle(platformStyle);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.colorSchemeChanged();
    QCoreApplication::processEvents();

    const auto verifyTheme = [bar](const QColor& base) {
        const QVector<QColor> shades = generateOklchShades(base, 6, themePolarityForBackground(base));
        const QColor fill = shades.at(UiConfig::WindowBackgroundShade);
        const QColor text = aaForegroundForBackground(fill);
        const QColor selectedFill = shades.at(UiConfig::DockUnfocusedSelectedItemShade);
        const QColor selectedText = aaForegroundForBackground(selectedFill);
        for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive,
                                                QPalette::Disabled}) {
            QCOMPARE(bar->palette().color(group, QPalette::Window), fill);
            QCOMPARE(bar->palette().color(group, QPalette::WindowText), text);
            QCOMPARE(bar->palette().color(group, QPalette::ButtonText), text);
            QCOMPARE(bar->palette().color(group, QPalette::Highlight), selectedFill);
            QCOMPARE(bar->palette().color(group, QPalette::HighlightedText), selectedText);
        }

        const QImage rendered = bar->grab().toImage();
        const qreal dpr = rendered.devicePixelRatio();
        QCOMPARE(rendered.pixelColor(qRound((bar->width() - 4) * dpr),
                                     qRound(bar->height() / 2.0 * dpr)).name(), fill.name());

        // Check painted glyphs as well as palette roles. Native styles may
        // choose a different text role or selection color when drawing items.
        for (const QStyle::State state : {QStyle::State(QStyle::State_Enabled | QStyle::State_Active),
                                          QStyle::State(QStyle::State_Enabled),
                                          QStyle::State(QStyle::State_None),
                                          QStyle::State(QStyle::State_Enabled | QStyle::State_Selected),
                                          QStyle::State(QStyle::State_Enabled | QStyle::State_Selected
                                                        | QStyle::State_Sunken)}) {
            QStyleOptionMenuItem option;
            option.initFrom(bar);
            option.state = state;
            option.rect = QRect(0, 0, 100, bar->height());
            option.text = QStringLiteral("Session");
            const bool selected = state.testFlag(QStyle::State_Selected);
            const QColor expectedFill = selected ? selectedFill : fill;
            const QColor expectedText = selected ? selectedText : text;
            QImage item(option.rect.size(), QImage::Format_ARGB32_Premultiplied);
            item.fill(fill);
            QPainter painter(&item);
            painter.setFont(bar->font());
            bar->style()->drawControl(QStyle::CE_MenuBarItem, &option, &painter, bar);
            painter.end();
            QCOMPARE(item.pixelColor(1, 1).name(), expectedFill.name());
            int textPixels = 0;
            for (int y = 0; y < item.height(); ++y) {
                for (int x = 0; x < item.width(); ++x) {
                    const QColor pixel = item.pixelColor(x, y);
                    if (qAbs(pixel.red() - expectedText.red()) < 24
                        && qAbs(pixel.green() - expectedText.green()) < 24
                        && qAbs(pixel.blue() - expectedText.blue()) < 24)
                        ++textPixels;
                }
            }
            QVERIFY2(textPixels > 10, "Menu bar text does not use the contrasting theme color.");
        }
    };
    verifyTheme(QColor(background));

    const QColor switchedBackground(background == QLatin1String("#232136")
                                    ? QStringLiteral("#e5eee8") : QStringLiteral("#232136"));
    guard.settings->customColorSchemeJson = themeJsonString(
        QJsonObject{{QStringLiteral("background"), switchedBackground.name()}});
    window.colorSchemeChanged();
    QCoreApplication::processEvents();
    verifyTheme(switchedBackground);
}

void TestMenusUi::menu_bar_extension_button_stays_visible_data()
{
    QTest::addColumn<QString>("background");
    QTest::newRow("dark-theme") << QStringLiteral("#232136");
    QTest::newRow("light-theme") << QStringLiteral("#e5eee8");
}

void TestMenusUi::menu_bar_extension_button_stays_visible()
{
    QFETCH(QString, background);
    MainWindowStateGuard guard;
    guard.settings->menuAppearance = Settings::MenuAppearanceSystem;
    guard.settings->colorScheme = QStringLiteral("Custom");
    guard.settings->customColorSchemeJson = themeJsonString(
        QJsonObject{{QStringLiteral("background"), background}});

    QMainWindow window;
    QMenuBar* bar = window.menuBar();
    bar->setNativeMenuBar(false);
    // Use enough menus that half the bar is still wider than the smallest
    // window Windows allows. A narrower window would grow and fit them all.
    for (const char* title : {"Session", "Edit", "View", "Settings", "Help"})
        bar->addMenu(QString::fromLatin1(title));
    auto* button = bar->findChild<QToolButton*>(QStringLiteral("qt_menubar_ext_button"));
    QVERIFY(button != nullptr);
    // On macOS, leaving the native menu bar shows the bar, which polishes it.
    // Keep System appearance until here so the saved icon is not themed yet.
    const QIcon nativeIcon = button->icon();
    guard.settings->menuAppearance = Settings::MenuAppearanceSpeedCrunch;
    const int menusWidth = bar->sizeHint().width();
    window.resize(menusWidth / 2, 200);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY2(window.width() < menusWidth, "The window is wide enough for every menu.");
    MenuStyle::apply(bar);
    QTRY_VERIFY(button->isVisible());

    const QColor text = bar->palette().color(QPalette::WindowText);
    const auto textPixels = [&text](const QImage& image) {
        int count = 0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const QColor pixel = image.pixelColor(x, y);
                if (qAbs(pixel.red() - text.red()) < 48
                    && qAbs(pixel.green() - text.green()) < 48
                    && qAbs(pixel.blue() - text.blue()) < 48)
                    ++count;
            }
        }
        return count;
    };
    QVERIFY2(textPixels(button->grab().toImage()) > 3,
             "The menu bar overflow button does not contrast with the bar.");

    guard.settings->menuAppearance = Settings::MenuAppearanceSystem;
    MenuStyle::refresh();
    QCOMPARE(button->icon().cacheKey(), nativeIcon.cacheKey());
}

void TestMenusUi::menu_bar_restores_native_painting_after_theme_switch_data()
{
    QTest::addColumn<QString>("styleName");
    QTest::newRow("fusion") << QStringLiteral("Fusion");
    QTest::newRow("windows") << QStringLiteral("Windows");
}

void TestMenusUi::menu_bar_restores_native_painting_after_theme_switch()
{
    QFETCH(QString, styleName);
    MainWindowStateGuard guard;
    guard.settings->menuAppearance = Settings::MenuAppearanceSystem;
    MainWindow window(false);
    QMenuBar* bar = window.menuBar();
    bar->setNativeMenuBar(false);
    QScopedPointer<QStyle> style(QStyleFactory::create(styleName));
    QVERIFY(style != nullptr);
    bar->setStyle(style.data());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    MenuStyle::refresh();
    QCoreApplication::processEvents();
    const bool nativeStyledBackground = bar->testAttribute(Qt::WA_StyledBackground);
    const QImage nativeRendering = bar->grab().toImage();
    QActionGroup* appearance = window.findChild<QActionGroup*>(QStringLiteral("MenuAppearanceActions"));
    QMenu* openMenu = menuWithTitle(bar, QStringLiteral("&View"));
    QVERIFY(appearance != nullptr);
    QVERIFY(openMenu != nullptr);
    for (int cycle = 0; cycle < 2; ++cycle) {
        appearance->actions().at(1)->trigger();
        QCoreApplication::processEvents();
        QVERIFY(bar->testAttribute(Qt::WA_StyledBackground));
        // Switch while a menu is open, then let the style finish.
        bool switched = false;
        QTimer::singleShot(0, &window, [&]() {
            appearance->actions().at(0)->trigger();
            openMenu->close();
            switched = true;
        });
        openMenu->exec(bar->mapToGlobal(QPoint(0, bar->height())));
        QVERIFY(switched);
        QCoreApplication::processEvents();
        QVERIFY(bar->styleSheet().isEmpty());
        QCOMPARE(bar->testAttribute(Qt::WA_StyledBackground), nativeStyledBackground);
        QCOMPARE(bar->grab().toImage(), nativeRendering);
    }
    bar->setStyle(nullptr);
}

void TestMenusUi::dock_dropdowns_follow_menu_appearance_data()
{
    QTest::addColumn<bool>("darkSystem");
    QTest::addColumn<bool>("floating");
    QTest::newRow("dark-attached") << true << false;
    QTest::newRow("light-attached") << false << false;
    QTest::newRow("dark-floating") << true << true;
    QTest::newRow("light-floating") << false << true;
}

void TestMenusUi::dock_dropdowns_follow_menu_appearance()
{
    class WidgetPopupStyle : public QProxyStyle {
    public:
        int styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget,
                      QStyleHintReturn* result) const override
        {
            if (hint == SH_ComboBox_UseNativePopup)
                return 0;
            return QProxyStyle::styleHint(hint, option, widget, result);
        }
    };
    QtMenuPaletteGuard paletteSource;
    QFETCH(bool, darkSystem);
    QFETCH(bool, floating);
    MainWindowStateGuard guard;
    const QPalette original = QApplication::palette();
    const auto restorePalette = qScopeGuard([&]() {
        QApplication::setPalette(original);
        MenuStyle::refresh();
    });
    QPalette native = original;
    for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        for (const QPalette::ColorRole role : {QPalette::Window, QPalette::Base, QPalette::Button})
            native.setColor(group, role, QColor(darkSystem ? "#202428" : "#eeeeee"));
        for (const QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
            native.setColor(group, role, QColor(group == QPalette::Disabled ? "#808890"
                                                                         : (darkSystem ? "#f0f0f0" : "#202020")));
        native.setColor(group, QPalette::Highlight, QColor("#354faf"));
        native.setColor(group, QPalette::HighlightedText, QColor("#ffffff"));
    }
    QApplication::setPalette(native);
    guard.settings->menuAppearance = Settings::MenuAppearanceSystem;
    guard.settings->colorScheme = QStringLiteral("Custom");
    guard.settings->customColorSchemeJson = themeJsonString(
        QJsonObject{{QStringLiteral("background"), darkSystem ? "#e5eee8" : "#232136"}});
    guard.settings->constantsDockVisible = true;
    guard.settings->functionsDockVisible = true;
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QActionGroup* appearance = window.findChild<QActionGroup*>(QStringLiteral("MenuAppearanceActions"));
    QVERIFY(appearance != nullptr);
    for (const char* dockName : {"ConstantsDock", "FunctionsDock"}) {
        appearance->actions().at(0)->trigger();
        QDockWidget* dock = window.findChild<QDockWidget*>(QString::fromLatin1(dockName));
        QVERIFY(dock != nullptr);
        // Tabbed docks sit outside the window until their tab becomes current.
        dock->show();
        dock->raise();
        QCoreApplication::processEvents();
        dock->setFloating(floating);
        dock->show();
        if (floating)
            dock->move(window.frameGeometry().topLeft() + QPoint(40, 40));
        QVERIFY(QTest::qWaitForWindowExposed(dock));
        QComboBox* combo = dock->findChild<QComboBox*>();
        QVERIFY(combo != nullptr);
        // Exercise the widget popup so its frame and palette can be inspected.
        auto* popupStyle = new WidgetPopupStyle;
        popupStyle->setParent(combo);
        combo->setStyle(popupStyle);
        QCoreApplication::processEvents();
        QAbstractItemView* view = combo->view();
        const auto nativeFrame = view->frameShape();
        const bool nativeViewportFill = view->viewport()->autoFillBackground();
        const QPalette closedPalette = combo->palette();
        for (const int mode : {0, 1, 0, 1, 0}) {
            appearance->actions().at(mode)->trigger();
            dock->window()->activateWindow();
            dock->raise();
            QVERIFY(QTest::qWaitForWindowActive(dock->window()));
            combo->setFocus();
            QCoreApplication::processEvents();
            combo->showPopup();
            const auto closePopup = qScopeGuard([combo]() { combo->hidePopup(); });
            QCoreApplication::processEvents();
            if (UiTestFixture::isWayland()
                && !QTest::qWaitFor([view]() { return view->isVisible(); }, 1000))
                QSKIP("The Wayland compositor rejects a grabbing dropdown without native user input.", );
            // Reopening the popup in the wait condition restarts animations.
            QTRY_VERIFY(view->isVisible());
            QWidget* popup = view->window();
            QCOMPARE(combo->palette(), closedPalette);
            if (mode == 0) {
                QVERIFY(view->styleSheet().isEmpty());
                QVERIFY(view->verticalScrollBar()->styleSheet().isEmpty());
                QVERIFY(!combo->styleSheet().contains(QStringLiteral("QComboBox QAbstractItemView")));
                QCOMPARE(view->frameShape(), nativeFrame);
                QCOMPARE(view->viewport()->autoFillBackground(), nativeViewportFill);
                QVERIFY(popup->mask().isEmpty());
                for (QWidget* surface : {static_cast<QWidget*>(view), view->viewport(), popup}) {
                    const QPalette expected = MenuStyle::systemPalette(surface);
                    for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive,
                                                            QPalette::Disabled}) {
                        for (const QPalette::ColorRole role : {QPalette::Base, QPalette::Text,
                                                               QPalette::Highlight, QPalette::HighlightedText})
                            QCOMPARE(surface->palette().color(group, role), expected.color(group, role));
                    }
                }
                const QImage image = view->viewport()->grab().toImage();
                int backgroundPixels = 0;
                for (int y = 0; y < image.height(); ++y) {
                    for (int x = 0; x < image.width(); ++x)
                        backgroundPixels += image.pixelColor(x, y).name() == native.color(QPalette::Base).name();
                }
                QVERIFY2(backgroundPixels > image.width() * image.height() / 3,
                         qPrintable(QStringLiteral("%1: expected %2, view %3, viewport %4, painted %5")
                             .arg(QString::fromLatin1(dockName), native.color(QPalette::Base).name(),
                                  view->palette().color(QPalette::Base).name(),
                                  view->viewport()->palette().color(QPalette::Base).name(),
                                  image.pixelColor(5, 5).name())));
            } else {
                QVERIFY(!view->styleSheet().isEmpty());
                QVERIFY(!view->verticalScrollBar()->styleSheet().isEmpty());
                QVERIFY(!popup->mask().isEmpty());
                QCOMPARE(view->frameShape(), QFrame::NoFrame);
                QVERIFY(view->palette().color(QPalette::Base) != native.color(QPalette::Base));
            }
            // Refresh an already-open dropdown without changing other controls.
            appearance->actions().at(1 - mode)->trigger();
            QCoreApplication::processEvents();
            QCOMPARE(view->styleSheet().isEmpty(), mode == 1);
            // Cocoa can delay hiding for its selection flash. Let that finish
            // before reopening, or the old close timer can hide the new popup.
            combo->hidePopup();
            QTRY_VERIFY(!view->isVisible());
        }
        appearance->actions().at(0)->trigger();
        combo->showPopup();
        const auto closePopup = qScopeGuard([combo]() { combo->hidePopup(); });
        for (const QPalette::ColorRole role : {QPalette::Window, QPalette::Base, QPalette::Button})
            native.setColor(role, QColor(darkSystem ? "#292e36" : "#e1f0fd"));
        native.setColor(QPalette::Highlight, QColor("#6850aa"));
        QApplication::setPalette(native);
        QCoreApplication::processEvents();
        QCOMPARE(view->palette().color(QPalette::Base), native.color(QPalette::Base));
        QCOMPARE(view->palette().color(QPalette::Highlight), native.color(QPalette::Highlight));
        guard.settings->customColorSchemeJson = themeJsonString(
            QJsonObject{{QStringLiteral("background"), QStringLiteral("#433229")}});
        window.colorSchemeChanged();
        QCoreApplication::processEvents();
        QVERIFY(view->styleSheet().isEmpty());
        QCOMPARE(view->palette().color(QPalette::Base), native.color(QPalette::Base));
        QCOMPARE(view->viewport()->palette().color(QPalette::Base), native.color(QPalette::Base));
        combo->hidePopup();
        QTRY_VERIFY(!view->isVisible());
    }
}

void TestMenusUi::system_dropdowns_use_the_native_popup_selection_palette_data()
{
    QTest::addColumn<bool>("editable");
    QTest::newRow("menu-popup") << false;
    QTest::newRow("list-popup") << true;
}

void TestMenusUi::system_dropdowns_use_the_native_popup_selection_palette()
{
    QtMenuPaletteGuard paletteSource;
    QFETCH(bool, editable);
    MainWindowStateGuard guard;
    const QPalette originalMenu = QApplication::palette("QMenu");
    const QPalette originalList = QApplication::palette("QListView");
    const auto restorePalettes = qScopeGuard([&]() {
        QApplication::setPalette(originalMenu, "QMenu");
        QApplication::setPalette(originalList, "QListView");
        MenuStyle::refresh();
    });
    QPalette nativeMenu = originalMenu;
    QPalette nativeList = originalList;
    for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        nativeMenu.setColor(group, QPalette::Highlight, QColor("#427dc0"));
        nativeMenu.setColor(group, QPalette::HighlightedText, QColor("#fefefe"));
        nativeList.setColor(group, QPalette::Highlight, QColor("#1a4266"));
        nativeList.setColor(group, QPalette::HighlightedText, QColor("#eeeeee"));
    }
    QApplication::setPalette(nativeMenu, "QMenu");
    QApplication::setPalette(nativeList, "QListView");
    guard.settings->menuAppearance = Settings::MenuAppearanceSystem;
    guard.settings->constantsDockVisible = true;
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* dock = window.findChild<QDockWidget*>(QStringLiteral("ConstantsDock"));
    QVERIFY(dock != nullptr);
    auto* combo = dock->findChild<QComboBox*>();
    QVERIFY(combo != nullptr);
    combo->setEditable(editable);
    QStyleOptionComboBox option;
    option.initFrom(combo);
    option.editable = editable;
    const bool menuPopup = QApplication::style()->styleHint(QStyle::SH_ComboBox_Popup, &option, combo);
    const QPalette expected = menuPopup ? nativeMenu : nativeList;
    QActionGroup* appearance = window.findChild<QActionGroup*>(QStringLiteral("MenuAppearanceActions"));
    QVERIFY(appearance != nullptr);
    for (const int mode : {0, 1, 0}) {
        appearance->actions().at(mode)->trigger();
        combo->showPopup();
        const auto closePopup = qScopeGuard([combo]() { combo->hidePopup(); });
        QCoreApplication::processEvents();
        if (mode != 0)
            continue;
        for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
            QCOMPARE(combo->view()->palette().color(group, QPalette::Highlight),
                     expected.color(group, QPalette::Highlight));
            QCOMPARE(combo->view()->palette().color(group, QPalette::HighlightedText),
                     expected.color(group, QPalette::HighlightedText));
        }
        QStyleOptionViewItem selected;
        selected.initFrom(combo->view());
        selected.rect = QRect(0, 0, 240, 40);
        selected.state = QStyle::State_Active | QStyle::State_Enabled | QStyle::State_Selected;
        // Match the popup view's full-row selection, including Qt 6.4's
        // QItemDelegate, which otherwise only highlights the text area.
        selected.showDecorationSelected = true;
        selected.palette.setCurrentColorGroup(QPalette::Active);
        QImage image(selected.rect.size(), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        combo->itemDelegate()->paint(&painter, selected, combo->model()->index(0, combo->modelColumn()));
        painter.end();
        // Windows' native selection painter can use theme colors instead of
        // the palette's Highlight brush. Compare with an unthemed dropdown.
        QComboBox reference;
        reference.setEditable(editable);
        reference.setFont(combo->font());
        reference.setModel(combo->model());
        reference.setModelColumn(combo->modelColumn());
        reference.ensurePolished();
        reference.view()->setPalette(expected);
        QStyleOptionViewItem nativeSelected = selected;
        nativeSelected.palette = reference.view()->palette();
        QImage nativeImage(image.size(), image.format());
        nativeImage.fill(Qt::transparent);
        QPainter nativePainter(&nativeImage);
        reference.itemDelegate()->paint(&nativePainter, nativeSelected,
            reference.model()->index(0, reference.modelColumn()));
        nativePainter.end();
        QCOMPARE(image.pixelColor(220, 20), nativeImage.pixelColor(220, 20));
    }
}

void TestMenusUi::macos_system_menus_use_cocoa_style_and_selection_colors()
{
#if defined(Q_OS_MACOS)
    if (QApplication::platformName() != QLatin1String("cocoa")) {
        QTest::qSkip("Native macOS theme verification requires the Cocoa backend.", __FILE__, __LINE__);
        return;
    }
    MainWindowStateGuard guard;
    guard.settings->menuAppearance = Settings::MenuAppearanceSystem;
    guard.settings->constantsDockVisible = true;
    MainWindow window(false);
    QStyle* nativeStyle = QApplication::style();
    while (auto* proxy = qobject_cast<QProxyStyle*>(nativeStyle))
        nativeStyle = proxy->baseStyle();
    QCOMPARE(nativeStyle->objectName(), QStringLiteral("macos"));
    const QPalette nativeMenu = QApplication::palette("QMenu");
    QScopedPointer<QMenu> menu(window.findChild<Editor*>()->createStandardContextMenu());
    menu->ensurePolished();
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* dock = window.findChild<QDockWidget*>(QStringLiteral("ConstantsDock"));
    QVERIFY(dock != nullptr);
    auto* combo = dock->findChild<QComboBox*>();
    QVERIFY(combo != nullptr);
    combo->showPopup();
    const auto closePopup = qScopeGuard([combo]() { combo->hidePopup(); });
    QCoreApplication::processEvents();
    for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        QCOMPARE(menu->palette().color(group, QPalette::Highlight), nativeMenu.color(group, QPalette::Highlight));
        QCOMPARE(combo->view()->palette().color(group, QPalette::Highlight),
                 nativeMenu.color(group, QPalette::Highlight));
        QCOMPARE(combo->view()->palette().color(group, QPalette::HighlightedText),
                 nativeMenu.color(group, QPalette::HighlightedText));
    }
#else
    QTest::qSkip("Native macOS theme verification requires macOS.", __FILE__, __LINE__);
#endif
}

void TestMenusUi::editor_context_menu_paints_system_background_data()
{
    QTest::addColumn<QString>("editorBackground");
    QTest::newRow("dark-editor") << QStringLiteral("#232136");
    QTest::newRow("light-editor") << QStringLiteral("#e5eee8");
}

void TestMenusUi::editor_context_menu_paints_system_background()
{
    QFETCH(QString, editorBackground);
    MainWindowStateGuard guard;
    guard.settings->menuAppearance = Settings::MenuAppearanceSystem;
    guard.settings->colorScheme = QStringLiteral("Custom");
    guard.settings->customColorSchemeJson = themeJsonString(
        QJsonObject{{QStringLiteral("background"), editorBackground}});
    MainWindow window(false);
    auto* editor = window.findChild<Editor*>();
    QVERIFY(editor != nullptr);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    const auto openContextMenu = [&]() {
        const QPoint pos(8, 8);
        QContextMenuEvent event(QContextMenuEvent::Mouse, pos,
                                editor->viewport()->mapToGlobal(pos));
        QCoreApplication::sendEvent(editor->viewport(), &event);
        auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if (menu != nullptr)
            menu->setAttribute(Qt::WA_DeleteOnClose, false);
        return menu;
    };
    QScopedPointer<QMenu> context(openContextMenu());
    QVERIFY(context != nullptr);
    QCOMPARE(context->parentWidget(), editor->viewport());

    // Include the widget background before the style's panel and item passes.
    // Native styles can leave either pass transparent for an unselected item.
    const auto panelImage = [](QMenu* menu) {
        menu->ensurePolished();
        QImage image(180, 120, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QStyleOptionMenuItem option;
        option.initFrom(menu);
        option.rect = image.rect();
        option.state = QStyle::State_Enabled | QStyle::State_Active;
        option.menuItemType = QStyleOptionMenuItem::Normal;
        option.checkType = QStyleOptionMenuItem::NotCheckable;
        QPainter painter(&image);
        painter.fillRect(image.rect(), option.palette.brush(menu->backgroundRole()));
        menu->style()->drawPrimitive(QStyle::PE_PanelMenu, &option, &painter, menu);
        menu->style()->drawControl(QStyle::CE_MenuItem, &option, &painter, menu);
        painter.end();
        return image;
    };
    const auto verifyBackground = [&](QMenu* menu) {
        QMenu reference;
        const QImage expected = panelImage(&reference);
        const QPoint center = expected.rect().center();
        QVERIFY(expected.pixelColor(center).alpha() > 0);
        const QImage actual = panelImage(menu);
        QCOMPARE(actual.pixelColor(center), expected.pixelColor(center));
    };
    verifyBackground(context.data());
    context->close();

    // Check both a retained popup and a newly created one after switching back.
    guard.settings->menuAppearance = Settings::MenuAppearanceSpeedCrunch;
    MenuStyle::refresh();
    context->ensurePolished();
    const QImage themed = panelImage(context.data());
    QCOMPARE(themed.pixelColor(themed.rect().center()).rgba(),
             context->palette().color(QPalette::Window).rgba());
    guard.settings->menuAppearance = Settings::MenuAppearanceSystem;
    MenuStyle::refresh();
    QCoreApplication::processEvents();
    verifyBackground(context.data());
    QScopedPointer<QMenu> fresh(openContextMenu());
    QVERIFY(fresh != nullptr);
    verifyBackground(fresh.data());
}

void TestMenusUi::menu_appearance_defaults_to_theme_and_persists()
{
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    QCOMPARE(settings->menuAppearance, Settings::MenuAppearanceSpeedCrunch);
    const QString scheme = settings->colorScheme;
    for (const Settings::MenuAppearance appearance : {Settings::MenuAppearanceSpeedCrunch,
                                                     Settings::MenuAppearanceSystem}) {
        settings->menuAppearance = appearance;
        settings->save();
        settings->menuAppearance = appearance == Settings::MenuAppearanceSystem
            ? Settings::MenuAppearanceSpeedCrunch : Settings::MenuAppearanceSystem;
        settings->load();
        QCOMPARE(settings->menuAppearance, appearance);
        QCOMPARE(settings->colorScheme, scheme);
    }
    QSettings persisted(Settings::getConfigPath() + QStringLiteral("/SpeedCrunch.ini"),
                        QSettings::IniFormat);
    const QString key = QStringLiteral("SpeedCrunch/Display/MenuAppearance");
    persisted.remove(key);
    persisted.sync();
    settings->load();
    QCOMPARE(settings->menuAppearance, Settings::MenuAppearanceSpeedCrunch);
    persisted.setValue(key, 99);
    persisted.sync();
    settings->load();
    QCOMPARE(settings->menuAppearance, Settings::MenuAppearanceSpeedCrunch);
}

void TestMenusUi::menu_appearance_switches_all_windows_without_changing_other_controls()
{
    MainWindowStateGuard guard;
    guard.settings->menuAppearance = Settings::MenuAppearanceSystem;
    guard.settings->colorScheme = QStringLiteral("Custom");
    guard.settings->customColorSchemeJson = themeJsonString(
        QJsonObject{{QStringLiteral("background"), QStringLiteral("#232136")}});
    guard.settings->constantsDockVisible = true;
    MainWindow first(false);
    MainWindow second(false);
    first.menuBar()->setNativeMenuBar(false);
    second.menuBar()->setNativeMenuBar(false);
    first.show();
    second.show();
    QVERIFY(QTest::qWaitForWindowExposed(&first));
    QVERIFY(QTest::qWaitForWindowExposed(&second));
    MenuStyle::refresh();
    QActionGroup* firstAppearance = first.findChild<QActionGroup*>(QStringLiteral("MenuAppearanceActions"));
    QActionGroup* secondAppearance = second.findChild<QActionGroup*>(QStringLiteral("MenuAppearanceActions"));
    QVERIFY(firstAppearance != nullptr);
    QVERIFY(secondAppearance != nullptr);
    QVERIFY(firstAppearance->actions().size() >= 2);
    QVERIFY(firstAppearance->actions().at(0)->isChecked());
    QVERIFY(secondAppearance->actions().at(0)->isChecked());
    Editor* editor = first.findChild<Editor*>();
    ResultDisplay* display = first.findChild<ResultDisplay*>();
    QDockWidget* constants = first.findChild<QDockWidget*>(QStringLiteral("ConstantsDock"));
    QVERIFY(editor != nullptr);
    QVERIFY(display != nullptr);
    QVERIFY(constants != nullptr);
    const QPalette editorPalette = editor->palette();
    const QPalette displayPalette = display->palette();
    const QPalette dockPalette = constants->palette();
    const QString editorStyle = editor->styleSheet();

    // Keep a context menu alive across both switches to catch stale palettes
    // and styles that would otherwise survive until the next popup.
    QScopedPointer<QMenu> context(editor->createStandardContextMenu());
    context->ensurePolished();
    QVERIFY(context->styleSheet().isEmpty());
    firstAppearance->actions().at(1)->trigger();
    QCOMPARE(guard.settings->menuAppearance, Settings::MenuAppearanceSpeedCrunch);
    QVERIFY(firstAppearance->actions().at(1)->isChecked());
    QVERIFY(secondAppearance->actions().at(1)->isChecked());
    for (QMenuBar* bar : {first.menuBar(), second.menuBar()})
        QVERIFY(!bar->styleSheet().isEmpty());
    QVERIFY(!context->styleSheet().isEmpty());
    QMenu* child = context->addMenu(QStringLiteral("Nested"));
    child->addAction(QStringLiteral("Disabled"))->setEnabled(false);
    child->ensurePolished();
    QVERIFY(!child->styleSheet().isEmpty());
    QCOMPARE(child->palette().color(QPalette::Window).name(), context->palette().color(QPalette::Window).name());

    secondAppearance->actions().at(0)->trigger();
    QCOMPARE(guard.settings->menuAppearance, Settings::MenuAppearanceSystem);
    QVERIFY(firstAppearance->actions().at(0)->isChecked());
    QVERIFY(secondAppearance->actions().at(0)->isChecked());
    // Desktop styles can change palettes while menus are polished. Check
    // color restoration separately with an explicit style palette.
    for (QWidget* menu : {static_cast<QWidget*>(first.menuBar()),
                          static_cast<QWidget*>(second.menuBar()),
                          static_cast<QWidget*>(context.data()), static_cast<QWidget*>(child)}) {
        QVERIFY(menu->styleSheet().isEmpty());
    }
    QCOMPARE(editor->palette(), editorPalette);
    QCOMPARE(display->palette(), displayPalette);
    QCOMPARE(constants->palette(), dockPalette);
    QCOMPARE(editor->styleSheet(), editorStyle);
}

void TestMenusUi::classic_preset_restores_nested_menu_colors_data()
{
    QTest::addColumn<QString>("styleName");
    QTest::addColumn<bool>("darkSystem");
    for (const QString& style : {QStringLiteral("Fusion"), QStringLiteral("Windows")}) {
        QTest::newRow(qPrintable(style + QStringLiteral("-light-system"))) << style << false;
        QTest::newRow(qPrintable(style + QStringLiteral("-dark-system"))) << style << true;
    }
}

void TestMenusUi::classic_preset_restores_nested_menu_colors()
{
    QtMenuPaletteGuard paletteSource;
    QFETCH(QString, styleName);
    QFETCH(bool, darkSystem);
    MainWindowStateGuard guard;
    const QPalette original = QApplication::palette();
    const auto restorePalette = qScopeGuard([&]() {
        QApplication::setPalette(original);
        MenuStyle::refresh();
    });
    QPalette native = original;
    for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        for (const QPalette::ColorRole role : {QPalette::Window, QPalette::Base, QPalette::Button})
            native.setColor(group, role, QColor(darkSystem ? "#202428" : "#eeeeee"));
        for (const QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
            native.setColor(group, role, QColor(group == QPalette::Disabled ? "#808890"
                : darkSystem ? "#f0f0f0" : "#202020"));
        native.setColor(group, QPalette::Highlight, QColor("#354faf"));
        native.setColor(group, QPalette::HighlightedText, QColor("#ffffff"));
    }
    QApplication::setPalette(native);
    guard.settings->colorScheme = QStringLiteral("Custom");
    guard.settings->customColorSchemeJson = themeJsonString(QJsonObject{
        {QStringLiteral("background"), darkSystem ? QStringLiteral("#e5eee8") : QStringLiteral("#232136")}
    });
    QScopedPointer<QStyle> style(QStyleFactory::create(styleName));
    QVERIFY(style);
    MainWindow window(false);
    window.menuBar()->setNativeMenuBar(false);
    const auto menus = window.findChildren<QMenu*>();
    for (QMenu* menu : menus) {
        menu->setStyle(style.data());
        menu->ensurePolished();
    }
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* presets = window.findChild<QActionGroup*>(QStringLiteral("AppearancePresetActions"));
    QMenu* openMenu = menuWithTitle(window.menuBar(), QStringLiteral("&View"));
    QVERIFY(presets);
    QVERIFY(openMenu);
    const auto verifyMenus = [&]() {
        for (QMenu* menu : menus) {
            QVERIFY(menu->styleSheet().isEmpty());
            for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
                for (const QPalette::ColorRole role : {QPalette::Window, QPalette::WindowText,
                        QPalette::Text, QPalette::ButtonText, QPalette::Highlight, QPalette::HighlightedText}) {
                    QVERIFY2(menu->palette().color(group, role) == native.color(group, role),
                        qPrintable(QStringLiteral("%1, group %2, role %3: %4 instead of %5")
                            .arg(menu->title()).arg(group).arg(role)
                            .arg(menu->palette().color(group, role).name(), native.color(group, role).name())));
                }
            }
        }
    };
    for (int cycle = 0; cycle < 3; ++cycle) {
        presets->actions().at(1)->trigger();
        QCoreApplication::processEvents();
        // Keep a menu open while the preset changes every menu.
        openMenu->popup(window.mapToGlobal(QPoint(30, 30)));
        QCoreApplication::processEvents();
        presets->actions().at(0)->trigger();
        verifyMenus();
        openMenu->hide();
        QCoreApplication::processEvents();
        verifyMenus();
    }
}

void TestMenusUi::system_menus_restore_style_polished_foreground_and_hover_colors_data()
{
    QTest::addColumn<QColor>("background");
    QTest::newRow("light-style") << QColor("#eeeeee");
    QTest::newRow("dark-style") << QColor("#454358");
}

void TestMenusUi::system_menus_restore_style_polished_foreground_and_hover_colors()
{
    QFETCH(QColor, background);
    MainWindowStateGuard guard;
    guard.settings->menuAppearance = Settings::MenuAppearanceSpeedCrunch;
    guard.settings->colorScheme = QStringLiteral("Custom");
    guard.settings->customColorSchemeJson = themeJsonString(
        QJsonObject{{QStringLiteral("background"), QStringLiteral("#232136")}});
    MainWindow window(false);
    QMenuBar* bar = window.menuBar();
    bar->setNativeMenuBar(false);
    QPalette native = QApplication::palette(bar);
    const bool dark = background.lightness() < 128;
    const QColor foreground(dark ? "#eeeeee" : "#242424");
    const QColor disabledForeground(dark ? "#999999" : "#777777");
    for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        native.setColor(group, QPalette::Window, background);
        native.setColor(group, QPalette::Button, background);
        for (const QPalette::ColorRole role : {QPalette::WindowText, QPalette::ButtonText})
            native.setColor(group, role, group == QPalette::Disabled ? disabledForeground : foreground);
        native.setColor(group, QPalette::Highlight, QColor(dark ? "#656378" : "#cccccc"));
        native.setColor(group, QPalette::HighlightedText, foreground);
    }
    auto* style = new MenuBarPaletteTestStyle(native);
    style->setParent(bar);
    bar->setStyle(style);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QActionGroup* appearance = window.findChild<QActionGroup*>(QStringLiteral("MenuAppearanceActions"));
    QVERIFY(appearance != nullptr);
    for (int cycle = 0; cycle < 3; ++cycle) {
        appearance->actions().at(1)->trigger();
        QCoreApplication::processEvents();
        appearance->actions().at(0)->trigger();
        QCoreApplication::processEvents();
        QVERIFY(bar->styleSheet().isEmpty());
        for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
            for (const QPalette::ColorRole role : {QPalette::Window, QPalette::WindowText,
                                                   QPalette::Button, QPalette::ButtonText, QPalette::Highlight,
                                                   QPalette::HighlightedText})
                QCOMPARE(bar->palette().color(group, role), native.color(group, role));
        }
        for (const QStyle::State state : {QStyle::State(QStyle::State_Enabled | QStyle::State_Active),
                                          QStyle::State(QStyle::State_Enabled),
                                          QStyle::State(QStyle::State_None)}) {
            QStyleOptionMenuItem option;
            option.initFrom(bar);
            option.state = state;
            option.palette.setCurrentColorGroup(state & QStyle::State_Enabled
                ? state & QStyle::State_Active ? QPalette::Active : QPalette::Inactive : QPalette::Disabled);
            option.rect = QRect(0, 0, 200, 32);
            option.text = QStringLiteral("Menu foreground");
            option.font = bar->font();
            QImage image(option.rect.size(), QImage::Format_ARGB32_Premultiplied);
            image.fill(native.color(QPalette::Window));
            QPainter painter(&image);
            bar->style()->drawControl(QStyle::CE_MenuBarItem, &option, &painter, bar);
            painter.end();
            QVERIFY(firstPixelMatchingColor(image, image.rect(),
                native.color(option.palette.currentColorGroup(), QPalette::ButtonText), 12) != QPoint(-1, -1));
        }
    }
}

void TestMenusUi::gtk_menus_use_hover_colors_instead_of_the_list_accent_data()
{
    QTest::addColumn<bool>("dark");
    QTest::newRow("light-menu") << false;
    QTest::newRow("dark-menu") << true;
}

void TestMenusUi::gtk_menus_use_hover_colors_instead_of_the_list_accent()
{
    QFETCH(bool, dark);
    // Model GTK's CSS states and Cairo's pixel buffer without requiring a
    // GNOME session. This also checks translucent disabled text and cleanup.
    struct Widget {
        unsigned state = 0;
        Widget* child = nullptr;
        bool destroyed = false;
    };
    static bool darkTheme;
    static int widgetCount;
    static int surfaceCount;
    darkTheme = dark;
    widgetCount = surfaceCount = 0;
    GtkMenuPalette::Api api{};
    api.popoverNew = [](void*) -> void* { ++widgetCount; return new Widget; };
    api.modelButtonNew = []() -> void* { ++widgetCount; return new Widget; };
    api.add = [](void* menu, void* item) { static_cast<Widget*>(menu)->child = static_cast<Widget*>(item); };
    api.context = [](void* widget) { return widget; };
    api.setState = [](void* widget, unsigned state) { static_cast<Widget*>(widget)->state = state; };
    api.color = [](void*, unsigned state, GtkMenuPalette::Rgba* color) {
        const double component = state & (1 << 3) ? 0 : darkTheme ? 238.0 / 255 : 36.0 / 255;
        *color = {component, component, component, state & (1 << 3) ? 0.5 : 1};
    };
    api.background = [](void* context, void* painter, double, double, double, double) {
        auto* widget = static_cast<Widget*>(context);
        auto* image = static_cast<QImage*>(painter);
        if (widget->child) {
            image->fill(QColor(darkTheme ? "#202020" : "#f0f0f0"));
        } else if (widget->state & (1 << 1)) {
            // GTK themes can express hover colors with translucent CSS.
            QPainter paint(image);
            paint.fillRect(image->rect(), darkTheme ? QColor(255, 255, 255, 32) : QColor(0, 0, 0, 32));
        }
    };
    api.destroyWidget = [](void* widget) {
        auto* menu = static_cast<Widget*>(widget);
        delete menu->child;
        menu->child = nullptr;
        menu->destroyed = true;
        --widgetCount;
    };
    api.refSink = [](void* widget) { return widget; };
    api.unref = [](void* widget) {
        auto* menu = static_cast<Widget*>(widget);
        Q_ASSERT(menu->destroyed);
        delete menu;
        --widgetCount;
    };
    api.surfaceForData = [](unsigned char* data, int format, int width, int height, int stride) -> void* {
        Q_ASSERT(format == 0);
        ++surfaceCount;
        return new QImage(data, width, height, stride, QImage::Format_ARGB32_Premultiplied);
    };
    api.createPainter = [](void* surface) { return surface; };
    api.destroyPainter = [](void*) {};
    api.flushSurface = [](void*) {};
    api.destroySurface = [](void* surface) { delete static_cast<QImage*>(surface); --surfaceCount; };
    QPalette fallback;
    fallback.setColor(QPalette::Highlight, QColor("#e95420"));
    const QPalette palette = GtkMenuPalette::read(api, fallback);
    const QColor fill(dark ? "#202020" : "#f0f0f0");
    const QColor selected(dark ? "#3c3c3c" : "#d2d2d2");
    for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        QCOMPARE(palette.color(group, QPalette::Window), fill);
        QCOMPARE(palette.color(group, QPalette::Highlight), selected);
        if (group != QPalette::Disabled) {
            QCOMPARE(palette.color(group, QPalette::ButtonText), QColor(dark ? "#eeeeee" : "#242424"));
            QCOMPARE(palette.color(group, QPalette::HighlightedText), palette.color(group, QPalette::ButtonText));
        }
    }
    QCOMPARE(palette.color(QPalette::Disabled, QPalette::ButtonText),
             QColor(dark ? "#101010" : "#787878"));
    QCOMPARE(palette.color(QPalette::Link), fallback.color(QPalette::Link));
    QCOMPARE(fallback.color(QPalette::Highlight), QColor("#e95420"));
    QCOMPARE(widgetCount, 0);
    QCOMPARE(surfaceCount, 0);
}

void TestMenusUi::system_menus_preserve_platform_roles_and_follow_palette_changes_data()
{
    QTest::addColumn<bool>("darkPlatform");
    QTest::newRow("dark-system-light-calculator") << true;
    QTest::newRow("light-system-dark-calculator") << false;
}

void TestMenusUi::system_menus_preserve_platform_roles_and_follow_palette_changes()
{
    QtMenuPaletteGuard paletteSource;
    QFETCH(bool, darkPlatform);
    MainWindowStateGuard guard;
    guard.settings->menuAppearance = Settings::MenuAppearanceSystem;
    const QPalette original = QApplication::palette();
    const QPalette originalMenu = QApplication::palette("QMenu");
    const QPalette originalBar = QApplication::palette("QMenuBar");
    const auto restorePalette = qScopeGuard([&]() {
        QApplication::setPalette(original);
        QApplication::setPalette(originalMenu, "QMenu");
        QApplication::setPalette(originalBar, "QMenuBar");
        MenuStyle::refresh();
    });
    const auto platformPalette = [&original](bool dark) {
        QPalette palette = original;
        for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive,
                                                QPalette::Disabled}) {
            const QColor fill(dark ? "#202428" : "#eeeeee");
            const QColor text(group == QPalette::Disabled ? "#808890" : (dark ? "#f0f0f0" : "#202020"));
            for (const QPalette::ColorRole role : {QPalette::Window, QPalette::Base, QPalette::Button})
                palette.setColor(group, role, fill);
            for (const QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
                palette.setColor(group, role, text);
            palette.setColor(group, QPalette::Highlight, QColor("#354faf"));
            palette.setColor(group, QPalette::HighlightedText, QColor("#ffffff"));
        }
        return palette;
    };
    QPalette menuPalette = platformPalette(darkPlatform);
    QPalette barPalette = menuPalette;
    barPalette.setColor(QPalette::Highlight, QColor("#246044"));
    QApplication::setPalette(menuPalette, "QMenu");
    QApplication::setPalette(barPalette, "QMenuBar");
    // QApplication lets the native style polish class palettes before use.
    menuPalette = QApplication::palette("QMenu");
    barPalette = QApplication::palette("QMenuBar");
    guard.settings->colorScheme = QStringLiteral("Custom");
    guard.settings->customColorSchemeJson = themeJsonString(QJsonObject{
        {QStringLiteral("background"), darkPlatform ? QStringLiteral("#e5eee8") : QStringLiteral("#232136")}
    });
    MainWindow window(false);
    window.menuBar()->setNativeMenuBar(false);
    auto* transparentStyle = new TransparentMenuBarTestStyle;
    transparentStyle->setParent(window.menuBar());
    window.menuBar()->setStyle(transparentStyle);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    MenuStyle::refresh();
    QScopedPointer<QMenu> editorMenu(window.findChild<Editor*>()->createStandardContextMenu());
    editorMenu->ensurePolished();
    MenuTestResultDisplay result;
    QScopedPointer<QMenu> resultMenu(result.createContextMenu(QPoint()));
    resultMenu->ensurePolished();
    const auto verifyPalette = [](QWidget* widget, const QPalette& expected) {
        widget->ensurePolished();
        QVERIFY(widget->styleSheet().isEmpty());
        for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive,
                                                QPalette::Disabled}) {
            for (const QPalette::ColorRole role : {QPalette::Window, QPalette::Text,
                                                   QPalette::WindowText, QPalette::ButtonText,
                                                   QPalette::Highlight, QPalette::HighlightedText}) {
                QCOMPARE(widget->palette().color(group, role), expected.color(group, role));
            }
        }
    };
    verifyPalette(window.menuBar(), barPalette);
    const QImage barImage = window.menuBar()->grab().toImage();
    const QPoint backgroundPixel(barImage.width() - 4, barImage.height() / 2);
    QCOMPARE(barImage.pixelColor(backgroundPixel), barPalette.color(QPalette::Button));
    for (QMenu* menu : window.findChildren<QMenu*>())
        verifyPalette(menu, menuPalette);
    verifyPalette(editorMenu.data(), menuPalette);
    verifyPalette(resultMenu.data(), menuPalette);
    for (QMenu* submenu : resultMenu->findChildren<QMenu*>())
        verifyPalette(submenu, menuPalette);

    for (bool enabled : {true, false}) {
        QStyleOptionMenuItem option;
        option.initFrom(editorMenu.data());
        option.menuItemType = QStyleOptionMenuItem::Normal;
        option.rect = QRect(0, 0, 160, 28);
        option.text = QStringLiteral("Menu item");
        option.state = enabled ? QStyle::State(QStyle::State_Enabled | QStyle::State_Selected)
                               : QStyle::State(QStyle::State_None);
        option.palette.setCurrentColorGroup(enabled ? QPalette::Active : QPalette::Disabled);
        option.font = editorMenu->font();
        const QColor fill = menuPalette.color(enabled ? QPalette::Highlight : QPalette::Window);
        QImage image(option.rect.size(), QImage::Format_ARGB32_Premultiplied);
        image.fill(fill);
        QPainter painter(&image);
        painter.setFont(option.font);
        editorMenu->style()->drawControl(QStyle::CE_MenuItem, &option, &painter, editorMenu.data());
        painter.end();
        // Native Windows text colors can come from UxTheme rather than the
        // palette. Keep the rendering check against a menu without a parent.
        QMenu reference;
        reference.ensurePolished();
        QImage nativeImage(image.size(), image.format());
        nativeImage.fill(fill);
        QPainter nativePainter(&nativeImage);
        nativePainter.setFont(option.font);
        reference.style()->drawControl(QStyle::CE_MenuItem, &option, &nativePainter, &reference);
        nativePainter.end();
        QCOMPARE(image, nativeImage);
    }

    menuPalette = platformPalette(!darkPlatform);
    barPalette = menuPalette;
    barPalette.setColor(QPalette::Highlight, QColor("#246044"));
    QApplication::setPalette(menuPalette, "QMenu");
    QApplication::setPalette(barPalette, "QMenuBar");
    menuPalette = QApplication::palette("QMenu");
    barPalette = QApplication::palette("QMenuBar");
    QCoreApplication::processEvents();
    verifyPalette(window.menuBar(), barPalette);
    verifyPalette(editorMenu.data(), menuPalette);
    verifyPalette(resultMenu.data(), menuPalette);
}

void TestMenusUi::precision_menu_editor_uses_system_colors()
{
    MainWindowStateGuard guard;
    guard.settings->menuAppearance = Settings::MenuAppearanceSystem;
    guard.settings->statusBarVisible = true;
    guard.settings->resultPrecision = -1;
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    bool inspected = false;
    QTimer::singleShot(0, &window, [&]() {
        QMenu* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if (menu == nullptr)
            return;
        const auto closeMenu = qScopeGuard([menu]() { menu->close(); });
        QSpinBox* spin = menu->findChild<QSpinBox*>();
        QVERIFY(spin != nullptr);
        QVERIFY(!spin->isEnabled());
        QVERIFY(spin->styleSheet().isEmpty());
        QVERIFY(menu->styleSheet().isEmpty());
        QCOMPARE(spin->palette().color(QPalette::Disabled, QPalette::Base),
                 QApplication::palette(spin).color(QPalette::Disabled, QPalette::Base));
        QCOMPARE(spin->palette().color(QPalette::Disabled, QPalette::Text),
                 QApplication::palette(spin).color(QPalette::Disabled, QPalette::Text));
        inspected = true;
    });
    QVERIFY(QMetaObject::invokeMethod(&window, "showPrecisionContextMenu", Qt::DirectConnection,
                                      Q_ARG(QPoint, QPoint())));
    QVERIFY(inspected);
}

void TestMenusUi::dock_context_menus_follow_menu_theme_data()
{
    QTest::addColumn<bool>("darkSystem");
    QTest::addColumn<bool>("floating");
    QTest::newRow("dark-system-attached") << true << false;
    QTest::newRow("light-system-attached") << false << false;
    QTest::newRow("dark-system-floating") << true << true;
    QTest::newRow("light-system-floating") << false << true;
}

void TestMenusUi::dock_context_menus_follow_menu_theme()
{
    QtMenuPaletteGuard paletteSource;
    QFETCH(bool, darkSystem);
    QFETCH(bool, floating);
    MainWindowStateGuard guard;
    const QPalette originalMenuPalette = QApplication::palette("QMenu");
    const auto restorePalette = qScopeGuard([&]() {
        QApplication::setPalette(originalMenuPalette, "QMenu");
        MenuStyle::refresh();
    });
    QPalette native = originalMenuPalette;
    for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        const QColor background(darkSystem ? "#202428" : "#eeeeee");
        const QColor foreground(group == QPalette::Disabled ? "#808890"
                                                            : (darkSystem ? "#f0f0f0" : "#202020"));
        for (const QPalette::ColorRole role : {QPalette::Window, QPalette::Base, QPalette::Button})
            native.setColor(group, role, background);
        for (const QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
            native.setColor(group, role, foreground);
        native.setColor(group, QPalette::Highlight, QColor("#354faf"));
        native.setColor(group, QPalette::HighlightedText, QColor("#ffffff"));
    }
    QApplication::setPalette(native, "QMenu");
    native = QApplication::palette("QMenu");
    const QColor calculatorBackground(darkSystem ? "#e5eee8" : "#232136");
    guard.settings->colorScheme = QStringLiteral("Custom");
    guard.settings->customColorSchemeJson = themeJsonString(
        QJsonObject{{QStringLiteral("background"), calculatorBackground.name()}});
    guard.settings->historyDockVisible = true;
    guard.settings->variablesDockVisible = true;
    guard.settings->userFunctionsDockVisible = true;
    guard.settings->userUnitsDockVisible = true;
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QVERIFY(QTest::qWaitForWindowActive(&window));
    QActionGroup* appearance = window.findChild<QActionGroup*>(QStringLiteral("MenuAppearanceActions"));
    QVERIFY(appearance != nullptr);
    Editor* editor = window.findChild<Editor*>();
    QVERIFY(editor != nullptr);
    editor->setText(QStringLiteral("1+1"));
    QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));

    const QVector<QColor> shades = generateOklchShades(
        calculatorBackground, 6, themePolarityForBackground(calculatorBackground));
    for (const char* dockName : {"HistoryDock", "VariablesDock", "UserFunctionsDock", "UserUnitsDock"}) {
        QDockWidget* dock = window.findChild<QDockWidget*>(QString::fromLatin1(dockName));
        QVERIFY(dock != nullptr);
        dock->setFloating(floating);
        dock->show();
        dock->raise();
        QCoreApplication::processEvents();
        if (floating)
            QVERIFY(QTest::qWaitForWindowActive(dock));
        QAbstractItemView* list = dock->findChild<QAbstractItemView*>();
        QVERIFY(list != nullptr);
        const QPalette listPalette = list->palette();
        const QString listStyle = list->styleSheet();
        for (const int mode : {0, 1, 0}) {
            appearance->actions().at(mode)->trigger();
            const QColor expectedBackground = mode == 0 ? native.color(QPalette::Window)
                                                        : shades.at(UiConfig::DockHeaderShade);
            bool popupDismissed = false;
            const auto inspectPopup = [&](QWidget* target, const QPoint& pos) {
                bool inspected = false;
                QTimer inspector;
                inspector.setSingleShot(true);
                connect(&inspector, &QTimer::timeout, &window, [&]() {
                    auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
                    if (menu == nullptr && UiTestFixture::isWayland()) {
                        popupDismissed = true;
                        return;
                    }
                    QVERIFY2(menu != nullptr, dockName);
                    const auto closeMenu = qScopeGuard([menu]() { menu->close(); });
                    QVERIFY(!menu->actions().isEmpty());
                    QCOMPARE(menu->palette().color(QPalette::Window).name(), expectedBackground.name());
                    if (mode == 0) {
                        QVERIFY(menu->styleSheet().isEmpty());
                        for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive,
                                                                QPalette::Disabled}) {
                            for (const QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text,
                                                                   QPalette::Highlight, QPalette::HighlightedText})
                                QCOMPARE(menu->palette().color(group, role), native.color(group, role));
                        }
                    } else {
                        QVERIFY(!menu->styleSheet().isEmpty());
                    }
                    // Check the pixels too. An inherited stylesheet can replace
                    // a correct menu palette when the popup is painted.
                    const QImage image = menu->grab().toImage();
                    QColor paintedBackground = expectedBackground;
                    if (mode == 0) {
                        // Windows paints native backgrounds per item rather
                        // than in PE_PanelMenu. Include both painting steps.
                        QMenu reference;
                        reference.ensurePolished();
                        QStyleOptionMenuItem option;
                        option.initFrom(&reference);
                        option.rect = image.rect();
                        option.state = QStyle::State_Enabled;
                        option.menuItemType = QStyleOptionMenuItem::Normal;
                        option.checkType = QStyleOptionMenuItem::NotCheckable;
                        QImage nativeBackground(image.size(), QImage::Format_ARGB32_Premultiplied);
                        nativeBackground.fill(native.color(QPalette::Window));
                        QPainter painter(&nativeBackground);
                        reference.style()->drawPrimitive(QStyle::PE_PanelMenu, &option, &painter, &reference);
                        reference.style()->drawControl(QStyle::CE_MenuItem, &option, &painter, &reference);
                        painter.end();
                        paintedBackground = nativeBackground.pixelColor(nativeBackground.rect().center());
                    }
                    const QRect interior = image.rect().adjusted(5, 5, -5, -5);
                    int matchingPixels = 0;
                    for (int y = interior.top(); y <= interior.bottom(); ++y) {
                        for (int x = interior.left(); x <= interior.right(); ++x) {
                            if (image.pixelColor(x, y).name() == paintedBackground.name())
                                ++matchingPixels;
                        }
                    }
                    QVERIFY2(matchingPixels > interior.width() * interior.height() / 2, dockName);
                    inspected = true;
                });
                inspector.start(0);
                QContextMenuEvent event(QContextMenuEvent::Mouse, pos, target->mapToGlobal(pos));
                QCoreApplication::sendEvent(target, &event);
                QCoreApplication::processEvents();
                inspector.stop();
                if (popupDismissed)
                    return;
                QVERIFY2(inspected, dockName);
            };
            const QPoint listPos = list->model()->rowCount() > 0
                ? list->visualRect(list->model()->index(0, 0)).center() : QPoint(8, 8);
            inspectPopup(list->viewport(), listPos);
            if (popupDismissed)
                QSKIP("The Wayland compositor dismisses a grabbing context menu without native user input.", );
            if (QLineEdit* search = dock->findChild<QLineEdit*>()) {
                inspectPopup(search, QPoint(8, 8));
                if (popupDismissed)
                    QSKIP("The Wayland compositor dismisses a grabbing context menu without native user input.", );
            }
            QCOMPARE(list->palette(), listPalette);
            QCOMPARE(list->styleSheet(), listStyle);
        }
    }
}

void TestMenusUi::precision_menu_editor_uses_themed_colors_data()
{
    QTest::addColumn<bool>("smallFont");
    QTest::newRow("default-font") << false;
    QTest::newRow("small-antialiased-font") << true;
}

void TestMenusUi::precision_menu_editor_uses_themed_colors()
{
    QFETCH(bool, smallFont);
    MainWindowStateGuard guard;
    Settings* settings = guard.settings;
    settings->menuAppearance = Settings::MenuAppearanceSpeedCrunch;

    settings->colorScheme = QStringLiteral("Custom");
    settings->customColorSchemeJson = themeJsonString(QJsonObject{
        {QStringLiteral("background"), QStringLiteral("#300a24")}
    });
    settings->statusBarVisible = true;
    settings->resultPrecision = 8;

    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QString failure;
    QColor menuTextColor;
    QColor labelTextColor;
    QColor spinBackgroundColor;
    QColor spinTextColor;
    QColor spinArrowColor;
    QImage spinImage;
    qreal spinImageDevicePixelRatio = 1.0;
    QRect spinEditRect;
    QTimer::singleShot(0, &window, [&]() {
        QMenu* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if (menu == nullptr) {
            failure = QStringLiteral("Precision popup menu was not found.");
            return;
        }

        QLabel* precisionLabel = nullptr;
        for (QLabel* label : menu->findChildren<QLabel*>()) {
            if (label->text() == QStringLiteral("Decimal places:")) {
                precisionLabel = label;
                break;
            }
        }
        if (precisionLabel == nullptr) {
            failure = QStringLiteral("Precision editor label was not found.");
            menu->close();
            return;
        }
        QSpinBox* precisionSpin = menu->findChild<QSpinBox*>();
        if (precisionSpin == nullptr) {
            failure = QStringLiteral("Precision editor spin box was not found.");
            menu->close();
            return;
        }

        if (smallFont) {
            QFont font = precisionSpin->font();
            font.setPixelSize(8);
            font.setWeight(QFont::Thin);
            font.setStyleStrategy(QFont::PreferAntialias);
            precisionSpin->setFont(font);
        }

        menuTextColor = menu->palette().color(QPalette::WindowText);
        labelTextColor = precisionLabel->palette().color(QPalette::WindowText);
        spinBackgroundColor = precisionSpin->palette().color(QPalette::Base);
        spinTextColor = precisionSpin->palette().color(QPalette::Text);
        spinArrowColor = precisionSpin->palette().color(QPalette::ButtonText);

        QStyleOptionSpinBox option;
        option.initFrom(precisionSpin);
        option.subControls = QStyle::SC_All;
        spinEditRect = precisionSpin->style()->subControlRect(QStyle::CC_SpinBox,
                                                              &option,
                                                              QStyle::SC_SpinBoxEditField,
                                                              precisionSpin);
        const QPixmap spinPixmap = precisionSpin->grab();
        spinImageDevicePixelRatio = spinPixmap.devicePixelRatio();
        spinImage = spinPixmap.toImage();
        menu->close();
    });

    QVERIFY(QMetaObject::invokeMethod(&window,
                                      "showPrecisionContextMenu",
                                      Qt::DirectConnection,
                                      Q_ARG(QPoint, QPoint())));
    QVERIFY2(failure.isEmpty(), qPrintable(failure));
    QVERIFY(menuTextColor.isValid());
    QCOMPARE(labelTextColor.name(), menuTextColor.name());

    const QColor base(QStringLiteral("#300a24"));
    const QVector<QColor> shades = generateOklchShades(base, 6, ThemePolarity::Dark);
    const QVector<QColor> foregrounds = aaForegroundsForBackgrounds(shades);
    QCOMPARE(spinBackgroundColor.name(),
             shades.at(UiConfig::DockUnfocusedSelectedItemShade).name());
    QCOMPARE(spinTextColor.name(),
             foregrounds.at(UiConfig::DockUnfocusedSelectedItemShade).name());
    QCOMPARE(spinArrowColor.name(),
             foregrounds.at(UiConfig::DockUnfocusedSelectedItemShade).name());

    const auto imageRect = [spinImageDevicePixelRatio](const QRect& logicalRect) {
        return QRect(qRound(logicalRect.x() * spinImageDevicePixelRatio),
                     qRound(logicalRect.y() * spinImageDevicePixelRatio),
                     qRound(logicalRect.width() * spinImageDevicePixelRatio),
                     qRound(logicalRect.height() * spinImageDevicePixelRatio));
    };
    const QColor expectedBackground =
        shades.at(UiConfig::DockUnfocusedSelectedItemShade);
    const QColor expectedForeground =
        foregrounds.at(UiConfig::DockUnfocusedSelectedItemShade);
    QVERIFY(firstPixelMatchingColor(spinImage,
                                    imageRect(spinEditRect),
                                    expectedBackground,
                                    4) != QPoint(-1, -1));
    QVERIFY(firstPixelMatchingColorBlend(spinImage,
                                        imageRect(spinEditRect),
                                        expectedForeground,
                                        expectedBackground,
                                        8) != QPoint(-1, -1));
    const int arrowColumnWidth = qRound(18 * spinImageDevicePixelRatio);
    const QRect arrowColumn(spinImage.width() - arrowColumnWidth,
                            0,
                            arrowColumnWidth,
                            spinImage.height());
    const int arrowInset = qRound(3 * spinImageDevicePixelRatio);
    const QRect arrowInterior = arrowColumn.adjusted(arrowInset,
                                                     arrowInset,
                                                     -arrowInset,
                                                     -arrowInset);
    const QRect upArrowImageRect(arrowInterior.x(),
                                 arrowInterior.y(),
                                 arrowInterior.width(),
                                 arrowInterior.height() / 2);
    const QRect downArrowImageRect(arrowInterior.x(),
                                   arrowInterior.center().y() + 1,
                                   arrowInterior.width(),
                                   arrowInterior.height() - arrowInterior.height() / 2);
    QVERIFY(firstPixelDistinctFromColor(spinImage,
                                        upArrowImageRect,
                                        expectedBackground,
                                        48) != QPoint(-1, -1));
    QVERIFY(firstPixelDistinctFromColor(spinImage,
                                        downArrowImageRect,
                                        expectedBackground,
                                        48) != QPoint(-1, -1));
}

int main(int argc, char** argv)
{
    return UiTestFixture::run<TestMenusUi>(argc, argv);
}

#include "testmenusui.moc"
