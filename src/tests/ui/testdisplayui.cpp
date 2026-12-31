// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "tests/ui/mainwindowtesthelpers.h"
#include "core/format/mathexport.h"
#include "core/format/numberformatter.h"
#include "base/startupdiagnostics.h"
#include "gui/display/mathpreviewlayout.h"
#include "gui/display/resultlineformatutils.h"
#include "tests/cases/powergroupingcases.h"

#include <QBuffer>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QInputDialog>
#include <QPageLayout>
#include <QPageSize>
#include <QTextDocumentFragment>
#include <QWheelEvent>
#include <QXmlStreamReader>

#include <algorithm>
#include <iterator>

using namespace MainWindowTestHelpers;

class TestDisplayUi : public QObject {
    Q_OBJECT

private slots:
    void spaced_conversion_arrows_preserve_tokens_data();
    void spaced_conversion_arrows_preserve_tokens();
    void empty_blocks_clear_highlighting_data();
    void empty_blocks_clear_highlighting();
    void bulk_history_refresh_preserves_text_highlighting_and_scroll_data();
    void bulk_history_refresh_preserves_text_highlighting_and_scroll();
    void highlighting_refreshes_colors_after_theme_changes();
    void saved_history_shows_saved_lines_without_formatting_data();
    void saved_history_shows_saved_lines_without_formatting();
    void restored_history_preserves_text_and_highlighting_data();
    void restored_history_preserves_text_and_highlighting();
    void history_reuse_respects_input_adjustments_data();
    void history_reuse_respects_input_adjustments();
    void user_definition_comments_survive_creation_and_editing_data();
    void user_definition_comments_survive_creation_and_editing();
    void del_statement_deletes_definitions_without_history();
    void result_display_keeps_comments_literal_data();
    void result_display_keeps_comments_literal();
    void symbolic_derivative_is_displayed_and_copied();
    void history_keeps_saved_lines_when_prefix_scaling_changes();
    void prefix_scaling_setting_updates_every_window();
    void saved_history_shows_its_saved_lines();
    void legacy_history_keeps_only_conversion_target_units();
    void result_units_setting_changes_only_new_results();
    void both_result_units_add_si_line();
    void history_shows_power_units_in_every_mode();
    void rounding_notation_and_trailing_zeroes_change_only_new_results();
    void simplify_expressions_setting_changes_only_new_results();
    void result_lines_group_negative_terms_data();
    void result_lines_group_negative_terms();
    void power_grouping_survives_history_sessions_and_exports();
    void numerical_integral_is_marked_and_copied();
    void infinite_bounds_display_follows_input_adjustments_data();
    void infinite_bounds_display_follows_input_adjustments();
    void integration_history_updates_infinity_display();
    void result_markers_follow_displayed_precision();
    void grouped_results_keep_their_number_base_data();
    void grouped_results_keep_their_number_base();
    void digit_group_spacing_changes_space_widths_data();
    void digit_group_spacing_changes_space_widths();
    void mathml_export_preserves_history_and_math();
    void mathml_export_typesets_hypot();
    void latex_export_typesets_math_data();
    void latex_export_typesets_math();
    void latex_session_export_writes_document();
    void mathml_and_latex_follow_export_layout_settings();
    void pdf_session_export_writes_typeset_pages();
    void math_export_stacks_expression_lines();
    void zeta_and_eta_print_as_greek_letters();
    void real_and_imag_print_as_re_and_im();
    void sums_and_products_are_displayed_and_exported();
    void initTestCase();
    void init() { UiTestFixture::resetSettings(); }
    void result_display_insets_viewport_horizontally();
    void mouse_wheel_changes_window_opacity_in_both_directions_data();
    void mouse_wheel_changes_window_opacity_in_both_directions();
    void trackpad_scroll_end_preserves_full_window_opacity();
    void result_display_bottom_alignment_keeps_history_above_editor_data();
    void result_display_bottom_alignment_keeps_history_above_editor();
    void result_display_bottom_alignment_keeps_latest_results_visible_on_resize();
    void result_display_bottom_alignment_space_acts_like_empty_space();
    void result_display_scrollbar_hover_keeps_viewport_width_stable();
    void result_display_hover_action_badges_use_hover_and_primary_colors_data();
    void result_display_hover_action_badges_use_hover_and_primary_colors();
    void result_display_hover_action_badges_trigger_when_clicked();
    void result_display_history_move_uses_badges_and_focused_entry();
    void history_insert_and_move_refresh_the_main_window();
    void result_display_scroll_to_bottom_button_stays_inside_viewport_data();
    void result_display_scroll_to_bottom_button_stays_inside_viewport();
    void result_display_scroll_to_bottom_button_uses_custom_tooltip();
    void result_display_context_menu_hides_main_menu_when_menu_bar_visible();
    void result_display_copies_entire_calculation_data();
    void result_display_copies_entire_calculation();
    void result_display_copies_generated_simplification_and_formats();
    void result_display_preserves_unreduced_quotients_data();
    void result_display_preserves_unreduced_quotients();
    void result_display_reduces_combinable_quotient_factors_data();
    void result_display_reduces_combinable_quotient_factors();
    void result_display_copies_calculation_as_single_line_data();
    void result_display_copies_calculation_as_single_line();
    void result_display_copies_calculation_as_math_data();
    void result_display_copies_calculation_as_math();
    void result_display_copies_expression_and_result_data();
    void result_display_copies_expression_and_result();
    void result_display_context_menu_tracks_session_state_data();
    void result_display_context_menu_tracks_session_state();
    void result_display_context_menu_copies_selection();
    void result_display_remove_menu_targets_clicked_calculation();
    void inline_results_highlight_like_stacked_lines_data();
    void inline_results_highlight_like_stacked_lines();
    void inline_results_keep_exports_and_saved_lines();
    void inline_results_copy_and_reuse_calculation_parts();
    void inline_results_follow_history_changes();
    void comments_above_highlight_like_comments_after_data();
    void comments_above_highlight_like_comments_after();
    void comments_above_keep_saved_lines_and_reuse_expression();
    void comments_above_follow_history_changes();
    void function_identifier_cache_tracks_insertions();
};

void TestDisplayUi::mouse_wheel_changes_window_opacity_in_both_directions_data()
{
    QTest::addColumn<QPoint>("up");
    QTest::newRow("vertical") << QPoint(0, 120);
#ifdef Q_OS_MACOS
    QTest::newRow("macos-shift-wheel") << QPoint(120, 0);
#endif
}

void TestDisplayUi::mouse_wheel_changes_window_opacity_in_both_directions()
{
    QFETCH(QPoint, up);
    MainWindow window;
    auto* display = window.findChild<ResultDisplay*>();
    QVERIFY(display);
    QWidget* viewport = display->viewport();
    const QPoint pos = viewport->rect().center();
    const QPoint globalPos = viewport->mapToGlobal(pos);
    constexpr auto modifiers = Qt::ShiftModifier | Qt::ControlModifier;

    QWheelEvent down(pos, globalPos, {}, -up, Qt::NoButton, modifiers, Qt::NoScrollPhase, false);
    QApplication::sendEvent(viewport, &down);
    QCOMPARE(qRound(window.windowOpacity() * 100), 90);

    QWheelEvent backUp(pos, globalPos, {}, up, Qt::NoButton, modifiers, Qt::NoScrollPhase, false);
    QApplication::sendEvent(viewport, &backUp);
    QCOMPARE(window.windowOpacity(), 1.0);
}

void TestDisplayUi::trackpad_scroll_end_preserves_full_window_opacity()
{
    MainWindow window;
    window.setWindowOpacity(0.9);
    auto* display = window.findChild<ResultDisplay*>();
    QVERIFY(display);
    QWidget* viewport = display->viewport();
    const QPoint pos = viewport->rect().center();
    const QPoint globalPos = viewport->mapToGlobal(pos);
    constexpr auto modifiers = Qt::ShiftModifier | Qt::ControlModifier;

    QWheelEvent begin(pos, globalPos, {}, {}, Qt::NoButton, modifiers, Qt::ScrollBegin, false);
    QApplication::sendEvent(viewport, &begin);
    QCOMPARE(qRound(window.windowOpacity() * 100), 90);

    QWheelEvent sideways(pos, globalPos, {8, 0}, {16, 0}, Qt::NoButton, modifiers, Qt::ScrollUpdate, false);
    QApplication::sendEvent(viewport, &sideways);
    QCOMPARE(qRound(window.windowOpacity() * 100), 90);

    QWheelEvent up(pos, globalPos, {0, 8}, {}, Qt::NoButton, modifiers, Qt::ScrollUpdate, false);
    QApplication::sendEvent(viewport, &up);
    QCOMPARE(window.windowOpacity(), 1.0);

    QWheelEvent end(pos, globalPos, {}, {}, Qt::NoButton, modifiers, Qt::ScrollEnd, false);
    QApplication::sendEvent(viewport, &end);
    QCOMPARE(window.windowOpacity(), 1.0);
}

void TestDisplayUi::mathml_export_preserves_history_and_math()
{
    Settings* settings = Settings::instance();
    settings->exportSingleLine = false;
    settings->colorScheme = QStringLiteral("Custom");
    settings->customColorSchemeJson = themeJsonString(QJsonObject{
        {QStringLiteral("background"), QStringLiteral("#263236")},
        {QStringLiteral("number"), QStringLiteral("#fedcba")}
    });

    Session session;
    session.setName(QStringLiteral("Math <notes> & results"));
    session.setHistoryLimit(0);
    const QString note = QStringLiteral("?  <b>Keep this</b> &  its spacing");
    const QString source = QStringLiteral(
        "lim(sin(x)/x;0;-1) + integrate(x^2;x;0;inf) + diff(x^3;x;2) + sum(1;inf;1/n^2)");
    HistoryEntry oldest(source + QLatin1Char(' ') + note, Quantity(1));
    oldest.setRenderedLines({source, QStringLiteral("= √2/3"), QStringLiteral("≈ 0.4714")});
    session.addHistoryEntry(oldest);
    for (int i = 0; i < 800; ++i)
        session.addHistoryEntry(HistoryEntry(QStringLiteral("? comment"), EvaluationContext{}));

    const QString matrix = QStringLiteral("{{1;2^3};{3;4}}");
    const Quantity matrixValue = Quantity::matrix({{Quantity(1), Quantity(8)}, {Quantity(3), Quantity(4)}});
    session.addHistoryEntry(HistoryEntry(matrix, matrixValue));
    HistoryEntry units(QStringLiteral("3[m/s²]"), Quantity(3));
    units.setRenderedLines({units.expr(), QStringLiteral("= 3\u00a0m/s²")});
    session.addHistoryEntry(units);

    ResultDisplay display;
    display.setSession(&session);
    QVERIFY(!display.toPlainText().contains(QStringLiteral("Keep this")));

    const QString print = display.exportMathMl(false);
    const QString themed = display.exportMathMl(true);
    QVERIFY(print.contains(QStringLiteral("<!DOCTYPE html>")));
    QVERIFY(!print.contains(QStringLiteral("#263236")));
    QVERIFY(themed.contains(QStringLiteral("--background: #263236")));
    QVERIFY(themed.contains(QStringLiteral("--number: #fedcba")));

    int expressions = 0;
    int results = 0;
    int comments = 0;
    bool keptNote = false;
    bool keptApproximateMarker = false;
    bool structuredRootInResult = false;
    bool unitInResult = false;
    bool resultLine = false;
    QSet<QString> mathElements;
    QXmlStreamReader reader(print);
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement())
            continue;
        const auto tag = reader.name();
        if (tag == QLatin1String("math")) {
            QCOMPARE(reader.namespaceUri(), QStringLiteral("http://www.w3.org/1998/Math/MathML"));
            resultLine = reader.attributes().value(QLatin1String("class")) == QLatin1String("result");
            if (resultLine)
                ++results;
            else
                ++expressions;
        } else if (tag == QLatin1String("p")) {
            ++comments;
            const QString text = reader.readElementText();
            QVERIFY(!text.startsWith(QLatin1Char('?')));
            keptNote |= text == QStringLiteral("<b>Keep this</b> &  its spacing");
        } else {
            mathElements.insert(tag.toString());
            if (resultLine && tag == QLatin1String("mo"))
                keptApproximateMarker |= reader.readElementText() == QString(MathDsl::Approximate);
            if (resultLine && tag == QLatin1String("msqrt"))
                structuredRootInResult = true;
            if (resultLine && reader.attributes().value(QLatin1String("class")) == QLatin1String("unit"))
                unitInResult = true;
        }
    }
    QVERIFY2(!reader.hasError(), qPrintable(reader.errorString()));
    QCOMPARE(expressions, 3);
    QCOMPARE(results, 4);
    QCOMPARE(comments, 801);
    QVERIFY(keptNote);
    QVERIFY(print.indexOf(QStringLiteral("Keep this")) < print.indexOf(QStringLiteral("<math ")));
    QVERIFY(keptApproximateMarker);
    QVERIFY(structuredRootInResult);
    QVERIFY(unitInResult);
    QCOMPARE(print.count(QStringLiteral("<mo>%1</mo>").arg(UnicodeChars::Infinity)), 2);
    for (const QString& tag : {QStringLiteral("mfrac"), QStringLiteral("msup"), QStringLiteral("mtable"),
                               QStringLiteral("munder"), QStringLiteral("msubsup"), QStringLiteral("munderover")}) {
        QVERIFY2(mathElements.contains(tag), qPrintable(tag));
    }
}

void TestDisplayUi::mathml_export_typesets_hypot()
{
    const auto exportSession = [](const QString& expression) {
        Session session;
        session.setName(QStringLiteral("Hypotenuse"));
        HistoryEntry entry(expression, Quantity(13));
        entry.setRenderedLines({expression, QStringLiteral("= 13")});
        session.addHistoryEntry(entry);
        ResultDisplay display;
        display.setSession(&session);
        return display.exportMathMl(false);
    };
    const QString html = exportSession(QStringLiteral("hypot(-3;4;12)"));
    QVERIFY(html.contains(QStringLiteral("<msqrt>")));
    QCOMPARE(html.count(QStringLiteral("<msup>")), 3);
    QCOMPARE(html, exportSession(QStringLiteral("sqrt((-3)^2+4^2+12^2)")));
}

void TestDisplayUi::latex_export_typesets_math_data()
{
    QTest::addColumn<QString>("input");
    QTest::addColumn<QString>("expected");
    const auto row = [](const char* name, const char* input, const char* expected) {
        QTest::newRow(name) << QString::fromUtf8(input) << QString::fromUtf8(expected);
    };
    row("fraction", "1/2", R"(\frac{1}{2})");
    row("polynomial", "x^2 + 3x - 1", R"(x^{2} + 3 x - 1)");
    row("nested-root", "sqrt(1/(1+x^2))", R"(\sqrt{\frac{1}{1 + x^{2}}})");
    row("root", "root(5; 32)", R"(\sqrt[5]{32})");
    row("cube-root", "cbrt(8)", R"(\sqrt[3]{8})");
    row("hypot", "hypot(3;4)", R"(\sqrt{3^{2} + 4^{2}})");
    row("exponential", "exp(-x)", R"(e^{-x})");
    row("absolute", "abs(x-1)", R"(\lvert x - 1\rvert)");
    row("tall-group", "(1/2)^2", R"(\left( \frac{1}{2} \right)^{2})");
    row("integral", "integrate(x^2;x;0;inf)", R"(\int_{0}^{\infty} x^{2} \,\mathrm{d}x)");
    row("derivative", "diff(x^3;x;2)", R"(\frac{\mathrm{d}^{2}}{\mathrm{d}x^{2}} x^{3})");
    row("limit", "lim(sin(x)/x;0;-1)", R"(\lim_{x \to 0^{-}} \frac{\sin(x)}{x})");
    row("sum", "sum(1;inf;1/n^2)", R"(\sum_{n = 1}^{\infty} \frac{1}{n^{2}})");
    row("product", "prod(1;4;n)", R"(\prod_{n = 1}^{4} n)");
    row("list-sum", "sum({1;2;3})", R"(\sum(\{1; 2; 3\}))");
    row("log-base", "log(2;8)", R"(\log_{2}(8))");
    row("log10", "log10(1000)", R"(\log_{10}(1000))");
    row("other-function", "asin(1)", R"(\operatorname{asin}(1))");
    row("zeta", "zeta(2)", R"(\zeta(2))");
    row("eta", "eta(1/2)", R"(\eta\left( \frac{1}{2} \right))");
    row("zeta-expression", "zeta(s)*(1 - 2^(1-s))", R"(\zeta(s) \cdot (1 - 2^{1 - s}))");
    row("real-part", "real(z)", R"(\operatorname{Re}(z))");
    row("imaginary-part", "imag(z)", R"(\operatorname{Im}(z))");
    row("real-part-alias", "re(z)", R"(\operatorname{Re}(z))");
    row("imaginary-part-alias", "IM(z)", R"(\operatorname{Im}(z))");
    row("real-part-prefix", "reals(z)", R"(\operatorname{reals}(z))");
    row("user-function", "f(x) = x^2", R"(\operatorname{f}(x) = x^{2})");
    row("matrix", "{{1;2};{3;4}}", R"(\begin{bmatrix} 1 & 2 \\ 3 & 4 \end{bmatrix})");
    row("unit", "3[m/s^2]", R"(3\,\left[ \frac{\mathrm{m}}{\mathrm{s}^{2}} \right])");
    row("conversion", "1[km] -> [m]", R"(1\,[\mathrm{km}] \to [\mathrm{m}])");
    row("scientific", "1.5e-3", R"(1.5 \times 10^{-3})");
    row("scientific-base", "1.5e3^2", R"((1.5 \times 10^{3})^{2})");
    row("pi", "2pi", R"(2 \pi)");
    row("greek", "α·β", R"(\alpha \cdot \beta)");
    row("names", "x_1 * ab", R"(\mathit{x\_1} \cdot \mathit{ab})");
    row("postfix", "5! + 10%", R"(5! + 10\%)");
    row("hexadecimal", "0xFF", R"(\mathrm{0xFF})");
    row("missing", "sqrt(1/", R"(\sqrt{\frac{1}{\square}})");
    row("unclosed", "sin(1/2", R"(\sin\left( \frac{1}{2} \square \right.)");
    row("subscripts", "v₀ + mₑ·x₁₂", R"(v_{0} + m_{e} \cdot x_{12})");
    row("reduced-planck", "2ħ", R"(2 \hbar)");
    row("accented-name", "café", R"(\mathit{caf\text{é}})");
}

void TestDisplayUi::latex_export_typesets_math()
{
    QFETCH(QString, input);
    QFETCH(QString, expected);
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    QCOMPARE(MathExport::expressionLatex({input}, evaluator), expected);
}

void TestDisplayUi::latex_session_export_writes_document()
{
    Settings* settings = Settings::instance();
    settings->exportComments = Settings::ExportComments::Below;
    settings->exportSeparator = Settings::ExportSeparator::Off;
    settings->exportSingleLine = false;

    Session session;
    session.setName(QStringLiteral("Notes & <ideas>"));
    const QString limit = QStringLiteral("lim(sin(x)/x;0;-1)");
    HistoryEntry calculation(limit + QStringLiteral(" ? limit & 50%"), Quantity(1));
    calculation.setRenderedLines({limit, QStringLiteral("= √2/3"), QStringLiteral("≈ 0.4714")});
    session.addHistoryEntry(calculation);
    session.addHistoryEntry(HistoryEntry(QStringLiteral("?  just a note"), EvaluationContext{}));
    HistoryEntry failed(QStringLiteral("1 / 0"), DMath::nan());
    failed.setRenderedLines({QStringLiteral("1 / 0")});
    session.addHistoryEntry(failed);

    ResultDisplay display;
    display.setSession(&session);
    // Each calculation is a display of its own, with its notes after it.
    QCOMPARE(display.exportLatex(), QStringLiteral(
        "\\documentclass{article}\n"
        "\\usepackage[utf8]{inputenc}\n"
        "\\usepackage{amsmath}\n"
        "\\usepackage{amssymb}\n"
        "\n"
        "\\title{Notes \\& \\textless{}ideas\\textgreater{}}\n"
        "\\author{}\n"
        "\\date{}\n"
        "\n"
        "\\begin{document}\n"
        "\\maketitle\n"
        "\n"
        "\\begin{align*}\n"
        "\\lim_{x \\to 0^{-}} \\frac{\\sin(x)}{x} &= \\frac{\\sqrt{2}}{3} \\\\\n"
        "&\\approx 0.4714\n"
        "\\end{align*}\n"
        "\n"
        "limit \\& 50\\%\n"
        "\n"
        "just a note\n"
        "\n"
        "\\[\n"
        "\\frac{1}{0}\n"
        "\\]\n"
        "\n"
        "\\end{document}\n"));

    Session empty;
    empty.setName(QStringLiteral("Empty"));
    display.setSession(&empty);
    QVERIFY(display.exportLatex().endsWith(QStringLiteral("\\maketitle\n\n\\end{document}\n")));
}

void TestDisplayUi::mathml_and_latex_follow_export_layout_settings()
{
    Session session;
    session.setName(QStringLiteral("Session title"));
    const QString source = QStringLiteral("1 / 2");
    HistoryEntry calculation(source + QStringLiteral(" ? half & half"), Quantity(1));
    calculation.setRenderedLines({source, QStringLiteral("= 1/2"), QStringLiteral("≈ 0.5")});
    session.addHistoryEntry(calculation);
    session.addHistoryEntry(HistoryEntry(QStringLiteral("? just a note"), EvaluationContext{}));
    // A comment without text is left out of every format.
    session.addHistoryEntry(HistoryEntry(QStringLiteral("?"), EvaluationContext{}));

    ResultDisplay display;
    display.setSession(&session);
    const QString html = display.exportMathMl(true);
    QCOMPARE(html.count(QStringLiteral("<article>")), 2);
    QVERIFY(html.contains(QStringLiteral("<p class=\"comment\">half &amp; half</p>")));
    QVERIFY(html.contains(QStringLiteral("<p class=\"comment\">just a note</p>")));
    const QString latex = display.exportLatex();
    QCOMPARE(html.count(QStringLiteral("<math ")), 1);
    QVERIFY(html.contains(QStringLiteral("<h1>Session title</h1>")));
    QVERIFY(html.contains(QStringLiteral("border-block-start:")));
    QVERIFY(html.contains(QStringLiteral("class=\"expression\"")));
    QVERIFY(html.contains(QStringLiteral("<mo>≈</mo>")));
    const qsizetype htmlComment = html.indexOf(QStringLiteral("half &amp; half"));
    QVERIFY(htmlComment >= 0 && htmlComment < html.indexOf(QStringLiteral("<math ")));
    QVERIFY(html.contains(QStringLiteral("just a note")));
    const QString inlineMath = QStringLiteral("\\frac{1}{2} = \\frac{1}{2} \\approx 0.5");
    QVERIFY(latex.contains(inlineMath));
    QCOMPARE(latex.count(QStringLiteral("\\hrule")), 2);
    QVERIFY(latex.contains(QStringLiteral("\\begin{document}\n\\maketitle\n")));
    const qsizetype latexComment = latex.indexOf(QStringLiteral("half \\& half"));
    QVERIFY(latexComment >= 0 && latexComment < latex.indexOf(inlineMath));
    QVERIFY(latex.contains(QStringLiteral("just a note")));

    Settings* settings = Settings::instance();
    settings->exportPageNumbers = false;
    QVERIFY(display.exportLatex().contains(
        QStringLiteral("\\pagestyle{empty}\n\\maketitle\n\\thispagestyle{empty}\n")));

    settings->exportComments = Settings::ExportComments::Below;
    settings->exportSingleLine = false;
    const QString belowMathMl = display.exportMathMl(false);
    QCOMPARE(belowMathMl.count(QStringLiteral("<math ")), 3);
    QVERIFY(belowMathMl.indexOf(QStringLiteral("half &amp; half")) > belowMathMl.lastIndexOf(QStringLiteral("</math>")));
    const QString belowLatex = display.exportLatex();
    QVERIFY(belowLatex.contains(QStringLiteral("\\end{align*}\n\nhalf \\& half")));

    settings->exportTitle = false;
    settings->exportComments = Settings::ExportComments::Hidden;
    settings->exportSeparator = Settings::ExportSeparator::Off;
    const QString hiddenMathMl = display.exportMathMl(false);
    QVERIFY(!hiddenMathMl.contains(QStringLiteral("<h1>")));
    QVERIFY(!hiddenMathMl.contains(QStringLiteral("border-block-start:")));
    QCOMPARE(hiddenMathMl.count(QStringLiteral("<article>")), 1);
    QCOMPARE(hiddenMathMl.count(QStringLiteral("class=\"comment\"")), 0);
    const QString hiddenLatex = display.exportLatex();
    QVERIFY(!hiddenLatex.contains(QStringLiteral("\\title{")));
    QVERIFY(!hiddenLatex.contains(QStringLiteral("\\maketitle")));
    QVERIFY(!hiddenLatex.contains(QStringLiteral("\\hrule")));
    QVERIFY(!hiddenLatex.contains(QStringLiteral("half")));
    QVERIFY(!hiddenLatex.contains(QStringLiteral("just a note")));
}

void TestDisplayUi::pdf_session_export_writes_typeset_pages()
{
    QVERIFY(MathPreview::hasMathFont());
    Session session;
    session.setName(QStringLiteral("Notes & <ideas>"));
    const auto addCalculation = [&session](const QString& source, const QStringList& lines) {
        HistoryEntry entry(source, Quantity(1));
        entry.setRenderedLines(lines);
        session.addHistoryEntry(entry);
    };
    const QString limit = QStringLiteral("lim(sin(x)/x;0;-1)");
    addCalculation(limit + QStringLiteral(" ? limit & 50%"),
                   {limit, QStringLiteral("= √2/3"), QStringLiteral("≈ 0.4714")});
    session.addHistoryEntry(HistoryEntry(QStringLiteral("?  just a note"), EvaluationContext{}));
    addCalculation(QStringLiteral("integrate(x^2;x;0;1)"),
                   {QStringLiteral("integrate(x^2;x;0;1)"), QStringLiteral("= 1/3"),
                    QStringLiteral("≈ 0.333333333333333")});
    addCalculation(QStringLiteral("sum(1;inf;1/n^2)"),
                   {QStringLiteral("sum(1;inf;1/n^2)"), QStringLiteral("= π²/6")});
    addCalculation(QStringLiteral("{{1;2};{3;4}} * 2"),
                   {QStringLiteral("{{1;2};{3;4}} * 2"), QStringLiteral("= {{2;4};{6;8}}")});
    addCalculation(QStringLiteral("3[m/s^2] * 2[s]"),
                   {QStringLiteral("3[m/s^2] * 2[s]"), QStringLiteral("= 6 m/s")});
    HistoryEntry failed(QStringLiteral("1 / 0"), DMath::nan());
    failed.setRenderedLines({QStringLiteral("1 / 0")});
    session.addHistoryEntry(failed);

    ResultDisplay display;
    display.setSession(&session);
    const QString output = qEnvironmentVariable("SPEEDCRUNCH_TEST_PDF_OUTPUT");
    const auto exportPdf = [&display, &output](QPageSize::PageSizeId size, int resolution,
                                              const QString& variant = QString(),
                                              QPageLayout::Orientation orientation = QPageLayout::Portrait) {
        QBuffer buffer;
        buffer.open(QIODevice::WriteOnly);
        if (!display.exportPdf(&buffer, QPageSize(size), orientation, resolution))
            return QByteArray();
        if (!output.isEmpty()) {
            QFile file(QDir(output).filePath(QStringLiteral("session-%1-%2%3.pdf")
                .arg(QPageSize::key(size)).arg(resolution).arg(variant)));
            if (file.open(QIODevice::WriteOnly))
                file.write(buffer.data());
        }
        return buffer.data();
    };
    const auto pageCount = [](const QByteArray& pdf) {
        const QRegularExpression count(QStringLiteral(R"(/Type /Pages\s.*?/Count (\d+))"),
                                       QRegularExpression::DotMatchesEverythingOption);
        return count.match(QString::fromLatin1(pdf)).captured(1).toInt();
    };
    // The size of the first page in points.
    const auto paperSize = [](const QByteArray& pdf) {
        const QRegularExpression box(QStringLiteral(R"(/MediaBox \[0 0 ([\d.]+) ([\d.]+)\])"));
        const QRegularExpressionMatch match = box.match(QString::fromLatin1(pdf));
        return QSize(qRound(match.captured(1).toDouble()), qRound(match.captured(2).toDouble()));
    };

    // The math font goes into the file, so the math looks the same everywhere.
    const QByteArray a4 = exportPdf(QPageSize::A4, 300);
    QVERIFY(a4.startsWith("%PDF-"));
    // The name after the family depends on the font engine: Regular on
    // macOS and Linux, the style and weight with DirectWrite on Windows.
    QVERIFY(a4.contains("/BaseFont /STIXTwoMath-"));
    QVERIFY(a4.contains("/FontFile2"));
    QCOMPARE(pageCount(a4), 1);
    QCOMPARE(paperSize(a4), QSize(595, 842));

    // The resolution does not change the size of the paper.
    const QByteArray letter = exportPdf(QPageSize::Letter, 72);
    QVERIFY(letter.startsWith("%PDF-"));
    QCOMPARE(paperSize(letter), QSize(612, 792));
    QVERIFY(!exportPdf(QPageSize::Letter, 1200).isEmpty());

    // Landscape pages are wider than they are tall.
    const QByteArray landscape = exportPdf(QPageSize::A4, 300, QStringLiteral("-landscape"),
                                           QPageLayout::Landscape);
    QVERIFY(landscape.startsWith("%PDF-"));
    QCOMPARE(pageCount(landscape), 1);
    QCOMPARE(paperSize(landscape), QSize(842, 595));

    Settings* settings = Settings::instance();
    if (!output.isEmpty()) {
        settings->exportTitle = false;
        settings->exportSeparator = Settings::ExportSeparator::Off;
        settings->exportPageNumbers = false;
        QVERIFY(!exportPdf(QPageSize::A4, 300, QStringLiteral("-compact")).isEmpty());
        settings->exportTitle = true;
        settings->exportSeparator = Settings::ExportSeparator::On;
        settings->exportPageNumbers = true;
    }

    // Long sessions go on to more pages.
    for (int index = 0; index < 60; ++index) {
        const QString expression = QStringLiteral("sqrt(%1)/(1+%1^2)").arg(index + 2);
        addCalculation(expression, {expression, QStringLiteral("= 1/3"), QStringLiteral("≈ 0.1")});
    }
    display.setSession(&session);
    settings->exportSingleLine = false;
    const int multilinePages = pageCount(exportPdf(QPageSize::A4, 300, QStringLiteral("-multiline")));
    QVERIFY(multilinePages > 1);
    settings->exportSingleLine = true;
    const int singleLinePages = pageCount(exportPdf(QPageSize::A4, 300, QStringLiteral("-single-line")));
    QVERIFY(singleLinePages > 0 && singleLinePages < multilinePages);
    // Landscape pages are shorter, so they hold fewer lines.
    const int landscapePages = pageCount(exportPdf(QPageSize::A4, 300, QStringLiteral("-single-line-landscape"),
                                                   QPageLayout::Landscape));
    QVERIFY(landscapePages > singleLinePages);

    // A closed device cannot take the document.
    QBuffer closed;
    QVERIFY(!display.exportPdf(&closed, QPageSize(QPageSize::A4), QPageLayout::Portrait, 300));
}

void TestDisplayUi::math_export_stacks_expression_lines()
{
    Evaluator evaluator;
    const QStringList lines = {QStringLiteral("1/2 ? half"), QStringLiteral("? skipped"), QString(),
                               QStringLiteral("x^2")};
    QCOMPARE(MathExport::expressionLatex(lines, evaluator),
             QStringLiteral("\\begin{gathered}\n\\frac{1}{2} \\\\\nx^{2}\n\\end{gathered}"));
    QCOMPARE(MathExport::expressionLatex({QStringLiteral("1/2 ? half")}, evaluator), QStringLiteral("\\frac{1}{2}"));
    QVERIFY(MathExport::expressionLatex({QStringLiteral("? only a note")}, evaluator).isEmpty());
    QVERIFY(MathExport::expressionMathMl({QStringLiteral("? only a note")}, evaluator).isEmpty());

    // One math element holds all lines, without the classes of the HTML export.
    const QString mathMl = MathExport::expressionMathMl(lines, evaluator);
    QXmlStreamReader reader(mathMl);
    QVERIFY(reader.readNextStartElement());
    QCOMPARE(reader.name(), QLatin1String("math"));
    QCOMPARE(reader.namespaceUri(), QStringLiteral("http://www.w3.org/1998/Math/MathML"));
    QCOMPARE(reader.attributes().value(QLatin1String("display")), QLatin1String("block"));
    int rows = 0;
    int fractions = 0;
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement())
            continue;
        QVERIFY(reader.name() != QLatin1String("math"));
        QVERIFY(!reader.attributes().hasAttribute(QLatin1String("class")));
        rows += reader.name() == QLatin1String("mtr");
        fractions += reader.name() == QLatin1String("mfrac");
    }
    QVERIFY2(!reader.hasError(), qPrintable(reader.errorString()));
    QCOMPARE(rows, 2);
    QCOMPARE(fractions, 1);
    QVERIFY(!mathMl.contains(QStringLiteral("half")));

    // Other characters become references, so a program that reads the text
    // with another encoding still gets the same symbols.
    const QString symbols = MathExport::expressionMathMl({QStringLiteral("2·π − x")}, evaluator);
    QVERIFY(std::all_of(symbols.cbegin(), symbols.cend(), [](QChar ch) { return ch.unicode() < 0x80; }));
    QVERIFY2(symbols.contains(QStringLiteral("<mi>&#x3C0;</mi>")), qPrintable(symbols));
    QStringList tokens;
    QXmlStreamReader symbolReader(symbols);
    while (!symbolReader.atEnd()) {
        symbolReader.readNext();
        if (symbolReader.isStartElement() && symbolReader.name() != QLatin1String("math")
            && symbolReader.name() != QLatin1String("mrow"))
            tokens.append(symbolReader.readElementText());
    }
    QVERIFY2(!symbolReader.hasError(), qPrintable(symbolReader.errorString()));
    QCOMPARE(tokens, QStringList({QStringLiteral("2"), QString(MathDsl::MulDotOp), QString(UnicodeChars::Pi),
                                  QString(MathDsl::SubOp), QStringLiteral("x")}));
}

void TestDisplayUi::zeta_and_eta_print_as_greek_letters()
{
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    // Plain MathML, as copied to other programs.
    const QString zeta = MathExport::expressionMathMl({QStringLiteral("zeta(2)")}, evaluator);
    QVERIFY2(zeta.contains(QStringLiteral("<mi>&#x3B6;</mi>")), qPrintable(zeta));
    QVERIFY2(!zeta.contains(QStringLiteral("zeta")), qPrintable(zeta));
    const QString eta = MathExport::expressionMathMl({QStringLiteral("eta(0.5)")}, evaluator);
    QVERIFY2(eta.contains(QStringLiteral("<mi>&#x3B7;</mi>")), qPrintable(eta));
    // A name that only starts like one of these functions keeps its letters.
    const QString zetas = MathExport::expressionLatex({QStringLiteral("zetas(2)")}, evaluator);
    QCOMPARE(zetas, QStringLiteral("\\operatorname{zetas}(2)"));

    // The HTML export colors the letter as a function name.
    Session session;
    HistoryEntry entry(QStringLiteral("zeta(2)"), Quantity(1));
    entry.setRenderedLines({QStringLiteral("zeta(2)"), QStringLiteral("= π²/6")});
    session.addHistoryEntry(entry);
    ResultDisplay display;
    display.setSession(&session);
    const QString html = display.exportMathMl(false);
    QVERIFY2(html.contains(QStringLiteral("<mi class=\"function\">ζ</mi>"))
                 || html.contains(QStringLiteral("<mi class=\"function\">&#x3B6;</mi>")),
             qPrintable(html));

    // The typeset preview and the PDF export draw one letter, not the name.
    QVERIFY(MathPreview::hasMathFont());
    const auto width = [&evaluator](const QString& line) {
        return MathPreview::Layout({line}, evaluator, QFont(), 32).size().width();
    };
    QVERIFY(width(QStringLiteral("zeta(2)")) < width(QStringLiteral("erf(2)")));
    QVERIFY(width(QStringLiteral("eta(2)")) < width(QStringLiteral("erf(2)")));
}

void TestDisplayUi::real_and_imag_print_as_re_and_im()
{
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    // Plain MathML, as copied to other programs. Function names ignore case,
    // and the aliases print the same.
    const auto checkMathMl = [&evaluator](const QString& input, const QString& name) {
        const QString mathMl = MathExport::expressionMathMl({input}, evaluator);
        return mathMl.contains(QStringLiteral("<mi mathvariant=\"normal\">%1</mi>").arg(name));
    };
    for (const QString& input : {QStringLiteral("real(z)"), QStringLiteral("REAL(z)"), QStringLiteral("re(z)")})
        QVERIFY2(checkMathMl(input, QStringLiteral("Re")), qPrintable(input));
    for (const QString& input : {QStringLiteral("imag(z)"), QStringLiteral("im(z)"), QStringLiteral("Im(z)")})
        QVERIFY2(checkMathMl(input, QStringLiteral("Im")), qPrintable(input));

    // The result display keeps the typed names, and the MathML export
    // shows them as Re and Im.
    MainWindow window;
    Editor* editor = window.findChild<Editor*>();
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(editor);
    QVERIFY(display && display->session());
    editor->setText(QStringLiteral("real(3+4i) + im(3+4i)"));
    QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));
    const QString displayed = QString(display->toPlainText()).remove(QLatin1Char(' '));
    QVERIFY2(displayed.contains(QStringLiteral("real(3+4i)+im(3+4i)")), qPrintable(displayed));
    const QString html = display->exportMathMl(false);
    for (const QString& name : {QStringLiteral("Re"), QStringLiteral("Im")}) {
        QVERIFY2(html.contains(QStringLiteral("<mi mathvariant=\"normal\" class=\"function\">%1</mi>").arg(name)),
                 qPrintable(html));
    }
    QVERIFY(!html.contains(QStringLiteral(">real<")) && !html.contains(QStringLiteral(">im<")));

    // The typeset preview and the PDF export draw the same names.
    QVERIFY(MathPreview::hasMathFont());
    const auto width = [&evaluator](const QString& line) {
        return MathPreview::Layout({line}, evaluator, QFont(), 32).size().width();
    };
    for (const QString& input : {QStringLiteral("real(2)"), QStringLiteral("re(2)")})
        QCOMPARE(width(input), width(QStringLiteral("Re(2)")));
    for (const QString& input : {QStringLiteral("IMAG(2)"), QStringLiteral("im(2)")})
        QCOMPARE(width(input), width(QStringLiteral("Im(2)")));
}

void TestDisplayUi::sums_and_products_are_displayed_and_exported()
{
    MainWindow window;
    Editor* editor = window.findChild<Editor*>();
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(editor);
    QVERIFY(display && display->session());
    const Session* session = display->session();
    const int index = session->historySize();

    for (const QString& input : {QStringLiteral("prod(1;4;n)"), QStringLiteral("sum({1;2;3})")}) {
        editor->setText(input);
        QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));
    }
    QCOMPARE(session->historySize(), index + 2);
    const QString displayed = QString(display->toPlainText()).remove(QLatin1Char(' '));
    QVERIFY2(displayed.contains(QStringLiteral("∏(1;4;n)")), qPrintable(displayed));
    QVERIFY2(displayed.contains(QStringLiteral("∑({1;2;3})")), qPrintable(displayed));
    QVERIFY(!displayed.contains(QStringLiteral("prod")) && !displayed.contains(QStringLiteral("sum")));

    // An indexed call puts its bounds on the large operator. Over a list, the
    // operator takes the list in parentheses, without a function application.
    const QString html = display->exportMathMl(false);
    const QRegularExpression indexed(QStringLiteral(R"(<munderover>\s*<mo>%1</mo>)").arg(UnicodeChars::Product));
    const QRegularExpression list(QStringLiteral(R"(<mo>%1</mo>\s*<mrow>\s*<mo class="delimiter")")
                                      .arg(UnicodeChars::Summation));
    QVERIFY2(html.contains(indexed), qPrintable(html));
    QVERIFY2(html.contains(list), qPrintable(html));
    QVERIFY(!html.contains(QStringLiteral(">prod<")) && !html.contains(QStringLiteral(">sum<")));
    QVERIFY(!html.contains(QString(UnicodeChars::FunctionApplication)));

    const auto exportSession = [](const QString& expression) {
        Session exported;
        exported.setName(QStringLiteral("Factors"));
        HistoryEntry entry(expression, Quantity(24));
        entry.setRenderedLines({expression, QStringLiteral("= 24")});
        exported.addHistoryEntry(entry);
        ResultDisplay exportDisplay;
        exportDisplay.setSession(&exported);
        return exportDisplay.exportMathMl(false);
    };
    QCOMPARE(exportSession(QStringLiteral("prod(1;4;n)")), exportSession(QStringLiteral("∏(1;4;n)")));
    QCOMPARE(exportSession(QStringLiteral("PROD({x;y})^2")), exportSession(QStringLiteral("∏({x;y})^2")));
    QCOMPARE(exportSession(QStringLiteral("sum({x;y})")), exportSession(QStringLiteral("∑({x;y})")));
    const QRegularExpression groupedPower(QStringLiteral(R"(<msup>\s*<mrow>\s*<mo class="delimiter")"));
    QVERIFY(exportSession(QStringLiteral("∏({x;y})^2")).contains(groupedPower));
}

void TestDisplayUi::symbolic_derivative_is_displayed_and_copied()
{
    MainWindow window;
    Editor* editor = window.findChild<Editor*>();
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(editor);
    QVERIFY(display);
    const Session* session = display->session();
    QVERIFY(session);
    const int historySize = session->historySize();

    editor->setText(QStringLiteral("diff(x^4)"));
    QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));
    QCOMPARE(session->historySize(), historySize + 1);
    const HistoryEntry& entry = session->historyEntryAtRef(historySize);
    const QString formula = QStringLiteral("4*x^3");
    QCOMPARE(entry.result().symbolicExpression(), formula);
    const QString formatted = Evaluator::formatInterpretedExpressionForDisplay(formula, session->evaluator());
    QVERIFY(display->toPlainText().contains(QStringLiteral("= ") + formatted));

    QVERIFY(QMetaObject::invokeMethod(&window, "copyResultToClipboard"));
    QCOMPARE(QApplication::clipboard()->text(), formula);
}

namespace {

QAction* prefixScalingAction(MainWindow& window)
{
    return window.findChild<QAction*>(QStringLiteral("AutoScaleUnitPrefixesAction"));
}

QAction* resultUnitsAction(MainWindow& window, char mode)
{
    const char* name = mode == Settings::ResultUnitsSi ? "ResultUnitsSiAction"
        : mode == Settings::ResultUnitsTyped ? "ResultUnitsTypedAction" : "ResultUnitsBothAction";
    return window.findChild<QAction*>(QString::fromLatin1(name));
}

bool evaluateInWindow(MainWindow& window, const QString& expression)
{
    Editor* editor = window.findChild<Editor*>();
    if (!editor)
        return false;
    editor->setText(expression);
    return QMetaObject::invokeMethod(&window, "evaluateEditorExpression");
}

QString unitText(const char* number, const char* unit)
{
    // The display text uses a plain space between a number and its unit.
    return QString::fromUtf8(number) + QLatin1Char(' ') + QString::fromUtf8(unit);
}

// A result line, so a match never comes from the expression line.
QString resultText(const char* number, const char* unit)
{
    return ResultLineFormatUtils::resultLinePrefix(MathDsl::Equals) + unitText(number, unit);
}

} // namespace

void TestDisplayUi::grouped_results_keep_their_number_base_data()
{
    QTest::addColumn<int>("numberFormat");
    QTest::addColumn<char>("resultFormat");
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QString>("expected");
    QTest::newRow("hex-input")
        << int(Settings::NumberFormatSIDot) << 'h'
        << QStringLiteral("0x111E1") << QStringLiteral("= 0x1 11E1");
    QTest::newRow("hex-result")
        << int(Settings::NumberFormatSIDot) << 'h'
        << QStringLiteral("9898989899") << QStringLiteral("= 0x2 4E06 994B");
    QTest::newRow("hex-comma-grouping")
        << int(Settings::NumberFormatThreeDigitCommaDot) << 'h'
        << QStringLiteral("0x24E0611E111E1") << QStringLiteral("= 0x2,4E06,11E1,11E1");
    QTest::newRow("hex-no-grouping")
        << int(Settings::NumberFormatNoGroupingDot) << 'h'
        << QStringLiteral("0x24E0611E111E1") << QStringLiteral("= 0x24E0611E111E1");
    QTest::newRow("decimal-scientific")
        << int(Settings::NumberFormatSIDot) << 'e'
        << QStringLiteral("9898989899") << QStringLiteral("= 9.898 989 899 × 10⁹");
    QTest::newRow("scientific-with-unit")
        << int(Settings::NumberFormatSIDot) << 'e'
        << QStringLiteral("500[mm] -> [mm]") << QStringLiteral("= 5 × 10² mm");
    QTest::newRow("engineering-with-zero-exponent")
        << int(Settings::NumberFormatSIDot) << 'n'
        << QStringLiteral("500[mm] -> [mm]") << QStringLiteral("= 500 mm");
}

void TestDisplayUi::grouped_results_keep_their_number_base()
{
    QFETCH(int, numberFormat);
    QFETCH(char, resultFormat);
    QFETCH(QString, expression);
    QFETCH(QString, expected);

    Settings* settings = Settings::instance();
    settings->numberFormatStyle = Settings::NumberFormatStyle(numberFormat);
    settings->applyNumberFormatStyle();
    settings->resultFormat = resultFormat;
    settings->resultPrecision = -1;

    MainWindow window;
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(display);
    QVERIFY(evaluateInWindow(window, expression));
    const auto lines = display->toPlainText().trimmed().split(QLatin1Char('\n'));
    QCOMPARE(lines.last(), expected);
}

void TestDisplayUi::digit_group_spacing_changes_space_widths_data()
{
    QTest::addColumn<bool>("inlineResults");
    QTest::addColumn<bool>("syntaxHighlighting");
    // The positions of the spaces between digit groups in each display line.
    QTest::addColumn<QVector<QList<int>>>("groupSpaces");
    const QVector<QList<int>> stacked{{1, 5, 13}, {3, 7, 15}, {5}};
    const QVector<QList<int>> inlined{{1, 5, 13, 23, 27, 35, 45}};
    QTest::newRow("stacked") << false << true << stacked;
    QTest::newRow("stacked-plain") << false << false << stacked;
    QTest::newRow("inline") << true << true << inlined;
    QTest::newRow("inline-plain") << true << false << inlined;
}

void TestDisplayUi::digit_group_spacing_changes_space_widths()
{
    QFETCH(bool, inlineResults);
    QFETCH(bool, syntaxHighlighting);
    QFETCH(QVector<QList<int>>, groupSpaces);
    Settings* settings = Settings::instance();
    settings->syntaxHighlighting = syntaxHighlighting;

    // Saved lines keep the number format that they were calculated with.
    Session session;
    HistoryEntry entry(QStringLiteral("1234567.1234 + 5 ? room 1 234"), Quantity(1));
    entry.setRenderedLines({QStringLiteral("1 234 567.123 4 + 5 ? room 1 234"),
                            QStringLiteral("= 1 234 572.123 4 m"),
                            QStringLiteral("\u2248 0x1 11E1")});
    session.addHistoryEntry(entry);
    ResultDisplay display;
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    // Pixels, not points, so the lines have the same width everywhere. A
    // window cannot be wider than the screen on Windows.
    font.setPixelSize(20);
    display.setFont(font);
    display.resize(1000, 300);
    display.setInlineResults(inlineResults);
    display.setSession(&session);
    display.show();
    const QString text = display.toPlainText();
    const qreal space = QFontMetricsF(font).horizontalAdvance(QStringLiteral(" "));

    // Only number formats with spaces change their width.
    const struct {
        Settings::NumberFormatStyle style;
        Settings::DigitGroupSpacing spacing;
        double factor;
    } cases[] = {
        {Settings::NumberFormatSIDot, Settings::DigitGroupSpacingSmall, 0.4},
        {Settings::NumberFormatThreeDigitCommaDot, Settings::DigitGroupSpacingSmall, 1},
        {Settings::NumberFormatThreeDigitSpaceDot, Settings::DigitGroupSpacingLarge, 1.2},
        {Settings::NumberFormatNoGroupingDot, Settings::DigitGroupSpacingLarge, 1},
        {Settings::NumberFormatThreeDigitSpaceComma, Settings::DigitGroupSpacingSmall, 0.4},
        {Settings::NumberFormatThreeDigitUnderscoreCommaFraction, Settings::DigitGroupSpacingSmall, 1},
        {Settings::NumberFormatSIComma, Settings::DigitGroupSpacingLarge, 1.2},
        {Settings::NumberFormatSIComma, Settings::DigitGroupSpacingMedium, 0.8}
    };
    for (const auto& [style, spacing, factor] : cases) {
        settings->numberFormatStyle = style;
        settings->applyNumberFormatStyle();
        settings->digitGroupSpacing = spacing;
        display.rehighlight();
        QCOMPARE(display.toPlainText(), text);
        for (int number = 0; number < groupSpaces.size(); ++number) {
            const QTextBlock block = display.document()->findBlockByNumber(number);
            display.document()->documentLayout()->blockBoundingRect(block);
            QCOMPARE(block.layout()->lineCount(), 1);
            const QTextLine line = block.layout()->lineAt(0);
            for (int pos = 0; pos < block.text().size(); ++pos) {
                if (block.text().at(pos) != QLatin1Char(' '))
                    continue;
                const qreal width = line.cursorToX(pos + 1) - line.cursorToX(pos);
                const qreal expected = groupSpaces.at(number).contains(pos) ? space * factor : space;
                QVERIFY2(qAbs(width - expected) <= 1,
                         qPrintable(QStringLiteral("Line %1, space %2: %3 instead of %4")
                                        .arg(number).arg(pos).arg(width).arg(expected)));
            }
        }
    }
}

void TestDisplayUi::history_keeps_saved_lines_when_prefix_scaling_changes()
{
    MainWindow window;
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QAction* scaling = prefixScalingAction(window);
    QVERIFY(display && display->session() && scaling);
    scaling->setChecked(true);
    const Session* session = display->session();
    const int first = session->historySize();

    // Real evaluations store their rendered lines.
    QVERIFY(evaluateInWindow(window, QStringLiteral("2000 W")));
    QVERIFY(evaluateInWindow(window, QStringLiteral("2000 W -> W")));
    QVERIFY(evaluateInWindow(window, QStringLiteral("0.5 km")));
    QVERIFY(evaluateInWindow(window, QStringLiteral("6*7")));
    QCOMPARE(session->historySize(), first + 4);
    QVERIFY(session->historyEntryAtRef(first).hasRenderedLines());
    const QStringList storedLines = session->historyEntryAtRef(first).renderedLines();
    const QString history = display->toPlainText();
    QVERIFY(history.contains(resultText("2", "kW")));
    QVERIFY(history.contains(resultText("500", "m")));

    // The history keeps the lines that it was saved with.
    scaling->setChecked(false);
    QCOMPARE(display->toPlainText(), history);
    QCOMPARE(session->historySize(), first + 4);
    QCOMPARE(session->historyEntryAtRef(first).renderedLines(), storedLines);
    QCOMPARE(session->historyEntryAtRef(first).result().unitName(), QStringLiteral("watt"));
    QCOMPARE(session->historyEntryAtRef(first).result().numericValue(), CNumber(2000));

    // A new result follows the new setting.
    QVERIFY(evaluateInWindow(window, QStringLiteral("3000 W")));
    QVERIFY(display->toPlainText().contains(resultText("3000", "W")));
    QVERIFY(display->toPlainText().contains(resultText("2", "kW")));
    scaling->setChecked(true);
}

void TestDisplayUi::prefix_scaling_setting_updates_every_window()
{
    MainWindow first;
    MainWindow second;
    ResultDisplay* firstDisplay = first.findChild<ResultDisplay*>();
    ResultDisplay* secondDisplay = second.findChild<ResultDisplay*>();
    QAction* scaling = prefixScalingAction(first);
    QVERIFY(firstDisplay && secondDisplay && scaling && prefixScalingAction(second));
    scaling->setChecked(true);

    QVERIFY(evaluateInWindow(first, QStringLiteral("3000 W")));
    QVERIFY(evaluateInWindow(second, QStringLiteral("4000 W")));
    QVERIFY(secondDisplay->toPlainText().contains(resultText("4", "kW")));

    scaling->setChecked(false);
    QVERIFY(prefixScalingAction(second)->isChecked() == false);
    QVERIFY(firstDisplay->toPlainText().contains(resultText("3", "kW")));
    QVERIFY(secondDisplay->toPlainText().contains(resultText("4", "kW")));
    QVERIFY(evaluateInWindow(second, QStringLiteral("5000 W")));
    QVERIFY(secondDisplay->toPlainText().contains(resultText("5000", "W")));
    scaling->setChecked(true);
}

void TestDisplayUi::saved_history_shows_its_saved_lines()
{
    MainWindow window;
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QAction* scaling = prefixScalingAction(window);
    QVERIFY(display && display->session() && scaling);
    scaling->setChecked(true);
    const Session* session = display->session();
    const int first = session->historySize();
    QVERIFY(evaluateInWindow(window, QStringLiteral("2000 W")));
    QVERIFY(evaluateInWindow(window, QStringLiteral("2000 W -> W")));

    QJsonObject saved;
    session->serialize(saved);

    // An older file has no explicit mark on its results. It shows its saved
    // lines too, and a conversion still keeps its unit.
    QJsonObject legacy = saved;
    QJsonArray history = legacy.value(QLatin1String(SessionJsonKeys::History)).toArray();
    for (qsizetype i = 0; i < history.size(); ++i) {
        QJsonObject entry = history.at(i).toObject();
        QJsonObject result = entry.value(QLatin1String(SessionJsonKeys::HistoryEntry::Result)).toObject();
        // Older files have none of these keys.
        for (const char* key : {"unit_explicit", "unit_origin", "typed_unit", "typed_unit_state"})
            result.remove(QLatin1String(key));
        entry[QLatin1String(SessionJsonKeys::HistoryEntry::Result)] = result;
        history[i] = entry;
    }
    legacy[QLatin1String(SessionJsonKeys::History)] = history;

    const QString explicitLine = ResultLineFormatUtils::resultLinePrefix(MathDsl::Equals)
        + unitText("2000", "W");
    for (const QJsonObject& file : {saved, legacy}) {
        Session restored;
        QVERIFY(restored.deSerialize(file, false));
        QCOMPARE(restored.historyEntryAtRef(first).renderedLines(),
                 session->historyEntryAtRef(first).renderedLines());
        MenuTestResultDisplay restoredDisplay;
        restoredDisplay.resize(640, 300);
        restoredDisplay.setSession(&restored);
        // The saved lines show whatever the current settings.
        for (const bool scaled : {true, false}) {
            setRuntimeAutoScaleUnitPrefixes(scaled);
            restoredDisplay.rerenderHistory();
            const QString plain = restoredDisplay.toPlainText();
            QVERIFY(plain.contains(resultText("2", "kW")));
            QVERIFY(plain.contains(explicitLine));
        }
        setRuntimeAutoScaleUnitPrefixes(true);
        // The conversion keeps its unit in both files.
        QCOMPARE(restored.historyEntryAtRef(first + 1).result().isUnitExplicit(), true);
    }
}

void TestDisplayUi::legacy_history_keeps_only_conversion_target_units()
{
    MainWindow window;
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QAction* scaling = prefixScalingAction(window);
    QVERIFY(display && display->session() && scaling);
    scaling->setChecked(true);
    const Session* session = display->session();
    const int first = session->historySize();

    // An older file has no explicit mark. A result keeps its unit only when
    // a conversion target in its expression names that unit; a conversion
    // somewhere else in the expression protects nothing.
    struct Case {
        const char* expression;
        bool keepsUnit;
    };
    const Case cases[] = {
        {"2000 W -> W", true},
        {"2 * (2000 W -> W)", true},
        {"(2000 W -> W) / 1 V", false},
        {"(1 km -> m)^2", false},
        {"1000000 m^2 -> m^2", true},
        {"3 m/s -> km/h", true},
        {"5 km + (2 m -> cm)", false},
    };
    const int caseCount = int(std::size(cases));
    for (const Case& test : cases)
        QVERIFY(evaluateInWindow(window, QString::fromUtf8(test.expression)));
    QCOMPARE(session->historySize(), first + caseCount);

    QJsonObject saved;
    session->serialize(saved);
    QJsonObject legacy = saved;
    QJsonArray history = legacy.value(QLatin1String(SessionJsonKeys::History)).toArray();
    const QLatin1String resultKey(SessionJsonKeys::HistoryEntry::Result);
    // An older version may have named the quotient A. The conversion to W
    // in its expression must not keep that unit.
    const int quotient = first + 2;
    for (qsizetype i = first; i < history.size(); ++i) {
        QJsonObject entry = history.at(i).toObject();
        QJsonObject result = entry.value(resultKey).toObject();
        // Older files have none of these keys.
        for (const char* key : {"unit_explicit", "unit_origin", "typed_unit", "typed_unit_state"})
            result.remove(QLatin1String(key));
        if (i == quotient) {
            result[QStringLiteral("unit_name")] = QStringLiteral("A");
            result[QStringLiteral("unit")] = QJsonObject{{QStringLiteral("value"), QStringLiteral("1")}};
        }
        entry[resultKey] = result;
        history[i] = entry;
    }
    legacy[QLatin1String(SessionJsonKeys::History)] = history;

    Session restored;
    QVERIFY(restored.deSerialize(legacy, false));
    for (int i = 0; i < caseCount; ++i) {
        const Quantity result = restored.historyEntryAtRef(first + i).result();
        QVERIFY2(result.hasUnit(), cases[i].expression);
        QVERIFY2(result.isUnitExplicit() == cases[i].keepsUnit, cases[i].expression);
        // Without the made-up unit, the guess agrees with what a new file
        // stores.
        if (first + i != quotient) {
            QVERIFY2(session->historyEntryAtRef(first + i).result().isUnitExplicit() == cases[i].keepsUnit,
                     cases[i].expression);
        }
    }

    // The history shows the saved lines, even for the made-up unit.
    MenuTestResultDisplay restoredDisplay;
    restoredDisplay.resize(640, 600);
    restoredDisplay.setSession(&restored);
    restoredDisplay.refresh();
    QCOMPARE(restoredDisplay.toPlainText(), display->toPlainText());
}

void TestDisplayUi::result_units_setting_changes_only_new_results()
{
    MainWindow first;
    MainWindow second;
    ResultDisplay* firstDisplay = first.findChild<ResultDisplay*>();
    ResultDisplay* secondDisplay = second.findChild<ResultDisplay*>();
    QVERIFY(firstDisplay && firstDisplay->session() && secondDisplay);
    QAction* si = resultUnitsAction(first, Settings::ResultUnitsSi);
    QAction* typed = resultUnitsAction(first, Settings::ResultUnitsTyped);
    QAction* both = resultUnitsAction(first, Settings::ResultUnitsBoth);
    QVERIFY(si && typed && both && prefixScalingAction(first));
    prefixScalingAction(first)->setChecked(true);
    si->trigger();
    QCOMPARE(Settings::instance()->resultUnits, char(Settings::ResultUnitsSi));
    QVERIFY(resultUnitsAction(second, Settings::ResultUnitsSi)->isChecked());

    const Session* session = firstDisplay->session();
    const int index = session->historySize();
    QVERIFY(evaluateInWindow(first, QStringLiteral("2 km * 3 m")));
    QVERIFY(evaluateInWindow(first, QStringLiteral("2000 W -> W")));
    QVERIFY(evaluateInWindow(second, QStringLiteral("5 minute")));
    QCOMPARE(session->historySize(), index + 2);
    const QStringList storedLines = session->historyEntryAtRef(index).renderedLines();
    const QString siText = firstDisplay->toPlainText();
    const QString secondText = secondDisplay->toPlainText();
    QVERIFY(siText.contains(resultText("6000", "m²")));
    QVERIFY(siText.contains(resultText("2000", "W")));
    QVERIFY(secondText.contains(resultText("300", "s")));

    // As typed changes new results in every window. The history keeps the
    // lines that it was saved with.
    typed->trigger();
    QVERIFY(resultUnitsAction(second, Settings::ResultUnitsTyped)->isChecked());
    QCOMPARE(firstDisplay->toPlainText(), siText);
    QCOMPARE(secondDisplay->toPlainText(), secondText);
    QCOMPARE(session->historyEntryAtRef(index).renderedLines(), storedLines);
    QVERIFY(evaluateInWindow(first, QStringLiteral("2 h * 3 min")));
    QVERIFY(evaluateInWindow(second, QStringLiteral("7 minute")));
    QVERIFY(firstDisplay->toPlainText().contains(resultText("6", "h·min")));
    QVERIFY(secondDisplay->toPlainText().contains(resultText("7", "min")));

    // A saved session shows its saved lines, whatever the setting.
    QJsonObject saved;
    session->serialize(saved);
    both->trigger();
    Session restored;
    QVERIFY(restored.deSerialize(saved, false));
    MenuTestResultDisplay restoredDisplay;
    restoredDisplay.resize(640, 600);
    restoredDisplay.setSession(&restored);
    restoredDisplay.refresh();
    const QString restoredText = restoredDisplay.toPlainText();
    QVERIFY(restoredText.contains(resultText("6000", "m²")));
    QVERIFY(restoredText.contains(resultText("6", "h·min")));
    si->trigger();
    restoredDisplay.rerenderHistory();
    QCOMPARE(restoredDisplay.toPlainText(), restoredText);

    both->trigger();
    QCOMPARE(Settings::instance()->resultUnits, char(Settings::ResultUnitsBoth));
}

void TestDisplayUi::both_result_units_add_si_line()
{
    MainWindow window;
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(display && display->session() && prefixScalingAction(window));
    prefixScalingAction(window)->setChecked(true);
    QAction* typed = resultUnitsAction(window, Settings::ResultUnitsTyped);
    QAction* both = resultUnitsAction(window, Settings::ResultUnitsBoth);
    QVERIFY(typed && both);
    both->trigger();
    display->setInlineResults(false);

    const Session* session = display->session();
    const int index = session->historySize();
    QVERIFY(evaluateInWindow(window, QStringLiteral("5 minute")));
    QVERIFY(evaluateInWindow(window, QStringLiteral("2000 W -> W")));
    QCOMPARE(session->historySize(), index + 2);

    // The SI form follows the typed result on a line of its own; an
    // explicit target has only its own line.
    const QStringList blocks = display->toPlainText().split(QLatin1Char('\n'));
    const qsizetype typedLine = blocks.indexOf(resultText("5", "min"));
    QVERIFY(typedLine >= 0);
    QCOMPARE(blocks.value(typedLine + 1), resultText("300", "s"));
    const qsizetype explicitLine = blocks.indexOf(resultText("2000", "W"));
    QVERIFY(explicitLine >= 0);
    QVERIFY(!blocks.value(explicitLine + 1).startsWith(ResultLineFormatUtils::resultLinePrefix(MathDsl::Equals)));
    // Saved lines keep both, so a reloaded session needs no new rendering.
    const QStringList stored = session->historyEntryAtRef(index).renderedLines();
    QVERIFY(std::any_of(stored.cbegin(), stored.cend(), [](const QString& line) {
        return line.startsWith(ResultLineFormatUtils::resultLinePrefix(MathDsl::Equals) + QStringLiteral("300"));
    }));

    // The inline layout shows both on the calculation's row.
    display->setInlineResults(true);
    const QStringList rows = display->toPlainText().split(QLatin1Char('\n'));
    bool inlineRow = false;
    for (const QString& row : rows)
        inlineRow |= row.contains(resultText("5", "min")) && row.contains(resultText("300", "s"));
    QVERIFY(inlineRow);
    display->setInlineResults(false);

    // Copying a result copies the typed form, and exports show both forms.
    QVERIFY(QMetaObject::invokeMethod(&window, "copyResultToClipboard"));
    QCOMPARE(QApplication::clipboard()->text(), NumberFormatter::format(session->historyEntryAtRef(index + 1).result()));
    QVERIFY(display->exportLatex().contains(QStringLiteral("300")));
    // Exports and the history keep the saved lines after the setting changes.
    typed->trigger();
    QVERIFY(display->exportLatex().contains(QStringLiteral("300")));
    QVERIFY(display->toPlainText().contains(resultText("300", "s")));
    both->trigger();
}

void TestDisplayUi::history_shows_power_units_in_every_mode()
{
    MainWindow window;
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QAction* scaling = prefixScalingAction(window);
    QVERIFY(display && display->session() && scaling);
    Settings::instance()->skipClearSessionConfirmation = true;

    // Wh, VA, Ah and var keep their families in every result unit mode, with
    // or without automatic prefixes.
    for (const char mode : {char(Settings::ResultUnitsSi), char(Settings::ResultUnitsTyped),
                            char(Settings::ResultUnitsBoth)}) {
        resultUnitsAction(window, mode)->trigger();
        for (const bool scaled : {true, false}) {
            scaling->setChecked(scaled);
            QVERIFY(QMetaObject::invokeMethod(&window, "clearHistory"));
            QVERIFY(display->session()->historyIsEmpty());
            QVERIFY(evaluateInWindow(window, QStringLiteral("12 W * 2 h")));
            QVERIFY(evaluateInWindow(window, QStringLiteral("1000 VA")));
            QVERIFY(evaluateInWindow(window, QStringLiteral("2500 mAh")));
            QVERIFY(evaluateInWindow(window, QStringLiteral("1 var -> W")));
            const QString text = display->toPlainText();
            QVERIFY(text.contains(resultText("24", "Wh")));
            QVERIFY(text.contains(scaled ? resultText("1", "kVA") : resultText("1000", "VA")));
            QVERIFY(text.contains(scaled ? resultText("2.5", "Ah") : resultText("2500", "mAh")));
            QVERIFY(text.contains(resultText("1", "W")));
            QVERIFY(!text.contains(resultText("1000", "W")));
        }
    }
    scaling->setChecked(true);
    resultUnitsAction(window, Settings::ResultUnitsBoth)->trigger();
}

namespace {

QAction* keyBindingAction(MainWindow& window, const char* id)
{
    for (QAction* action : window.findChildren<QAction*>()) {
        if (action->property("keyBindingId").toString() == QLatin1String(id))
            return action;
    }
    return nullptr;
}

QString numberLine(const char* number)
{
    return ResultLineFormatUtils::resultLinePrefix(MathDsl::Equals) + QString::fromUtf8(number);
}

QString approximateLine(const char* number)
{
    return ResultLineFormatUtils::resultLinePrefix(MathDsl::Approximate) + QString::fromUtf8(number);
}

} // namespace

void TestDisplayUi::rounding_notation_and_trailing_zeroes_change_only_new_results()
{
    Settings* settings = Settings::instance();
    settings->resultFormat = 'f';
    settings->resultPrecision = 2;
    settings->multipleResultLinesEnabled = false;
    settings->simplifyResultExpressions = false;
    MainWindow first;
    MainWindow second;
    ResultDisplay* display = first.findChild<ResultDisplay*>();
    ResultDisplay* secondDisplay = second.findChild<ResultDisplay*>();
    QAction* halfAway = keyBindingAction(first, "settingsResultRoundingHalfAwayFromZero");
    QAction* towardZero = keyBindingAction(first, "settingsResultRoundingTowardZero");
    QAction* superscript = keyBindingAction(first, "settingsUnitNegativeExponentSuperscript");
    QAction* fraction = keyBindingAction(first, "settingsUnitNegativeExponentFraction");
    QAction* trailing = first.findChild<QAction*>(QStringLiteral("RemoveTrailingZeroesAction"));
    QVERIFY(display && display->session() && secondDisplay);
    QVERIFY(halfAway && towardZero && superscript && fraction && trailing);
    QVERIFY(prefixScalingAction(first));
    prefixScalingAction(first)->setChecked(true);
    halfAway->trigger();
    superscript->trigger();
    trailing->setChecked(false);
    QCOMPARE(settings->removeTrailingZeroes, false);

    const Session* session = display->session();
    const int index = session->historySize();
    QVERIFY(evaluateInWindow(first, QStringLiteral("2.345")));
    QVERIFY(evaluateInWindow(first, QStringLiteral("3 m / 2 s")));
    QVERIFY(evaluateInWindow(first, QStringLiteral("7")));
    QVERIFY(evaluateInWindow(second, QStringLiteral("0.125")));
    QCOMPARE(session->historySize(), index + 3);
    const QStringList storedLines = session->historyEntryAtRef(index).renderedLines();
    const QString history = display->toPlainText();
    const QString secondHistory = secondDisplay->toPlainText();
    QVERIFY(history.contains(approximateLine("2.35")));
    QVERIFY(history.contains(resultText("1.50", "m·s⁻¹")));
    QVERIFY(history.contains(numberLine("7.00")));
    QVERIFY(secondHistory.contains(approximateLine("0.13")));

    // Changing the settings keeps the history as saved, in every window.
    towardZero->trigger();
    fraction->trigger();
    trailing->setChecked(true);
    QVERIFY(second.findChild<QAction*>(QStringLiteral("RemoveTrailingZeroesAction"))->isChecked());
    QCOMPARE(display->toPlainText(), history);
    QCOMPARE(secondDisplay->toPlainText(), secondHistory);
    QCOMPARE(session->historySize(), index + 3);
    QCOMPARE(session->historyEntryAtRef(index).renderedLines(), storedLines);

    // New results follow the new settings.
    QVERIFY(evaluateInWindow(first, QStringLiteral("-2.345")));
    QVERIFY(evaluateInWindow(first, QStringLiteral("3 m / 4 s")));
    QVERIFY(evaluateInWindow(first, QStringLiteral("8")));
    QVERIFY(evaluateInWindow(second, QStringLiteral("0.375")));
    const QString text = display->toPlainText();
    QVERIFY(text.contains(approximateLine("−2.34")));
    QVERIFY(text.contains(resultText("0.75", "m/s")));
    QVERIFY(text.contains(numberLine("8")));
    QVERIFY(!text.contains(numberLine("8.00")));
    QVERIFY(text.contains(numberLine("7.00")));
    QVERIFY(secondDisplay->toPlainText().contains(approximateLine("0.37")));

    // A saved session shows its saved lines, whatever the settings.
    QJsonObject saved;
    session->serialize(saved);
    halfAway->trigger();
    superscript->trigger();
    trailing->setChecked(false);
    Session restored;
    QVERIFY(restored.deSerialize(saved, false));
    MenuTestResultDisplay restoredDisplay;
    restoredDisplay.resize(640, 600);
    restoredDisplay.setSession(&restored);
    restoredDisplay.refresh();
    const QString restoredText = restoredDisplay.toPlainText();
    QVERIFY(restoredText.contains(approximateLine("2.35")));
    QVERIFY(restoredText.contains(approximateLine("−2.34")));
    QVERIFY(restoredText.contains(resultText("1.50", "m·s⁻¹")));
    QVERIFY(restoredText.contains(resultText("0.75", "m/s")));
    QVERIFY(restoredText.contains(numberLine("8")));
    towardZero->trigger();
    restoredDisplay.rerenderHistory();
    QCOMPARE(restoredDisplay.toPlainText(), restoredText);

    halfAway->trigger();
}

void TestDisplayUi::simplify_expressions_setting_changes_only_new_results()
{
    Settings* settings = Settings::instance();
    settings->resultFormat = 'f';
    settings->resultPrecision = 2;
    settings->multipleResultLinesEnabled = false;
    MainWindow first;
    MainWindow second;
    ResultDisplay* display = first.findChild<ResultDisplay*>();
    ResultDisplay* secondDisplay = second.findChild<ResultDisplay*>();
    QAction* simplify = keyBindingAction(first, "settingsBehaviorSimplifyResultExpressions");
    QAction* secondSimplify = keyBindingAction(second, "settingsBehaviorSimplifyResultExpressions");
    QVERIFY(display && display->session() && secondDisplay && simplify && secondSimplify);
    simplify->setChecked(true);
    QVERIFY(settings->simplifyResultExpressions);

    const auto shown = [](const ResultDisplay* view) {
        return view->toPlainText().replace(QChar(0x00a0), QLatin1Char(' '))
            .replace(QChar(0x202f), QLatin1Char(' '));
    };
    const Session* session = display->session();
    const int index = session->historySize();
    QVERIFY(evaluateInWindow(first, QStringLiteral("y = 5")));
    QVERIFY(evaluateInWindow(first, QStringLiteral("3*y - 1/2 - y")));
    QVERIFY(evaluateInWindow(second, QStringLiteral("z = 4")));
    QVERIFY(evaluateInWindow(second, QStringLiteral("z + z - 1/2")));
    QCOMPARE(session->historySize(), index + 2);
    const QStringList storedLines = session->historyEntryAtRef(index + 1).renderedLines();
    const QString history = display->toPlainText();
    const QString secondHistory = secondDisplay->toPlainText();
    QVERIFY2(shown(display).contains(QStringLiteral("y − 0.5")), qPrintable(shown(display)));
    QVERIFY2(shown(secondDisplay).contains(QStringLiteral("z − 0.5")), qPrintable(shown(secondDisplay)));

    // Turning it off keeps the saved simplified lines, in every window.
    simplify->setChecked(false);
    QVERIFY(!settings->simplifyResultExpressions);
    QVERIFY(!secondSimplify->isChecked());
    QCOMPARE(display->toPlainText(), history);
    QCOMPARE(secondDisplay->toPlainText(), secondHistory);
    QCOMPARE(session->historyEntryAtRef(index + 1).renderedLines(), storedLines);

    // A new result has no simplified line, and keeps none when it is turned
    // on again.
    QVERIFY(evaluateInWindow(first, QStringLiteral("4*y - 1/4 - 2*y")));
    QVERIFY(!shown(display).contains(QStringLiteral("y − 0.25")));
    const QString withoutSimplified = display->toPlainText();
    secondSimplify->setChecked(true);
    QVERIFY(settings->simplifyResultExpressions);
    QVERIFY(simplify->isChecked());
    QCOMPARE(display->toPlainText(), withoutSimplified);
    QVERIFY(evaluateInWindow(first, QStringLiteral("6*y - 1/8 - 3*y")));
    QVERIFY2(shown(display).contains(QStringLiteral("y − 0.125")), qPrintable(shown(display)));
}

void TestDisplayUi::result_lines_group_negative_terms_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<bool>("simplify");
    QTest::addColumn<QStringList>("expected");

    QTest::newRow("subtract-negative") << QStringLiteral("3--6") << true
        << QStringList{QStringLiteral("3 − (−6)"), QStringLiteral("= 3 + 6"), QStringLiteral("= 9")};
    QTest::newRow("add-negative") << QStringLiteral("3+-6") << true
        << QStringList{QStringLiteral("3 + (−6)"), QStringLiteral("= 3 − 6"), QStringLiteral("= −3")};
    QTest::newRow("simplification-off") << QStringLiteral("3--6") << false
        << QStringList{QStringLiteral("3 − (−6)"), QStringLiteral("= 9")};
    QTest::newRow("celsius-difference") << QStringLiteral("5ºC--3ºC") << true
        << QStringList{QStringLiteral("5 °C − (−3 °C)"), QStringLiteral("= 8 K")};
    QTest::newRow("fahrenheit-difference") << QStringLiteral("23 °F − −13 °F") << true
        << QStringList{QStringLiteral("23 °F − (−13 °F)"), QStringLiteral("= 20 K")};
}

void TestDisplayUi::result_lines_group_negative_terms()
{
    QFETCH(QString, expression);
    QFETCH(bool, simplify);
    QFETCH(QStringList, expected);

    Settings* settings = Settings::instance();
    settings->resultFormat = 'g';
    settings->multipleResultLinesEnabled = false;
    settings->simplifyResultExpressions = simplify;
    MainWindow window;
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(display && display->session());

    const int historyIndex = display->session()->historySize();
    QVERIFY(evaluateInWindow(window, expression));
    QCOMPARE(display->session()->historySize(), historyIndex + 1);
    QCOMPARE(display->toPlainText().trimmed(), expected.join(QLatin1Char('\n')));
}

void TestDisplayUi::power_grouping_survives_history_sessions_and_exports()
{
    Settings* settings = Settings::instance();
    settings->simplifyResultExpressions = false;
    settings->multipleResultLinesEnabled = false;
    MainWindow window;
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QAction* scaling = prefixScalingAction(window);
    QVERIFY(display && display->session() && scaling);
    scaling->setChecked(true);
    resultUnitsAction(window, Settings::ResultUnitsSi)->trigger();
    for (const char* variable : PowerGroupingCases::variables)
        QVERIFY(evaluateInWindow(window, QString::fromUtf8(variable)));
    QStringList calculations;
    for (const auto& item : PowerGroupingCases::displayCases) {
        QVERIFY(evaluateInWindow(window, QString::fromUtf8(item.input)));
        calculations.append(QString::fromUtf8(item.expression) + QLatin1Char('\n')
                            + QString::fromUtf8(item.result));
    }
    const QString text = display->toPlainText();
    for (const QString& calculation : std::as_const(calculations))
        QVERIFY2(text.contains(calculation), qPrintable(calculation));

    // A saved session shows the same history when it is loaded again.
    const Session* session = display->session();
    QJsonObject saved;
    session->serialize(saved);
    Session restored;
    QVERIFY(restored.deSerialize(saved, false));
    QCOMPARE(restored.historySize(), session->historySize());
    for (int i = 0; i < session->historySize(); ++i) {
        QCOMPARE(restored.historyEntryAtRef(i).interpretedExpr(), session->historyEntryAtRef(i).interpretedExpr());
        QCOMPARE(restored.historyEntryAtRef(i).renderedLines(), session->historyEntryAtRef(i).renderedLines());
    }
    ResultDisplay restoredDisplay;
    restoredDisplay.setSession(&restored);
    QCOMPARE(restoredDisplay.toPlainText(), text);

    // Calculated again from the typed expressions, without saved lines, the
    // history is formatted from the new interpreted expressions.
    Session replayed;
    QVERIFY(replayed.replayHistory(restored.historyToList(), 0).success);
    ResultDisplay replayedDisplay;
    replayedDisplay.setSession(&replayed);
    QCOMPARE(replayedDisplay.toPlainText(), text);

    // Session exports typeset the same grouping.
    const QString latex = restoredDisplay.exportLatex();
    for (const char* formula : {
             R"(2\,[\mathrm{kVA}^{2}] / 1\,[\mathrm{kVA}] = 2\,\mathrm{kVA})",
             R"((2\,[\mathrm{kVA}])^{2} / 1\,[\mathrm{kVA}] = 4\,\mathrm{kVA})",
             R"((2\,[\mathrm{kVA}])^{-1} = 0.5\,\mathrm{kVA}^{-1})",
             R"((4\,[\mathrm{m}])^{2} = 16\,\mathrm{m}^{2})",
             R"((2\,[\mathrm{cm}])^{3} = 8\,\mathrm{cm}^{3})",
             R"((4\,[\mathrm{m}])^{\frac{1}{2}} = 2\,\mathrm{m}^{\frac{1}{2}})",
             R"(-(2\,[\mathrm{m}])^{2} = -4\,\mathrm{m}^{2})",
         }) {
        QVERIFY2(latex.contains(QString::fromUtf8(formula)), formula);
    }
    QVERIFY(!latex.contains(QStringLiteral(R"(2\,[\mathrm{kVA}^{2}] / 1\,[\mathrm{kVA}] = 4)")));

    // In MathML a grouped power base, such as (2 kVA) in (2 kVA)², is a
    // fenced row. Every group that a power follows in the history has one.
    int expectedGroupedPowers = 0;
    for (const auto& item : PowerGroupingCases::displayCases) {
        const QString expression = QString::fromUtf8(item.expression);
        for (int i = expression.indexOf(MathDsl::GroupEnd); i >= 0 && i + 1 < expression.size();
             i = expression.indexOf(MathDsl::GroupEnd, i + 1)) {
            const QChar next = expression.at(i + 1);
            if (next == MathDsl::PowOp || next == MathDsl::PowNeg || MathDsl::isSuperscriptDigit(next))
                ++expectedGroupedPowers;
        }
    }
    const QString mathMl = restoredDisplay.exportMathMl(false);
    QXmlStreamReader reader(mathMl);
    int groupedPowers = 0;
    // Qt 6.4 reports an error for a search for an element past the end.
    while (!reader.atEnd()) {
        if (reader.readNext() == QXmlStreamReader::StartElement && reader.name() == QLatin1String("msup")
            && reader.readNextStartElement() && reader.name() == QLatin1String("mrow")
            && reader.readNextStartElement() && reader.name() == QLatin1String("mo")
            && reader.readElementText() == QLatin1String("(")) {
            ++groupedPowers;
        }
    }
    QVERIFY2(!reader.hasError(), qPrintable(reader.errorString()));
    QCOMPARE(groupedPowers, expectedGroupedPowers);
}

void TestDisplayUi::numerical_integral_is_marked_and_copied()
{
    MainWindow window;
    Editor* editor = window.findChild<Editor*>();
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(editor);
    QVERIFY(display && display->session());
    const Session* session = display->session();
    const int index = session->historySize();

    editor->setText(QStringLiteral("integrate(exp(-x^4)*[m]; 0; 1)"));
    QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));
    QCOMPARE(session->historySize(), index + 1);
    const Quantity result = session->historyEntryAtRef(index).result();
    QVERIFY(result.isApproximate());
    const QString prefix = ResultLineFormatUtils::resultLinePrefix(MathDsl::Approximate);
    QVERIFY(display->toPlainText().contains(prefix));

    QVERIFY(QMetaObject::invokeMethod(&window, "copyResultToClipboard"));
    QCOMPARE(QApplication::clipboard()->text(), NumberFormatter::format(result));

    QJsonObject saved;
    session->serialize(saved);
    Session restored;
    QVERIFY(restored.deSerialize(saved, false));
    QVERIFY(restored.historyEntryAtRef(index).result().isApproximate());
    restored.addHistoryEntry(HistoryEntry(QStringLiteral("6*7"), Quantity(42)));
    MenuTestResultDisplay history;
    history.setHoverHighlightEnabled(true);
    history.resize(640, 300);
    history.setSession(&restored);
    history.show();
    QVERIFY(QTest::qWaitForWindowExposed(&history));

    QTextBlock approximateRow;
    for (QTextBlock block = history.document()->firstBlock(); block.isValid(); block = block.next()) {
        if (block.text().startsWith(prefix))
            approximateRow = block;
    }
    QVERIFY(approximateRow.isValid());
    QVERIFY(!approximateRow.text().contains(MathDsl::UnitStart));
    QTextCursor cursor(approximateRow);
    cursor.movePosition(QTextCursor::NextCharacter);
    history.setTextCursor(cursor);
    history.ensureCursorVisible();
    const QPoint point = history.cursorRect(cursor).center();
    QVERIFY(history.viewport()->rect().contains(point));

    const QSet<int> calculationBlocks{approximateRow.previous().blockNumber(), approximateRow.blockNumber()};
    const auto highlightedBlocks = [&history]() {
        QSet<int> blocks;
        for (const auto& selection : history.extraSelections()) {
            if (selection.format.boolProperty(QTextFormat::FullWidthSelection))
                blocks.insert(selection.cursor.blockNumber());
        }
        return blocks;
    };
    QTest::mouseMove(history.windowHandle(), history.viewport()->mapTo(&history, QPoint(1, 1)));
    QTest::mouseMove(history.windowHandle(), history.viewport()->mapTo(&history, point));
    QTRY_COMPARE(highlightedBlocks(), calculationBlocks);
    history.clearHoverFeedback();
    history.setEditingHistoryIndex(index);
    QCOMPARE(highlightedBlocks(), calculationBlocks);
    history.setEditingHistoryIndex(-1);

    QScopedPointer<QMenu> menu(history.createContextMenu(point));
    QMenu* copyMenu = directSubmenuWithTitle(menu.data(), QStringLiteral("Copy"));
    QVERIFY(copyMenu);
    QAction* copyResult = directMenuActionWithText(copyMenu, QStringLiteral("Result"));
    QAction* copyCalculation = directMenuActionWithText(copyMenu, QStringLiteral("Calculation"));
    QAction* copySingleLine = directMenuActionWithText(copyMenu, QStringLiteral("Calculation as Single Line"));
    QVERIFY(copyResult && copyCalculation && copySingleLine);
    copyResult->trigger();
    const QString copiedResult = QApplication::clipboard()->text();
    QVERIFY(copiedResult.contains(MathDsl::UnitStart));
    QVERIFY(!copiedResult.contains(MathDsl::Approximate));
    QSignalSpy selected(&history, &ResultDisplay::expressionSelected);
    QTest::mouseDClick(history.viewport(), Qt::LeftButton, Qt::NoModifier, point);
    QCOMPARE(selected.size(), 1);
    QCOMPARE(selected.at(0).at(0).toString(), copiedResult);

    for (QAction* copy : {copyCalculation, copySingleLine}) {
        copy->trigger();
        QVERIFY(QApplication::clipboard()->text().contains(prefix));
        editor->clear();
        editor->paste();
        QCOMPARE(session->historySize(), index + 1);
        QVERIFY(editor->text().startsWith(QStringLiteral("integrate(")));
        QVERIFY(!editor->text().contains(MathDsl::Approximate));
    }

    // A copied numeric row can also be pasted on its own.
    QApplication::clipboard()->setText(prefix + QStringLiteral("0.75"));
    editor->clear();
    editor->paste();
    QCOMPARE(editor->text(), QStringLiteral("0.75"));

    const QString comment = QStringLiteral("2 ? estimate ") + prefix + QStringLiteral("3");
    QApplication::clipboard()->setText(comment);
    editor->clear();
    editor->paste();
    QCOMPARE(editor->text(), comment);

    editor->setText(QStringLiteral("integrate(exp(-x); 0; inf)"));
    QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));
    QCOMPARE(session->historySize(), index + 2);
    QCOMPARE(session->historyEntryAtRef(index + 1).result(), Quantity(1));
}

void TestDisplayUi::infinite_bounds_display_follows_input_adjustments_data()
{
    QTest::addColumn<bool>("adjustments");
    QTest::newRow("on") << true;
    QTest::newRow("off") << false;
}

void TestDisplayUi::infinite_bounds_display_follows_input_adjustments()
{
    QFETCH(bool, adjustments);
    Settings::instance()->automaticInputAdjustments = adjustments;
    MainWindow window;
    Editor* editor = window.findChild<Editor*>();
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(editor);
    QVERIFY(display && display->session());
    const Session* session = display->session();
    const auto verifyCalculation = [&](const QString& input, const Quantity& result, bool showInfinity) {
        const int index = session->historySize();
        const qsizetype previousDisplayLength = display->toPlainText().size();
        editor->setText(input);
        const QString entered = editor->text();
        QVERIFY(!entered.contains(UnicodeChars::Infinity));
        QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));
        QCOMPARE(session->historySize(), index + 1);
        const HistoryEntry& entry = session->historyEntryAtRef(index);
        QCOMPARE(entry.expr(), entered);
        QCOMPARE(entry.result(), result);
        QVERIFY(entry.hasRenderedLines());
        const QString expression = display->toPlainText().mid(previousDisplayLength).trimmed()
            .section(QLatin1Char('\n'), 0, 0);
        QCOMPARE(expression.contains(UnicodeChars::Infinity), showInfinity);
        if (showInfinity && input.contains(QStringLiteral("-INF"))) {
            const QString beforeInfinity = expression.left(expression.indexOf(UnicodeChars::Infinity)).trimmed();
            QVERIFY(!beforeInfinity.isEmpty());
            QVERIFY(MathDsl::isSubtractionOperatorAlias(beforeInfinity.back()));
        }
        if (input.contains(MathDsl::CommentSep))
            QVERIFY(expression.endsWith(QStringLiteral("? inf")));
    };

    verifyCalculation(QStringLiteral("integrate(exp(-x); 0; inf) ? inf"), Quantity(1), adjustments);
    verifyCalculation(QStringLiteral("integrate(exp(x); x; -INF; 0)"), Quantity(1), adjustments);
    verifyCalculation(QStringLiteral("sum(-INF; inf; 0.5^abs(n))"), Quantity(3), adjustments);
    verifyCalculation(QStringLiteral("inf=2"), Quantity(2), false);
    verifyCalculation(QStringLiteral("integrate(x; 0; inf)"), Quantity(2), false);
    verifyCalculation(QStringLiteral("sum(1; inf; n)"), Quantity(3), false);
}

void TestDisplayUi::result_markers_follow_displayed_precision()
{
    Settings* settings = Settings::instance();
    settings->resultFormat = 'g';
    settings->resultPrecision = 20;
    settings->multipleResultLinesEnabled = false;
    settings->removeTrailingZeroes = true;
    MainWindow window;
    Editor* editor = window.findChild<Editor*>();
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(editor);
    QVERIFY(display && display->session());

    const auto verify = [&](const QString& input, const QStringList& expected) {
        const int count = display->session()->historySize();
        const qsizetype previousLength = display->toPlainText().size();
        editor->setText(input);
        QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));
        QCOMPARE(display->session()->historySize(), count + 1);
        QStringList lines = display->toPlainText().mid(previousLength).trimmed()
            .split(QLatin1Char('\n')).mid(1);
        for (QString& line : lines)
            line = line.simplified();
        QCOMPARE(lines, expected);
    };
    const QString approximate = ResultLineFormatUtils::resultLinePrefix(MathDsl::Approximate);

    verify(QStringLiteral("prod(-inf;0;exp(2^n))"),
           {QStringLiteral("= e²"), approximate + QStringLiteral("7.38905609893065022723")});
    verify(QStringLiteral("∏(3;∞;1-1/n²)"),
           {QStringLiteral("= 2 / 3"), approximate + QStringLiteral("0.66666666666666666667")});
    verify(QStringLiteral("prod(1;inf;4*n^2/(4*n^2-1))"),
           {QStringLiteral("= π / 2"), approximate + QStringLiteral("1.57079632679489661923")});
    verify(QStringLiteral("prod(2;inf;1-1/n²)"),
           {QStringLiteral("= 0.5"), QStringLiteral("= 1 / 2")});
    verify(QStringLiteral("sum(1;3;n)/7"),
           {QStringLiteral("= 6 / 7"), approximate + QStringLiteral("0.85714285714285714286")});
    verify(QStringLiteral("sum(1;3;n/2)"), {QStringLiteral("= 3")});
    verify(QStringLiteral("rule3(3.3;7.2;5)"), {approximate + QStringLiteral("10.90909090909090909091")});
    verify(QStringLiteral("area_circle(1)"),
           {QStringLiteral("= π"), approximate + QStringLiteral("3.14159265358979323846")});
    verify(QStringLiteral("sqrt(2)"), {approximate + QStringLiteral("1.4142135623730950488")});
    verify(QStringLiteral("sqrt(4)"), {QStringLiteral("= 2")});

    settings->resultPrecision = 1;
    verify(QStringLiteral("prod(1;2;0.5)"), {QStringLiteral("= 1 / 4"), approximate + QStringLiteral("0.3")});

    settings->resultFormat = 'r';
    verify(QStringLiteral("prod(-inf;0;exp(2^n))"), {QStringLiteral("= e²")});
    verify(QStringLiteral("rule3(3.3;7.2;5)"), {QStringLiteral("= 120 / 11")});

    settings->resultFormat = 'f';
    settings->multipleResultLinesEnabled = true;
    settings->secondaryResultEnabled = true;
    settings->alternativeResultFormat = 'f';
    settings->secondaryResultPrecision = 2;
    verify(QStringLiteral("average({0.5;0})"), {QStringLiteral("= 0.25"), approximate + QStringLiteral("0.3")});
}

void TestDisplayUi::integration_history_updates_infinity_display()
{
    Settings::instance()->automaticInputAdjustments = false;
    MainWindow window(false);
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(display && display->session());
    Editor* editor = editorForDisplay(display);
    QVERIFY(editor);
    QAction* adjustments = window.findChild<QAction*>(QStringLiteral("AutomaticInputAdjustmentsAction"));
    QVERIFY(adjustments);
    const Session* session = display->session();
    const QString upper = QStringLiteral("integrate(exp(-x); 0; inf) ? inf");
    const QString lower = QStringLiteral("integrate(exp(x); x; -INFINITY; 0)");
    const QString finite = QStringLiteral("integrate(x; 0; inf)");
    const QStringList inputs{upper, lower, QStringLiteral("inf=2"), finite};
    for (const QString& input : inputs) {
        editor->setText(input);
        QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));
    }
    QCOMPARE(session->historySize(), inputs.size());
    const QString originalDisplay = display->toPlainText();
    QVERIFY(!originalDisplay.contains(UnicodeChars::Infinity));

    adjustments->setChecked(true);
    const QString adjustedDisplay = display->toPlainText();
    QCOMPARE(adjustedDisplay.count(UnicodeChars::Infinity), 2);
    QVERIFY(adjustedDisplay.contains(QString(UnicodeChars::Infinity) + QStringLiteral(") ? inf")));
    const QStringList originalRows = originalDisplay.split(QLatin1Char('\n'));
    const QStringList adjustedRows = adjustedDisplay.split(QLatin1Char('\n'));
    QCOMPARE(adjustedRows.size(), originalRows.size());
    QCOMPARE(adjustedRows.mid(1, 2), originalRows.mid(1, 2));
    QCOMPARE(adjustedRows.mid(4), originalRows.mid(4));
    QCOMPARE(session->historyEntryAtRef(0).expr(), upper);
    QCOMPARE(session->historyEntryAtRef(1).expr(), lower);
    QCOMPARE(session->historyEntryAtRef(0).result(), Quantity(1));
    QCOMPARE(session->historyEntryAtRef(1).result(), Quantity(1));
    QCOMPARE(session->historyEntryAtRef(3).result(), Quantity(2));

    QJsonObject saved;
    session->serialize(saved);
    Session restored;
    QVERIFY(restored.deSerialize(saved, false));
    ResultDisplay restoredDisplay;
    restoredDisplay.setSession(&restored);
    QCOMPARE(restoredDisplay.toPlainText(), adjustedDisplay);

    adjustments->setChecked(false);
    QCOMPARE(display->toPlainText(), originalDisplay);
    restoredDisplay.refresh();
    QCOMPARE(restoredDisplay.toPlainText(), originalDisplay);
}

void TestDisplayUi::spaced_conversion_arrows_preserve_tokens_data()
{
    QTest::addColumn<QString>("arrow");
    QTest::newRow("ascii-space") << QStringLiteral("- >");
    QTest::newRow("unicode-space") << QStringLiteral("− >");
    QTest::newRow("ascii-tab") << QStringLiteral("-\t>");
    QTest::newRow("unicode-tab") << QStringLiteral("−\t>");
    QTest::newRow("mixed-whitespace") << QStringLiteral("- \t >");
    QTest::newRow("line-break") << QStringLiteral("-\r\n>");
}

void TestDisplayUi::spaced_conversion_arrows_preserve_tokens()
{
    QFETCH(QString, arrow);
    Session session;
    const Evaluator* evaluator = session.evaluator();
    const Tokens expected = evaluator->scan(QStringLiteral("1[metre]->[centimetre]"));
    QVERIFY(expected.valid());
    for (int repeat = 0; repeat < 2; ++repeat) {
        const Tokens actual = evaluator->scan(QStringLiteral("1[metre]%1[centimetre]").arg(arrow));
        QVERIFY(actual.valid());
        QCOMPARE(actual.size(), expected.size());
        qsizetype sourceOffset = 0;
        for (int i = 0; i < actual.size(); ++i) {
            const Token& token = actual.at(i);
            const Token& expectedToken = expected.at(i);
            const qsizetype sourceLength = expectedToken.asOperator() == Token::UnitConversion
                ? arrow.size() : expectedToken.size();
            QCOMPARE(token.type(), expectedToken.type());
            QCOMPARE(token.text(), expectedToken.text());
            QCOMPARE(token.pos(), expectedToken.pos() + sourceOffset);
            QCOMPARE(token.size(), sourceLength);
            if (token.isOperator())
                QCOMPARE(token.asOperator(), expectedToken.asOperator());
            sourceOffset += sourceLength - expectedToken.size();
        }
    }
}

void TestDisplayUi::empty_blocks_clear_highlighting_data()
{
    QTest::addColumn<bool>("inputEditor");
    QTest::newRow("result-display") << false;
    QTest::newRow("input-editor") << true;
}

void TestDisplayUi::empty_blocks_clear_highlighting()
{
    QFETCH(bool, inputEditor);
    QPlainTextEdit edit;
    SyntaxHighlighter highlighter(&edit, inputEditor);
    edit.setPlainText(QStringLiteral("sin(1000)+x"));
    highlighter.rehighlight();
    QVERIFY(!edit.document()->firstBlock().layout()->formats().isEmpty());
    QTextCursor cursor(edit.document());
    cursor.select(QTextCursor::Document);
    cursor.removeSelectedText();
    highlighter.rehighlight();
    QCOMPARE(edit.document()->blockCount(), 1);
    QVERIFY(edit.document()->firstBlock().text().isEmpty());
    QVERIFY(edit.document()->firstBlock().layout()->formats().isEmpty());
    edit.setPlainText(QStringLiteral("cos(2000)"));
    highlighter.rehighlight();
    QVERIFY(!edit.document()->firstBlock().layout()->formats().isEmpty());
}

void TestDisplayUi::bulk_history_refresh_preserves_text_highlighting_and_scroll_data()
{
    QTest::addColumn<bool>("modern");
    QTest::addColumn<bool>("highlighting");
    QTest::newRow("classic-highlighted") << false << true;
    QTest::newRow("modern-highlighted") << true << true;
    QTest::newRow("classic-plain") << false << false;
    QTest::newRow("modern-plain") << true << false;
}

void TestDisplayUi::bulk_history_refresh_preserves_text_highlighting_and_scroll()
{
    QFETCH(bool, modern);
    QFETCH(bool, highlighting);
    Settings* settings = Settings::instance();
    settings->editorDisplayStyle = modern ? Settings::EditorDisplayModern : Settings::EditorDisplayClassic;
    settings->syntaxHighlighting = highlighting;
    settings->simplifyResultExpressions = true;
    Session session;
    QStringList expected;
    for (int i = 0; i < 1000; ++i) {
        const QString expression = i % 2 ? QStringLiteral("x+x") : QStringLiteral("%1*7").arg(i);
        HistoryEntry entry(expression, Quantity(i * 7), expression);
        QStringList lines {expression};
        if (i % 2)
            lines.append(QStringLiteral("= 2*x"));
        lines.append(QStringLiteral("= %1").arg(i * 7));
        entry.setRenderedLines(lines);
        session.addHistoryEntry(entry);
        if (i >= 200) {
            expected.append(lines);
            expected.append(QString());
        }
    }
    ResultDisplay display;
    display.resize(450, 200);
    display.setSession(&session);
    display.show();
    QTRY_VERIFY(display.isVisible());
    QTRY_VERIFY(display.verticalScrollBar()->maximum() > 0);
    const QString expectedText = expected.join(QLatin1Char('\n'));
    QCOMPARE(display.toPlainText(), expectedText);
    display.verticalScrollBar()->setValue(display.verticalScrollBar()->maximum() / 2);
    const int scroll = display.verticalScrollBar()->value();
    display.refresh();
    QCOMPARE(display.toPlainText(), expectedText);
    QCOMPARE(display.verticalScrollBar()->value(), scroll);
    QCOMPARE(display.document()->blockCount(), expected.size());
    // Every saved line is printed as it is, with no line data of its own.
    for (QTextBlock block = display.document()->firstBlock(); block.isValid(); block = block.next()) {
        QVERIFY(!block.userData());
        if (block.text().isEmpty())
            QVERIFY(block.layout()->formats().isEmpty());
    }
}

void TestDisplayUi::highlighting_refreshes_colors_after_theme_changes()
{
    QPlainTextEdit edit;
    SyntaxHighlighter highlighter(&edit, true);
    const auto colorAt = [&edit](int position) {
        for (const auto& range : edit.document()->firstBlock().layout()->formats()) {
            if (position >= range.start && position < range.start + range.length)
                return range.format.foreground().color();
        }
        return QColor();
    };
    for (const QColor& color : {QColor("#123456"), QColor("#abcdef"), QColor("#123456")}) {
        highlighter.setColorScheme(ColorScheme(QJsonDocument(themeJson(QJsonObject {
            {QStringLiteral("number"), color.name()},
            {QStringLiteral("function"), color.name()},
            {QStringLiteral("variable"), color.name()},
            {QStringLiteral("operator"), QStringLiteral("#765432")}
        }))));
        edit.setPlainText(QStringLiteral("sin(1000)+x"));
        highlighter.rehighlight();
        QCOMPARE(colorAt(0), color);
        QCOMPARE(colorAt(4), color);
        QCOMPARE(colorAt(10), color);
        QCOMPARE(colorAt(9), QColor("#765432"));
        edit.clear();
        highlighter.rehighlight();
        QVERIFY(edit.document()->firstBlock().layout()->formats().isEmpty());
    }
}

void TestDisplayUi::saved_history_shows_saved_lines_without_formatting_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<char>("format");
    QTest::addColumn<char>("complexForm");
    QTest::addColumn<bool>("approximateFirst");
    const QStringList expressions {
        QStringLiteral("1/3"), QStringLiteral("sqrt(4)"),
        QStringLiteral("0*cos(pi)"), QStringLiteral("sin(pi)-sin(pi)"),
        QStringLiteral("sqrt(2)"), QStringLiteral("sin(pi/6)"),
        QStringLiteral("cos(pi)/11"), QStringLiteral("pi/2"),
        QStringLiteral("2*cos(pi)+2*cos(pi)"),
        QStringLiteral("2*cos(pi)*sin(pi)*cos(pi)"),
        QStringLiteral("a=2*cos(pi)*sin(pi)*cos(pi)"),
        QStringLiteral("a=1/3 ? cos(pi) = comment"),
        QStringLiteral("2[metre]/3[second]"),
        QStringLiteral("pi[rad] -> [degree]"),
        QStringLiteral("1:120:3600"), QStringLiteral("a=1:120:3600"),
        QStringLiteral("1+i"), QStringLiteral("{1;2;3}")
    };
    for (const QString& expression : expressions) {
        for (char format : {'g', 'f', 'e', 'r', 'h'}) {
            const QByteArray forms = expression == QLatin1String("1+i") ? QByteArray("retcp") : QByteArray("r");
            for (char form : forms)
                QTest::addRow("%s-format-%c-complex-%c", qPrintable(expression), format, form)
                    << expression << format << form << false;
        }
    }
    QTest::newRow("product-saved-with-approximation-first")
        << QStringLiteral("prod(1;inf;1-2/n^2)") << 'g' << 'r' << true;
}

void TestDisplayUi::saved_history_shows_saved_lines_without_formatting()
{
    QFETCH(QString, expression);
    QFETCH(char, format);
    QFETCH(char, complexForm);
    QFETCH(bool, approximateFirst);
    Settings* settings = Settings::instance();
    settings->simplifyResultExpressions = true;
    settings->complexNumbers = true;
    settings->resultFormat = format;
    settings->resultComplexForm = complexForm;
    settings->multipleResultLinesEnabled = true;
    settings->secondaryResultEnabled = true;
    settings->alternativeResultFormat = 'e';
    settings->tertiaryResultEnabled = true;
    settings->tertiaryResultFormat = 'r';
    Session source;
    Evaluator* evaluator = source.evaluator();
    evaluator->setExpression(expression);
    const Quantity value = evaluator->evalUpdateAns();
    QVERIFY2(evaluator->error().isEmpty(), qPrintable(evaluator->error()));
    HistoryEntry entry(expression, value, evaluator->interpretedExpression());
    const QStringList displayedLines = ResultLineFormatUtils::formatResultLinesForDisplay(
        expression, entry.interpretedExpr(), value, true, true, evaluator);
    QStringList savedLines = displayedLines;
    if (approximateFirst) {
        const auto firstApproximation = std::find_if(savedLines.cbegin() + 1, savedLines.cend(),
            [](const QString& line) { return line.startsWith(MathDsl::Approximate); });
        const qsizetype index = firstApproximation - savedLines.cbegin();
        QVERIFY(index > 1 && index < savedLines.size());
        savedLines.move(index, 1);
    }
    entry.setRenderedLines(savedLines);
    source.addHistoryEntry(entry);
    QJsonObject saved;
    source.serialize(saved);
    Session restored;
    restored.deSerialize(saved, false);
    settings->resultFormat = 'b';
    settings->resultComplexForm = ComplexForm::Rectangular;
    settings->multipleResultLinesEnabled = false;
    settings->digitGroupSpacing = Settings::DigitGroupSpacingLarge;
    StartupDiagnostics::begin();
    const auto stopDiagnostics = qScopeGuard([] {
        StartupDiagnostics::firstPaintFinished();
        StartupDiagnostics::finishWhenIdle();
    });
    ResultDisplay display;
    display.setSession(&restored);
    const auto check = [&] {
        QCOMPARE(display.toPlainText().trimmed(), displayedLines.join(QLatin1Char('\n'))
            .replace(QChar(0x00a0), QLatin1Char(' ')));
        // The saved lines are printed as they are, with no line data of their own.
        for (QTextBlock block = display.document()->firstBlock(); block.isValid(); block = block.next())
            QVERIFY(!block.userData());
    };
    check();
    display.refreshLastHistoryEntry();
    check();
    // The display order must not change the lines that the session saves.
    QCOMPARE(restored.historyEntryAtRef(0).renderedLines(), savedLines);
    if (approximateFirst) {
        const QString html = display.exportMathMl(false);
        const auto exact = html.indexOf(QStringLiteral("<mo>%1</mo>").arg(MathDsl::Equals));
        const auto approximate = html.indexOf(QStringLiteral("<mo>%1</mo>").arg(MathDsl::Approximate));
        QVERIFY(exact >= 0 && exact < approximate);
    }
    restored.addHistoryEntry(entry);
    display.refresh();
    for (const auto& phase : StartupDiagnostics::snapshot().phases)
        QVERIFY(phase.name != QLatin1String("Simplify expression for display"));
    QCOMPARE(settings->resultFormat, 'b');
    QVERIFY(!settings->multipleResultLinesEnabled);
}

void TestDisplayUi::restored_history_preserves_text_and_highlighting_data()
{
    QTest::addColumn<bool>("printed");
    QTest::addColumn<bool>("extraFormats");
    QTest::newRow("legacy-single") << false << false;
    QTest::newRow("legacy-extra-formats") << false << true;
    QTest::newRow("printed-single") << true << false;
    QTest::newRow("printed-extra-formats") << true << true;
}

void TestDisplayUi::restored_history_preserves_text_and_highlighting()
{
    QFETCH(bool, printed);
    QFETCH(bool, extraFormats);
    Settings* settings = Settings::instance();
    settings->simplifyResultExpressions = true;
    settings->syntaxHighlighting = true;
    settings->angleUnit = 'd';
    settings->multipleResultLinesEnabled = extraFormats;
    settings->secondaryResultEnabled = extraFormats;
    settings->alternativeResultFormat = 'e';
    settings->secondaryResultPrecision = 4;
    settings->colorScheme = QStringLiteral("Custom");
    settings->customColorSchemeJson = themeJsonString(QJsonObject {
        {QStringLiteral("number"), QStringLiteral("#101010")},
        {QStringLiteral("function"), QStringLiteral("#123456")},
        {QStringLiteral("operator"), QStringLiteral("#654321")},
        {QStringLiteral("result"), QStringLiteral("#abcdef")}
    });
    Session source;
    const QString expression = QStringLiteral("2 * cos(pi) * sin(pi) * cos(pi)");
    Evaluator* evaluator = source.evaluator();
    evaluator->setExpression(expression);
    const Quantity result = evaluator->evalUpdateAns();
    QVERIFY2(evaluator->error().isEmpty(), qPrintable(evaluator->error()));
    HistoryEntry calculation(expression, result, evaluator->interpretedExpression());
    if (printed) {
        calculation.setRenderedLines(ResultLineFormatUtils::formatResultLinesForDisplay(
            expression, evaluator->interpretedExpression(), result, true, true, evaluator));
    }
    source.addHistoryEntry(calculation);
    source.addHistoryEntry(HistoryEntry(QStringLiteral("6*7"), Quantity(42)));
    QJsonObject saved;
    source.serialize(saved);
    Session restored;
    restored.deSerialize(saved, false);

    ResultDisplay display;
    display.resize(180, 150);
    display.setSession(&restored);
    const QString initialText = display.toPlainText();
    QVERIFY(initialText.contains(QStringLiteral("cos²")));
    QVERIFY(initialText.contains(QStringLiteral("= 42")));
    if (printed)
        QVERIFY(initialText.startsWith(calculation.renderedLines().join(QLatin1Char('\n'))));

    const auto colorAt = [](const QTextBlock& block, int position) {
        for (const auto& range : block.layout()->formats()) {
            if (position >= range.start && position < range.start + range.length)
                return range.format.foreground().color();
        }
        return QColor();
    };
    // Every result line, the simplified one too, has the result color.
    const auto checkHighlighting = [&]() {
        int simplifiedLines = 0;
        int resultLines = 0;
        for (QTextBlock block = display.document()->firstBlock(); block.isValid(); block = block.next()) {
            if (!block.text().startsWith(ResultLineFormatUtils::resultLinePrefix(MathDsl::Equals))
                && !block.text().startsWith(ResultLineFormatUtils::resultLinePrefix(MathDsl::Approximate))) {
                continue;
            }
            ++resultLines;
            QCOMPARE(colorAt(block, 2), QColor(QStringLiteral("#abcdef")));
            const int function = block.text().indexOf(QStringLiteral("cos²"));
            if (function >= 0) {
                ++simplifiedLines;
                QCOMPARE(colorAt(block, function), QColor(QStringLiteral("#abcdef")));
                QCOMPARE(colorAt(block, function + 3), QColor(QStringLiteral("#abcdef")));
            }
        }
        QCOMPARE(simplifiedLines, 1);
        QVERIFY(resultLines >= (extraFormats ? 5 : 3));
    };
    checkHighlighting();
    display.refresh();
    QCOMPARE(display.toPlainText(), initialText);
    checkHighlighting();
    display.refreshLastHistoryEntry();
    QCOMPARE(display.toPlainText(), initialText);
    checkHighlighting();

    restored.addHistoryEntry(HistoryEntry(QStringLiteral("3+4"), Quantity(7)));
    display.refresh();
    QVERIFY(display.toPlainText().startsWith(initialText));
    QVERIFY(display.toPlainText().contains(QStringLiteral("= 7")));
    checkHighlighting();
}

void TestDisplayUi::function_identifier_cache_tracks_insertions()
{
    FunctionRepo* functions = FunctionRepo::instance();
    const QStringList before = functions->getIdentifiers();
    QCOMPARE(functions->getIdentifiers(), before);
    QVERIFY(before.contains(QStringLiteral("rat")));
    QVERIFY(!before.contains(QStringLiteral("ratio"), Qt::CaseInsensitive));
    QVERIFY(before.contains(QString(UnicodeChars::SquareRoot)));
    QVERIFY(before.contains(QString(UnicodeChars::Summation)));
    QVERIFY(before.contains(QString(UnicodeChars::Product)));
    // The symbol aliases are hidden from lists, but stay valid and highlighted.
    QVERIFY(before.contains(QString(UnicodeChars::CubeRoot)));
    const QStringList listed = functions->getListedIdentifiers();
    QCOMPARE(listed.size(), before.size() - 4);
    QVERIFY(!listed.contains(QString(UnicodeChars::Summation)));
    QVERIFY(!listed.contains(QString(UnicodeChars::Product)));
    QVERIFY(!listed.contains(QString(UnicodeChars::SquareRoot)));
    QVERIFY(!listed.contains(QString(UnicodeChars::CubeRoot)));
    QCOMPARE(functions->find(QString(UnicodeChars::Summation)), functions->find(QStringLiteral("sum")));
    QCOMPARE(functions->find(QString(UnicodeChars::Product)), functions->find(QStringLiteral("prod")));
    QCOMPARE(functions->find(QString(UnicodeChars::SquareRoot)), functions->find(QStringLiteral("sqrt")));
    QCOMPARE(functions->find(QString(UnicodeChars::CubeRoot)), functions->find(QStringLiteral("cbrt")));
    QStringList copy = functions->getIdentifiers();
    copy.clear();
    QCOMPARE(functions->getIdentifiers(), before);

    const QString name = QStringLiteral("historycacheprobe");
    QVERIFY(functions->find(name) == nullptr);
    auto* function = new Function(name,
        [](Function*, const Function::ArgumentList&) { return Quantity(0); },
        FunctionDomain::Arithmetic, functions);
    functions->insert(function);
    const QStringList after = functions->getIdentifiers();
    QCOMPARE(after.size(), before.size() + 1);
    QVERIFY(after.contains(name));
    QVERIFY(!before.contains(name));
    QCOMPARE(functions->find(name), function);
}

void TestDisplayUi::history_reuse_respects_input_adjustments_data()
{
    QTest::addColumn<bool>("adjustments");
    QTest::addColumn<int>("source");
    for (bool adjustments : {false, true}) {
        for (int source = 0; source < 5; ++source) {
            QTest::newRow(qPrintable(QStringLiteral("%1-%2").arg(adjustments).arg(source)))
                << adjustments << source;
        }
    }
}

void TestDisplayUi::history_reuse_respects_input_adjustments()
{
    QFETCH(bool, adjustments);
    QFETCH(int, source);
    MainWindowStateGuard guard;
    Settings::instance()->autoCalc = false;
    Settings::instance()->historyDockVisible = true;
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(display);
    Editor* editor = editorForDisplay(display);
    QVERIFY(editor);
    editor->setAutoCompletionEnabled(false);
    const QString stored = QString::fromUtf8("2³ × 3 ? keep ² × ->\t");
    editor->setText(stored);
    QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));
    const Session* session = display->session();
    QCOMPARE(session->historySize(), 1);
    const QString rendered = display->toPlainText();
    QAction* action = window.findChild<QAction*>(QStringLiteral("AutomaticInputAdjustmentsAction"));
    QVERIFY(action);
    action->setChecked(adjustments);
    QCOMPARE(Settings::instance()->automaticInputAdjustments, adjustments);
    editor->clear();
    if (source == 0 || source == 3) {
        if (source == 3) {
            QVERIFY(QMetaObject::invokeMethod(&window, "splitActivePaneRight"));
            editor = editorForDisplay(display);
            QVERIFY(editor);
        }
        QTextCursor cursor(display->document()->firstBlock());
        display->setTextCursor(cursor);
        const QPoint point = display->cursorRect(cursor).center();
        QTest::mouseDClick(display->viewport(), Qt::LeftButton, Qt::NoModifier, point);
        QTest::mouseRelease(display->viewport(), Qt::LeftButton, Qt::NoModifier, point);
    } else if (source == 1 || source == 4) {
        HistoryWidget* history = window.findChild<HistoryWidget*>();
        QVERIFY(history);
        QListWidget* list = history->findChild<QListWidget*>();
        QVERIFY(list);
        QCOMPARE(list->count(), 1);
        if (source == 4) {
            editor->setText(QStringLiteral("? keep "));
            editor->setCursorPosition(editor->text().size());
        }
        QVERIFY(QMetaObject::invokeMethod(list, "itemActivated", Qt::DirectConnection,
                                         Q_ARG(QListWidgetItem*, list->item(0))));
    } else {
        QVERIFY(QMetaObject::invokeMethod(&window, "startHistoryEntryEdit", Qt::DirectConnection,
                                         Q_ARG(int, 0)));
    }
    const QString expected = source == 4 ? QStringLiteral("? keep ") + stored
        : adjustments ? stored : QString::fromUtf8("2^3 * 3 ? keep ² × ->\t");
    QCOMPARE(editor->text(), expected);
    QCOMPARE(session->historyEntryAtRef(0).expr(), stored);
    QCOMPARE(display->toPlainText(), rendered);
    if (source != 2) {
        editor->undo();
        QCOMPARE(editor->text(), source == 4 ? QStringLiteral("? keep ") : QString());
    } else if (!adjustments) {
        editor->selectAll();
        QTest::keyClicks(editor, "2^4");
        QCOMPARE(editor->text(), QStringLiteral("2^4"));
        QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));
        QCOMPARE(session->historySize(), 1);
        QCOMPARE(session->historyEntryAtRef(0).expr(), QStringLiteral("2^4"));
        QCOMPARE(NumberFormatter::format(session->historyEntryAtRef(0).result()), QStringLiteral("16"));
    }
}

void TestDisplayUi::user_definition_comments_survive_creation_and_editing_data()
{
    QTest::addColumn<QString>("definition");
    QTest::addColumn<QString>("dockName");
    QTest::addColumn<bool>("paste");
    for (bool paste : {false, true}) {
        const QByteArray mode = paste ? "paste" : "type";
        QTest::newRow(QByteArray("variable-").append(mode).constData())
            << QStringLiteral("examplevar = 4") << QStringLiteral("VariablesDock") << paste;
        QTest::newRow(QByteArray("function-").append(mode).constData())
            << QStringLiteral("examplefunc(x) = x*2") << QStringLiteral("UserFunctionsDock") << paste;
        QTest::newRow(QByteArray("unit-").append(mode).constData())
            << QStringLiteral("[exampleunit] = 4[m]") << QStringLiteral("UserUnitsDock") << paste;
    }
}

void TestDisplayUi::user_definition_comments_survive_creation_and_editing()
{
    QFETCH(QString, definition);
    QFETCH(QString, dockName);
    QFETCH(bool, paste);
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    settings->variablesDockVisible = true;
    settings->userFunctionsDockVisible = true;
    settings->userUnitsDockVisible = true;
    settings->leaveLastExpression = false;
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    Editor* editor = window.findChild<Editor*>();
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QDockWidget* dock = window.findChild<QDockWidget*>(dockName);
    QVERIFY(editor);
    QVERIFY(display);
    QVERIFY(dock);
    dock->show();
    dock->raise();
    QWidget* widget = dock->widget();
    QTreeWidget* tree = widget->findChild<QTreeWidget*>();
    QVERIFY(tree);
    const QString comment = QStringLiteral("2*2 pi sqrt(4) 10000 [m * s^2] -> [km] 'note' ? 3/2-1");
    const QString suffix = QStringLiteral(" ? ") + comment;
    const QString oldClipboard = QApplication::clipboard()->text();
    const auto restoreClipboard = qScopeGuard([&]() {
        QApplication::clipboard()->setText(oldClipboard);
    });
    editor->clear();
    if (paste) {
        QApplication::clipboard()->setText(definition + suffix);
        editor->paste();
    } else {
        editor->setText(definition);
        editor->setCursorPosition(editor->text().size());
        QTest::keyClicks(editor, QStringLiteral("?") + comment);
    }
    QVERIFY2(editor->text().endsWith(suffix), qPrintable(editor->text()));
    QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));

    for (int edit = 0; edit < 2; ++edit) {
        QVERIFY(QMetaObject::invokeMethod(widget, "updateList"));
        QTreeWidgetItem* item = nullptr;
        for (int i = 0; i < tree->topLevelItemCount(); ++i) {
            if (tree->topLevelItem(i)->text(0).startsWith(QStringLiteral("example")))
                item = tree->topLevelItem(i);
        }
        QVERIFY(item);
        const QString expectedComment = comment + (edit ? QStringLiteral(" 5*5") : QString());
        QCOMPARE(item->text(2), expectedComment);
        QVERIFY(!item->text(1).contains(QLatin1Char('?')));
        QVERIFY2(display->toPlainText().contains(QStringLiteral(" ? ") + expectedComment),
                 qPrintable(display->toPlainText()));
        display->setSession(display->session());
        QVERIFY(display->toPlainText().contains(QStringLiteral(" ? ") + expectedComment));
        tree->setCurrentItem(item);
        item->setSelected(true);
        editor->clear();
        QVERIFY(QMetaObject::invokeMethod(widget, "editItem"));
        QVERIFY2(editor->text().endsWith(QStringLiteral(" ? ") + expectedComment),
                 qPrintable(editor->text()));
        if (edit == 0) {
            editor->setCursorPosition(editor->text().size());
            editor->insert(QStringLiteral(" 5*5"));
            QVERIFY(QMetaObject::invokeMethod(&window, "evaluateEditorExpression"));
        }
    }
}

void TestDisplayUi::del_statement_deletes_definitions_without_history()
{
    MainWindowStateGuard guard;
    Settings* settings = Settings::instance();
    settings->variablesDockVisible = true;
    settings->userFunctionsDockVisible = true;
    settings->userUnitsDockVisible = true;
    settings->leaveLastExpression = false;
    MainWindow window(false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    Editor* editor = window.findChild<Editor*>();
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(editor);
    QVERIFY(display);
    const Session* session = display->session();
    QVERIFY(session);

    const auto evaluate = [&](const QString& expression) {
        editor->setText(expression);
        return QMetaObject::invokeMethod(&window, "evaluateEditorExpression");
    };
    // Functions show as "name(x)" in the first column of their dock.
    const auto dockHas = [&](const QString& dockName, const QString& name) {
        auto* dock = window.findChild<QDockWidget*>(dockName);
        if (!dock)
            return false;
        // Hidden or covered docks wait to fill their lists.
        dock->show();
        dock->raise();
        QMetaObject::invokeMethod(dock->widget(), "updateList");
        auto* tree = dock->widget()->findChild<QTreeWidget*>();
        for (int i = 0; tree && i < tree->topLevelItemCount(); ++i) {
            const QString text = tree->topLevelItem(i)->text(0);
            if (text == name || text.startsWith(name + QLatin1Char('(')))
                return true;
        }
        return false;
    };

    QVERIFY(evaluate(QStringLiteral("delvar = 4")));
    QVERIFY(evaluate(QStringLiteral("delfunc(x) = x*2")));
    QVERIFY(evaluate(QStringLiteral("[delunit] = 4[m]")));
    QCOMPARE(session->historySize(), 3);
    QTRY_VERIFY(dockHas(QStringLiteral("VariablesDock"), QStringLiteral("delvar")));
    QTRY_VERIFY(dockHas(QStringLiteral("UserFunctionsDock"), QStringLiteral("delfunc")));
    QTRY_VERIFY(dockHas(QStringLiteral("UserUnitsDock"), QStringLiteral("delunit")));

    // del used inside an expression changes nothing and keeps the input.
    const QString notStandalone = QStringLiteral("1 + del(delvar)");
    QVERIFY(evaluate(notStandalone));
    QCOMPARE(session->historySize(), 3);
    QCOMPARE(editor->text(), notStandalone);
    QVERIFY(session->hasVariable(QStringLiteral("delvar")));

    // A standalone del changes the definitions but not the history.
    const QString textBefore = display->toPlainText();
    QVERIFY(evaluate(QStringLiteral("del(delvar; delfunc; [delunit])")));
    QCOMPARE(session->historySize(), 3);
    QCOMPARE(display->toPlainText(), textBefore);
    QVERIFY(editor->text().isEmpty());
    QVERIFY(!session->hasVariable(QStringLiteral("delvar")));
    QVERIFY(session->UserFunctionsToList().isEmpty());
    QVERIFY(session->userUnitsToList().isEmpty());
    QTRY_VERIFY(!dockHas(QStringLiteral("VariablesDock"), QStringLiteral("delvar")));
    QTRY_VERIFY(!dockHas(QStringLiteral("UserFunctionsDock"), QStringLiteral("delfunc")));
    QTRY_VERIFY(!dockHas(QStringLiteral("UserUnitsDock"), QStringLiteral("delunit")));

    QVERIFY(!display->toPlainText().contains(QStringLiteral("del(")));

    // The parentheses are optional, and a lone del does not use ans.
    QVERIFY(evaluate(QStringLiteral("again = 1")));
    QCOMPARE(session->historySize(), 4);
    QVERIFY(evaluate(QStringLiteral("again2 = 2")));
    QCOMPARE(session->historySize(), 5);
    QVERIFY(evaluate(QStringLiteral("del again again2")));
    QCOMPARE(session->historySize(), 5);
    QVERIFY(!session->hasVariable(QStringLiteral("again")));
    QVERIFY(!session->hasVariable(QStringLiteral("again2")));
    QVERIFY(evaluate(QStringLiteral("del")));
    QCOMPARE(session->historySize(), 5);
    QCOMPARE(editor->text(), QStringLiteral("del"));
}

void TestDisplayUi::result_display_keeps_comments_literal_data()
{
    QTest::addColumn<QString>("expression");
    QTest::newRow("arithmetic") << QStringLiteral("2*2");
    QTest::newRow("unit") << QStringLiteral("2*[m]");
    QTest::newRow("conversion") << QStringLiteral("2[m] -> [cm]");
    QTest::newRow("angle") << QStringLiteral("1°");
    QTest::newRow("angle-conversion") << QStringLiteral("1° in [rad]");
    QTest::newRow("list") << QStringLiteral("{2*2;3}");
    QTest::newRow("comment-only") << QString();
}

void TestDisplayUi::result_display_keeps_comments_literal()
{
    QFETCH(QString, expression);
    const QString comment = QStringLiteral("2*2 pi sqrt(4) 10000 [m * s^2] -> [km] 'note' ? 3/2-1\tµ");
    const QString source = expression + QStringLiteral(" ? ") + comment;
    Session session;
    Evaluator* evaluator = session.evaluator();
    evaluator->setExpression(source);
    Quantity result = evaluator->evalUpdateAns();
    QVERIFY2(evaluator->error().isEmpty(), qPrintable(evaluator->error()));
    const QString interpreted = evaluator->interpretedExpression();
    if (!interpreted.isEmpty())
        QCOMPARE(interpreted.mid(interpreted.indexOf(QLatin1Char('?')) + 2), comment);
    for (const QString& displayInterpreted : {QString(), interpreted}) {
        ResultDisplay display;
        display.setSession(&session);
        display.append(source, result, displayInterpreted);
        const QString line = display.document()->firstBlock().text();
        QCOMPARE(line.mid(line.indexOf(QLatin1Char('?')) + 2), comment);
    }
}

void TestDisplayUi::initTestCase()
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

void TestDisplayUi::result_display_insets_viewport_horizontally()
{
    ResultDisplay display;
    display.resize(320, 200);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));

    const QRect viewportGeometry = display.viewport()->geometry();
    QVERIFY(viewportGeometry.left() > 0);
    QVERIFY(display.width() - viewportGeometry.right() - 1 > 0);
}

void TestDisplayUi::result_display_bottom_alignment_keeps_history_above_editor_data()
{
    QTest::addColumn<bool>("modern");
    QTest::newRow("classic") << false;
    QTest::newRow("modern") << true;
}

void TestDisplayUi::result_display_bottom_alignment_keeps_history_above_editor()
{
    QFETCH(bool, modern);
    Settings::instance()->editorDisplayStyle = modern
        ? Settings::EditorDisplayModern : Settings::EditorDisplayClassic;
    Session session;
    session.addHistoryEntry(HistoryEntry(QStringLiteral("1+1"), Quantity(2)));
    ResultDisplay display;
    QVERIFY(!display.isBottomAligned());
    display.resize(360, 300);
    display.setSession(&session);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));

    const QRect fullViewport = display.viewport()->geometry();
    QScrollBar* bar = display.verticalScrollBar();
    const auto historyBottom = [&display]() {
        QTextCursor end(display.document());
        end.movePosition(QTextCursor::End);
        return display.viewport()->mapTo(&display, display.cursorRect(end).bottomLeft()).y();
    };
    // The space left below the history is less than one line.
    const auto isJustAboveEditor = [&]() {
        const int space = fullViewport.bottom() - historyBottom();
        return space >= 0 && space < display.fontMetrics().height();
    };
    QVERIFY(fullViewport.bottom() - historyBottom() > fullViewport.height() / 2);

    display.setBottomAligned(true);
    QVERIFY(display.isBottomAligned());
    QCOMPARE(bar->maximum(), 0);
    QVERIFY(display.viewport()->geometry().top() > fullViewport.top());
    QCOMPARE(display.viewport()->geometry().bottom(), fullViewport.bottom());
    QCOMPARE(display.viewport()->geometry().left(), fullViewport.left());
    QCOMPARE(display.viewport()->geometry().right(), fullViewport.right());
    QVERIFY(isJustAboveEditor());
    QTextCursor start(display.document());
    QVERIFY(display.cursorRect(start).top() >= 0);

    // New results are added below older ones, and the history grows upwards
    // until the display is full. Then it scrolls with the latest result in view.
    int previousTop = display.viewport()->geometry().top();
    for (int i = 0; i < 100 && bar->maximum() == 0; ++i) {
        session.addHistoryEntry(HistoryEntry(QString::number(i), Quantity(i)));
        display.refresh();
        const int top = display.viewport()->geometry().top();
        QVERIFY(top < previousTop || top == fullViewport.top());
        previousTop = top;
        if (bar->maximum() == 0)
            QVERIFY(isJustAboveEditor());
    }
    QVERIFY(bar->maximum() > 0);
    QCOMPARE(display.viewport()->geometry().top(), fullViewport.top());
    QCOMPARE(display.viewport()->geometry().bottom(), fullViewport.bottom());
    QCOMPARE(bar->value(), bar->maximum());
    // Showing the scroll bar narrows the viewport, but keeps the end in view.
    QTRY_VERIFY(bar->isVisible());
    QCOMPARE(bar->value(), bar->maximum());

    // Showing a shorter history moves it back down.
    Session shortSession;
    shortSession.addHistoryEntry(HistoryEntry(QStringLiteral("6*7"), Quantity(42)));
    display.setSession(&shortSession);
    QCOMPARE(bar->maximum(), 0);
    QVERIFY(display.viewport()->geometry().top() > fullViewport.top());
    QVERIFY(isJustAboveEditor());
    QTRY_VERIFY(!bar->isVisible());
    QVERIFY(isJustAboveEditor());

    display.setBottomAligned(false);
    QCOMPARE(display.viewport()->geometry(), fullViewport);
    QVERIFY(fullViewport.bottom() - historyBottom() > fullViewport.height() / 2);
}

void TestDisplayUi::result_display_bottom_alignment_keeps_latest_results_visible_on_resize()
{
    Session session;
    for (int i = 0; i < 3; ++i)
        session.addHistoryEntry(HistoryEntry(QString::number(i), Quantity(i)));
    QWidget host;
    host.resize(400, 500);
    auto* display = new ResultDisplay(&host);
    display->setBottomAligned(true);
    display->setGeometry(0, 0, 360, 400);
    display->setSession(&session);
    host.show();
    QVERIFY(QTest::qWaitForWindowExposed(&host));

    QScrollBar* bar = display->verticalScrollBar();
    QCOMPARE(bar->maximum(), 0);
    QVERIFY(display->viewport()->y() > display->contentsRect().top());

    display->resize(360, display->fontMetrics().height() * 4);
    QVERIFY(bar->maximum() > 0);
    QCOMPARE(display->viewport()->y(), display->contentsRect().top());
    QCOMPARE(bar->value(), bar->maximum());
    QTRY_VERIFY(bar->isVisible());
    QCOMPARE(bar->value(), bar->maximum());
    display->resize(360, display->fontMetrics().height() * 3);
    QCOMPARE(bar->value(), bar->maximum());

    display->resize(360, 400);
    QCOMPARE(bar->maximum(), 0);
    QVERIFY(display->viewport()->y() > display->contentsRect().top());
}

void TestDisplayUi::result_display_bottom_alignment_space_acts_like_empty_space()
{
    Session session;
    for (int i = 0; i < 2; ++i)
        session.addHistoryEntry(HistoryEntry(QString::number(i + 1), Quantity(i + 1)));
    MenuTestResultDisplay display;
    display.setBottomAligned(true);
    display.resize(360, 300);
    display.setSession(&session);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));

    const int spaceHeight = display.viewport()->geometry().top();
    QVERIFY(spaceHeight > 20);
    const QPoint spacePoint(display.width() / 2, spaceHeight / 2);

    display.selectAll();
    QVERIFY(display.textCursor().hasSelection());
    QSignalSpy clickedSpy(&display, &ResultDisplay::clicked);
    QTest::mouseClick(&display, Qt::LeftButton, Qt::NoModifier, spacePoint);
    QCOMPARE(clickedSpy.count(), 1);
    QVERIFY(!display.textCursor().hasSelection());

    QSignalSpy selectedSpy(&display, &ResultDisplay::expressionSelected);
    QTest::mouseDClick(&display, Qt::LeftButton, Qt::NoModifier, spacePoint);
    QCOMPARE(selectedSpy.count(), 0);

    QSignalSpy zoomSpy(&display, &ResultDisplay::controlWheelUp);
    QWheelEvent wheel(QPointF(spacePoint), QPointF(display.mapToGlobal(spacePoint)), QPoint(),
                      QPoint(0, 120), Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(&display, &wheel);
    QCOMPARE(zoomSpy.count(), 1);

    // The menu there offers no actions for a calculation, even though the
    // nearest line belongs to the first one.
    QTextCursor first = display.document()->find(QStringLiteral("1"));
    QVERIFY(!first.isNull());
    QScopedPointer<QMenu> calculationMenu(display.createContextMenu(display.cursorRect(first).center()));
    QVERIFY(directSubmenuWithTitle(calculationMenu.data(), QStringLiteral("Remove")) != nullptr);
    bool openedMenu = false;
    QTimer::singleShot(0, &display, [&openedMenu]() {
        auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        QVERIFY(menu);
        const auto close = qScopeGuard([menu]() { menu->close(); });
        openedMenu = true;
        QVERIFY(directSubmenuWithTitle(menu, QStringLiteral("Session")) != nullptr);
        QVERIFY(directSubmenuWithTitle(menu, QStringLiteral("Remove")) == nullptr);
    });
    QContextMenuEvent menuEvent(QContextMenuEvent::Mouse, spacePoint, display.mapToGlobal(spacePoint));
    QCoreApplication::sendEvent(&display, &menuEvent);
    QVERIFY(openedMenu);
}

void TestDisplayUi::result_display_scrollbar_hover_keeps_viewport_width_stable()
{
    ResultDisplay display;
    display.resize(360, 160);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));

    Quantity value;
    for (int i = 0; i < 40; ++i)
        display.append(QStringLiteral("123456789012345678901234567890"), value);

    QScrollBar* scrollBar = display.verticalScrollBar();
    QVERIFY(scrollBar->maximum() > scrollBar->minimum());

    const QRect initialViewportGeometry = display.viewport()->geometry();
    QEvent enterEvent(QEvent::Enter);
    QCoreApplication::sendEvent(scrollBar, &enterEvent);
    QCOMPARE(display.viewport()->geometry(), initialViewportGeometry);

    QEvent leaveEvent(QEvent::Leave);
    QCoreApplication::sendEvent(scrollBar, &leaveEvent);
    QCOMPARE(display.viewport()->geometry(), initialViewportGeometry);
}

void TestDisplayUi::result_display_hover_action_badges_use_hover_and_primary_colors_data()
{
    QTest::addColumn<int>("fontPixelSize");
    QTest::newRow("default-font") << 0;
    QTest::newRow("small-badges") << 12;
    QTest::newRow("even-badge-diameter") << 13;
}

void TestDisplayUi::result_display_hover_action_badges_use_hover_and_primary_colors()
{
    QFETCH(int, fontPixelSize);
    BadgeTestResultDisplay display;
    if (fontPixelSize > 0) {
        QFont font = display.font();
        font.setPixelSize(fontPixelSize);
        display.setFont(font);
    }
    const QColor resultBackground(QStringLiteral("#101820"));
    const QColor hoverColor(QStringLiteral("#2a3038"));
    const QColor primaryColor(QStringLiteral("#79b8ff"));
    const QColor popupBackground(QStringLiteral("#45465f"));
    const QColor popupForeground(QStringLiteral("#f0ecff"));
    const QColor popupOutline(QStringLiteral("#696a80"));
    const QColor expectedBadgeFill = aaForegroundForBackground(hoverColor, 7.0);
    display.setThemeSurfaceColor(resultBackground);
    display.setThemeToolTipColors(popupBackground, popupForeground, popupOutline);
    display.setThemeInteractionColors(hoverColor,
                                      primaryColor,
                                      QColor(QStringLiteral("#111111")),
                                      QColor(QStringLiteral("#eeeeee")),
                                      QColor(QStringLiteral("#222222")),
                                      QColor(QStringLiteral("#ffffff")));
    Session session;
    session.addHistoryEntry(HistoryEntry(QStringLiteral("120 / 8"), Quantity(15)));
    display.setSession(&session);
    display.resize(420, 120);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));
    display.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&display));

    const QRect copyRect = display.copyBadgeRect(0);
    const QRect editRect = display.editBadgeRect(0);
    QVERIFY(copyRect.isValid());
    QVERIFY(editRect.isValid());

    // A preceding data row can leave the cursor at the target position.
    QTest::mouseMove(display.windowHandle(), display.viewport()->mapTo(&display, QPoint(1, 1)));
    QTest::mouseMove(display.windowHandle(),
                     display.viewport()->mapTo(&display, QPoint(18, copyRect.center().y())));
    QTRY_VERIFY(display.viewport()->cursor().shape() != Qt::PointingHandCursor);
    QCOMPARE(display.viewport()->toolTip(), QString());
    QImage rowHoverImage;
    QTRY_VERIFY((rowHoverImage = display.viewport()->grab().toImage(),
        firstPixelMatchingColorBlend(rowHoverImage, imageRectForWidgetRect(rowHoverImage, copyRect),
                                     expectedBadgeFill, hoverColor, 3) != QPoint(-1, -1)));
    // Small antialiased circles may have no fully covered fill pixel.
    QVERIFY2(firstPixelMatchingColorBlend(rowHoverImage,
                                     imageRectForWidgetRect(rowHoverImage, copyRect),
                                     expectedBadgeFill, hoverColor, 3) != QPoint(-1, -1),
             qPrintable(QStringLiteral("badge fill did not use %1")
                            .arg(expectedBadgeFill.name())));
    const QPoint defaultIconPixel =
        firstPixelMatchingColorBlend(rowHoverImage,
                                     imageRectForWidgetRect(rowHoverImage, copyRect),
                                     hoverColor, expectedBadgeFill, 10);
    QVERIFY2(defaultIconPixel.x() >= 0,
             qPrintable(QStringLiteral("copy glyph did not use hover color %1")
                            .arg(hoverColor.name())));

    QTest::mouseMove(display.windowHandle(), display.viewport()->mapTo(&display, copyRect.center()));
    QTRY_COMPARE(display.viewport()->cursor().shape(), Qt::PointingHandCursor);
    QCOMPARE(display.viewport()->toolTip(), QString());
    QFrame* actionPopup = display.findChild<QFrame*>(QStringLiteral("resultActionPopup"));
    QTRY_VERIFY(actionPopup != nullptr && actionPopup->isVisible());
    QLabel* actionPopupLabel =
        actionPopup->findChild<QLabel*>(QStringLiteral("resultActionPopupLabel"));
    QVERIFY(actionPopupLabel != nullptr);
    QCOMPARE(actionPopupLabel->text(), QStringLiteral("Copy result"));
    QVERIFY(actionPopup->styleSheet().contains(popupBackground.name()));
    QVERIFY(actionPopup->styleSheet().contains(popupForeground.name()));
    QVERIFY(actionPopup->styleSheet().contains(QStringLiteral("border: %1px solid %2")
                                                   .arg(UiConfig::PopupOutlineStrokeWidth)
                                                   .arg(popupOutline.name())));
    QVERIFY(!actionPopup->mask().isEmpty());
    QVERIFY(actionPopup->testAttribute(Qt::WA_TransparentForMouseEvents));
    QImage copyHoverImage = display.viewport()->grab().toImage();
    const QPoint primaryIconPixel =
        firstPixelMatchingColorBlend(copyHoverImage,
                                     imageRectForWidgetRect(copyHoverImage, copyRect),
                                     primaryColor, expectedBadgeFill, 10);
    QVERIFY2(primaryIconPixel.x() >= 0,
             qPrintable(QStringLiteral("hovered copy glyph did not use primary color %1")
                            .arg(primaryColor.name())));
    const QPoint editHoverPixel =
        firstPixelMatchingColorBlend(copyHoverImage,
                                     imageRectForWidgetRect(copyHoverImage, editRect),
                                     hoverColor, expectedBadgeFill, 10);
    QVERIFY2(editHoverPixel.x() >= 0,
             qPrintable(QStringLiteral("non-hovered edit glyph did not keep hover color %1")
                            .arg(hoverColor.name())));

    QTest::mouseMove(display.windowHandle(),
                     display.viewport()->mapTo(&display, QPoint(18, copyRect.center().y())));
    QTRY_VERIFY(display.viewport()->cursor().shape() != Qt::PointingHandCursor);
    QCOMPARE(display.viewport()->toolTip(), QString());
    QTRY_VERIFY(actionPopup == nullptr || !actionPopup->isVisible());
}

void TestDisplayUi::result_display_copies_entire_calculation_data()
{
    QTest::addColumn<QStringList>("lines");
    QTest::addColumn<bool>("failed");
    QTest::addColumn<int>("precedingEntries");

    QTest::newRow("simple")
        << QStringList({QStringLiteral("120 / 8"), QStringLiteral("= 15")})
        << false << 1;
    QTest::newRow("simplification-and-formats")
        << QStringList({QStringLiteral("1:120:3600"), QStringLiteral("= 4:00:00"),
                        QStringLiteral("= 14400 s"), QStringLiteral("= 1.44 × 10⁴ s")})
        << false << 1;
    QTest::newRow("wrapped-unicode-and-units")
        << QStringList({QStringLiteral("123456789 [m] − 98765432 [m] + 1 [m] + 2 [m]"),
                        QStringLiteral("= 24\u2009567\u2009360 m"),
                        QStringLiteral("= 2.456736 × 10⁷ m")})
        << false << 1;
    QTest::newRow("failed")
        << QStringList({QStringLiteral("1 / 0")}) << true << 1;
    QTest::newRow("displayed-history-limit")
        << QStringList({QStringLiteral("120 / 8"), QStringLiteral("= 15")})
        << false << 801;
}

void TestDisplayUi::result_display_copies_entire_calculation()
{
    QFETCH(QStringList, lines);
    QFETCH(bool, failed);
    QFETCH(int, precedingEntries);
    const QString oldClipboard = QApplication::clipboard()->text();
    const auto restoreClipboard = qScopeGuard([oldClipboard]() {
        QApplication::clipboard()->setText(oldClipboard);
    });

    Session session;
    session.setHistoryLimit(0);
    for (int i = 0; i < precedingEntries; ++i)
        session.addHistoryEntry(HistoryEntry(QStringLiteral("2 + 3"), Quantity(5)));
    HistoryEntry entry(lines.first(), failed ? DMath::nan() : Quantity(15));
    entry.setRenderedLines(lines);
    session.addHistoryEntry(entry);
    session.addHistoryEntry(HistoryEntry(QStringLiteral("7 + 8"), Quantity(15)));

    MenuTestResultDisplay display;
    display.resize(250, 350);
    display.setSession(&session);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));
    QVERIFY(display.toPlainText().contains(lines.join(QLatin1Char('\n'))));

    // Keep a selection in another calculation while copying the clicked one.
    QTextCursor selection(display.document()->firstBlock());
    selection.select(QTextCursor::BlockUnderCursor);
    display.setTextCursor(selection);
    const int selectionStart = display.textCursor().selectionStart();
    const int selectionEnd = display.textCursor().selectionEnd();

    if (qstrcmp(QTest::currentDataTag(), "wrapped-unicode-and-units") == 0) {
        const QTextBlock expressionBlock = display.document()->find(lines.first()).block();
        QVERIFY(expressionBlock.layout()->lineCount() > 1);
    }

    for (const QString& line : lines) {
        QTextCursor clickedLine = display.document()->find(line);
        QVERIFY(!clickedLine.isNull());
        clickedLine.movePosition(QTextCursor::StartOfBlock);
        display.verticalScrollBar()->setValue(clickedLine.blockNumber());
        QCoreApplication::processEvents();
        QScopedPointer<QMenu> menu(display.createContextMenu(display.cursorRect(clickedLine).center()));
        QMenu* copyMenu = directSubmenuWithTitle(menu.data(), QStringLiteral("Copy"));
        QVERIFY(copyMenu != nullptr);
        QAction* action = directMenuActionWithText(copyMenu, QStringLiteral("Calculation"));
        QVERIFY(action != nullptr);
        QVERIFY(action->isEnabled());
        QApplication::clipboard()->setText(QStringLiteral("unchanged"));
        action->trigger();
        QCOMPARE(QApplication::clipboard()->text(), lines.join(QLatin1Char('\n')));
        QCOMPARE(display.textCursor().selectionStart(), selectionStart);
        QCOMPARE(display.textCursor().selectionEnd(), selectionEnd);
    }
}

void TestDisplayUi::result_display_copies_generated_simplification_and_formats()
{
    const QString oldClipboard = QApplication::clipboard()->text();
    const auto restoreClipboard = qScopeGuard([oldClipboard]() {
        QApplication::clipboard()->setText(oldClipboard);
    });
    Settings::instance()->simplifyResultExpressions = true;
    Session session;
    Evaluator* evaluator = session.evaluator();
    const QString expression = QStringLiteral("1:120:3600");
    evaluator->setExpression(expression);
    const Quantity value = evaluator->eval();
    QVERIFY2(evaluator->error().isEmpty(), qPrintable(evaluator->error()));
    EvaluationContext context;
    context.main.fmt = 'f';
    context.main.prec = 2;
    context.extras = {{'e', 2}, {'r', -1}};
    session.addHistoryEntry(HistoryEntry(expression, value, evaluator->interpretedExpression(), context));

    MenuTestResultDisplay display;
    display.resize(600, 350);
    display.setSession(&session);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));
    const QString expected = display.toPlainText().trimmed();
    QVERIFY(expected.contains(QStringLiteral("= 4:00:00\n")));
    QCOMPARE(expected.count(QLatin1Char('\n')), 4);

    // A later format change must not change the text copied from older lines.
    Settings::instance()->resultFormat = 'h';
    Settings::instance()->simplifyResultExpressions = false;
    QScopedPointer<QMenu> menu(display.createContextMenu(display.cursorRect(QTextCursor(display.document())).center()));
    QMenu* copyMenu = directSubmenuWithTitle(menu.data(), QStringLiteral("Copy"));
    QVERIFY(copyMenu != nullptr);
    QAction* action = directMenuActionWithText(copyMenu, QStringLiteral("Calculation"));
    QVERIFY(action != nullptr);
    action->trigger();
    QCOMPARE(QApplication::clipboard()->text(), expected);
}

void TestDisplayUi::result_display_preserves_unreduced_quotients_data()
{
    QTest::addColumn<QString>("expression");
    QTest::newRow("previous-answer") << QStringLiteral("ans/9");
    QTest::newRow("decimal-denominator") << QStringLiteral("ans/0.25");
    QTest::newRow("constant") << QStringLiteral("e/7");
    QTest::newRow("function") << QStringLiteral("cos(pi)/11");
    QTest::newRow("power") << QStringLiteral("ans^2/13");
    QTest::newRow("product") << QStringLiteral("ans*e/5");
    QTest::newRow("grouped-denominator") << QStringLiteral("ans/(17*e)");
    QTest::newRow("negative-numerator") << QStringLiteral("(-ans)/8");
    QTest::newRow("negative-denominator") << QStringLiteral("ans/(-6)");
    QTest::newRow("sum") << QStringLiteral("ans/10+e/7");
    QTest::newRow("comment") << QStringLiteral("ans/12 ? previous answer");
    QTest::newRow("unicode-division") << QString::fromUtf8("ans÷16");
}

void TestDisplayUi::result_display_preserves_unreduced_quotients()
{
    QFETCH(QString, expression);
    Settings::instance()->simplifyResultExpressions = true;
    Settings::instance()->multipleResultLinesEnabled = false;
    Session session;
    Evaluator* evaluator = session.evaluator();
    evaluator->setExpression(QStringLiteral("4"));
    QCOMPARE(evaluator->evalUpdateAns(), Quantity(4));
    evaluator->setExpression(expression);
    const Quantity value = evaluator->evalUpdateAns();
    QVERIFY2(evaluator->error().isEmpty(), qPrintable(evaluator->error()));

    const QString interpreted = evaluator->interpretedExpression();
    const QString withoutComment = interpreted.section(QLatin1Char('?'), 0, 0).trimmed();
    QCOMPARE(Evaluator::simplifyInterpretedExpression(interpreted), withoutComment);
    QCOMPARE(Evaluator::formatInterpretedExpressionSimplifiedForDisplay(interpreted, evaluator),
             Evaluator::formatInterpretedExpressionForDisplay(withoutComment, evaluator));

    EvaluationContext context;
    context.main.fmt = 'f';
    context.main.prec = 20;
    session.addHistoryEntry(HistoryEntry(expression, value, interpreted, context));
    ResultDisplay display;
    display.setSession(&session);
    const QStringList lines = display.toPlainText().trimmed().split(QLatin1Char('\n'));
    QCOMPARE(lines.size(), 2);
    if (expression == QStringLiteral("ans/9"))
        QCOMPARE(lines.last(), ResultLineFormatUtils::resultLinePrefix(MathDsl::Approximate)
                  + QStringLiteral("0.44444444444444444444"));
}

void TestDisplayUi::result_display_reduces_combinable_quotient_factors_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QString>("simplified");
    QTest::newRow("repeated-factor") << QStringLiteral("ans*ans/25") << QStringLiteral("1/25*ans^2");
    QTest::newRow("numeric-coefficient") << QStringLiteral("6*ans/15") << QStringLiteral("2/5*ans");
    QTest::newRow("numeric-denominators") << QStringLiteral("ans/2/7") << QStringLiteral("1/14*ans");
    QTest::newRow("cancellation") << QStringLiteral("ans*e/e/8") << QStringLiteral("1/8*ans");
    QTest::newRow("neutral-factor") << QStringLiteral("ans/1") << QStringLiteral("ans");
}

void TestDisplayUi::result_display_reduces_combinable_quotient_factors()
{
    QFETCH(QString, expression);
    QFETCH(QString, simplified);
    Settings::instance()->simplifyResultExpressions = true;
    Settings::instance()->multipleResultLinesEnabled = false;
    Session session;
    Evaluator* evaluator = session.evaluator();
    evaluator->setExpression(QStringLiteral("4"));
    QCOMPARE(evaluator->evalUpdateAns(), Quantity(4));
    evaluator->setExpression(expression);
    const Quantity value = evaluator->evalUpdateAns();
    QVERIFY2(evaluator->error().isEmpty(), qPrintable(evaluator->error()));

    const QString interpreted = evaluator->interpretedExpression();
    QCOMPARE(Evaluator::simplifyInterpretedExpression(interpreted), simplified);
    session.addHistoryEntry(HistoryEntry(expression, value, interpreted));
    ResultDisplay display;
    display.setSession(&session);
    const QStringList lines = display.toPlainText().trimmed().split(QLatin1Char('\n'));
    QCOMPARE(lines.size(), 3);
    QCOMPARE(lines.at(1), QStringLiteral("= ")
             + Evaluator::formatInterpretedExpressionForDisplay(simplified, evaluator));
}

void TestDisplayUi::result_display_copies_calculation_as_single_line_data()
{
    QTest::addColumn<QStringList>("lines");
    QTest::addColumn<QString>("expected");
    QTest::addColumn<bool>("failed");
    QTest::newRow("simple")
        << QStringList({QStringLiteral("120 / 8"), QStringLiteral("= 15")})
        << QStringLiteral("120 / 8 = 15") << false;
    QTest::newRow("simplification-and-formats")
        << QStringList({QStringLiteral("1:120:3600"), QStringLiteral("= 4:00:00"),
                        QStringLiteral("= 14400 s"), QStringLiteral("= 1.44 × 10⁴ s")})
        << QStringLiteral("1:120:3600 = 4:00:00 = 14400 s = 1.44 × 10⁴ s") << false;
    QTest::newRow("wrapped-unicode-and-spacing")
        << QStringList({QStringLiteral("123456789 [m] − 98765432 [m] + 1 [m] + 2 [m]"),
                        QStringLiteral("= 24\u2009567\u2009360 m"),
                        QStringLiteral("= 2.456736 × 10⁷ m")})
        << QStringLiteral("123456789 [m] − 98765432 [m] + 1 [m] + 2 [m] = 24\u2009567\u2009360 m = 2.456736 × 10⁷ m")
        << false;
    QTest::newRow("failed")
        << QStringList({QStringLiteral("1 / 0")}) << QStringLiteral("1 / 0") << true;
}

void TestDisplayUi::result_display_copies_calculation_as_single_line()
{
    QFETCH(QStringList, lines);
    QFETCH(QString, expected);
    QFETCH(bool, failed);
    const QString oldClipboard = QApplication::clipboard()->text();
    const auto restoreClipboard = qScopeGuard([oldClipboard]() {
        QApplication::clipboard()->setText(oldClipboard);
    });

    Session session;
    session.addHistoryEntry(HistoryEntry(QStringLiteral("2 + 3"), Quantity(5)));
    HistoryEntry entry(lines.first(), failed ? DMath::nan() : Quantity(15));
    entry.setRenderedLines(lines);
    session.addHistoryEntry(entry);
    session.addHistoryEntry(HistoryEntry(QStringLiteral("7 + 8"), Quantity(15)));

    MenuTestResultDisplay display;
    display.resize(250, 350);
    display.setSession(&session);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));

    QTextCursor selection(display.document()->firstBlock());
    selection.select(QTextCursor::BlockUnderCursor);
    display.setTextCursor(selection);
    const int selectionStart = selection.selectionStart();
    const int selectionEnd = selection.selectionEnd();
    if (qstrcmp(QTest::currentDataTag(), "wrapped-unicode-and-spacing") == 0)
        QVERIFY(display.document()->find(lines.first()).block().layout()->lineCount() > 1);

    // Copy the recorded text even after the current display settings change.
    Settings::instance()->resultFormat = 'h';
    Settings::instance()->simplifyResultExpressions = false;
    for (const QString& line : lines) {
        QTextCursor clickedLine = display.document()->find(line);
        QVERIFY(!clickedLine.isNull());
        clickedLine.movePosition(QTextCursor::StartOfBlock);
        display.verticalScrollBar()->setValue(clickedLine.blockNumber());
        QCoreApplication::processEvents();
        QScopedPointer<QMenu> menu(display.createContextMenu(display.cursorRect(clickedLine).center()));
        QMenu* copyMenu = directSubmenuWithTitle(menu.data(), QStringLiteral("Copy"));
        QVERIFY(copyMenu != nullptr);
        QAction* action = directMenuActionWithText(copyMenu, QStringLiteral("Calculation as Single Line"));
        QVERIFY(action != nullptr);
        QVERIFY(action->isEnabled());
        QApplication::clipboard()->setText(QStringLiteral("unchanged"));
        action->trigger();
        QCOMPARE(QApplication::clipboard()->text(), expected);
        QCOMPARE(display.textCursor().selectionStart(), selectionStart);
        QCOMPARE(display.textCursor().selectionEnd(), selectionEnd);
    }
}

void TestDisplayUi::result_display_copies_calculation_as_math_data()
{
    QTest::addColumn<QStringList>("lines");
    QTest::addColumn<QString>("latex");
    QTest::addColumn<QStringList>("relations");
    const QString equals(MathDsl::Equals);
    const QString approximate(MathDsl::Approximate);
    QTest::newRow("one-result")
        << QStringList({QStringLiteral("120 / 8"), QStringLiteral("= 15")})
        << QStringLiteral("\\frac{120}{8} = 15") << QStringList({equals});
    QTest::newRow("several-results")
        << QStringList({QStringLiteral("lim(sin(x)/x;0;-1) ? the note"), QStringLiteral("= √2/3"),
                        QStringLiteral("≈ 0.4714")})
        << QStringLiteral("\\lim_{x \\to 0^{-}} \\frac{\\sin(x)}{x} = \\frac{\\sqrt{2}}{3} \\approx 0.4714")
        << QStringList({equals, approximate});
    QTest::newRow("result-unit")
        << QStringList({QStringLiteral("3[m/s²]"), QStringLiteral("= 3 m/s²")})
        << QStringLiteral("3\\,\\left[ \\frac{\\mathrm{m}}{\\mathrm{s}^{2}} \\right] = 3\\,\\frac{\\mathrm{m}}{\\mathrm{s}^{2}}")
        << QStringList({equals});
    QTest::newRow("collected-terms")
        << QStringList({QStringLiteral("(2 · cos(π) + sin(π) + 4 · cos(π) + 4 · sin(π)) / 2 − sin(3)"),
                        QStringLiteral("= (6 · cos(π) + 5 · sin(π)) / 2 − sin(3)"),
                        QStringLiteral("≈ −3.1411200080598672221")})
        << QStringLiteral("\\frac{2 \\cdot \\cos(\\pi) + \\sin(\\pi) + 4 \\cdot \\cos(\\pi) + 4 \\cdot \\sin(\\pi)}{2}"
                          " - \\sin(3) = \\frac{6 \\cdot \\cos(\\pi) + 5 \\cdot \\sin(\\pi)}{2} - \\sin(3)"
                          " \\approx -3.1411200080598672221")
        << QStringList({equals, approximate});
    QTest::newRow("infinite-product")
        << QStringList({QStringLiteral("∏(−∞;0;exp(2^n))"), QStringLiteral("= e²"),
                        QStringLiteral("≈ 7.38905609893065022723")})
        << QStringLiteral("\\prod_{n = -\\infty}^{0} e^{2^{n}} = e^{2} \\approx 7.38905609893065022723")
        << QStringList({equals, approximate});
    QTest::newRow("failed")
        << QStringList({QStringLiteral("1 / 0")}) << QStringLiteral("\\frac{1}{0}") << QStringList();
    QTest::newRow("comment-only")
        << QStringList({QStringLiteral("? just a note")}) << QString() << QStringList();
}

void TestDisplayUi::result_display_copies_calculation_as_math()
{
    QFETCH(QStringList, lines);
    QFETCH(QString, latex);
    QFETCH(QStringList, relations);
    const QString oldClipboard = QApplication::clipboard()->text();
    const auto restoreClipboard = qScopeGuard([oldClipboard]() {
        QApplication::clipboard()->setText(oldClipboard);
    });

    Session session;
    session.addHistoryEntry(HistoryEntry(QStringLiteral("2 + 3"), Quantity(5)));
    HistoryEntry entry(lines.first(), lines.size() > 1 ? Quantity(1) : DMath::nan());
    entry.setRenderedLines(lines);
    session.addHistoryEntry(entry);
    session.addHistoryEntry(HistoryEntry(QStringLiteral("7 + 8"), Quantity(15)));

    MenuTestResultDisplay display;
    display.resize(400, 350);
    display.setSession(&session);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));
    // Click the first line after the earlier calculation and its blank line.
    const QTextCursor earlierResult = display.document()->find(QStringLiteral("= 5"));
    QVERIFY(!earlierResult.isNull());
    const QTextBlock firstLine = earlierResult.block().next().next();
    QVERIFY(firstLine.isValid() && !firstLine.text().isEmpty());
    QScopedPointer<QMenu> menu(display.createContextMenu(display.cursorRect(QTextCursor(firstLine)).center()));
    QMenu* copyMenu = directSubmenuWithTitle(menu.data(), QStringLiteral("Copy"));
    QVERIFY(copyMenu != nullptr);
    QAction* copyMathMl = directMenuActionWithText(copyMenu, QStringLiteral("Calculation as MathML"));
    QAction* copyLatex = directMenuActionWithText(copyMenu, QStringLiteral("Calculation as LaTeX"));
    QVERIFY(copyMathMl != nullptr);
    QVERIFY(copyLatex != nullptr);
    QCOMPARE(copyMathMl->isEnabled(), !latex.isEmpty());
    QCOMPARE(copyLatex->isEnabled(), !latex.isEmpty());
    if (latex.isEmpty())
        return;

    copyLatex->trigger();
    QCOMPARE(QApplication::clipboard()->text(), latex);

    copyMathMl->trigger();
    const QString mathMl = QApplication::clipboard()->text();
    QVERIFY(std::all_of(mathMl.cbegin(), mathMl.cend(), [](QChar ch) { return ch.unicode() < 0x80; }));
    QVERIFY(!mathMl.contains(QStringLiteral("note")));

    // All lines share one row, with the relation signs between them.
    QXmlStreamReader reader(mathMl);
    QVERIFY(reader.readNextStartElement());
    QCOMPARE(reader.name(), QLatin1String("math"));
    QCOMPARE(reader.namespaceUri(), QStringLiteral("http://www.w3.org/1998/Math/MathML"));
    QVERIFY(reader.readNextStartElement());
    QCOMPARE(reader.name(), QLatin1String("mrow"));
    QStringList rowOperators;
    while (reader.readNextStartElement()) {
        if (reader.name() == QLatin1String("mo"))
            rowOperators.append(reader.readElementText());
        else
            reader.skipCurrentElement();
    }
    QVERIFY2(!reader.hasError(), qPrintable(reader.errorString()));
    QCOMPARE(rowOperators, relations);

    QXmlStreamReader scan(mathMl);
    int mathElements = 0;
    while (!scan.atEnd()) {
        scan.readNext();
        if (!scan.isStartElement())
            continue;
        mathElements += scan.name() == QLatin1String("math");
        QVERIFY(scan.name() != QLatin1String("mtable"));
        QVERIFY(!scan.attributes().hasAttribute(QLatin1String("class")));
    }
    QVERIFY2(!scan.hasError(), qPrintable(scan.errorString()));
    QCOMPARE(mathElements, 1);
}

void TestDisplayUi::result_display_copies_expression_and_result_data()
{
    QTest::addColumn<bool>("failed");
    QTest::newRow("result") << false;
    QTest::newRow("failed") << true;
}

void TestDisplayUi::result_display_copies_expression_and_result()
{
    QFETCH(bool, failed);
    const QString oldClipboard = QApplication::clipboard()->text();
    const auto restoreClipboard = qScopeGuard([oldClipboard]() {
        QApplication::clipboard()->setText(oldClipboard);
    });

    Session session;
    const QString expression = failed ? QStringLiteral("1 / 0") : QStringLiteral("2 + 3");
    session.addHistoryEntry(HistoryEntry(expression, failed ? DMath::nan() : Quantity(5)));
    MenuTestResultDisplay display;
    display.resize(400, 200);
    display.setSession(&session);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));
    const QTextCursor expressionCursor(display.document()->firstBlock());
    QScopedPointer<QMenu> menu(display.createContextMenu(display.cursorRect(expressionCursor).center()));
    QMenu* copyMenu = directSubmenuWithTitle(menu.data(), QStringLiteral("Copy"));
    QVERIFY(copyMenu != nullptr);
    QAction* copyExpression = directMenuActionWithText(copyMenu, QStringLiteral("Expression"));
    QAction* copyResult = directMenuActionWithText(copyMenu, QStringLiteral("Result"));
    QVERIFY(copyExpression != nullptr);
    QVERIFY(copyResult != nullptr);
    QVERIFY(copyExpression->isEnabled());
    QCOMPARE(copyResult->isEnabled(), !failed);
    copyExpression->trigger();
    QCOMPARE(QApplication::clipboard()->text(), expression);
    if (!failed) {
        copyResult->trigger();
        QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("5"));
    }
}

void TestDisplayUi::result_display_context_menu_tracks_session_state_data()
{
    QTest::addColumn<bool>("hasCalculation");
    QTest::addColumn<bool>("isPrivate");
    QTest::newRow("empty") << false << false;
    QTest::newRow("calculation") << true << false;
    QTest::newRow("private-calculation") << true << true;
}

void TestDisplayUi::result_display_context_menu_tracks_session_state()
{
    QFETCH(bool, hasCalculation);
    QFETCH(bool, isPrivate);
    Session session;
    session.setPrivate(isPrivate);
    if (hasCalculation)
        session.addHistoryEntry(HistoryEntry(QStringLiteral("2 + 3"), Quantity(5)));
    MenuTestResultDisplay display;
    display.resize(400, 200);
    display.setSession(&session);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));
    const QTextCursor cursor(display.document()->firstBlock());
    QScopedPointer<QMenu> menu(display.createContextMenu(display.cursorRect(cursor).center()));
    QMenu* copyMenu = directSubmenuWithTitle(menu.data(), QStringLiteral("Copy"));
    QVERIFY(copyMenu != nullptr);
    QCOMPARE(copyMenu->isEnabled(), hasCalculation);
    const QString selectAllText = QStringLiteral("Select All\t")
        + QKeySequence(QKeySequence::SelectAll).toString(QKeySequence::NativeText);
    QAction* selectAll = directMenuActionWithText(menu.data(), selectAllText);
    QVERIFY(selectAll != nullptr);
    QCOMPARE(selectAll->isEnabled(), hasCalculation);
    QMenu* sessionMenu = directSubmenuWithTitle(menu.data(), QStringLiteral("Session"));
    QVERIFY(sessionMenu != nullptr);
    QAction* privacyAction = directMenuActionWithText(sessionMenu,
        isPrivate ? QStringLiteral("Keep") : QStringLiteral("Make Private..."));
    QVERIFY(privacyAction != nullptr);
    QVERIFY(directMenuActionWithText(sessionMenu,
        isPrivate ? QStringLiteral("Make Private...") : QStringLiteral("Keep")) == nullptr);
    QSignalSpy privacySpy(&display, &ResultDisplay::convertSessionPrivacyRequested);
    privacyAction->trigger();
    QCOMPARE(privacySpy.count(), 1);
    QAction* openAction = directMenuActionWithText(sessionMenu, QStringLiteral("Open..."));
    QVERIFY(openAction != nullptr);
    QSignalSpy openSpy(&display, &ResultDisplay::openSessionRequested);
    openAction->trigger();
    QCOMPARE(openSpy.count(), 1);
}

void TestDisplayUi::result_display_context_menu_copies_selection()
{
    const QString oldClipboard = QApplication::clipboard()->text();
    const auto restoreClipboard = qScopeGuard([oldClipboard]() {
        QApplication::clipboard()->setText(oldClipboard);
    });
    Session session;
    session.addHistoryEntry(HistoryEntry(QStringLiteral("2 + 3"), Quantity(5)));
    MenuTestResultDisplay display;
    display.resize(400, 200);
    display.setSession(&session);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));
    QTextCursor cursor(display.document()->firstBlock());
    cursor.select(QTextCursor::BlockUnderCursor);
    display.setTextCursor(cursor);
    QScopedPointer<QMenu> menu(display.createContextMenu(display.cursorRect(cursor).center()));
    QMenu* copyMenu = directSubmenuWithTitle(menu.data(), QStringLiteral("Copy"));
    QVERIFY(copyMenu != nullptr);
    QAction* selectionAction = directMenuActionWithText(copyMenu, QStringLiteral("Selection\t")
        + QKeySequence(QKeySequence::Copy).toString(QKeySequence::NativeText));
    QVERIFY(selectionAction != nullptr);
    QVERIFY(selectionAction->isEnabled());
    selectionAction->trigger();
    QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("2 + 3"));
    QCOMPARE(display.textCursor().selectedText(), QStringLiteral("2 + 3"));
    QAction* selectAll = directMenuActionWithText(menu.data(), QStringLiteral("Select All\t")
        + QKeySequence(QKeySequence::SelectAll).toString(QKeySequence::NativeText));
    QVERIFY(selectAll != nullptr);
    selectAll->trigger();
    QCOMPARE(display.textCursor().selectionStart(), 0);
    QCOMPARE(display.textCursor().selectionEnd(), display.document()->characterCount() - 1);
}

void TestDisplayUi::result_display_remove_menu_targets_clicked_calculation()
{
    Session session;
    for (int i = 0; i < 3; ++i)
        session.addHistoryEntry(HistoryEntry(QString::number(i), Quantity(i)));
    MenuTestResultDisplay display;
    display.resize(400, 300);
    display.setSession(&session);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));
    QTextCursor clicked = display.document()->find(QStringLiteral("1"));
    QVERIFY(!clicked.isNull());
    QScopedPointer<QMenu> menu(display.createContextMenu(display.cursorRect(clicked).center()));
    QMenu* removeMenu = directSubmenuWithTitle(menu.data(), QStringLiteral("Remove"));
    QVERIFY(removeMenu != nullptr);
    QSignalSpy removeSpy(&display, &ResultDisplay::removeHistoryEntryRequested);
    QSignalSpy aboveSpy(&display, &ResultDisplay::removeHistoryEntriesAboveRequested);
    QSignalSpy belowSpy(&display, &ResultDisplay::removeHistoryEntriesBelowRequested);
    const QList<QSignalSpy*> spies = {&removeSpy, &aboveSpy, &belowSpy};
    const QStringList labels = {QStringLiteral("This Calculation"), QStringLiteral("All Calculations Above"),
                                QStringLiteral("All Calculations Below")};
    for (int i = 0; i < labels.size(); ++i) {
        QAction* action = directMenuActionWithText(removeMenu, labels.at(i));
        QVERIFY(action != nullptr);
        action->trigger();
        for (int j = 0; j < spies.size(); ++j) {
            QCOMPARE(spies.at(j)->count(), i == j ? 1 : 0);
            if (i == j)
                QCOMPARE(spies.at(j)->first().first().toInt(), 1);
            spies.at(j)->clear();
        }
    }
}

void TestDisplayUi::result_display_hover_action_badges_trigger_when_clicked()
{
    BadgeTestResultDisplay display;
    Session session;
    session.addHistoryEntry(HistoryEntry(QStringLiteral("120 / 8"), Quantity(15)));
    display.setSession(&session);
    display.resize(420, 120);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));

    const QRect copyRect = display.copyBadgeRect(0);
    const QRect editRect = display.editBadgeRect(0);
    const QRect settingsRect = display.settingsBadgeRect(0);
    const QRect removeRect = display.removeBadgeRect(0);
    QVERIFY(copyRect.isValid());
    QVERIFY(editRect.isValid());
    QVERIFY(settingsRect.isValid());
    QVERIFY(removeRect.isValid());

    QApplication::clipboard()->clear();
    QTest::mouseMove(display.viewport(), copyRect.center());
    QTest::mouseClick(display.viewport(), Qt::LeftButton, Qt::NoModifier, copyRect.center());
    QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("15"));

    QSignalSpy editSpy(&display, &ResultDisplay::editHistoryEntryRequested);
    QTest::mouseMove(display.viewport(), editRect.center());
    QTest::mouseClick(display.viewport(), Qt::LeftButton, Qt::NoModifier, editRect.center());
    QCOMPARE(editSpy.count(), 1);
    QCOMPARE(editSpy.takeFirst().at(0).toInt(), 0);

    QSignalSpy settingsSpy(&display, &ResultDisplay::editHistoryEntryContextRequested);
    QTest::mouseMove(display.viewport(), settingsRect.center());
    QTest::mouseClick(display.viewport(), Qt::LeftButton, Qt::NoModifier, settingsRect.center());
    QCOMPARE(settingsSpy.count(), 1);
    QCOMPARE(settingsSpy.takeFirst().at(0).toInt(), 0);

    QSignalSpy removeSpy(&display, &ResultDisplay::removeHistoryEntryRequested);
    QTest::mouseMove(display.viewport(), removeRect.center());
    QTest::mouseClick(display.viewport(), Qt::LeftButton, Qt::NoModifier, removeRect.center());
    QCOMPARE(removeSpy.count(), 1);
    QCOMPARE(removeSpy.takeFirst().at(0).toInt(), 0);
}

void TestDisplayUi::result_display_history_move_uses_badges_and_focused_entry()
{
    BadgeTestResultDisplay display;
    Session session;
    session.addHistoryEntry(HistoryEntry(QStringLiteral("1"), Quantity(1)));
    session.addHistoryEntry(HistoryEntry(QStringLiteral("2"), Quantity(2)));
    display.setSession(&session);
    display.resize(420, 160);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));

    QSignalSpy moveSpy(&display, &ResultDisplay::moveHistoryEntryRequested);
    QVERIFY(!display.moveBadgeRect(0, -1).isValid());
    QVERIFY(!display.moveBadgeRect(1, 1).isValid());
    const QRect up = display.moveBadgeRect(1, -1);
    QVERIFY(up.isValid());
    QTest::mouseMove(display.viewport(), up.center());
    QTest::mouseClick(display.viewport(), Qt::LeftButton, Qt::NoModifier, up.center());
    QCOMPARE(moveSpy.count(), 1);
    QCOMPARE(moveSpy.takeFirst(), QVariantList({1, -1}));

    display.focusHistoryEntry(0);
    QTRY_VERIFY(display.hasFocus());
    QTest::keyClick(&display, Qt::Key_Up, Qt::AltModifier | Qt::ShiftModifier);
    QCOMPARE(moveSpy.count(), 0);
    QTest::keyClick(&display, Qt::Key_Down, Qt::AltModifier | Qt::ShiftModifier);
    QCOMPARE(moveSpy.count(), 1);
    QCOMPARE(moveSpy.takeFirst(), QVariantList({0, 1}));
}

void TestDisplayUi::history_insert_and_move_refresh_the_main_window()
{
    MainWindow window(false);
    ResultDisplay* display = window.findChild<ResultDisplay*>();
    QVERIFY(display && display->session());
    const Session* session = display->session();
    QVERIFY(evaluateInWindow(window, QStringLiteral("wert_a = 2")));
    QVERIFY(evaluateInWindow(window, QStringLiteral("wert_a + 3")));
    QVERIFY(evaluateInWindow(window, QStringLiteral("wert_a = 10")));
    QCOMPARE(session->historySize(), 3);

    emit display->moveHistoryEntryRequested(2, -1);
    QCOMPARE(session->historyEntryAt(2).result(), Quantity(13));
    QVERIFY(display->toPlainText().contains(QStringLiteral("= 13")));

    QTimer::singleShot(0, &window, []() {
        if (auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget())) {
            dialog->setTextValue(QStringLiteral("? Explanation"));
            dialog->accept();
        }
    });
    emit display->insertHistoryExpressionRequested(2);
    QCOMPARE(session->historySize(), 4);
    QCOMPARE(session->historyEntryAt(2).expr(), QStringLiteral("? Explanation"));
    const QString rendered = display->toPlainText();
    QVERIFY(rendered.contains(QStringLiteral("Explanation")));
    QCOMPARE(rendered.count(QStringLiteral("= 13")), 1);
    QVERIFY(rendered.indexOf(QStringLiteral("Explanation")) < rendered.indexOf(QStringLiteral("= 13")));
}

void TestDisplayUi::result_display_scroll_to_bottom_button_stays_inside_viewport_data()
{
    QTest::addColumn<bool>("modern");
    QTest::addColumn<bool>("loadBeforeShow");
    QTest::newRow("classic-restored-history") << false << true;
    QTest::newRow("modern-restored-history") << true << true;
    QTest::newRow("classic-new-history") << false << false;
    QTest::newRow("modern-new-history") << true << false;
}

void TestDisplayUi::result_display_scroll_to_bottom_button_stays_inside_viewport()
{
    QFETCH(bool, modern);
    QFETCH(bool, loadBeforeShow);
    Settings::instance()->editorDisplayStyle = modern
        ? Settings::EditorDisplayModern : Settings::EditorDisplayClassic;
    Session session;
    for (int i = 0; i < 40; ++i)
        session.addHistoryEntry(HistoryEntry(QString(150, QLatin1Char('1')), Quantity(i)));

    ResultDisplay display;
    display.resize(360, 160);
    if (loadBeforeShow)
        display.setSession(&session);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));
    if (!loadBeforeShow) {
        QVERIFY(!display.verticalScrollBar()->isVisible());
        display.setSession(&session);
    }

    QScrollBar* verticalBar = display.verticalScrollBar();
    QToolButton* button = display.findChild<QToolButton*>(QStringLiteral("ScrollToBottomButton"));
    QVERIFY(button != nullptr);
    QTRY_VERIFY(verticalBar->isVisible());
    QVERIFY(verticalBar->maximum() > verticalBar->minimum());
    verticalBar->setValue(verticalBar->minimum());
    QTRY_VERIFY(button->isVisible());

    const auto verifyButtonGeometry = [&]() {
        const QRect buttonRect(button->mapTo(&display, QPoint()), button->size());
        const QRect viewportRect(display.viewport()->mapTo(&display, QPoint()),
                                 display.viewport()->size());
        QVERIFY(viewportRect.contains(buttonRect));
        QVERIFY(buttonRect.right() < viewportRect.right());
        QVERIFY(buttonRect.bottom() < viewportRect.bottom());
        for (QScrollBar* bar : {verticalBar, display.horizontalScrollBar()}) {
            if (bar->isVisible()) {
                const QRect barRect(bar->mapTo(&display, QPoint()), bar->size());
                QVERIFY2(!buttonRect.intersects(barRect),
                         qPrintable(QStringLiteral("Button (%1,%2 %3x%4) overlaps %5 scrollbar (%6,%7 %8x%9)")
                             .arg(buttonRect.x()).arg(buttonRect.y())
                             .arg(buttonRect.width()).arg(buttonRect.height())
                             .arg(bar->orientation() == Qt::Vertical ? QStringLiteral("vertical")
                                                                    : QStringLiteral("horizontal"))
                             .arg(barRect.x()).arg(barRect.y()).arg(barRect.width()).arg(barRect.height())));
            }
        }
    };
    QCoreApplication::processEvents();
    verifyButtonGeometry();

    // A horizontal scrollbar also reduces the space available to the button.
    display.setLineWrapMode(QPlainTextEdit::NoWrap);
    QTRY_VERIFY(display.horizontalScrollBar()->isVisible());
    verifyButtonGeometry();
    for (const QSize& size : {QSize(240, 110), QSize(640, 300)}) {
        display.resize(size);
        QCoreApplication::processEvents();
        QVERIFY(button->isVisible());
        verifyButtonGeometry();
    }

    QTest::mouseClick(button, Qt::LeftButton);
    QTRY_COMPARE(verticalBar->value(), verticalBar->maximum());
    QTRY_VERIFY(!button->isVisible());
    verticalBar->setValue(verticalBar->minimum());
    QTRY_VERIFY(button->isVisible());

    display.clear();
    QTRY_VERIFY(!verticalBar->isVisible());
    QVERIFY(!button->isVisible());
}

void TestDisplayUi::result_display_scroll_to_bottom_button_uses_custom_tooltip()
{
    ResultDisplay display;
    const QColor popupBackground(QStringLiteral("#45465f"));
    const QColor popupForeground(QStringLiteral("#f0ecff"));
    const QColor popupOutline(QStringLiteral("#696a80"));
    display.setThemeToolTipColors(popupBackground, popupForeground, popupOutline);
    display.resize(360, 160);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));

    Quantity value;
    for (int i = 0; i < 40; ++i)
        display.append(QStringLiteral("123456789012345678901234567890"), value);

    QScrollBar* scrollBar = display.verticalScrollBar();
    QVERIFY(scrollBar->maximum() > scrollBar->minimum());
    scrollBar->setValue(scrollBar->minimum());
    QCoreApplication::processEvents();

    QToolButton* scrollToBottomButton =
        display.findChild<QToolButton*>(QStringLiteral("ScrollToBottomButton"));
    QVERIFY(scrollToBottomButton != nullptr);
    QTRY_VERIFY(scrollToBottomButton->isVisible());
    QCOMPARE(scrollToBottomButton->toolTip(), QString());

    const QPoint buttonCenter = scrollToBottomButton->rect().center();
    QMouseEvent moveEvent(QEvent::MouseMove,
                          QPointF(buttonCenter),
                          QPointF(scrollToBottomButton->mapToGlobal(buttonCenter)),
                          Qt::NoButton,
                          Qt::NoButton,
                          Qt::NoModifier);
    QCoreApplication::sendEvent(scrollToBottomButton, &moveEvent);

    QFrame* actionPopup = display.findChild<QFrame*>(QStringLiteral("resultActionPopup"));
    QTRY_VERIFY(actionPopup != nullptr && actionPopup->isVisible());
    QLabel* actionPopupLabel =
        actionPopup->findChild<QLabel*>(QStringLiteral("resultActionPopupLabel"));
    QVERIFY(actionPopupLabel != nullptr);
    QCOMPARE(actionPopupLabel->text(), QStringLiteral("Scroll to bottom"));
    QVERIFY(actionPopup->styleSheet().contains(popupBackground.name()));
    QVERIFY(actionPopup->styleSheet().contains(popupForeground.name()));
    QVERIFY(actionPopup->styleSheet().contains(QStringLiteral("border: %1px solid %2")
                                                   .arg(UiConfig::PopupOutlineStrokeWidth)
                                                   .arg(popupOutline.name())));
    QVERIFY(!actionPopup->mask().isEmpty());
    QVERIFY(actionPopup->testAttribute(Qt::WA_TransparentForMouseEvents));

    QEvent leaveEvent(QEvent::Leave);
    QCoreApplication::sendEvent(scrollToBottomButton, &leaveEvent);
    QTRY_VERIFY(actionPopup == nullptr || !actionPopup->isVisible());
}

void TestDisplayUi::result_display_context_menu_hides_main_menu_when_menu_bar_visible()
{
    MainWindowStateGuard guard;
    guard.settings->menuAppearance = Settings::MenuAppearanceSpeedCrunch;
    QMainWindow window;
    window.menuBar()->setNativeMenuBar(false);
    window.menuBar()->addMenu(QStringLiteral("File"))->addAction(QStringLiteral("Dummy"));
    MenuTestResultDisplay* display = new MenuTestResultDisplay(&window);
    display->setThemeInteractionColors(QColor(QStringLiteral("#333333")),
                                       QColor(QStringLiteral("#5588ff")),
                                       QColor(QStringLiteral("#111111")),
                                       QColor(QStringLiteral("#eeeeee")),
                                       QColor(QStringLiteral("#222222")),
                                       QColor(QStringLiteral("#ffffff")));
    window.setCentralWidget(display);
    window.resize(360, 180);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    QVERIFY(window.menuBar()->isVisible());
    QVERIFY(!contextMenuContainsMainMenu(display));
    QSignalSpy importSessionSpy(display, &ResultDisplay::importSessionRequested);
    QSignalSpy exportJsonSpy(display, &ResultDisplay::exportSessionJsonRequested);
    QSignalSpy exportPlainTextSpy(display, &ResultDisplay::exportSessionPlainTextRequested);
    QSignalSpy exportHtmlSpy(display, &ResultDisplay::exportSessionHtmlRequested);
    QSignalSpy exportMathMlSpy(display, &ResultDisplay::exportSessionMathMlRequested);
    QSignalSpy exportLatexSpy(display, &ResultDisplay::exportSessionLatexRequested);
    QSignalSpy exportPdfSpy(display, &ResultDisplay::exportSessionPdfRequested);

    QMenu* menu = display->createContextMenu(display->rect().center());
    QMenu* sessionMenu = directSubmenuWithTitle(menu, QStringLiteral("Session"));
    QVERIFY(sessionMenu != nullptr);
    QAction* importAction = directMenuActionWithText(sessionMenu, QStringLiteral("&Import..."));
    QVERIFY(importAction != nullptr);
    QMenu* exportMenu = directSubmenuWithTitle(sessionMenu, QStringLiteral("&Export"));
    QVERIFY(exportMenu != nullptr);
    QVERIFY(directMenuActionWithText(exportMenu, QStringLiteral("JSON")) != nullptr);
    QVERIFY(directMenuActionWithText(exportMenu, QStringLiteral("Plain &text")) != nullptr);
    QVERIFY(directMenuActionWithText(exportMenu, QStringLiteral("&HTML")) != nullptr);
    QMenu* mathMlMenu = directSubmenuWithTitle(exportMenu, QStringLiteral("&MathML"));
    QVERIFY(mathMlMenu != nullptr);
    QAction* printAction = directMenuActionWithText(mathMlMenu, QStringLiteral("&Print-friendly"));
    QAction* themeAction = directMenuActionWithText(mathMlMenu, QStringLiteral("&Current Theme"));
    QVERIFY(printAction && themeAction);
    QAction* latexAction = directMenuActionWithText(exportMenu, QStringLiteral("&LaTeX"));
    QVERIFY(latexAction != nullptr);
    QAction* pdfAction = directMenuActionWithText(exportMenu, QStringLiteral("&PDF"));
    QVERIFY(pdfAction != nullptr);

    importAction->trigger();
    directMenuActionWithText(exportMenu, QStringLiteral("JSON"))->trigger();
    directMenuActionWithText(exportMenu, QStringLiteral("Plain &text"))->trigger();
    directMenuActionWithText(exportMenu, QStringLiteral("&HTML"))->trigger();
    printAction->trigger();
    themeAction->trigger();
    latexAction->trigger();
    pdfAction->trigger();
    QCOMPARE(importSessionSpy.size(), 1);
    QCOMPARE(exportLatexSpy.size(), 1);
    QCOMPARE(exportPdfSpy.size(), 1);
    QCOMPARE(exportJsonSpy.size(), 1);
    QCOMPARE(exportPlainTextSpy.size(), 1);
    QCOMPARE(exportHtmlSpy.size(), 1);
    QCOMPARE(exportMathMlSpy.size(), 2);
    QCOMPARE(exportMathMlSpy.at(0).at(0).toBool(), false);
    QCOMPARE(exportMathMlSpy.at(1).at(0).toBool(), true);

    QVERIFY(menu->styleSheet().contains(QStringLiteral("#111111")));
    QVERIFY(menu->styleSheet().contains(QStringLiteral("#eeeeee")));
    QVERIFY(menu->styleSheet().contains(QStringLiteral("#222222")));
    QVERIFY(menu->styleSheet().contains(QStringLiteral("#ffffff")));
    QVERIFY(menu->styleSheet().contains(QStringLiteral("border-radius: 8px")));
    delete menu;

    window.menuBar()->hide();
    QVERIFY(!window.menuBar()->isVisible());
    QVERIFY(contextMenuContainsMainMenu(display));
}

int main(int argc, char** argv)
{
    return UiTestFixture::run<TestDisplayUi>(argc, argv);
}

namespace {

QVector<QTextCharFormat> characterFormats(const QTextBlock& block)
{
    QVector<QTextCharFormat> formats(block.length());
    for (const QTextLayout::FormatRange& range : block.layout()->formats()) {
        for (int i = range.start; i < range.start + range.length && i < formats.size(); ++i)
            formats[i] = range.format;
    }
    return formats;
}

struct DisplayedBlock
{
    QString text;
    QVector<QTextCharFormat> formats;
    bool operator==(const DisplayedBlock& other) const
    {
        return text == other.text && formats == other.formats;
    }
};

QVector<DisplayedBlock> displayedBlocks(const ResultDisplay& display)
{
    QVector<DisplayedBlock> blocks;
    for (QTextBlock block = display.document()->firstBlock(); block.isValid(); block = block.next())
        blocks.append({block.text(), characterFormats(block)});
    return blocks;
}

// Where each stacked line of a calculation starts in its inline row, and the
// row itself: expression, results, then the expression's comment.
struct InlineRow
{
    QString text;
    QVector<int> lineStarts;
    int commentStart = -1;
    int commentSourceStart = -1;
};

InlineRow inlineRowForLines(const QStringList& lines)
{
    InlineRow row;
    const auto append = [&row](const QString& part) {
        if (part.isEmpty())
            return -1;
        if (!row.text.isEmpty())
            row.text += QLatin1Char(' ');
        const int start = row.text.size();
        row.text += part;
        return start;
    };
    const QString& expression = lines.first();
    const int comment = expression.indexOf(QLatin1Char('?'));
    row.lineStarts.append(append(expression.left(comment < 0 ? expression.size() : comment).trimmed()));
    for (int i = 1; i < lines.size(); ++i)
        row.lineStarts.append(append(lines.at(i)));
    if (comment >= 0) {
        row.commentSourceStart = comment;
        row.commentStart = append(expression.mid(comment));
    }
    return row;
}

// The lines of each calculation, without the blank lines between them.
QVector<QStringList> stackedCalculations(const QVector<DisplayedBlock>& blocks)
{
    QVector<QStringList> calculations(1);
    for (const DisplayedBlock& block : blocks) {
        if (!block.text.isEmpty())
            calculations.last().append(block.text);
        else if (!calculations.last().isEmpty())
            calculations.append(QStringList());
    }
    if (calculations.last().isEmpty())
        calculations.removeLast();
    return calculations;
}

// The text of the display, as toPlainText() writes it.
QString inlineRows(const QVector<QStringList>& calculations)
{
    QStringList rows;
    for (const QStringList& lines : calculations)
        rows << inlineRowForLines(lines).text << QString();
    return rows.join(QLatin1Char('\n')).replace(QChar::Nbsp, QLatin1Char(' '));
}

// The display lines of a calculation. With comments above, the comment of the
// expression comes first, unless the calculation is only a comment.
QStringList displayedCalculation(const QStringList& lines, bool inlineResults, bool commentsAbove)
{
    QStringList shown;
    QStringList calculation = lines;
    const int comment = lines.first().indexOf(QLatin1Char('?'));
    if (commentsAbove && comment >= 0 && !lines.first().left(comment).trimmed().isEmpty()) {
        shown << lines.first().mid(comment);
        calculation.first() = lines.first().left(comment).trimmed();
    }
    if (inlineResults)
        shown << inlineRowForLines(calculation).text;
    else
        shown << calculation;
    return shown;
}

QString displayedText(const QVector<QStringList>& calculations, bool inlineResults, bool commentsAbove)
{
    QStringList text;
    for (const QStringList& lines : calculations)
        text << displayedCalculation(lines, inlineResults, commentsAbove) << QString();
    return text.join(QLatin1Char('\n')).replace(QChar::Nbsp, QLatin1Char(' '));
}

// Evaluates an expression and adds it to the session with the lines the
// display shows for it.
QStringList addEvaluatedEntry(Session& session, const QString& expression)
{
    Evaluator* evaluator = session.evaluator();
    evaluator->setExpression(expression);
    const Quantity value = evaluator->evalUpdateAns();
    HistoryEntry entry(expression, value, evaluator->interpretedExpression());
    QStringList lines = ResultLineFormatUtils::formatResultLinesForDisplay(
        expression, entry.interpretedExpr(), value, true, true, evaluator);
    if (value.isNan())
        lines = QStringList({lines.value(0, expression)});
    entry.setRenderedLines(lines);
    session.addHistoryEntry(entry);
    return lines;
}

} // namespace

void TestDisplayUi::inline_results_highlight_like_stacked_lines_data()
{
    QTest::addColumn<QString>("expression");
    for (const char* expression : {"120/8", "2*cos(pi)+2*cos(pi)", "2*cos(pi)*sin(pi)*cos(pi)",
                                   "a=1/3 ? cos(pi) = comment", "1:120:3600", "1234567*1000",
                                   "2[metre]/3[second]", "pi[rad] -> [degree]", "1+i", "{1;2;3}",
                                   "sqrt(2) ? root", "1/0 ? fails", "? only a note"})
        QTest::newRow(expression) << QString::fromLatin1(expression);
}

void TestDisplayUi::inline_results_highlight_like_stacked_lines()
{
    QFETCH(QString, expression);
    Settings* settings = Settings::instance();
    settings->simplifyResultExpressions = true;
    settings->complexNumbers = true;
    settings->multipleResultLinesEnabled = true;
    settings->secondaryResultEnabled = true;
    settings->alternativeResultFormat = 'e';
    settings->numberFormatStyle = Settings::NumberFormatSIDot;
    settings->applyNumberFormatStyle();
    settings->digitGroupSpacing = Settings::DigitGroupSpacingLarge;

    Session session;
    session.addHistoryEntry(HistoryEntry(QStringLiteral("2 + 3"), Quantity(5)));
    const QStringList lines = addEvaluatedEntry(session, expression);
    session.addHistoryEntry(HistoryEntry(QStringLiteral("7 + 8"), Quantity(15)));

    ResultDisplay display;
    display.setSession(&session);
    const QString stackedText = display.toPlainText();
    const QVector<DisplayedBlock> stacked = displayedBlocks(display);
    const QVector<QStringList> calculations = stackedCalculations(stacked);
    QCOMPARE(calculations.size(), 3);
    QCOMPARE(calculations.at(1), lines);
    const int firstLine = calculations.first().size() + 1;

    display.setInlineResults(true);
    QVERIFY(display.hasInlineResults());
    QCOMPARE(display.toPlainText(), inlineRows(calculations));

    // Each part of the row has the formats of its stacked line.
    const InlineRow row = inlineRowForLines(lines);
    const QTextBlock rowBlock = display.document()->findBlockByNumber(2);
    QCOMPARE(rowBlock.text(), row.text);
    const QVector<QTextCharFormat> rowFormats = characterFormats(rowBlock);
    const auto* rowData = dynamic_cast<SyntaxHighlightBlockData*>(rowBlock.userData());
    QVERIFY(rowData);
    for (int line = 0; line < lines.size(); ++line) {
        const DisplayedBlock& source = stacked.at(firstLine + line);
        const int start = row.lineStarts.at(line);
        const int length = line == 0 && row.commentSourceStart >= 0
            ? source.text.left(row.commentSourceStart).trimmed().size() : source.text.size();
        if (start < 0)
            continue;
        for (int i = 0; i < length; ++i)
            QVERIFY2(rowFormats.at(start + i) == source.formats.at(i),
                     qPrintable(QStringLiteral("line %1, character %2 of %3").arg(line).arg(i).arg(source.text)));
    }
    if (row.commentStart >= 0) {
        const DisplayedBlock& source = stacked.at(firstLine);
        const QColor comment = rowFormats.at(row.commentStart).foreground().color();
        QCOMPARE(comment, source.formats.at(row.commentSourceStart).foreground().color());
        for (int i = row.commentStart; i < row.text.size(); ++i)
            QCOMPARE(rowFormats.at(i).foreground().color(), comment);
    }

    display.refreshLastHistoryEntry();
    QCOMPARE(display.toPlainText(), inlineRows(calculations));
    QCOMPARE(characterFormats(display.document()->findBlockByNumber(2)), rowFormats);

    display.setInlineResults(false);
    QCOMPARE(display.toPlainText(), stackedText);
    QVERIFY(displayedBlocks(display) == stacked);
}

void TestDisplayUi::inline_results_keep_exports_and_saved_lines()
{
    Settings::instance()->simplifyResultExpressions = true;
    Session session;
    const QVector<QStringList> calculations{
        {QStringLiteral("120 / 8"), QStringLiteral("= 15")},
        {QStringLiteral("1:120:3600"), QStringLiteral("= 4:00:00"), QStringLiteral("= 14400 s")},
        {QStringLiteral("1/2 ? half"), QStringLiteral("= 1/2"), QStringLiteral("≈ 0.5")},
        {QStringLiteral("1 / 0")},
        {QStringLiteral("? only a note")}};
    for (const QStringList& lines : calculations) {
        HistoryEntry entry(lines.first(), lines.size() > 1 ? Quantity(1) : DMath::nan());
        entry.setRenderedLines(lines);
        session.addHistoryEntry(entry);
    }
    QJsonObject savedBefore;
    session.serialize(savedBefore);

    ResultDisplay display;
    display.setSession(&session);
    const QString stackedText = display.toPlainText();
    const QString mathMl = display.exportMathMl(false);
    const QString themedMathMl = display.exportMathMl(true);
    const QString latex = display.exportLatex();
    QCOMPARE(QTextDocumentFragment::fromHtml(display.exportHtml()).toPlainText(), stackedText);

    display.setInlineResults(true);
    const QString inlineText = inlineRows(calculations);
    QCOMPARE(display.toPlainText(), inlineText);
    QCOMPARE(inlineText.section(QLatin1Char('\n'), 4, 4), QStringLiteral("1/2 = 1/2 ≈ 0.5 ? half"));
    // HTML and plain text show the rows, as the display does. MathML and
    // LaTeX typeset the saved lines, so they do not change.
    QCOMPARE(QTextDocumentFragment::fromHtml(display.exportHtml()).toPlainText(), inlineText);
    QCOMPARE(display.exportMathMl(false), mathMl);
    QCOMPARE(display.exportMathMl(true), themedMathMl);
    QCOMPARE(display.exportLatex(), latex);

    QJsonObject savedAfter;
    session.serialize(savedAfter);
    QCOMPARE(savedAfter, savedBefore);
    Session restored;
    QVERIFY(restored.deSerialize(savedAfter, false));
    ResultDisplay restoredDisplay;
    restoredDisplay.setInlineResults(true);
    restoredDisplay.setSession(&restored);
    QCOMPARE(restoredDisplay.toPlainText(), inlineText);
    restoredDisplay.setInlineResults(false);
    QCOMPARE(restoredDisplay.toPlainText(), stackedText);
}

void TestDisplayUi::inline_results_copy_and_reuse_calculation_parts()
{
    const QString oldClipboard = QApplication::clipboard()->text();
    const auto restoreClipboard = qScopeGuard([oldClipboard]() {
        QApplication::clipboard()->setText(oldClipboard);
    });
    const QStringList lines({QStringLiteral("lim(sin(x)/x;0;-1) ? the note"), QStringLiteral("= √2/3"),
                             QStringLiteral("≈ 0.4714")});
    Session session;
    session.addHistoryEntry(HistoryEntry(QStringLiteral("2 + 3"), Quantity(5)));
    HistoryEntry entry(lines.first(), Quantity(7));
    entry.setRenderedLines(lines);
    session.addHistoryEntry(entry);
    session.addHistoryEntry(HistoryEntry(QStringLiteral("7 + 8"), Quantity(15)));

    MenuTestResultDisplay display;
    display.resize(640, 350);
    display.setSession(&session);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));

    const auto copyMenuTexts = [&display](const QPoint& point) {
        QScopedPointer<QMenu> menu(display.createContextMenu(point));
        QMenu* copyMenu = directSubmenuWithTitle(menu.data(), QStringLiteral("Copy"));
        QStringList copied;
        for (const QString& label : {QStringLiteral("Expression"), QStringLiteral("Result"),
                                     QStringLiteral("Calculation"), QStringLiteral("Calculation as Single Line"),
                                     QStringLiteral("Calculation as MathML"), QStringLiteral("Calculation as LaTeX")}) {
            QAction* action = copyMenu ? directMenuActionWithText(copyMenu, label) : nullptr;
            if (action == nullptr || !action->isEnabled()) {
                copied.append(QStringLiteral("missing ") + label);
                continue;
            }
            QApplication::clipboard()->setText(QStringLiteral("unchanged"));
            action->trigger();
            copied.append(QApplication::clipboard()->text());
        }
        return copied;
    };
    const QTextCursor stackedExpression = display.document()->find(QStringLiteral("lim("));
    QVERIFY(!stackedExpression.isNull());
    const QStringList stackedCopies = copyMenuTexts(display.cursorRect(stackedExpression).center());

    display.setInlineResults(true);
    const QString row = QStringLiteral("lim(sin(x)/x;0;-1) = √2/3 ≈ 0.4714 ? the note");
    const QTextCursor rowCursor = display.document()->find(row);
    QVERIFY(!rowCursor.isNull());
    const QTextBlock rowBlock = rowCursor.block();
    const auto pointAt = [&display, &rowBlock](int position) {
        QTextCursor cursor(rowBlock);
        cursor.setPosition(rowBlock.position() + position);
        return display.cursorRect(cursor).center() + QPoint(2, 0);
    };
    const QStringList inlineCopies = copyMenuTexts(pointAt(row.indexOf(QStringLiteral("0.4714"))));
    QCOMPARE(inlineCopies.size(), stackedCopies.size());
    QCOMPARE(stackedCopies.at(2), lines.join(QLatin1Char('\n')));
    for (int i = 0; i < inlineCopies.size(); ++i) {
        // The calculation is copied as shown. Other copies do not change.
        if (i == 2 || i == 3)
            QCOMPARE(inlineCopies.at(i), row);
        else
            QCOMPARE(inlineCopies.at(i), stackedCopies.at(i));
    }

    // Double-clicking a part selects it and reuses it as on its own line.
    QSignalSpy selected(&display, &ResultDisplay::expressionSelected);
    const auto doubleClick = [&display, &rowBlock, &pointAt](int position) {
        // The first press of a double-click puts the cursor there.
        QTextCursor cursor(rowBlock);
        cursor.setPosition(rowBlock.position() + position + 1);
        display.setTextCursor(cursor);
        QTest::mouseDClick(display.viewport(), Qt::LeftButton, Qt::NoModifier, pointAt(position));
    };
    doubleClick(row.indexOf(QStringLiteral("sin")));
    QCOMPARE(selected.size(), 1);
    QCOMPARE(selected.takeFirst().at(0).toString(), entry.expr());
    QCOMPARE(display.textCursor().selectedText(), QStringLiteral("lim(sin(x)/x;0;-1)"));
    doubleClick(row.indexOf(QStringLiteral("note")));
    QCOMPARE(selected.size(), 1);
    QCOMPARE(selected.takeFirst().at(0).toString(), entry.expr());
    QCOMPARE(display.textCursor().selectedText(), QStringLiteral("? the note"));
    doubleClick(row.indexOf(QStringLiteral("0.47")));
    QCOMPARE(selected.size(), 1);
    QCOMPARE(selected.takeFirst().at(0).toString(), QStringLiteral("7"));
    QCOMPARE(display.textCursor().selectedText(), QStringLiteral("≈ 0.4714"));

    // A selection across parts reads like a selection across lines.
    QTextCursor selection(rowBlock);
    selection.setPosition(rowBlock.position() + row.indexOf(QStringLiteral("x)/x")));
    selection.setPosition(rowBlock.position() + row.indexOf(QStringLiteral(".47")), QTextCursor::KeepAnchor);
    display.setTextCursor(selection);
    const QString paragraph(QChar::ParagraphSeparator);
    QCOMPARE(display.selectedTextByLine(),
             QStringLiteral("x)/x;0;-1)") + paragraph + QStringLiteral("= √2/3") + paragraph + QStringLiteral("≈ 0"));
    selection.setPosition(rowBlock.position() + row.indexOf(QStringLiteral("√2")));
    selection.setPosition(rowBlock.position() + row.indexOf(QStringLiteral(" ≈")), QTextCursor::KeepAnchor);
    display.setTextCursor(selection);
    QCOMPARE(display.selectedTextByLine(), QStringLiteral("√2/3"));
    display.setInlineResults(false);
    QCOMPARE(display.selectedTextByLine(), display.textCursor().selectedText());
}

void TestDisplayUi::inline_results_follow_history_changes()
{
    Session session;
    session.setHistoryLimit(4);
    for (int i = 1; i <= 3; ++i)
        session.addHistoryEntry(HistoryEntry(QStringLiteral("%1 + 1").arg(i), Quantity(i + 1)));
    const auto rows = [&session]() {
        QStringList text;
        for (int i = 0; i < session.historySize(); ++i) {
            const QString expression = session.historyEntryAtRef(i).expr();
            text << expression + QStringLiteral(" = ")
                    + QString::number(expression.section(QLatin1Char(' '), 0, 0).toInt() + 1)
                 << QString();
        }
        return text.join(QLatin1Char('\n'));
    };

    BadgeTestResultDisplay display;
    display.setInlineResults(true);
    display.setHoverHighlightEnabled(true);
    display.resize(360, 120);
    display.setSession(&session);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));
    QCOMPARE(display.toPlainText(), rows());

    // A new calculation is appended, and the oldest one leaves at the limit.
    session.addHistoryEntry(HistoryEntry(QStringLiteral("4 + 1"), Quantity(5)));
    display.refresh();
    QCOMPARE(display.toPlainText(), rows());
    session.addHistoryEntry(HistoryEntry(QStringLiteral("5 + 1"), Quantity(6)));
    QCOMPARE(session.historyEntryAtRef(0).expr(), QStringLiteral("2 + 1"));
    display.refresh();
    QCOMPARE(display.toPlainText(), rows());
    display.refreshLastHistoryEntry();
    QCOMPARE(display.toPlainText(), rows());

    // Each row is one calculation for the action badges.
    QScrollBar* bar = display.verticalScrollBar();
    bar->setValue(bar->maximum());
    const int last = session.historySize() - 1;
    const QTextBlock lastRow = display.document()->findBlockByNumber(2 * last);
    QCOMPARE(lastRow.text(), QStringLiteral("5 + 1 = 6"));
    const QRect lastLine = display.cursorRect(QTextCursor(lastRow));
    QVERIFY(qAbs(display.removeBadgeRect(last).center().y() - lastLine.center().y()) <= 2);

    // Turning the setting off and on keeps the latest calculation in view, or
    // the calculation at the top.
    Session longSession;
    for (int i = 1; i <= 12; ++i)
        longSession.addHistoryEntry(HistoryEntry(QStringLiteral("%1 + 1").arg(i), Quantity(i + 1)));
    display.setSession(&longSession);
    bar->setValue(bar->maximum());
    display.setInlineResults(false);
    QVERIFY(bar->maximum() > 0);
    QCOMPARE(bar->value(), bar->maximum());
    QVERIFY(display.toPlainText().endsWith(QStringLiteral("12 + 1\n= 13\n")));
    const QTextBlock sixth = display.document()->find(QStringLiteral("6 + 1")).block();
    bar->setValue(sixth.firstLineNumber());
    QCOMPARE(display.cursorForPosition(QPoint(1, 1)).block().text(), QStringLiteral("6 + 1"));
    display.setInlineResults(true);
    QCOMPARE(display.cursorForPosition(QPoint(1, 1)).block().text(), QStringLiteral("6 + 1 = 7"));
    QVERIFY(bar->value() < bar->maximum());
}

void TestDisplayUi::comments_above_highlight_like_comments_after_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<bool>("inlineResults");
    for (bool inlineResults : {false, true}) {
        for (const char* expression : {"120/8", "2*cos(pi)+2*cos(pi) ? simplified", "a=1/3 ? cos(pi) = comment",
                                       "1:120:3600 ? time", "1234567*1000 ? grouped", "pi[rad] -> [degree] ? unit",
                                       "sqrt(2) ? root", "1/0 ? fails", "? only a note"}) {
            QTest::newRow(qPrintable(QString::fromLatin1(expression)
                                     + (inlineResults ? QStringLiteral(", inline") : QStringLiteral(", stacked"))))
                << QString::fromLatin1(expression) << inlineResults;
        }
    }
}

void TestDisplayUi::comments_above_highlight_like_comments_after()
{
    QFETCH(QString, expression);
    QFETCH(bool, inlineResults);
    Settings* settings = Settings::instance();
    settings->simplifyResultExpressions = true;
    settings->multipleResultLinesEnabled = true;
    settings->secondaryResultEnabled = true;
    settings->alternativeResultFormat = 'e';
    settings->numberFormatStyle = Settings::NumberFormatSIDot;
    settings->applyNumberFormatStyle();
    settings->digitGroupSpacing = Settings::DigitGroupSpacingLarge;

    const QVector<QStringList> around{{QStringLiteral("2 + 3"), QStringLiteral("= 5")},
                                      {QStringLiteral("7 + 8"), QStringLiteral("= 15")}};
    const auto addSaved = [](Session& session, const QStringList& lines) {
        HistoryEntry entry(lines.first(), Quantity(1));
        entry.setRenderedLines(lines);
        session.addHistoryEntry(entry);
    };
    Session session;
    addSaved(session, around.first());
    const QStringList lines = addEvaluatedEntry(session, expression);
    addSaved(session, around.last());

    ResultDisplay display;
    display.setInlineResults(inlineResults);
    display.setSession(&session);
    const QVector<DisplayedBlock> after = displayedBlocks(display);
    const QVector<QStringList> calculations{around.first(), lines, around.last()};
    QCOMPARE(display.toPlainText(), displayedText(calculations, inlineResults, false));

    display.setCommentsAbove(true);
    QVERIFY(display.hasCommentsAbove());
    QCOMPARE(display.toPlainText(), displayedText(calculations, inlineResults, true));
    const QVector<DisplayedBlock> above = displayedBlocks(display);
    const int firstLine = displayedCalculation(calculations.first(), inlineResults, false).size() + 1;
    const int moved = above.size() - after.size();
    QVERIFY(moved == 0 || moved == 1);
    for (int i = 0; i < firstLine; ++i)
        QVERIFY(above.at(i) == after.at(i));
    for (int i = firstLine + moved + 1; i < above.size(); ++i)
        QVERIFY2(above.at(i) == after.at(i - moved), qPrintable(above.at(i).text));
    if (moved == 0) {
        QVERIFY(above.at(firstLine) == after.at(firstLine));
    } else {
        // The comment keeps its color, and the line it left keeps its formats.
        const DisplayedBlock& source = after.at(firstLine);
        const int commentStart = source.text.indexOf(QLatin1Char('?'));
        QVERIFY(commentStart > 0);
        const QColor comment = source.formats.at(commentStart).foreground().color();
        const DisplayedBlock& commentLine = above.at(firstLine);
        QCOMPARE(commentLine.text, source.text.mid(commentStart));
        for (int i = 0; i < commentLine.text.size(); ++i)
            QCOMPARE(commentLine.formats.at(i).foreground().color(), comment);
        const DisplayedBlock& calculationLine = above.at(firstLine + 1);
        QCOMPARE(calculationLine.text, source.text.left(commentStart).trimmed());
        for (int i = 0; i < calculationLine.text.size(); ++i)
            QVERIFY2(calculationLine.formats.at(i) == source.formats.at(i),
                     qPrintable(QStringLiteral("character %1 of %2").arg(i).arg(calculationLine.text)));
    }

    display.refreshLastHistoryEntry();
    QVERIFY(displayedBlocks(display) == above);
    display.setCommentsAbove(false);
    QVERIFY(displayedBlocks(display) == after);

    // Comment and expression lines get their parts without a second
    // highlight. They must already have the colors a full highlight gives,
    // with and without syntax colors, also for a calculation added later.
    for (bool highlighting : {true, false}) {
        settings->syntaxHighlighting = highlighting;
        display.setCommentsAbove(false);
        display.setCommentsAbove(true);
        addSaved(session, {QStringLiteral("9 + %1 ? later").arg(int(highlighting)), QStringLiteral("= 9")});
        display.refresh();
        QVERIFY(display.toPlainText().contains(QStringLiteral("\n? later\n")));
        const QVector<DisplayedBlock> shown = displayedBlocks(display);
        display.rehighlight();
        QVERIFY(displayedBlocks(display) == shown);
    }
    settings->syntaxHighlighting = true;
}

void TestDisplayUi::comments_above_keep_saved_lines_and_reuse_expression()
{
    const QString oldClipboard = QApplication::clipboard()->text();
    const auto restoreClipboard = qScopeGuard([oldClipboard]() {
        QApplication::clipboard()->setText(oldClipboard);
    });
    Settings::instance()->simplifyResultExpressions = true;
    Session session;
    const QVector<QStringList> calculations{
        {QStringLiteral("120 / 8"), QStringLiteral("= 15")},
        {QStringLiteral("1/2 ? half"), QStringLiteral("= 1/2"), QStringLiteral("≈ 0.5")},
        {QStringLiteral("1 / 0 ? fails")},
        {QStringLiteral("? only a note")}};
    for (const QStringList& lines : calculations) {
        HistoryEntry entry(lines.first(), lines.size() > 1 ? Quantity(1) : DMath::nan());
        entry.setRenderedLines(lines);
        session.addHistoryEntry(entry);
    }
    const QString half = calculations.at(1).first();
    QJsonObject savedBefore;
    session.serialize(savedBefore);

    MenuTestResultDisplay display;
    display.resize(640, 350);
    display.setSession(&session);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));
    const QString mathMl = display.exportMathMl(false);
    const QString latex = display.exportLatex();

    const auto blockWithText = [&display](const QString& text) {
        for (QTextBlock block = display.document()->firstBlock(); block.isValid(); block = block.next()) {
            if (block.text() == text)
                return block;
        }
        return QTextBlock();
    };
    const auto pointAt = [&display](const QTextBlock& block, int position) {
        QTextCursor cursor(block);
        cursor.setPosition(block.position() + position);
        return display.cursorRect(cursor).center() + QPoint(2, 0);
    };
    QSignalSpy selected(&display, &ResultDisplay::expressionSelected);
    const auto doubleClick = [&display, &pointAt](const QTextBlock& block, int position) {
        QTextCursor cursor(block);
        cursor.setPosition(block.position() + position + 1);
        display.setTextCursor(cursor);
        QTest::mouseDClick(display.viewport(), Qt::LeftButton, Qt::NoModifier, pointAt(block, position));
    };
    const auto copiedCalculation = [&display](const QPoint& point) {
        QScopedPointer<QMenu> menu(display.createContextMenu(point));
        QMenu* copyMenu = directSubmenuWithTitle(menu.data(), QStringLiteral("Copy"));
        QAction* action = copyMenu ? directMenuActionWithText(copyMenu, QStringLiteral("Calculation")) : nullptr;
        if (action == nullptr || !action->isEnabled())
            return QStringLiteral("missing");
        action->trigger();
        return QApplication::clipboard()->text();
    };

    for (bool inlineResults : {false, true}) {
        display.setCommentsAbove(false);
        display.setInlineResults(inlineResults);
        display.setCommentsAbove(true);
        const QString text = displayedText(calculations, inlineResults, true);
        QCOMPARE(display.toPlainText(), text);
        QVERIFY(text.contains(inlineResults ? QStringLiteral("\n? half\n1/2 = 1/2 ≈ 0.5\n")
                                            : QStringLiteral("\n? half\n1/2\n= 1/2\n≈ 0.5\n")));
        QVERIFY(text.contains(QStringLiteral("\n? only a note\n")));

        // HTML and plain text show the comment lines. MathML, LaTeX and the
        // saved session do not change.
        QCOMPARE(QTextDocumentFragment::fromHtml(display.exportHtml()).toPlainText(), text);
        QCOMPARE(display.exportMathMl(false), mathMl);
        QCOMPARE(display.exportLatex(), latex);
        QJsonObject savedAfter;
        session.serialize(savedAfter);
        QCOMPARE(savedAfter, savedBefore);

        // Copy > Calculation copies the comment line with the calculation.
        const QTextBlock commentLine = blockWithText(QStringLiteral("? half"));
        QVERIFY(commentLine.isValid());
        const QTextBlock expressionLine = commentLine.next();
        QCOMPARE(copiedCalculation(pointAt(commentLine, 2)),
                 displayedCalculation(calculations.at(1), inlineResults, true).join(QLatin1Char('\n')));

        // The comment and the expression both reuse the whole expression.
        doubleClick(commentLine, 3);
        QCOMPARE(selected.size(), 1);
        QCOMPARE(selected.takeFirst().at(0).toString(), half);
        QCOMPARE(display.textCursor().selectedText(), QStringLiteral("? half"));
        doubleClick(expressionLine, 1);
        QCOMPARE(selected.size(), 1);
        QCOMPARE(selected.takeFirst().at(0).toString(), half);
        QCOMPARE(display.textCursor().selectedText(), QStringLiteral("1/2"));
        const QTextBlock resultLine = inlineResults ? expressionLine : expressionLine.next().next();
        doubleClick(resultLine, resultLine.text().indexOf(QStringLiteral("0.5")));
        QCOMPARE(selected.size(), 1);
        QCOMPARE(selected.takeFirst().at(0).toString(), QStringLiteral("1"));
        QCOMPARE(display.textCursor().selectedText(), QStringLiteral("≈ 0.5"));

        // A loaded session shows the same lines.
        Session restored;
        QVERIFY(restored.deSerialize(savedBefore, false));
        ResultDisplay restoredDisplay;
        restoredDisplay.setInlineResults(inlineResults);
        restoredDisplay.setCommentsAbove(true);
        restoredDisplay.setSession(&restored);
        QCOMPARE(restoredDisplay.toPlainText(), text);
    }
    display.setCommentsAbove(false);
    display.setInlineResults(false);
    QCOMPARE(display.toPlainText(), displayedText(calculations, false, false));
}

void TestDisplayUi::comments_above_follow_history_changes()
{
    Session session;
    session.setHistoryLimit(4);
    const auto add = [&session](int i) {
        session.addHistoryEntry(HistoryEntry(QStringLiteral("%1 + 1 ? n%1").arg(i), Quantity(i + 1)));
    };
    for (int i = 1; i <= 3; ++i)
        add(i);
    const auto lines = [&session](bool inlineResults) {
        QStringList text;
        for (int i = 0; i < session.historySize(); ++i) {
            const QString expression = session.historyEntryAtRef(i).expr();
            const QString number = expression.section(QLatin1Char(' '), 0, 0);
            const QString result = QStringLiteral("= ") + QString::number(number.toInt() + 1);
            text << QStringLiteral("? n") + number;
            if (inlineResults)
                text << number + QStringLiteral(" + 1 ") + result;
            else
                text << number + QStringLiteral(" + 1") << result;
            text << QString();
        }
        return text.join(QLatin1Char('\n'));
    };

    BadgeTestResultDisplay display;
    display.setCommentsAbove(true);
    display.setHoverHighlightEnabled(true);
    display.resize(360, 160);
    display.setSession(&session);
    display.show();
    QVERIFY(QTest::qWaitForWindowExposed(&display));
    QScrollBar* bar = display.verticalScrollBar();

    int next = 4;
    for (bool inlineResults : {false, true}) {
        display.setInlineResults(inlineResults);
        QCOMPARE(display.toPlainText(), lines(inlineResults));

        // A new calculation is appended, and the oldest one leaves at the limit.
        add(next++);
        display.refresh();
        QCOMPARE(display.toPlainText(), lines(inlineResults));
        add(next++);
        display.refresh();
        QCOMPARE(display.toPlainText(), lines(inlineResults));
        display.refreshLastHistoryEntry();
        QCOMPARE(display.toPlainText(), lines(inlineResults));

        // The comment line belongs to its calculation for the action badges.
        bar->setValue(bar->maximum());
        const int last = session.historySize() - 1;
        const int lineCount = inlineResults ? 3 : 4;
        const QTextBlock commentLine = display.document()->findBlockByNumber(lineCount * last);
        QCOMPARE(commentLine.text(), QStringLiteral("? n%1").arg(next - 1));
        const QTextBlock lastLine = display.document()->findBlockByNumber(lineCount * last + lineCount - 2);
        const int top = display.cursorRect(QTextCursor(commentLine)).top();
        const int bottom = display.cursorRect(QTextCursor(lastLine)).bottom();
        QVERIFY(qAbs(display.removeBadgeRect(last).center().y() - (top + bottom) / 2) <= 2);
    }

    // Turning the setting off and on keeps the calculation at the top.
    Session longSession;
    for (int i = 1; i <= 12; ++i)
        longSession.addHistoryEntry(HistoryEntry(QStringLiteral("%1 + 1 ? n%1").arg(i), Quantity(i + 1)));
    display.setInlineResults(false);
    display.setSession(&longSession);
    bar->setValue(bar->maximum());
    display.setCommentsAbove(false);
    QVERIFY(bar->maximum() > 0);
    QCOMPARE(bar->value(), bar->maximum());
    const QTextBlock sixth = display.document()->find(QStringLiteral("6 + 1 ? n6")).block();
    bar->setValue(sixth.firstLineNumber());
    display.setCommentsAbove(true);
    QCOMPARE(display.cursorForPosition(QPoint(1, 1)).block().text(), QStringLiteral("? n6"));
    QVERIFY(bar->value() < bar->maximum());
}

#include "testdisplayui.moc"
