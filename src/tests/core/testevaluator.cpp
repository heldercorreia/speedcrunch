// SPDX-FileCopyrightText: 2006-2010, 2013-2019, 2022, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "core/evaluator/evaluator.h"
#include "core/settings/colorscheme.h"
#include "base/complexform.h"
#include "core/format/mathexport.h"
#include "core/format/mathpreviewexpression.h"
#include "core/format/numberformatter.h"
#include "core/settings/settings.h"
#include "core/session/session.h"
#include "core/session/sessionjsonkeys.h"
#include "base/unicodechars.h"
#include "gui/editor/editorutils.h"
#include "gui/display/displayformatutils.h"
#include "gui/editor/functiontooltiputils.h"
#include "gui/display/resultdisplay.h"
#include "gui/display/resultlineformatutils.h"
#include "math/cmath.h"
#include "math/floatnum/floatconfig.h"
#include "base/mathdsl.h"
#include "base/multiplicationsign.h"
#include "base/regexpatterns.h"
#include "math/units/units.h"
#include "math/units/unitdisplayformat.h"
#include "math/units/unitprovenance.h"
#include "tests/testcommon.h"
#include "tests/cases/numberformatcases.h"
#include "tests/cases/fractionalgroupingcases.h"
#include "tests/cases/numbergroupingedgecases.h"
#include "tests/cases/malformednumbergroupingcases.h"
#include "tests/cases/decimalinputcases.h"
#include "tests/cases/interpretednumbercases.h"
#include "tests/cases/functionreferencecases.h"
#include "tests/cases/powergroupingcases.h"
#include "tests/offscreenplatform.h"

#include <QApplication>
#include <QFontMetrics>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QScopeGuard>
#include <QScopedValueRollback>
#include <QTextBlock>
#include <QTextLayout>

#include <algorithm>
#include <string>
#include <thread>
#include <vector>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <tuple>

using namespace std;

namespace {
QJsonObject themeJson(QJsonObject colors)
{
    colors.insert(QStringLiteral("$schema"), QString::fromLatin1(ColorScheme::SchemaDraft));
    colors.insert(QStringLiteral("$id"), QString::fromLatin1(ColorScheme::SchemaId));
    return colors;
}

QString themeJsonString(QJsonObject colors)
{
    return QString::fromUtf8(QJsonDocument(themeJson(colors)).toJson(QJsonDocument::Compact));
}

QJsonObject sessionJson(QJsonObject values = QJsonObject())
{
    values.insert(QLatin1String(SessionJsonKeys::Schema), QLatin1String(SessionJsonKeys::SchemaDialect));
    values.insert(QLatin1String(SessionJsonKeys::Id), QLatin1String(SessionJsonKeys::SchemaId));
    return values;
}
}

typedef Quantity::Format Format;

static Evaluator* eval = 0;
static Session* evalSession = 0;
static int eval_total_tests = 0;
static int eval_failed_tests = 0;
static int eval_new_failed_tests = 0;
static const QString space(MathDsl::AddWrap);
static const QString slash = space + QString(MathDsl::DivOp) + space;

#define CHECK_AUTOFIX(s,p) checkAutoFix(__FILE__,__LINE__,#s,s,p)
#define CHECK_DIV_BY_ZERO(s) checkDivisionByZero(__FILE__,__LINE__,#s,s)
#define CHECK_EVAL(x,y) checkEval(__FILE__,__LINE__,#x,x,y)
#define CHECK_EVAL_SUCCESS(x) checkEval(__FILE__,__LINE__,#x,x,nullptr)
#define CHECK_EVAL_FORMAT(x,y) checkEval(__FILE__,__LINE__,#x,x,y,0,false,true)
#define CHECK_EVAL_FORMAT_HAS_SLASH(x) checkEvalFormatSlash(__FILE__, __LINE__, #x, x, true)
#define CHECK_EVAL_FORMAT_NO_SLASH(x) checkEvalFormatSlash(__FILE__, __LINE__, #x, x, false)
#define CHECK_EVAL_FORMAT_MEDIUM_SPACED_SLASH(x) checkEvalFormatMediumSpacedSlash(__FILE__, __LINE__, #x, x)
#define CHECK_EVAL_FORMAT_EXACT(x,y) checkEvalFormatExact(__FILE__, __LINE__, #x, x, y)
#define CHECK_EVAL_KNOWN_ISSUE(x,y,n) checkEval(__FILE__,__LINE__,#x,x,y,n)
#define CHECK_EVAL_PRECISE(x,y) checkEvalPrecise(__FILE__,__LINE__,#x,x,y)
#define CHECK_EVAL_FAIL(x) checkEval(__FILE__,__LINE__,#x,x,"",0,true)
#define CHECK_EVAL_FORMAT_FAIL(x) checkEval(__FILE__,__LINE__,#x,x,"",0,true,true)
#define CHECK_INTERPRETED(x,y) checkInterpreted(__FILE__,__LINE__,#x,x,y)
#define CHECK_DISPLAY_INTERPRETED(x,y) checkDisplayInterpreted(__FILE__,__LINE__,#x,x,y)
#define CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(x,y) checkDisplaySimplifiedInterpreted(__FILE__,__LINE__,#x,x,y)
#define CHECK_USERFUNC_SET(x) checkEval(__FILE__,__LINE__,#x,x,"NaN")
#define CHECK_USERFUNC_SET_FAIL(x) checkEval(__FILE__,__LINE__,#x,x,"",0,true)
#define CHECK_USERFUNC_DESC(n,d) checkUserFunctionDescription(__FILE__,__LINE__,#n,n,d)
#define CHECK_USERFUNC_INTERPRETED(n,e) checkUserFunctionInterpreted(__FILE__,__LINE__,#n,n,e)
#define CHECK_USERVAR_DESC(n,d) checkUserVariableDescription(__FILE__,__LINE__,#n,n,d)
#define CHECK_USERUNIT_DESC(n,d) checkUserUnitDescription(__FILE__,__LINE__,#n,n,d)

static void checkAutoFix(const char* file, int line, const char* msg, const char* expr, const char* fixed)
{
    ++eval_total_tests;

    string r = eval->autoFix(QString(expr)).toStdString();
    DisplayErrorOnMismatch(file, line, msg, r, fixed, eval_failed_tests, eval_new_failed_tests);
}

static void checkErrorKind(const char* file, int line, const QString& expr, EvaluationError::Kind expected,
                           Evaluator& evaluator = *eval)
{
    ++eval_total_tests;

    evaluator.setExpression(expr);
    evaluator.evalNoAssign();
    const EvaluationError& error = evaluator.evaluationError();
    if (error.kind() != expected || error.message() != evaluator.error()
        || error.message().isEmpty() != (expected == EvaluationError::Kind::None)) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << expr.toUtf8().constData() << "\t[NEW]" << endl
             << "\tError kind: " << int(error.kind()) << " (" << error.message().toUtf8().constData()
             << "), expected " << int(expected) << endl;
    }
}
#define CHECK_ERROR_KIND(x, ...) checkErrorKind(__FILE__, __LINE__, QStringLiteral(x), EvaluationError::Kind::__VA_ARGS__)

static void checkDivisionByZero(const char* file, int line, const char* msg, const QString& expr)
{
    ++eval_total_tests;

    eval->setExpression(expr);
    Quantity rn = eval->evalUpdateAns();

    if (eval->error().isEmpty()) {
        ++eval_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << endl
             << "\tError: " << "division by zero not caught" << endl;
    }
}

static void checkEval(const char* file, int line, const char* msg, const QString& expr,
                      const char* expected, int issue = 0, bool shouldFail = false, bool format = false,
                      Evaluator::ExpressionInput input = Evaluator::ExpressionInput::Flexible)
{
    ++eval_total_tests;

    eval->setExpression(expr, input);
    Quantity rn = eval->evalUpdateAns();

    if (!eval->error().isEmpty()) {
        if (!shouldFail) {
            ++eval_failed_tests;
            cerr << file << "[" << line << "]\t" << msg;
            if (issue)
                cerr << "\t[ISSUE " << issue << "]";
            else {
                cerr << "\t[NEW]";
                ++eval_new_failed_tests;
            }
            cerr << endl;
            cerr << "\tError: " << eval->error().toUtf8().constData() << endl;
        }
    } else if (expected || shouldFail) {
        QString result = (format ? NumberFormatter::format(rn) : DMath::format(rn, Format::Fixed()));
        result.replace(QString::fromUtf8("−"), "-");
        QString expectedText = QString::fromUtf8(expected);
        if (shouldFail || result != expectedText) {
            ++eval_failed_tests;
            cerr << file << "[" << line << "]\t" << msg;
            if (issue)
                cerr << "\t[ISSUE " << issue << "]";
            else {
                cerr << "\t[NEW]";
                ++eval_new_failed_tests;
            }
            cerr << endl;
            cerr << "\tResult   : " << result.toUtf8().constData() << endl
                 << "\tExpected : "
                 << (shouldFail ? "should fail" : expectedText.toUtf8().constData()) << endl;
        }
    }
}

static void checkEvalFormatSlash(const char* file, int line, const char* msg,
                                 const QString& expr, bool shouldHaveSlash)
{
    ++eval_total_tests;

    eval->setExpression(expr);
    Quantity rn = eval->evalUpdateAns();

    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        return;
    }

    QString result = NumberFormatter::format(rn);
    result.replace(QString::fromUtf8("−"), "-");
    const bool hasSlash = result.contains('/');
    if (hasSlash != shouldHaveSlash) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl
             << "\tResult      : " << result.toUtf8().constData() << endl
             << "\tExpected '/' : " << (shouldHaveSlash ? "yes" : "no") << endl;
    }
}

static void checkEvalFormatMediumSpacedSlash(const char* file, int line, const char* msg,
                                             const QString& expr)
{
    ++eval_total_tests;

    eval->setExpression(expr);
    Quantity rn = eval->evalUpdateAns();

    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        return;
    }

    QString result = NumberFormatter::format(rn);
    result.replace(QString::fromUtf8("−"), "-");
    const QString mediumSlash = slash;
    if (!result.contains(mediumSlash)) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl
             << "\tResult                 : " << result.toUtf8().constData() << endl
             << "\tExpected medium slash  : " << mediumSlash.toUtf8().constData() << endl;
    }
}

static void checkEvalFormatExact(const char* file, int line, const char* msg,
                                 const QString& expr, const QString& expected)
{
    ++eval_total_tests;

    eval->setExpression(expr);
    Quantity rn = eval->evalUpdateAns();

    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        return;
    }

    QString result = NumberFormatter::format(rn);
    result.replace(QString::fromUtf8("−"), "-");
    if (result != expected) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl
             << "\tResult   : " << result.toUtf8().constData() << endl
             << "\tExpected : " << expected.toUtf8().constData() << endl;
    }
}

static void checkEvalPrecise(const char* file, int line, const char* msg, const QString& expr, const char* expected)
{
    ++eval_total_tests;

    eval->setExpression(expr);
    Quantity rn = eval->evalUpdateAns();

    // We compare up to 50 decimals, not exact number because it's often difficult
    // to represent the result as an irrational number, e.g. PI.
    string result = DMath::format(rn, Format::Fixed() + Format::Precision(50)).toStdString();
    DisplayErrorOnMismatch(file, line, msg, result, expected, eval_failed_tests, eval_new_failed_tests, 0);
}

static void checkInterpreted(const char* file, int line, const char* msg, const QString& expr,
                             const char* expected)
{
    ++eval_total_tests;

    eval->setExpression(expr);
    eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        return;
    }

    const QString interpreted = eval->interpretedExpression();
    if (interpreted != expected) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl
             << "\tInterpreted: " << interpreted.toUtf8().constData() << endl
             << "\tExpected   : " << expected << endl;
    }
}

static string toCodePointList(const QString& text)
{
    const QVector<uint> cps = text.toUcs4();
    std::ostringstream os;
    for (int i = 0; i < cps.size(); ++i) {
        if (i > 0)
            os << " ";
        os << "U+"
           << std::uppercase << std::hex << std::setfill('0') << std::setw(4)
           << cps.at(i);
    }
    return os.str();
}

static bool hasSpacedOperatorsInsideUnitBrackets(const QString& text)
{
    int pos = 0;
    while (true) {
        const int open = text.indexOf(QLatin1Char('['), pos);
        if (open < 0)
            return false;
        const int close = text.indexOf(QLatin1Char(']'), open + 1);
        if (close < 0)
            return false;

        const QString segment = text.mid(open + 1, close - open - 1);
        if (segment.contains(QStringLiteral(" ·"))
            || segment.contains(QStringLiteral("· "))
            || segment.contains(QStringLiteral(" ×"))
            || segment.contains(QStringLiteral("× "))
            || segment.contains(QStringLiteral(" /"))
            || segment.contains(QStringLiteral("/ "))) {
            return true;
        }
        pos = close + 1;
    }
}

static void checkDisplayInterpreted(const char* file, int line, const char* msg,
                                    const QString& expr, const QString& expected)
{
    ++eval_total_tests;

    eval->setExpression(eval->autoFix(expr));
    eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        return;
    }

    const QString interpreted = eval->interpretedExpression();
    const QString displayed = Evaluator::formatInterpretedExpressionForDisplay(interpreted, eval);
    if (displayed != expected) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl
             << "\tDisplayed : " << displayed.toUtf8().constData() << endl
             << "\tExpected  : " << expected.toUtf8().constData() << endl
             << "\tDisplayed code points: " << toCodePointList(displayed) << endl
             << "\tExpected  code points: " << toCodePointList(expected) << endl;
    }
}

class TestableResultDisplay : public ResultDisplay
{
public:
    explicit TestableResultDisplay(QWidget* parent = 0)
        : ResultDisplay(parent)
    {
        setSession(evalSession);
    }

    using ResultDisplay::blockRangeForHistoryIndex;
    using ResultDisplay::historyIndexAtPosition;
    using ResultDisplay::markHistoryBlockIndexCacheDirty;
    using ResultDisplay::mouseDoubleClickEvent;
    using ResultDisplay::scrollEdgeFadeHeightForCurrentFont;

    QPoint pointForBlockStart(int blockNumber) const
    {
        QTextBlock block = document()->findBlockByNumber(blockNumber);
        if (!block.isValid())
            return QPoint(-1, -1);

        QTextCursor cursor(block);
        const QRect rect = cursorRect(cursor);
        if (!rect.isValid())
            return QPoint(-1, -1);

        return rect.center();
    }
};

void test_result_display_scroll_edge_gradient_height_scales_with_font_zoom()
{
    TestableResultDisplay display;

    QFont font = display.font();
    font.setPointSize(10);
    display.setFont(font);
    const int smallFade = display.scrollEdgeFadeHeightForCurrentFont();

    font.setPointSize(14);
    display.setFont(font);
    const int mediumFade = display.scrollEdgeFadeHeightForCurrentFont();

    font.setPointSize(20);
    display.setFont(font);
    const int largeFade = display.scrollEdgeFadeHeightForCurrentFont();

    ++eval_total_tests;
    if (!(smallFade > 0 && mediumFade > 0 && largeFade > 0)) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tscroll edge gradient heights stay positive\t[NEW]" << endl
             << "\tSmall  : " << smallFade << endl
             << "\tMedium : " << mediumFade << endl
             << "\tLarge  : " << largeFade << endl;
    }

    ++eval_total_tests;
    if (!(smallFade < mediumFade && mediumFade < largeFade)) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tscroll edge gradient heights scale with font zoom\t[NEW]" << endl
             << "\tSmall  : " << smallFade << endl
             << "\tMedium : " << mediumFade << endl
             << "\tLarge  : " << largeFade << endl;
    }
}

void test_result_display_history_mapping_after_multiple_lines_toggle_with_comment_only_entry()
{
    Settings* settings = Settings::instance();
    Session* session = evalSession;

    const bool oldMultipleResultLinesEnabled = settings->multipleResultLinesEnabled;
    const bool oldSecondaryResultEnabled = settings->secondaryResultEnabled;
    const char oldAlternativeResultFormat = settings->alternativeResultFormat;
    const int oldSecondaryResultPrecision = settings->secondaryResultPrecision;
    const bool oldComplexNumbers = settings->complexNumbers;
    const bool oldSecondaryComplexNumbers = settings->secondaryComplexNumbers;
    const char oldSecondaryResultComplexForm = settings->secondaryResultComplexForm;

    settings->multipleResultLinesEnabled = true;
    settings->secondaryResultEnabled = true;
    settings->alternativeResultFormat = 'r';
    settings->secondaryResultPrecision = -1;
    settings->complexNumbers = false;
    settings->secondaryComplexNumbers = false;
    settings->secondaryResultComplexForm = ComplexForm::Rectangular;

    session->clearHistory();
    session->addHistoryEntry(HistoryEntry(QStringLiteral("2/3"), Quantity(2) / Quantity(3)));
    session->addHistoryEntry(HistoryEntry(QStringLiteral("? comment-only history entry"), CMath::nan()));
    session->addHistoryEntry(HistoryEntry(QStringLiteral("1+1"), Quantity(2)));

    auto checkMapping = [](const char* file, int line, const char* label, TestableResultDisplay& display, int expectedHistorySize) {
        ++eval_total_tests;
        if (expectedHistorySize <= 0) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << file << "[" << line << "]\t" << label << "\t[NEW]" << endl
                 << "\tError: expectedHistorySize <= 0" << endl;
            return;
        }

        for (int historyIndex = 0; historyIndex < expectedHistorySize; ++historyIndex) {
            int startBlock = -1;
            int endBlock = -1;
            const bool hasRange = display.blockRangeForHistoryIndex(historyIndex, startBlock, endBlock);
            if (!hasRange || startBlock < 0 || endBlock < startBlock) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << file << "[" << line << "]\t" << label << "\t[NEW]" << endl
                     << "\tInvalid range for history index " << historyIndex << endl;
                continue;
            }

            const QPoint probe = display.pointForBlockStart(startBlock);
            const int mappedIndex = display.historyIndexAtPosition(probe);
            if (mappedIndex != historyIndex) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << file << "[" << line << "]\t" << label << "\t[NEW]" << endl
                     << "\tHistory index: " << historyIndex << endl
                     << "\tMapped index : " << mappedIndex << endl
                     << "\tBlock range  : [" << startBlock << ", " << endBlock << "]" << endl;
            }
        }
    };

    TestableResultDisplay display;
    display.resize(800, 600);
    display.refresh();
    const int historySize = session->historySize();

    checkMapping(__FILE__, __LINE__, "result display mapping before toggle", display, historySize);

    settings->multipleResultLinesEnabled = false;
    display.markHistoryBlockIndexCacheDirty();
    checkMapping(__FILE__, __LINE__, "result display mapping after toggle with stale blocks", display, historySize);

    settings->multipleResultLinesEnabled = oldMultipleResultLinesEnabled;
    settings->secondaryResultEnabled = oldSecondaryResultEnabled;
    settings->alternativeResultFormat = oldAlternativeResultFormat;
    settings->secondaryResultPrecision = oldSecondaryResultPrecision;
    settings->complexNumbers = oldComplexNumbers;
    settings->secondaryComplexNumbers = oldSecondaryComplexNumbers;
    settings->secondaryResultComplexForm = oldSecondaryResultComplexForm;
}

static void checkDisplaySimplifiedInterpreted(const char* file, int line, const char* msg,
                                              const QString& expr, const QString& expected)
{
    ++eval_total_tests;

    eval->setExpression(eval->autoFix(expr));
    eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        return;
    }

    const QString interpreted = eval->interpretedExpression();
    const QString displayed = Evaluator::formatInterpretedExpressionSimplifiedForDisplay(interpreted, eval);
    if (displayed != expected) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl
             << "\tDisplayed : " << displayed.toUtf8().constData() << endl
             << "\tExpected  : " << expected.toUtf8().constData() << endl
             << "\tDisplayed code points: " << toCodePointList(displayed) << endl
             << "\tExpected  code points: " << toCodePointList(expected) << endl;
    }
}

static void checkSuppressSimplifiedExpressionLine(const char* file, int line, const char* msg,
                                                  const QString& expr, bool expectedSuppressed)
{
    ++eval_total_tests;

    eval->setExpression(expr);
    eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        return;
    }

    const QString interpreted = eval->interpretedExpression();
    const bool suppressed = ResultLineFormatUtils::simplifiedExpressionLineForDisplay(
        interpreted, expr, true, eval).isEmpty();
    if (suppressed != expectedSuppressed) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl
             << "\tInterpreted: " << interpreted.toUtf8().constData() << endl
             << "\tSimplified : " << qPrintable(Evaluator::formatInterpretedExpressionSimplifiedForDisplay(
                 interpreted, eval)) << endl
             << "\tSuppressed : " << (suppressed ? "true" : "false") << endl
             << "\tExpected   : " << (expectedSuppressed ? "true" : "false") << endl;
    }
}

static void checkUserFunctionDescription(const char* file, int line, const char* msg,
                                         const QString& functionName,
                                         const QString& expectedDescription)
{
    ++eval_total_tests;

    const auto userFunctions = eval->getUserFunctions();
    for (const auto& function : userFunctions) {
        if (function.name() == functionName) {
            if (function.description() != expectedDescription) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl;
                cerr << "\tDescription: " << function.description().toLatin1().constData() << endl
                     << "\tExpected   : " << expectedDescription.toLatin1().constData() << endl;
            }
            return;
        }
    }

    ++eval_failed_tests;
    ++eval_new_failed_tests;
    cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl;
    cerr << "\tError: user function not found: " << functionName.toLatin1().constData() << endl;
}

static void checkUserFunctionInterpreted(const char* file, int line, const char* msg,
                                         const QString& functionName,
                                         const QString& expectedInterpreted)
{
    ++eval_total_tests;

    const auto userFunctions = eval->getUserFunctions();
    for (const auto& function : userFunctions) {
        if (function.name() == functionName) {
            if (function.interpretedExpression() != expectedInterpreted) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl;
                cerr << "\tInterpreted: "
                     << function.interpretedExpression().toUtf8().constData() << endl
                     << "\tExpected   : " << expectedInterpreted.toUtf8().constData() << endl;
            }
            return;
        }
    }

    ++eval_failed_tests;
    ++eval_new_failed_tests;
    cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl;
    cerr << "\tError: user function not found: " << functionName.toLatin1().constData() << endl;
}

static void checkUserVariableDescription(const char* file, int line, const char* msg,
                                         const QString& variableName,
                                         const QString& expectedDescription)
{
    ++eval_total_tests;

    if (!eval->hasVariable(variableName)) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl;
        cerr << "\tError: user variable not found: " << variableName.toLatin1().constData() << endl;
        return;
    }

    const auto variable = eval->getVariable(variableName);
    if (variable.description() != expectedDescription) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl;
        cerr << "\tDescription: " << variable.description().toLatin1().constData() << endl
             << "\tExpected   : " << expectedDescription.toLatin1().constData() << endl;
    }
}

static void checkUserUnitDescription(const char* file, int line, const char* msg,
                                     const QString& unitName,
                                     const QString& expectedDescription)
{
    ++eval_total_tests;

    const UserUnit* unit = eval->getUserUnit(unitName);
    if (!unit) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl;
        cerr << "\tError: user unit not found: " << unitName.toLatin1().constData() << endl;
        return;
    }

    if (unit->description() != expectedDescription) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << file << "[" << line << "]\t" << msg << "\t[NEW]" << endl;
        cerr << "\tDescription: " << unit->description().toLatin1().constData() << endl
             << "\tExpected   : " << expectedDescription.toLatin1().constData() << endl;
    }
}

static void test_error_kinds()
{
    CHECK_ERROR_KIND("1+2", None);
    CHECK_ERROR_KIND("1+", Other);
    CHECK_ERROR_KIND("1/0", Other);
    CHECK_ERROR_KIND("missingname+1", UnknownName);
    CHECK_ERROR_KIND("missingname(1)", UnknownName);
    CHECK_ERROR_KIND("@missingname", UnknownName);
    CHECK_ERROR_KIND("1[missingname]", UnknownName);
    CHECK_ERROR_KIND("sin(1;2)", WrongArgumentCount);
    CHECK_ERROR_KIND("mass(1)", WrongArgumentCount);
    // An error inside a function keeps its kind.
    CHECK_ERROR_KIND("sum(1;3;n+missingname)", UnknownName);
    CHECK_ERROR_KIND("sum(1;3;sin(n;2))", WrongArgumentCount);

    Evaluator limited({QStringLiteral("sin")});
    CHECK_ERROR_KIND("sin(1)", None, limited);
    CHECK_ERROR_KIND("cos(1)", UnavailableFunction, limited);
    CHECK_ERROR_KIND("del(x)", UnavailableFunction, limited);
}

void test_constants()
{
    CHECK_EVAL("1", "1");
    CHECK_EVAL_FAIL("pi()");
    CHECK_EVAL_FAIL("e()");
    CHECK_EVAL_FAIL("ans()");
    CHECK_EVAL_FAIL("sqrt(pi())");
    CHECK_EVAL_FAIL("cos(pi()");

    // Subscript Unicode letters/digits are accepted in identifiers.
    CHECK_EVAL(QString::fromUtf8("foo₀=2"), "2");
    CHECK_EVAL(QString::fromUtf8("foo₀+1"), "3");
    CHECK_USERFUNC_SET(QString::fromUtf8("f₀(x)=x+1"));
    CHECK_EVAL(QString::fromUtf8("f₀(2)"), "3");
    CHECK_EVAL(QString::fromUtf8("xᵢ=4"), "4");
    CHECK_EVAL(QString::fromUtf8("xᵢ*3"), "12");
}

static void test_symbolic_differentiation()
{
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    const QScopedValueRollback<Evaluator*> useEvaluator(eval, &evaluator);

    const auto check = [](bool passed, const QString& description) {
        ++eval_total_tests;
        if (!passed) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << "diff: " << qPrintable(description) << endl;
        }
    };
    const auto expectError = [&](const QString& expression, const QString& message) {
        evaluator.setExpression(expression);
        evaluator.evalUpdateAns();
        check(evaluator.error().contains(message), expression + " returned " + evaluator.error());
    };
    const auto checkAt = [&](const QString& expression, const QString& expected) {
        evaluator.setExpression(expression);
        const Quantity derivative = evaluator.evalNoAssign();
        const QString error = evaluator.error();
        if (!error.isEmpty()) {
            check(false, expression + " returned " + error);
            return;
        }
        Quantity value = derivative;
        if (derivative.isSymbolic()) {
            evaluator.setExpression(derivative.symbolicExpression());
            value = evaluator.evalNoAssign();
            if (!evaluator.error().isEmpty()) {
                check(false, derivative.symbolicExpression() + " returned " + evaluator.error());
                return;
            }
        }
        evaluator.setExpression(expected);
        const Quantity target = evaluator.evalNoAssign();
        const Quantity difference = DMath::abs(value - target);
        check(evaluator.error().isEmpty() && !difference.isNan()
                  && difference.numericValue().real < HNumber("1e-60"),
              expression + " returned " + DMath::format(value) + ", expected " + DMath::format(target)
                  + " (formula " + DMath::format(derivative) + ")");
    };

    const auto symbolicResult = [&](const QString& expression) -> QString {
        evaluator.setExpression(expression);
        const Quantity result = evaluator.evalNoAssign();
        if (!evaluator.error().isEmpty())
            return expression + " returned " + evaluator.error();
        return result.isSymbolic() ? result.symbolicExpression() : DMath::format(result, Format::Fixed());
    };
    // Counts operators, names and digits. Parentheses and a minus sign
    // before a value are free.
    const auto complexity = [](const QString& formula) {
        int count = 0;
        QChar previous = QLatin1Char('(');
        for (int i = 0; i < formula.size(); ++i) {
            const QChar c = formula.at(i);
            if (c.isSpace())
                continue;
            if (c.isLetter() || c == QChar(0x03C0)) {
                ++count;
                while (i + 1 < formula.size() && formula.at(i + 1).isLetterOrNumber())
                    ++i;
            } else if (c.isDigit()) {
                ++count;
            } else if ((c == QLatin1Char('-') || c == QChar(0x2212))
                       && QStringLiteral("(*/^;").contains(previous)) {
                // A sign, not a subtraction.
            } else if (QStringLiteral("+-*/^;").contains(c) || c == QChar(0x2212)) {
                ++count;
            }
            previous = c;
        }
        return count;
    };
    const auto checkForm = [&](const QString& expression, const QString& expected) {
        const QString formula = symbolicResult(expression);
        bool equal = true;
        QString detail;
        for (const char* point : {"0.3", "0.7", "1.3", "2.9"}) {
            evaluator.setVariable(QStringLiteral("x"), Quantity(HNumber(point)));
            evaluator.setVariable(QStringLiteral("y"), Quantity(HNumber(point)) + Quantity(1));
            evaluator.setExpression(formula);
            const Quantity value = evaluator.evalNoAssign();
            const bool valueOk = evaluator.error().isEmpty();
            evaluator.setExpression(expected);
            const Quantity target = evaluator.evalNoAssign();
            const bool targetOk = evaluator.error().isEmpty();
            const Quantity difference = DMath::abs(value - target);
            const Quantity tolerance = (DMath::abs(target) + Quantity(1)) * Quantity(HNumber("1e-50"));
            if (!valueOk || !targetOk || difference.isNan() || difference.numericValue().real > tolerance.numericValue().real) {
                equal = false;
                detail = QStringLiteral(" (at x = %1: %2 instead of %3)")
                             .arg(QString::fromLatin1(point), DMath::format(value), DMath::format(target));
            }
        }
        evaluator.unsetVariable(QStringLiteral("x"));
        evaluator.unsetVariable(QStringLiteral("y"));
        check(equal, expression + " returned " + formula + ", which differs from " + expected + detail);
        check(complexity(formula) <= complexity(expected),
              QStringLiteral("%1 returned %2 (complexity %3), expected a form like %4 (complexity %5)")
                  .arg(expression, formula).arg(complexity(formula)).arg(expected).arg(complexity(expected)));
    };

    const Function* function = FunctionRepo::instance()->find("diff");
    check(function && function->name() == "Derivative"
              && function->domainType() == FunctionDomain::Calculus
              && FunctionRepo::instance()->domains().contains("Calculus"),
          "function metadata");

    CHECK_EVAL("diff(42)", "0");
    CHECK_EVAL("diff(x)", "1");
    CHECK_EVAL("DIFF(x^4)", "4*x^3");
    CHECK_EVAL("diff(x^4; x)", "4*x^3");
    CHECK_EVAL("diff(x^4; 2)", "12*x^2");
    CHECK_EVAL("diff(x^4; x; 2)", "12*x^2");
    CHECK_EVAL("diff(x^4; 1+1)", "12*x^2");
    CHECK_EVAL("diff(x^4; sqrt(4))", "12*x^2");
    CHECK_EVAL("diff(x^4; x; floor(2.5))", "12*x^2");
    CHECK_EVAL("diff(x^4; 0)", "x^4");
    CHECK_EVAL("diff(x^4; 4)", "24");
    CHECK_EVAL("diff(x^4; 5)", "0");
    CHECK_EVAL("diff(sin(x))", "cos(x)");
    CHECK_EVAL("diff(sin(x); 2)", "-sin(x)");
    CHECK_EVAL("diff(sin(x); 3)", "-cos(x)");
    CHECK_EVAL("diff(sin(x); 4)", "sin(x)");
    CHECK_EVAL("diff(exp(x); 100)", "exp(x)");
    CHECK_EVAL("diff(ln(x))", "1/x");
    CHECK_EVAL("diff(ln(x); 5)", "24/x^5");
    CHECK_EVAL("diff(1/x; 7)", "-5040/x^8");
    CHECK_EVAL("diff(sin(x^2))", "2*x*cos(x^2)");
    CHECK_EVAL("diff(π*x^2)", "2*π*x");
    CHECK_EVAL("diff(π+pi+e+ℯ)", "0");
    CHECK_EVAL("diff(e^x)", "e^x");
    CHECK_EVAL("diff(0^x)", "0");
    CHECK_EVAL("diff(x*y; x)", "y");
    CHECK_EVAL("diff(x*y; y)", "x");
    CHECK_EVAL("diff(x^2*y^3; x; 2)", "2*y^3");
    CHECK_EVAL("diff(x^2*y^3; y; 2)", "6*x^2*y");
    CHECK_EVAL("diff(x*y; z)", "0");
    CHECK_EVAL("diff(x*y; 0)", "x*y");
    CHECK_EVAL("diff((x+y) * 1; x; 0)", "(x+y) * 1");
    CHECK_EVAL("diff(x[m²]; 0)", "x[m^2]");
    CHECK_EVAL("diff(floor(x); 0)", "floor(x)");
    CHECK_EVAL("diff(1/0 + x; 0)", "1/0 + x");
    CHECK_EVAL("diff(diff(x^5); x; 2)", "60*x^2");
    CHECK_EVAL("2 + diff(x^4; 4)", "26");
    CHECK_EVAL("diff((-x + x^2 + 2*x^2) - (x^0 + 0*x))", "-1+6*x");
    CHECK_EVAL("diff(x*x*x + x^3)", "6*x^2");
    CHECK_EVAL("diff((x^2+1)/x)", "1-1/x^2");
    CHECK_EVAL("diff(x*y + y*x; x)", "2*y");
    checkForm("diff(3*x^2*y*sin(y) - x^2*y*sin(y); x)", "4*x*y*sin(y)");
    CHECK_EVAL("diff((x-x)*x)", "0");
    CHECK_EVAL("diff((0.5+0.25)*x)", "3/4");
    CHECK_EVAL("diff((0x4+0b11)*x)", "7");
    CHECK_EVAL("diff(x/3)", "1/3");
    CHECK_EVAL("diff(1/3*x/3)", "1/9");
    // Exact arithmetic crosses the native integer range without losing digits.
    CHECK_EVAL("diff(2147483647*x+2*x)", "2147483649");
    CHECK_EVAL("diff(-1073741824*x^2)", "-2147483648*x");
    CHECK_EVAL("diff(2147483648*x-2147483647*x)", "1");
    CHECK_EVAL("diff((2147483648+2147483646)*x/4)", "2147483647/2");
    CHECK_EVAL("diff(-2147483648*x/2147483647)", "-2147483648/2147483647");
    // Large coefficients fold into one exact number.
    CHECK_EVAL("diff(cos(x)^2; 125)", "-42535295865117307932921825928971026432*cos(x)*sin(x)");
    CHECK_EVAL("diff(exp(2*x); 130)", "1361129467683753853853498429727072845824*exp(2*x)");
    expectError("diff(x^100; 70)", "limit exceeded");
    CHECK_EVAL("diff(x^4; 1e30)", "0");
    expectError("diff(exp(x); 257)", "limit exceeded");
    CHECK_EVAL("diff(x*ln(x); 3)", "-1/x^2");
    CHECK_EVAL("diff(sqrt(x); 2)", "-1/(4*sqrt(x)^3)");

    // A simplified result can take any equivalent canonical form. It must
    // have the value of the expected form at several points and must not be
    // more complex than it.
    for (const auto& [expression, expected] : {
             // Polynomial expansion, only when it gives a simpler form.
             std::pair{"diff((x+1)^2 - x^2)", "2"},
             std::pair{"diff(2*(x+1)*(x-1))", "4*x"},
             std::pair{"diff((x+1)^3)", "3*(x+1)^2"},
             std::pair{"diff((1+x^2)^5)", "10*x*(1+x^2)^4"},
             // Like terms, with factors in any order. Zero terms vanish.
             std::pair{"diff(x*sin(x) - sin(x)*x)", "0"},
             std::pair{"diff(x^3*cos(x) - cos(x)*x^3 + x)", "1"},
             std::pair{"diff(sin(x+1) + sin(1+x))", "2*cos(x+1)"},
             std::pair{"diff(x^2*y + y*x^2; x)", "4*x*y"},
             // Common denominators: equal and compatible denominators, powers
             // of one base, and radicals as rational powers.
             std::pair{"diff(1/x + 1/x^2)", "-(x+2)/x^3"},
             std::pair{"diff(cos(x) + ln(x) - 1/x)", "-sin(x)+(x+1)/x^2"},
             std::pair{"diff(sqrt(x)/x; 3)", "-15/(8*sqrt(x)^7)"},
             std::pair{"diff(sqrt(x) + x^(1/2))", "1/sqrt(x)"},
             std::pair{"diff(x^(3/2) - x*sqrt(x))", "0"},
             std::pair{"diff(sqrt(1+x^2); 2)", "1/sqrt(1+x^2)^3"},
             // Common factors: numbers, symbols and powers. A factor is only
             // taken out when the result is simpler, as in 6*x^2-3.
             std::pair{"diff(x^2*exp(x); 5)", "exp(x)*(20+10*x+x^2)"},
             std::pair{"diff(cos(x)^2; 10)", "512*(sin(x)^2-cos(x)^2)"},
             std::pair{"diff(x^3/6 + x^2/4)", "x*(x+1)/2"},
             std::pair{"diff(exp(-x^2); 6)", "8*exp(-x^2)*(8*x^6-60*x^4+90*x^2-15)"},
             std::pair{"diff(2x^3 - 3x + 5)", "6*x^2-3"},
             // Cancellation with the denominator, also of polynomial factors.
             std::pair{"diff(exp(x)/x; 3)", "exp(x)*(x^3-3*x^2+6*x-6)/x^4"},
             std::pair{"diff((x^3+x^2)/(x+1))", "2*x"},
             std::pair{"diff((x^2+2*x+1)/(x+1)^3)", "-1/(x+1)^2"},
             std::pair{"diff((x^3-1)/(x-1); 2)", "2"},
             // All techniques together, over several passes.
             std::pair{"diff(1/(1+x^2); 3)", "24*x*(1-x^2)/(1+x^2)^4"},
             std::pair{"diff(arctan(x); 12)",
                       "159667200*x*(3-55*x^2+198*x^4-198*x^6+55*x^8-3*x^10)/(1+x^2)^12"},
             std::pair{"diff(sqrt(1+x^2); 6)", "45*(1-12*x^2+8*x^4)/sqrt(1+x^2)^11"},
             std::pair{"diff(√(1 + x²); 6)", "45*(1-12*x^2+8*x^4)/sqrt(1+x^2)^11"},
             std::pair{"diff(x^x; 3)", "x^x*(x^2*(ln(x)+1)^3+3*x*(ln(x)+1)-1)/x^2"},
             std::pair{"diff(sin(x)/x; 2)", "-sin(x)/x-2*cos(x)/x^2+2*sin(x)/x^3"},
             std::pair{"diff(1/(x^2*(1+x)); 2)", "2*(3+8*x+6*x^2)/(x^4*(1+x)^3)"},
             std::pair{"diff(sqrt(x); 20)", "-8200794532637891559375/(1048576*sqrt(x)^39)"},
             // The error functions, also of composite and radical arguments.
             std::pair{"diff(erf(x); 2)", "-4*x*exp(-x^2)/sqrt(π)"},
             std::pair{"diff(erf(x); 6)", "-16*x*exp(-x^2)*(15-20*x^2+4*x^4)/sqrt(π)"},
             std::pair{"diff(erfi(x); 3)", "4*exp(x^2)*(1+2*x^2)/sqrt(π)"},
             std::pair{"diff(erfc(2*x+1))", "-4*exp(-(2*x+1)^2)/sqrt(π)"},
             std::pair{"diff(erf(x) + erfc(x))", "0"},
             std::pair{"diff(x*erfi(x))", "erfi(x)+2*x*exp(x^2)/sqrt(π)"},
             std::pair{"diff(erfi(-x))", "-2*exp(x^2)/sqrt(π)"},
             std::pair{"diff(erf(sqrt(x)))", "exp(-x)/(sqrt(x)*sqrt(π))"},
             std::pair{"diff(erfc(x)^2)", "-4*erfc(x)*exp(-x^2)/sqrt(π)"},
             std::pair{"diff(sqrt(π)*erf(x)/2)", "exp(-x^2)"},
             std::pair{"diff(exp(-x^2); 4)", "4*exp(-x^2)*(3-12*x^2+4*x^4)"},
         }) {
        checkForm(QString::fromUtf8(expression), QString::fromUtf8(expected));
    }

    // The same input always gives the same form, and differentiating a
    // simplified result once more gives the next simplified result.
    for (const char* input : {"1/(1+x^2)", "sqrt(1+x^2)", "exp(x)/x", "x^2*exp(x)", "erf(x)", "erfi(2*x)"}) {
        for (int order = 1; order <= 4; ++order) {
            const QString lower = QStringLiteral("diff(%1; %2)").arg(QString::fromLatin1(input)).arg(order);
            const QString higher = QStringLiteral("diff(%1; %2)").arg(QString::fromLatin1(input)).arg(order + 1);
            const QString first = symbolicResult(lower);
            check(first == symbolicResult(lower), lower + " is not deterministic");
            const QString again = symbolicResult(QStringLiteral("diff(%1)").arg(first));
            check(again == symbolicResult(higher),
                  "diff(" + first + ") returned " + again + ", but " + higher + " returned "
                      + symbolicResult(higher));
        }
    }
    CHECK_EVAL("diff(x^4; 1e40)", "0");
    CHECK_EVAL("diff(2[m]; 1e40)", "0");
    CHECK_EVAL("5", "5");
    CHECK_EVAL("diff(x*ans)", "5");
    CHECK_EVAL("diff(ans*x^2)", "10*x");
    expectError("diff(ans*x)", "ans must hold a unitless number");
    const char* preciseAnswer = "0.123456789012345678901234567890123456789";
    evaluator.setVariable("ans", Quantity(HNumber(preciseAnswer)), Variable::BuiltIn);
    checkAt("diff(ans*x)", QString::fromLatin1(preciseAnswer));

    expectError("diff(x*y)", "ambiguous variable");
    expectError("diff(x*y; 2)", "ambiguous variable");
    expectError("diff(x-x+y)", "ambiguous variable");
    expectError("diff()", "wrong number of arguments");
    expectError("diff(x;x;1;0)", "wrong number of arguments");
    expectError("diff(x;1;0)", "variable name");
    expectError("diff(x;π;1)", "variable name");
    expectError("diff(x;x+1;2)", "variable name");
    expectError("diff(x;-1)", "invalid order");
    expectError("diff(x;1.5)", "invalid order");
    expectError("diff(x;2[m])", "invalid order");
    expectError("diff(x;x;2[rad])", "invalid order");
    expectError("diff(x;unknown+1)", "invalid order");
    expectError("diff(x;x;1/0)", "invalid order");
    expectError("diff(x; sum(1; 1e30; n))", "invalid order");
    expectError("diff(x; rand())", "invalid order");
    expectError("diff(floor(x))", "unsupported function floor");
    expectError("diff(mystery(x))", "unsupported function mystery");
    expectError("diff(sin(x;x);x)", "wrong number of arguments to sin");
    expectError("diff(x!)", "unsupported expression");
    expectError("diff(1+x%)", "unsupported expression");
    expectError("diff(x[°C])", "units with an offset");
    expectError("diff(sin(x[deg]))", "units in this function");
    expectError("diff(x[nonexistentunit])", "unknown unit");
    expectError("sqrt(diff(x^2))", "needs numeric values");
    expectError("[newtestunit]=diff(x^2)", "needs a numeric value");
    expectError("diff(exp(x); 10000000000)", "limit exceeded");
    expectError("diff(sin(exp(x^x)); 80)", "limit exceeded");
    expectError("diff(" + QString("sin(").repeated(110) + "x" + QString(")").repeated(111),
                "limit exceeded");
    expectError("diff(x; 1" + QString("+1").repeated(128) + ")", "limit exceeded");

    CHECK_EVAL("x=2", "2");
    CHECK_EVAL("y=3", "3");
    CHECK_EVAL("diff(x^4; x)", "4*x^3");
    CHECK_EVAL("diff(x^4; y)", "0");
    CHECK_EVAL("diff(x^4; y+0)", "24*x");
    CHECK_EVAL("diff(x*y; x)", "y");
    CHECK_EVAL("diff(x*y; x; y)", "0");
    CHECK_EVAL("diff(x[m])", "[m]");
    checkAt("diff(x^2*[m])", "4[m]");
    checkAt("diff(x[m/s])", "1[m/s]");
    CHECK_EVAL_SUCCESS("[diffunit]=2[m]");
    CHECK_EVAL("diff(x[diffunit])", "[diffunit]");
    checkAt("diff(2x^3 - 3x + 5)", "21");
    checkAt("diff((x+1)/(x-1))", "-2");
    checkAt("diff(x^-2)", "-1/4");
    checkAt("diff(x^(3/2))", "3*sqrt(2)/2");
    checkAt("diff(x^x)", "4*(1+ln(2))");
    checkAt("diff((x+2)^(3*x))", "4^6*(3*ln(4)+6/4)");
    checkAt("diff(2^x)", "4*ln(2)");
    checkAt("diff(sqrt(x))", "1/(2*sqrt(2))");
    checkAt("diff(cbrt(x^3-9))", "4");
    checkAt("diff(ln(x^2)+exp(x^2))", "1+4*exp(4)");
    checkAt("diff(log10(x)+log2(x))", "1/(2*ln(10))+1/(2*ln(2))");
    checkAt("diff(log(x; x^2))", "0");
    checkAt("diff(log(2; x))", "1/(2*ln(2))");
    checkAt("diff(cos(x)+tan(x)+cot(x)+sec(x)+csc(x))",
            "-sin(2)+sec(2)^2-csc(2)^2+sec(2)*tan(2)-csc(2)*cot(2)");
    checkAt("diff(arcsin(x/4))", "1/(2*sqrt(3))");
    checkAt("diff(arccos(x/4))", "-1/(2*sqrt(3))");
    checkAt("diff(arctan(x^2))", "4/17");
    checkAt("diff(arctan2(x; x^2))", "1/5");
    checkAt("diff(sinh(x^2)+cosh(x)+tanh(x))", "4*cosh(4)+sinh(2)+1/cosh(2)^2");
    checkAt("diff(arsinh(x)+arcosh(x)+artanh(x/4))", "1/sqrt(5)+1/sqrt(3)+1/3");
    checkAt("diff(1/(1+x^2); 10)", "10!*sin(11*arctan(1/2))/5^5.5");
    checkAt("diff(sqrt(x); 20)", "gamma(1.5)/gamma(1.5-20)*2^(-19.5)");
    checkAt("diff(exp(x)/x; 3)", "exp(2)/8");
    checkAt("diff(cos(x)/(1+sin(x)); 2)", "cos(2)/(1+sin(2))^2");
    checkAt("diff(exp(x)/(1+exp(x)); 3)", "exp(2)*(1-4*exp(2)+exp(4))/(1+exp(2))^4");
    checkAt("diff(1/(x^2*(1+x)); 2)", "6/2^4-2/2^3+2/3^3");
    checkAt("diff(sqrt(x)/x; 3)", "-15/8*2^(-3.5)");
    checkAt("diff(sqrt(1+x^2); 6)", "3645/5^5.5");

    Settings* settings = Settings::instance();
    const QScopedValueRollback<char> restoreAngle(settings->angleUnit);
    for (const auto& mode : {qMakePair('d', "π/180"), qMakePair('g', "π/200"),
                             qMakePair('t', "2*π"), qMakePair('v', "2*π")}) {
        settings->angleUnit = mode.first;
        const QString scale = QString::fromUtf8(mode.second);
        checkAt("diff(sin(x))", "(" + scale + ")*cos(x)");
        checkAt("diff(sin(x);2)", "-(" + scale + ")^2*sin(x)");
        checkAt("diff(arcsin(x/4))", "1/(2*sqrt(3)*(" + scale + "))");
        checkAt("diff(sin(arctan(x)))", "cos(arctan(x))/(1+x^2)");
    }
    settings->angleUnit = 'r';
    {
        const QScopedValueRollback<bool> restoreComplex(settings->complexNumbers, true);
        const QScopedValueRollback<bool> restoreDMath(DMath::complexMode, true);
        evaluator.initializeBuiltInVariables();
        CHECK_EVAL("diff(i*x^2)", "2*i*x");
        expectError("diff(x;2+i)", "invalid order");
    }
    evaluator.initializeBuiltInVariables();

    CHECK_USERFUNC_SET("derivative_with_order(x; n)=diff(x^4; x; n)");
    CHECK_EVAL("derivative_with_order(2; 2)", "12*x^2");
    expectError("diff(derivative_with_order(x; 2))", "unsupported function");

    CHECK_EVAL("derivative(x^4; x; 2)", "12*x^2");
    CHECK_EVAL("DERIVATIVE(5)", "0");
    expectError("derivative(x; -1)", "invalid order");

    evaluator.setExpression("diff(x^4)");
    const Quantity derivative = evaluator.evalUpdateAns();
    const HistoryEntry entry(evaluator.expression(), derivative, evaluator.interpretedExpression());
    QJsonObject serialized;
    entry.serialize(serialized);
    const HistoryEntry restored(serialized);
    check(derivative.isSymbolic() && restored.result() == derivative
              && evaluator.getVariable("ans").value() == derivative,
          "symbolic history and ans");
    const auto lines = ResultLineFormatUtils::formatResultLinesForDisplay(
        entry.expr(), entry.interpretedExpr(), restored.result(), true, true, &evaluator);
    check(lines.size() == 2
              && lines.constLast() == "= " + Evaluator::formatInterpretedExpressionForDisplay("4*x^3", &evaluator),
          "derivative display");
}

static void test_calculus_integration()
{
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    const QScopedValueRollback<Evaluator*> useEvaluator(eval, &evaluator);
    Settings* settings = Settings::instance();
    const QScopedValueRollback<int> precision(settings->resultPrecision, 40);
    const QScopedValueRollback<char> angle(settings->angleUnit, 'r');

    const auto check = [](bool passed, const QString& description) {
        ++eval_total_tests;
        if (!passed) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << "integrate: " << qPrintable(description) << endl;
        }
    };
    const auto evaluate = [&](const QString& expression) {
        evaluator.setExpression(expression);
        return evaluator.evalNoAssign();
    };
    const auto expectError = [&](const QString& expression, const QString& message) {
        evaluate(expression);
        check(evaluator.error().contains(message), expression + " returned " + evaluator.error());
    };
    const auto compare = [&](const QString& expression, const QString& formula, bool approximate = false) {
        const Quantity result = evaluate(expression);
        if (!evaluator.error().isEmpty() || result.isNan()) {
            check(false, expression + " returned " + evaluator.error());
            return;
        }
        const Quantity numeric = result.isSymbolic() ? evaluate(result.symbolicExpression()) : result;
        if (!evaluator.error().isEmpty()) {
            check(false, DMath::format(result) + " returned " + evaluator.error());
            return;
        }
        const Quantity expected = evaluate(formula);
        const Quantity difference = DMath::abs(numeric - expected);
        check(evaluator.error().isEmpty() && !difference.isNan() && numeric.sameDimension(expected)
                  && difference.numericValue().real < HNumber("1e-32")
                  && result.isApproximate() == approximate,
              expression + " returned " + DMath::format(result) + ", expected " + formula);
    };

    const Function* function = FunctionRepo::instance()->find("integrate");
    check(function && function->name() == "Integral" && function->domainType() == FunctionDomain::Calculus,
          "function metadata");
    CHECK_EVAL("x=2", "2");
    CHECK_EVAL("y=3", "3");
    CHECK_EVAL("integrate(0)", "0");
    CHECK_EVAL("integrate(5)", "5*x");
    CHECK_EVAL("integrate(1/x)", "ln(abs(x))");
    CHECK_EVAL("integrate(2*x*cos(x^2))", "sin(x^2)");
    CHECK_EVAL("integrate(π)", "π*x");
    CHECK_EVAL("integral(x^2)", "x^3/3");
    CHECK_EVAL("integral(exp(-x); x; 0; inf)", "1");
    expectError("integral(exp(x); 0; inf)", "divergent integral");

    const std::pair<const char*, const char*> indefinite[] = {
        {"integrate(x)", "x^2/2"},
        {"integrate(x^2)", "x^3/3"},
        {"integrate(x^2; x)", "x^3/3"},
        {"integrate(x^2; y)", "x^2*y"},
        {"integrate(3*x^2 + 2*x + 1)", "x^3 + x^2 + x"},
        {"integrate((x+1)*(x+2))", "x^3/3+3*x^2/2+2*x"},
        {"integrate(1/x^2)", "-1/x"},
        {"integrate(sqrt(x))", "2*x^(3/2)/3"},
        {"integrate(x^(3/2))", "2*x^(5/2)/5"},
        {"integrate(exp(x))", "exp(x)"},
        {"integrate(exp(2*x))", "exp(2*x)/2"},
        {"integrate(2^x)", "2^x/ln(2)"},
        {"integrate(sin(x))", "-cos(x)"},
        {"integrate(cos(x))", "sin(x)"},
        {"integrate(sin(2*x))", "-cos(2*x)/2"},
        {"integrate(sinh(x))", "cosh(x)"},
        {"integrate(cosh(x))", "sinh(x)"},
        {"integrate(ln(x))", "x*ln(x)-x"},
        {"integrate(x*exp(x))", "(x-1)*exp(x)"},
        {"integrate(x*y; x)", "x^2*y/2"},
        {"integrate(x*y; y)", "x*y^2/2"},
        {"integrate((x+1)/(1+x^2))", "ln(1+x^2)/2+arctan(x)"},
        {"integrate(1/(x+1))", "ln(abs(x+1))"},
        {"integrate(x/(x+1))", "x-ln(abs(x+1))"},
        {"integrate(exp(-x^2))", "sqrt(π)*erf(x)/2"},
        {"integrate(x^2*exp(-x^2))", "sqrt(π)*erf(x)/4-x*exp(-x^2)/2"},
        {"integrate(exp(1+x-2*x^2))", "sqrt(2*π)*exp(9/8)*erf(sqrt(2)*(x-1/4))/4"},
        {"integrate(2^(-x^2))", "sqrt(π/ln(2))*erf(x*sqrt(ln(2)))/2"},
        {"integrate(erf(x))", "x*erf(x)+exp(-x^2)/sqrt(π)"},
        {"integrate(erfc(2*x))", "x*erfc(2*x)-exp(-4*x^2)/(2*sqrt(π))"},
        {"diff(erf(x^2))", "4*x*exp(-x^4)/sqrt(π)"},
        {"diff(erfc(x))", "-2*exp(-x^2)/sqrt(π)"},
        {"integrate(exp(x^2))", "sqrt(π)*erfi(x)/2"},
        {"integrate(x^2*exp(x^2))", "x*exp(x^2)/2-sqrt(π)*erfi(x)/4"},
        {"integrate(exp(x^2+x+1))", "exp(3/4)*sqrt(π)*erfi(x+1/2)/2"},
        {"integrate(erfi(x))", "x*erfi(x)-exp(x^2)/sqrt(π)"},
        {"integrate(x*erfc(x))", "x^2*erfc(x)/2-x*exp(-x^2)/(2*sqrt(π))+erf(x)/4"},
        {"integrate(x^2*erf(x))", "x^3*erf(x)/3+(1+x^2)*exp(-x^2)/(3*sqrt(π))"},
        {"diff(erfi(x^2))", "4*x*exp(x^4)/sqrt(π)"},
        {"erfi(1)", "1.65042575879754287602533772956136244389567987487402"},
        {"erfi(-2)", "-18.56480241457555259870429191324101719885800172608341"},
        {"erfi(0.5)", "0.614952094696510980839681185623641393051345617895404"},
        {"erfi(-0.001)", "-0.00112837954322201444367725926230101222679458040458702"},
        {"erfi(5)", "8298273880.676803516146223190746919951872735737541398"},
        {"erfi(20)/1.474797539628786202447733153131835124599259283304478e172", "1"},
        {"erfi(3)+erfi(-3)", "0"},
        // A polynomial over a quadratic.
        {"integrate(1/(x^2-9))", "ln(abs((x-3)/(x+3)))/6"},
        {"integrate(1/(x^2+2*x+5))", "arctan((x+1)/2)/2"},
        {"integrate((2*x+3)/(x^2+3*x+2))", "ln(abs(x^2+3*x+2))"},
        {"integrate(1/(x^2+2*x+1))", "-1/(x+1)"},
        {"integrate((5*x-1)/(3*x^2+x+2))", "5*ln(3*x^2+x+2)/6-11*arctan((6*x+1)/sqrt(23))/(3*sqrt(23))"},
        // A polynomial times a logarithm or an inverse function, by parts.
        {"integrate(arctan(x))", "x*arctan(x)-ln(1+x^2)/2"},
        {"integrate(arsinh(x))", "x*arsinh(x)-sqrt(1+x^2)"},
        {"integrate(ln(x)^2)", "x*ln(x)^2-2*x*ln(x)+2*x"},
        {"integrate(x^3*ln(x))", "x^4*ln(x)/4-x^4/16"},
        {"integrate(log10(x))", "x*log10(x)-x/ln(10)"},
        // An exponential times a sine or cosine.
        {"integrate(exp(-x)*sin(x))", "-exp(-x)*(sin(x)+cos(x))/2"},
        {"integrate(exp(2*x)*cos(3*x))", "exp(2*x)*(2*cos(3*x)+3*sin(3*x))/13"},
    };
    for (const auto& pair : indefinite)
        compare(pair.first, pair.second);

    for (const char* expression : {"0", "5", "x", "x^3+2*x-5", "1/x", "1/x^2", "sqrt(x)",
                                   "exp(2*x)", "sin(2*x)", "cos(x)", "sinh(x)", "cosh(x)",
                                   "ln(x)", "x*exp(x)", "x^2*sin(x)", "2*x*cos(x^2)",
                                   "(x+1)/(1+x^2)", "y*x^2", "abs(x)", "exp(-x^2)",
                                   "x^3*exp(-x^2/2)", "(x+1)*exp(1+x-2*x^2)", "exp(-x^2)*exp(x)",
                                   "2^(-x^2)", "erf(x)", "erfc(3*x)", "exp(x^2)", "erfi(2*x)",
                                   "x*erfc(x)", "x^2*erfi(x)", "(x+1)*erf(2*x-1)", "x^9*erf(x)",
                                   "x^5*exp(-x^2)", "exp(-x^2)*exp(x)", "erf(sqrt(2)*x)",
                                   "1/(x^2-9)", "1/(x^2+2*x+5)", "(5*x-1)/(3*x^2+x+2)", "x^4/(x^2-x-6)",
                                   "arctan(x)", "x*arctan(x)", "ln(x)^3", "x^2*ln(x)", "arsinh(x)",
                                   "artanh(x/4)", "exp(-x)*sin(2*x)", "exp(x)*cos(x)"}) {
        compare(QStringLiteral("diff(integrate(%1; x); x)").arg(QString::fromLatin1(expression)), expression);
    }
    CHECK_EVAL("x=-2", "-2");
    compare("diff(integrate(1/x); x)", "1/x");
    CHECK_EVAL("x=2", "2");

    CHECK_EVAL("integrate(x; 0; 1)", "1/2");
    CHECK_EVAL("integrate(x; x; 0; 1)", "1/2");
    CHECK_EVAL("integrate(x^2; 0; 3)", "9");
    CHECK_EVAL("integrate(2147483647*x+x; 0; 1)", "1073741824");
    CHECK_EVAL("integrate(x^2; 3; 0)", "-9");
    CHECK_EVAL("integrate(x^2; 2; 2)", "0");
    CHECK_EVAL("integrate(exp(-x^2); 0; 0)", "0");
    CHECK_EVAL("integrate(5; 0; 10)", "50");
    CHECK_EVAL("integrate(sin(x); 0; π)", "2");
    CHECK_EVAL("integrate(cos(x); 0; π/2)", "1");
    CHECK_EVAL("integrate(1/x; 1; 2)", "ln(2)");
    CHECK_EVAL("integrate(1/x; -2; -1)", "-ln(2)");
    CHECK_EVAL("integrate(1/(1+x^2); 0; 1)", "π/4");
    CHECK_EVAL("integrate(1/sqrt(x); 0; 1)", "2");
    CHECK_EVAL("integrate(ln(x); 0; 1)", "-1");
    CHECK_EVAL("integrate(ln(2-x); 1; 2)", "-1");
    CHECK_EVAL("integrate(x; 0; floor(2.5))", "2");
    CHECK_EVAL("integrate(exp(-x); 0; inf)", "1");
    CHECK_EVAL("integrate(exp(-x); 0; INF)", "1");
    CHECK_EVAL(QStringLiteral("integrate(exp(-x); 0; %1)").arg(UnicodeChars::Infinity), "1");
    CHECK_EVAL("integrate(exp(-2*x); inf; 0)", "-1/2");
    CHECK_EVAL("integrate(exp(x); -inf; 0)", "1");
    CHECK_EVAL("integrate(1/x^2; 1; inf)", "1");
    CHECK_EVAL("integrate(1/(1+x^2); 0; inf)", "π/2");
    CHECK_EVAL("integrate(1/(1+x^2); -inf; inf)", "π");
    CHECK_EVAL("integrate(0; -inf; inf)", "0");
    CHECK_EVAL("integrate(x; a; a)", "0");
    const Quantity parameter = evaluate("integrate(x; 0; a)");
    check(parameter.isSymbolic() && parameter.symbolicExpression().contains("a^2"),
          "a free bound should stay symbolic");
    CHECK_EVAL("a=3", "3");
    CHECK_EVAL("integrate(x; 0; a)", "9/2");
    CHECK_EVAL("integrate(1; 0; a+π)", "3+π");
    CHECK_USERFUNC_SET("area_to(a)=integrate(x; x; 0; a)");
    CHECK_EVAL("area_to(4)", "8");
    compare("integrate(y*x; x; 0; 1)", "3/2");
    compare("integrate(log(2; x); 1; 2)", "(2*ln(2)-1)/ln(2)");
    compare("integrate(3[m/s]; 0[s]; 2[s])", "6[m]");
    compare("integrate(t*[m/s^2]; t; 0[s]; 2[s])", "2[m]");
    compare("integrate(2[m/s]; 30[s]; 1[min])", "60[m]");
    compare("integrate(1; 0[s]; 2[s])", "2[s]");

    // A quadratic exponent gives the error function, and its limits at infinity.
    const QString gaussian = QStringLiteral("0.746824132812427025399467436131853005354499686812606");
    compare("integrate(exp(-x^2); 0; 1)", gaussian);
    compare("integrate(exp(-x^2); 1; 0)", "-" + gaussian);
    CHECK_EVAL("integrate(exp(-x^2); -inf; inf)", "sqrt(π)");
    CHECK_EVAL(QString::fromUtf8("integrate(exp(−x²);−∞;∞)"), "sqrt(π)");
    CHECK_EVAL("integrate(exp(-x^2); 0; inf)", "sqrt(π)/2");
    CHECK_EVAL("integrate(exp(-π*x^2); -inf; inf)", "1");
    CHECK_EVAL("integrate(x*exp(-x); 0; inf)", "1");
    compare("integrate(exp(-x^2); -1; 1)", "sqrt(π)*erf(1)");
    compare("integrate(exp(-(x-3)^2); 3; inf)", "sqrt(π)/2");
    compare("integrate(exp(-x^2/2); -inf; inf)", "sqrt(2*π)");
    compare("integrate(exp(-8*x^2); -inf; 0)", "sqrt(π/8)/2");
    compare("integrate(x^2*exp(-x^2); -inf; inf)", "sqrt(π)/2");
    compare("integrate(x^4*exp(-x^2); -inf; inf)", "3*sqrt(π)/4");
    compare("integrate((x+1)^2*exp(x-x^2); -inf; inf)", "11*exp(1/4)*sqrt(π)/4");
    compare("integrate(exp(-x^2)*exp(x); -inf; inf)", "exp(1/4)*sqrt(π)");
    compare("integrate(2^(-x^2); 0; inf)", "sqrt(π/ln(2))/2");
    // A quadratic exponent that opens upwards gives erfi.
    compare("integrate(exp(x^2); 0; 1)", "sqrt(π)*erfi(1)/2");
    compare("integrate(x^2*exp(x^2); -1; 1)", "exp(1)-sqrt(π)*erfi(1)/2");
    // Where u grows, erfc(u) falls like exp(-u^2).
    CHECK_EVAL("integrate(erfc(x); 0; inf)", "1/sqrt(π)");
    CHECK_EVAL("integrate(x*erfc(x); 0; inf)", "1/4");
    compare("integrate(x^2*erfc(x); 0; inf)", "1/(3*sqrt(π))");
    CHECK_EVAL("integrate(erfc(-x); -inf; 0)", "1/sqrt(π)");
    compare("integrate(erfi(x); 0; 1)", "erfi(1)-(e-1)/sqrt(π)");
    // Shifted and scaled Gaussians, moments, reversed and free bounds.
    compare("integrate(exp(-(x-1)^2); -inf; inf)", "sqrt(π)");
    compare("integrate(x*exp(-(x-1)^2); -inf; inf)", "sqrt(π)");
    compare("integrate(x^2*exp(-x^2/2); -inf; inf)", "sqrt(2*π)");
    compare("integrate(x^2*exp(-x^2-2*x); -inf; inf)", "3*e*sqrt(π)/2");
    compare("integrate(exp(-(x-3)^2/2)/sqrt(2*π); -inf; inf)", "1");
    compare("integrate(exp(-2*x)*exp(-x^2); 0; inf)", "e*sqrt(π)*erfc(1)/2");
    compare("integrate(x^24*exp(-x^2); -inf; inf)", "316234143225*sqrt(π)/4096");
    compare("integrate(exp(-x^2)*y; x; -inf; inf)", "3*sqrt(π)");
    CHECK_EVAL("integrate(x^3*exp(-x^2); -inf; inf)", "0");
    CHECK_EVAL("integrate(exp(-x^2); inf; -inf)", "-sqrt(π)");
    CHECK_EVAL("integrate(exp(-x^2); -b; b)", "sqrt(π)*erf(b)");
    // oo is infinity as in SymPy, and erf(±oo) and erfc(±oo) simplify.
    CHECK_EVAL("integrate(exp(-x^2); -oo; oo)", "sqrt(π)");
    CHECK_EVAL("integrate(exp(-x^2); 0; oo)", "sqrt(π)/2");
    CHECK_EVAL("integrate(exp(-x^2); 0; -oo)", "-sqrt(π)/2");
    CHECK_EVAL("integrate(exp(-x^2-2*x); -oo; oo)", "e*sqrt(π)");
    compare("integrate(exp(-x^2-2*x); -1; oo)", "e*sqrt(π)/2");
    CHECK_EVAL("integrate(erfc(x); 0; oo)", "1/sqrt(π)");
    compare("integrate(erfc(x)-erfc(x+1); 0; oo)", "1/sqrt(π)+erfc(1)-exp(-1)/sqrt(π)");
    // A variable named oo is not infinity.
    CHECK_EVAL("oo=3", "3");
    compare("integrate(exp(-x^2); -oo; oo)", "sqrt(π)*erf(3)");
    evaluator.unsetVariable("oo");
    // The documented limits of these rules.
    expectError("integrate(exp(-b*x^2); x)", "symbolic integration is unsupported");
    expectError("integrate(x^25*exp(-x^2))", "symbolic integration is unsupported");
    expectError("integrate(x^24*erf(x))", "symbolic integration is unsupported");
    expectError("integrate(x*exp(-x^2)*erf(x))", "symbolic integration is unsupported");
    expectError("integrate(exp(x^2)*exp(-x^2))", "symbolic integration is unsupported");
    expectError("integrate(exp(-x^2)*erfi(x); 0; inf)", "could not establish convergence");
    expectError("integrate(erf(x)-1; 0; inf)", "could not establish convergence");
    expectError("integrate(exp(-(t/[s])^2); t; -inf[s]; inf[s])", "domain or convergence");
    expectError("2*integrate(exp(-x^2); -inf; inf)", "needs numeric values");

    // Symbolic roots show as √, and a root keeps its power outside.
    const auto resultLine = [&](const QString& expression) {
        const Quantity value = evaluate(expression);
        const auto lines = ResultLineFormatUtils::formatResultLinesForDisplay(
            expression, {}, value, false, true, &evaluator);
        return lines.isEmpty() ? QString() : lines.constLast().simplified();
    };
    check(resultLine("integrate(2^(-x^2); -inf; inf)") == QString::fromUtf8("= √π / √(ln(2))"),
          "show square roots as √");
    check(resultLine("diff(sqrt(1+x^2); 6)") == QString::fromUtf8("= 45 · (1 − 12 · x² + 8 · x⁴) / √(1 + x²)¹¹"),
          "show the power of a root outside");
    check(Evaluator::formatInterpretedExpressionForDisplay(QString::fromUtf8("√(x)^2"), &evaluator)
              == QString::fromUtf8("√(x)²")
              && Evaluator::formatInterpretedExpressionForDisplay("sqrt(x)^3", &evaluator) == QString::fromUtf8("sqrt(x)³")
              && Evaluator::formatInterpretedExpressionForDisplay("sin(x)^2", &evaluator) == QString::fromUtf8("sin²(x)"),
          "keep the power of a root outside");
    compare("integrate(exp(-x)/sqrt(x); 0; 1)", "sqrt(π)*erf(1)", true);
    compare("integrate(exp(x-1)/sqrt(1-x); 0; 1)", "sqrt(π)*erf(1)", true);
    compare("integrate(exp(-x^2)*[m]; 0; 1)", gaussian + "[m]");
    compare("integrate(exp(-(t/[s])^2)*[m/s]; t; 0[s]; 1[s])", gaussian + "[m]", true);
    // An infinite slope at an endpoint stalls the bisection. A double
    // exponential rule finishes these.
    compare("integrate(sqrt(1-x^2); -1; 1)", "π/2", true);
    compare("integrate(sqrt(1-x^2); 0; 1)", "π/4", true);
    compare("integrate(sqrt(x)*exp(x); 0; 1)", "e-sqrt(π)*erfi(1)/2", true);
    compare("integrate(arcsin(x); 0; 1)", "π/2-1");
    const QString quartic = QStringLiteral("0.844838594757102400764046930699765966133066202288086");
    compare("integrate(exp(-x^4); 0; 1)", quartic, true);
    compare("2*integrate(exp(-x^4); 0; 1)", "2*" + quartic, true);
    const Quantity approximate = evaluate("integrate(exp(-x^4); 0; 1)");
    QJsonObject stored;
    approximate.serialize(stored);
    check(Quantity::deSerialize(stored).isApproximate(), "save the approximation marker");
    const auto lines = ResultLineFormatUtils::formatResultLinesForDisplay(
        "integrate(exp(-x^4); 0; 1)", {}, approximate, false, true, &evaluator);
    check(lines.size() == 1 && lines.at(0).startsWith(
              ResultLineFormatUtils::resultLinePrefix(MathDsl::Approximate)),
          "show the approximation marker");

    for (const auto& mode : {qMakePair('d', "180"), qMakePair('g', "200"),
                             qMakePair('t', "1/2"), qMakePair('v', "1/2")}) {
        settings->angleUnit = mode.first;
        compare("integrate(sin(x); 0; " + QString::fromLatin1(mode.second) + ")",
                "2*(" + QString::fromLatin1(mode.second) + ")/π");
        compare("diff(integrate(cos(x); x); x)", "cos(x)");
        compare("diff(integrate(exp(x)*sin(x); x); x)", "exp(x)*sin(x)");
        compare("diff(integrate(arctan(x); x); x)", "arctan(x)");
        compare("diff(integrate(1/(x^2+2*x+5); x); x)", "1/(x^2+2*x+5)");
        // The error functions do not depend on the angle mode.
        CHECK_EVAL("integrate(exp(-x^2); -inf; inf)", "sqrt(π)");
        compare("diff(erf(x))", "2*exp(-x^2)/sqrt(π)");
    }
    settings->angleUnit = 'r';

    expectError("integrate(x*y)", "ambiguous variable");
    expectError("integrate(x*y; 0; 1)", "ambiguous variable");
    expectError("integrate()", "wrong number of arguments");
    expectError("integrate(x;x;0;1;2)", "wrong number of arguments");
    expectError("integrate(x;2)", "variable name");
    expectError("integrate(x;π;0;1)", "variable name");
    expectError("integrate(x;0;1/0)", "invalid integration bound");
    expectError("integrate(x;0[s];1[m])", "compatible units");
    expectError("integrate(x+1[m];0[s];2[s])", "incompatible units");
    expectError("integrate(1/x; -1; 1)", "divergent integral");
    expectError("integrate(x^(-1); -1; 1)", "divergent integral");
    expectError("integrate(exp(x)/x; 0; 1)", "divergent integral");
    expectError("integrate(1/x^2; -1; 1)", "divergent integral");
    expectError("integrate(1/x; 0; 1)", "divergent integral");
    expectError("integrate(1/(x^2-1); -2; 2)", "divergent integral");
    expectError("integrate(1/x; 0; 0)", "invalid integrand");
    expectError("integrate(1/x; 1; inf)", "divergent integral");
    expectError("integrate(exp(x); 0; inf)", "divergent integral");
    expectError("integrate(1; -inf; inf)", "divergent integral");
    expectError("integrate(tan(x); 0; π)", "domain or convergence");
    expectError("integrate(sqrt(x); -1; 1)", "domain or convergence");
    expectError("integrate(x; inf; inf)", "invalid infinite");
    expectError("integrate(exp(-x^4))", "symbolic integration is unsupported");
    // Integrands that do not fall fast enough at an infinite bound.
    for (const char* expression : {"integrate(exp(x^2); 0; inf)", "integrate(x*exp(x^2); -inf; 0)",
                                   "integrate(erf(x); 0; inf)", "integrate(erfc(x); -inf; 0)",
                                   "integrate(erfi(x); -inf; 0)", "integrate(x^2; 0; inf)",
                                   "integrate(x/(x^2+1); 0; inf)", "integrate(1/(x+1); 0; inf)",
                                   "integrate(exp(x^2-x); -inf; 0)", "integrate(x^3*exp(x^2/4); 1; inf)"}) {
        expectError(expression, "divergent integral");
    }
    expectError("integrate(floor(x); 0; 1)", "unsupported function");
    expectError("integrate(cos(10^5*x^2); 0; 1)", "rapidly varying integrand");
    expectError("integrate(exp(-10^8*(x-0.12345)^4); 0; 1)", "rapidly varying integrand");
    expectError("integrate(" + QString("sin(").repeated(110) + "x" + QString(")").repeated(111),
                "limit exceeded");

    // Live results stop slow calculations when the time limit runs out. Quick
    // ones do not check the limit, so they still give a result.
    evaluator.setTimeLimit(QDeadlineTimer(0));
    check(evaluate("1+2") == Quantity(3) && !evaluator.stoppedForTimeLimit(), "quick result with a time limit");
    check(evaluate("integrate(exp(-x^4); 0; 1)").isNan() && evaluator.stoppedForTimeLimit(),
          "stop a numerical integral for the time limit");
    evaluator.setTimeLimit(QDeadlineTimer(QDeadlineTimer::Forever));
    check(!evaluator.stoppedForTimeLimit(), "clear the time limit");
    compare("integrate(exp(-x^4); 0; 1)", quartic, true);

    const Function* imaginaryError = FunctionRepo::instance()->find("erfi");
    check(imaginaryError && imaginaryError->name() == "Imaginary Error Function"
              && imaginaryError->domainType() == FunctionDomain::SpecialFunctions,
          "erfi metadata");
    CHECK_EVAL("erfi(0)", "0");
    expectError("erfi(1e10)", "overflow");
    expectError("erfi(1[m])", "dimension");

    CHECK_EVAL("inf=2", "2");
    CHECK_EVAL("integrate(x; 0; inf)", "2");
    {
        const QScopedValueRollback<bool> complex(settings->complexNumbers, true);
        const QScopedValueRollback<bool> dmath(DMath::complexMode, true);
        evaluator.initializeBuiltInVariables();
        expectError("integrate(x; 0; i)", "real scalar");
        // Only real arguments, as for erf and erfc.
        expectError("erfi(1+i)", "undefined for argument domain");
    }
}

static void test_calculus_limits()
{
    Settings* settings = Settings::instance();
    const QScopedValueRollback<char> angle(settings->angleUnit, 'r');
    const QScopedValueRollback<int> precision(settings->resultPrecision, 40);
    const QScopedValueRollback<bool> complex(settings->complexNumbers, false);
    const QScopedValueRollback<bool> dmath(DMath::complexMode, false);
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    const QScopedValueRollback<Evaluator*> useEvaluator(eval, &evaluator);

    const auto check = [](bool passed, const QString& description) {
        ++eval_total_tests;
        if (!passed) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << "lim: " << qPrintable(description) << endl;
        }
    };
    const auto evaluate = [&](const QString& expression) {
        evaluator.setExpression(expression);
        return evaluator.evalNoAssign();
    };
    const auto expectError = [&](const QString& expression, const QString& message) {
        const Quantity result = evaluate(expression);
        check(result.isNan() && evaluator.error().contains(message), expression + " returned " + evaluator.error());
    };
    const auto compare = [&](const QString& expression, const QString& formula, bool approximate = false) {
        const Quantity result = evaluate(expression);
        if (!evaluator.error().isEmpty() || result.isNan()) {
            check(false, expression + " returned " + evaluator.error());
            return;
        }
        const Quantity actual = result.isSymbolic() ? evaluate(result.symbolicExpression()) : result;
        const Quantity expected = evaluate(formula);
        const Quantity difference = DMath::abs(actual - expected);
        check(!difference.isNan() && actual.sameDimension(expected)
                  && difference.numericValue().real < HNumber("1e-30")
                  && result.isApproximate() == approximate,
              expression + " returned " + DMath::format(result) + ", expected " + formula);
    };

    const Function* function = FunctionRepo::instance()->find("lim");
    check(function && function->name() == "Limit" && function->domainType() == FunctionDomain::Calculus,
          "function metadata");
    expectError("limit(abs(x)/x; 0)", "does not exist");
    for (const auto& [expression, result] : {
             std::pair{"lim(5; 0)", "5"},
             std::pair{"lim(x^2; 3)", "9"},
             std::pair{"lim(x^2; x; 3)", "9"},
             std::pair{"lim(sin(x)/x; 0)", "1"},
             std::pair{"lim((4294967296*x)/(2147483648*x); 0)", "2"},
             std::pair{"lim(tan(x)/x; 0)", "1"},
             std::pair{"lim(arcsin(x)/x; 0)", "1"},
             std::pair{"lim((1-cos(x))/x^2; 0)", "1/2"},
             std::pair{"lim((exp(x)-1)/x; 0)", "1"},
             std::pair{"lim(ln(1+x)/x; 0)", "1"},
             std::pair{"lim((sin(x)-x)/x^3; 0)", "-1/6"},
             std::pair{"lim((exp(x)-1-x)/x^2; 0)", "1/2"},
             std::pair{"lim((ln(1+x)-x)/x^2; 0)", "-1/2"},
             std::pair{"lim((x^2-1)/(x-1); 1)", "2"},
             std::pair{"lim((sqrt(1+x)-1)/x; 0)", "1/2"},
             std::pair{"lim((1-cos(sqrt(x)))/x; 0; 1)", "1/2"},
             std::pair{"lim(tan(x); 1)", "tan(1)"},
             std::pair{"lim(abs(x); 0)", "0"},
             std::pair{"lim(0*(1/x); 0)", "0"},
             std::pair{"lim(abs(x)/x; 0; -1)", "-1"},
             std::pair{"lim(abs(x)/x; 0; 1)", "1"},
             std::pair{"lim(abs(x)/x; x; 0; -1)", "-1"},
             std::pair{"lim(abs(x)/x; x; 0; 1)", "1"},
             std::pair{"lim(sqrt(x); 0; 1)", "0"},
             std::pair{"lim(floor(x); 2; -1)", "1"},
             std::pair{"lim(floor(x); 2; 1)", "2"},
             std::pair{"lim(ceil(x); 2; -1)", "2"},
             std::pair{"lim(ceil(x); 2; 1)", "3"},
             std::pair{"lim(1/x; inf)", "0"},
             std::pair{"lim(1/x; -inf)", "0"},
             std::pair{"lim(exp(x); -inf)", "0"},
             std::pair{"lim(ln(x)/x; inf)", "0"},
             std::pair{"lim(x^100/exp(x); inf)", "0"},
             std::pair{"lim(exp(-exp(x)); inf)", "0"},
             std::pair{"lim((2*x+1)/(3*x-2); inf)", "2/3"},
             std::pair{"lim(x-x^2/(x+1); inf)", "1"},
             std::pair{"lim(arctan(x); inf)", "pi/2"},
             std::pair{"lim(arctan(x); -inf)", "-pi/2"},
             std::pair{"lim(sin(x)/x; inf)", "0"},
             std::pair{"lim(x*sin(1/x); 0)", "0"},
             std::pair{"lim(sin(x)^2/x; inf)", "0"},
             std::pair{"lim(exp(-x)*cos(x); inf)", "0"},
             std::pair{"lim(x*ln(x); 0; 1)", "0"},
             std::pair{"lim(sqrt(x^2+x)-x; inf)", "1/2"},
             std::pair{"lim(x^x; 0; 1)", "1"},
             std::pair{"lim((1+1/x)^x; inf)", "e"},
             std::pair{"lim(x^(1/x); inf)", "1"},
             std::pair{"lim(erf(x); inf)", "1"},
             std::pair{"lim(erf(x); -inf)", "-1"},
             std::pair{"lim(erfc(x); inf)", "0"},
             std::pair{"lim(erfc(x); -inf)", "2"},
             std::pair{"lim(erf(x)/x; 0)", "2/sqrt(pi)"},
             std::pair{"lim(erfi(x)/x; 0)", "2/sqrt(pi)"},
             std::pair{"lim((erfc(x)-1)/x; 0)", "-2/sqrt(pi)"},
             std::pair{"lim(x*exp(x^2)*erfc(x); inf)", "1/sqrt(pi)"},
             std::pair{"lim(x*exp(x^2)*(1-erf(x)); inf)", "1/sqrt(pi)"},
             std::pair{"lim(x*exp(-x^2)*erfi(x); inf)", "1/sqrt(pi)"},
             std::pair{"lim(integrate(exp(-x); x; 0; t); t; inf)", "1"},
             std::pair{"limit(integral(exp(-x); x; 0; t); t; inf)", "1"},
             std::pair{"lim(integrate(exp(-x^2); x; -t; t); t; inf)", "sqrt(pi)"},
             std::pair{"lim(diff(exp(-x^2); x); x; inf)", "0"},
             std::pair{"lim(exp(a*x)*exp(-a*x); x; inf)", "1"},
             std::pair{"lim(sqrt((a*x)^2); x; 0)", "0"},
             std::pair{"lim((erf(x)-1)/exp(-x^2); inf)", "0"},
             std::pair{"lim(lim(x*y; x; 2); y; 3)", "6"},
             std::pair{"lim(1/x; lim(-t; inf))", "0"},
             std::pair{"lim(1/x; x; inf; -1)", "0"},
             std::pair{"limit(1/x; x; inf; -1)", "0"},
             std::pair{"lim(1/x; -inf; 1)", "0"},
             std::pair{"lim(x/(x-1); x; 2)", "2"},
             std::pair{"lim((x^2-4[m^2])/(x-2[m]); x; 200[cm])", "4[m]"},
             std::pair{"lim(x^2*[m]; 3)", "9[m]"},
             std::pair{"lim(1[m]*x; 0)", "0[m]"},
             std::pair{"lim(x; pi[m])", "pi[m]"},
             std::pair{"lim(gamma(x); 5/4)", "gamma(5/4)"},
             std::pair{"lim(erf(x); 0)", "0"},
             std::pair{"lim(erfc(x); 0)", "1"},
             std::pair{"lim(erf(x); oo)", "1"},
             std::pair{"lim(erf(x); -oo)", "-1"},
             std::pair{"lim(erfc(x); oo)", "0"},
             std::pair{"lim(erfc(x); -oo)", "2"},
             std::pair{"lim(erf(1/x); 0; 1)", "1"},
             std::pair{"lim(erf(1/x); 0; -1)", "-1"},
             std::pair{"lim(erfc(1/x); 0; -1)", "2"}
         }) {
        compare(expression, result);
    }

    for (const auto& [expression, result] : {
             std::pair{"lim(x*y; x; 2)", "2*y"},
             std::pair{"lim(x; a)", "a"},
             std::pair{"lim(sin(a*x)/x; x; 0)", "a"},
             std::pair{"lim((exp(a*x)-1)/x; x; 0)", "a"},
             std::pair{"lim((x^2-a^2)/(x-a); x; a)", "2*a"},
             std::pair{"lim((sin(x+h)-sin(x))/h; h; 0)", "cos(x)"},
             std::pair{"lim((x-x)+y; x; 0)", "y"},
             std::pair{"lim((a*x+b)/x; x; inf)", "a"},
             std::pair{"lim((x+a)^2-x^2-2*a*x; x; inf)", "a^2"},
             std::pair{"diff(lim(x*y^2; x; 2); y)", "4*y"}
         }) {
        const Quantity value = evaluate(expression);
        check(!value.isApproximate() && value.symbolicExpression() == QString::fromLatin1(result),
              QString::fromLatin1(expression) + " returned " + DMath::format(value));
    }

    const QString infinity(UnicodeChars::Infinity);
    const Quantity large = evaluate("lim(x^100; 7)");
    check(large.symbolicExpression() == "3234476509624757991344647769100216810857203198904625400933895331391691459636928060001",
          "preserve large exact integers");
    for (const auto& [expression, negative] : {
             std::pair{"lim(1/x; 0; -1)", true},
             std::pair{"lim(1/x; 0; 1)", false},
             std::pair{"lim(ln(x); 0; 1)", true},
             std::pair{"lim(1/x^2; 0)", false},
             std::pair{"lim(-1/x^2; 0)", true},
             std::pair{"lim(x^2; -inf)", false},
             std::pair{"lim(x^3; -inf)", true},
             std::pair{"lim(exp(x); inf)", false},
             std::pair{"lim(erfi(x); inf)", false},
             std::pair{"lim(erfi(x); -inf)", true},
             std::pair{"lim(tan(x); pi/2; -1)", false},
             std::pair{"lim(tan(x); pi/2; 1)", true}
         }) {
        const Quantity value = evaluate(expression);
        check(!value.isApproximate() && value.symbolicExpression() == (negative ? "-" + infinity : infinity),
              QString::fromLatin1(expression) + " returned " + DMath::format(value) + evaluator.error());
    }
    for (const char* expression : {
             "lim(1/x; 0)", "lim(abs(x)/x; 0)", "lim(x/abs(x); 0)", "lim(sqrt(x^2)/x; 0)",
             "lim(sin(1/x); 0)", "lim(cos(1/x); 0)",
             "lim(sin(x); inf)", "lim(cos(x); inf)", "lim(floor(x); 2)", "lim(ceil(x); 2)",
             "lim(sqrt(x); 0)", "lim(0*sqrt(x); 0; -1)", "lim(1/(x-x); 0)", "lim(1/0; 0)",
             "lim(0^0; 1)", "lim(0^x; 0; -1)", "lim(arcsin(x); 1; 1)", "lim(tan(x); inf)"
         }) {
        expectError(expression, "limit does not exist");
    }
    for (const auto& [expression, message] : {
             std::pair{"lim(x*y; 0)", "ambiguous variable"},
             std::pair{"lim(x; a; 0)", "ambiguous arguments"},
             std::pair{"lim(x; 0; 2)", "invalid direction"},
             std::pair{"lim(x; 0; 0.5)", "invalid direction"},
             std::pair{"lim(x; x; 0; -2)", "invalid direction"},
             std::pair{"lim(x; 0; 1[m])", "invalid direction"},
             std::pair{"lim(x; inf; 1)", "incompatible direction"},
             std::pair{"lim(x; -inf; -1)", "incompatible direction"},
             std::pair{"lim(x; x)", "depends on the limiting variable"},
             std::pair{"lim(x; 1/0)", "invalid approach point"},
             std::pair{"lim(x)", "wrong number of arguments"},
             std::pair{"lim(x; x+1; 0; 1)", "expected a variable"},
             std::pair{"lim(sin(x); 1[m])", "dimensionless arguments"},
             std::pair{"lim(x+1[s]; 1[m])", "incompatible units"},
             std::pair{"lim(1/(a*x); x; 0; 1)", "unable to determine limit"},
             std::pair{"lim((a*x)/(a*x); x; 0)", "unable to determine limit"},
             std::pair{"lim(sqrt(a*x^2); x; 0)", "unable to determine limit"},
             std::pair{"lim(exp(-a*x); x; inf)", "unable to determine limit"},
             std::pair{"lim(a*abs(x)/x; x; 0)", "unable to determine limit"},
             std::pair{"lim((gamma(2+1/x)-gamma(2))/(1/x)+1e-40*ln(x); inf)", "unable to determine limit"},
             std::pair{"lim(sin(1/x)+cos(2/x); 0)", "unable to determine limit"}
         }) {
        expectError(expression, message);
    }
    const QString numericalLimit = "lim((gamma(2+x)-gamma(2))/x; 0)";
    const QString gammaDerivative = "0.422784335098467139393487909917597569";
    compare(numericalLimit, gammaDerivative, true);
    compare("lim((gamma(2+1/x)-gamma(2))/(1/x); inf)", gammaDerivative, true);
    evaluator.setExpression(numericalLimit);
    const Quantity estimate = evaluator.evalUpdateAns();
    const auto lines = ResultLineFormatUtils::formatResultLinesForDisplay(
        numericalLimit, {}, estimate, false, true, &evaluator);
    check(lines.size() == 1 && lines.at(0).startsWith(ResultLineFormatUtils::resultLinePrefix(MathDsl::Approximate)),
          "show the approximation marker");
    compare("lim(ans; 0)", gammaDerivative, true);
    check(evaluate("lim(1/x; -inf)").isReal()
              && evaluator.interpretedExpressionWithInfinityBounds().contains(UnicodeChars::Infinity),
          "interpret named infinite approach points");

    for (const auto& [mode, scale, quarterTurn] : {
             std::tuple{'d', "pi/180", "90"}, std::tuple{'g', "pi/200", "100"},
             std::tuple{'t', "2*pi", "1/4"}, std::tuple{'v', "2*pi", "1/4"}
         }) {
        settings->angleUnit = mode;
        compare("lim(sin(x)/x; 0)", scale);
        compare("lim(tan(x)/x; 0)", scale);
        compare("lim(arcsin(x)/x; 0)", "1/(" + QString::fromLatin1(scale) + ")");
        compare("lim(arctan(x); inf)", quarterTurn);
    }
    settings->angleUnit = 'r';

    CHECK_EVAL("x=8", "8");
    CHECK_EVAL("a=3", "3");
    compare("lim(x^2; 3)", "9");
    expectError("lim(x^2; x; 0)", "ambiguous arguments");
    compare("lim(x^2; x; 0; 0)", "0");
    compare("lim(x; a; 1; 0)", "8");
    compare("lim(x; a)", "3");
    compare("lim(x; a+0; -1)", "3");
    compare("lim(x; x)", "8");
    check(evaluate("lim(a*x; x; 2)").symbolicExpression() == "2*a", "keep assigned parameters symbolic");
    CHECK_USERFUNC_SET("local_limit(t)=lim(x^2; x; t)");
    compare("local_limit(3)", "9");
    evaluator.setExpression("distance=8[m]");
    check(evaluator.eval().sameDimension(Units::metre()), "assign the limiting variable with units");
    compare("lim(2*distance; distance; 1[m])", "2[m]");
    compare("lim(distance; distance; -1)", "8[m]");
    expectError("lim(distance; distance; 1[s])", "compatible units");
    CHECK_EVAL("inf=3", "3");
    compare("lim(x^2; inf)", "9");

    expectError("lim(" + QString("sin(").repeated(110) + "x" + QString(")").repeated(110) + "; 0)",
                "limit exceeded");
    expectError("lim(x; 1" + QString("+1").repeated(128) + ")", "limit exceeded");
    evaluator.setTimeLimit(QDeadlineTimer(0));
    check(evaluate(numericalLimit).isNan() && evaluator.stoppedForTimeLimit(), "honor the time limit");
    evaluator.setTimeLimit(QDeadlineTimer::Forever);
    compare("lim(sin(x)/x; 0)", "1");
    {
        const QScopedValueRollback<bool> allowComplex(settings->complexNumbers, true);
        const QScopedValueRollback<bool> calculateComplex(DMath::complexMode, true);
        evaluator.initializeBuiltInVariables();
        expectError("lim(x; i)", "real");
        expectError("lim(sqrt(x); 0; -1)", "limit does not exist");
    }
}

void test_exponentiation()
{
    CHECK_EVAL("2e10", "20000000000");
    CHECK_EVAL("2E10", "20000000000");
    CHECK_EVAL("2e-10", "0.0000000002");
    CHECK_EVAL("2E0xa", "20000000000");
    CHECK_EVAL("2e-0xa", "0.0000000002");
    CHECK_EVAL("0b10b10", "8");
    CHECK_EVAL("0b10B10", "8");
    CHECK_EVAL("0b10b-10", "0.5");
    CHECK_EVAL("0b10b0d2", "8");
    CHECK_EVAL("0b10b-0d2", "0.5");
    CHECK_EVAL("0o2o10", "33554432");
    CHECK_EVAL("0o2O10", "33554432");
    CHECK_EVAL("0o2C10", "33554432");
    CHECK_EVAL("0o2o-10", "0.00000011920928955078");
    CHECK_EVAL("0o2o0d8", "33554432");
    CHECK_EVAL("0o2o-0d8", "0.00000011920928955078");
    CHECK_EVAL("0x2h10", "36893488147419103232");
    CHECK_EVAL("0x2H10", "36893488147419103232");
    CHECK_EVAL("0x2h-10", "0.00000000000000000011");
    CHECK_EVAL("0x2h0d16", "36893488147419103232");
    CHECK_EVAL("0x2h-0d16", "0.00000000000000000011");
    CHECK_EVAL_FAIL("0x2o11");
    CHECK_EVAL_FAIL("0b2C11");
    CHECK_EVAL_FAIL("0o2b11");
}

void test_unary()
{
    CHECK_EVAL("-0", "0");
    CHECK_EVAL("-1", "-1");
    CHECK_EVAL("--1", "1");
    CHECK_EVAL("---1", "-1");
    CHECK_EVAL("----1", "1");
    CHECK_EVAL("-----1", "-1");
    CHECK_EVAL("------1", "1");

    CHECK_EVAL("-ABS(1)", "-1");
    CHECK_EVAL("-ABS(-2)", "-2");
    CHECK_EVAL("--ABS(-3)", "3");
    CHECK_EVAL("---ABS(-4)", "-4");

    // Operator ^ has higher precedence than unary minus.
    CHECK_EVAL("-1^0", "-1");
    CHECK_EVAL("-1^1", "-1");
    CHECK_EVAL("-1^2", "-1");
    CHECK_EVAL("-1^3", "-1");

    CHECK_EVAL("-2^0", "-1");
    CHECK_EVAL("-2^1", "-2");
    CHECK_EVAL("-2^2", "-4");
    CHECK_EVAL("-2^3", "-8");
    CHECK_EVAL("-2^4", "-16");
    CHECK_EVAL("-2^5", "-32");
    CHECK_EVAL("-2^6", "-64");
    CHECK_EVAL("-2^7", "-128");
    CHECK_EVAL("-2^8", "-256");
    CHECK_EVAL("-2^9", "-512");
    CHECK_EVAL("-2^10", "-1024");

    CHECK_EVAL("(5-7)^2",  "4");
    CHECK_EVAL("-(5-7)^2", "-4");

    CHECK_EVAL("-cos(pi)^3", "1");
    CHECK_EVAL("1*(-cos(pi)^2)", "-1");

    CHECK_EVAL("3^3^3", "7625597484987");

    CHECK_EVAL("1/-1^2", "-1");
    CHECK_EVAL("1*-1^2", "-1");

    // Factorial has higher precedence than unary minus.
    CHECK_EVAL("-1!", "-1");
    CHECK_EVAL("-2!", "-2");
    CHECK_EVAL("-3!", "-6");

    // Unicode minus sign
    CHECK_EVAL("−1", "-1");
    CHECK_EVAL("−(2*3)", "-6");
    CHECK_EVAL("2*−1", "-2");
    CHECK_EVAL("2e−1", "0.2");

    // Unary minus right after a binary operator, as typed in the editor.
    CHECK_EVAL("2+-3", "-1");
    CHECK_EVAL("2 + −3", "-1");
    CHECK_EVAL("2*-3", "-6");
    CHECK_EVAL("2 × −3", "-6");
    CHECK_EVAL("2 · −3", "-6");
    CHECK_EVAL("2/-4", "-0.5");
    CHECK_EVAL("2 / −4", "-0.5");
    CHECK_EVAL("2 ÷ −4", "-0.5");
    CHECK_EVAL("2 + −3 × −4", "14");

    CHECK_DISPLAY_INTERPRETED("3--6", "3 − (−6)");
    CHECK_DISPLAY_INTERPRETED("3+-6", "3 + (−6)");
    CHECK_DISPLAY_INTERPRETED("3 −−0", "3 − (−0)");
    CHECK_DISPLAY_INTERPRETED("3--(2+4)", "3 − (−(2 + 4))");
    CHECK_DISPLAY_INTERPRETED("3--6^2", "3 − (−6²)");
    CHECK_EVAL("3--6^2", "39");
    CHECK_EVAL("3--6*2", "15");
    CHECK_EVAL("1e100+-1e100", "0");
    CHECK_EVAL("(1e-100--1e-100)/1e-100", "2");
    CHECK_DISPLAY_INTERPRETED("{3--6; 3+-6}", "{3 - (-6); 3 + (-6)}");

    CHECK_INTERPRETED("−pi", "-pi");
    CHECK_INTERPRETED("--pi", "pi");
    CHECK_INTERPRETED("---pi", "-pi");
    CHECK_INTERPRETED("----pi", "pi");
}

void test_binary_power_operator()
{
    // See http://en.wikipedia.org/wiki/Empty_product.
    CHECK_EVAL("0^0", "NaN");

    CHECK_EVAL("1^0", "1");
    CHECK_EVAL("1^1", "1");
    CHECK_EVAL("1^2", "1");
    CHECK_EVAL("1^3", "1");

    CHECK_EVAL("2^0", "1");
    CHECK_EVAL("2^1", "2");
    CHECK_EVAL("2^2", "4");
    CHECK_EVAL("2^3", "8");
    CHECK_EVAL("2^4", "16");
    CHECK_EVAL("2^5", "32");
    CHECK_EVAL("2^6", "64");
    CHECK_EVAL("2^7", "128");
    CHECK_EVAL("2^8", "256");
    CHECK_EVAL("2^9", "512");
    CHECK_EVAL("2^10", "1024");
    CHECK_EVAL("(-13)^(1/3)", "-2.3513346877207574895");
    CHECK_EVAL("(-13)^(1/9)", "-1.32975454563978597291");
    CHECK_EVAL("(-13)^(1/27)", "-1.0996567925533755264");
    CHECK_EVAL("(-13)^(1/3.123)", "2.27347485100383238372");
    CHECK_EVAL("(-13)^(1/9.123)", "1.32465488702830785593");
    CHECK_EVAL("(-13)^(1/27.123)", "1.09918315510346486963");
}

void test_binary_arithmetic_operator_variants()
{
    CHECK_EVAL("0+0", "0");
    CHECK_EVAL("1+0", "1");
    CHECK_EVAL("0+1", "1");
    CHECK_EVAL("1+1", "2");

    CHECK_EVAL("0-0", "0");
    CHECK_EVAL("1-0", "1");
    CHECK_EVAL("0-1", "-1");
    CHECK_EVAL("1-1", "0");

    CHECK_EVAL("0−0", "0");
    CHECK_EVAL("1−0", "1");
    CHECK_EVAL("0−1", "-1");
    CHECK_EVAL("1−1", "0");

    CHECK_EVAL("2*3", "6");
    CHECK_EVAL("2×3", "6");
    CHECK_EVAL("2·3", "6"); // U+22C5 Dot operator.
    CHECK_EVAL("3*2", "6");
    CHECK_EVAL("3×2", "6");
    CHECK_EVAL("3·2", "6");

    CHECK_EVAL("10/2", "5");
    CHECK_EVAL("10÷2", "5");
    CHECK_EVAL("10⧸2", "5"); // U+29F8 Big solidus.
    CHECK_EVAL("2/10", "0.2");
    CHECK_EVAL("2÷10", "0.2");
    CHECK_EVAL("2⧸10", "0.2");
    CHECK_EVAL("1/(1/(1/0.2425-4)-8)-12", "0");
    CHECK_EVAL("1/(1/(1/(2425/10000)-4)-8)-12", "0");
    CHECK_EVAL("1/(1/(1/(1/(1/(1/0.25636-3)-1)-9)-12)-1)-48", "0");
    CHECK_EVAL("1/(1/(1/(1/(1/(1/(25636/100000)-3)-1)-9)-12)-1)-48", "0");
}

void test_lists_and_matrices()
{
    CHECK_EVAL("{1;2;3;4;5}", "{1; 2; 3; 4; 5}");
    CHECK_EVAL("mylist = {1; 2; 3; 4; 5}", "{1; 2; 3; 4; 5}");
    CHECK_EVAL("l1 = {1; 2; 3}", "{1; 2; 3}");
    CHECK_EVAL("d = {1; 2; 3; 4; 5}", "{1; 2; 3; 4; 5}");
    CHECK_DISPLAY_INTERPRETED("d", "d");
    CHECK_EVAL("d", "{1; 2; 3; 4; 5}");
    CHECK_EVAL("average(mylist)", "3");
    CHECK_EVAL("mean(mylist)", "3");
    CHECK_EVAL("geomean(mylist)", "2.60517108469735189233");
    CHECK_EVAL("median(mylist)", "3");
    CHECK_EVAL("absdev(mylist)", "1.2");
    CHECK_EVAL("mad(mylist)", "1");
    CHECK_EVAL("stdevp(mylist)", "1.4142135623730950488");
    CHECK_EVAL("stdevs(mylist)", "1.581138830084189666");
    CHECK_EVAL("min(mylist)", "1");
    CHECK_EVAL("max(mylist)", "5");
    CHECK_EVAL("sum(mylist)", "15");
    CHECK_EVAL("varp(mylist)", "2");
    CHECK_EVAL("vars(mylist)", "2.5");
    CHECK_EVAL("count(mylist)", "5");
    CHECK_EVAL("shape(mylist)", "{5}");
    CHECK_EVAL("{1;2;3} + {4;5;6}", "{5; 7; 9}");
    CHECK_EVAL("{4;5;6} - {1;2;3}", "{3; 3; 3}");
    CHECK_EVAL("2 * {1;2;3}", "{2; 4; 6}");
    CHECK_EVAL("{2;4;6} / 2", "{1; 2; 3}");
    CHECK_EVAL("{1; 2; 3} * {{1}; {2}; {3}}", "14");
    CHECK_EVAL("{4; 5; 6} * {{1}; {2}; {3}}", "32");
    CHECK_EVAL("{7; 8} * {{9}; {10}}", "143");
    CHECK_EVAL_FAIL("1 + l1");
    CHECK_EVAL_FAIL("l1 + 1");
    CHECK_EVAL_FAIL("1 + {1; 2; 3}");
    CHECK_EVAL_FAIL("{1; 2; 3} + 1");
    CHECK_EVAL_FAIL("1 - l1");
    CHECK_EVAL_FAIL("l1 - 1");
    CHECK_EVAL_FAIL("{1; 2} * {4; 5}");
    CHECK_EVAL_FAIL("{1; 2; 3} * {2; 3; 4}");
    CHECK_EVAL_FAIL("{1; 2; 3} / {2; 3; 4}");
    CHECK_EVAL_FAIL("2 / {1; 2; 3}");
    ++eval_total_tests;
    eval->setExpression(QStringLiteral("2 / {1; 2; 3}"));
    eval->evalUpdateAns();
    if (!eval->error().contains(QStringLiteral("operation is not defined for these arguments"))) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tscalar divided by list error message\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    }
    CHECK_DISPLAY_INTERPRETED("2 * {1;2;3} + {4;5;6}", "2 × {1; 2; 3} + {4; 5; 6}");
    CHECK_DISPLAY_INTERPRETED("2 × {1;2;3} + {4;5;6}", "2 × {1; 2; 3} + {4; 5; 6}");
    CHECK_DISPLAY_INTERPRETED("{{1;2};{3;4}} × {{5;6};{7;8}}",
                              "{{1; 2}; {3; 4}} × {{5; 6}; {7; 8}}");
    CHECK_DISPLAY_INTERPRETED("2{1; cos(400 [gon]) + 1; 3} + {4; 5; 6}",
                              QStringLiteral("2 × {1; cos(400")
                                  + QString(MathDsl::QuantSp)
                                  + QStringLiteral("[gon]) + 1; 3} + {4; 5; 6}"));
    CHECK_EVAL("2 * {1;2;3} + {4;5;6}", "{6; 9; 12}");
    CHECK_EVAL("2{1; cos(400 [gon]) + 1; 3} + {4; 5; 6}", "{6; 9; 12}");
    CHECK_EVAL("dot({1;2;3}; {4;5;6})", "32");
    CHECK_EVAL("cross({1;0;0}; {0;1;0})", "{0; 0; 1}");
    CHECK_EVAL("norm({3; 4})", "5");

    CHECK_EVAL("mat = {{1;2;3};{4;5;6}}", "{{1; 2; 3}; {4; 5; 6}}");
    CHECK_EVAL("flatten(mat)", "{1; 2; 3; 4; 5; 6}");
    CHECK_EVAL("sum(flatten(mat))", "21");
    CHECK_EVAL("average(flatten(mat))", "3.5");
    CHECK_EVAL("min(flatten(mat))", "1");
    CHECK_EVAL("max(flatten(mat))", "6");
    CHECK_EVAL("sum(mat)", "21");
    CHECK_EVAL("average(mat)", "3.5");
    CHECK_EVAL("geomean(mat)", "2.99379516552390895491");
    CHECK_EVAL("absdev(mat)", "1.5");
    CHECK_EVAL("mad(mat)", "1.5");
    CHECK_EVAL("count(mat)", "6");
    CHECK_EVAL("rows(mat)", "2");
    CHECK_EVAL("cols(mat)", "3");
    CHECK_EVAL("shape(mat)", "{2; 3}");
    CHECK_EVAL("transpose(mat)", "{{1; 4}; {2; 5}; {3; 6}}");
    CHECK_EVAL("mat2 = {{7;8;9};{10;11;12}}", "{{7; 8; 9}; {10; 11; 12}}");
    CHECK_EVAL("mat + mat2", "{{8; 10; 12}; {14; 16; 18}}");
    CHECK_EVAL("2 * mat", "{{2; 4; 6}; {8; 10; 12}}");
    CHECK_EVAL("mat / 2", "{{0.5; 1; 1.5}; {2; 2.5; 3}}");
    CHECK_EVAL("mat * {1; 2; 3}", "{{14}; {32}}");
    CHECK_EVAL("{{1}; {2}; {3}} * {4; 5; 6}", "{{4; 5; 6}; {8; 10; 12}; {12; 15; 18}}");
    CHECK_EVAL("{{1; 2; 3}; {4; 5; 6}} * {{7; 8}; {9; 10}; {11; 12}}", "{{58; 64}; {139; 154}}");
    CHECK_EVAL("{{1; 2}; {3; 4}; {5; 6}} * {{7; 8; 9}; {10; 11; 12}}", "{{27; 30; 33}; {61; 68; 75}; {95; 106; 117}}");
    CHECK_EVAL("{{2; 0}; {1; 3}} * {{4; 1}; {2; 2}}", "{{8; 2}; {10; 7}}");
    CHECK_EVAL("{{1; 0; 2}; {-1; 3; 1}; {3; 1; 0}} * {{3; 1; 2}; {2; 1; 1}; {1; 0; 0}}", "{{5; 1; 2}; {4; 2; 1}; {11; 4; 7}}");
    CHECK_EVAL("{{1; 2; 3; 4}; {5; 6; 7; 8}} * {{1; 0}; {0; 1}; {1; 0}; {0; 1}}", "{{4; 6}; {12; 14}}");
    CHECK_EVAL("{{1; 2}; {3; 4}; {5; 6}; {7; 8}} * {{1; 0; 1; 0}; {0; 1; 0; 1}}", "{{1; 2; 1; 2}; {3; 4; 3; 4}; {5; 6; 5; 6}; {7; 8; 7; 8}}");
    CHECK_EVAL("{{1; 2; 3}; {4; 5; 6}} * {{7}; {8}; {9}}", "{{50}; {122}}");
    CHECK_EVAL("{1; 2; 3} * {{4; 5}; {6; 7}; {8; 9}}", "{40; 46}");
    CHECK_EVAL("{{2}; {3}; {4}} * {5; 6; 7}", "{{10; 12; 14}; {15; 18; 21}; {20; 24; 28}}");
    CHECK_EVAL_FAIL("{{1}; {2}} * {{4}; {5}}");
    CHECK_EVAL("{{1; 2}; {3; 4}} * {{5; 6; 7}; {8; 9; 10}}", "{{21; 24; 27}; {47; 54; 61}}");
    CHECK_EVAL("norm({{1; 2}; {3; 4}})", "5.47722557505166113457");

    CHECK_EVAL("A = {{1;2};{3;4}}", "{{1; 2}; {3; 4}}");
    CHECK_EVAL("B = {{5;6};{7;8}}", "{{5; 6}; {7; 8}}");
    CHECK_EVAL("A * B", "{{19; 22}; {43; 50}}");
    CHECK_EVAL("det(A)", "-2");
    CHECK_EVAL("inv(A)", "{{-2; 1}; {1.5; -0.5}}");
    CHECK_EVAL("trace(A)", "5");
    CHECK_EVAL("rows({{1;2};{5;6};{3*1;4}})", "3");
    CHECK_EVAL("{{1;2};{5;6};{3*1;4}}", "{{1; 2}; {5; 6}; {3; 4}}");
    CHECK_EVAL("trace({{1;0;0};{0;1;0};{0;0;abs(2*3)}})", "8");
    CHECK_EVAL("rank({{1; 2}; {2; 4}})", "1");
    CHECK_EVAL("X = {{1;2}; {2;3}; {3;4}}", "{{1; 2}; {2; 3}; {3; 4}}");
    CHECK_EVAL("covp(X)", "{{0.66666666666666666667; 0.66666666666666666667}; {0.66666666666666666667; 0.66666666666666666667}}");
    CHECK_EVAL("covs(X)", "{{1; 1}; {1; 1}}");
    CHECK_EVAL("corrp(X)", "{{1; 1}; {1; 1}}");
    CHECK_EVAL("corrs(X)", "{{1; 1}; {1; 1}}");
    CHECK_EVAL("mad(1; 2; 100)", "1");

    CHECK_EVAL_FAIL("{{{1}}}");
    CHECK_EVAL_FAIL("{{{1;2};{3;4}}}");
    CHECK_EVAL_FAIL("{{1; {2; 3}}}");
    CHECK_EVAL_FAIL("{{1;2};{3}}");
    CHECK_EVAL_FAIL("var(1; 2)");
    CHECK_EVAL_FAIL("stddev(1; 2)");
    CHECK_EVAL_FAIL("cov(X)");
    CHECK_EVAL_FAIL("corr(X)");
    CHECK_EVAL_FAIL("{1[m]; 2[m]}");
    CHECK_EVAL_FAIL("{1; 2}[m]");
    CHECK_EVAL_FAIL("{1; 2} * [m]");
}

void test_elementwise_functions()
{
    // Lists and matrices keep their shape.
    CHECK_EVAL("sqrt({1; 4; 9})", "{1; 2; 3}");
    CHECK_EVAL("sqrt({{1; 4}; {9; 16}})", "{{1; 2}; {3; 4}}");
    CHECK_EVAL("abs({{-1; 2}})", "{{1; 2}}");
    CHECK_EVAL("abs({-1})", "{1}");
    CHECK_EVAL("elementwise_list = {-4; 0; 4}", "{-4; 0; 4}");
    CHECK_EVAL("abs(elementwise_list)", "{4; 0; 4}");
    CHECK_EVAL("sgn(elementwise_list)", "{-1; 0; 1}");

    // Results combine with other list operations.
    CHECK_EVAL("sum(sqrt({1; 4; 9}))", "6");
    CHECK_EVAL("sqrt({1; 4}) + {1; 1}", "{2; 3}");
    CHECK_EVAL("2 * abs({-1; -2})", "{2; 4}");
    CHECK_EVAL("sqrt(abs({-16; 81}))", "{4; 9}");
    CHECK_EVAL("sqrt(transpose({{1; 4}; {9; 16}}))", "{{1; 3}; {2; 4}}");

    // Arithmetic.
    CHECK_EVAL("cbrt({-8; 0; 27})", "{-2; 0; 3}");
    CHECK_EVAL("floor({-1.5; 1.5})", "{-2; 1}");
    CHECK_EVAL("ceil({-1.5; 1.5})", "{-1; 2}");
    CHECK_EVAL("trunc({-1.5; 1.5})", "{-1; 1}");
    CHECK_EVAL("int({-1.25; 1.25})", "{-1; 1}");
    CHECK_EVAL("frac({-1.25; 1.25})", "{-0.25; 0.25}");
    CHECK_EVAL("round({1.5; 2.5; -2.5})", "{2; 3; -3}");
    CHECK_EVAL("roundeven({1.5; 2.5; -2.5})", "{2; 2; -2}");

    // The other arguments apply to every element.
    CHECK_EVAL("round({1.25; 3.14159}; 2)", "{1.25; 3.14}");
    CHECK_EVAL("round({1.25; 3.14159}; 1)", "{1.3; 3.1}");
    CHECK_EVAL("trunc({{1.99; -1.99}}; 1)", "{{1.9; -1.9}}");
    CHECK_EVAL_FAIL("round({1.25; 3.14159}; {1; 2})");
    CHECK_EVAL_FAIL("round(1.25; {1; 2})");
    CHECK_EVAL_FAIL("round(1.25; {0})");
    CHECK_EVAL_FAIL("roundeven(1.25; {1; 2})");
    CHECK_EVAL_FAIL("trunc(1.25; {{1; 2}})");

    // Exponential and logarithmic.
    CHECK_EVAL("exp({0; 1})", "{1; 2.71828182845904523536}");
    CHECK_EVAL("ln({1; e})", "{0; 1}");
    CHECK_EVAL("log10({1; 1000})", "{0; 3}");
    CHECK_EVAL("log2({1; 1024})", "{0; 10}");

    // Trigonometric, hyperbolic and special functions.
    CHECK_EVAL("sin({0})", "{0}");
    CHECK_EVAL("cos({0})", "{1}");
    CHECK_EVAL("tan({0})", "{0}");
    CHECK_EVAL("arcsin({0})", "{0}");
    CHECK_EVAL("arctan({0})", "{0}");
    CHECK_EVAL("sinh({0})", "{0}");
    CHECK_EVAL("cosh({0})", "{1}");
    CHECK_EVAL("tanh({0})", "{0}");
    CHECK_EVAL("erf({0})", "{0}");
    CHECK_EVAL("erfc({0})", "{1}");
    CHECK_EVAL("gamma({1; 5})", "{1; 24}");
    CHECK_EVAL("lngamma({1; 2})", "{0; 0}");

    // Angle conversion.
    CHECK_EVAL("degrees({0; pi})", "{0; 180}");
    CHECK_EVAL("radians({0; 180})", "{0; 3.14159265358979323846}");
    CHECK_EVAL("gradians({0; pi})", "{0; 200}");
    CHECK_EVAL("turns({0; 2pi})", "{0; 1}");

    // Complex numbers.
    CHECK_EVAL("real({3; 4})", "{3; 4}");
    CHECK_EVAL("imag({3; 4})", "{0; 0}");
    CHECK_EVAL("conj({3})", "{3}");

    // Formats apply to each element.
    CHECK_EVAL("hex({255; 16})", "{0xFF; 0x10}");
    CHECK_EVAL("bin({{5; 2}})", "{{0b101; 0b10}}");
    CHECK_EVAL("oct({8})", "{0o10}");
    CHECK_EVAL("dec(hex({255}))", "{255}");

    // Bitwise.
    CHECK_EVAL("not({0; 5})", "{-1; -6}");
    CHECK_EVAL("popcount({7; 8})", "{3; 1}");

    // An error in any element fails the whole call.
    CHECK_EVAL_FAIL("popcount({7; 2^300})");
    CHECK_EVAL_FAIL("popcount({{2^300; 7}})");
    CHECK_EVAL_FAIL("round({1.5; 2}; 0.5)");

    // Functions of a whole list or matrix are unchanged.
    CHECK_EVAL("norm({3; 4})", "5");
    CHECK_EVAL("max({1; -7})", "1");
}

void test_units_conversion_parentheses()
{
    // Check that parentheses are added in unit conversion results when needed.
    CHECK_EVAL("1[metre] -> [10 metre]", "0.1 10·metre");
    CHECK_EVAL("1[metre] -> [.1 metre]", "10 .1·metre");
    CHECK_EVAL("1[metre] -> [-1 metre]", "-1 -1 metre");
    CHECK_EVAL("1[metre] -> [0xa metre]", "0.1 0xa·metre");
    CHECK_EVAL("1[metre second] -> [10 metre second]", "0.1 10·metre·second");
    CHECK_EVAL("1[metre] -> [metre + metre]", "0.5 metre + metre");
    CHECK_EVAL("1[metre] -> [metre - 2metre]", "-1 metre - 2metre");
    CHECK_EVAL("1[metre] -> [metre]", "1 metre");
    CHECK_EVAL("1[10 metre] -> [metre]", "10 metre");
    CHECK_EVAL("1[metre] in [metre]", "1 metre");
    CHECK_EVAL("1[metre] IN [metre]", "1 metre");
    CHECK_EVAL("50[yard] + 2[foot] in [cm]", "4632.96 cm");
    CHECK_EVAL("10[metre] in (1[yard] + 2[foot])", "6.56167979002624671916 (1[yard] + 2[foot])");
    CHECK_EVAL(QString::fromUtf8("1[metre] −> [cm]"), "100 cm");
    CHECK_EVAL(QString::fromUtf8("1[metre] → [cm]"), "100 cm");
    CHECK_EVAL(QString::fromUtf8("[hectare] → [m²] → [hectare]"), "1 hectare");
    CHECK_EVAL_FAIL("12 -> [3]");
    CHECK_EVAL_FAIL("12 -> 3");
    CHECK_EVAL_FAIL("12 in [3]");
    CHECK_EVAL_FAIL("12 in 3");
    CHECK_EVAL_FAIL("12[g] in 3");
    CHECK_EVAL_FAIL("12[g] in [3]");
}

void test_units_conversion_target_expressions()
{
    // A conversion target with unit brackets of its own shows without any
    // unit brackets, and a '/' inside the target stays a division. A '/'
    // divides by the next factor only, unless that factor is a group, as in
    // J/(mol K).
    Settings* settings = Settings::instance();
    const QScopedValueRollback<char> resultFormat(settings->resultFormat, 'g');
    const QScopedValueRollback<int> resultPrecision(settings->resultPrecision, -1);
    const QScopedValueRollback<bool> multipleLines(settings->multipleResultLinesEnabled, false);
    const char oldStyle = settings->unitNegativeExponentStyle;
    settings->unitNegativeExponentStyle = Settings::UnitNegativeExponentSuperscript;
    setRuntimeUnitNegativeExponentStyle(Settings::UnitNegativeExponentSuperscript);

    const std::pair<const char*, const char*> examples[] = {
        {"10[m] in (1[yd] + 2[ft])", "≈6.56167979002624671916(1yd+2ft)"},
        {"1[h] in (90[min])", "≈0.66666666666666666667(90min)"},
        {"3[m^2] in (2[m])^2", "=0.75(2m)²"},
        {"10[m] in [m]/2", "=20(m/2)"},
        {"1[m/s] in (2[km/h])", "=1.8(2km/h)"},
        {"1[m/s] in (2[km]/[h])", "=1.8(2km/h)"},
        {"1[m/s] in [m]/[s]", "=1m·s⁻¹"},
        {"10[kn] -> [km/h]", "=18.52km·h⁻¹"},
        {"1[J/(mol K)] -> [J/(mol K)]", "=1J·mol⁻¹·K⁻¹"},
        {"1[J/(mol×K)] -> [J/(mol×K)]", "=1J·mol⁻¹·K⁻¹"},
        {"1[W/(m^2 K^4)] -> [W/(m^2 K^4)]", "=1W·m⁻²·K⁻⁴"},
        {"1[J/(mol K)^2] -> [J/(mol K)^2]", "=1J·(molK)⁻²"},
        {"1[J/(mol/K)] -> [J/(mol/K)]", "=1J·mol⁻¹·K"},
        {"1[J·K/mol] -> [J/mol K]", "=1J·mol⁻¹·K"},
        {"1[J·K/mol] -> [J/mol·K]", "=1J·mol⁻¹·K"},
        {"1[m/s^2] -> [m/(s s)]", "=1m/s²"},
        // A factor of 1 changes nothing and is not shown.
        {"1[Hz] -> [1/s]", "=1s⁻¹"},
        {"1[1/(m s^2)] -> [1/(m*s^2)]", "=1m⁻¹·s⁻²"},
        {"1[m/s] -> [1*m/s]", "=1m·s⁻¹"},
        {"1[m] -> [m/1]", "=1m"},
        {"1[1/s^2] -> [1/(s s)]", "=1s⁻²"},
    };
    for (const auto& [source, expected] : examples) {
        const QString expression = QString::fromUtf8(source);
        eval->setExpression(expression);
        const Quantity result = eval->evalUpdateAns();
        QString error = eval->error();
        QString displayed = ResultLineFormatUtils::formatResultLinesForDisplay(
            expression, eval->interpretedExpression(), result, false, true, eval)
            .join(QStringLiteral(" | "));
        displayed.remove(QRegularExpression(QStringLiteral("[\\s\\p{Zs}]+")));
        bool rereadMatches = true;
        if (displayed.startsWith(MathDsl::Equals)) {
            // The result text, as copied to the editor, must give the same value.
            eval->setExpression(NumberFormatter::format(result));
            const Quantity reread = eval->evalUpdateAns();
            error += eval->error();
            rereadMatches = NumberFormatter::format(reread / result, 'f', 15, false,
                                                    settings->resultComplexForm)
                == QLatin1String("1.000000000000000");
        }
        ++eval_total_tests;
        if (!error.isEmpty() || displayed != QString::fromUtf8(expected) || !rereadMatches) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tconversion target expression\t[NEW]"
                 << "\n\tExpression: " << source
                 << "\n\tResult    : " << qPrintable(displayed) << qPrintable(error)
                 << (rereadMatches ? "" : " (reread differs)")
                 << "\n\tUnit      : " << qPrintable(result.unitName())
                 << "\n\tExpected  : " << expected << endl;
        }
    }

    settings->unitNegativeExponentStyle = oldStyle;
    setRuntimeUnitNegativeExponentStyle(oldStyle);
}

void test_unit_and_variable_references()
{
    CHECK_EVAL("in = 5.7", "5.7");
    CHECK_EVAL("in + @in", "11.4");
    CHECK_EVAL("10*in", "57");
    CHECK_EVAL("3@in", "17.1");
    CHECK_EVAL("1[in] in in", "1 in");
    CHECK_EVAL_FAIL("10*in in mm");
    CHECK_EVAL_FAIL("@sin");
    CHECK_EVAL_FAIL("@in = 1");

    CHECK_EVAL("cm = 2", "2");
    CHECK_EVAL("x = 2[m]", "2 metre");
    CHECK_EVAL("5[m] -> cm", "500 cm");
    CHECK_EVAL("5[m] -> [cm]", "500 cm");
    CHECK_EVAL("5[m] -> (2*cm)", "250 (2*cm)");
    CHECK_EVAL_FAIL("5[m] -> x");
    CHECK_EVAL_FAIL("5[m] -> @x");
    CHECK_EVAL_FAIL("5[m] -> (@cm * [m])");
    CHECK_EVAL_FAIL("5[m] -> (x * [cm] / [m])");
    eval->unsetVariable(QStringLiteral("in"));
    eval->unsetVariable(QStringLiteral("cm"));
    eval->unsetVariable(QStringLiteral("x"));
}

void test_bare_units()
{
    Session session;
    Evaluator& evaluator = *session.evaluator();
    const Quantity m = Units::metre();
    const Quantity g = Units::gram();
    const Quantity s = Units::second();
    const Quantity inch = Units::inch();
    const Quantity speed = Quantity(60000) * m / Units::hour();
    const Quantity squareMetre = m * m;
    const Quantity microMetre = m / Quantity(1000000);

    const auto check = [](bool passed, const QString& message) {
        ++eval_total_tests;
        if (!passed) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << qPrintable(message) << "\t[NEW]" << endl;
        }
    };
    const auto evaluate = [&](const QString& expression, bool autoFix = false) {
        evaluator.setExpression(autoFix ? evaluator.autoFix(expression) : expression);
        return evaluator.evalUpdateAns();
    };
    const auto expect = [&](const QString& expression, const Quantity& expected,
                            const QString& target = QString()) {
        for (const bool autoFix : {false, true}) {
            const Quantity actual = evaluate(expression, autoFix);
            const Quantity difference = DMath::abs(actual - expected);
            check(evaluator.error().isEmpty() && actual.sameDimension(expected)
                      && !difference.isNan() && difference.numericValue().real < HNumber("1e-30")
                      && (target.isEmpty() || actual.unitName() == target),
                  expression + (autoFix ? " after input cleanup" : "") + ": "
                      + DMath::format(actual) + " instead of " + DMath::format(expected)
                      + " (" + evaluator.error() + ")");
        }
    };
    const auto fail = [&](const QString& expression, const QString& message = QString()) {
        evaluate(expression);
        check(!evaluator.error().isEmpty() && evaluator.error().contains(message),
              expression + ": " + evaluator.error());
    };
    const auto ambiguous = [&](const QString& expression, const QStringList& names) {
        const auto diagnostics = evaluator.bareUnitAmbiguities(expression);
        QStringList actualNames;
        for (const auto& diagnostic : diagnostics) {
            actualNames.append(diagnostic.name);
            check(expression.mid(diagnostic.start, diagnostic.length) == diagnostic.name,
                  expression + ": incorrect range for " + diagnostic.name);
        }
        check(actualNames == names, expression + ": found " + actualNames.join(", "));
        const QString& name = names.first();
        const QString message = QStringLiteral(
            "'%1' can be a unit or variable. Use '[%1]' or '@%1' to resolve ambiguity.").arg(name);
        evaluate(expression);
        check(evaluator.error() == message, expression + ": " + evaluator.error());
        evaluate(expression, true);
        check(evaluator.error() == message, expression + " after input cleanup: " + evaluator.error());
    };

    expect("1cm + 3 mm", m * Quantity(HNumber("0.013")));
    expect("2m*s", Quantity(2) * m * s);
    expect("2[m*s]", Quantity(2) * m * s);
    expect("2m s", Quantity(2) * m * s);
    expect(QStringLiteral("2 m\u202Fs"), Quantity(2) * m * s);
    expect("2 ms", s / Quantity(500));
    expect("2ms", s / Quantity(500));
    expect("2m^2", Quantity(2) * squareMetre);
    expect("2[m^2]", Quantity(2) * squareMetre);
    expect("2m**2", Quantity(2) * squareMetre);
    expect(QStringLiteral("2m²"), Quantity(2) * squareMetre);
    expect("2m ^ (1+2)", Quantity(2) * squareMetre * m);
    expect("2m^-2", Quantity(2) / squareMetre);
    expect("(2m)^2", Quantity(4) * squareMetre);
    expect("60 km/h/2", speed / Quantity(2));
    expect("60[km/h]/2", speed / Quantity(2));
    expect("2m / (3s)", Quantity(2) * m / (Quantity(3) * s));
    expect("2[m] / (3[s])", Quantity(2) * m / (Quantity(3) * s));
    const Quantity kg = Units::kilogram();
    const Quantity metreSecondsSquared = m * s * s;
    expect(QStringLiteral("2kg/(m·s²)"), Quantity(2) * kg / metreSecondsSquared);
    expect(QStringLiteral("2kg / (m × s²)"), Quantity(2) * kg / metreSecondsSquared);
    expect(QStringLiteral("2[kg/(m·s²)]"), Quantity(2) * kg / metreSecondsSquared);
    expect("4 J/(kg K)", Quantity(4) * Units::joule() / (kg * Units::kelvin()));
    expect("4 [J/(kg K)]", Quantity(4) * Units::joule() / (kg * Units::kelvin()));
    expect("10 (km/h)", speed / Quantity(6));
    expect("10[km/h]", speed / Quantity(6));
    const Quantity product = Quantity(2) * kg / m * s * s;
    expect(QStringLiteral("2kg/m s²"), product);
    expect(QStringLiteral("2kg/m*s²"), product);
    expect(QStringLiteral("2[kg/m·s²]"), product);
    expect(QStringLiteral("2km / h → m / s → km / h"), speed / Quantity(30),
           QStringLiteral("km·h⁻¹"));
    expect("2m*3s", Quantity(6) * m * s);
    expect("2m + 3m*4", Quantity(14) * m);
    expect("(2+3)mg", g / Quantity(200));
    expect("(2+3) mg", g / Quantity(200));
    expect(QStringLiteral("(2+3)\u00A0mg"), g / Quantity(200));
    expect("1e3m", Quantity(1000) * m);
    expect("1e3[m]", Quantity(1000) * m);
    expect("1E-3 m", m / Quantity(1000));
    // A spaced unit after the exponent or the digits of a number.
    expect("1e3 m", Quantity(1000) * m);
    expect("1E3 m", Quantity(1000) * m);
    expect("1e+3 m", Quantity(1000) * m);
    expect("1e-3 km", m);
    expect("2.5e2 kg", Quantity(250) * kg);
    expect("-2e1 s", Quantity(-20) * s);
    expect("1e300 mi", Quantity(HNumber("1e300")) * Units::mile());
    expect("1e-300 m", m * Quantity(HNumber("1e-300")));
    expect("1e3 km / 2e1 s", Quantity(50000) * m / s);
    expect("1e3 kg m", Quantity(1000) * kg * m);
    expect("1e3 m + 1 m", Quantity(1001) * m);
    expect("1e3 m -> km", Quantity(1000) * m, "km");
    expect("0x1F m", Quantity(31) * m);
    expect("0b101 m", Quantity(5) * m);
    expect("0x1Fm", Quantity(31) * m);
    expect("0byte", Quantity(0) * Units::byte());
    expect("1e0bar", Units::bar());
    expect("1eV", Units::electronvolt());
    expect("1in in km", inch, "km");
    expect("1in in in", inch, "in");
    expect("1 in in km", inch, "km");
    expect("1[in]IN[mm]", inch, "mm");
    expect("1[in] in -[mm]", inch);
    expect(QStringLiteral("1in → mm"), inch, "mm");
    expect(QStringLiteral("10m → mi"), Quantity(10) * m, "mi");
    expect("2metre", Quantity(2) * m);
    expect("1centimetre", m / Quantity(100));
    expect("1um", microMetre);
    expect(QStringLiteral("1µm"), microMetre);
    for (const auto& [source, expected] : {
             std::pair{QStringLiteral("(2+3)ug"), QStringLiteral("(2 + 3) µg")},
             std::pair{QStringLiteral("(2+3)[ug]"), QStringLiteral("(2 + 3)[µg]")},
         }) {
        evaluate(source, true);
        const QString displayed = ResultLineFormatUtils::formattedExpressionLineForDisplay(
            source, evaluator.interpretedExpression(), &evaluator).simplified();
        check(evaluator.error().isEmpty() && displayed == expected, source + ": " + displayed);
    }
    expect("2Pa", Quantity(2) * Units::pascal());
    expect("2pA", Units::ampere() / Quantity(HNumber("5e11")));
    expect("25degC", Quantity(HNumber("298.15")) * Units::kelvin());
    expect(QStringLiteral("25°C"), Quantity(HNumber("298.15")) * Units::kelvin());
    expect("min(2;3) + 2min(3;4)", Quantity(8));

    using MathPreview::Expression;
    const auto preview = MathPreview::parse(QStringLiteral("2m^2"), evaluator);
    check(preview.kind == Expression::Quantity && preview.children.size() == 2
              && preview.children.last().kind == Expression::Unit
              && preview.children.last().children.size() == 1
              && preview.children.last().children.first().kind == Expression::Binary,
          "expression preview places the power inside the unit");
    const auto variablePreview = MathPreview::parse(QStringLiteral("@mg"), evaluator);
    check(variablePreview.kind == Expression::Identifier && variablePreview.text == QStringLiteral("@mg"),
          "expression preview keeps an explicit variable reference");

    for (const char* expression : {"2nosuchunit", "2ms_extra", "2Metre", "2[Metre]",
                                   "2m^", "2m/^2", "2m///s", "2m + 3s", "@", "@2",
                                   "@sin(2)", "2@ m", "2m -> 5", "2m -> s", "2m in nosuchunit"})
        fail(expression);

    expect("m = 7", Quantity(7));
    expect("2*m", Quantity(14));
    ambiguous("1e3 m", {"m"});
    ambiguous("2m/[s]", {"m"});
    ambiguous("2m*s", {"m"});
    ambiguous("2s*m", {"m"});
    expect("s = 3", Quantity(3));
    ambiguous("2m*s", {"m", "s"});
    ambiguous("2s m", {"s", "m"});
    expect("2m*s -> m", Quantity(6) * m, "m");
    expect("2m*s -> s", Quantity(14) * s, "s");
    expect("2m*m*m*m*m*m*m -> m^7", Quantity(2) * m * m * m * m * m * m * m);
    fail("2m*s -> g", "dimension mismatch");
    expect("s = 3[s]", Quantity(3) * s);
    ambiguous("2m*s -> s", {"s"});
    expect("2[m*s]", Quantity(2) * m * s);
    expect("2[m]/[s]", Quantity(2) * m / s);
    expect("2@m", Quantity(14));
    evaluator.unsetVariable("m");
    expect("s = 3", Quantity(3));
    ambiguous(QStringLiteral("2kg/(m·s²)"), {"s"});
    expect(QStringLiteral("2kg/(m·[s]^2)"), Quantity(2) * kg / metreSecondsSquared);
    expect(QStringLiteral("2kg/(m·@s²)"), Quantity(2) * kg / (m * Quantity(9)));
    expect(QStringLiteral("2kg/(m·s²) → kg/m"), Quantity(2) * kg / (m * Quantity(9)));
    evaluator.unsetVariable("s");

    ambiguous("masscalc(mg) = 2mg", {"mg"});
    evaluate("masscalc(mg) = 2@mg");
    check(evaluator.error().isEmpty() && evaluator.hasUserFunction("masscalc"),
          "define a function with an explicit reference to its argument");
    expect("masscalc(5)", Quantity(10));
    evaluate("massconvert() = 2mg → g");
    check(evaluator.error().isEmpty() && evaluator.hasUserFunction("massconvert"),
          "define a function with a bare unit conversion");
    expect("mg = 34", Quantity(34));
    expect("massconvert()", g / Quantity(500), "g");
    expect(QStringLiteral("2mg → [g]"), g / Quantity(500), "g");
    expect(QStringLiteral("2 mg → g"), g / Quantity(500), "g");
    check(evaluator.bareUnitAmbiguities(QStringLiteral("2 mg → g")).isEmpty(),
          "a scalar variable does not make a mass conversion ambiguous");
    expect("2mg + 3", Quantity(71));
    expect("3mg + 1g", Quantity(HNumber("1.003")) * g);
    expect("5mg in g", g / Quantity(200), "g");
    expect("mg = 34[s]", Quantity(34) * s);
    expect(QStringLiteral("2mg → [g]"), g / Quantity(500), "g");
    expect("mg = 34[g]", Quantity(34) * g);
    fail("massconvert()", "'mg' can be a unit or variable.");
    ambiguous(QStringLiteral("2mg → [g]"), {"mg"});
    ambiguous(QStringLiteral("2 mg → g"), {"mg"});
    ambiguous("3mg + 1g", {"mg"});
    expect("mg = 5", Quantity(5));
    ambiguous("(2+3)mg", {"mg"});
    ambiguous("(2+3) mg", {"mg"});
    expect("3[mg] + 1g", Quantity(HNumber("1.003")) * g);
    expect("3[mg]", Quantity(3) * g / Quantity(1000));
    expect("3@mg", Quantity(15));
    expect("(2+3)[mg]", g / Quantity(200));
    expect("(2+3) @mg", Quantity(25));
    expect("5[mg] in g", g / Quantity(200), "g");
    expect("h = 2", Quantity(2));
    ambiguous("60 km/h", {"h"});
    ambiguous("60 km/h/2", {"h"});
    expect("60 km/[h]", speed);
    expect("60[km/h]", speed);
    expect("60 km/@h", Quantity(30000) * m);
    expect("cm = 2", Quantity(2));
    expect("5m -> cm", Quantity(5) * m, "cm");
    expect("5m -> cm + 3[m]", Quantity(8) * m);
    expect("5m -> 2cm", Quantity(5) * m);
    expect("5[m/s] -> cm/h", Quantity(5) * m / s);
    fail("5m -> @cm", "conversion target must be a unit");

    expect("in = 5.7", Quantity(HNumber("5.7")));
    expect("10in in mm", Quantity(10) * inch, "mm");
    expect("1in in in", inch, "in");
    expect("in = 2[in]", Quantity(2) * inch);
    ambiguous("10in in mm", {"in"});
    ambiguous("1in in in", {"in"});
    expect("in = 5.7", Quantity(HNumber("5.7")));
    expect("10[in] in mm", Quantity(10) * inch, "mm");
    expect("1[in] in in", inch, "in");
    expect("10@in", Quantity(57));
    const QString displayedVariable = Evaluator::formatInterpretedExpressionForDisplay(
        evaluator.interpretedExpression(), &evaluator);
    check(displayedVariable.contains(QStringLiteral("@in")),
          "the displayed expression keeps the variable prefix");
    expect(displayedVariable, Quantity(57));
    fail("10*in in mm", "Conversion failed - dimension mismatch");

    expect("metre = 2", Quantity(2));
    ambiguous("2metre", {"metre"});
    expect("2[metre]", Quantity(2) * m);
    expect("2 m", Quantity(2) * m);
    expect("Pa = 2", Quantity(2));
    ambiguous("2Pa", {"Pa"});
    expect("2pA", Units::ampere() / Quantity(HNumber("5e11")));
    expect("um = 2", Quantity(2));
    ambiguous("1um", {"um"});
    expect("1[um]", microMetre);
    expect(QStringLiteral("1µm"), microMetre);

    expect("[pace_9] = 2[m]", Quantity(2) * m);
    expect("3pace_9", Quantity(6) * m);
    expect("pace_9 = 2", Quantity(2));
    ambiguous("3pace_9", {"pace_9"});
    expect("3[pace_9]", Quantity(6) * m);
    expect("3@pace_9", Quantity(6));
    fail("3[PACE_9]", "unknown unit");

    // Cached opcodes also use the current variable values and names.
    evaluator.setExpression(QStringLiteral("2mg"));
    evaluator.evalUpdateAns();
    check(evaluator.error().contains("resolve ambiguity"), "cached expression with mg defined");
    evaluator.unsetVariable(QStringLiteral("mg"));
    const Quantity result = evaluator.evalUpdateAns();
    check(evaluator.error().isEmpty() && result.sameDimension(g)
              && result.numericValue() == (g / Quantity(500)).numericValue(),
          "cached expression after removing mg");
    expect("massconvert()", g / Quantity(500), "g");
}

void test_units_display_propagation()
{
    // Display-unit propagation should be symmetric for scalar multiplication.
    CHECK_EVAL("3 * 2[metre]", "6 metre");
    CHECK_EVAL("2[metre] * 3", "6 metre");
}

void test_units_short_aliases_and_si_prefixes()
{
    CHECK_EVAL("[m]", "1 metre");
    CHECK_EVAL("[kg]", "1 kg");
    CHECK_EVAL("[F]", "1 farad");
    CHECK_EVAL("[V]", "1 volt");
    CHECK_EVAL("[Eh]", "1 Eh");
    CHECK_EVAL("[mol]", "1 mole");
    CHECK_EVAL(QString::fromUtf8("[Ω]"), "1 ohm");
    CHECK_EVAL("[ha]", "1 ha");
    CHECK_EVAL("[in]", "1 in");
    CHECK_EVAL("[ft]", "1 ft");
    CHECK_EVAL("[foot] -> [in]", "12 in");
    CHECK_EVAL("[in] -> [inch]", "1 inch");

    CHECK_EVAL("[kilometre] -> [metre]", "1000 metre");
    CHECK_EVAL("[km] -> [metre]", "1000 metre");
    CHECK_EVAL("[milligram] -> [gram]", "0.001 gram");
    CHECK_EVAL("[mg] -> [gram]", "0.001 gram");
    CHECK_EVAL("[megaelectronvolt] -> [electronvolt]", "1000000 electronvolt");
    CHECK_EVAL("[MeV] -> [eV]", "1000000 eV");
    CHECK_EVAL_FAIL("[electron_volt]");
    CHECK_EVAL_FAIL("[megaelectron_volt]");
    CHECK_EVAL("[picovolt] -> [volt]", "0.000000000001 volt");
    CHECK_EVAL("[pV] -> [volt]", "0.000000000001 volt");
    CHECK_EVAL(QString::fromUtf8("[ha] -> [m²]"), u8"10000 m²");
    CHECK_EVAL("[ac] -> [acre]", "1 acre");
    CHECK_EVAL("[rpm] -> [revolution_per_minute]", "1 revolution_per_minute");
    CHECK_EVAL("[mph] -> [mile_per_hour]", "1 mile_per_hour");
    CHECK_EVAL("[kph] -> [kilometre_per_hour]", "1 kilometre_per_hour");
    CHECK_EVAL("[kWh] -> [kilowatt_hour]", "1 kilowatt_hour");
    CHECK_EVAL("[mmHg] -> [millimetre_of_mercury]", "1 millimetre_of_mercury");
    CHECK_EVAL("[st] -> [stone]", "1 stone");
    CHECK_EVAL("[dsp] -> [dessert_spoon]", "1 dessert_spoon");
    CHECK_EVAL("[quad] -> [quad]", "1 quad");
    CHECK_EVAL("[century_julian] -> [day]", "36525 day");
    CHECK_EVAL("[cy_jul] -> [year_julian]", "100 year_julian");
    CHECK_EVAL("[year_julian] -> [century_julian]", "0.01 century_julian");
    CHECK_EVAL("[fluid_ounce_imp] -> [fluid_ounce_imp]", "1 fluid_ounce_imp");
    CHECK_EVAL("[floz_imp] -> [fluid_ounce_imp]", "1 fluid_ounce_imp");
    CHECK_EVAL("[fluid_ounce_us] -> [fluid_ounce_us]", "1 fluid_ounce_us");
    CHECK_EVAL("[floz_us] -> [fluid_ounce_us]", "1 fluid_ounce_us");
    CHECK_EVAL("[fluid_dram_imp] -> [fluid_dram_imp]", "1 fluid_dram_imp");
    CHECK_EVAL("[fldr_imp] -> [fluid_dram_imp]", "1 fluid_dram_imp");
    CHECK_EVAL("[fluid_dram_us] -> [fluid_dram_us]", "1 fluid_dram_us");
    CHECK_EVAL("[fldr_us] -> [fluid_dram_us]", "1 fluid_dram_us");
    CHECK_EVAL("[gill_imp] -> [gill_imp]", "1 gill_imp");
    CHECK_EVAL("[gill_us] -> [gill_us]", "1 gill_us");
    CHECK_EVAL("[square_inch] -> [square_inch]", "1 square_inch");
    CHECK_EVAL(QString::fromUtf8("[in²] -> [square_inch]"), "1 square_inch");
    CHECK_EVAL("[square_foot] -> [square_foot]", "1 square_foot");
    CHECK_EVAL(QString::fromUtf8("[ft²] -> [square_foot]"), "1 square_foot");
    CHECK_EVAL("[square_yard] -> [square_yard]", "1 square_yard");
    CHECK_EVAL(QString::fromUtf8("[yd²] -> [square_yard]"), "1 square_yard");
    CHECK_EVAL("[cubic_foot] -> [cubic_foot]", "1 cubic_foot");
    CHECK_EVAL(QString::fromUtf8("[ft³] -> [cubic_foot]"), "1 cubic_foot");
    CHECK_EVAL("[cubic_yard] -> [cubic_yard]", "1 cubic_yard");
    CHECK_EVAL(QString::fromUtf8("[yd³] -> [cubic_yard]"), "1 cubic_yard");
    CHECK_EVAL("[cubic_inch] -> [cubic_inch]", "1 cubic_inch");
    CHECK_EVAL(QString::fromUtf8("[in³] -> [cubic_inch]"), "1 cubic_inch");
    CHECK_EVAL("[cubic_millimetre] -> [cubic_millimetre]", "1 cubic_millimetre");
    CHECK_EVAL(QString::fromUtf8("[mm³] -> [cubic_millimetre]"), "1 cubic_millimetre");
    CHECK_EVAL("[square_millimetre] -> [square_millimetre]", "1 square_millimetre");
    CHECK_EVAL(QString::fromUtf8("[mm²] -> [square_millimetre]"), "1 square_millimetre");
    CHECK_EVAL("[cubic_centimetre] -> [cubic_centimetre]", "1 cubic_centimetre");
    CHECK_EVAL(QString::fromUtf8("[cm³] -> [cubic_centimetre]"), "1 cubic_centimetre");
    CHECK_EVAL("[cc] -> [cubic_centimetre]", "1 cubic_centimetre");
    CHECK_EVAL("[cubic_decimetre] -> [cubic_decimetre]", "1 cubic_decimetre");
    CHECK_EVAL(QString::fromUtf8("[dm³] -> [cubic_decimetre]"), "1 cubic_decimetre");
    CHECK_EVAL("[cubic_kilometre] -> [cubic_kilometre]", "1 cubic_kilometre");
    CHECK_EVAL(QString::fromUtf8("[km³] -> [cubic_kilometre]"), "1 cubic_kilometre");
    CHECK_EVAL("[square_kilometre] -> [square_kilometre]", "1 square_kilometre");
    CHECK_EVAL(QString::fromUtf8("[km²] -> [square_kilometre]"), "1 square_kilometre");
    CHECK_EVAL("[barrel_oil] -> [barrel_oil]", "1 barrel_oil");
    CHECK_EVAL("[bbl_oil] -> [barrel_oil]", "1 barrel_oil");
    CHECK_EVAL("[barrel_beer_us] -> [barrel_beer_us]", "1 barrel_beer_us");
    CHECK_EVAL("[bbl_beer] -> [barrel_beer_us]", "1 barrel_beer_us");
    CHECK_EVAL("[square_mile] -> [square_mile]", "1 square_mile");
    CHECK_EVAL(QString::fromUtf8("[mi²] -> [square_mile]"), "1 square_mile");
    CHECK_EVAL("[cubic_mile] -> [cubic_mile]", "1 cubic_mile");
    CHECK_EVAL(QString::fromUtf8("[mi³] -> [cubic_mile]"), "1 cubic_mile");
    CHECK_EVAL("[gallon_imp] -> [gallon_imp]", "1 gallon_imp");
    CHECK_EVAL("[gal_imp] -> [gallon_imp]", "1 gallon_imp");
    CHECK_EVAL("[gallon_us] -> [gallon_us]", "1 gallon_us");
    CHECK_EVAL("[gal_us] -> [gallon_us]", "1 gallon_us");
    CHECK_EVAL("[pint_imp] -> [pint_imp]", "1 pint_imp");
    CHECK_EVAL("[pt_imp] -> [pint_imp]", "1 pint_imp");
    CHECK_EVAL("[pint_us] -> [pint_us]", "1 pint_us");
    CHECK_EVAL("[pt_us] -> [pint_us]", "1 pint_us");
    CHECK_EVAL("[quart_imp] -> [quart_imp]", "1 quart_imp");
    CHECK_EVAL("[qt_imp] -> [quart_imp]", "1 quart_imp");
    CHECK_EVAL("[quart_us] -> [quart_us]", "1 quart_us");
    CHECK_EVAL("[qt_us] -> [quart_us]", "1 quart_us");
    CHECK_EVAL("[tablespoon_imp] -> [tablespoon_imp]", "1 tablespoon_imp");
    CHECK_EVAL("[tbsp_imp] -> [tablespoon_imp]", "1 tablespoon_imp");
    CHECK_EVAL("[tablespoon_us] -> [tablespoon_us]", "1 tablespoon_us");
    CHECK_EVAL("[tbsp_us] -> [tablespoon_us]", "1 tablespoon_us");
    CHECK_EVAL("[tablespoon_au] -> [tablespoon_au]", "1 tablespoon_au");
    CHECK_EVAL("[tbsp_au] -> [tablespoon_au]", "1 tablespoon_au");
    CHECK_EVAL("[teaspoon_imp] -> [teaspoon_imp]", "1 teaspoon_imp");
    CHECK_EVAL("[tsp_imp] -> [teaspoon_imp]", "1 teaspoon_imp");
    CHECK_EVAL("[teaspoon_us] -> [teaspoon_us]", "1 teaspoon_us");
    CHECK_EVAL("[tsp_us] -> [teaspoon_us]", "1 teaspoon_us");
    CHECK_EVAL("[cup_imp] -> [cup_imp]", "1 cup_imp");
    CHECK_EVAL("[cup_jp] -> [cup_jp]", "1 cup_jp");
    CHECK_EVAL("[cup_us] -> [cup_us]", "1 cup_us");
    CHECK_EVAL("[fluid_ounce_imp] -> [litre]", "0.0284130625 litre");
    CHECK_EVAL("[litre] -> [fluid_ounce_imp]", "35.19507972785404600437 fluid_ounce_imp");
    CHECK_EVAL("[fluid_ounce_us] -> [litre]", "0.0295735295625 litre");
    CHECK_EVAL("[litre] -> [fluid_ounce_us]", "33.81402270184299716863 fluid_ounce_us");
    CHECK_EVAL("[fluid_dram_imp] -> [litre]", "0.0035516328125 litre");
    CHECK_EVAL("[litre] -> [fluid_dram_imp]", "281.56063782283236803495 fluid_dram_imp");
    CHECK_EVAL("[fluid_dram_us] -> [litre]", "0.0036966911953125 litre");
    CHECK_EVAL("[litre] -> [fluid_dram_us]", "270.51218161474397734902 fluid_dram_us");
    CHECK_EVAL("[gallon_imp] -> [litre]", "4.54609 litre");
    CHECK_EVAL("[litre] -> [gallon_imp]", "0.21996924829908778753 gallon_imp");
    CHECK_EVAL("[gallon_us] -> [litre]", "3.785411784 litre");
    CHECK_EVAL("[litre] -> [gallon_us]", "0.26417205235814841538 gallon_us");
    CHECK_EVAL("[gill_imp] -> [litre]", "0.1420653125 litre");
    CHECK_EVAL("[litre] -> [gill_imp]", "7.03901594557080920087 gill_imp");
    CHECK_EVAL("[gill_us] -> [litre]", "0.11829411825 litre");
    CHECK_EVAL("[litre] -> [gill_us]", "8.45350567546074929216 gill_us");
    CHECK_EVAL("[pint_imp] -> [litre]", "0.56826125 litre");
    CHECK_EVAL("[litre] -> [pint_imp]", "1.75975398639270230022 pint_imp");
    CHECK_EVAL("[pint_us] -> [litre]", "0.473176473 litre");
    CHECK_EVAL("[litre] -> [pint_us]", "2.11337641886518732304 pint_us");
    CHECK_EVAL("[quart_imp] -> [litre]", "1.1365225 litre");
    CHECK_EVAL("[litre] -> [quart_imp]", "0.87987699319635115011 quart_imp");
    CHECK_EVAL("[quart_us] -> [litre]", "0.946352946 litre");
    CHECK_EVAL("[litre] -> [quart_us]", "1.05668820943259366152 quart_us");
    CHECK_EVAL("[cubic_foot] -> [litre]", "28.316846592 litre");
    CHECK_EVAL("[litre] -> [cubic_foot]", "0.03531466672148859025 cubic_foot");
    CHECK_EVAL("[cubic_foot] -> [cubic_metre]", "0.028316846592 cubic_metre");
    CHECK_EVAL("[cubic_metre] -> [cubic_foot]", "35.31466672148859025044 cubic_foot");
    CHECK_EVAL("[cubic_yard] -> [cubic_metre]", "0.764554857984 cubic_metre");
    CHECK_EVAL("[cubic_metre] -> [cubic_yard]", "1.3079506193143922315 cubic_yard");
    CHECK_EVAL("[cubic_inch] -> [litre]", "0.016387064 litre");
    CHECK_EVAL("[litre] -> [cubic_inch]", "61.02374409473228395276 cubic_inch");
    CHECK_EVAL("[cubic_inch] -> [cubic_metre]", "0.000016387064 cubic_metre");
    CHECK_EVAL("[cubic_metre] -> [cubic_inch]", "61023.74409473228395275688 cubic_inch");
    CHECK_EVAL("[cubic_millimetre] -> [cubic_metre]", "0.000000001 cubic_metre");
    CHECK_EVAL("[cubic_metre] -> [cubic_millimetre]", "1000000000 cubic_millimetre");
    CHECK_EVAL("[cubic_millimetre] -> [litre]", "0.000001 litre");
    CHECK_EVAL("[litre] -> [cubic_millimetre]", "1000000 cubic_millimetre");
    CHECK_EVAL("[cubic_centimetre] -> [cubic_metre]", "0.000001 cubic_metre");
    CHECK_EVAL("[cubic_metre] -> [cubic_centimetre]", "1000000 cubic_centimetre");
    CHECK_EVAL("[cubic_centimetre] -> [litre]", "0.001 litre");
    CHECK_EVAL("[litre] -> [cubic_centimetre]", "1000 cubic_centimetre");
    CHECK_EVAL("[cubic_decimetre] -> [cubic_metre]", "0.001 cubic_metre");
    CHECK_EVAL("[cubic_metre] -> [cubic_decimetre]", "1000 cubic_decimetre");
    CHECK_EVAL("[cubic_decimetre] -> [litre]", "1 litre");
    CHECK_EVAL("[litre] -> [cubic_decimetre]", "1 cubic_decimetre");
    CHECK_EVAL("[cubic_kilometre] -> [cubic_metre]", "1000000000 cubic_metre");
    CHECK_EVAL("[cubic_metre] -> [cubic_kilometre]", "0.000000001 cubic_kilometre");
    CHECK_EVAL("[cubic_kilometre] -> [litre]", "1000000000000 litre");
    CHECK_EVAL("[litre] -> [cubic_kilometre]", "0.000000000001 cubic_kilometre");
    CHECK_EVAL("[cubic_mile] -> [cubic_metre]", "4168181825.440579584 cubic_metre");
    CHECK_EVAL("[cubic_metre] -> [cubic_mile]", "0.00000000023991275858 cubic_mile");
    CHECK_EVAL("[barrel_oil] -> [litre]", "158.987294928 litre");
    CHECK_EVAL("[litre] -> [barrel_oil]", "0.00628981077043210513 barrel_oil");
    CHECK_EVAL("[barrel_beer_us] -> [litre]", "119.240471196 litre");
    CHECK_EVAL("[litre] -> [barrel_beer_us]", "0.00838641436057614017 barrel_beer_us");
    CHECK_EVAL("[square_inch] -> [square_metre]", "0.00064516 square_metre");
    CHECK_EVAL("[square_metre] -> [square_inch]", "1550.00310000620001240002 square_inch");
    CHECK_EVAL("[square_foot] -> [square_metre]", "0.09290304 square_metre");
    CHECK_EVAL("[square_metre] -> [square_foot]", "10.76391041670972230833 square_foot");
    CHECK_EVAL("[square_yard] -> [square_metre]", "0.83612736 square_metre");
    CHECK_EVAL("[square_metre] -> [square_yard]", "1.19599004630108025648 square_yard");
    CHECK_EVAL("[square_mile] -> [square_metre]", "2589988.110336 square_metre");
    CHECK_EVAL("[square_metre] -> [square_mile]", "0.00000038610215854245 square_mile");
    CHECK_EVAL("[square_millimetre] -> [square_metre]", "0.000001 square_metre");
    CHECK_EVAL("[square_metre] -> [square_millimetre]", "1000000 square_millimetre");
    CHECK_EVAL("[square_kilometre] -> [square_metre]", "1000000 square_metre");
    CHECK_EVAL("[square_metre] -> [square_kilometre]", "0.000001 square_kilometre");
    CHECK_EVAL("[tablespoon_imp] -> [litre]", "0.0177581640625 litre");
    CHECK_EVAL("[litre] -> [tablespoon_imp]", "56.31212756456647360699 tablespoon_imp");
    CHECK_EVAL("[tablespoon_us] -> [litre]", "0.01478676478125 litre");
    CHECK_EVAL("[litre] -> [tablespoon_us]", "67.62804540368599433725 tablespoon_us");
    CHECK_EVAL("[tablespoon_au] -> [litre]", "0.02 litre");
    CHECK_EVAL("[litre] -> [tablespoon_au]", "50 tablespoon_au");
    CHECK_EVAL("[teaspoon_imp] -> [litre]", "0.00591938802083333333 litre");
    CHECK_EVAL("[litre] -> [teaspoon_imp]", "168.93638269369942082097 teaspoon_imp");
    CHECK_EVAL("[teaspoon_us] -> [litre]", "0.00492892159375 litre");
    CHECK_EVAL("[litre] -> [teaspoon_us]", "202.88413621105798301176 teaspoon_us");
    CHECK_EVAL("[cup_imp] -> [litre]", "0.284130625 litre");
    CHECK_EVAL("[litre] -> [cup_imp]", "3.51950797278540460044 cup_imp");
    CHECK_EVAL("[cup_jp] -> [litre]", "0.2 litre");
    CHECK_EVAL("[litre] -> [cup_jp]", "5 cup_jp");
    CHECK_EVAL("[cup_us] -> [litre]", "0.2365882365 litre");
    CHECK_EVAL("[litre] -> [cup_us]", "4.22675283773037464608 cup_us");
    CHECK_EVAL("[gal_imp] -> [gal_us]", "1.20094992550485492967 gal_us");
    CHECK_EVAL("[floz_imp] -> [floz_us]", "0.96075994040388394374 floz_us");
    CHECK_EVAL("[qt_imp] -> [qt_us]", "1.20094992550485492967 qt_us");
    CHECK_EVAL("[pt_imp] -> [pt_us]", "1.20094992550485492967 pt_us");
    CHECK_EVAL("[kilometre_per_hour] -> [metre/second]", u8"0.27777777777777777778 metre·second⁻¹");
    CHECK_EVAL("3.6[kilometre_per_hour] -> [metre/second]", u8"1 metre·second⁻¹");
    CHECK_EVAL("1[metre/second] -> [kilometre_per_hour]", "3.6 kilometre_per_hour");
    CHECK_EVAL("[mile_per_hour] -> [kilometre_per_hour]", "1.609344 kilometre_per_hour");
    CHECK_EVAL("1.609344[kilometre_per_hour] -> [mile_per_hour]", "1 mile_per_hour");
    CHECK_EVAL("1e15[Btu] -> [quad]", "1 quad");
    CHECK_EVAL_FORMAT("1[Btu]", u8"1[Btu]");
    CHECK_EVAL_FORMAT("1[Btu] -> [J]", u8"1055.05585262[J]");
    CHECK_EVAL_FORMAT("1[british_thermal_unit]", u8"1[Btu]");
    CHECK_EVAL("1[Btu] -> [joule]", "1055.05585262 joule");
    CHECK_EVAL("1[british_thermal_unit] -> [joule]", "1055.05585262 joule");
    CHECK_EVAL_FORMAT("1[british_thermal_unit] -> [J]", u8"1055.05585262[J]");

    CHECK_EVAL("[mV] -> [volt]", "0.001 volt");
    CHECK_EVAL("[MV] -> [volt]", "1000000 volt");
    CHECK_EVAL_FAIL("[Mv] -> [volt]");
    CHECK_EVAL(QString::fromUtf8("[m²] -> [m²]"), u8"1 m²");
    CHECK_EVAL(QString::fromUtf8("[m³] -> [m³]"), u8"1 m³");
    CHECK_EVAL(QString::fromUtf8("[mm²] -> [m²]"), u8"0.000001 m²");
    CHECK_EVAL(QString::fromUtf8("[mm³] -> [m³]"), u8"0.000000001 m³");
    CHECK_EVAL(QString::fromUtf8("1¹ [m]"), "1 metre");
    CHECK_EVAL("1^(1) [s]", "1 second");
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("[m]"),
        QStringLiteral("1")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[m]"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("[m]"),
        QStringLiteral("1")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[m]"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("[m] + [m]"),
        QStringLiteral("1")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[m]")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("+")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("1")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[m]"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("[m] + [m]"),
        QStringLiteral("1")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[m]")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("+")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("1")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[m]"));
    CHECK_INTERPRETED(QString::fromUtf8("2[m²]+3[mm²]"), "2[m^2]+3[mm^2]");
    CHECK_EVAL("2[]", "2");
    CHECK_INTERPRETED("2[]", "2");
    CHECK_DISPLAY_INTERPRETED("2[]", "2");

    CHECK_EVAL(QString::fromUtf8("[µV] -> [volt]"), "0.000001 volt");
    CHECK_EVAL(QString::fromUtf8("[μV] -> [volt]"), "0.000001 volt");
    CHECK_EVAL("[uV] -> [volt]", "0.000001 volt");
    CHECK_EVAL("[um] -> [metre]", "0.000001 metre");
    CHECK_EVAL_FAIL("[uB] -> [byte]");
    CHECK_EVAL("[kB] -> [byte]", "1000 byte");
    CHECK_EVAL("[MB] -> [byte]", "1000000 byte");
    CHECK_EVAL_FAIL("[daB] -> [byte]");
    CHECK_EVAL_FAIL("[dab] -> [bit]");
    CHECK_EVAL_FAIL("[hB] -> [byte]");
    CHECK_EVAL_FAIL("[hb] -> [bit]");
    CHECK_EVAL("[hl] -> [litre]", "100 litre");
    CHECK_EVAL("[hL] -> [litre]", "100 litre");
    CHECK_EVAL("[daL] -> [litre]", "10 litre");
    CHECK_EVAL("[dam] -> [metre]", "10 metre");
    CHECK_EVAL("[daN] -> [newton]", "10 newton");
    CHECK_EVAL("[daPa] -> [pascal]", "10 pascal");
    CHECK_EVAL("[1 daL]", "1 daL");
    CHECK_EVAL("[1 dam]", "1 dam");
    CHECK_EVAL("[1 daN]", "1 daN");
    CHECK_EVAL("[1 daPa]", "1 daPa");
    CHECK_EVAL("[dag] -> [gram]", "10 gram");
    CHECK_EVAL("[dag] -> [kilogram]", "0.01 kilogram");
    CHECK_EVAL("[KiB] -> [byte]", "1024 byte");
    CHECK_EVAL("[kb] -> [b]", "1000 b");
    CHECK_EVAL("[Kib] -> [b]", "1024 b");
    CHECK_EVAL("[1 kibibyte] -> [KiB]", "1 KiB");
    CHECK_EVAL("[1 quebibit] -> [Qib]", "1 Qib");

    CHECK_EVAL_FORMAT("1[byte]+2[byte]", "3[B]");
    CHECK_EVAL_FORMAT("1[bit]+2[bit]", "3[b]");
    CHECK_EVAL_FORMAT("2[MB]+3[PB]+4[TB]", "3.004000002[PB]");
    CHECK_EVAL_FAIL("1[B]+8[b]");

    CHECK_EVAL("[mm] -> [metre]", "0.001 metre");
    CHECK_EVAL("[km] -> [metre]", "1000 metre");
    CHECK_EVAL("[kpc] -> [parsec]", "1000 parsec");
    CHECK_EVAL("[Mpc] -> [parsec]", "1000000 parsec");
    CHECK_EVAL("[hm] -> [metre]", "100 metre");
    CHECK_EVAL_FAIL("[hV] -> [volt]");
    CHECK_EVAL("[hPa] -> [pascal]", "100 pascal");
    CHECK_EVAL(QString::fromUtf8("[kΩ] -> [ohm]"), "1000 ohm");
    CHECK_EVAL_FORMAT("2[coulomb]+3[mC]", "2.003[C]");
    CHECK_EVAL_FORMAT("[C^3*m^3*J^(-2)]", u8"1[C³·J⁻²·m³]");
    CHECK_EVAL_FORMAT("[C^4*m^4*J^(-3)]", u8"1[C⁴·J⁻³·m⁴]");
    CHECK_EVAL_FORMAT("[A^4*s^10/(kg^3*m^2)]", u8"1[C⁴·J⁻³·m⁴]");
    CHECK_EVAL_FORMAT("1081.20238677[C*m^(-3)]", u8"1081.20238677[C·m⁻³]");
    CHECK_EVAL_FORMAT("[J/(K*mol)]", u8"1[J·mol⁻¹·K⁻¹]");
}

void test_units_energy_per_geometry_display_scale()
{
    CHECK_EVAL("4[J/m^3]", u8"4 joule / metre³");
    CHECK_EVAL("7[J/m^2]", u8"7 joule / metre²");
    CHECK_EVAL("4[TJ/m^3]", u8"4000000000000 joule / metre³");
    CHECK_EVAL("ans in [J/m^3]", u8"4000000000000 J·m⁻³");
    CHECK_EVAL("7[TJ/m^2]", u8"7000000000000 joule / metre²");
    CHECK_EVAL("4[mJ/m^3]", u8"0.004 joule / metre³");
    CHECK_EVAL("7[mJ/m^2]", u8"0.007 joule / metre²");
    CHECK_EVAL("4[J/cm^3]", u8"4000000 joule / metre³");
    CHECK_EVAL("7[J/cm^2]", u8"70000 joule / metre²");
    CHECK_EVAL("4[kJ/cm^3]", u8"4000000000 joule / metre³");
    CHECK_EVAL("7[kJ/cm^2]", u8"70000000 joule / metre²");
    CHECK_EVAL("2[kWh/m^3]", u8"7200000 joule / metre³");
    CHECK_EVAL("2[kWh/m^2]", u8"7200000 joule / metre²");
    CHECK_EVAL("4[TJ] / 2[m^3]", u8"2000000000000 joule / metre³");
    CHECK_EVAL("7[TJ] / 2[m^2]", u8"3500000000000 joule / metre²");
    CHECK_EVAL_FORMAT("4[TJ/m^3]", u8"4000000000000[J / m³]");
    CHECK_EVAL_FORMAT("7[TJ/m^2]", u8"7000000000000[J / m²]");
    CHECK_EVAL("4[TJ/m^3] in [TJ/m^3]", u8"4 TJ·m⁻³");
    CHECK_EVAL("7[TJ/m^2] in [TJ/m^2]", u8"7 TJ·m⁻²");
}

void test_units_canonical_display_scale()
{
    CHECK_EVAL("150[MJ] / 1[s]", "150 MW");
    CHECK_EVAL("ans -> [W]", "150000000 W");
    CHECK_EVAL_FORMAT("150[MJ] / 1[s]", "150[MW]");
    CHECK_EVAL("1[mJ] / 2[ms]", "500 mW");
    CHECK_EVAL("1[kWh] / 2[h]", "500 watt");
    CHECK_EVAL("-2[kJ] / 4[s]", "-500 watt");
    CHECK_EVAL("0[MJ] / 1[s]", "0 watt");

    CHECK_EVAL("2[kN] * 3[cm]", u8"60 newton·metre");
    CHECK_EVAL("ans -> [J]", "60 J");
    CHECK_EVAL("3[cm] * 2[kN]", u8"60 newton·metre");
    CHECK_EVAL("2[kPa] * 3[cm^3]", "6 mJ");
    CHECK_EVAL("3[cm^3] * 2[kPa]", "6 mJ");
    CHECK_EVAL("2[kW] * 3[ms]", u8"6 watt·second");
    CHECK_EVAL("3[ms] * 2[kW]", u8"6 watt·second");
    CHECK_EVAL("2[mC] * 3[kV]", "6 joule");
    CHECK_EVAL("3[kV] * 2[mC]", "6 joule");
    CHECK_EVAL("2[kV] * 3[ms]", "6 weber");
    CHECK_EVAL("3[ms] * 2[kV]", "6 weber");
    CHECK_EVAL("2[kV] * 3[A]", "6 kW");
    CHECK_EVAL("3[A] * 2[kV]", "6 kW");
    CHECK_EVAL("2[mF] * 3[kV]", "6 coulomb");
    CHECK_EVAL("3[kV] * 2[mF]", "6 coulomb");
    CHECK_EVAL("2[mT] * 3[cm^2]", "600 nWb");
    CHECK_EVAL("3[cm^2] * 2[mT]", "600 nWb");
    CHECK_EVAL("2[kPa] * 3[cm^2]", "600 mN");
    CHECK_EVAL("3[cm^2] * 2[kPa]", "600 mN");
    CHECK_EVAL("2[kW] * 3[mV]", u8"6 volt²·ampere");
    CHECK_EVAL("3[mV] * 2[kW]", u8"6 volt²·ampere");
    CHECK_EVAL("2[kcd] * 3[sr]", "6 klm");
    CHECK_EVAL("3[sr] * 2[kcd]", "6 klm");

    CHECK_EVAL_FORMAT("2[kV] * 3[A]", "6[kW]");
    CHECK_EVAL_FORMAT("2[kN] * 3[cm]", u8"60[N·m]");
    CHECK_EVAL_FORMAT("2[kW] * 3[ms]", u8"6[W·s]");
    CHECK_EVAL_FORMAT("[kT]", "1[kT]");
    CHECK_EVAL_FORMAT("[fT]", "1[fT]");
    CHECK_EVAL_FORMAT("[pA]", "1[pA]");
    CHECK_EVAL_FORMAT("2[kW*h]", "2[kWh]");
    CHECK_EVAL("ans -> [J]", "7200000 J");
    CHECK_EVAL("2[kW] * 3[ms] -> [kW*ms]", "6 kW*ms");
    CHECK_EVAL("2[kN] * 3[cm] -> [kN*cm]", "6 kN*cm");
}

void test_units_angular_rate_display_scale()
{
    CHECK_EVAL("120[rad] / 2[min]", u8"1 rad·second⁻¹");
    CHECK_EVAL("ans -> [rad/s]", u8"1 rad·s⁻¹");
    CHECK_EVAL("2[rad] / 4[ms]", u8"500 rad·second⁻¹");
    CHECK_EVAL("2[rad] * 3[1/ms]", u8"6000 rad·second⁻¹");
    CHECK_EVAL("3[1/ms] * 2[rad]", u8"6000 rad·second⁻¹");
}

void test_units_display_scale_round_trip()
{
    struct Operation {
        const char* left;
        const char* op;
        const char* right;
    };
    const Operation operations[] = {
        {"N", "*", "m"}, {"Pa", "*", "m^3"}, {"W", "*", "s"},
        {"C", "*", "V"}, {"V", "*", "s"}, {"V", "*", "A"},
        {"W", "*", "V"}, {"F", "*", "V"}, {"T", "*", "m^2"},
        {"Pa", "*", "m^2"}, {"cd", "*", "sr"}, {"J", "/", "s"},
        {"J", "/", "m^2"}, {"J", "/", "m^3"}, {"V", "/", "A"},
        {"A", "/", "V"}, {"C", "/", "V"}, {"Wb", "/", "m^2"},
        {"Wb", "/", "A"}, {"lm", "/", "m^2"}, {"mol", "/", "s"},
        {"J", "*", "Pa"}, {"N", "*", "W"}, {"rad", "/", "s"}
    };
    const QStringList prefixes = {QString(), QStringLiteral("m"),
                                  QStringLiteral("k"), QStringLiteral("M")};
    for (const Operation& operation : operations) {
        for (const QString& leftPrefix : prefixes) {
            for (const QString& rightPrefix : prefixes) {
                const QString expression = QStringLiteral("2[%1%2] %3 4[%4%5]")
                    .arg(leftPrefix, QLatin1String(operation.left), QLatin1String(operation.op),
                         rightPrefix, QLatin1String(operation.right));
                ++eval_total_tests;
                eval->setExpression(expression);
                const Quantity original = eval->evalUpdateAns();
                const QString originalError = eval->error();
                const QString display = NumberFormatter::format(
                    original, 'g', 50, false, ComplexForm::Rectangular);
                eval->setExpression(display);
                const Quantity recalled = eval->evalUpdateAns();
                if (originalError.isEmpty() && eval->error().isEmpty()
                    && original.sameDimension(recalled)
                    && original.numericValue() == recalled.numericValue())
                {
                    continue;
                }
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << __FILE__ << "[" << __LINE__ << "]\tunit display scale round trip\t[NEW]" << endl
                     << "\tExpression: " << qPrintable(expression) << endl
                     << "\tDisplay: " << qPrintable(display) << endl
                     << "\tError: " << qPrintable(originalError + eval->error()) << endl;
            }
        }
    }
}

void test_units_named_derived_canonicalization()
{
    CHECK_EVAL_FORMAT("[kg*m^2/s^2]", "1[J]");
    CHECK_EVAL_FORMAT("[Pa*m^3]", "1[J]");
    CHECK_EVAL_FORMAT("[C*V]", "1[J]");
    CHECK_EVAL_FORMAT("[N*m/s]", "1[W]");

    CHECK_EVAL_FORMAT("[C/s]", "1[A]");
    CHECK_EVAL_FORMAT("[A*s]", "1[C]");

    CHECK_EVAL_FORMAT("[J/s]", "1[W]");
    CHECK_EVAL_FORMAT("[kg*m^2/s^3]", "1[W]");
    CHECK_EVAL_FORMAT("[V*A]", "1[W]");

    CHECK_EVAL_FORMAT("[W/A]", "1[V]");
    CHECK_EVAL_FORMAT("[J/C]", "1[V]");
    CHECK_EVAL_FORMAT("[V/A]", u8"1[Ω]");
    CHECK_EVAL_FORMAT("[A/V]", "1[S]");
    CHECK_EVAL_FORMAT("[1/ohm]", "1[S]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("[1/Ω]"), "1[S]");

    CHECK_EVAL_FORMAT("[C/V]", "1[F]");
    CHECK_EVAL_FORMAT("[V*s]", "1[Wb]");
    CHECK_EVAL_FORMAT("[Wb/m^2]", "1[T]");
    CHECK_EVAL_FORMAT("[Wb/A]", "1[H]");
    CHECK_EVAL_FORMAT("[kg*m/s^2]", "1[N]");
    CHECK_EVAL_FORMAT("[N/m^2]", "1[Pa]");
    CHECK_EVAL_FORMAT("[cd*sr]", "1[lm]");
    CHECK_EVAL_FORMAT("[cd*sr*m^2]", u8"1[lm·m²]");
    CHECK_EVAL_FORMAT("[lm/m^2]", "1[lx]");
    CHECK_EVAL_FORMAT("[mol/s]", u8"1[s⁻¹·mol]");
}

void test_units_current_quotients_show_ampere()
{
    // A quotient of named units that is a current shows as A, with a
    // readable prefix, instead of the composed operand names.
    CHECK_EVAL_FORMAT(QString::fromUtf8("1 V / 1 Ω"), "1[A]");
    CHECK_EVAL_FORMAT("1 V / 1 ohm", "1[A]");
    CHECK_EVAL_FORMAT("1 W / 1 V", "1[A]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("12 V / 4 Ω"), "3[A]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("-6 V / 2 Ω"), "-3[A]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("0 V / 1 Ω"), "0[A]");
    CHECK_EVAL_FORMAT("1 W / 2 V", "500[mA]");
    CHECK_EVAL_FORMAT("1 kW / 1 V", "1[kA]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("0.000000001 V / 1 Ω"), "1[nA]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("1000000 V / 1 Ω"), "1[MA]");
    CHECK_EVAL_FORMAT("1 Wb / 1 H", "1[A]");
    CHECK_EVAL_FORMAT("1 V * 1 A / (1 V)", "1[A]");
    CHECK_DIV_BY_ZERO(QString::fromUtf8("1 V / 0 Ω"));

    // Prefixed operands and other current forms keep working.
    CHECK_EVAL_FORMAT(QString::fromUtf8("1 mV / 1 Ω"), "1[mA]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("1 V / 1 kΩ"), "1[mA]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("1 mV / 1 kΩ"), u8"1[µA]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("2 kΩ * 3 mA"), "6[V]");
    CHECK_EVAL_FORMAT("1 C / 1 s", "1[A]");

    // The result combines like an ampere literal in later operations.
    CHECK_EVAL_FORMAT(QString::fromUtf8("(1 V / 1 Ω) * 1 Ω"), "1[V]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("(1 V / 1 Ω) * 1 s"), "1[C]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("(1 V / 1 Ω) * 1 V"), "1[W]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("ohmsLawCurrent = 1 V / 1 Ω"), "1[A]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("ohmsLawCurrent * 1 Ω"), "1[V]");
    CHECK_EVAL_FORMAT("ohmsLawCurrent -> mA", "1000[mA]");
    eval->unsetVariable(QStringLiteral("ohmsLawCurrent"));

    // An explicit target still wins.
    CHECK_EVAL_FORMAT(QString::fromUtf8("1 V / 1 Ω -> mA"), "1000[mA]");

    // Quotients that are not a current keep their existing display.
    CHECK_EVAL_FORMAT("1 J / 1 N", "1[J / N]");
    CHECK_EVAL_FORMAT("1 W / 1 J", "1[W / J]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("1 J / 1 m^3"), u8"1[J / m³]");
    CHECK_EVAL_FORMAT("1 mol / 1 s", u8"1[s⁻¹·mol]");
    CHECK_EVAL_FORMAT("1 kWh / 1 h", "1[kW]");
    CHECK_EVAL_FORMAT("1 N * 1 m", u8"1[N·m]");
    CHECK_EVAL_FORMAT("1 W * 1 s", u8"1[W·s]");
    CHECK_EVAL_FORMAT("1 V * 1 A", "1[W]");
    CHECK_EVAL_FORMAT("23324 km / h", u8"6478.88888888888888888889[m·s⁻¹]");
    CHECK_EVAL_FORMAT("10 km / 20 min", u8"8.33333333333333333333[m·s⁻¹]");
}

void test_units_display_prefix_never_reaches_calculations()
{
    // numval and the rounding functions work in the unit the quantity keeps
    // for calculations. A prefix the formatter picks for display must not
    // change that unit, and the operand order must not matter.
    CHECK_EVAL("numval(2000 W)", "2000");
    CHECK_EVAL("numval(1 W * 2000)", "2000");
    CHECK_EVAL("numval(2000 * 1 W)", "2000");
    CHECK_EVAL("numval(2000 W * 1)", "2000");
    CHECK_EVAL("numval(1 * 2000 W)", "2000");
    CHECK_EVAL("numval(2000 W / 1)", "2000");
    CHECK_EVAL("numval(1 W / 0.0005)", "2000");
    CHECK_EVAL("numval(-2000 W)", "-2000");
    CHECK_EVAL("numval(0 W * 2000)", "0");
    CHECK_EVAL("numval(0.0005 W)", "0.0005");

    // A typed prefix and an explicit target are units for calculations.
    CHECK_EVAL("numval(2 kW)", "2");
    CHECK_EVAL("numval(0.0005 kW)", "0.0005");
    CHECK_EVAL("numval(2000 W -> kW)", "2");
    CHECK_EVAL("numval(2 kW -> W)", "2000");
    CHECK_EVAL("numval(round(1.5 kW))", "2");

    // Rounding works in watts and the display still picks kW.
    CHECK_EVAL("round(1234.5 W)", "1.235 kW");
    CHECK_EVAL("round(1 W * 1234.5)", "1.235 kW");
    CHECK_EVAL("numval(round(1234.5 W))", "1235");
    CHECK_EVAL("numval(roundeven(1234.5 W))", "1234");
    CHECK_EVAL("numval(ceil(1001 W))", "1001");
    CHECK_EVAL("numval(floor(1999 W))", "1999");
    CHECK_EVAL("numval(trunc(1999.9 W))", "1999");
    CHECK_EVAL("numval(round(-1234.5 W))", "-1235");
    CHECK_EVAL("numval(round(2000 W -> kW))", "2");

    // Display picks a readable prefix whatever the operand order.
    CHECK_EVAL_FORMAT("2000 W", "2[kW]");
    CHECK_EVAL_FORMAT("1 W * 2000", "2[kW]");
    CHECK_EVAL_FORMAT("2000 * 1 W", "2[kW]");
    CHECK_EVAL_FORMAT("2000 W / 1", "2[kW]");
    CHECK_EVAL_FORMAT("1 W / 0.0005", "2[kW]");
    CHECK_EVAL_FORMAT("0.0005 W", u8"500[µW]");
    CHECK_EVAL_FORMAT("-2000 W", "-2[kW]");
    CHECK_EVAL_FORMAT("0 W * 2000", "0[W]");
    CHECK_EVAL_FORMAT("2 kW", "2[kW]");
    CHECK_EVAL_FORMAT("0.0005 kW", "500[mW]");

    // An explicit target is shown as written, also after scalar steps.
    CHECK_EVAL_FORMAT("2000 W -> W", "2000[W]");
    CHECK_EVAL_FORMAT("(2000 W -> W) * 1", "2000[W]");
    CHECK_EVAL_FORMAT("2 * (2000 W -> W)", "4000[W]");
    CHECK_EVAL_FORMAT("round(2000.4 W -> W)", "2000[W]");
    CHECK_EVAL_FORMAT("0.5 kW -> W", "500[W]");

    // Semantic quotients no longer depend on the size of the value.
    CHECK_EVAL_FORMAT("1 W / 1 Hz", "1[J]");
    CHECK_EVAL_FORMAT("2000 W / 1 Hz", "2[kJ]");
    CHECK_EVAL("numval(2000 W / 1 Hz)", "2000");
    CHECK_EVAL_FORMAT("2000 W * 1 s", u8"2000[W·s]");

    // Angle composites keep the coherent unit, not a display prefix.
    CHECK_EVAL("numval(2 [deg] * 2000 [N])", "69.81317007977318307695");
    CHECK_EVAL("numval(2000 [N] * 2 [deg])", "69.81317007977318307695");

    // Variables keep the unit for calculations.
    CHECK_EVAL_FORMAT("displayPrefixPower = 2000 W", "2[kW]");
    CHECK_EVAL("numval(displayPrefixPower)", "2000");
    CHECK_EVAL("numval(round(displayPrefixPower / 3))", "667");
    CHECK_EVAL_FORMAT("displayPrefixPower * 1", "2[kW]");
    eval->unsetVariable(QStringLiteral("displayPrefixPower"));

    // Prefix scaling comes before every decimal notation; hex never scales.
    const auto checkNotation = [](const char* expression, char notation, const char* expected) {
        ++eval_total_tests;
        eval->setExpression(QString::fromUtf8(expression));
        const Quantity value = eval->evalUpdateAns();
        QString result = eval->error().isEmpty()
            ? NumberFormatter::format(value, notation) : eval->error();
        result.replace(QString::fromUtf8("−"), "-");
        if (result != QString::fromUtf8(expected)) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << expression << " (" << notation << ")\t[NEW]" << endl
                 << "\tResult   : " << qPrintable(result) << endl
                 << "\tExpected : " << expected << endl;
        }
    };
    checkNotation("2000 W", 'e', "2e0[kW]");
    checkNotation("2000 W", 'n', "2e0[kW]");
    checkNotation("2000 W", 'f', "2[kW]");
    checkNotation("2000 W", 'h', "0x7D0[W]");
    checkNotation("1 W * 2000", 'e', "2e0[kW]");
    checkNotation("2000 W -> W", 'n', "2e3[W]");

    // Sessions keep the mark of an explicit target. Older sessions have no
    // mark, so their stored unit is shown as stored.
    const auto roundTrip = [](const char* expression, bool dropMark, const char* expected) {
        ++eval_total_tests;
        eval->setExpression(QString::fromUtf8(expression));
        QJsonObject json;
        eval->evalUpdateAns().serialize(json);
        if (dropMark) {
            // Older files have none of these keys.
            for (const char* key : {"unit_explicit", "unit_origin", "typed_unit", "typed_unit_state"})
                json.remove(QLatin1String(key));
        }
        QString result = NumberFormatter::format(Quantity::deSerialize(json));
        if (result != QString::fromUtf8(expected)) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << expression << " (session)\t[NEW]" << endl
                 << "\tResult   : " << qPrintable(result) << endl
                 << "\tExpected : " << expected << endl;
        }
    };
    roundTrip("2000 W", false, "2[kW]");
    roundTrip("2000 W -> W", false, "2000[W]");
    roundTrip("1 W * 2000", true, "2000[W]");
    roundTrip("2000 W -> W", true, "2000[W]");
}

void test_units_typed_units_and_coarsest_sums()
{
    // A typed unit is the unit for later calculations. The display picks a
    // readable form: typed engineering prefixes give way when the value is
    // out of range, typed c, d, da and h never do.
    CHECK_EVAL_FORMAT("0.5 km", "500[m]");
    CHECK_EVAL_FORMAT("2000 mA", "2[A]");
    CHECK_EVAL_FORMAT("2500 mA", "2.5[A]");
    CHECK_EVAL_FORMAT("1.3 km", "1.3[km]");
    CHECK_EVAL_FORMAT("1 cm", "1[cm]");
    CHECK_EVAL_FORMAT("250 cm", "250[cm]");
    CHECK_EVAL_FORMAT("1013.25 hPa", "1013.25[hPa]");
    CHECK_EVAL_FORMAT("0.00002 km", "20[mm]");
    CHECK_EVAL("numval(0.5 km)", "0.5");
    CHECK_EVAL("numval(2000 mA)", "2000");
    CHECK_EVAL("numval(250 cm)", "250");
    CHECK_EVAL("numval(floor(250 cm))", "250");
    CHECK_EVAL("numval(round(123.45 cm; 1))", "123.5");
    CHECK_EVAL("numval(ceil(123.1 cm))", "124");
    CHECK_EVAL("numval(-0.5 km)", "-0.5");
    CHECK_EVAL_FORMAT("-0.5 km", "-500[m]");
    CHECK_EVAL_FORMAT("0 km", "0[km]");

    // Typed named units keep their identity.
    CHECK_EVAL_FORMAT("1 Gy", "1[Gy]");
    CHECK_EVAL_FORMAT("1 Sv", "1[Sv]");
    CHECK_EVAL_FORMAT("1 Bq", "1[Bq]");
    CHECK_EVAL_FORMAT("1 Hz", "1[Hz]");
    CHECK_EVAL_FORMAT("1 kat", "1[kat]");
    CHECK_EVAL_FORMAT("1 kat * 2", "2[kat]");
    CHECK_EVAL_FORMAT("1 min", "1[min]");
    CHECK_EVAL("numval(1 Gy)", "1");
    CHECK_EVAL("numval(90 min)", "90");

    // Scalar steps and variables keep the typed unit.
    CHECK_EVAL_FORMAT("100 cm * 100", "10000[cm]");
    CHECK_EVAL_FORMAT("100 * 100 cm", "10000[cm]");
    CHECK_EVAL_FORMAT("typedLength = 0.5 km", "500[m]");
    CHECK_EVAL("numval(typedLength * 2)", "1");
    CHECK_EVAL_FORMAT("typedLength * 2", "1[km]");
    CHECK_EVAL("numval(round(typedLength))", "1");
    eval->unsetVariable(QStringLiteral("typedLength"));

    // Semantic products ignore prefixes and keep their scale.
    CHECK_EVAL_FORMAT("2 kW * 3 ms", u8"6[W·s]");
    CHECK_EVAL_FORMAT("2 kΩ * 3 mA", "6[V]");
    CHECK_EVAL_FORMAT("2 mC * 3 kV", "6[J]");
    CHECK_EVAL_FORMAT("2 kcd * 3 sr", "6[klm]");
    CHECK_EVAL_FORMAT("2 kN * 3 cm", u8"60[N·m]");
    CHECK_EVAL("numval(2 kΩ * 3 mA)", "6");
    CHECK_EVAL("numval(2 kcd * 3 sr)", "6000");

    // New composites keep their SI form; typed units do not change that.
    CHECK_EVAL_FORMAT("23324 km / h", u8"6478.88888888888888888889[m·s⁻¹]");
    CHECK_EVAL_FORMAT("10 km / 20 min", u8"8.33333333333333333333[m·s⁻¹]");
    CHECK_EVAL("numval(10 km / 20 min)", "8.33333333333333333333");
    CHECK_EVAL_FORMAT("(2000 W -> W) / (1 V)", "2[kA]");

    // A sum uses the coarsest unit of its operands, whatever the size of the
    // result. An operand without a unit counts as its SI unit.
    CHECK_EVAL("numval(1 km + 300 m)", "1.3");
    CHECK_EVAL("numval(0.001 km + 300 m)", "0.301");
    CHECK_EVAL("numval(300 m + 0.001 km)", "0.301");
    CHECK_EVAL("numval(0.002 kg + 0 kg)", "0.002");
    CHECK_EVAL_FORMAT("0.001 km + 300 m", "301[m]");
    CHECK_EVAL_FORMAT("round(1 km + 300 m)", "1[km]");
    CHECK_EVAL_FORMAT("round(0.001 km + 300 m)", "0[km]");
    CHECK_EVAL_FORMAT("ceil(0.001 km + 300 m)", "1[km]");
    CHECK_EVAL_FORMAT("floor(0.001 km + 300 m)", "0[km]");
    CHECK_EVAL("numval(round(0.0001 s + 0.89999 ms))", "0");
    CHECK_EVAL_FORMAT("round((0.001 km + 300 m) -> m)", "301[m]");
    CHECK_EVAL("numval(1 km - 300 m)", "0.7");
    CHECK_EVAL("numval(300 m - 1 km)", "-0.7");
    CHECK_EVAL_FORMAT("1 km - 1000 m", "0[km]");
    CHECK_EVAL_FORMAT("1000 m - 1 km", "0[km]");
    CHECK_EVAL("numval(0 km + 300 m)", "0.3");
    CHECK_EVAL("numval(300 m + 0 km)", "0.3");
    CHECK_EVAL_FORMAT("0 km + 0 m", "0[km]");
    CHECK_EVAL_FORMAT("2 kW + 3000 W", "5[kW]");
    CHECK_EVAL_FORMAT("20 °C + 5 K", u8"25[°C]");

    // Time follows the same rule.
    CHECK_EVAL_FORMAT("30 min + 45 min", "75[min]");
    CHECK_EVAL("numval(30 min + 45 min)", "75");
    CHECK_EVAL("numval(0.5 h + 20 min)", "0.83333333333333333333");
    CHECK_EVAL("numval(20 min + 0.5 h)", "0.83333333333333333333");
    CHECK_EVAL("numval(30 s + 45 s)", "75");
    CHECK_EVAL_FORMAT("round(0.5 h + 20 min)", "1[h]");
    CHECK_EVAL_FORMAT("floor(0.5 h + 20 min)", "0[h]");
    CHECK_EVAL_FORMAT("ceil(30 min + 45 min)", "75[min]");
    CHECK_EVAL("numval(45 min - 30 min)", "15");
    CHECK_EVAL("numval(30 min - 45 min)", "-15");
    CHECK_EVAL("numval(0 min + 30 s)", "0.5");
    CHECK_EVAL("numval(30 s + 0 min)", "0.5");

    // The explicit mark follows the chosen unit and needs every argument.
    CHECK_EVAL_FORMAT("(1 km -> m) + 1 km", "2[km]");
    CHECK_EVAL_FORMAT("hypot((3 km -> m); (4 km -> m))", "5000[m]");
    CHECK_EVAL_FORMAT("hypot((3 km -> m); 4 km)", "5[km]");
    CHECK_EVAL("numval(hypot(3 km; 4 km))", "5");

    // A session keeps a typed prefix.
    ++eval_total_tests;
    eval->setExpression(QStringLiteral("0.5 km"));
    QJsonObject json;
    eval->evalUpdateAns().serialize(json);
    const Quantity reloaded = Quantity::deSerialize(json);
    if (reloaded.unitName() != QStringLiteral("km")
        || NumberFormatter::format(reloaded) != QStringLiteral("500[m]"))
    {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\t0.5 km (session)\t[NEW]" << endl
             << "\tUnit   : " << qPrintable(reloaded.unitName()) << endl
             << "\tResult : " << qPrintable(NumberFormatter::format(reloaded)) << endl;
    }
}

void test_units_powers_keep_units()
{
    // A whole power of a built-in unit keeps that unit for calculations.
    CHECK_EVAL("numval((2 km)^2)", "4");
    CHECK_EVAL("numval((2 cm)^2)", "4");
    CHECK_EVAL("numval((2 mA)^2)", "4");
    CHECK_EVAL("numval((2 ft)^2)", "4");
    CHECK_EVAL("numval((2 km)^-1)", "0.5");
    CHECK_EVAL("numval((2 km)^(-2))", "0.25");
    CHECK_EVAL("numval((2 cm)^(-2))", "0.25");
    CHECK_EVAL_FORMAT("(2 km)^(-2)", u8"0.25[km⁻²]");
    CHECK_EVAL("numval((2 km)^0)", "1");
    CHECK_EVAL_FORMAT("(2 km)^0", "1");
    CHECK_EVAL("numval(sqrt(4 km²))", "2");
    CHECK_EVAL("numval(sqrt(4 cm²))", "2");
    CHECK_EVAL("numval(cbrt(8 km^3))", "2");
    CHECK_EVAL("numval(root(4; 16 km^4))", "2");
    CHECK_EVAL("numval(4 km²)", "4");
    CHECK_EVAL_FORMAT("(2 km)^2", u8"4[km²]");
    CHECK_EVAL_FORMAT("sqrt(4 km²)", "2[km]");
    CHECK_EVAL_FORMAT("(2 km)^-1", u8"0.5[km⁻¹]");

    // Other powers, and combinations with other units, use SI units.
    CHECK_EVAL_FORMAT("(1 km)^0.5", u8"31.62277660168379331999[m^(1/2)]");
    CHECK_EVAL("numval((2 km)^2 * 1 m)", "4000000");
    CHECK_EVAL_FORMAT("(3 m)^2", u8"9[m²]");
    CHECK_EVAL_FORMAT("sqrt(4 m^2)", "2[m]");

    // A prefix on m² or m³ scales by its power, so the display never picks
    // one linearly (this showed 3 Mm² before).
    CHECK_EVAL_FORMAT("(1 km -> m)^2", u8"1[km²]");
    CHECK_EVAL_FORMAT("(1000 m -> m)^3", u8"1000000000[m³]");
    CHECK_EVAL("numval(3 * (1000000 m^2 -> m^2))", "3000000");
    CHECK_EVAL_FORMAT("3 * (1000000 m^2 -> m^2)", u8"3000000[(m²)]");
    CHECK_EVAL_FORMAT("1000000 [square_metre]", u8"1[km²]");

    // A power makes a new unit, so it drops the explicit mark; different
    // explicit targets in hypot give no common unit.
    CHECK_EVAL("numval((1 km -> m)^2)", "1000000");
    CHECK_EVAL_FORMAT("hypot((3 km -> m); (4 km -> km))", "5[km]");
    CHECK_EVAL("numval(hypot((3 km -> m); (4 km -> km)))", "5000");
    CHECK_EVAL_FORMAT("hypot((3 km -> m); (4000 m -> m))", "5000[m]");
    CHECK_EVAL_FORMAT("hypot((3 km -> m); (4 km -> metre))", "5000[m]");
    CHECK_EVAL_FORMAT("hypot((3 km -> km); (4 km -> kilometre))", "5[km]");
    CHECK_EVAL_FORMAT("(2000 W -> W) * 1 s", u8"2000[W·s]");

    // Formatting works on a copy: it never changes the stored quantity.
    ++eval_total_tests;
    eval->setExpression(QStringLiteral("2000 W"));
    const Quantity power = eval->evalUpdateAns();
    const QString first = NumberFormatter::format(power);
    const QString second = NumberFormatter::format(power);
    const QString scientific = NumberFormatter::format(power, 'e');
    if (first != second || first != QStringLiteral("2[kW]") || scientific != QStringLiteral("2e0[kW]")
        || power.unitName() != QStringLiteral("watt") || power.unit() != CNumber(1)
        || power.numericValue() != CNumber(2000))
    {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tformatting changed the quantity\t[NEW]" << endl
             << "\tFormats : " << qPrintable(first) << " / " << qPrintable(second)
             << " / " << qPrintable(scientific) << endl
             << "\tUnit    : " << qPrintable(power.unitName()) << endl;
    }
}

// The unit that a calculation was typed in. It is kept for display only, so
// these checks read the stored factors and their normalized form directly.
static QString typedUnitSummary(const Quantity& q)
{
    switch (q.typedUnitState()) {
    case TypedUnitState::Absent:
        return QStringLiteral("absent");
    case TypedUnitState::Discarded:
        return QStringLiteral("discarded");
    case TypedUnitState::Unsupported:
        return QStringLiteral("unsupported");
    case TypedUnitState::Present:
        break;
    }
    const UnitFactorList factors = q.typedUnit()->factors();
    return QStringLiteral("[") + TypedUnits::text(factors) + QStringLiteral("] -> [")
        + TypedUnits::text(TypedUnits::normalized(factors)) + QStringLiteral("]");
}

void test_units_typed_units()
{
    const auto check = [](int line, const char* expression, const char* expected) {
        ++eval_total_tests;
        eval->setExpression(eval->autoFix(QString::fromUtf8(expression)));
        const Quantity value = eval->evalUpdateAns();
        const QString result = eval->error().isEmpty() ? typedUnitSummary(value) : eval->error();
        if (result != QString::fromUtf8(expected)) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << line << "]\t" << expression << " (typed unit)\t[NEW]" << endl
                 << "\tResult   : " << qPrintable(result) << endl
                 << "\tExpected : " << expected << endl;
        }
    };
    const auto checkTrue = [](int line, bool condition, const char* what) {
        ++eval_total_tests;
        if (!condition) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << line << "]\t" << what << "\t[NEW]" << endl;
        }
    };

    // The review matrix.
    check(__LINE__, "23324 km / h", u8"[km·h⁻¹] -> [km·h⁻¹]");
    check(__LINE__, "23324 km / 3 h", u8"[km·h⁻¹] -> [km·h⁻¹]");
    check(__LINE__, "10 km / 20 min", u8"[km·min⁻¹] -> [km·min⁻¹]");
    check(__LINE__, "100 km / 8 L", u8"[km·L⁻¹] -> [km·L⁻¹]");
    check(__LINE__, "2 km * 3 m", u8"[km·m] -> [km·m]");
    check(__LINE__, "2 h * 3 min", u8"[h·min] -> [h·min]");
    check(__LINE__, "60 km / h * 30 min", u8"[km·h⁻¹·min] -> [km]");
    check(__LINE__, "1 km / 1 m", u8"[km·m⁻¹] -> []");
    check(__LINE__, "1 mi / 1 h", u8"[mi·h⁻¹] -> [mi·h⁻¹]");
    check(__LINE__, "1 km + 300 m", "[km] -> [km]");
    check(__LINE__, "300 m + 1 km", "[km] -> [km]");
    check(__LINE__, "(2 km)^2", u8"[km²] -> [km²]");
    check(__LINE__, "sqrt(4 km²)", "[km] -> [km]");
    check(__LINE__, "1 km^(0.5)", "unsupported");
    check(__LINE__, "2 kΩ * 3 mA", "[V] -> [V]");
    check(__LINE__, "1 mV / 1 Ω", "[A] -> [A]");
    check(__LINE__, "2 N * 3 m", u8"[N·m] -> [N·m]");
    check(__LINE__, "2 W * 3 s", u8"[W·s] -> [W·s]");
    check(__LINE__, "2 Ω * 3 s", u8"[Ω·s] -> [Ω·s]");
    check(__LINE__, "2 mol / 1 s", u8"[mol·s⁻¹] -> [mol·s⁻¹]");
    check(__LINE__, "20 °C + 5 K", "unsupported");

    // Cancellation does not depend on the order or grouping of the factors:
    // the same unit with the closest prefix cancels first.
    check(__LINE__, "1 km * 1 m / 1 cm", u8"[km·m·cm⁻¹] -> [km]");
    check(__LINE__, "1 m * 1 km / 1 cm", u8"[m·km·cm⁻¹] -> [km]");
    check(__LINE__, "1 km / 1 cm * 1 m", u8"[km·cm⁻¹·m] -> [km]");
    check(__LINE__, "1 km * (1 m / 1 cm)", u8"[km·m·cm⁻¹] -> [km]");
    check(__LINE__, "1 / (1 cm) * 1 km * 1 m", u8"[cm⁻¹·km·m] -> [km]");
    check(__LINE__, "1 km * 1 m / 1 mm", u8"[km·m·mm⁻¹] -> [km]");
    check(__LINE__, "1 km * 1 mm / 1 m", u8"[km·mm·m⁻¹] -> [km]");
    check(__LINE__, "1 km² / 1 km", "[km] -> [km]");
    check(__LINE__, "1 h / 1 min", u8"[h·min⁻¹] -> []");

    // Registered units are split only to cancel, never to pick a unit.
    check(__LINE__, "36 kph", "[kph] -> [kph]");
    check(__LINE__, "36 kph * 2 h", u8"[kph·h] -> [km]");
    check(__LINE__, "3 mph * 2 h", u8"[mph·h] -> [mi]");
    check(__LINE__, "2 kn * 1 h", u8"[kn·h] -> [nmi]");
    check(__LINE__, "5 kWh / 1 kW", u8"[kWh·kW⁻¹] -> [h]");
    check(__LINE__, "2 kph / 1 km", u8"[kph·km⁻¹] -> [h⁻¹]");
    check(__LINE__, "36 [km/h]", u8"[km·h⁻¹] -> [km·h⁻¹]");

    // Approved simplifications become the typed unit, so later steps build
    // on them. A named unit that is already typed, as in km·m/cm, does not.
    check(__LINE__, "5 V / 2 Ω", "[A] -> [A]");
    check(__LINE__, "6 W / 2 V", "[A] -> [A]");
    check(__LINE__, "2 kN * 3 m", u8"[N·m] -> [N·m]");
    check(__LINE__, "(5 V / 2 Ω) * 1 h", "[Ah] -> [Ah]");
    check(__LINE__, "5 J / 2 s", "[W] -> [W]");
    check(__LINE__, "2 kg * 3 m / 1 s^2", "[N] -> [N]");

    // Plain numbers and dimensionless units change nothing; angles, affine
    // temperatures and user units are never typed units.
    check(__LINE__, "2 * 3", "absent");
    check(__LINE__, "5 minute", "[min] -> [min]");
    check(__LINE__, "50 % * 2 km", "[km] -> [km]");
    check(__LINE__, "30 ° * 2", "unsupported");
    check(__LINE__, "30 ° * 2 km", "unsupported");
    check(__LINE__, "20 °C + 5 K", "unsupported");
    // The definition shows its own typed value; uses of the unit do not.
    check(__LINE__, "[typedfoo] = 3 m", "[m] -> [m]");
    check(__LINE__, "2 typedfoo", "unsupported");
    check(__LINE__, "2 typedfoo * 1 km", "unsupported");
    eval->unsetUserUnit(QStringLiteral("typedfoo"));

    // Functions: copies keep the typed unit, powers multiply exponents,
    // rounding copies it, and hypot keeps it only when every argument has
    // the same one with the same prefixes.
    check(__LINE__, "abs(-3 km)", "[km] -> [km]");
    check(__LINE__, "-(3 km)", "[km] -> [km]");
    check(__LINE__, "round(1.26 km; 1)", "[km] -> [km]");
    check(__LINE__, "floor(1.26 km)", "[km] -> [km]");
    check(__LINE__, "1 mi + 1 km", "[mi] -> [mi]");
    check(__LINE__, "hypot(3 km; 4 km)", "[km] -> [km]");
    check(__LINE__, "hypot(3 km; 4000 m)", "unsupported");
    check(__LINE__, "cbrt(8 km^3)", "[km] -> [km]");
    check(__LINE__, "root(4; 16 km^4)", "[km] -> [km]");
    check(__LINE__, "(2 km/h)^-1", u8"[km⁻¹·h] -> [km⁻¹·h]");
    check(__LINE__, "(2 km)^0", "absent");
    check(__LINE__, "x_typed = 3 km", "[km] -> [km]");
    check(__LINE__, "x_typed * 2 h", u8"[km·h] -> [km·h]");
    eval->unsetVariable(QStringLiteral("x_typed"));

    // A conversion target replaces the typed unit, so later steps build on it.
    check(__LINE__, "2000 W -> W", "[W] -> [W]");
    check(__LINE__, "(1 km -> m)^2", u8"[m²] -> [m²]");
    check(__LINE__, "(36 km/h -> m/s) * 2 h", u8"[m·s⁻¹·h] -> [m]");

    // Limits apply after cancellation. Past them the typed unit is dropped,
    // and later steps never rebuild a part of it.
    check(__LINE__, "2 km * 3 km * 4 km * 5 h * 6 L", u8"[km³·h·L] -> [km³·h·L]");
    check(__LINE__, "1 km * 1 m * 1 mi * 1 ft / 1 cm", u8"[km·mi·ft] -> [km·mi·ft]");
    check(__LINE__, "1 km^9", u8"[km⁹] -> [km⁹]");
    check(__LINE__, "1 km^10", "discarded");
    check(__LINE__, "(1 km^10) / (1 km)", "discarded");
    check(__LINE__, "(2 km * 3 m * 4 L * 5 h * 6 mol) / (1 mol)", "discarded");
    check(__LINE__, "(1 km * 1 mi * 1 ft * 1 in * 1 yd) * 2", "discarded");
    check(__LINE__, "(1 km * 1 mi * 1 ft * 1 in * 1 yd) -> m^5", u8"[m⁵] -> [m⁵]");

    // A dimension changed by code drops the typed unit: unsupported, or
    // absent for a plain number.
    {
        eval->setExpression(QStringLiteral("3 km"));
        Quantity value = eval->evalUpdateAns();
        Quantity changed(value);
        changed.modifyDimension(UnitQuantity::Time, Rational(1));
        checkTrue(__LINE__, changed.typedUnitState() == TypedUnitState::Unsupported,
                  "a new dimension drops the typed unit");
        Quantity cleared(value);
        cleared.clearDimension();
        checkTrue(__LINE__, cleared.typedUnitState() == TypedUnitState::Absent,
                  "a plain number has no typed unit");
        Quantity same(value);
        same.copyDimension(value);
        checkTrue(__LINE__, same.typedUnitState() == TypedUnitState::Present,
                  "the same dimension keeps the typed unit");
    }

    // Copies share one block; moves take it; the count goes back down.
    {
        eval->setExpression(QStringLiteral("2 km * 3 h"));
        const Quantity original = eval->evalUpdateAns();
        const UnitProvenance* block = original.typedUnit();
        checkTrue(__LINE__, block != nullptr, "a product has a typed unit");
        if (block) {
            const int baseline = block->ref.loadRelaxed();
            {
                Quantity copy(original);
                Quantity assigned;
                assigned = copy;
                checkTrue(__LINE__, copy.typedUnit() == block && assigned.typedUnit() == block,
                          "copies share the typed unit");
                checkTrue(__LINE__, block->ref.loadRelaxed() == baseline + 2, "copies count once each");
                Quantity moved(std::move(copy));
                checkTrue(__LINE__, moved.typedUnit() == block
                              && copy.typedUnitState() == TypedUnitState::Absent,
                          "a move takes the typed unit");
                Quantity moveAssigned;
                moveAssigned = std::move(assigned);
                checkTrue(__LINE__, moveAssigned.typedUnit() == block
                              && assigned.typedUnitState() == TypedUnitState::Absent,
                          "a move assignment takes the typed unit");
                checkTrue(__LINE__, block->ref.loadRelaxed() == baseline + 2, "moves do not count");
                Quantity scaled = moved * Quantity(CNumber(2));
                checkTrue(__LINE__, scaled.typedUnit() == block, "a plain number shares the typed unit");
            }
            checkTrue(__LINE__, block->ref.loadRelaxed() == baseline, "copies release the typed unit");

        }

        // The typed unit is shared through an atomic count and never changes,
        // so threads may hold it at once. (Numbers themselves are not copied
        // across threads, so only the shared block is used here.)
        UnitFactorList factors;
        factors.append({UnitId::Metre, PrefixId::Kilo, 1});
        factors.append({UnitId::Hour, PrefixId::Unknown, -1});
        const QExplicitlySharedDataPointer<const UnitProvenance> shared(UnitProvenance::create(factors));
        std::vector<std::thread> threads;
        for (int t = 0; t < 4; ++t) {
            threads.emplace_back([&shared] {
                for (int i = 0; i < 50000; ++i) {
                    QExplicitlySharedDataPointer<const UnitProvenance> copy(shared);
                    QExplicitlySharedDataPointer<const UnitProvenance> other;
                    other = copy;
                }
            });
        }
        for (std::thread& thread : threads)
            thread.join();
        checkTrue(__LINE__, shared->ref.loadRelaxed() == 1, "threads release the typed unit");
        checkTrue(__LINE__, shared->size() == 2 && shared->at(1).unit == UnitId::Hour,
                  "threads leave the typed unit as it was");
    }

    // The typed unit and the unit for calculations do not depend on the
    // prefix setting: the saved state is the same with it on and off, also
    // for numval and for a later step.
    for (const char* expression : {"23324 km / h", "2 km * 3 m", "60 km / h * 30 min", "1 mi / 1 h",
                                   "1 km + 300 m", "sqrt(4 km²)", "2 kΩ * 3 mA", "1 mV / 1 Ω",
                                   "2 N * 3 m", "20 °C + 5 K", "2000 W -> W", "2000 W",
                                   "36 kph * 2 h", "1 km^10", "round(1.26 km; 1)"}) {
        QString saved[2];
        QString numval[2];
        QString later[2];
        for (const bool scaling : {true, false}) {
            setRuntimeAutoScaleUnitPrefixes(scaling);
            eval->setExpression(eval->autoFix(QString::fromUtf8(expression)));
            QJsonObject json;
            eval->evalUpdateAns().serialize(json);
            saved[scaling] = QString::fromUtf8(QJsonDocument(json).toJson(QJsonDocument::Compact));
            eval->setExpression(QStringLiteral("numval(ans)"));
            numval[scaling] = NumberFormatter::format(eval->evalNoAssign());
            eval->setExpression(QStringLiteral("ans * 2 h"));
            QJsonObject laterJson;
            eval->evalNoAssign().serialize(laterJson);
            later[scaling] = QString::fromUtf8(QJsonDocument(laterJson).toJson(QJsonDocument::Compact));
        }
        setRuntimeAutoScaleUnitPrefixes(true);
        ++eval_total_tests;
        if (saved[0] != saved[1] || numval[0] != numval[1] || later[0] != later[1]) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << expression
                 << " (state depends on the prefix setting)\t[NEW]" << endl
                 << "\tOn  : " << qPrintable(saved[1]) << endl
                 << "\tOff : " << qPrintable(saved[0]) << endl;
        }
    }
}

// The Result units setting: SI shows the unit used for calculations (the
// same as before the setting), As typed and Both show the unit as typed.
// Both adds an SI line, which the result line tests check.
void test_units_result_units_modes()
{
    const auto format = [](const char* expression, char mode, bool scaling, char notation,
                           bool* approximate = nullptr) {
        setRuntimeResultUnits(mode);
        setRuntimeAutoScaleUnitPrefixes(scaling);
        eval->setExpression(eval->autoFix(QString::fromUtf8(expression)));
        const Quantity value = eval->evalUpdateAns();
        QString result;
        if (!eval->error().isEmpty()) {
            result = eval->error();
        } else {
            NumberFormatter::ResultInfo info;
            result = notation ? NumberFormatter::format(value, notation, -1, false, 0, &info)
                              : NumberFormatter::format(value, 'g', -1, false, 0, &info);
            if (approximate)
                *approximate = info.approximate;
        }
        setRuntimeResultUnits(Settings::ResultUnitsSi);
        setRuntimeAutoScaleUnitPrefixes(true);
        result.replace(QString::fromUtf8("−"), "-");
        return result;
    };
    const auto check = [&](int line, const char* expression, char mode, bool scaling,
                           char notation, const char* expected) {
        ++eval_total_tests;
        const QString result = format(expression, mode, scaling, notation);
        if (result != QString::fromUtf8(expected)) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << line << "]\t" << expression << " (" << mode << ", "
                 << (scaling ? "scaling" : "no scaling") << ")\t[NEW]" << endl
                 << "\tResult   : " << qPrintable(result) << endl
                 << "\tExpected : " << expected << endl;
        }
    };
    // Expected results in SI and As typed, with prefix scaling on and off.
    // Both shows the As typed result first.
    struct Row {
        const char* expression;
        const char* siOn;
        const char* typedOn;
        const char* siOff;
        const char* typedOff;
    };
    const Row matrix[] = {
        {"23324 km / h", u8"6478.88888888888888888889[m·s⁻¹]", u8"23324[km·h⁻¹]",
         u8"6478.88888888888888888889[m·s⁻¹]", u8"23324[km·h⁻¹]"},
        {"23324 km / 3 h", u8"2159.62962962962962962963[m·s⁻¹]", u8"7774.66666666666666666667[km·h⁻¹]",
         u8"2159.62962962962962962963[m·s⁻¹]", u8"7774.66666666666666666667[km·h⁻¹]"},
        {"10 km / 20 min", u8"8.33333333333333333333[m·s⁻¹]", u8"0.5[km·min⁻¹]",
         u8"8.33333333333333333333[m·s⁻¹]", u8"0.5[km·min⁻¹]"},
        {"100 km / 8 L", u8"12500000[m⁻²]", u8"12.5[km·L⁻¹]", u8"12500000[m⁻²]", u8"12.5[km·L⁻¹]"},
        {"2 km * 3 m", u8"6000[m²]", u8"6[km·m]", u8"6000[m²]", u8"6[km·m]"},
        {"2 h * 3 min", u8"1296000[s²]", u8"6[h·min]", u8"1296000[s²]", u8"6[h·min]"},
        {"60 km / h * 30 min", "30[km]", "30[km]", "30000[m]", "30[km]"},
        {"1 km / 1 m", "1000", "1000", "1000", "1000"},
        {"1 mi / 1 h", "1[mph]", u8"1[mi·h⁻¹]", "1[mph]", u8"1[mi·h⁻¹]"},
        {"1 km + 300 m", "1.3[km]", "1.3[km]", "1.3[km]", "1.3[km]"},
        {"(2 km)^2", u8"4[km²]", u8"4[km²]", u8"4[km²]", u8"4[km²]"},
        {"sqrt(4 km²)", "2[km]", "2[km]", "2[km]", "2[km]"},
        {"1 km^(0.5)", "31.62277660168379331999[m^(1/2)]", "31.62277660168379331999[m^(1/2)]",
         "31.62277660168379331999[m^(1/2)]", "31.62277660168379331999[m^(1/2)]"},
        {"2 kΩ * 3 mA", "6[V]", "6[V]", "6[V]", "6[V]"},
        {"1 mV / 1 Ω", "1[mA]", "1[mA]", "0.001[A]", "0.001[A]"},
        {"2 N * 3 m", u8"6[N·m]", u8"6[N·m]", u8"6[N·m]", u8"6[N·m]"},
        {"2 W * 3 s", u8"6[W·s]", u8"6[W·s]", u8"6[W·s]", u8"6[W·s]"},
        {"2 Ω * 3 s", u8"6[Ω·s]", u8"6[Ω·s]", u8"6[Ω·s]", u8"6[Ω·s]"},
        {"2 mol / 1 s", u8"2[s⁻¹·mol]", u8"2[s⁻¹·mol]", u8"2[s⁻¹·mol]", u8"2[s⁻¹·mol]"},
        {"20 °C + 5 K", u8"25[°C]", u8"25[°C]", u8"25[°C]", u8"25[°C]"},
    };
    for (const Row& row : matrix) {
        check(__LINE__, row.expression, Settings::ResultUnitsSi, true, 0, row.siOn);
        check(__LINE__, row.expression, Settings::ResultUnitsTyped, true, 0, row.typedOn);
        check(__LINE__, row.expression, Settings::ResultUnitsBoth, true, 0, row.typedOn);
        check(__LINE__, row.expression, Settings::ResultUnitsSi, false, 0, row.siOff);
        check(__LINE__, row.expression, Settings::ResultUnitsTyped, false, 0, row.typedOff);
        check(__LINE__, row.expression, Settings::ResultUnitsBoth, false, 0, row.typedOff);
    }

    const char typed = Settings::ResultUnitsTyped;
    // A unit typed only as unprefixed SI units shows as in SI mode, with its
    // named units, readable prefixes and litres.
    check(__LINE__, "0.1 [m]", typed, true, 0, "100[mm]");
    check(__LINE__, "0.002 kg", typed, true, 0, "2[g]");
    check(__LINE__, "0.002 m^3", typed, true, 0, "2[L]");
    check(__LINE__, "1 [J] / 1 [W]", typed, true, 0, "1[s]");
    // Results made only of SI units take the named unit that SI shows.
    check(__LINE__, "6 [mJ] / 2 [W]", typed, true, 0, "3[ms]");
    check(__LINE__, "2[kPa] * 3[cm^3]", typed, true, 0, "6[mJ]");
    check(__LINE__, "299792458 [m/s] / 10 [MHz]", typed, true, 0, "29.9792458[m]");
    // A unit that a function picks on purpose wins in every mode.
    check(__LINE__, "molarity(3[mmol];2[mL])", typed, true, 0, "1.5[mol/L]");
    // Other typed units are shown as typed, and cancel when they can.
    check(__LINE__, "2 [W*h] / 4 [W]", typed, true, 0, "0.5[h]");
    check(__LINE__, "36 kph * 2 h", typed, true, 0, "72[km]");
    check(__LINE__, "5 kWh / 1 kW", typed, true, 0, "5[h]");
    check(__LINE__, "5 minute", typed, true, 0, "5[min]");
    check(__LINE__, "(5 V / 2 Ω) * 1 h", typed, true, 0, "2.5[Ah]");
    check(__LINE__, "1 km / (1 h * 1 kg)", typed, true, 0, u8"1[km·h⁻¹·kg⁻¹]");
    // Explicit targets are shown as written in every mode.
    check(__LINE__, "2000 W -> W", typed, true, 0, "2000[W]");
    check(__LINE__, "2 km -> m", typed, true, 0, "2000[m]");
    check(__LINE__, "36 km/h -> m/s", typed, true, 0, u8"10[m·s⁻¹]");
    // Discarded or unsupported typed units fall back to the SI form.
    check(__LINE__, "1 km^10", typed, true, 0, u8"1[km¹⁰]");
    check(__LINE__, "hypot(3 km; 4000 m)", typed, true, 0, "5[km]");
    check(__LINE__, "30 ° * 2 km", typed, true, 0,
          qUtf8Printable(format("30 ° * 2 km", Settings::ResultUnitsSi, true, 0)));

    // si() shows SI units in every mode. Expected results with prefix
    // scaling on and off (nullptr: the same).
    struct SiRow {
        const char* expression;
        const char* on;
        const char* off;
    };
    const SiRow siMatrix[] = {
        // Other units give way to the SI unit of the dimension.
        {"si(1 mi)", "1.609344[km]", "1609.344[m]"},
        {"si(-1 mi)", "-1.609344[km]", "-1609.344[m]"},
        {"si(0 mi)", "0[m]", nullptr},
        {"si(1e300 [mi])", "1.609344e303[m]", nullptr},
        {"si(1e-300 [in])", "2.54e-302[m]", nullptr},
        {"si(36 kph)", u8"10[m·s⁻¹]", nullptr},
        {"si(1 mi / 1 h)", u8"0.44704[m·s⁻¹]", nullptr},
        {"si(23324 km / h)", u8"6478.88888888888888888889[m·s⁻¹]", nullptr},
        {"si(5 minute)", "300[s]", nullptr},
        {"si(1 h)", "3600[s]", nullptr},
        {"si(2 h * 3 min)", u8"1296000[s²]", nullptr},
        {"si(2 L)", u8"0.002[m³]", nullptr},
        {"si(100 km / 8 L)", u8"12500000[m⁻²]", nullptr},
        {"si(1 tonne)", "1000[kg]", nullptr},
        {"si(1 Btu)", "1.05505585262[kJ]", "1055.05585262[J]"},
        {"si(2 Wh)", "7.2[kJ]", "7200[J]"},
        {"si(1 eV)", "160.2176634[zJ]", "1.602176634e-19[J]"},
        {"si(1 bar)", "100[kPa]", "100000[Pa]"},
        {"si(20 °C)", "293.15[K]", nullptr},
        {"si(32 °F)", "273.15[K]", nullptr},
        {"si(20 °C + 5 K)", "298.15[K]", nullptr},
        {"si(30 °)", "0.52359877559829887308[rad]", nullptr},
        {"si(molarity(3[mmol];2[mL]))", u8"1500[m⁻³·mol]", nullptr},
        // Exact speeds of 1 kph, 1 mph and 1 kn are never named so.
        {"si(1 kph)", u8"0.27777777777777777778[m·s⁻¹]", nullptr},
        {"si(1 mph)", u8"0.44704[m·s⁻¹]", nullptr},
        {"si(1 kn)", u8"0.51444444444444444444[m·s⁻¹]", nullptr},
        // SI units stay, also with a prefix or a kept name.
        {"si(2 km * 3 m)", u8"6000[m²]", nullptr},
        {"si(23324 km)", "23.324[Mm]", "23324[km]"},
        {"si(2 N * 3 m)", u8"6[N·m]", nullptr},
        {"si(2 W * 3 s)", u8"6[W·s]", nullptr},
        {"si(1 mV / 1 Ω)", "1[mA]", "0.001[A]"},
        {"si(2000 W -> W)", "2000[W]", nullptr},
        // Plain numbers, and units with no SI unit, do not change.
        {"si(1 km / 1 m)", "1000", nullptr},
        {"si(0)", "0", nullptr},
        {"si(-1.5e-30)", "-1.5e-30", nullptr},
        {"si(1e400)", "1e400", nullptr},
        {"si(1 KiB)", "1[KiB]", nullptr},
        {"si({1; 2})", "{1; 2}", nullptr},
    };
    for (const SiRow& row : siMatrix) {
        for (const char mode : {char(Settings::ResultUnitsSi), typed, char(Settings::ResultUnitsBoth)}) {
            check(__LINE__, row.expression, mode, true, 0, row.on);
            check(__LINE__, row.expression, mode, false, 0, row.off ? row.off : row.on);
        }
    }
    for (const char mode : {char(Settings::ResultUnitsSi), typed, char(Settings::ResultUnitsBoth)}) {
        // Notations and the other format functions still apply, in any
        // order. A kept prefix goes as in SI without prefix scaling.
        check(__LINE__, "si(0.5 km)", mode, false, 'e', "5e2[m]");
        check(__LINE__, "si(1 mi)", mode, false, 'e', "1.609344e3[m]");
        check(__LINE__, "eng(si(1 mi))", mode, true, 0, "1.609344e0[km]");
        check(__LINE__, "si(eng(1 mi))", mode, true, 0, "1.609344e0[km]");
        check(__LINE__, "hex(si(100 km / 1 h))", mode, true, 0, u8"0x1B.C71C71C71C71C71C71C7[m·s⁻¹]");
        // A later conversion wins.
        check(__LINE__, "si(1 mi) -> mi", mode, true, 0, "1[mi]");
        check(__LINE__, "si(2 km) -> km", mode, true, 0, "2[km]");
    }
    // Later steps build on the SI unit, as after a conversion.
    check(__LINE__, "numval(si(1 mi))", typed, true, 0, "1609.344");
    check(__LINE__, "numval(si(36 kph))", typed, true, 0, "10");
    check(__LINE__, "numval(si(23324 km))", typed, true, 0, "23324");
    check(__LINE__, "si(36 kph) * 2 s", typed, true, 0, "20[m]");
    check(__LINE__, "si(1 Btu) / 2 s", typed, true, 0, "527.52792631[W]");
    check(__LINE__, "si(1 mi) + 1 ft", typed, true, 0, "1.6096488[km]");
    check(__LINE__, "sispeed = si(36 kph)", typed, true, 0, u8"10[m·s⁻¹]");
    check(__LINE__, "sispeed", typed, true, 0, u8"10[m·s⁻¹]");
    eval->unsetVariable(QStringLiteral("sispeed"));
    // Errors.
    check(__LINE__, "si()", typed, true, 0, "<b>si</b>(x)");
    check(__LINE__, "si(1; 2)", typed, true, 0, "<b>si</b>: wrong number of arguments");
    check(__LINE__, "si(1 km / 0)", typed, true, 0, "<b>si</b>: division by zero");

    // Notations and bases use the typed unit too. Scientific results keep a
    // typed prefix also without automatic prefix scaling.
    check(__LINE__, "0.5 km", typed, false, 'e', "5e-1[km]");
    check(__LINE__, "0.5 km", Settings::ResultUnitsSi, false, 'e', "5e2[m]");
    check(__LINE__, "23324 km / h", typed, true, 'e', u8"2.3324e4[km·h⁻¹]");
    check(__LINE__, "100 km / 1 h", typed, true, 'h', u8"0x64[km·h⁻¹]");
    check(__LINE__, "1 km / 3 h", typed, true, 'r', u8"1 / 3[km·h⁻¹]");

    // Typed scales are exact, so exact values are never marked as rounded.
    for (const char* expression : {"2 km * 3 m", "0.5 km", "2 h * 3 min", "100 km / 8 L"}) {
        for (const char notation : {char(0), 'e'}) {
            bool typedApproximate = true;
            format(expression, typed, false, notation, &typedApproximate);
            ++eval_total_tests;
            if (typedApproximate) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << __FILE__ << "[" << __LINE__ << "]\t" << expression
                     << " (typed unit marked as rounded)\t[NEW]" << endl;
            }
        }
    }

    // Fraction style for negative exponents.
    setRuntimeUnitNegativeExponentStyle(Settings::UnitNegativeExponentFraction);
    check(__LINE__, "23324 km / h", typed, true, 0, "23324[km/h]");
    check(__LINE__, "1 km / (1 h * 1 kg)", typed, true, 0, u8"1[km/(h·kg)]");
    check(__LINE__, "2 km * 3 m", typed, true, 0, u8"6[km·m]");
    check(__LINE__, "1 / (10 [ms])", typed, true, 0, u8"0.1[ms⁻¹]");
    setRuntimeUnitNegativeExponentStyle(Settings::UnitNegativeExponentSuperscript);

    // The result units setting never changes a calculation: the saved
    // state, numval and a later step are the same in all six combinations.
    for (const char* expression : {"23324 km / h", "2 km * 3 m", "60 km / h * 30 min", "1 mi / 1 h",
                                   "1 km + 300 m", "sqrt(4 km²)", "2 kΩ * 3 mA", "1 mV / 1 Ω",
                                   "2 N * 3 m", "20 °C + 5 K", "2000 W -> W", "36 kph * 2 h",
                                   "1 km^10", "round(1.26 km; 1)", "2 [W*h] / 4 [W]",
                                   "si(23324 km / h)", "si(36 kph)", "si(2 km * 3 m)"}) {
        QStringList states;
        for (const char mode : {char(Settings::ResultUnitsSi), char(Settings::ResultUnitsTyped),
                                char(Settings::ResultUnitsBoth)}) {
            for (const bool scaling : {true, false}) {
                setRuntimeResultUnits(mode);
                setRuntimeAutoScaleUnitPrefixes(scaling);
                eval->setExpression(eval->autoFix(QString::fromUtf8(expression)));
                QJsonObject json;
                eval->evalUpdateAns().serialize(json);
                QString state = QString::fromUtf8(QJsonDocument(json).toJson(QJsonDocument::Compact));
                eval->setExpression(QStringLiteral("numval(ans)"));
                state += QStringLiteral(" | ") + CMath::format(eval->evalNoAssign().numericValue(),
                                                              CNumber::Format::Fixed());
                eval->setExpression(QStringLiteral("ans * 2 h"));
                QJsonObject laterJson;
                eval->evalNoAssign().serialize(laterJson);
                state += QStringLiteral(" | ")
                    + QString::fromUtf8(QJsonDocument(laterJson).toJson(QJsonDocument::Compact));
                states << state;
            }
        }
        setRuntimeResultUnits(Settings::ResultUnitsSi);
        setRuntimeAutoScaleUnitPrefixes(true);
        const qsizetype combinations = states.size();
        const qsizetype duplicates = states.removeDuplicates();
        ++eval_total_tests;
        if (duplicates != combinations - 1) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << expression
                 << " (state depends on a display setting)\t[NEW]" << endl;
        }
    }
}

// Both shows the SI form on a second line when it differs from the typed unit
// beyond prefixes. The check compares unit identities before formatting.
void test_units_result_units_both_lines()
{
    const auto lines = [](const char* expression, char mode, bool scaling = true) {
        setRuntimeResultUnits(mode);
        setRuntimeAutoScaleUnitPrefixes(scaling);
        eval->setExpression(eval->autoFix(QString::fromUtf8(expression)));
        const Quantity value = eval->evalUpdateAns();
        QStringList result = eval->error().isEmpty()
            ? ResultLineFormatUtils::formatResultLinesForDisplay(
                  QString::fromUtf8(expression), eval->interpretedExpression(), value, false, true, eval)
            : QStringList{eval->error()};
        setRuntimeResultUnits(Settings::ResultUnitsSi);
        setRuntimeAutoScaleUnitPrefixes(true);
        for (QString& line : result) {
            line.replace(QString::fromUtf8("−"), "-");
            line.replace(QChar(0x00A0), QLatin1Char(' '));
        }
        return result.join(QStringLiteral(" | "));
    };
    const auto check = [&](int line, const char* expression, char mode, const char* expected) {
        ++eval_total_tests;
        const QString result = lines(expression, mode);
        if (result != QString::fromUtf8(expected)) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << line << "]\t" << expression << " (" << mode << " lines)\t[NEW]" << endl
                 << "\tResult   : " << qPrintable(result) << endl
                 << "\tExpected : " << expected << endl;
        }
    };
    Settings* settings = Settings::instance();
    const bool oldSimplify = settings->simplifyResultExpressions;
    const bool oldMultiple = settings->multipleResultLinesEnabled;
    settings->simplifyResultExpressions = false;
    settings->multipleResultLinesEnabled = false;
    const char both = Settings::ResultUnitsBoth;

    // Two lines: the representations differ beyond prefixes.
    check(__LINE__, "23324 km / h", both, u8"= 23324 km·h⁻¹ | ≈ 6478.88888888888888888889 m·s⁻¹");
    check(__LINE__, "100 km / 8 L", both, u8"= 12.5 km·L⁻¹ | = 12500000 m⁻²");
    check(__LINE__, "2 h * 3 min", both, u8"= 6 h·min | = 1296000 s²");
    check(__LINE__, "5 minute", both, "= 5 min | = 300 s");
    // One line: only prefixes differ, a registered unit splits into the
    // typed units, or the SI form wins anyway.
    check(__LINE__, "2 km * 3 m", both, u8"= 6 km·m");
    check(__LINE__, "1 km / 1 h", both, u8"= 1 km·h⁻¹");
    check(__LINE__, "1 mi / 1 h", both, u8"= 1 mi·h⁻¹");
    check(__LINE__, "36 kph * 2 h", both, "= 72 km");
    check(__LINE__, "1 / (10 [ms])", both, u8"= 0.1 ms⁻¹");
    check(__LINE__, "0.5 km", both, "= 500 m");
    check(__LINE__, "1 km + 300 m", both, "= 1.3 km");
    check(__LINE__, "2 N * 3 m", both, u8"= 6 N·m");
    check(__LINE__, "1 mV / 1 Ω", both, "= 1 mA");
    check(__LINE__, "20 °C + 5 K", both, u8"= 25 °C");
    // Explicit targets never get an SI line.
    check(__LINE__, "2000 W -> W", both, "= 2000 W");
    check(__LINE__, "36 km/h -> m/s", both, u8"= 10 m·s⁻¹");
    // si() shows only the SI form.
    check(__LINE__, "si(23324 km / h)", both, u8"≈ 6478.88888888888888888889 m·s⁻¹");
    check(__LINE__, "si(5 minute)", both, "= 300 s");
    check(__LINE__, "si(2 h * 3 min)", both, u8"= 1296000 s²");
    check(__LINE__, "si(2 km * 3 m)", both, u8"= 6000 m²");
    check(__LINE__, "si(1 mi / 1 h)", both, u8"= 0.44704 m·s⁻¹");
    // The SI line stays right after its result, also when only the SI form
    // is exact. (A typed min stays the unit for calculations, so SI shows
    // it too and there is one line.)
    check(__LINE__, "1 h * 1 m / 3600", both, u8"≈ 0.00027777777777777778 h·m | = 1 m·s");
    check(__LINE__, "1 min / 60", both, "≈ 0.01666666666666666667 min");
    // The review matrix in Both, with prefix scaling on and off.
    struct Row {
        const char* expression;
        const char* on;
        const char* off;
    };
    const Row matrix[] = {
        {"23324 km / h", u8"= 23324 km·h⁻¹ | ≈ 6478.88888888888888888889 m·s⁻¹", nullptr},
        {"23324 km / 3 h", u8"≈ 7774.66666666666666666667 km·h⁻¹ | ≈ 2159.62962962962962962963 m·s⁻¹", nullptr},
        {"10 km / 20 min", u8"= 0.5 km·min⁻¹ | ≈ 8.33333333333333333333 m·s⁻¹", nullptr},
        {"100 km / 8 L", u8"= 12.5 km·L⁻¹ | = 12500000 m⁻²", nullptr},
        {"2 km * 3 m", u8"= 6 km·m", nullptr},
        {"2 h * 3 min", u8"= 6 h·min | = 1296000 s²", nullptr},
        {"60 km / h * 30 min", "≈ 30 km", nullptr},
        {"1 km / 1 m", "= 1000", nullptr},
        {"1 mi / 1 h", u8"= 1 mi·h⁻¹", nullptr},
        {"1 km + 300 m", "= 1.3 km", nullptr},
        {"(2 km)^2", u8"= 4 km²", nullptr},
        {"sqrt(4 km²)", "= 2 km", nullptr},
        {"1 km^(0.5)", "≈ 31.62277660168379331999 m^(1/2)", nullptr},
        {"2 kΩ * 3 mA", "= 6 V", nullptr},
        {"1 mV / 1 Ω", "= 1 mA", "= 0.001 A"},
        {"2 N * 3 m", u8"= 6 N·m", nullptr},
        {"2 W * 3 s", u8"= 6 W·s", nullptr},
        {"2 Ω * 3 s", u8"= 6 Ω·s", nullptr},
        {"2 mol / 1 s", u8"= 2 s⁻¹·mol", nullptr},
        {"20 °C + 5 K", u8"= 25 °C", nullptr},
    };
    for (const Row& row : matrix) {
        for (const bool scaling : {true, false}) {
            const char* expected = scaling || !row.off ? row.on : row.off;
            ++eval_total_tests;
            const QString result = lines(row.expression, both, scaling);
            if (result != QString::fromUtf8(expected)) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << __FILE__ << "[" << __LINE__ << "]\t" << row.expression << " (Both lines, "
                     << (scaling ? "scaling" : "no scaling") << ")\t[NEW]" << endl
                     << "\tResult   : " << qPrintable(result) << endl
                     << "\tExpected : " << expected << endl;
            }
        }
    }

    // SI and As typed show one form only.
    check(__LINE__, "23324 km / h", Settings::ResultUnitsSi, u8"≈ 6478.88888888888888888889 m·s⁻¹");
    check(__LINE__, "23324 km / h", Settings::ResultUnitsTyped, u8"= 23324 km·h⁻¹");
    // The typed form stays exact when the SI form is a repeating decimal, also
    // for a result read back from a session file.
    check(__LINE__, "3 km / h", Settings::ResultUnitsTyped, u8"= 3 km·h⁻¹");
    check(__LINE__, "3 km / h", both, u8"= 3 km·h⁻¹ | ≈ 0.83333333333333333333 m·s⁻¹");
    {
        eval->setExpression(QStringLiteral("3 km / h"));
        QJsonObject json;
        eval->evalUpdateAns().serialize(json);
        const Quantity loaded = Quantity::deSerialize(json);
        setRuntimeResultUnits(Settings::ResultUnitsTyped);
        QString result = ResultLineFormatUtils::formatResultLinesForDisplay(
            QStringLiteral("3 km / h"), QString(), loaded, false, true, eval).join(QStringLiteral(" | "));
        result.replace(QChar(0x00A0), QLatin1Char(' '));
        setRuntimeResultUnits(Settings::ResultUnitsSi);
        ++eval_total_tests;
        if (result != QString::fromUtf8(u8"= 3 km·h⁻¹")) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t3 km / h (As typed, loaded)\t[NEW]" << endl
                 << "\tResult   : " << qPrintable(result) << endl;
        }
    }

    // Extra result lines use the primary form with their own notation.
    settings->multipleResultLinesEnabled = true;
    const bool oldSecondary = settings->secondaryResultEnabled;
    const char oldAlternative = settings->alternativeResultFormat;
    settings->secondaryResultEnabled = true;
    settings->alternativeResultFormat = 'h';
    check(__LINE__, "2 h * 3 min", both, u8"= 6 h·min | = 1296000 s² | = 0x6 h·min");
    settings->secondaryResultEnabled = oldSecondary;
    settings->alternativeResultFormat = oldAlternative;
    settings->multipleResultLinesEnabled = oldMultiple;
    settings->simplifyResultExpressions = oldSimplify;

    // The comparison: unit identities and exponents, ignoring prefixes only.
    const auto factors = [](const char* name) {
        UnitFactorList list;
        TypedUnits::factorsForUnitName(QString::fromUtf8(name), &list);
        return list;
    };
    const auto same = [&](int line, const char* a, const char* b, bool expected) {
        ++eval_total_tests;
        if (TypedUnits::sameIgnoringPrefixes(factors(a), factors(b)) != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << line << "]\t" << a << " vs " << b << " (same form)\t[NEW]" << endl;
        }
    };
    same(__LINE__, "km", "m", true);
    same(__LINE__, u8"km·h⁻¹", u8"m·s⁻¹", false);
    same(__LINE__, "mph", u8"mi·h⁻¹", true);
    same(__LINE__, u8"km·m", u8"m²", true);
    same(__LINE__, u8"km·L⁻¹", u8"m⁻²", false);
    same(__LINE__, u8"N·m", "J", false);
    same(__LINE__, u8"V·A", "W", false);
    same(__LINE__, "kWh", u8"kW·h", true);

    // A typed result pasted back gives the same value and dimension.
    for (const char* expression : {"23324 km / h", "100 km / 8 L", "2 h * 3 min", "1 km / (1 h * 1 kg)",
                                   "(5 V / 2 Ω) * 1 h", "(2 km)^2 / 1 h"}) {
        for (const char style : {char(Settings::UnitNegativeExponentSuperscript),
                                 char(Settings::UnitNegativeExponentFraction)}) {
            setRuntimeUnitNegativeExponentStyle(style);
            setRuntimeResultUnits(Settings::ResultUnitsTyped);
            eval->setExpression(eval->autoFix(QString::fromUtf8(expression)));
            const Quantity value = eval->evalUpdateAns();
            const QString text = NumberFormatter::format(value, 'g', -1, false, 0);
            setRuntimeResultUnits(Settings::ResultUnitsSi);
            eval->setExpression(eval->autoFix(text));
            const Quantity pasted = eval->evalUpdateAns();
            ++eval_total_tests;
            const CNumber difference = pasted.numericValue() - value.numericValue();
            const bool close = eval->error().isEmpty() && pasted.sameDimension(value)
                && (difference.isZero()
                    || HMath::abs(difference.real) < HMath::abs(value.numericValue().real) * HNumber("1e-18"));
            if (!close) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << __FILE__ << "[" << __LINE__ << "]\t" << expression << " pasted as "
                     << qPrintable(text) << " (" << qPrintable(eval->error()) << ")\t[NEW]" << endl;
            }
        }
    }
    setRuntimeUnitNegativeExponentStyle(Settings::UnitNegativeExponentSuperscript);
}

// Final Phase 3 checks: parser units, semantic cancellation, the named-unit
// caches and computational isolation.
void test_units_result_units_final_checks()
{
    const auto lines = [](const char* expression, char mode) {
        setRuntimeResultUnits(mode);
        eval->setExpression(eval->autoFix(QString::fromUtf8(expression)));
        const Quantity value = eval->evalUpdateAns();
        QStringList result = eval->error().isEmpty()
            ? ResultLineFormatUtils::formatResultLinesForDisplay(
                  QString::fromUtf8(expression), eval->interpretedExpression(), value, false, true, eval)
            : QStringList{eval->error()};
        setRuntimeResultUnits(Settings::ResultUnitsSi);
        for (QString& line : result) {
            line.replace(QString::fromUtf8("−"), "-");
            line.replace(QChar(0x00A0), QLatin1Char(' '));
        }
        return result.join(QStringLiteral(" | "));
    };
    const auto typed = [](const char* expression) {
        eval->setExpression(eval->autoFix(QString::fromUtf8(expression)));
        const Quantity value = eval->evalUpdateAns();
        return eval->error().isEmpty() ? typedUnitSummary(value) : eval->error();
    };
    const auto expect = [](int line, const char* what, const QString& result, const char* expected) {
        ++eval_total_tests;
        if (result != QString::fromUtf8(expected)) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << line << "]\t" << what << "\t[NEW]" << endl
                 << "\tResult   : " << qPrintable(result) << endl
                 << "\tExpected : " << expected << endl;
        }
    };
    Settings* settings = Settings::instance();
    const bool oldSimplify = settings->simplifyResultExpressions;
    const bool oldMultiple = settings->multipleResultLinesEnabled;
    settings->simplifyResultExpressions = false;
    settings->multipleResultLinesEnabled = false;
    const char modes[] = {Settings::ResultUnitsSi, Settings::ResultUnitsTyped, Settings::ResultUnitsBoth};

    // 1. The unit that the parser adds to sexagesimal input, as in 12:34
    // (754[minute]), was not typed: the input shows as before in every mode.
    // A typed min or minute keeps its typed unit.
    for (const char mode : modes) {
        expect(__LINE__, ":34", lines(":34", mode), "= 2040 s");
        expect(__LINE__, "12:34", lines("12:34", mode), "= 45240 s");
        expect(__LINE__, "12:34:56", lines("12:34:56", mode), "= 45296 s");
        expect(__LINE__, "12:", lines("12:", mode), "= 43200 s");
        expect(__LINE__, "754 min", lines("754 min", mode), "= 754 min");
        expect(__LINE__, "12:34 + 5 min", lines("12:34 + 5 min", mode), "= 759 min");
        expect(__LINE__, "t_sexa = 12:34", lines("t_sexa = 12:34", mode), "= 45240 s");
        expect(__LINE__, "t_sexa * 2", lines("t_sexa * 2", mode), "= 90480 s");
    }
    expect(__LINE__, "12:34 typed unit", typed("12:34"), "absent");
    expect(__LINE__, "754 min typed unit", typed("754 min"), "[min] -> [min]");
    expect(__LINE__, "34 minute", lines("34 minute", Settings::ResultUnitsBoth), "= 34 min | = 2040 s");
    {
        // A saved variable keeps the missing typed unit.
        eval->setExpression(QStringLiteral("t_sexa"));
        QJsonObject json;
        eval->evalUpdateAns().serialize(json);
        const Quantity restored = Quantity::deSerialize(json);
        expect(__LINE__, "12:34 reloaded", typedUnitSummary(restored), "absent");
        setRuntimeResultUnits(Settings::ResultUnitsBoth);
        expect(__LINE__, "12:34 reloaded display", NumberFormatter::format(restored), "45240[s]");
        setRuntimeResultUnits(Settings::ResultUnitsSi);
    }
    eval->unsetVariable(QStringLiteral("t_sexa"));

    // 2. Hz cancels with seconds. Units with the same dimension but another
    // meaning never cancel each other: Hz and Bq, Gy and Sv, J and N·m.
    expect(__LINE__, "Hz·s", typed("2 Hz * 3 s * 1 kg"), u8"[Hz·s·kg] -> [kg]");
    expect(__LINE__, "Hz·min", typed("2 Hz * 3 min * 1 kg"), u8"[Hz·min·kg] -> [kg]");
    expect(__LINE__, "Hz/Bq", typed("1 Hz / 1 Bq * 1 kg"), u8"[Hz·Bq⁻¹·kg] -> [Hz·Bq⁻¹·kg]");
    expect(__LINE__, "Bq·s", typed("1 Bq * 1 s * 1 kg"), u8"[Bq·s·kg] -> [Bq·s·kg]");
    expect(__LINE__, "Bq/Bq", typed("1 kBq / 1 Bq * 1 kg"), u8"[kBq·Bq⁻¹·kg] -> [kg]");
    expect(__LINE__, "Gy/Sv", typed("1 Gy / 1 Sv * 1 kg"), u8"[Gy·Sv⁻¹·kg] -> [Gy·Sv⁻¹·kg]");
    expect(__LINE__, "J/(N·m)", typed("1 J / (1 N * 1 m) * 1 kg"), u8"[J·N⁻¹·m⁻¹·kg] -> [J·N⁻¹·m⁻¹·kg]");
    // Calculations keep their own protections.
    expect(__LINE__, "Hz + Bq", typed("1 Hz + 1 Bq"),
           "dimension mismatch - quantities with different dimensions cannot be compared, added, etc.");
    expect(__LINE__, "Gy + Sv", typed("1 Gy + 1 Sv"),
           "dimension mismatch - quantities with different dimensions cannot be compared, added, etc.");

    // 3. The named-unit caches give the same answers in any order, with
    // either unit notation: results of one dimension but different origins
    // (kept names, approved simplifications, unnamed results, explicit
    // targets, user units) and speeds, whose names depend on the value.
    const char* group[] = {"2 N * 3 m", "2 W * 3 s", "2[kPa] * 3[cm^3]", "2 kg * 3 m^2 / 1 s^2",
                           "2 C * 3 V", "5 kWh * 1", "2 N * 3 m -> J", "1 km / 1 h", "2 km / 1 h",
                           "1 mi / 1 h", "3 m / 1 s", "1 / (2 s)", "2 Hz * 1", "3 Bq * 1",
                           "2 h * 3 min", "100 km / 8 L"};
    eval->setExpression(QStringLiteral("[cache_energy] = 1 J"));
    eval->evalUpdateAns();
    const auto pass = [&](bool reverse, char style) {
        setRuntimeUnitNegativeExponentStyle(style);
        QStringList result;
        const int count = int(std::size(group));
        for (int i = 0; i < count; ++i) {
            const char* expression = group[reverse ? count - 1 - i : i];
            result << QString::fromUtf8(expression) + QStringLiteral(": ") + typed(expression)
                    + QStringLiteral(" | ") + lines(expression, Settings::ResultUnitsBoth)
                    + QStringLiteral(" | ") + typed("2 cache_energy");
        }
        setRuntimeUnitNegativeExponentStyle(Settings::UnitNegativeExponentSuperscript);
        if (reverse)
            std::reverse(result.begin(), result.end());
        return result.join(QLatin1Char('\n'));
    };
    const QString forward = pass(false, Settings::UnitNegativeExponentSuperscript);
    expect(__LINE__, "cache order", pass(true, Settings::UnitNegativeExponentSuperscript), qUtf8Printable(forward));
    pass(false, Settings::UnitNegativeExponentFraction);
    expect(__LINE__, "cache after another notation", pass(true, Settings::UnitNegativeExponentSuperscript),
           qUtf8Printable(forward));
    expect(__LINE__, "N·m", typed("2 N * 3 m"), u8"[N·m] -> [N·m]");
    expect(__LINE__, "kPa·cm³", typed("2[kPa] * 3[cm^3]"), "[J] -> [J]");
    expect(__LINE__, "kg·m²/s²", typed("2 kg * 3 m^2 / 1 s^2"), "[J] -> [J]");
    expect(__LINE__, "N·m -> J", lines("2 N * 3 m -> J", Settings::ResultUnitsBoth), "= 6 J");
    expect(__LINE__, "1 km/h", lines("1 km / 1 h", Settings::ResultUnitsBoth), u8"= 1 km·h⁻¹");
    expect(__LINE__, "2 km/h", lines("2 km / 1 h", Settings::ResultUnitsBoth),
           u8"= 2 km·h⁻¹ | ≈ 0.55555555555555555556 m·s⁻¹");
    expect(__LINE__, "user unit", typed("2 cache_energy"), "unsupported");
    eval->unsetUserUnit(QStringLiteral("cache_energy"));
    // Many different dimensions only refill the caches.
    for (int a = -4; a <= 4; ++a) {
        for (int b = -4; b <= 4; ++b) {
            eval->setExpression(QStringLiteral("2 kg^%1 * 3 m^%2 * 1 A").arg(a).arg(b));
            eval->evalUpdateAns();
        }
    }
    expect(__LINE__, "after many dimensions", typed("2[kPa] * 3[cm^3]"), "[J] -> [J]");

    // 4. Display settings never change the stored unit, scale, value,
    // dimension, format or typed unit, nor rounding functions, variables,
    // ans and a saved and reloaded result.
    for (const char* expression : {"23324 km / h", "2 km * 3 m", "1.26 km", "2.5 mA * 3",
                                   "36 kph * 2 h", "12:34", "754 min", "2000 W -> W", "2 N * 3 m"}) {
        QStringList states;
        for (const char mode : modes) {
            for (const bool scaling : {true, false}) {
                setRuntimeResultUnits(mode);
                setRuntimeAutoScaleUnitPrefixes(scaling);
                QString state;
                const auto save = [&](const QString& text) {
                    eval->setExpression(eval->autoFix(text));
                    const Quantity value = eval->evalNoAssign();
                    QJsonObject json;
                    value.serialize(json);
                    const QByteArray saved = QJsonDocument(json).toJson(QJsonDocument::Compact);
                    QJsonObject reloaded;
                    Quantity::deSerialize(json).serialize(reloaded);
                    state += QString::fromUtf8(saved) + QStringLiteral(" | ")
                        + QString::fromUtf8(QJsonDocument(reloaded).toJson(QJsonDocument::Compact))
                        + QStringLiteral("\n");
                };
                eval->setExpression(eval->autoFix(QString::fromUtf8(expression)));
                eval->evalUpdateAns();
                eval->setExpression(QStringLiteral("v_iso = ans"));
                eval->evalUpdateAns();
                for (const char* step : {"ans", "numval(ans)", "round(ans)", "round(ans; 1)", "ceil(ans)",
                                         "floor(ans)", "trunc(ans)", "roundeven(ans)", "v_iso * 3",
                                         "round(v_iso; 2)", "ans * 2 h"}) {
                    save(QString::fromUtf8(step));
                }
                states << state;
            }
        }
        setRuntimeResultUnits(Settings::ResultUnitsSi);
        setRuntimeAutoScaleUnitPrefixes(true);
        const qsizetype combinations = states.size();
        const qsizetype duplicates = states.removeDuplicates();
        ++eval_total_tests;
        if (duplicates != combinations - 1) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << expression
                 << " (stored state depends on a display setting)\t[NEW]" << endl;
        }
    }
    eval->unsetVariable(QStringLiteral("v_iso"));
    settings->simplifyResultExpressions = oldSimplify;
    settings->multipleResultLinesEnabled = oldMultiple;
}

// Energy, charge and power units: Wh, Ah, VA and var (Phase 4). SI mode,
// automatic prefix scaling on, unless a check sets them.
void test_units_power_and_energy_units()
{
    // Results that did not change.
    CHECK_EVAL_FORMAT("1 kWh -> J", "3600000[J]");
    CHECK_EVAL_FORMAT("12 V * 2 A", "24[W]");
    CHECK_EVAL_FORMAT("5 kWh", "5[kWh]");
    CHECK_EVAL_FORMAT("5 kilowatt_hour", "5[kWh]");
    CHECK_EVAL_FORMAT("5 kWh / 1 h", "5[kW]");
    CHECK_EVAL_FORMAT("5 kWh / 1 kW", "18000[s]");
    CHECK_EVAL_FORMAT("7200 J", "7.2[kJ]");
    CHECK_EVAL_FORMAT("3600 C", "3.6[kC]");
    CHECK_EVAL_FORMAT("2 W * 3 s", u8"6[W·s]");
    // The long name hour stays in seconds, as minute does.
    CHECK_EVAL_FORMAT("12 W * 2 hour", u8"86400[W·s]");
    CHECK_EVAL_FORMAT("1 kWh + 1 J", "1.00000027777777777778[kWh]");
    CHECK_EVAL_FORMAT("1 J + 1 kWh", "1.00000027777777777778[kWh]");
    CHECK_EVAL_FORMAT("1 kW * 1 h -> J", "3600000[J]");
    // W·h is Wh and A·h is Ah, with the prefix of the W or A (Phase 4).
    CHECK_EVAL_FORMAT("12 W * 2 h", "24[Wh]");
    CHECK_EVAL_FORMAT("2 kW * 3 h", "6[kWh]");
    CHECK_EVAL_FORMAT("2 A * 3 h", "6[Ah]");
    CHECK_EVAL_FORMAT("2 mA * 3 h", "6[mAh]");
    CHECK_EVAL_FORMAT("2 MW * 3 h", "6[MWh]");
    CHECK_EVAL_FORMAT("0.5 W * 1 h", "500[mWh]");
    CHECK_EVAL_FORMAT("(12 V * 2 A) * 3 h", "72[Wh]");
    CHECK_EVAL_FORMAT("(6 J / 2 s) * 1 h", "3[Wh]");
    CHECK_EVAL_FORMAT("1 Wh -> J", "3600[J]");
    CHECK_EVAL_FORMAT("1 Ah -> C", "3600[C]");
    CHECK_EVAL_FORMAT("2500 mAh", "2.5[Ah]");
    CHECK_EVAL_FORMAT("1000 VA", "1[kVA]");
    CHECK_EVAL_FORMAT("1000 var", "1[kvar]");
}

// Phase 4: Wh, Ah, VA and var in every result unit mode, prefix setting and
// numeric format; every decimal SI prefix; and W, VA and var kept apart.
void test_units_power_units_phase4()
{
    const auto failure = [](int line, const QString& what, const QString& result, const QString& expected) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << line << "]\t" << qPrintable(what) << "\t[NEW]" << endl
             << "\tResult   : " << qPrintable(result) << endl
             << "\tExpected : " << qPrintable(expected) << endl;
    };
    const auto evaluate = [](const QString& expression) {
        eval->setExpression(eval->autoFix(expression));
        return eval->evalUpdateAns();
    };
    const auto format = [&](const QString& expression, char mode, bool scaling, char notation) {
        setRuntimeResultUnits(mode);
        setRuntimeAutoScaleUnitPrefixes(scaling);
        const Quantity value = evaluate(expression);
        QString result = eval->error().isEmpty() ? NumberFormatter::format(value, notation, -1, false, 0)
                                                 : QStringLiteral("ERROR: ") + eval->error();
        setRuntimeResultUnits(Settings::ResultUnitsSi);
        setRuntimeAutoScaleUnitPrefixes(true);
        result.replace(QString::fromUtf8("−"), "-");
        return result;
    };
    const auto expect = [&](int line, const char* what, const QString& result, const char* expected) {
        ++eval_total_tests;
        if (result != QString::fromUtf8(expected))
            failure(line, QString::fromUtf8(what), result, QString::fromUtf8(expected));
    };
    // The unit of a formatted result, as the built-in unit it names.
    const auto unitOf = [](const QString& text) {
        const int open = text.lastIndexOf(MathDsl::UnitStart);
        const int close = text.lastIndexOf(MathDsl::UnitEnd);
        UnitId id = UnitId::Unknown;
        PrefixId prefix = PrefixId::Unknown;
        if (open < 0 || close <= open
            || !Units::unitIdentity(text.mid(open + 1, close - open - 1), &id, &prefix)) {
            return UnitId::Unknown;
        }
        return id == UnitId::KilowattHour ? UnitId::WattHour : id;
    };
    const char modes[] = {Settings::ResultUnitsSi, Settings::ResultUnitsTyped, Settings::ResultUnitsBoth};

    // The required examples, with automatic prefixes on and off, in all three
    // result unit modes. Every numeric format keeps the unit family, and
    // every result except rational ones gives the same value pasted back.
    struct Example {
        const char* expression;
        const char* on;
        const char* off;
        UnitId family;
    };
    const Example examples[] = {
        {"1 Wh -> J", "3600[J]", "3600[J]", UnitId::Joule},
        {"1 Ah -> C", "3600[C]", "3600[C]", UnitId::Coulomb},
        {"1 kWh -> J", "3600000[J]", "3600000[J]", UnitId::Joule},
        {"12 V * 2 A", "24[W]", "24[W]", UnitId::Watt},
        {"12 W * 2 h", "24[Wh]", "24[Wh]", UnitId::WattHour},
        {"2 kW * 3 h", "6[kWh]", "6[kWh]", UnitId::WattHour},
        {"2 A * 3 h", "6[Ah]", "6[Ah]", UnitId::AmpereHour},
        {"2500 mAh", "2.5[Ah]", "2500[mAh]", UnitId::AmpereHour},
        {"1000 VA", "1[kVA]", "1000[VA]", UnitId::VoltAmpere},
        {"1000 var", "1[kvar]", "1000[var]", UnitId::VoltAmpereReactive},
        {"1 VA -> W", "1[W]", "1[W]", UnitId::Watt},
        {"1 var -> W", "1[W]", "1[W]", UnitId::Watt},
    };
    for (const Example& example : examples) {
        const QString expression = QString::fromUtf8(example.expression);
        eval->setExpression(eval->autoFix(expression));
        const Quantity reference = eval->evalUpdateAns();
        for (const char mode : modes) {
            for (const bool scaling : {true, false}) {
                const QString what = expression + QStringLiteral(" (") + QChar(mode)
                    + (scaling ? QStringLiteral(", scaling") : QStringLiteral(", no scaling"));
                ++eval_total_tests;
                const QString general = format(expression, mode, scaling, 'g');
                const QString expected = QString::fromUtf8(scaling ? example.on : example.off);
                if (general != expected)
                    failure(__LINE__, what + QStringLiteral(")"), general, expected);
                for (const char notation : {'g', 'f', 'e', 'n', 'r', 'h', 'o', 'b'}) {
                    const QString text = format(expression, mode, scaling, notation);
                    ++eval_total_tests;
                    if (unitOf(text) != example.family) {
                        failure(__LINE__, what + QStringLiteral(", ") + QChar(notation) + QStringLiteral(" family)"),
                                text, unitName(example.family));
                    }
                    if (notation == 'r')
                        continue;
                    const Quantity pasted = evaluate(text);
                    ++eval_total_tests;
                    const CNumber difference = pasted.numericValue() - reference.numericValue();
                    const bool same = eval->error().isEmpty() && pasted.sameDimension(reference)
                        && (difference.isZero()
                            || HMath::abs(difference.real)
                                   < HMath::abs(reference.numericValue().real) * HNumber("1e-18"));
                    if (!same) {
                        failure(__LINE__, what + QStringLiteral(", ") + QChar(notation) + QStringLiteral(" pasted)"),
                                text + QStringLiteral(" ") + eval->error(), QStringLiteral("the same value"));
                    }
                }
            }
        }
    }

    // Every decimal SI prefix on Wh, Ah, VA and var parses, has its exact
    // scale, shows as written without automatic prefixes, and parses back.
    for (const UnitId id : {UnitId::WattHour, UnitId::AmpereHour, UnitId::VoltAmpere, UnitId::VoltAmpereReactive}) {
        for (const UnitPrefixSpec& prefix : siPrefixes()) {
            const QString identifier = prefix.symbol + unitSymbol(id);
            const QString expression = QStringLiteral("1[") + identifier + QStringLiteral("]");
            const Quantity value = evaluate(expression);
            const CNumber expected = Units::prefixScale(prefix.id) * Units::unitScale(id);
            ++eval_total_tests;
            if (!eval->error().isEmpty() || value.numericValue() != expected)
                failure(__LINE__, expression, eval->error(), QStringLiteral("its exact scale"));
            const QString shown = format(expression, Settings::ResultUnitsSi, false, 'g');
            ++eval_total_tests;
            if (shown != QStringLiteral("1[") + identifier + QStringLiteral("]"))
                failure(__LINE__, expression + QStringLiteral(" shown"), shown, expression);
            const Quantity pasted = evaluate(shown);
            ++eval_total_tests;
            if (!eval->error().isEmpty() || pasted.numericValue() != value.numericValue())
                failure(__LINE__, shown + QStringLiteral(" pasted"), eval->error(), QStringLiteral("the same value"));
        }
    }
    expect(__LINE__, "1 kilowatt_hour", format("1 kilowatt_hour", Settings::ResultUnitsSi, false, 'g'), "1[kWh]");
    expect(__LINE__, "1 megawatt_hour", format("1 megawatt_hour", Settings::ResultUnitsSi, false, 'g'), "1[MWh]");
    expect(__LINE__, "1 µAh", format("1 µAh", Settings::ResultUnitsSi, false, 'g'), u8"1[µAh]");
    expect(__LINE__, "1 uAh", format("1 uAh", Settings::ResultUnitsSi, false, 'g'), u8"1[µAh]");

    // W, VA and var are three kinds of power: never added, never turned into
    // one another, and kept through every operation that does not change the
    // quantity. Explicit conversions between them work.
    const auto si = [&](const char* expression) {
        return format(QString::fromUtf8(expression), Settings::ResultUnitsSi, true, 'g');
    };
    const char* mismatch = "ERROR: dimension mismatch - quantities with different dimensions cannot be compared, added, etc.";
    expect(__LINE__, "W + VA", si("1 W + 1 VA"), mismatch);
    expect(__LINE__, "VA + var", si("1 VA + 1 var"), mismatch);
    expect(__LINE__, "kW + kVA", si("1 kW + 1 kVA"), mismatch);
    expect(__LINE__, "var - W", si("1 var - 1 W"), mismatch);
    expect(__LINE__, "kVA + VA", si("1 kVA + 500 VA"), "1.5[kVA]");
    expect(__LINE__, "VA + kVA", si("500 VA + 1 kVA"), "1.5[kVA]");
    // 0.999 kvar is below 1, so the automatic prefix moves to var.
    expect(__LINE__, "kvar - var", si("1 kvar - 1 var"), "999[var]");
    expect(__LINE__, "VA·h", si("1 VA * 1 h"), u8"1[VA·h]");
    expect(__LINE__, "var·h", si("1 var * 1 h"), u8"1[var·h]");
    expect(__LINE__, "kVA·h", si("1 kVA * 2 h"), u8"2[kVA·h]");
    expect(__LINE__, "VA·s", si("1 VA * 1 s"), u8"1[VA·s]");
    expect(__LINE__, "VA·V", si("1 VA * 2 V"), u8"2[VA·V]");
    expect(__LINE__, "V·A", si("12 V * 2 A"), "24[W]");
    expect(__LINE__, "2 · 3 VA", si("2 * 3 VA"), "6[VA]");
    expect(__LINE__, "kvar / 2", si("3 kvar / 2"), "1.5[kvar]");
    expect(__LINE__, "VA²", si("(2 VA)^2"), u8"4[VA²]");
    expect(__LINE__, "√VA²", si("sqrt(4 VA^2)"), "2[VA]");
    expect(__LINE__, "var² / var", si("(3 var)^2 / (1 var)"), "9[var]");
    expect(__LINE__, "kVA² / kVA", si("(2 kVA)^2 / (1 kVA)"), "4[kVA]");
    expect(__LINE__, "VA·VA / VA", si("(2 VA) * (3 VA) / (1 VA)"), "6[VA]");
    expect(__LINE__, "kVA -> W", si("1 kVA -> W"), "1000[W]");
    expect(__LINE__, "W -> VA", si("1000 W -> VA"), "1000[VA]");
    expect(__LINE__, "var -> VA", si("1 var -> VA"), "1[VA]");
    expect(__LINE__, "kVA -> kvar", si("1 kVA -> kvar"), "1[kvar]");
    expect(__LINE__, "p_va", si("p_va = 5 kVA"), "5[kVA]");
    expect(__LINE__, "p_va · 2", si("p_va * 2"), "10[kVA]");
    expect(__LINE__, "p_w", si("p_w = 5 kW"), "5[kW]");
    expect(__LINE__, "p_va + p_w", si("p_va + p_w"), mismatch);
    expect(__LINE__, "f_va", si("f_va(x) = x * 1 VA"), "(NaN)[VA]");
    expect(__LINE__, "f_va(3)", si("f_va(3)"), "3[VA]");
    expect(__LINE__, "f_wh", si("f_wh(x) = x * 1 W * 1 h"), "(NaN)[Wh]");
    expect(__LINE__, "f_wh(2)", si("f_wh(2)"), "2[Wh]");
    eval->unsetVariable(QStringLiteral("p_va"));
    eval->unsetVariable(QStringLiteral("p_w"));
    eval->unsetUserFunction(QStringLiteral("f_va"));
    eval->unsetUserFunction(QStringLiteral("f_wh"));

    // Typed units: W, VA and var cancel only with themselves; Wh and Ah
    // split into W·h and A·h to cancel, and kWh is the watt hour with kilo.
    const auto typed = [&](const char* expression) {
        const Quantity value = evaluate(QString::fromUtf8(expression));
        return eval->error().isEmpty() ? typedUnitSummary(value) : eval->error();
    };
    expect(__LINE__, "kVA/VA", typed("1 kVA / 1 VA * 1 kg"), u8"[kVA·VA⁻¹·kg] -> [kg]");
    expect(__LINE__, "VA/W", typed("1 VA / 1 W * 1 kg"), u8"[VA·W⁻¹·kg] -> [VA·W⁻¹·kg]");
    expect(__LINE__, "var/VA", typed("1 var / 1 VA * 1 kg"), u8"[var·VA⁻¹·kg] -> [var·VA⁻¹·kg]");
    expect(__LINE__, "var/W", typed("1 var / 1 W * 1 kg"), u8"[var·W⁻¹·kg] -> [var·W⁻¹·kg]");
    expect(__LINE__, "kWh/Wh", typed("5 kWh / 1 Wh"), u8"[kWh·Wh⁻¹] -> []");
    expect(__LINE__, "kWh/kW", typed("1 kWh / 1 kW"), u8"[kWh·kW⁻¹] -> [h]");
    expect(__LINE__, "Ah/h", typed("2 Ah / 1 h"), u8"[Ah·h⁻¹] -> [A]");
    expect(__LINE__, "kWh/kVA", typed("1 kWh / 1 kVA"), u8"[kWh·kVA⁻¹] -> [kWh·kVA⁻¹]");
    expect(__LINE__, "W·h", typed("12 W * 2 h"), "[Wh] -> [Wh]");
    expect(__LINE__, "kW·h", typed("2 kW * 3 h"), "[kWh] -> [kWh]");
    expect(__LINE__, "A·h", typed("2 A * 3 h"), "[Ah] -> [Ah]");

    // Both compares unit identities ignoring prefixes only.
    const auto factors = [](const char* name) {
        UnitFactorList list;
        TypedUnits::factorsForUnitName(QString::fromUtf8(name), &list);
        return list;
    };
    const auto same = [&](int line, const char* a, const char* b, bool expected) {
        ++eval_total_tests;
        if (TypedUnits::sameIgnoringPrefixes(factors(a), factors(b)) != expected)
            failure(line, QString::fromUtf8(a) + QStringLiteral(" vs ") + QString::fromUtf8(b),
                    expected ? QStringLiteral("different") : QStringLiteral("same"),
                    expected ? QStringLiteral("same") : QStringLiteral("different"));
    };
    same(__LINE__, "VA", "W", false);
    same(__LINE__, "var", "W", false);
    same(__LINE__, "var", "VA", false);
    same(__LINE__, "kVA", "VA", true);
    same(__LINE__, "Wh", u8"W·h", true);
    same(__LINE__, "kWh", u8"kW·h", true);
    same(__LINE__, "Ah", u8"A·h", true);
    same(__LINE__, "mAh", "Ah", true);
    same(__LINE__, "Wh", "J", false);
    const auto bothLines = [&](const char* expression) {
        setRuntimeResultUnits(Settings::ResultUnitsBoth);
        const Quantity value = evaluate(QString::fromUtf8(expression));
        QStringList lines = ResultLineFormatUtils::formatResultLinesForDisplay(
            QString::fromUtf8(expression), eval->interpretedExpression(), value, false, true, eval);
        setRuntimeResultUnits(Settings::ResultUnitsSi);
        for (QString& line : lines)
            line.replace(QChar(0x00A0), QLatin1Char(' '));
        return lines.join(QStringLiteral(" | "));
    };
    Settings* settings = Settings::instance();
    const bool oldSimplify = settings->simplifyResultExpressions;
    const bool oldMultiple = settings->multipleResultLinesEnabled;
    settings->simplifyResultExpressions = false;
    settings->multipleResultLinesEnabled = false;
    expect(__LINE__, "Both kVA", bothLines("1000 VA"), "= 1 kVA");
    expect(__LINE__, "Both mAh", bothLines("2500 mAh"), "= 2.5 Ah");
    expect(__LINE__, "Both Wh", bothLines("12 W * 2 h"), "= 24 Wh");
    expect(__LINE__, "Both VA·h", bothLines("1 VA * 1 h"), u8"= 1 VA·h");
    expect(__LINE__, "Both VA/V", bothLines("2 VA / 1 V"), "= 2 A");
    expect(__LINE__, "Both kWh/kVA", bothLines("1 kWh / 1 kVA"), u8"= 1 kWh·kVA⁻¹");
    expect(__LINE__, "Both W/VA", bothLines("1 W / 1 VA"), u8"= 1 W·VA⁻¹");
    expect(__LINE__, "Both var²/VA", bothLines("(3 var)^2 / (1 VA)"), u8"= 9 var²·VA⁻¹");

    // The named-unit caches give the same answers for W, VA, var, Wh and J
    // results in any order.
    const char* group[] = {"1 VA * 1", "1 W * 1", "1 var * 1", "12 V * 2 A", "6 J / 2 s",
                           "1 kg * 1 m^2 / 1 s^3", "1 Wh * 1", "12 W * 2 h", "2 N * 3 m",
                           "1 VA * 1 h", "(3 var)^2 / (1 var)", "2 A * 3 h", "1 W / 1 VA",
                           "(3 var)^2 / (1 VA)", "2 VA / 1 V", "1 kVA / 1 VA", "1 kWh / 1 kVA",
                           "(1 W / 1 VA)^2", "6000 kWh", "1500 Wh", "1 Hz / 1 Bq", "2 VA / 1 A",
                           "(1 N*m)^2", "2 kW * 3 s", "2 MPa * 3 L", "1 kHz / 1 Hz"};
    const auto pass = [&](bool reverse) {
        QStringList result;
        const int count = int(std::size(group));
        for (int i = 0; i < count; ++i) {
            const char* expression = group[reverse ? count - 1 - i : i];
            result << QString::fromUtf8(expression) + QStringLiteral(": ") + typed(expression)
                    + QStringLiteral(" | ") + bothLines(expression) + QStringLiteral(" | ") + si(expression);
        }
        if (reverse)
            std::reverse(result.begin(), result.end());
        return result.join(QLatin1Char('\n'));
    };
    const QString forward = pass(false);
    expect(__LINE__, "cache order", pass(true), qUtf8Printable(forward));
    settings->simplifyResultExpressions = oldSimplify;
    settings->multipleResultLinesEnabled = oldMultiple;

    // Sessions: the typed unit uses registry names, kWh reads from older
    // files and from the earlier kilowatt_hour typed unit, and a saved user
    // unit that now has a built-in name keeps its meaning.
    {
        QJsonObject json;
        evaluate(QStringLiteral("5 kVA")).serialize(json);
        expect(__LINE__, "kVA typed unit",
               QString::fromUtf8(QJsonDocument(json.value(QStringLiteral("typed_unit")).toArray()).toJson(QJsonDocument::Compact)),
               "[{\"exp\":1,\"prefix\":\"kilo\",\"unit\":\"volt_ampere\"}]");
        expect(__LINE__, "kVA reloaded", NumberFormatter::format(Quantity::deSerialize(json)), "5[kVA]");
        QJsonObject energy;
        evaluate(QStringLiteral("2 kW * 3 h")).serialize(energy);
        expect(__LINE__, "kWh unit name", energy.value(QStringLiteral("unit_name")).toString(), "kWh");
        expect(__LINE__, "kWh typed unit",
               QString::fromUtf8(QJsonDocument(energy.value(QStringLiteral("typed_unit")).toArray()).toJson(QJsonDocument::Compact)),
               "[{\"exp\":1,\"prefix\":\"kilo\",\"unit\":\"watt_hour\"}]");
        const char legacy[] = "{\"dim\":{\"length\":\"2\",\"mass\":\"1\",\"time\":\"-2\"},\"unit\":{\"value\":\"3600000\"},"
                              "\"unit_name\":\"kWh\",\"val\":\"18000000\"}";
        const Quantity old = Quantity::deSerialize(QJsonDocument::fromJson(legacy).object());
        expect(__LINE__, "legacy kWh", NumberFormatter::format(old), "5[kWh]");
        const char earlier[] = "{\"dim\":{\"length\":\"2\",\"mass\":\"1\",\"time\":\"-2\"},\"unit\":{\"value\":\"3600000\"},"
                               "\"unit_name\":\"kWh\",\"unit_origin\":\"typed\",\"val\":\"18000000\","
                               "\"typed_unit\":[{\"unit\":\"kilowatt_hour\",\"exp\":1}]}";
        expect(__LINE__, "earlier kWh typed unit",
               typedUnitSummary(Quantity::deSerialize(QJsonDocument::fromJson(earlier).object())), "[kWh] -> [kWh]");

        Session older;
        QJsonObject file;
        older.serialize(file);
        QJsonObject unit;
        unit[QStringLiteral("id")] = QStringLiteral("VA");
        QJsonObject quantity;
        evaluate(QStringLiteral("2 W")).serialize(quantity);
        unit[QStringLiteral("qty")] = quantity;
        file[QLatin1String(SessionJsonKeys::Units)] = QJsonArray{unit};
        Session restored;
        ++eval_total_tests;
        if (!restored.deSerialize(file, false)) {
            failure(__LINE__, QStringLiteral("older session"), QStringLiteral("not read"), QStringLiteral("read"));
        } else {
            Evaluator* restoredEval = restored.evaluator();
            restoredEval->setExpression(QStringLiteral("3 VA"));
            const Quantity value = restoredEval->evalUpdateAns();
            ++eval_total_tests;
            if (value.numericValue() != CNumber(6))
                failure(__LINE__, QStringLiteral("saved user unit VA"), CMath::format(value.numericValue()), QStringLiteral("6"));
            // The saved VA is 2 W, so it adds to watts, converts with its own
            // scale, has no typed unit and is never taken for the built-in
            // VA, also by the named-unit caches, which the built-in VA in the
            // main session uses before and after.
            const auto inRestored = [&](const char* expression) {
                restoredEval->setExpression(restoredEval->autoFix(QString::fromUtf8(expression)));
                const Quantity result = restoredEval->evalUpdateAns();
                return restoredEval->error().isEmpty() ? NumberFormatter::format(result) : restoredEval->error();
            };
            expect(__LINE__, "built-in VA/W before", si("3 VA / 1 W"), u8"3[VA·W⁻¹]");
            for (const char mode : modes) {
                setRuntimeResultUnits(mode);
                expect(__LINE__, "saved VA shown", inRestored("3 VA"), "6[W]");
                expect(__LINE__, "saved VA + kW", inRestored("1 kW + 3 VA"), "1.006[kW]");
                expect(__LINE__, "kW -> saved VA", inRestored("1 kW -> VA"), "500[VA]");
                expect(__LINE__, "saved VA / W", inRestored("3 VA / 1 W"), "6");
                expect(__LINE__, "saved VA / V", inRestored("3 VA / 1 V"), "6[A]");
                expect(__LINE__, "saved VA²/VA", inRestored("(3 VA)^2 / (1 VA)"), "18[W]");
                expect(__LINE__, "saved VA + var", inRestored("1 var + 3 VA"),
                       "dimension mismatch - quantities with different dimensions cannot be compared, added, etc.");
            }
            setRuntimeResultUnits(Settings::ResultUnitsSi);
            restoredEval->setExpression(QStringLiteral("3 VA"));
            expect(__LINE__, "saved VA typed unit", typedUnitSummary(restoredEval->evalUpdateAns()), "unsupported");
            expect(__LINE__, "built-in VA/W after", si("3 VA / 1 W"), u8"3[VA·W⁻¹]");
            expect(__LINE__, "built-in kW + VA after", si("1 kW + 3 VA"), mismatch);
        }
    }

    // A user unit is never taken for the built-in unit with its name: not
    // with exactly the built-in scale, as a conversion to a user unit has no
    // typed unit, not with a scale that differs in the 31st digit, and not
    // with a clearly different scale. A conversion to the built-in VA is, and
    // so is a quantity from an older session with the name VA and exactly the
    // built-in scale, which nothing can tell apart.
    for (const char* definition : {"1 W", "1.000000000000000000000000000001 W", "2 W"}) {
        Session older;
        QJsonObject file;
        older.serialize(file);
        QJsonObject unit;
        unit[QStringLiteral("id")] = QStringLiteral("VA");
        QJsonObject quantity;
        evaluate(QString::fromUtf8(definition)).serialize(quantity);
        unit[QStringLiteral("qty")] = quantity;
        file[QLatin1String(SessionJsonKeys::Units)] = QJsonArray{unit};
        Session restored;
        ++eval_total_tests;
        if (!restored.deSerialize(file, false)) {
            failure(__LINE__, QString::fromUtf8(definition), QStringLiteral("not read"), QStringLiteral("read"));
            continue;
        }
        Evaluator* userEval = restored.evaluator();
        const auto inUser = [userEval](const char* expression) {
            userEval->setExpression(userEval->autoFix(QString::fromUtf8(expression)));
            const Quantity result = userEval->evalUpdateAns();
            return userEval->error().isEmpty() ? NumberFormatter::format(result) : userEval->error();
        };
        const QString what = QStringLiteral("VA = ") + QString::fromUtf8(definition) + QStringLiteral(": ");
        expect(__LINE__, qPrintable(what + QStringLiteral("(kW -> VA) + kW")), inUser("(1 kW -> VA) + 1 kW"), "2[kW]");
        expect(__LINE__, qPrintable(what + QStringLiteral("kW + (kW -> VA)")), inUser("1 kW + (1 kW -> VA)"), "2[kW]");
        expect(__LINE__, qPrintable(what + QStringLiteral("(kW -> VA) / W")), inUser("(1 kW -> VA) / 1 W"), "1000");
        expect(__LINE__, qPrintable(what + QStringLiteral("(kW -> VA) / V")), inUser("(1 kW -> VA) / 1 V"), "1[kA]");
        expect(__LINE__, qPrintable(what + QStringLiteral("built-in (kW -> VA) + kW")), si("(1 kW -> VA) + 1 kW"), mismatch);
        expect(__LINE__, qPrintable(what + QStringLiteral("built-in (kW -> VA) / W")), si("(1 kW -> VA) / 1 W"),
               u8"1000[VA·W⁻¹]");
    }
    {
        // A user unit keeps its own scale through powers.
        Session older;
        QJsonObject file;
        older.serialize(file);
        QJsonObject unit;
        unit[QStringLiteral("id")] = QStringLiteral("VA");
        QJsonObject quantity;
        evaluate(QStringLiteral("2 W")).serialize(quantity);
        unit[QStringLiteral("qty")] = quantity;
        file[QLatin1String(SessionJsonKeys::Units)] = QJsonArray{unit};
        Session restored;
        if (restored.deSerialize(file, false)) {
            Evaluator* userEval = restored.evaluator();
            userEval->setExpression(QStringLiteral("(1 kW -> VA)^2"));
            expect(__LINE__, "(kW -> saved VA)^2", NumberFormatter::format(userEval->evalUpdateAns()), u8"250000[VA²]");
        }
        const Quantity kilowatt = evaluate(QStringLiteral("1 kW"));
        const auto legacyVA = [](const char* scale) {
            const QByteArray json = QByteArray("{\"dim\":{\"length\":\"2\",\"mass\":\"1\",\"time\":\"-3\"},"
                                               "\"val\":\"1000\",\"unit\":{\"value\":\"")
                + scale + "\"},\"unit_name\":\"VA\"}";
            return Quantity::deSerialize(QJsonDocument::fromJson(json).object());
        };
        ++eval_total_tests;
        if (!(legacyVA("1") + kilowatt).isNan())
            failure(__LINE__, QStringLiteral("older VA + kW"), QStringLiteral("added"), QStringLiteral("refused"));
        ++eval_total_tests;
        if ((legacyVA("1.000000000000000000000000000001") + kilowatt).isNan())
            failure(__LINE__, QStringLiteral("older nearly VA + kW"), QStringLiteral("refused"), QStringLiteral("added"));
    }

    // The display settings never change a stored result, also for these units.
    for (const char* expression : {"12 W * 2 h", "2500 mAh", "1000 VA", "1 kvar * 2", "5 kWh", "2 A * 3 h",
                                   "1 VA -> W", "(3 var)^2 / (1 var)", "(3 var)^2 / (1 VA)", "1 W / 1 VA",
                                   "1 kWh / 1 kVA", "2 VA / 1 V", "(1 W / 1 VA)^2", "6000 kWh", "1500 Wh",
                                   "2 VA / 1 A", "2 Hz / 1 Bq", "3 mGy / 1 Sv", "(1 N*m)^2", "2 kW * 3 s",
                                   "2 MPa * 3 L"}) {
        QStringList states;
        for (const char mode : modes) {
            for (const bool scaling : {true, false}) {
                setRuntimeResultUnits(mode);
                setRuntimeAutoScaleUnitPrefixes(scaling);
                QString state;
                evaluate(QString::fromUtf8(expression));
                for (const char* step : {"ans", "numval(ans)", "round(ans)", "ceil(ans)", "floor(ans)",
                                         "trunc(ans)", "roundeven(ans)", "ans * 2"}) {
                    eval->setExpression(QString::fromUtf8(step));
                    QJsonObject json;
                    eval->evalNoAssign().serialize(json);
                    QJsonObject reloaded;
                    Quantity::deSerialize(json).serialize(reloaded);
                    state += QString::fromUtf8(QJsonDocument(json).toJson(QJsonDocument::Compact))
                        + QString::fromUtf8(QJsonDocument(reloaded).toJson(QJsonDocument::Compact));
                }
                states << state;
            }
        }
        setRuntimeResultUnits(Settings::ResultUnitsSi);
        setRuntimeAutoScaleUnitPrefixes(true);
        const qsizetype combinations = states.size();
        ++eval_total_tests;
        if (states.removeDuplicates() != combinations - 1)
            failure(__LINE__, QString::fromUtf8(expression), QStringLiteral("depends on a display setting"),
                    QStringLiteral("the same state"));
    }
}

// Semantic unit families and mixed power units. Sums of W, VA and var, of Hz
// and Bq, and of Gy and Sv fail whatever the prefixes; products and quotients
// with VA or var keep their composite unit; kWh never takes another prefix.
void test_units_semantic_families()
{
    const auto failure = [](int line, const QString& what, const QString& result, const QString& expected) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << line << "]\t" << qPrintable(what) << "\t[NEW]" << endl
             << "\tResult   : " << qPrintable(result) << endl
             << "\tExpected : " << qPrintable(expected) << endl;
    };
    const auto evaluate = [](const QString& expression) {
        eval->setExpression(eval->autoFix(expression));
        return eval->evalUpdateAns();
    };
    const auto display = [](const Quantity& value, char mode, bool scaling, char notation) {
        setRuntimeResultUnits(mode);
        setRuntimeAutoScaleUnitPrefixes(scaling);
        QString result = NumberFormatter::format(value, notation, -1, false, 0);
        setRuntimeResultUnits(Settings::ResultUnitsSi);
        setRuntimeAutoScaleUnitPrefixes(true);
        result.replace(QString::fromUtf8("−"), "-");
        return result;
    };
    const auto shown = [&](const char* expression, char mode, bool scaling, char notation) {
        const Quantity value = evaluate(QString::fromUtf8(expression));
        return eval->error().isEmpty() ? display(value, mode, scaling, notation) : QStringLiteral("ERROR");
    };
    const auto expect = [&](int line, const QString& what, const QString& result, const char* expected) {
        ++eval_total_tests;
        if (result != QString::fromUtf8(expected))
            failure(line, what, result, QString::fromUtf8(expected));
    };
    const char modes[] = {Settings::ResultUnitsSi, Settings::ResultUnitsTyped, Settings::ResultUnitsBoth};
    const auto inMode = [](const char* expression, char mode, const char* extra = "") -> QString {
        return QString::fromUtf8(expression) + QStringLiteral(" (") + QChar(mode) + QString::fromUtf8(extra)
            + QStringLiteral(")");
    };
    struct Case {
        const char* expression;
        const char* expected;
    };

    // Only the same unit cancels, with any prefix; VA / V is A and VA / A is
    // V, never for var. Any other product or quotient with VA or var keeps all
    // its units, and so do Hz with Bq and Gy with Sv, in every mode, even when
    // the result has no dimension.
    const Case composites[] = {
        {"(3 var)^2 / (1 VA)", "9[var²·VA⁻¹]"},
        {"1 kWh / 1 kVA", "1[kWh·kVA⁻¹]"},
        {"1 W / 1 VA", "1[W·VA⁻¹]"},
        {"1 VA / 1 W", "1[VA·W⁻¹]"},
        {"1 var / 1 VA", "1[var·VA⁻¹]"},
        {"1 kW / 1 kvar", "1[kW·kvar⁻¹]"},
        {"1 kvar * 1 kvar / 1 kVA", "1[kvar²·kVA⁻¹]"},
        {"2 VA / 1 A", "2[V]"},
        {"2 kVA / 1 A", "2[kV]"},
        {"2 VA / 1 kA", "2[mV]"},
        {"2 kVA / 1 kA", "2[V]"},
        {"2 var / 1 A", "2[var·A⁻¹]"},
        {"3 var / 1 V", "3[var·V⁻¹]"},
        {"1 VA / 1 var", "1[VA·var⁻¹]"},
        {"1 Hz / 1 Bq", "1[Hz·Bq⁻¹]"},
        {"1 Bq / 1 Hz", "1[Bq·Hz⁻¹]"},
        {"1 Gy / 1 Sv", "1[Gy·Sv⁻¹]"},
        {"1 kHz / 1 kBq", "1[kHz·kBq⁻¹]"},
        {"1 mGy / 1 Sv", "1[mGy·Sv⁻¹]"},
        {"1 Hz * 1 Bq", "1[Hz·Bq]"},
        {"1 Hz / 1 Bq * 1 kg", "1[Hz·kg·Bq⁻¹]"},
        {"1 kHz / 1 Hz", "1000"},
        {"1 kBq / 1 Bq", "1000"},
        {"1 Gy / 1 Gy", "1"},
        {"1 Gy / 1 mGy", "1000"},
        {"2 Hz * 3 s", "6"},
        {"2 Hz * 3 m", "6[m·s⁻¹]"},
        {"2 Gy * 3 kg", "6[J]"},
        {"1 VA / (1 m * 1 m)", "1[VA·m⁻²]"},
        {"1 VA / 1 VA", "1"},
        {"1 kVA / 1 VA", "1000"},
        {"(3 var)^2 / (1 var)", "9[var]"},
        {"(2 kVA)^2 / (1 kVA)", "4[kVA]"},
        {"1 VA * 1 h / 1 s", "3.6[kVA]"},
        {"2 VA / 1 V", "2[A]"},
        {"2 kVA / 1 kV", "2[A]"},
        {"2 VA / 1 mV", "2[kA]"},
        {"2 W / 1 V", "2[A]"},
        {"12 V * 2 A", "24[W]"},
    };
    for (const Case& c : composites) {
        for (const char mode : modes)
            expect(__LINE__, inMode(c.expression, mode), shown(c.expression, mode, true, 'g'), c.expected);
    }
    expect(__LINE__, "2000 VA / 1 V (no scaling)", shown("2000 VA / 1 V", Settings::ResultUnitsTyped, false, 'g'),
           "2000[A]");

    // The unit notation applies when the result is calculated.
    const char oldStyle = runtimeUnitNegativeExponentStyle();
    setRuntimeUnitNegativeExponentStyle(Settings::UnitNegativeExponentFraction);
    expect(__LINE__, "W/VA (fraction)", shown("1 W / 1 VA", Settings::ResultUnitsSi, true, 'g'), "1[W/VA]");
    expect(__LINE__, "var²/VA (fraction)", shown("(3 var)^2 / (1 VA)", Settings::ResultUnitsSi, true, 'g'),
           "9[var²/VA]");
    expect(__LINE__, "kWh/kVA (fraction)", shown("1 kWh / 1 kVA", Settings::ResultUnitsBoth, true, 'g'),
           "1[kWh/kVA]");
    expect(__LINE__, "Hz/Bq (fraction)", shown("1 Hz / 1 Bq", Settings::ResultUnitsTyped, true, 'g'), "1[Hz/Bq]");
    expect(__LINE__, "W²/VA² (fraction)", shown("(1 W / 1 VA)^2", Settings::ResultUnitsSi, true, 'g'), "1[W²/VA²]");
    expect(__LINE__, "kg²/m⁶ (fraction)", shown("(1 kg/m^3)^2", Settings::ResultUnitsSi, true, 'g'), "1[kg²/m⁶]");
    expect(__LINE__, "N²·m² (fraction)", shown("(1 N*m)^2", Settings::ResultUnitsSi, true, 'g'), "1[N²·m²]");
    expect(__LINE__, "W/VA root (fraction)", shown("sqrt((1 W)^2 / (1 VA)^2)", Settings::ResultUnitsSi, true, 'g'),
           "1[W/VA]");
    setRuntimeUnitNegativeExponentStyle(oldStyle);

    // The composite unit stays through arithmetic, variables, powers and
    // functions that keep the unit, and changes only with the units.
    const Case kept[] = {
        {"pf_mix = 800 W / 1 kVA", "800[W·kVA⁻¹]"},
        {"pf_mix", "800[W·kVA⁻¹]"},
        {"pf_mix * 2", "1600[W·kVA⁻¹]"},
        {"pf_mix + pf_mix", "1600[W·kVA⁻¹]"},
        {"-pf_mix", "-800[W·kVA⁻¹]"},
        {"pf_mix^2", "640000[W²·kVA⁻²]"},
        {"pf_mix * 1 kVA", "800[W]"},
        {"numval(pf_mix)", "800"},
        {"sqrt(pf_mix)", "0.89442719099991587856"},
        {"q_mix = (3 kvar)^2 / (1 kVA)", "9[kvar²·kVA⁻¹]"},
        {"q_mix * 2", "18[kvar²·kVA⁻¹]"},
        {"q_mix -> var", "9000[var]"},
        {"q_mix -> W", "9000[W]"},
        {"(1 W / 1 VA)^2", "1[W²·VA⁻²]"},
        {"(1 W / 1 VA)^-1", "1[VA·W⁻¹]"},
        {"(1 kWh / 1 kVA)^2", "1[kWh²·kVA⁻²]"},
        {"(2 VA * 1 h)^2", "4[VA²·h²]"},
        {"sqrt((2 VA)^2 / (1 W)^2)", "2[VA·W⁻¹]"},
        {"cbrt(8 VA^3)", "2[VA]"},
        {"root(3; 8 VA^3)", "2[VA]"},
        {"sqrt(1 W / 1 VA)", "1"},
        {"hb_mix = 2 Hz / 1 Bq", "2[Hz·Bq⁻¹]"},
        {"hb_mix", "2[Hz·Bq⁻¹]"},
        {"hb_mix * 3", "6[Hz·Bq⁻¹]"},
        {"hb_mix + hb_mix", "4[Hz·Bq⁻¹]"},
        {"-hb_mix", "-2[Hz·Bq⁻¹]"},
        {"hb_mix^2", "4[Hz²·Bq⁻²]"},
        {"hb_mix^-1", "0.5[Bq·Hz⁻¹]"},
        {"sqrt(hb_mix^2)", "2[Hz·Bq⁻¹]"},
        {"sqrt(hb_mix)", "1.4142135623730950488"},
        {"hb_mix * 1 Bq", "2[Hz]"},
        {"hb_mix * 1 Bq / 1 Hz", "2"},
        {"numval(hb_mix)", "2"},
        {"round(hb_mix)", "2[Hz·Bq⁻¹]"},
        {"gs_mix = 3 mGy / 1 Sv", "3[mGy·Sv⁻¹]"},
        {"gs_mix * 1000", "3000[mGy·Sv⁻¹]"},
        {"(1 VA / 1 var)^3", "1[VA³·var⁻³]"},
        {"(2 VA / 1 A)^2", "4[V²]"},
        // Powers and roots raise every unit of a composite unit.
        {"(1 N*m)^2", "1[N²·m²]"},
        {"(1 N*m)^-1", "1[N⁻¹·m⁻¹]"},
        {"(2 W*s)^2", "4[W²·s²]"},
        {"(1 kg/m^3)^2", "1[kg²·m⁻⁶]"},
        {"sqrt((1 W)^2 / (1 VA)^2)", "1[W·VA⁻¹]"},
        {"(1[J/m^3])^2", "1[J²·m⁻⁶]"},
        {"(36 kph)^2", "1296[kph²]"},
        {"(1 km^2)^2", "1[km⁴]"},
        {"(1 kWh)^2", "1[kWh²]"},
        {"sqrt(16 m^4)", "4[m²]"},
        // A power that is not whole for every unit keeps the SI form.
        {"sqrt(2 W*s)", "1.4142135623730950488[kg^(1/2)·m·s⁻¹]"},
    };
    for (const Case& c : kept) {
        for (const char mode : modes)
            expect(__LINE__, inMode(c.expression, mode), shown(c.expression, mode, true, 'g'), c.expected);
    }
    for (const char* name : {"pf_mix", "q_mix", "hb_mix", "gs_mix"})
        eval->unsetVariable(QString::fromUtf8(name));

    // N·m, Pa·m³, W·s and C·V follow the same rule with any prefixes. The W·s
    // unit keeps its exact scale and takes no automatic prefix.
    const Case rules[] = {
        {"2 W * 3 s", "6[W·s]"},
        {"2 kW * 3 s", "6000[W·s]"},
        {"3 s * 2 kW", "6000[W·s]"},
        {"2 kW * 3 ms", "6[W·s]"},
        {"2 mW * 3 ks", "6[W·s]"},
        {"2000 W * 3 s", "6000[W·s]"},
        {"(1 kW*s)^2", "1000000[W²·s²]"},
        {"2 Pa * 3 m^3", "6[J]"},
        {"2 kPa * 3 m^3", "6[kJ]"},
        {"2 kPa * 3 cm^3", "6[mJ]"},
        {"2 MPa * 3 L", "6[kJ]"},
        {"2 kPa * 3 L", "6[J]"},
        {"2 C * 3 V", "6[J]"},
        {"2 mC * 3 kV", "6[J]"},
        {"3 kV * 2 C", "6[kJ]"},
        {"2 kN * 3 m", "6000[N·m]"},
        {"2 kN * 3 cm", "60[N·m]"},
        {"2 W * 3 h", "6[Wh]"},
        {"2 kW * 3 h", "6[kWh]"},
        {"2 mA * 3 h", "6[mAh]"},
    };
    for (const Case& c : rules) {
        for (const char mode : modes)
            expect(__LINE__, inMode(c.expression, mode), shown(c.expression, mode, true, 'g'), c.expected);
    }
    expect(__LINE__, "kPa·m³ (no scaling)", shown("2 kPa * 3 m^3", Settings::ResultUnitsTyped, false, 'g'), "6000[J]");
    expect(__LINE__, "kPa·cm³ (no scaling)", shown("2 kPa * 3 cm^3", Settings::ResultUnitsSi, false, 'g'), "0.006[J]");
    expect(__LINE__, "kW·s (no scaling)", shown("2 kW * 3 s", Settings::ResultUnitsBoth, false, 'g'), "6000[W·s]");

    // Every numeric format keeps the composite unit, every result except
    // rational ones gives the same value pasted back, and sessions keep it.
    // A unit typed only as SI units without a prefix shows as in SI, so
    // N²·m² pasted back shows as J², with the same value.
    struct FormatCase {
        const char* expression;
        const char* expected;
        const char* pasted;
    };
    const FormatCase formats[] = {
        {"(3 var)^2 / (1 VA)", "var²·VA⁻¹", nullptr},
        {"1 kWh / 4 kVA", "kWh·kVA⁻¹", nullptr},
        {"1 W / 4 VA", "W·VA⁻¹", nullptr},
        {"1 kvar * 1 kvar / 4 kVA", "kvar²·kVA⁻¹", nullptr},
        {"(1 W / 2 VA)^2", "W²·VA⁻²", nullptr},
        {"2 VA / 1 V", "A", nullptr},
        {"2 VA / 1 A", "V", nullptr},
        {"1 VA / 4 var", "VA·var⁻¹", nullptr},
        {"2 Hz / 1 Bq", "Hz·Bq⁻¹", nullptr},
        {"3 mGy / 4 Sv", "mGy·Sv⁻¹", nullptr},
        {"(2 W*s)^2", "W²·s²", nullptr},
        {"2 kW * 3 s", "W·s", nullptr},
        {"(1 N*m)^2", "N²·m²", "J²"},
        {"(4 N*m)^-1", "N⁻¹·m⁻¹", "J⁻¹"},
    };
    for (const FormatCase& c : formats) {
        const QString expression = QString::fromUtf8(c.expression);
        const Quantity reference = evaluate(expression);
        const QString unit = QString::fromUtf8("[") + QString::fromUtf8(c.expected) + QString::fromUtf8("]");
        const QString pastedUnit = c.pasted ? QString::fromUtf8("[") + QString::fromUtf8(c.pasted) + QString::fromUtf8("]")
                                            : unit;
        for (const char notation : {'g', 'f', 'e', 'n', 'r', 'h', 'o', 'b'}) {
            const QString text = display(reference, Settings::ResultUnitsSi, true, notation);
            const QString what = expression + QStringLiteral(" (") + QChar(notation) + QStringLiteral(")");
            ++eval_total_tests;
            if (!text.endsWith(unit))
                failure(__LINE__, what, text, QStringLiteral("a result in ") + unit);
            if (notation == 'r')
                continue;
            const Quantity pasted = evaluate(text);
            const CNumber difference = pasted.numericValue() - reference.numericValue();
            ++eval_total_tests;
            const bool same = eval->error().isEmpty() && pasted.sameDimension(reference)
                && (difference.isZero()
                    || HMath::abs(difference.real) < HMath::abs(reference.numericValue().real) * HNumber("1e-18"));
            if (!same || display(pasted, Settings::ResultUnitsSi, true, 'g').indexOf(pastedUnit) < 0)
                failure(__LINE__, what + QStringLiteral(" pasted"), text + QStringLiteral(" ") + eval->error(),
                        QStringLiteral("the same value and unit"));
        }
        QJsonObject json;
        reference.serialize(json);
        const Quantity reloaded = Quantity::deSerialize(json);
        for (const char mode : modes) {
            for (const bool scaling : {true, false}) {
                expect(__LINE__, inMode(c.expression, mode, scaling ? ", reloaded" : ", reloaded, no scaling"),
                       display(reloaded, mode, scaling, 'g'),
                       qUtf8Printable(display(reference, mode, scaling, 'g')));
            }
        }
        expect(__LINE__, expression + QStringLiteral(" reloaded"), display(reloaded, Settings::ResultUnitsTyped, true, 'g'),
               qUtf8Printable(display(reference, Settings::ResultUnitsSi, true, 'g')));
    }

    // Sums of W, VA and var, of Hz and Bq, and of Gy and Sv fail whatever
    // their prefixes, aliases or order, also after a cancellation.
    for (const char* expression : {"1 Hz + 1 Bq", "1 kHz + 1 kBq", "1 Hz + 1 kBq", "1 MHz + 1 Bq",
                                   "1 Gy + 1 Sv", "1 mGy + 1 mSv", "1 kW + 1 kVA", "1 W + 1 kvar",
                                   "1 kVA + 1 kvar", "1 Bq + 1 Hz", "1 mSv + 1 Gy", "1 kBq + 1 MHz",
                                   "1 hertz + 1 becquerel", "1 kilohertz + 1 kBq", "1 kHz - 1 kBq",
                                   "1 mGy - 1 mSv", "1 Hz - 1 Bq", "1 kW - 1 kvar", "1 kvar - 1 VA",
                                   "1 kHz - 1 kHz + 1 kBq", "2 Hz - 1 Hz - 1 Bq", "1 kHz + 1 kBq - 1 kBq",
                                   "1 mGy - 1 mGy + 1 mSv", "sum(1 kHz; 1 kBq)", "sum(1 mGy; 1 mSv)",
                                   "sqrt(4 kVA^2) + 1 kW", "(2 kVA)^2 / (1 kVA) + 1 kW",
                                   "(1 Hz / 1 Bq) * 1 Bq + 1 Bq"}) {
        for (const char mode : modes)
            expect(__LINE__, inMode(expression, mode), shown(expression, mode, true, 'g'), "ERROR");
    }
    const Case sums[] = {
        {"1 Hz + 1 kHz", "1.001[kHz]"},
        {"1 Bq + 1 kBq", "1.001[kBq]"},
        {"1 Gy + 1 mGy", "1.001[Gy]"},
        {"1 Sv + 1 mSv", "1.001[Sv]"},
        {"1 W + 1 kW", "1.001[kW]"},
        {"1 VA + 1 kVA", "1.001[kVA]"},
        {"1 var + 1 kvar", "1.001[kvar]"},
        {"1 kilohertz + 1 Hz", "1.001[kHz]"},
        {"2 kBq - 1 kBq", "1[kBq]"},
        {"1 Gy - 1 mGy", "999[mGy]"},
        {"1 kHz - 1 kHz", "0[kHz]"},
    };
    for (const Case& c : sums) {
        for (const char mode : modes)
            expect(__LINE__, inMode(c.expression, mode), shown(c.expression, mode, true, 'g'), c.expected);
    }

    // kWh never takes another prefix automatically, also when it comes from
    // kW·h or a session. Other watt hours take readable prefixes.
    const Case energy[] = {
        {"6000 kWh", "6000[kWh]"},
        {"0.5 kWh", "0.5[kWh]"},
        {"6000 kilowatt_hour", "6000[kWh]"},
        {"2000 kW * 3 h", "6000[kWh]"},
        {"2 kW * 0.25 h", "0.5[kWh]"},
        {"1 kWh * 6000", "6000[kWh]"},
        {"6000 kWh + 1 Wh", "6000.001[kWh]"},
        {"1 Wh + 6000 kWh", "6000.001[kWh]"},
        {"1500 Wh", "1.5[kWh]"},
        {"6000000 Wh", "6[MWh]"},
        {"0.002 Wh", "2[mWh]"},
        {"1000 MWh", "1[GWh]"},
        {"6000 kWh -> MWh", "6[MWh]"},
        {"6000 kWh -> Wh", "6000000[Wh]"},
    };
    for (const Case& c : energy) {
        for (const char mode : modes)
            expect(__LINE__, inMode(c.expression, mode), shown(c.expression, mode, true, 'g'), c.expected);
    }
    expect(__LINE__, "6000 kWh (no scaling)", shown("6000 kWh", Settings::ResultUnitsBoth, false, 'g'), "6000[kWh]");
    expect(__LINE__, "1500 Wh (no scaling)", shown("1500 Wh", Settings::ResultUnitsBoth, false, 'g'), "1500[Wh]");
    expect(__LINE__, "6000 kWh (e)", shown("6000 kWh", Settings::ResultUnitsTyped, true, 'e'), "6e3[kWh]");
    expect(__LINE__, "6000 kWh (n)", shown("6000 kWh", Settings::ResultUnitsSi, true, 'n'), "6e3[kWh]");
    for (const char* expression : {"6000 kWh", "2000 kW * 3 h"}) {
        QJsonObject json;
        evaluate(QString::fromUtf8(expression)).serialize(json);
        const Quantity reloaded = Quantity::deSerialize(json);
        for (const char mode : modes) {
            for (const bool scaling : {true, false})
                expect(__LINE__, inMode(expression, mode, ", reloaded"), display(reloaded, mode, scaling, 'g'), "6000[kWh]");
        }
    }
    // A typed unit of watt hours with kilo shows in kWh as well, and older
    // sessions with the kWh or kilowatt_hour name read as kWh.
    const char energyDimension[] = "\"dim\":{\"length\":\"2\",\"mass\":\"1\",\"time\":\"-2\"},\"val\":\"21600000000\"";
    const QByteArray typedOnly = QByteArray("{") + energyDimension
        + ",\"typed_unit\":[{\"unit\":\"watt_hour\",\"prefix\":\"kilo\",\"exp\":1}]}";
    const QByteArray legacyName = QByteArray("{") + energyDimension
        + ",\"unit\":{\"value\":\"3600000\"},\"unit_name\":\"kWh\"}";
    const QByteArray legacyLongName = QByteArray("{") + energyDimension
        + ",\"unit\":{\"value\":\"3600000\"},\"unit_name\":\"kilowatt_hour\"}";
    const Quantity fromTyped = Quantity::deSerialize(QJsonDocument::fromJson(typedOnly).object());
    const Quantity fromName = Quantity::deSerialize(QJsonDocument::fromJson(legacyName).object());
    const Quantity fromLongName = Quantity::deSerialize(QJsonDocument::fromJson(legacyLongName).object());
    for (const bool scaling : {true, false}) {
        expect(__LINE__, "typed watt_hour kilo (t)", display(fromTyped, Settings::ResultUnitsTyped, scaling, 'g'), "6000[kWh]");
        expect(__LINE__, "typed watt_hour kilo (b)", display(fromTyped, Settings::ResultUnitsBoth, scaling, 'g'), "6000[kWh]");
        for (const char mode : modes) {
            expect(__LINE__, inMode("legacy kWh", mode), display(fromName, mode, scaling, 'g'), "6000[kWh]");
            expect(__LINE__, inMode("legacy kilowatt_hour", mode), display(fromLongName, mode, scaling, 'g'), "6000[kWh]");
        }
    }
    expect(__LINE__, "typed watt_hour kilo (s)", display(fromTyped, Settings::ResultUnitsSi, true, 'g'), "21.6[GJ]");

    // Results in SI, As typed and Both for the units of the closing review.
    struct ModeCase {
        const char* expression;
        const char* si;
        const char* typed;
        const char* both;
    };
    const ModeCase closing[] = {
        // VA / A and var
        {"2 VA / 1 A", "2[V]", "2[V]", "2[V]"},
        {"2 kVA / 1 A", "2[kV]", "2[kV]", "2[kV]"},
        {"2 VA / 1 kA", "2[mV]", "2[mV]", "2[mV]"},
        {"2 MVA / 1 kV", "2[kA]", "2[kA]", "2[kA]"},
        {"2 var / 1 A", "2[var·A⁻¹]", "2[var·A⁻¹]", "2[var·A⁻¹]"},
        {"2 var / 1 V", "2[var·V⁻¹]", "2[var·V⁻¹]", "2[var·V⁻¹]"},
        // Dimensionless kinds and same-family cancellation
        {"1 Hz / 1 Bq", "1[Hz·Bq⁻¹]", "1[Hz·Bq⁻¹]", "1[Hz·Bq⁻¹]"},
        {"1 Gy / 1 Sv", "1[Gy·Sv⁻¹]", "1[Gy·Sv⁻¹]", "1[Gy·Sv⁻¹]"},
        {"1 W / 1 VA", "1[W·VA⁻¹]", "1[W·VA⁻¹]", "1[W·VA⁻¹]"},
        {"1 VA / 1 var", "1[VA·var⁻¹]", "1[VA·var⁻¹]", "1[VA·var⁻¹]"},
        {"1 kHz / 1 kBq", "1[kHz·kBq⁻¹]", "1[kHz·kBq⁻¹]", "1[kHz·kBq⁻¹]"},
        {"1 mGy / 1 Sv", "1[mGy·Sv⁻¹]", "1[mGy·Sv⁻¹]", "1[mGy·Sv⁻¹]"},
        {"1 Hz * 1 Bq", "1[Hz·Bq]", "1[Hz·Bq]", "1[Hz·Bq]"},
        {"1 kHz / 1 Hz", "1000", "1000", "1000"},
        {"1 kBq / 1 Bq", "1000", "1000", "1000"},
        {"1 Gy / 1 Gy", "1", "1", "1"},
        {"1 kVA / 1 VA", "1000", "1000", "1000"},
        {"1 Hz * 1 s", "1", "1", "1"},
        {"1 Bq * 1 s", "1", "1", "1"},
        {"(1 Hz / 1 Bq)^2", "1[Hz²·Bq⁻²]", "1[Hz²·Bq⁻²]", "1[Hz²·Bq⁻²]"},
        {"sqrt(1 Hz / 1 Bq)", "1", "1", "1"},
        // Rules with prefixes
        {"2 W * 3 s", "6[W·s]", "6[W·s]", "6[W·s]"},
        {"2 kW * 3 s", "6000[W·s]", "6000[W·s]", "6000[W·s]"},
        {"2 kW * 3 ms", "6[W·s]", "6[W·s]", "6[W·s]"},
        {"3 s * 2 kW", "6000[W·s]", "6000[W·s]", "6000[W·s]"},
        {"2000 W * 3 s", "6000[W·s]", "6000[W·s]", "6000[W·s]"},
        {"2 Pa * 3 m^3", "6[J]", "6[J]", "6[J]"},
        {"2 kPa * 3 m^3", "6[kJ]", "6[kJ]", "6[kJ]"},
        {"2 kPa * 3 cm^3", "6[mJ]", "6[mJ]", "6[mJ]"},
        {"2 Pa * 3 L", "6[mJ]", "6[mJ]", "6[mJ]"},
        {"2 MPa * 3 L", "6[kJ]", "6[kJ]", "6[kJ]"},
        {"2 mC * 3 kV", "6[J]", "6[J]", "6[J]"},
        {"2 kN * 3 m", "6000[N·m]", "6000[N·m]", "6000[N·m]"},
        // Powers and roots of composite units
        {"(1 W / 1 VA)^2", "1[W²·VA⁻²]", "1[W²·VA⁻²]", "1[W²·VA⁻²]"},
        {"(1 N*m)^2", "1[N²·m²]", "1[N²·m²]", "1[N²·m²]"},
        {"(2 W*s)^2", "4[W²·s²]", "4[W²·s²]", "4[W²·s²]"},
        {"(1 kg/m^3)^2", "1[kg²·m⁻⁶]", "1[kg²·m⁻⁶]", "1[kg²·m⁻⁶]"},
        {"sqrt((1 W)^2 / (1 VA)^2)", "1[W·VA⁻¹]", "1[W·VA⁻¹]", "1[W·VA⁻¹]"},
        {"(1 N*m)^-1", "1[N⁻¹·m⁻¹]", "1[N⁻¹·m⁻¹]", "1[N⁻¹·m⁻¹]"},
        {"(1 kW*s)^2", "1000000[W²·s²]", "1000000[W²·s²]", "1000000[W²·s²]"},
        {"sqrt(2 W*s)", "1.4142135623730950488[kg^(1/2)·m·s⁻¹]", "1.4142135623730950488[kg^(1/2)·m·s⁻¹]", "1.4142135623730950488[kg^(1/2)·m·s⁻¹]"},
        {"(36 kph)^2", "1296[kph²]", "1296[kph²]", "1296[kph²]"},
        {"(1[J/m^3])^2", "1[J²·m⁻⁶]", "1[J²·m⁻⁶]", "1[J²·m⁻⁶]"},
        {"sqrt(4 kVA^2) + 1 kW", "ERROR", "ERROR", "ERROR"},
        {"(2 kVA)^2 / (1 kVA) + 1 kW", "ERROR", "ERROR", "ERROR"},
    };
    for (const ModeCase& c : closing) {
        const char* expected[] = {c.si, c.typed, c.both};
        for (int m = 0; m < 3; ++m)
            expect(__LINE__, inMode(c.expression, modes[m]), shown(c.expression, modes[m], true, 'g'), expected[m]);
    }
}

void test_units_automatic_prefix_scaling()
{
    // Shows expression with a notation, a precision (-1: automatic) and the
    // automatic prefix setting.
    const auto check = [](int line, const char* expression, char notation, int precision,
                          bool scalePrefixes, const char* expected) {
        ++eval_total_tests;
        setRuntimeAutoScaleUnitPrefixes(scalePrefixes);
        eval->setExpression(QString::fromUtf8(expression));
        const Quantity value = eval->evalUpdateAns();
        QString result = !eval->error().isEmpty() ? eval->error()
            : NumberFormatter::format(value, notation, precision, false, 0);
        setRuntimeAutoScaleUnitPrefixes(true);
        result.replace(QString::fromUtf8("−"), "-");
        if (result != QString::fromUtf8(expected)) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << line << "]\t" << expression << " (" << notation << precision
                 << (scalePrefixes ? "" : ", no scaling") << ")\t[NEW]" << endl
                 << "\tResult   : " << qPrintable(result) << endl
                 << "\tExpected : " << expected << endl;
        }
    };
    const auto on = [&](int line, const char* expression, const char* expected) {
        check(line, expression, 'g', -1, true, expected);
    };
    const auto off = [&](int line, const char* expression, const char* expected) {
        check(line, expression, 'g', -1, false, expected);
    };

    // The setting changes the display only.
    on(__LINE__, "2000 W", "2[kW]");
    off(__LINE__, "2000 W", "2000[W]");
    on(__LINE__, "0.0005 kW", "500[mW]");
    off(__LINE__, "0.0005 kW", "0.0005[kW]");
    on(__LINE__, "0.5 km", "500[m]");
    off(__LINE__, "0.5 km", "0.5[km]");
    on(__LINE__, "2000 mA", "2[A]");
    off(__LINE__, "2000 mA", "2000[mA]");
    on(__LINE__, "0.002 kg", "2[g]");
    off(__LINE__, "0.002 kg", "0.002[kg]");
    off(__LINE__, "1 mV / 1 Ω", "0.001[A]");
    off(__LINE__, "2 kΩ * 3 mA", "6[V]");
    off(__LINE__, "250 cm", "250[cm]");
    on(__LINE__, "numval(2000 W)", "2000");
    off(__LINE__, "numval(2000 W)", "2000");
    off(__LINE__, "numval(round(1234.5 W))", "1235");
    off(__LINE__, "2000 W -> kW", "2[kW]");
    on(__LINE__, "2000 W -> W", "2000[W]");
    on(__LINE__, "2 * (2000 W -> W)", "4000[W]");

    // Mass never goes above kg, at any power; a typed prefix stays.
    on(__LINE__, "2000 kg", "2000[kg]");
    on(__LINE__, "2000000 g", "2000[kg]");
    on(__LINE__, "2 Mg", "2[Mg]");
    on(__LINE__, "0.000001 kg^2", u8"0.000001[kg²]");
    on(__LINE__, "1000000 kg^2", u8"1000000[kg²]");

    // Area also uses c and d, and its prefixes scale by the power.
    on(__LINE__, "0.000002 m^2", u8"2[mm²]");
    on(__LINE__, "0.002 m^2", u8"20[cm²]");
    on(__LINE__, "0.02 m^2", u8"2[dm²]");
    on(__LINE__, "5000000 m^2", u8"5[km²]");
    on(__LINE__, "50000 m^2", u8"50000[m²]");
    on(__LINE__, "100 cm^2", u8"100[cm²]");
    on(__LINE__, "0.000002 km^2", u8"2[m²]");
    on(__LINE__, "2 km^2", u8"2[km²]");
    off(__LINE__, "0.000002 m^2", u8"0.000002[m²]");
    // Volumes keep their litre rules.
    on(__LINE__, "0.002 m^3", "2[L]");
    on(__LINE__, "(2 cm)^3", u8"8[cm³]");

    // A value that rounds up on screen moves to the next prefix.
    check(__LINE__, "999.9996 mA", 'f', 3, true, "1.000[A]");
    check(__LINE__, "999.9996 mA", 'f', 6, true, "999.999600[mA]");
    check(__LINE__, "999.9996 mA", 'e', 5, true, "1.00000e0[A]");
    check(__LINE__, "999.996 W", 'f', 2, true, "1.00[kW]");
    check(__LINE__, "999999.7 mm^2", 'e', 4, true, u8"1.0000e0[m²]");
    check(__LINE__, "999999.7 mm^2", 'f', 6, true, u8"99.999970[dm²]");
    check(__LINE__, "-999.9996 mA", 'f', 3, true, "-1.000[A]");
    check(__LINE__, "999.9996 mA", 'f', 3, false, "1000.000[mA]");
    // Past the prefix range the unprefixed unit is used.
    on(__LINE__, "1e-30 W", "1[qW]");
    on(__LINE__, "1e32 W", "100[QW]");
    check(__LINE__, "1e33 W", 'e', -1, true, "1e33[W]");
    check(__LINE__, "999.9996e30 W", 'e', 5, true, "1.00000e33[W]");
    check(__LINE__, "0.9999996e-30 W", 'e', 5, true, "1.00000e0[qW]");
    check(__LINE__, "1e-31 W", 'e', -1, true, "1e-31[W]");

    // Notation follows the chosen prefix.
    check(__LINE__, "12500 W", 'e', -1, true, "1.25e1[kW]");
    check(__LINE__, "12500 W", 'n', -1, true, "12.5e0[kW]");
    check(__LINE__, "5000 W", 'e', -1, true, "5e0[kW]");
    check(__LINE__, "0.001 A", 'e', -1, true, "1e0[mA]");
    check(__LINE__, "50000 m^2", 'e', -1, true, u8"5e4[m²]");
    check(__LINE__, "50000 m^2", 'n', -1, true, u8"50e3[m²]");
    check(__LINE__, "12500 W", 'e', -1, false, "1.25e4[W]");

    // Non-decimal and rational output never picks a prefix.
    check(__LINE__, "2000 W", 'h', -1, true, "0x7D0[W]");
    check(__LINE__, "2 kW", 'h', -1, true, "0x2[kW]");
    check(__LINE__, "2000 W -> kW", 'h', -1, true, "0x2[kW]");
    check(__LINE__, "1/3 kW", 'r', -1, true, "1 / 3[kW]");
    check(__LINE__, "0.001 A", 'r', -1, true, "1 / 1000[A]");

    // Complex values use their magnitude and one prefix for both parts.
    Settings* settings = Settings::instance();
    const bool oldComplexNumbers = settings->complexNumbers;
    const bool oldComplexMode = DMath::complexMode;
    settings->complexNumbers = true;
    DMath::complexMode = true;
    eval->initializeBuiltInVariables();
    on(__LINE__, "(800 + 800i) mA", "(0.8+0.8i)[A]");
    on(__LINE__, "(0.003 + 0.004i) A", "(3+4i)[mA]");
    on(__LINE__, "(1 + 1000i) W", "(0.001+1i)[kW]");
    on(__LINE__, "(0 + 800i) mA", "800i[mA]");
    on(__LINE__, "(-800 - 800i) mA", "(-0.8-0.8i)[A]");
    on(__LINE__, "(1000000 + 1i) mA", "(1+0.000001i)[kA]");
    on(__LINE__, "(0.0000001 + 900i) mA", "(0.0000001+900i)[mA]");
    // The size on screen comes from the parts as they are rounded.
    check(__LINE__, "(707.1 + 707.1i) mA", 'f', 3, true, "(707.100+707.100i)[mA]");
    check(__LINE__, "(707.2 + 707.2i) mA", 'f', 3, true, "(0.707+0.707i)[A]");
    check(__LINE__, "(999.96 + 0.01i) mA", 'f', 1, true, "(1.0+0.0i)[A]");
    // Past the prefix range, in both directions.
    on(__LINE__, "(1e300 + 1e300i) W", "(1e300+1e300i)[W]");
    {
        // Below the smallest prefix the unit stays unprefixed; only the unit
        // is checked here, not how the complex number itself is written.
        ++eval_total_tests;
        eval->setExpression(QStringLiteral("(1e-300 + 1e-300i) W"));
        const QString tiny = NumberFormatter::format(eval->evalUpdateAns());
        if (!tiny.endsWith(QStringLiteral("[W]"))) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\ttiny complex unit\t[NEW]" << endl
                 << "\tResult : " << qPrintable(tiny) << endl;
        }
    }
    settings->complexNumbers = oldComplexNumbers;
    DMath::complexMode = oldComplexMode;
    eval->initializeBuiltInVariables();

    // A typed mass prefix past kg stays only while its value is in range.
    on(__LINE__, "0.002 Mg", "2[kg]");
    on(__LINE__, "2 Mg", "2[Mg]");
    on(__LINE__, "2000 Mg", "2000000[kg]");
    on(__LINE__, "2000 Mg -> Mg", "2000[Mg]");
    on(__LINE__, "numval(2000 Mg)", "2000");
    check(__LINE__, "0.9999996 Mg", 'f', 3, true, "1.000[Mg]");
    // Powers of mass are not scaled; a typed one stays.
    on(__LINE__, "(2 Mg)^2", u8"4[Mg²]");
    on(__LINE__, "numval((2 Mg)^2)", "4");
    // Other typed prefixes past the automatic limits work the same way.
    on(__LINE__, "2 ks", "2[ks]");
    on(__LINE__, "2000 ks", "2000000[s]");
    on(__LINE__, "1 GL", "1[GL]");
    on(__LINE__, "2000 GL", "2000000000000[L]");

    // Computed volumes use litres between µL and ML.
    on(__LINE__, "0.000000001 m^3", u8"1[µL]");
    on(__LINE__, "0.000000000999 m^3", u8"9.99e-10[m³]");
    on(__LINE__, "1000 m^3", "1[ML]");
    on(__LINE__, "1001 m^3", "1.001[ML]");
    on(__LINE__, "1000000 m^3", u8"1000000[m³]");
    on(__LINE__, "1 m^3 -> TL", "0.000000001[TL]");

    // Typed and automatic prefixes stay apart after assignment and scalar
    // steps.
    on(__LINE__, "typedArea = 100 cm^2", u8"100[cm²]");
    on(__LINE__, "typedArea * 3", u8"300[cm²]");
    on(__LINE__, "numval(typedArea * 3)", "300");
    on(__LINE__, "(0.5 km^2) * 2", u8"1[km²]");
    eval->unsetVariable(QStringLiteral("typedArea"));

    // Sexagesimal output never picks a prefix.
    check(__LINE__, "2000 W", 's', -1, true, "2000[W]");

    // Every rounding mode decides the step up, as on screen.
    setRuntimeResultRoundingMode(Settings::ResultRoundingTowardZero);
    check(__LINE__, "999.9996 mA", 'f', 3, true, "999.999[mA]");
    setRuntimeResultRoundingMode(Settings::ResultRoundingTowardPositiveInfinity);
    check(__LINE__, "999.9991 mA", 'f', 3, true, "1.000[A]");
    check(__LINE__, "-999.9996 mA", 'f', 3, true, "-999.999[mA]");
    setRuntimeResultRoundingMode(Settings::ResultRoundingTowardNegativeInfinity);
    check(__LINE__, "-999.9991 mA", 'f', 3, true, "-1.000[A]");
    setRuntimeResultRoundingMode(Settings::ResultRoundingHalfAwayFromZero);

    // A session keeps typed areas.
    for (const char* expression : {"100 cm^2", "2 km^2"}) {
        ++eval_total_tests;
        eval->setExpression(QString::fromUtf8(expression));
        const Quantity typed = eval->evalUpdateAns();
        QJsonObject json;
        typed.serialize(json);
        const Quantity reloaded = Quantity::deSerialize(json);
        if (reloaded.unitName() != typed.unitName()
            || NumberFormatter::format(reloaded) != NumberFormatter::format(typed))
        {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << expression << " (session)\t[NEW]" << endl
                 << "\tUnit : " << qPrintable(reloaded.unitName()) << endl;
        }
    }

    // Changing the setting shows the stored history again, without
    // evaluating it or changing the stored result.
    Session* session = evalSession;
    session->clearHistory();
    eval->setExpression(QStringLiteral("2000 W"));
    const Quantity power = eval->evalUpdateAns();
    session->addHistoryEntry(HistoryEntry(QStringLiteral("2000 W"), power, eval->interpretedExpression()));
    TestableResultDisplay display;
    display.resize(800, 600);
    display.refresh();
    const QString quantitySpace(MathDsl::QuantSp);
    const QString scaledLine = display.document()->findBlockByNumber(1).text();
    setRuntimeAutoScaleUnitPrefixes(false);
    display.rerenderHistory();
    const QString plainLine = display.document()->findBlockByNumber(1).text();
    setRuntimeAutoScaleUnitPrefixes(true);
    display.rerenderHistory();
    const QString againLine = display.document()->findBlockByNumber(1).text();
    const Quantity stored = session->historyEntryAtRef(0).result();
    ++eval_total_tests;
    if (scaledLine != QStringLiteral("= 2") + quantitySpace + QStringLiteral("kW")
        || plainLine != QStringLiteral("= 2000") + quantitySpace + QStringLiteral("W")
        || againLine != scaledLine
        || stored.unitName() != QStringLiteral("watt") || stored.numericValue() != CNumber(2000))
    {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\thistory follows the prefix setting\t[NEW]" << endl
             << "\tLines : " << qPrintable(scaledLine) << " / " << qPrintable(plainLine)
             << " / " << qPrintable(againLine) << endl;
    }
    session->clearHistory();
}

void test_units_derived_si_recognition_and_disambiguation()
{
    CHECK_EVAL("[metre]", "1 metre");
    CHECK_EVAL("[kilogram]", "1 kg");
    CHECK_EVAL("[tonne]", "1 tonne");
    CHECK_EVAL("[t]", "1 t");
    CHECK_EVAL("1[tonne] -> [kilogram]", "1000 kilogram");
    CHECK_EVAL("1[t] -> [kilogram]", "1000 kilogram");
    CHECK_EVAL("1000[kilogram] -> [tonne]", "1 tonne");
    // A sum keeps the coarsest unit of its operands, whatever the size of
    // the result, so later calculations do not depend on that size.
    CHECK_EVAL("2.51 [t] + 3.2 [kg] + 2342.7 [g]", "2.5155427 t");
    CHECK_EVAL("0.00000001 [t] + 3.2 [kg] + 2342.7 [g]", "0.00554271 t");
    CHECK_EVAL("3.2 [kg] + 0.00000001 [t] + 2342.7 [g]", "0.00554271 t");
    CHECK_EVAL("1200 [g] + 0.0005 [t]", "0.0017 t");
    CHECK_EVAL("2 [t] - 500 [kg]", "1.5 t");
    CHECK_EVAL("0.002 [t] - 500 [g]", "0.0015 t");
    CHECK_EVAL("1 [s] + 1 [min] + 1 [h] - 1 [min]", "1.00027777777777777778 h");
    CHECK_EVAL("1 [s] + 1 [min] + 1 [h] - 1.1 [min]", "0.99861111111111111111 h");
    CHECK_EVAL("1 [s] + 1 [min] - 1.1 [min]", "-0.08333333333333333333 min");
    CHECK_EVAL("0.0001 [s] + 0.89999 [ms] + 1 [ns] + 1 [ps]", u8"999.991001 µs");
    CHECK_EVAL("0.0001 [s] + 0.899999 [ms] + 1 [ns] + 1 [ps]", "1.000000001 ms");
    CHECK_EVAL("0.0001 [m] + 0.899999 [mm] + 1 [nm] + 1 [pm]", "1.000000001 mm");
    CHECK_EVAL("0.1 [m]", "100 mm");
    CHECK_EVAL("0.01 [m]", "10 mm");
    CHECK_EVAL("0.001 [m]", "1 mm");
    CHECK_EVAL("0.1 [g]", "100 mg");
    CHECK_EVAL("0.01 [g]", "10 mg");
    CHECK_EVAL("0.001 [g]", "1 mg");
    CHECK_EVAL(QString::fromUtf8("0.0001 [g]"), u8"100 µg");
    CHECK_EVAL("0.1 [L]", "100 mL");
    CHECK_EVAL("0.01 [L]", "10 mL");
    CHECK_EVAL("0.001 [L]", "1 mL");
    CHECK_EVAL(QString::fromUtf8("0.0001 [L]"), u8"100 µL");
    CHECK_EVAL("0.1 [s]", "100 ms");
    CHECK_EVAL("0.01 [s]", "10 ms");
    CHECK_EVAL("0.001 [s]", "1 ms");
    CHECK_EVAL(QString::fromUtf8("0.0001 [s]"), u8"100 µs");
    CHECK_EVAL("0.1 [Pa]", "100 mPa");
    CHECK_EVAL("0.01 [Pa]", "10 mPa");
    CHECK_EVAL("0.001 [Pa]", "1 mPa");
    CHECK_EVAL(QString::fromUtf8("0.0001 [Pa]"), u8"100 µPa");
    CHECK_EVAL("[ps]", "1 ps");
    CHECK_EVAL("1 [ps]", "1 ps");
    CHECK_EVAL(QString::fromUtf8("1 × 10⁻¹² [s]"), "1 ps");
    CHECK_EVAL("[second]", "1 second");
    CHECK_EVAL("[coulomb/second]", "1 ampere");
    CHECK_EVAL("[lumen/steradian]", "1 candela");
    CHECK_EVAL("[1/second]", "1 second⁻¹");
    CHECK_EVAL("[newton*metre]", "1 newton·metre");
    CHECK_EVAL("[newton*metre] -> [joule]", "1 joule");
    CHECK_EVAL("[joule/metre^3] -> [pascal]", "1 pascal");
    CHECK_EVAL("[watt*second] -> [joule]", "1 joule");
    CHECK_EVAL("[revolution/minute] -> [revolution_per_minute]", "1 revolution_per_minute");
    CHECK_EVAL("[1609.344 metre/hour] -> [mile_per_hour]", "1 mile_per_hour");
    CHECK_EVAL("[1000 metre/hour] -> [kilometre_per_hour]", "1 kilometre_per_hour");
    CHECK_EVAL("[kilometre/hour]", "1 kilometre_per_hour");
    CHECK_EVAL("[km/hour]", "1 kilometre_per_hour");
    CHECK_EVAL("[km/h]", "1 kilometre_per_hour");
    CHECK_EVAL("[mile/hour]", "1 mile_per_hour");
    CHECK_EVAL("[mi/h]", "1 mile_per_hour");
    CHECK_EVAL("[nautical_mile/hour]", "1 knot");
    CHECK_EVAL("[nmi/h]", "1 knot");
    CHECK_EVAL("1[km] / 1[h]", "1 kilometre_per_hour");
    CHECK_EVAL("1[mi] / 1[h]", "1 mile_per_hour");
    CHECK_EVAL("1[nmi] / 1[h]", "1 knot");
    CHECK_EVAL("[kilowatt*hour] -> [kilowatt_hour]", "1 kilowatt_hour");
    CHECK_EVAL("[133.322387415*pascal] -> [millimetre_of_mercury]", "1 millimetre_of_mercury");
    CHECK_EVAL("[14*pound] -> [stone]", "1 stone");
    CHECK_EVAL("[10*millilitre] -> [dessert_spoon]", "1 dessert_spoon");
    CHECK_EVAL("[watt*volt]", "1 volt²·ampere");
    CHECK_EVAL("[volt*ampere]", "1 watt");
    CHECK_EVAL("[volt*second/metre^2]", "1 tesla");
    CHECK_EVAL("[becquerel]", "1 becquerel");
    CHECK_EVAL("[2 becquerel + 3 becquerel]", "5 becquerel");
    CHECK_EVAL("[sievert]", "1 sievert");
    CHECK_EVAL("[2 sievert + 3 sievert]", "5 sievert");
    CHECK_EVAL_FAIL("1[hertz] + 1[becquerel]");
    CHECK_EVAL_FAIL("1[gray] + 1[sievert]");

    CHECK_EVAL("a=10", "10");
    CHECK_EVAL("mg=3", "3");
    CHECK_EVAL("l=2", "2");
    CHECK_EVAL("a+mg+l", "15");
    eval->unsetVariable("a");
    eval->unsetVariable("mg");
    eval->unsetVariable("l");
}

void test_units_conversion_compatibility_and_canonicalization()
{
    // Conversion compatibility and canonicalization regressions.
    CHECK_EVAL("[volt] -> [joule/coulomb]", u8"1 joule·coulomb⁻¹");
    CHECK_EVAL("[joule/coulomb] -> [volt]", "1 volt");
    CHECK_EVAL("[watt] -> [joule/second]", u8"1 joule·second⁻¹");
    CHECK_EVAL("[joule/second] -> [watt]", "1 watt");
    CHECK_EVAL("[ampere] -> [coulomb/second]", u8"1 coulomb·second⁻¹");
    CHECK_EVAL("[coulomb/second] -> [ampere]", "1 ampere");
    CHECK_EVAL("[volt] -> [ohm*ampere]", "1 ohm*ampere");
    CHECK_EVAL("[ohm*ampere] -> [volt]", "1 volt");
    CHECK_EVAL("[watt] -> [volt*ampere]", "1 volt*ampere");
    CHECK_EVAL("[volt*ampere] -> [watt]", "1 watt");

    CHECK_EVAL_FAIL("[volt] -> [watt]");
    CHECK_EVAL_FAIL("[watt] -> [volt]");
    CHECK_EVAL_FAIL("[volt] -> [ampere]");
    CHECK_EVAL_FAIL("[ampere] -> [volt]");

    CHECK_EVAL("[volt] -> [volt]", "1 volt");
    CHECK_EVAL("[watt] -> [watt]", "1 watt");
    CHECK_EVAL("[ampere] -> [ampere]", "1 ampere");
    CHECK_EVAL("[kg*m^2/s^4] -> [kg*m^2/s^4]", u8"1 kg·m²·s⁻⁴");
    CHECK_EVAL("[volt^2] -> [volt^2]", "1 volt²");
    CHECK_EVAL("[volt^2] -> [1 * (ohm * ampere)^2]", "1 1 * (ohm * ampere)²");
}

void test_fuel_units()
{
    const auto evaluate = [](const QString& expression) {
        eval->setExpression(expression);
        return eval->evalUpdateAns();
    };
    const auto check = [](bool passed, const QString& expression) {
        ++eval_total_tests;
        if (!passed) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << "Fuel units: " << qPrintable(expression) << " " << qPrintable(eval->error()) << endl;
        }
    };

    const QMap<UnitQuantity, Rational> economy{{UnitQuantity::Length, Rational(-2)}};
    const QMap<UnitQuantity, Rational> consumption{{UnitQuantity::Length, Rational(2)}};
    for (const auto& [symbol, name, dimension] : {
             std::make_tuple("mpg_us", "mile_per_gallon_us", economy),
             std::make_tuple("mpg_imp", "mile_per_gallon_imp", economy),
             std::make_tuple("L100km", "litre_per_100km", consumption)}) {
        const QString symbolExpression = MathDsl::UnitStart + QString::fromLatin1(symbol) + MathDsl::UnitEnd;
        const Quantity bySymbol = evaluate(symbolExpression);
        check(eval->error().isEmpty() && bySymbol.getDimensionByQuantity() == dimension, symbolExpression);
        const QString nameExpression = MathDsl::UnitStart + QString::fromLatin1(name) + MathDsl::UnitEnd;
        const Quantity byName = evaluate(nameExpression);
        check(eval->error().isEmpty() && byName == bySymbol, nameExpression);
    }
    CHECK_EVAL("[mpg_us] / [mi/gal_us]", "1");
    CHECK_EVAL("[mpg_imp] / [mi/gal_imp]", "1");
    CHECK_EVAL("[L100km] -> [metre^2]", "0.00000001 metre²");
    CHECK_EVAL_FAIL("1[mpg_us] + 1[L100km]");

    const auto checkExact = [&](const QString& expression, const QString& fraction,
                                const QString& unit, const QString& decimal = {}) {
        const Quantity result = evaluate(expression);
        const QString displayed = DMath::format(result, Format::Fixed() + Format::Precision(50));
        check(eval->error().isEmpty() && result.unitName() == unit && result.exactExpression() == fraction
              && (decimal.isEmpty() || displayed == decimal + QLatin1Char(' ') + unit),
              expression + QStringLiteral(" = ") + displayed + QStringLiteral(" (exact ")
                  + result.exactExpression() + MathDsl::GroupEnd);
    };
    checkExact("65[mpg_us] -> [L100km]", "112903/31200", "L100km",
               "3.61868589743589743589743589743589743589743589743590");
    checkExact("65[mpg_imp] -> [L100km]", "11365225/2615184", "L100km",
               "4.34586055895111013221249441721882666764556528336056");
    checkExact("5[L100km] -> [mpg_us]", "112903/2400", "mpg_us",
               "47.04291666666666666666666666666666666666666666666667");
    checkExact("5[L100km] -> [mpg_imp]", "11365225/201168", "mpg_imp",
               "56.49618726636443171876242742384474667939234868368727");
    checkExact("65[mpg_us] -> [mpg_imp]", "36936981250/473176473", "mpg_imp",
               "78.06174515781557042883660025083284307755512603434110");
    checkExact("65[mpg_imp] -> [mpg_us]", "6151294149/113652250", "mpg_us",
               "54.12382200088427637816233290585976080543939957193984");
    checkExact("65[mile_per_gallon_us] in ([litre_per_100km])", "112903/31200", "litre_per_100km");
    checkExact("-65[mpg_us] -> [L100km]", "-112903/31200", "L100km");
    checkExact("-5[L100km] -> [mpg_imp]", "-11365225/201168", "mpg_imp");
    checkExact("1/3[mpg_us] -> [L100km]", "112903/160", "L100km");
    checkExact("ans -> [mpg_us]", "1/3", "mpg_us");
    checkExact("(1/7)[L100km] -> [mpg_imp] -> [L100km]", "1/7", "L100km");
    checkExact("65[mpg_us] -> [mpg_imp] -> [mpg_us]", "65", "mpg_us");
    checkExact("65[mpg_imp] -> [L100km] -> [mpg_imp]", "65", "mpg_imp");

    const Quantity rational = evaluate(QStringLiteral("65[mpg_us] -> [L100km]"));
    NumberFormatter::ResultInfo info;
    const QString shown = NumberFormatter::format(rational, 'r', -1, false, 0, &info);
    const Quantity reread = evaluate(shown);
    check(info.showsExactExpression && eval->error().isEmpty() && reread == rational
          && reread.exactExpression() == rational.exactExpression(), shown);

    const QString precise = QStringLiteral("12.34567890123456789012345678901234567890123456789012345678901234567890123456789");
    const Quantity original = evaluate(precise + QStringLiteral("[mpg_us]"));
    check(eval->error().isEmpty() && !original.exactExpression().isEmpty(), precise);
    const Quantity converted = evaluate(QStringLiteral("ans -> [L100km]"));
    check(eval->error().isEmpty() && !converted.exactExpression().isEmpty(), QStringLiteral("Convert precise input"));
    QJsonObject saved;
    converted.serialize(saved);
    eval->setVariable(QStringLiteral("ans"), Quantity::deSerialize(saved), Variable::BuiltIn);
    const Quantity restored = evaluate(QStringLiteral("ans -> [mpg_us]"));
    check(eval->error().isEmpty() && restored == original && restored.exactExpression() == original.exactExpression(),
          QStringLiteral("Convert back after saving and restoring"));

    CHECK_EVAL("0[mpg_us] -> [mpg_imp]", "0 mpg_imp");
    for (const QString& expression : {QStringLiteral("0[mpg_us] -> [L100km]"),
                                      QStringLiteral("0[L100km] -> [mpg_imp]")}) {
        const Quantity result = evaluate(expression);
        check(result.isNan() && eval->error() == QStringLiteral("division by zero"), expression);
    }
    CHECK_EVAL("inf[mpg_us] -> [L100km]", "0 L100km");
    CHECK_EVAL("-inf[L100km] -> [mpg_imp]", "0 mpg_imp");
    CHECK_EVAL("(-inf)[L100km] -> [mpg_us]", "0 mpg_us");
    CHECK_EVAL("-inf[mpg_us] -> [mpg_imp]",
               qUtf8Printable(MathDsl::SubOpAl1 + QString(UnicodeChars::Infinity) + QStringLiteral("[mpg_imp]")));
    CHECK_EVAL("rule3(1; inf[mpg_imp]; 1) -> [L100km]", "0 L100km");

    Quantity estimate = evaluate(QStringLiteral("65[mpg_us]"));
    estimate.markApproximate();
    eval->setVariable(QStringLiteral("fuel_estimate"), estimate);
    const Quantity approximate = evaluate(QStringLiteral("fuel_estimate -> [L100km]"));
    check(eval->error().isEmpty() && approximate.isApproximate() && approximate.exactExpression().isEmpty(),
          QStringLiteral("Preserve an approximate input"));
    eval->unsetVariable(QStringLiteral("fuel_estimate"));

    for (const QString& expression : {QStringLiteral("[m^-2] -> [m^2]"),
                                      QStringLiteral("[mi/gal_us] -> [L100km]"),
                                      QStringLiteral("1[L100km] -> [mpg_us*1]"),
                                      QStringLiteral("1[mpg_us] -> [m^2]"),
                                      QStringLiteral("1[m^2] -> [mpg_imp]")}) {
        const Quantity result = evaluate(expression);
        check(result.isNan() && eval->error() == QStringLiteral("Conversion failed - dimension mismatch"), expression);
    }

    CHECK_EVAL_SUCCESS("[mpg] = 1[mi/gal_us]");
    CHECK_EVAL("1 / (40[mpg]) -> [L100km]", "5.88036458333333333333 L100km");
    CHECK_EVAL_FAIL("40[mpg] -> [L100km]");
    eval->unsetUserUnit(QStringLiteral("mpg"));
}

void test_units_temperature_affine_conversions()
{
    CHECK_EVAL("25[degree_celsius] -> [kelvin]", "298.15 kelvin");
    CHECK_EVAL("0[degree_celsius] -> [degree_fahrenheit]", "32 degree_fahrenheit");
    CHECK_EVAL("32[degree_fahrenheit] -> [degree_celsius]", "0 degree_celsius");
    CHECK_EVAL("77[degree_fahrenheit] -> [kelvin]", "298.15 kelvin");
    CHECK_EVAL("298.15[kelvin] -> [degree_fahrenheit]", "77 degree_fahrenheit");
    CHECK_EVAL(QString::fromUtf8("0[°C] -> [kelvin]"), "273.15 kelvin");
    CHECK_EVAL(QString::fromUtf8("0[˚C] -> [kelvin]"), "273.15 kelvin");
    CHECK_EVAL(QString::fromUtf8("32[°F] -> [°C]"), "0 °C");
    CHECK_EVAL(QString::fromUtf8("77[°F] -> [°C]"), "25 °C");
    CHECK_EVAL(QString::fromUtf8("273.15[kelvin] -> [°C]"), "0 °C");
    CHECK_EVAL(QString::fromUtf8("0[°C] -> [°F]"), "32 °F");
    CHECK_EVAL(QString::fromUtf8("32[ºF] -> [ºC]"), "0 °C");
    CHECK_EVAL(QString::fromUtf8("32[˚F] -> [˚C]"), "0 °C");
    CHECK_EVAL_FORMAT(QString::fromUtf8("1[°C]"), u8"1[°C]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("1[˚C]"), u8"1[°C]");
    CHECK_EVAL_FORMAT(QStringLiteral("1[ºC]"), u8"1[°C]");
    CHECK_EVAL_FORMAT(QStringLiteral("1[degree_celsius]"), u8"1[°C]");
    CHECK_EVAL_FORMAT(QStringLiteral("1[degC]"), u8"1[°C]");
    CHECK_EVAL_FORMAT(QStringLiteral("1[Cel]"), u8"1[°C]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("203[°F]"), u8"203[°F]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("203[˚F]"), u8"203[°F]");
    CHECK_EVAL_FORMAT(QStringLiteral("203[ºF]"), u8"203[°F]");
    CHECK_EVAL_FORMAT(QStringLiteral("203[degree_fahrenheit]"), u8"203[°F]");
    CHECK_EVAL_FORMAT(QStringLiteral("203[degF]"), u8"203[°F]");
    CHECK_EVAL_FORMAT(QStringLiteral("203[Fah]"), u8"203[°F]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("1 [°C]"), u8"1[°C]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("203 [°F]"), u8"203[°F]");
    CHECK_EVAL_FORMAT(QStringLiteral("1[oC]"), u8"1[°C]");
    CHECK_EVAL_FORMAT(QStringLiteral("203[oF]"), u8"203[°F]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("1[°C] -> [°F]"), u8"33.8[°F]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("1[°F] -> [°C]"), u8"-17.22222222222222222222[°C]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("100[°C] -> [°C]"), u8"100[°C]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("100[˚C] -> [˚C]"), u8"100[°C]");
    CHECK_EVAL_FORMAT(QStringLiteral("100[ºC] -> [ºC]"), u8"100[°C]");
    CHECK_EVAL_FORMAT(QStringLiteral("100[degree_celsius] -> [degree_celsius]"), u8"100[°C]");
    CHECK_EVAL_FORMAT(QStringLiteral("100[degC] -> [degC]"), u8"100[°C]");
    CHECK_EVAL_FORMAT(QStringLiteral("100[Cel] -> [Cel]"), u8"100[°C]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("203[°F] -> [°F]"), u8"203[°F]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("203[˚F] -> [˚F]"), u8"203[°F]");
    CHECK_EVAL_FORMAT(QStringLiteral("203[ºF] -> [ºF]"), u8"203[°F]");
    CHECK_EVAL_FORMAT(QStringLiteral("203[degree_fahrenheit] -> [degree_fahrenheit]"), u8"203[°F]");
    CHECK_EVAL_FORMAT(QStringLiteral("203[degF] -> [degF]"), u8"203[°F]");
    CHECK_EVAL_FORMAT(QStringLiteral("203[Fah] -> [Fah]"), u8"203[°F]");
    CHECK_EVAL_FORMAT(QStringLiteral("100[oC] -> [oC]"), u8"100[°C]");
    CHECK_EVAL_FORMAT(QStringLiteral("203[oF] -> [oF]"), u8"203[°F]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("1 [°C] → [°F]"), u8"33.8[°F]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("1 [°F] → [°C]"), u8"-17.22222222222222222222[°C]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("1[K] -> [°C]"), u8"-272.15[°C]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("1[K] -> [°F]"), u8"-457.87[°F]");
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("100 [degC]"),
        QString::fromUtf8("100")
            + QString(MathDsl::QuantSp)
            + QString::fromUtf8("[°C]"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("100 [Cel]"),
        QString::fromUtf8("100")
            + QString(MathDsl::QuantSp)
            + QString::fromUtf8("[°C]"));
    CHECK_DISPLAY_INTERPRETED(
        QString::fromUtf8("100 [K] → [°C]"),
        QString::fromUtf8("100")
            + QString(MathDsl::QuantSp)
            + QString::fromUtf8("[K]")
            + QString(MathDsl::AddWrap)
            + QString::fromUtf8("→")
            + QString(MathDsl::AddWrap)
            + QString::fromUtf8("[°C]"));

    // A stored reading keeps its scale, but a number cannot scale it, and two
    // readings cannot be added: 2 * 2 °C could be 4 °C or 2 * 275.15 K.
    CHECK_EVAL(QString::fromUtf8("2 [°C] -> [°C]"), "2 °C");
    CHECK_EVAL(QString::fromUtf8("ans"), "2 °C");
    CHECK_EVAL_FAIL(QString::fromUtf8("2*ans"));
    CHECK_EVAL_FAIL(QString::fromUtf8("ans/2"));
    CHECK_EVAL_FAIL(QString::fromUtf8("71.2 [°F] + 3 [°F]"));
    CHECK_EVAL(QString::fromUtf8("71.2 [°F] + 3 [K]"), "76.6 °F");
    // Two readings differ by a temperature difference: 68.2 Fahrenheit
    // degrees are 341/9 K, not the reading 68.2 °F.
    CHECK_EVAL(QString::fromUtf8("71.2 [°F] - 3 [°F]"), "37.88888888888888888889 kelvin");

}

void test_units_temperature_affine_negative_values()
{
    // Unary minus must negate the shown °C/°F value, not the base Kelvin value.
    CHECK_EVAL(QString::fromUtf8("-40[°C] -> [°F]"), "-40 °F");
    CHECK_EVAL(QString::fromUtf8("-40[°F] -> [°C]"), "-40 °C");
    CHECK_EVAL(QString::fromUtf8("-40 [°C] -> [°F]"), "-40 °F");
    CHECK_EVAL(QString::fromUtf8("(-40)[°C] -> [°F]"), "-40 °F");
    CHECK_EVAL(QString::fromUtf8("-(40[°C]) -> [°F]"), "-40 °F");
    CHECK_EVAL(QString::fromUtf8("−40[°C] -> [°F]"), "-40 °F");
    CHECK_EVAL("-10[degree_celsius] -> [degree_fahrenheit]", "14 degree_fahrenheit");
    CHECK_EVAL("-4[degree_fahrenheit] -> [degree_celsius]", "-20 degree_celsius");
    CHECK_EVAL("-10[degree_celsius] -> [kelvin]", "263.15 kelvin");
    CHECK_EVAL("-40[degree_fahrenheit] -> [kelvin]", "233.15 kelvin");
    CHECK_EVAL(QString::fromUtf8("-273.15[°C] -> [kelvin]"), "0 kelvin");
    CHECK_EVAL(QString::fromUtf8("-459.67[°F] -> [kelvin]"), "0 kelvin");
    CHECK_EVAL(QString::fromUtf8("-10[°C]"), "-10 °C");
    CHECK_EVAL(QString::fromUtf8("-10[°F]"), "-10 °F");
    CHECK_EVAL(QString::fromUtf8("--10[°C]"), "10 °C");
    CHECK_EVAL(QString::fromUtf8("-10[degC] -> [degF]"), "14 °F");
    CHECK_EVAL(QString::fromUtf8("-10[Cel] -> [Fah]"), "14 °F");
    CHECK_EVAL_FORMAT(QString::fromUtf8("-40[°C] -> [°F]"), u8"-40[°F]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("-17.5[°C] -> [°F]"), u8"0.5[°F]");
    CHECK_EVAL_FORMAT(QString::fromUtf8("-1[°F] -> [°C]"), u8"-18.33333333333333333333[°C]");

    // Negating a stored temperature and mixing it with others.
    CHECK_EVAL(QString::fromUtf8("5 [°C] -> [°C]"), "5 °C");
    CHECK_EVAL(QString::fromUtf8("-ans"), "-5 °C");
    // Subtracting a negative reading gives a difference of 8 K.
    CHECK_EVAL(QString::fromUtf8("5[°C] - -3[°C]"), "8 kelvin");
    CHECK_INTERPRETED(QString::fromUtf8("5[°C] - -3[°C]"), u8"5[°C]-(-3[°C])");
    CHECK_INTERPRETED(QString::fromUtf8("5ºC--3ºC"), u8"5\u00A0°C-(-3\u00A0°C)");
    CHECK_INTERPRETED("2 [K] - -3 [K]", "2[K]-(-3[K])");
    CHECK_EVAL(QString::fromUtf8("cold_reading=3 °C"), "3 °C");
    CHECK_EVAL(QString::fromUtf8("5 °C--cold_reading"), "8 kelvin");
    CHECK_INTERPRETED(QString::fromUtf8("5 °C--cold_reading"), u8"5\u00A0°C-(-cold_reading)");
    eval->unsetVariable(QStringLiteral("cold_reading"));
    CHECK_EVAL_FAIL(QString::fromUtf8("5[°C] + 3[°C]"));
    CHECK_EVAL_FAIL(QString::fromUtf8("-5[°F] + 3[°F]"));
    CHECK_EVAL(QString::fromUtf8("-5[°F] + 3[K]"), "0.4 °F");
    CHECK_EVAL(QString::fromUtf8("5[°C] + -3[K]"), "2 °C");
    CHECK_EVAL(QString::fromUtf8("-5[°C] - 3[K]"), "-8 °C");

    // Kelvin is not affine and keeps plain negation.
    CHECK_EVAL(QString::fromUtf8("-1[K] -> [°C]"), "-274.15 °C");
}

// A °C or °F reading is an absolute temperature. Two readings differ by a
// temperature difference in K, whatever their scales. A reading moved by K
// stays a reading. Sums and scaling of readings are in
// test_units_temperature_ambiguous_operations.
void test_units_temperature_differences()
{
    const auto u = [](const char* text) { return QString::fromUtf8(text); };

    // Absolute minus absolute: a difference, also across scales.
    CHECK_EVAL(u("50 °C - 10 °C"), "40 kelvin");
    CHECK_EVAL(u("10 °C - 50 °C"), "-40 kelvin");
    CHECK_EVAL(u("10 °C - 10 °C"), "0 kelvin");
    CHECK_EVAL(u("50 °F - 32 °F"), "10 kelvin");
    CHECK_EVAL(u("50 °C - 50 °F"), "40 kelvin");
    CHECK_EVAL(u("122 °F - 10 °C"), "40 kelvin");
    CHECK_EVAL(u("50 °F - 10 °C"), "0 kelvin");
    CHECK_EVAL(u("37.5 °C - -12.25 °F"), "62.08333333333333333333 kelvin");
    CHECK_EVAL(u("50 [degC] - 10 [degC]"), "40 kelvin");
    CHECK_EVAL(u("50 ºC - 10 ˚C"), "40 kelvin");
    CHECK_EVAL(u("323.15 K - 10 °C"), "40 kelvin");
    CHECK_EVAL_FORMAT(u("50 °C - 10 °C"), u8"40[K]");
    CHECK_EVAL_FORMAT(u("50 °F - 32 °F"), u8"10[K]");

    // A difference has no offset in any later step.
    CHECK_EVAL(u("(50 °C - 10 °C) -> [K]"), "40 K");
    CHECK_EVAL(u("(50 °F - 32 °F) -> [K]"), "10 K");
    CHECK_EVAL(u("-(10 °C - 50 °C)"), "40 kelvin");
    CHECK_EVAL(u("2 * (50 °C - 10 °C)"), "80 kelvin");
    CHECK_EVAL(u("(50 °C - 10 °C) / 2"), "20 kelvin");
    CHECK_EVAL(u("(50 °C - 10 °C) * 1 [J/K]"), "40 joule");
    CHECK_EVAL(u("1 [W/K] * (50 °C - 10 °C)"), "40 watt");
    CHECK_EVAL(u("(50 °C - 10 °C) / 40 K"), "1");
    CHECK_EVAL(u("(50 °C - 10 °C) / (50 °F - 10 °F)"), "1.8");
    CHECK_EVAL(u("(50 °C - 10 °C) / (50 °C - 10 °C)"), "1");
    CHECK_EVAL(u("abs(10 °C - 20 °C)"), "10 kelvin");
    CHECK_EVAL(u("stdevs(10 °C; 20 °C; 30 °C)"), "10 kelvin");
    CHECK_EVAL(u("stdevs(10 °C; 20 °C; 30 °C) - stdevs(10 K; 20 K; 30 K)"), "0 kelvin");

    // Absolute plus or minus K is still a reading on the same scale, with K
    // on either side.
    CHECK_EVAL(u("50 °C - 10 K"), "40 °C");
    CHECK_EVAL(u("20 °C + 5 K"), "25 °C");
    CHECK_EVAL(u("5 K + 20 °C"), "25 °C");
    CHECK_EVAL_FORMAT(u("5 K + 20 °C"), u8"25[°C]");
    CHECK_EVAL(u("50 °C - (50 °C - 10 °C)"), "10 °C");
    CHECK_EVAL(u("10 °C + (50 °C - 10 °C)"), "50 °C");
    CHECK_EVAL(u("(50 °C - 10 °C) + 10 °C"), "50 °C");
    CHECK_EVAL(u("(50 °C - 10 °C) + 10 °C -> [°C]"), "50 °C");
    CHECK_EVAL(u("122 °F - (50 °C - 10 °C)"), "50 °F");
    CHECK_EVAL(u("(50 °C - 10 °C) + 50 °F"), "122 °F");
    CHECK_EVAL(u("5 °C - 3 °C + 3 °C"), "5 °C");

    // A percentage of K or of a plain number is still a share of it.
    CHECK_EVAL("200 - 10%", "180");
    CHECK_EVAL(u("50 K - 10%"), "45 kelvin");

    // A quotient of temperatures uses absolute values and has no unit.
    CHECK_EVAL(u("10 °C / (50 °C - 10 °C)"), "7.07875");
    CHECK_EVAL(u("10 °C / 40 K"), "7.07875");
    CHECK_EVAL(u("10 °C / 10 °C"), "1");
    CHECK_EVAL(u("50 °F / 10 °C"), "1");
}

// °C and °F do not start at absolute zero, so the sum of two readings and a
// reading times a number have no single meaning: 5 °C + 3 °C could be 8 °C
// or 554.3 K, and 2 * 5 °C could be 10 °C or 556.3 K. Both are errors. The
// mean of readings is a reading, taken from their differences.
void test_units_temperature_ambiguous_operations()
{
    const auto u = [](const char* text) { return QString::fromUtf8(text); };
    const auto checkError = [](int line, const QString& expression, const QString& expected) {
        eval->setExpression(expression);
        eval->evalUpdateAns();
        ++eval_total_tests;
        if (!eval->error().contains(expected)) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << line << "]\t" << qPrintable(expression) << "\t[NEW]" << endl
                 << "\tResult   : " << qPrintable(eval->error()) << endl
                 << "\tExpected : " << qPrintable(expected) << endl;
        }
    };
    const QString sumError = u("ambiguous temperature sum - °C and °F do not start at absolute zero, so two "
                               "temperatures in them cannot be added; to change a temperature, add a difference "
                               "in K, as in 20 °C + 5 K");
    const QString scaleError = u("ambiguous temperature scaling - °C and °F do not start at absolute zero, so a "
                                 "temperature in them cannot be multiplied or divided by a number or a "
                                 "percentage; convert it to K first, or add a difference in K");

    // The full messages.
    eval->setExpression(u("5 °C + 3 °C"));
    eval->evalUpdateAns();
    ++eval_total_tests;
    if (eval->error() != sumError) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tsum message\t[NEW]" << endl
             << "\tResult   : " << qPrintable(eval->error()) << endl;
    }
    eval->setExpression(u("2 * 5 °C"));
    eval->evalUpdateAns();
    ++eval_total_tests;
    if (eval->error() != scaleError) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tscaling message\t[NEW]" << endl
             << "\tResult   : " << qPrintable(eval->error()) << endl;
    }

    // Two readings cannot be added, on one scale or across scales.
    for (const char* expression : {"5 °C + 3 °C", "41 °F + 37.4 °F", "5 °C + 37.4 °F", "37.4 °F + 5 °C",
                                   "-5 °C + -3 °C", "0 °C + 0 °C", "5 [degC] + 3 [degC]", "5 ºC + 3 ˚C",
                                   "(5 °C -> °F) + 3 °C", "5 °C + 3 °C - 3 °C", "(5 °C + 3 °C) / 2"})
        checkError(__LINE__, u(expression), sumError);
    // Later steps keep the error instead of a dimension mismatch.
    for (const char* expression : {"5 °C + 3 °C + 3 K", "3 K + (5 °C + 3 °C)", "3 K - (5 °C + 3 °C)",
                                   "(5 °C + 3 °C) -> K", "(5 °C + 3 °C) * 2 [J/K]",
                                   "mean(5 °C; 3 °C + 3 °C)", "median(1 °C; 2 °C; 3 °C + 3 °C)",
                                   "sqrt(5 °C + 3 °C)"})
        checkError(__LINE__, u(expression), sumError);
    for (const char* expression : {"2 * 5 °C + 1 K", "1 K - 2 * 5 °C", "(2 * 5 °C) -> K",
                                   "50 °C - 10% - 1 K", "(50 °C + 10%) -> °F", "mean(2 * 5 °C; 3 °C)",
                                   "abs(2 * 5 °C)"})
        checkError(__LINE__, u(expression), scaleError);
    CHECK_EVAL(u("tempreading = 5 °C"), "5 °C");
    checkError(__LINE__, u("tempreading + tempreading"), sumError);

    // A reading cannot be multiplied or divided by a number, or a percentage.
    for (const char* expression : {"2 * 5 °C", "5 °C * 2", "5 °C / 2", "0 * 5 °C", "-1 * 5 °C",
                                   "0.5 * 41 °F", "5 °C * (2 m / 1 m)", "50 °C - 10%", "50 °C + 10%",
                                   "50 °F - 10%", "5 °C * 50%", "2 tempreading", "tempreading / 4"})
        checkError(__LINE__, u(expression), scaleError);

    // A factor of 1, a sign, a factor with a unit and K are not ambiguous.
    CHECK_EVAL(u("1 * 5 °C"), "5 °C");
    CHECK_EVAL(u("5 °C / 1"), "5 °C");
    CHECK_EVAL(u("5 °C * 100%"), "5 °C");
    CHECK_EVAL(u("-(5 °C)"), "-5 °C");
    CHECK_EVAL(u("-tempreading"), "-5 °C");
    CHECK_EVAL(u("5 °C * 2 [J/K]"), "556.3 joule");
    CHECK_EVAL(u("41 °F * 2 [J/K]"), "556.3 joule");
    CHECK_EVAL(u("2 * (5 °C -> K)"), "556.3 K");
    CHECK_EVAL(u("2 * 5 K"), "10 kelvin");
    CHECK_EVAL(u("5 K + 3 K"), "8 kelvin");
    eval->unsetVariable(QStringLiteral("tempreading"));

    // The mean of readings is a reading on the scale of the first one, and
    // a value in K counts as an absolute temperature.
    CHECK_EVAL(u("mean(5 °C; 3 °C)"), "4 °C");
    CHECK_EVAL(u("average(5 °C; 3 °C)"), "4 °C");
    CHECK_EVAL(u("average(5 °C; 37.4 °F)"), "4 °C");
    CHECK_EVAL(u("average(41 °F; 3 °C)"), "39.2 °F");
    CHECK_EVAL(u("average(278.15 K; 3 °C)"), "4 °C");
    CHECK_EVAL(u("average(5 °C; 10 K)"), "-129.075 °C");
    CHECK_EVAL(u("average(10 °C; 20 °C; 30 °C; 40 °C)"), "25 °C");
    CHECK_EVAL(u("average(-10 °C; 10 °C)"), "0 °C");
    CHECK_EVAL(u("mean(-40 °C; -40 °F)"), "-40 °C");
    CHECK_EVAL(u("mean(-273.15 °C; -459.67 °F)"), "-273.15 °C");
    CHECK_EVAL_FORMAT(u("mean(5 °C; 3 °C)"), u8"4[°C]");
    CHECK_EVAL(u("median(5 °C; 3 °C)"), "4 °C");
    CHECK_EVAL(u("median(5 °C; 37.4 °F)"), "4 °C");
    CHECK_EVAL(u("median(1 °C; 2 °C; 3 °C; 10 °C)"), "2.5 °C");
    CHECK_EVAL(u("median(5 °C; 3 °C; 4 °C)"), "4 °C");
    CHECK_EVAL(u("vars(10 °F; 20 °F; 30 °F)"), "30.86419753086419753086 kelvin²");
    CHECK_EVAL(u("stdevp(10 °C; 20 °C; 30 °C)"), "8.16496580927726032732 kelvin");
    CHECK_EVAL(u("mad(10 °C; 20 °C; 30 °C)"), "10 kelvin");
    CHECK_EVAL(u("geomean(5 °C; 3 °C)"), "3.99819591691373663694 °C");
    CHECK_EVAL_FAIL(u("average(5 °C; 5 m)"));
    CHECK_EVAL_FAIL(u("median(5 °C; 5 m)"));

    // Other values keep the plain sum.
    CHECK_EVAL("average(1; 2; 4)", "2.33333333333333333333");
    CHECK_EVAL("median(1; 2; 3; 4)", "2.5");
    CHECK_EVAL("average(1 [m]; 50 [cm])", "750 mm");
    CHECK_EVAL("average(10 [K]; 20 [K])", "15 kelvin");
}

// °C and °F readings in rounding, products, quotients and statistics. A
// reading rounds on its own scale, and in a product or quotient with a unit
// it counts as its absolute temperature in K.
void test_units_temperature_absolute_values()
{
    const auto u = [](const char* text) { return QString::fromUtf8(text); };
    const auto checkText = [](int line, const QString& expression, const QString& expected) {
        const QByteArray message = expression.toUtf8();
        const QByteArray expectedText = expected.toUtf8();
        checkEval(__FILE__, line, message.constData(), expression, expectedText.constData());
    };

    // Rounding works on the shown scale, not on the value in K.
    CHECK_EVAL(u("round(5.4 °C)"), "5 °C");
    CHECK_EVAL(u("round(5.5 °C)"), "6 °C");
    CHECK_EVAL(u("round(-5.5 °C)"), "-6 °C");
    CHECK_EVAL(u("floor(5.4 °C)"), "5 °C");
    CHECK_EVAL(u("ceil(5.4 °C)"), "6 °C");
    CHECK_EVAL(u("trunc(-5.7 °C)"), "-5 °C");
    CHECK_EVAL(u("roundeven(2.5 °C)"), "2 °C");
    CHECK_EVAL(u("roundeven(3.5 °C)"), "4 °C");
    CHECK_EVAL(u("round(5.44 °C; 1)"), "5.4 °C");
    CHECK_EVAL(u("round(-273.15 °C)"), "-273 °C");
    CHECK_EVAL(u("floor(5.4 [degC])"), "5 °C");
    CHECK_EVAL(u("trunc(98.66 °F; 1)"), "98.6 °F");
    CHECK_EVAL(u("round(41.5 °F)"), "42 °F");
    CHECK_EVAL(u("ceil(-17.5 °C -> °F)"), "1 °F");
    CHECK_EVAL(u("round(5.4 K)"), "5 kelvin");
    CHECK_EVAL(u("round(5.4 °C -> K)"), "279 K");
    // °F is held in K through 5/9, which is not exact. Halves and whole
    // values on the °F scale still round as typed.
    CHECK_EVAL(u("round(-339.5 °F)"), "-340 °F");
    CHECK_EVAL(u("round(-337.25 °F; 1)"), "-337.3 °F");
    for (int n = -459; n <= 400; ++n) {
        const QString whole = QString::number(n) + u(" °F");
        checkText(__LINE__, u("floor(") + whole + u(")"), whole);
        checkText(__LINE__, u("ceil(") + whole + u(")"), whole);
        const int away = n < 0 ? n - 1 : n + 1;
        checkText(__LINE__, u("round(") + QString::number(n) + u(".5 °F)"), QString::number(away) + u(" °F"));
    }

    // A reading in a product or quotient with a unit is the same as its value
    // converted to K first.
    CHECK_EVAL(u("5 °C * 3 °C"), "76811.1225 K²");
    CHECK_EVAL(u("5 °C * 3 K"), "834.45 kelvin²");
    CHECK_EVAL(u("5 °C / 1 s"), "278.15 K / second");
    CHECK_EVAL(u("2 / (5 °C)"), "0.00719036491101923423 kelvin⁻¹");
    CHECK_EVAL(u("5 °C * 3 °C - (5 °C -> K) * (3 °C -> K)"), "0 K²");
    CHECK_EVAL(u("(5 °C)^2"), "77367.4225 kelvin²");
    const struct {
        int line;
        const char* withReadings;
        const char* inKelvin;
    } products[] = {
        {__LINE__, "5 °C * 3 °C", "(5 °C -> K) * (3 °C -> K)"},
        {__LINE__, "5 °C * 3 °F", "(5 °C -> K) * (3 °F -> K)"},
        {__LINE__, "5 °C * 3 °C / 1 °C", "(5 °C -> K) * (3 °C -> K) / (1 °C -> K)"},
        {__LINE__, "5 °C / 1 s", "(5 °C -> K) / 1 s"},
        {__LINE__, "41 °F / 1 s", "(41 °F -> K) / 1 s"},
        {__LINE__, "1 [J] / (5 °C)", "1 [J] / (5 °C -> K)"},
        {__LINE__, "2 / (5 °C)", "2 / (5 °C -> K)"},
        {__LINE__, "5 °C * 2 [J/K]", "(5 °C -> K) * 2 [J/K]"},
    };
    for (const auto& product : products) {
        eval->setExpression(u(product.withReadings));
        const Quantity withReadings = eval->evalUpdateAns();
        const QString withReadingsError = eval->error();
        eval->setExpression(u(product.inKelvin));
        const Quantity inKelvin = eval->evalUpdateAns();
        ++eval_total_tests;
        if (!withReadingsError.isEmpty() || !eval->error().isEmpty()
            || !(withReadings.numericValue() == inKelvin.numericValue())
            || withReadings.getDimension() != inKelvin.getDimension()
            || withReadings.unitName() != inKelvin.unitName())
        {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << product.line << "]\t" << product.withReadings << "\t[NEW]" << endl
                 << "\tResult   : " << qPrintable(withReadingsError.isEmpty()
                        ? DMath::format(withReadings, Format::Fixed()) : withReadingsError) << endl
                 << "\tExpected : " << qPrintable(DMath::format(inKelvin, Format::Fixed())) << endl;
        }
    }

    // A ratio of temperatures uses absolute values and has no unit.
    CHECK_EVAL(u("5 °C / 3 °C"), "1.00724244070251674814");
    CHECK_EVAL(u("5 °C / 41 °F"), "1");

    // absdev adds deviations with a unit.
    CHECK_EVAL("absdev(1 [m]; 2 [m]; 3 [m])", "666.66666666666666666667 mm");
    CHECK_EVAL(u("absdev(10 °C; 20 °C; 30 °C)"), "6.66666666666666666667 kelvin");
    CHECK_EVAL(u("absdev(10 °F; 20 °F; 30 °F)"), "3.7037037037037037037 kelvin");
    CHECK_EVAL("absdev(10 [K]; 20 [K]; 30 [K])", "6.66666666666666666667 kelvin");
    CHECK_EVAL("absdev(1; 2; 3)", "0.66666666666666666667");
    CHECK_EVAL("absdev(1; 2; 4)", "1.11111111111111111111");
    CHECK_EVAL_FAIL("absdev(1 [m]; 2 [s])");

    // A computed temperature is on the scale of the first argument in °C or
    // °F. A value that a function picks keeps its own unit.
    CHECK_EVAL(u("median(37.4 °F; 5 °C)"), "39.2 °F");
    CHECK_EVAL(u("average(37.4 °F; 5 °C)"), "39.2 °F");
    CHECK_EVAL(u("median(41 °F; 3 °C; 10 °C; 20 °C)"), "45.5 °F");
    CHECK_EVAL(u("median(278.15 K; 3 °C)"), "4 °C");
    CHECK_EVAL(u("geomean(41 °F; 3 °C)"), "39.1967526504447259465 °F");
    CHECK_EVAL(u("geomean(5 °C; 3 °C; 4 °C)"), "3.9987972766376520758 °C");
    CHECK_EVAL("geomean(300 [K]; 400 [K])", "346.41016151377545870549 kelvin");
    CHECK_EVAL("geomean(1 [m]; 4 [m])", "2 metre");
    CHECK_EVAL(u("median(41 °F; 3 °C; 10 °C)"), "41 °F");
    CHECK_EVAL(u("min(5 °C; 37.4 °F)"), "37.4 °F");
    CHECK_EVAL(u("max(5 °C; 37.4 °F)"), "5 °C");

    // A value in K does not remember where it came from: added to a reading,
    // it is a difference, also after a conversion.
    CHECK_EVAL(u("3 °C + (3 °C -> K)"), "279.15 °C");
    CHECK_EVAL(u("(3 °C -> K) + 3 °C"), "279.15 °C");

    // Differences across scales and of negative readings.
    CHECK_EVAL(u("5 °C - 41 °F"), "0 kelvin");
    CHECK_EVAL(u("41 °F - 5 °C"), "0 kelvin");
    CHECK_EVAL(u("5 °F - -3 °F"), "4.44444444444444444444 kelvin");
    CHECK_EVAL(u("-5 °C - 3 °C"), "-8 kelvin");
    CHECK_EVAL(u("-5 °C - -3 °C"), "-2 kelvin");
    CHECK_EVAL(u("-5 °F - 3 °F"), "-4.44444444444444444444 kelvin");
    CHECK_EVAL(u("-5 °F - -3 °F"), "-1.11111111111111111111 kelvin");
    CHECK_INTERPRETED(u("5 °F - -3 °F"), u8"5\u00A0°F-(-3\u00A0°F)");
    CHECK_EVAL(u("(50 °C - 10 °C) * 2"), "80 kelvin");
}

void test_units_grouping_and_inverse_presentation()
{
    Settings* settings = Settings::instance();
    const char oldStyle = settings->unitNegativeExponentStyle;

    settings->unitNegativeExponentStyle = Settings::UnitNegativeExponentSuperscript;
    setRuntimeUnitNegativeExponentStyle(Settings::UnitNegativeExponentSuperscript);
    CHECK_EVAL_FORMAT("[m^2*s^-2]", u8"1[J·kg⁻¹]");
    CHECK_EVAL("molmass(C6H12O6) * molmass(C6H12O6)", u8"32456.184336 g²·mol⁻²");
    CHECK_EVAL_FORMAT("molmass(C6H12O6) * molmass(C6H12O6)", u8"32456.184336[g²·mol⁻²]");
    CHECK_EVAL_FORMAT("molmass(C6H12O6) * molmass(C6H12O6) -> [g²/mol²]", u8"32456.184336[g²·mol⁻²]");

    settings->unitNegativeExponentStyle = Settings::UnitNegativeExponentFraction;
    setRuntimeUnitNegativeExponentStyle(Settings::UnitNegativeExponentFraction);

    // If there is at least one positive exponent, render negative exponents
    // in denominator form for readability.
    CHECK_EVAL_FORMAT("[m*kg*s^-1]", u8"1[kg·m/s]");
    CHECK_EVAL_FORMAT("[kg*m^-1*s^-1]", u8"1[Pa·s]");
    CHECK_EVAL_FORMAT("[m^2*s^-1]", u8"1[m²/s]");
    CHECK_EVAL_FORMAT("[kg*m^2*s^-1]", u8"1[kg·m²/s]");
    CHECK_EVAL_FORMAT("[m*s^-1]", u8"1[m/s]");
    CHECK_EVAL_FORMAT("[m/s]", u8"1[m/s]");

    // If all exponents are negative, keep inverse-only exponent notation.
    CHECK_EVAL_FORMAT("[1/s]", u8"1[s⁻¹]");
    CHECK_EVAL_FORMAT("[s^-1]", u8"1[s⁻¹]");
    CHECK_EVAL_FORMAT("[1/(m*s^2)]", u8"1[m⁻¹·s⁻²]");
    CHECK_EVAL_FORMAT("[m^-1*s^-2]", u8"1[m⁻¹·s⁻²]");
    CHECK_EVAL_FORMAT("[m^-1/s^2]", u8"1[m⁻¹·s⁻²]");

    settings->unitNegativeExponentStyle = oldStyle;
    setRuntimeUnitNegativeExponentStyle(oldStyle);
}

void test_units_preferred_derived_forms_regressions()
{
    // Derived units should remain intact (no base expansion).
    CHECK_EVAL_FORMAT("5[N]", "5[N]");
    CHECK_EVAL_FORMAT("12[J]", "12[J]");
    CHECK_EVAL_FORMAT("3[W]", "3[W]");
    CHECK_EVAL_FORMAT("9[Pa]", "9[Pa]");
    CHECK_EVAL_FORMAT("2[V]", "2[V]");
    CHECK_EVAL_FORMAT("7[ohm]", u8"7[Ω]");
    CHECK_EVAL_FORMAT("4[F]", "4[F]");
    CHECK_EVAL_FORMAT("6[H]", "6[H]");
    CHECK_EVAL_FORMAT("8[T]", "8[T]");
    CHECK_EVAL_FORMAT("1[Hz]", "1[Hz]");

    // Combinations of derived units.
    CHECK_EVAL_FORMAT("3[N*m]", u8"3[N·m]");
    CHECK_EVAL_FORMAT("10[J*s]", u8"10[J·s]");
    CHECK_EVAL_FORMAT("2[W*h]", "2[Wh]");
    CHECK_EVAL_FORMAT("5[Pa*s]", u8"5[Pa·s]");
    CHECK_EVAL_FORMAT("7[V*A]", "7[W]");
    CHECK_EVAL_FORMAT("4[ohm*m]", u8"4[Ω·m]");
    CHECK_EVAL_FORMAT("6[F*V]", "6[C]");
    CHECK_EVAL_FORMAT("8[H*A]", "8[Wb]");
    CHECK_EVAL_FORMAT("9[T*m^2]", "9[Wb]");

    // Powers of derived units.
    CHECK_EVAL_FORMAT("2[J^2]", u8"2[J²]");
    CHECK_EVAL_FORMAT("4[N^3]", u8"4[N³]");
    CHECK_EVAL_FORMAT("6[Pa^(-1)]", u8"6[Pa⁻¹]");
    CHECK_EVAL_FORMAT("8[W^2]", u8"8[W²]");
    CHECK_EVAL_FORMAT("3[V^3]", u8"3[V³]");
    CHECK_EVAL_FORMAT("5[ohm^2]", u8"5[Ω²]");

    // Mixed derived units should keep derived components.
    CHECK_EVAL_FORMAT("5[J*Pa]", u8"5[J·Pa]");
    CHECK_EVAL_FORMAT("7[N*W]", u8"7[N·W]");
    CHECK_EVAL_FORMAT("3[V*Hz]", u8"3[V·Hz]");
    CHECK_EVAL_FORMAT("9[ohm*F]", u8"9[Ω·F]");
    CHECK_EVAL_FORMAT("2[T*H]", u8"2[T·H]");

    // Expressions combining values should preserve derived units.
    CHECK_EVAL_FORMAT("2[J] + 3[J]", "5[J]");
    CHECK_EVAL_FORMAT("4[N] * 5[m]", u8"20[N·m]");
    CHECK_EVAL_FORMAT("6[W] / 2[s]", u8"3[W / s]");
    CHECK_EVAL_FORMAT("3[V] * 2[A]", "6[W]");
    CHECK_EVAL_FORMAT("8[Pa] * 4[m^2]", "32[N]");

    // Unit cancellation.
    CHECK_EVAL("10[N] / 2[N]", "5");
    CHECK_EVAL("6[J] / 3[J]", "2");
    CHECK_EVAL("8[W] / 4[W]", "2");

    // Prefer derived units over base expansion.
    CHECK_EVAL_FORMAT("3[kg*m*s^(-2)]", "3[N]");
    CHECK_EVAL_FORMAT("5[kg*m^2*s^(-2)]", "5[J]");
    CHECK_EVAL_FORMAT("7[kg*m^(-1)*s^(-2)]", "7[Pa]");

    // Avoid expanding when already in preferred derived form.
    CHECK_EVAL_FORMAT("2[N*m]", u8"2[N·m]");
    CHECK_EVAL_FORMAT("4[J/s]", "4[W]");
    CHECK_EVAL_FORMAT("6[W*s]", u8"6[W·s]");

    // Edge cases.
    CHECK_EVAL_FORMAT("1[N*m/m]", "1[N]");
    CHECK_EVAL_FORMAT("2[J/s]", "2[W]");
    CHECK_EVAL_FORMAT("3[W*s/s]", "3[W]");
    CHECK_EVAL_FORMAT("4[V*A/A]", "4[V]");
}

void test_binary()
{
    test_binary_power_operator();
    test_binary_arithmetic_operator_variants();
}

void test_unit_division_uses_numerator_quantity()
{
    Session session;
    Evaluator* evaluator = session.evaluator();
    const auto check = [&](const QString& expression, const QString& expectedExpression) {
        evaluator->setExpression(expectedExpression);
        const Quantity expected = evaluator->evalNoAssign();
        const QString expectedError = evaluator->error();
        for (bool adjustInput : {false, true}) {
            ++eval_total_tests;
            evaluator->setExpression(adjustInput ? evaluator->autoFix(expression) : expression);
            const Quantity actual = evaluator->evalNoAssign();
            const QString actualText = evaluator->error().isEmpty()
                ? DMath::format(actual, Format::Fixed()) : evaluator->error();
            const QString expectedText = expectedError.isEmpty()
                ? DMath::format(expected, Format::Fixed()) : expectedError;
            DisplayErrorOnMismatch(__FILE__, __LINE__, qPrintable(expression),
                                   actualText.toStdString(), qUtf8Printable(expectedText),
                                   eval_failed_tests, eval_new_failed_tests);
        }
    };
    const auto define = [&](const QString& expression) {
        ++eval_total_tests;
        evaluator->setExpression(evaluator->autoFix(expression));
        evaluator->evalUpdateAns();
        DisplayErrorOnMismatch(__FILE__, __LINE__, qPrintable(expression),
                               evaluator->error().toStdString(), "",
                               eval_failed_tests, eval_new_failed_tests);
    };

    define(QStringLiteral("c = 299792458 [m/s]"));
    check(QStringLiteral("c / 10 [MHz]"), QStringLiteral("29.9792458 [m]"));
    check(QString::fromUtf8("c ⧸ 10 [MHz]"), QStringLiteral("29.9792458 [m]"));
    check(QStringLiteral("299792458 [m/s] / 10 [MHz]"), QStringLiteral("29.9792458 [m]"));
    check(QStringLiteral("(c) / 10 [MHz]"), QStringLiteral("29.9792458 [m]"));
    check(QStringLiteral("abs(c) / 10 [MHz]"), QStringLiteral("29.9792458 [m]"));
    define(QStringLiteral("velocity(x) = x [m/s]"));
    check(QStringLiteral("velocity(299792458) / 10 [MHz]"), QStringLiteral("29.9792458 [m]"));

    // A function's argument can carry units on one call and be scalar on another.
    define(QStringLiteral("divide(x) = x / 4 [lb]"));
    define(QStringLiteral("a = 1 [lb]"));
    check(QStringLiteral("a / 4 [lb]"), QStringLiteral("0.25"));
    check(QStringLiteral("divide(a)"), QStringLiteral("0.25"));
    define(QStringLiteral("a = 1"));
    check(QStringLiteral("a / 4 [lb]"), QStringLiteral("0.25 [lb]"));
    check(QStringLiteral("1 / 4 [lb]"), QStringLiteral("0.25 [lb]"));
    check(QStringLiteral("divide(a)"), QStringLiteral("0.25 [lb]"));
    check(QStringLiteral("a / -4 [lb]"), QStringLiteral("-0.25 [lb]"));
    check(QStringLiteral("a / 4e0 [lb]"), QStringLiteral("0.25 [lb]"));
    check(QStringLiteral("a / (2 + 2) [lb]"), QStringLiteral("0.25 [lb]"));
    check(QStringLiteral("a / [lb]"), QStringLiteral("1 / (1 [lb])"));

    // Use the value of the whole numerator, including unit cancellation.
    check(QStringLiteral("2 * c / 10 [MHz]"), QStringLiteral("59.9584916 [m]"));
    check(QStringLiteral("(c / c) / 4 [lb]"), QStringLiteral("0.25 [lb]"));
    check(QStringLiteral("1 + 4 [m] / 2 [m]"), QStringLiteral("3"));
    check(QStringLiteral("c / 2 / 10 [MHz]"), QStringLiteral("14.9896229 [m]"));
    check(QStringLiteral("c / 1e1 [MHz]"), QStringLiteral("29.9792458 [m]"));
    check(QStringLiteral("c / (5 + 5) [MHz]"), QStringLiteral("29.9792458 [m]"));
    check(QStringLiteral("c / -10 [MHz]"), QStringLiteral("-29.9792458 [m]"));
    check(QStringLiteral("c / 10 [MHz] / 2"), QStringLiteral("14.9896229 [m]"));
    define(QStringLiteral("frequency = 10 [MHz]"));
    check(QStringLiteral("c / frequency"), QStringLiteral("29.9792458 [m]"));

    // Parentheses and explicit multiplication always keep their stated grouping.
    check(QStringLiteral("a / (4 [lb])"), QStringLiteral("1 / (4 [lb])"));
    check(QStringLiteral("(c / 10) [MHz]"), QStringLiteral("c * 0.1 * [MHz]"));
    check(QStringLiteral("c / 10 * [MHz]"), QStringLiteral("c * 0.1 * [MHz]"));
    check(QStringLiteral("c / (10 [MHz])"), QStringLiteral("29.9792458 [m]"));
}

void test_unit_cancellation_and_duration_display()
{
    // Whitespace cannot change which factor belongs to the denominator.
    const QStringList gaps = {QString(), QStringLiteral(" "), QStringLiteral("  "),
                              QStringLiteral("\t"), QString(QChar(0x2009))};
    for (const QString& before : gaps) {
        for (const QString& after : gaps) {
            const auto checkUnitText = [&](const QString& expression, const char* expected) {
                ++eval_total_tests;
                DisplayErrorOnMismatch(__FILE__, __LINE__, qPrintable(expression),
                    UnitDisplayFormat::normalizeUnitTextForDisplay(expression).toStdString(),
                    expected, eval_failed_tests, eval_new_failed_tests);
            };
            checkUnitText(QStringLiteral("byte%1/%2h h").arg(before, after), "B");
            checkUnitText(QStringLiteral("h byte%1/%2h").arg(before, after), "B");
            checkUnitText(QString::fromUtf8("byte%1/%2h² h").arg(before, after), "B/h");
            checkUnitText(QStringLiteral("byte%1/%2h * h").arg(before, after), "B");
            checkUnitText(QString::fromUtf8("byte%1/%2h · h").arg(before, after), "B");
            checkUnitText(QString::fromUtf8("byte%1/%2h × h").arg(before, after), "B");
        }
    }

    // Short and long spellings must cancel identically in the displayed result.
    for (const QString& information : {QStringLiteral("B"), QStringLiteral("byte"),
                                       QStringLiteral("bit")}) {
        const QByteArray expected = (QStringLiteral("1[")
            + (information == QLatin1String("bit") ? QStringLiteral("b") : QStringLiteral("B"))
            + QLatin1Char(']')).toUtf8();
        for (const QString& divisor : {QStringLiteral("h"), QStringLiteral("hour")}) {
            for (const QString& multiplier : {QStringLiteral("h"), QStringLiteral("hour")}) {
                const QString expression = QStringLiteral("1 [%1/%2] × 1 [%3]")
                    .arg(information, divisor, multiplier);
                CHECK_EVAL_FORMAT(expression, expected.constData());
                CHECK_EVAL_FORMAT(QStringLiteral("1 [%3] × 1 [%1/%2]")
                    .arg(information, divisor, multiplier), expected.constData());
                // Recalling a displayed result must keep its value and dimension.
                eval->setExpression(expression);
                const Quantity original = eval->evalNoAssign();
                const QString display = NumberFormatter::format(original);
                CHECK_EVAL_FORMAT(display, expected.constData());
                CHECK_EVAL(QStringLiteral("(%1) -> [%2]").arg(expression, information),
                           (QStringLiteral("1 ") + information).toUtf8().constData());
            }
        }
    }

    CHECK_EVAL_FORMAT("1 / (10 [Hz])", "100[ms]");
    // Inverse time does not imply frequency rather than radioactive activity.
    CHECK_EVAL_FORMAT("1 / (10 [ms])", u8"100[s⁻¹]");
    CHECK_EVAL_FORMAT("1 / (10 [ms]) -> [Hz]", "100[Hz]");
    CHECK_EVAL_FORMAT("1 [J] / 1 [s]", "1[W]");
    CHECK_EVAL_FORMAT("1 [J] / 1 [W]", "1[s]");
    CHECK_EVAL_FORMAT("6 [mJ] / 2 [W]", "3[ms]");
    CHECK_EVAL_FORMAT("6 [kJ] / 2 [kW]", "3[s]");
    CHECK_EVAL_FORMAT("-2 [J] / 4 [W]", "-500[ms]");
    CHECK_EVAL_FORMAT("0 [MJ] / 1 [kW]", "0[s]");
    CHECK_EVAL_FORMAT("2 [W*h] / 4 [W]", "1800[s]");
    CHECK_EVAL_FORMAT("2 [J] / 4 [W] -> [min]", "0.00833333333333333333[min]");
    CHECK_EVAL_FORMAT("1 [J] / 1 [W] -> [s]", "1[s]");
    // W·s deliberately keeps the power-over-time context unless converted.
    CHECK_EVAL_FORMAT("1 [W] × 1 [s]", u8"1[W·s]");
    CHECK_EVAL_FORMAT("1 [W] × 1 [s] -> [J]", "1[J]");

    Settings* settings = Settings::instance();
    const bool oldComplexNumbers = settings->complexNumbers;
    const bool oldComplexMode = DMath::complexMode;
    const char oldImaginaryUnit = settings->imaginaryUnit;
    settings->complexNumbers = true;
    DMath::complexMode = true;
    for (char imaginaryUnit : {'i', 'j'}) {
        settings->imaginaryUnit = imaginaryUnit;
        CMath::setImaginaryUnitSymbol(QChar(imaginaryUnit));
        eval->initializeBuiltInVariables();
        for (const QString& unit : {QString::fromUtf8("Ω"), QStringLiteral("ohm")}) {
            const QString expression = QStringLiteral("(50 [%1] + 77%2 [%1]) / 50 [%1]")
                .arg(unit, QString(QChar(imaginaryUnit)));
            CHECK_EVAL_FORMAT(expression,
                (QStringLiteral("1+1.54") + QChar(imaginaryUnit)).toUtf8().constData());
        }
    }
    settings->complexNumbers = oldComplexNumbers;
    DMath::complexMode = oldComplexMode;
    settings->imaginaryUnit = oldImaginaryUnit;
    CMath::setImaginaryUnitSymbol(QChar(oldImaginaryUnit));
    eval->initializeBuiltInVariables();
}

void test_units_cgs()
{
    // Mechanical CGS units are exact multiples of SI units.
    CHECK_EVAL("[dyn] -> [N]", "0.00001 N");
    CHECK_EVAL("[dyne] -> [dyn]", "1 dyn");
    CHECK_EVAL("[erg] -> [J]", "0.0000001 J");
    CHECK_EVAL("1[dyn] * 1[cm] -> [erg]", "1 erg");
    CHECK_EVAL("[Ba] -> [Pa]", "0.1 Pa");
    CHECK_EVAL("1[dyn] / 1[cm^2] -> [Ba]", "1 Ba");
    CHECK_EVAL("[P] -> [Pa*s]", "0.1 Pa*s");
    CHECK_EVAL("[cP] -> [mPa*s]", "1 mPa*s");
    CHECK_EVAL("[St] -> [cm^2/s]", u8"1 cm²·s⁻¹");
    CHECK_EVAL("[cSt] -> [mm^2/s]", u8"1 mm²·s⁻¹");
    CHECK_EVAL("[Gal] -> [cm/s^2]", u8"1 cm·s⁻²");
    CHECK_EVAL("[mGal] -> [Gal]", "0.001 Gal");
    CHECK_EVAL("9.80665[m/s^2] -> [Gal]", "980.665 Gal");

    // Gauss, maxwell and oersted use the usual SI values.
    CHECK_EVAL("[G] -> [T]", "0.0001 T");
    CHECK_EVAL("[kG] -> [T]", "0.1 T");
    CHECK_EVAL("1[T] -> [G]", "10000 G");
    CHECK_EVAL(QString::fromUtf8("50[µT] -> [mG]"), "500 mG");
    CHECK_EVAL(QString::fromUtf8("[µG] -> [nT]"), "0.1 nT");
    CHECK_EVAL("[kOe] -> [Oe]", "1000 Oe");
    CHECK_EVAL("[Mx] -> [Wb]", "0.00000001 Wb");
    CHECK_EVAL("1[G] * 1[cm^2] -> [Mx]", "1 Mx");
    CHECK_EVAL("[Oe] -> [A/m]", u8"79.57747154594766788444 A·m⁻¹");
    CHECK_EVAL("1000[A/m] -> [Oe]", "12.56637061435917295385 Oe");
    // A magnetic moment of 1 erg/G (often written as 1 emu) is 0.001 J/T.
    CHECK_EVAL("1[erg] / 1[G] -> [J/T]", u8"0.001 J·T⁻¹");

    // Case matters: G is gauss and g is gram, St is stokes and st is stone.
    CHECK_EVAL("[g] -> [gram]", "1 gram");
    CHECK_EVAL("[G] -> [gauss]", "1 gauss");
    CHECK_EVAL("[kG] -> [kilogauss]", "1 kilogauss");
    CHECK_EVAL("[kg] -> [kilogram]", "1 kilogram");
    CHECK_EVAL("[St] -> [stokes]", "1 stokes");
    CHECK_EVAL("[st] -> [stone]", "1 stone");
    CHECK_EVAL("[Gal] -> [galileo]", "1 galileo");
    CHECK_EVAL_FAIL("[G] -> [g]");
    CHECK_EVAL_FAIL("[kG] -> [kg]");
    CHECK_EVAL_FAIL("[St] -> [st]");
    // There is no lowercase gal, so it cannot be mistaken for a gallon.
    CHECK_EVAL_FAIL("[gal]");

    // Results keep the CGS unit the user wrote.
    CHECK_EVAL_FORMAT("2[G]", "2[G]");
    CHECK_EVAL_FORMAT("2[kG]", "2[kG]");
    CHECK_EVAL_FORMAT("3[St]", "3[St]");
    CHECK_EVAL_FORMAT("3[st]", "3[st]");
    CHECK_EVAL_FORMAT("0.001 * 1[g]", "1[mg]");
    CHECK_EVAL_FORMAT("0.001 * 1[G]", "1[mG]");
    const QString quantitySpace(MathDsl::QuantSp);
    CHECK_DISPLAY_INTERPRETED("1[G]", QStringLiteral("1") + quantitySpace + QStringLiteral("[G]"));
    CHECK_DISPLAY_INTERPRETED("1[kG]", QStringLiteral("1") + quantitySpace + QStringLiteral("[kG]"));
    CHECK_DISPLAY_INTERPRETED("1[St]", QStringLiteral("1") + quantitySpace + QStringLiteral("[St]"));
    CHECK_DISPLAY_INTERPRETED("1[g]", QStringLiteral("1") + quantitySpace + QStringLiteral("[g]"));
    CHECK_DISPLAY_INTERPRETED("1[st]", QStringLiteral("1") + quantitySpace + QStringLiteral("[st]"));
    // Prefixed symbols must not fold into other units (fT is not ft).
    CHECK_DISPLAY_INTERPRETED("1[fT]", QStringLiteral("1") + quantitySpace + QStringLiteral("[fT]"));
    CHECK_DISPLAY_INTERPRETED("1[kT]", QStringLiteral("1") + quantitySpace + QStringLiteral("[kT]"));

    // CGS units are never picked on their own for a result.
    CHECK_EVAL_FORMAT("9.81[m]/[s]^2", u8"9.81[m·s⁻²]");
    CHECK_EVAL_FORMAT("0.005[m/s^2]", u8"0.005[m·s⁻²]");
    CHECK_EVAL_FORMAT("0.00005[T]", u8"50[µT]");
    CHECK_EVAL_FORMAT("0.001[Pa]*[s]", u8"0.001[Pa·s]");
    CHECK_EVAL_FORMAT("0.000001[m^2]/[s]", u8"0.000001[m²·s⁻¹]");
    CHECK_EVAL_FORMAT("79.6[A]/[m]", u8"79.6[m⁻¹·A]");
    CHECK_EVAL_FORMAT("1e-7[J]", "100[nJ]");
    CHECK_EVAL_FORMAT("1e-5[N]", u8"10[µN]");
    CHECK_EVAL_FORMAT("0.1[Pa]", "100[mPa]");
    CHECK_EVAL_FORMAT("1e-8[Wb]", "10[nWb]");

    const auto check = [](bool passed, const char* message) {
        ++eval_total_tests;
        if (!passed) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << "CGS unit lookup: " << message << "\t[NEW]" << endl;
        }
    };
    check(unitIdForName(QStringLiteral("G")) == UnitId::Gauss, "G is gauss");
    check(unitIdForName(QStringLiteral("g")) == UnitId::Gram, "g is gram");
    check(unitIdForName(QStringLiteral(" (St) ")) == UnitId::Stokes, "(St) is stokes");
    check(unitIdForName(QStringLiteral("st")) == UnitId::Stone, "st is stone");
    check(unitIdForName(QStringLiteral("gauss")) == UnitId::Gauss, "gauss is gauss");
    check(unitIdForName(QStringLiteral("kG")) == UnitId::Unknown, "kG is not kg");
    check(unitIdForName(QStringLiteral("kg")) == UnitId::Kilogram, "kg is kilogram");
    check(unitId(normalizeUnitName(QStringLiteral("g"))) == UnitId::Gram,
          "case-folded g stays gram");
    check(unitId(normalizeUnitName(QStringLiteral("st"))) == UnitId::Stone,
          "case-folded st stays stone");
}

void test_units()
{
    test_unit_cancellation_and_duration_display();
    test_unit_division_uses_numerator_quantity();
    test_units_conversion_parentheses();
    test_units_conversion_target_expressions();
    test_unit_and_variable_references();
    test_bare_units();
    test_units_display_propagation();
    test_units_short_aliases_and_si_prefixes();
    test_units_energy_per_geometry_display_scale();
    test_units_canonical_display_scale();
    test_units_angular_rate_display_scale();
    test_units_display_scale_round_trip();
    test_units_named_derived_canonicalization();
    test_units_current_quotients_show_ampere();
    test_units_display_prefix_never_reaches_calculations();
    test_units_typed_units_and_coarsest_sums();
    test_units_powers_keep_units();
    test_units_automatic_prefix_scaling();
    test_units_typed_units();
    test_units_result_units_modes();
    test_units_result_units_both_lines();
    test_units_result_units_final_checks();
    test_units_power_and_energy_units();
    test_units_power_units_phase4();
    test_units_semantic_families();
    test_units_derived_si_recognition_and_disambiguation();
    test_units_conversion_compatibility_and_canonicalization();
    test_fuel_units();
    test_units_temperature_affine_conversions();
    test_units_temperature_affine_negative_values();
    test_units_temperature_differences();
    test_units_temperature_ambiguous_operations();
    test_units_temperature_absolute_values();
    test_units_grouping_and_inverse_presentation();
    test_units_preferred_derived_forms_regressions();
    test_units_cgs();

    // Add/subtract must not mix a plain scalar with an explicitly unit-tagged
    // quantity, even when the unit dimension is mathematically dimensionless.
    CHECK_EVAL_FAIL("2 + 358 [deg]");
    CHECK_EVAL_FAIL("2 - 358 [deg]");

    // Multiplication remains valid with explicit angle units.
    ++eval_total_tests;
    eval->setExpression(QStringLiteral("2 * 358 [deg]"));
    eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tmultiply scalar by explicit angle unit\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    }

    // Exponentiation over explicit value+unit attachment is ambiguous.
    CHECK_EVAL_FAIL("2[kg]^2");
    CHECK_EVAL_FAIL(QString::fromUtf8("2[kg]²"));

    // numval: numerical value in base SI unless a target display unit is explicit.
    CHECK_EVAL("numval(3)", "3");
    CHECK_EVAL("numval(3 [m/s])", "3");
    CHECK_EVAL("numval(3 [km/s])", "3000");
    CHECK_EVAL("numval(3 [km/s] -> [cm/s])", "300000");
}

void test_unit_expression_powers()
{
    CHECK_EVAL("(2[m])^2", u8"4 metre²");
    CHECK_EVAL(QString::fromUtf8("(2[m])²"), u8"4 metre²");
    CHECK_EVAL("((2[m]))**2", u8"4 metre²");
    CHECK_EVAL("(2[m])^-2", u8"0.25 metre⁻²");
    CHECK_EVAL(QString::fromUtf8("(2[m])⁻²"), u8"0.25 metre⁻²");
    CHECK_EVAL("(2[m]+3[m])^2", u8"25 metre²");
    CHECK_EVAL("(2[m]/1[m])^2", "4");
    CHECK_EVAL("(2[m]/1[m])^(-2)", "0.25");
    CHECK_EVAL("[m]^2", u8"1 metre²");
    CHECK_EVAL("sqrt(4[m^2])^2", u8"4 metre²");
    CHECK_EVAL("((2[m/s])^2)/(4[m^2/s^2])", "1");
    CHECK_EVAL(QString::fromUtf8("(2[m])²+(3[m])²"), u8"13 metre²");
    CHECK_EVAL(QString::fromUtf8("1 × 10⁻³ + (2[m]/1[m])²"), "4.001");

    CHECK_EVAL_FAIL("2[m]^(-2)");
    CHECK_EVAL_FAIL(QString::fromUtf8("2[m]⁻²"));
    CHECK_EVAL_FAIL("(2[m])[s]^2");
    CHECK_EVAL_FAIL("2[]^2");

    Session reportSession;
    Evaluator* reportEvaluator = reportSession.evaluator();
    const auto checkReportExpression = [&](const QString& expression, const char* expected) {
        ++eval_total_tests;
        reportEvaluator->setExpression(expression);
        const Quantity result = reportEvaluator->evalUpdateAns();
        const QString actual = reportEvaluator->error().isEmpty()
            ? DMath::format(result, Format::Fixed()) : reportEvaluator->error();
        DisplayErrorOnMismatch(__FILE__, __LINE__, qPrintable(expression),
                               actual.toStdString(), expected,
                               eval_failed_tests, eval_new_failed_tests);
    };
    checkReportExpression(QStringLiteral("c=299792458[m/s]"), u8"299792458 metre·second⁻¹");
    checkReportExpression(
        QStringLiteral("1+1.602e-19[coulomb]*1[kV]/(9.109e-31[kg]*c^2)"),
        "1.00195681786123383108");
    checkReportExpression(
        QStringLiteral("c*sqrt(1-(1+1.602e-19[coulomb]*1[kV]/(9.109e-31[kg]*c^2))^-2)"),
        u8"18727260.54958148079607995581 metre·second⁻¹");
    checkReportExpression(
        QString::fromUtf8("c × sqrt(1 − (1 + (1.602 × 10⁻¹⁹[coulomb] × 1[kV])"
                          " / (9.109 × 10⁻³¹[kg] × c²))⁻²)"),
        u8"18727260.54958148079607995581 metre·second⁻¹");
}

// The history keeps the parentheses around a power base that change what an
// expression means. Every expression line and simplified line must give the
// same result when it is read back, and exports must show the same grouping.
void test_power_grouping_display()
{
    const auto failure = [](int line, const QString& what, const QString& result, const QString& expected) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << line << "]\t" << qPrintable(what) << "\t[NEW]" << endl
             << "\tResult   : " << qPrintable(result) << endl
             << "\tExpected : " << qPrintable(expected) << endl;
    };
    const auto evaluate = [](const QString& expression) {
        eval->setExpression(eval->autoFix(expression));
        return eval->evalUpdateAns();
    };
    const auto resultText = [](const Quantity& value) {
        return eval->error().isEmpty() ? NumberFormatter::format(value)
                                       : QStringLiteral("ERROR: ") + eval->error();
    };
    const auto plain = [](QString text) {
        return text.replace(UnicodeChars::NoBreakSpace, UnicodeChars::Space);
    };
    // Reads text from the display back and checks that it gives the result
    // of the input.
    const auto checkReadBack = [&](int line, const QString& input, const QString& text,
                                   const QString& expected) {
        ++eval_total_tests;
        const QString result = resultText(evaluate(Evaluator::expandSuperscriptPowers(text)));
        if (result != expected)
            failure(line, input + QStringLiteral(" read back from ") + text, result, expected);
    };

    Settings* settings = Settings::instance();
    const bool oldSimplify = settings->simplifyResultExpressions;
    const bool oldMultiple = settings->multipleResultLinesEnabled;
    settings->simplifyResultExpressions = false;
    settings->multipleResultLinesEnabled = false;
    for (const char* variable : PowerGroupingCases::variables)
        evaluate(QString::fromUtf8(variable));

    for (const auto& item : PowerGroupingCases::displayCases) {
        ++eval_total_tests;
        const QString input = QString::fromUtf8(item.input);
        const QString expected = QString::fromUtf8(item.expression) + QStringLiteral(" | ")
            + QString::fromUtf8(item.result);
        const Quantity value = evaluate(input);
        if (!eval->error().isEmpty()) {
            failure(__LINE__, input, QStringLiteral("ERROR: ") + eval->error(), expected);
            continue;
        }
        const QString interpreted = eval->interpretedExpression();
        const QStringList lines = ResultLineFormatUtils::formatResultLinesForDisplay(
            input, interpreted, value, true, true, eval);
        const QString shown = plain(lines.join(QStringLiteral(" | ")));
        if (shown != expected)
            failure(__LINE__, input, shown, expected);

        const QString original = resultText(value);
        checkReadBack(__LINE__, input, interpreted, original);
        checkReadBack(__LINE__, input, lines.value(0), original);
    }

    settings->simplifyResultExpressions = true;
    for (const auto& item : PowerGroupingCases::simplifiedCases) {
        ++eval_total_tests;
        const QString input = QString::fromUtf8(item.input);
        const Quantity value = evaluate(input);
        const QString original = resultText(value);
        const QString simplified = plain(ResultLineFormatUtils::simplifiedExpressionLineForDisplay(
            eval->interpretedExpression(), input, true, eval));
        if (simplified != QString::fromUtf8(item.simplified))
            failure(__LINE__, input + QStringLiteral(" (simplified)"), simplified,
                    QString::fromUtf8(item.simplified));
        if (!simplified.isEmpty())
            checkReadBack(__LINE__, input, simplified, original);
    }
    settings->simplifyResultExpressions = false;

    // Exports typeset the printed calculation. Its expression shows the same
    // grouping as the Expression Preview of the typed input. In MathML, a
    // grouped power base is a fenced row, and a unit power has none.
    const struct {
        const char* input;
        const char* latex;
        bool grouped;
    } exports[] = {
        {"2 kVA^2 / 1 kVA", R"(2\,[\mathrm{kVA}^{2}] / 1\,[\mathrm{kVA}] = 2\,\mathrm{kVA})", false},
        {"(2 kVA)^2 / 1 kVA", R"((2\,[\mathrm{kVA}])^{2} / 1\,[\mathrm{kVA}] = 4\,\mathrm{kVA})", true},
        {"2 kVA^(-1)", R"(2\,[\mathrm{kVA}^{-1}] = 2\,\mathrm{kVA}^{-1})", false},
        {"(2 kVA)^(-1)", R"((2\,[\mathrm{kVA}])^{-1} = 0.5\,\mathrm{kVA}^{-1})", true},
        {"4 m^2", R"(4\,[\mathrm{m}^{2}] = 4\,\mathrm{m}^{2})", false},
        {"(4 m)^2", R"((4\,[\mathrm{m}])^{2} = 16\,\mathrm{m}^{2})", true},
        {"2 cm^3", R"(2\,[\mathrm{cm}^{3}] = 2\,\mathrm{cm}^{3})", false},
        {"(2 cm)^3", R"((2\,[\mathrm{cm}])^{3} = 8\,\mathrm{cm}^{3})", true},
        {"4 m^(1/2)", R"(4\,\left[ \mathrm{m}^{\frac{1}{2}} \right] = 4\,\mathrm{m}^{\frac{1}{2}})", false},
        {"(4 m)^(1/2)", R"((4\,[\mathrm{m}])^{\frac{1}{2}} = 2\,\mathrm{m}^{\frac{1}{2}})", true},
        {"(2 m)^0", R"((2\,[\mathrm{m}])^{0} = 1)", true},
        {"2 m^0", R"(2\,[\mathrm{m}^{0}] = 2)", false},
        {"((2 m)^2)^3", R"(((2\,[\mathrm{m}])^{2})^{3} = 64\,\mathrm{m}^{6})", true},
        {"(2 m^2)^3", R"((2\,[\mathrm{m}^{2}])^{3} = 8\,\mathrm{m}^{6})", true},
        {"-(2 m)^2", R"(-(2\,[\mathrm{m}])^{2} = -4\,\mathrm{m}^{2})", true},
        {"-2 m^2", R"(-2\,[\mathrm{m}^{2}] = -2\,\mathrm{m}^{2})", false},
        {"(2[m])^2", R"((2\,[\mathrm{m}])^{2} = 4\,\mathrm{m}^{2})", true},
        {"(2 m s)^2", R"((2\,[\mathrm{m} \cdot \mathrm{s}])^{2} = 4\,\mathrm{m}^{2} \cdot \mathrm{s}^{2})", true},
        {"sqrt((4 m)^2)", R"(\sqrt{(4\,[\mathrm{m}])^{2}} = 4\,\mathrm{m})", true},
    };
    const QString fence = QStringLiteral(R"(<mo fence="true" stretchy="true">(</mo>)");
    for (const auto& item : exports) {
        ++eval_total_tests;
        const QString input = QString::fromUtf8(item.input);
        const Quantity value = evaluate(input);
        const QStringList lines = ResultLineFormatUtils::formatResultLinesForDisplay(
            input, eval->interpretedExpression(), value, true, true, eval);
        const QString latex = MathExport::calculationLatex(lines, *eval);
        const QString expected = QString::fromUtf8(item.latex);
        if (latex != expected)
            failure(__LINE__, input + QStringLiteral(" (LaTeX)"), latex, expected);

        ++eval_total_tests;
        const QString preview = MathExport::expressionLatex({input}, *eval);
        const QString printedExpression = latex.section(QStringLiteral(" = "), 0, 0);
        if (preview != printedExpression)
            failure(__LINE__, input + QStringLiteral(" (Expression Preview)"), preview, printedExpression);

        ++eval_total_tests;
        const QString mathMl = MathExport::calculationMathMl(lines, *eval);
        if (mathMl.contains(fence) != item.grouped)
            failure(__LINE__, input + QStringLiteral(" (MathML)"), mathMl,
                    item.grouped ? QStringLiteral("a fenced power base") : QStringLiteral("no fence"));
    }

    // Nested powers merge only where that cannot change the value. Read back,
    // every simplified expression gives the result of its input.
    const auto checkNestedPowers = [&](const auto& variables, const auto& cases) {
        for (const char* variable : variables)
            evaluate(QString::fromUtf8(variable));
        for (const auto& item : cases) {
            ++eval_total_tests;
            const QString input = QString::fromUtf8(item.input);
            const QString expected = QString::fromUtf8(item.simplified);
            const Quantity value = evaluate(input);
            if (!eval->error().isEmpty()) {
                failure(__LINE__, input, QStringLiteral("ERROR: ") + eval->error(), expected);
                continue;
            }
            const bool definition = eval->isUserFunctionAssign();
            const QString simplified = plain(Evaluator::formatInterpretedExpressionSimplifiedForDisplay(
                eval->interpretedExpression(), eval));
            if (simplified != expected)
                failure(__LINE__, input + QStringLiteral(" (nested power)"), simplified, expected);
            if (!definition)
                checkReadBack(__LINE__, input, simplified, resultText(value));
        }
    };
    checkNestedPowers(PowerGroupingCases::realNestedPowerVariables,
                      PowerGroupingCases::realNestedPowerCases);
    for (const char* name : {"f", "g", "h"})
        eval->unsetUserFunction(QString::fromLatin1(name));

    const bool oldComplexNumbers = settings->complexNumbers;
    const bool oldComplexMode = DMath::complexMode;
    settings->complexNumbers = true;
    DMath::complexMode = true;
    eval->initializeBuiltInVariables();
    checkNestedPowers(PowerGroupingCases::complexNestedPowerVariables,
                      PowerGroupingCases::complexNestedPowerCases);
    settings->complexNumbers = oldComplexNumbers;
    DMath::complexMode = oldComplexMode;
    eval->initializeBuiltInVariables();

    for (const char* name : {"x", "y", "a", "z"})
        eval->unsetVariable(QString::fromLatin1(name));
    settings->simplifyResultExpressions = oldSimplify;
    settings->multipleResultLinesEnabled = oldMultiple;
}

void test_percent_operator()
{
    CHECK_EVAL("50%", "0.5");
    CHECK_EVAL("(20+30)%", "0.5");
    CHECK_EVAL("50%%", "0.005");
    CHECK_EVAL("-50%", "-0.5");

    CHECK_EVAL("1000+12%", "1120");
    CHECK_EVAL(QString::fromUtf8("100\u205F+\u205F12%"), "112");
    CHECK_EVAL("1000-12%", "880");
    CHECK_EVAL("1000+125%", "2250");
    CHECK_EVAL("1000+(12%)", "1120");
    CHECK_EVAL("1000-(12%)", "880");
    CHECK_EVAL("1000+(-12%)", "880");
    CHECK_EVAL("1000-(-12%)", "1120");
    CHECK_EVAL("1000+(10+2)%", "1120");
    CHECK_EVAL("1000-(10+2)%", "880");

    CHECK_EVAL("1000+10%+10%", "1210");
    CHECK_EVAL("1000-10%-10%", "810");
    CHECK_EVAL("1000+10%-10%", "990");
    CHECK_EVAL("1000-10%+10%", "990");
    CHECK_EVAL("100+10%+10%+10%", "133.1");

    CHECK_EVAL("1000*12%", "120");
    CHECK_EVAL("12%*1000", "120");
    CHECK_EVAL("1000/25%", "4000");
    CHECK_EVAL("200+(10%*2)", "200.2");
    CHECK_EVAL("200+10%^2", "200.01");
    CHECK_EVAL("100+(10%+10%)", "100.11");
    CHECK_EVAL("100-(10%+10%)", "99.89");
    CHECK_EVAL("100-(10%-5%)", "99.905");

    CHECK_EVAL("1+2+3+10%", "6.6");
    CHECK_EVAL("1+(2+3)+10%", "6.6");
    CHECK_EVAL("(1+2+3)+10%", "6.6");
    CHECK_EVAL("1+2+(3+10%)", "6.3");
    CHECK_EVAL("1+99-10%", "90");
    CHECK_EVAL("(1+99)-10%", "90");
    CHECK_EVAL("1+(99-10%)", "90.1");

    CHECK_EVAL("200[metre]+10%", "220 metre");
    CHECK_EVAL("200[metre]-10%", "180 metre");
    CHECK_EVAL("200[metre]+10%+10%", "242 metre");

    CHECK_EVAL_FAIL("%");
    CHECK_EVAL_FAIL("100+%");

    CHECK_INTERPRETED("1000+12%", "1000+12%");
    CHECK_INTERPRETED("1+99+10%", "(1+99)+10%");
    CHECK_INTERPRETED("1+2+3+10%", "(1+2+3)+10%");
    CHECK_INTERPRETED("1+(2+3)+10%", "(1+(2+3))+10%");
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("1+99+10%"),
        QStringLiteral("100")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("+")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("10%"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("cos pi cos pi + 10%"),
        QString::fromUtf8("cos²(pi)")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("+")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("10%"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("1 + cos pi cos pi + 10%"),
        QStringLiteral("(cos²(pi)")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("+")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("1)")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("+")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("10%"));
    CHECK_EVAL(Evaluator::simplifyInterpretedExpression("100+12%"), "112");
    CHECK_EVAL(Evaluator::simplifyInterpretedExpression("1+2+3+10%"), "6.6");
    CHECK_EVAL(Evaluator::simplifyInterpretedExpression("1+(2+3)+10%"), "6.6");
    CHECK_EVAL(Evaluator::simplifyInterpretedExpression("1+cos pi cos pi+10%"), "2.2");
}

void test_bitwise_complement_operator()
{
    CHECK_EVAL("~~~~1", "1");
    CHECK_EVAL("~-~1", "-3");
    CHECK_EVAL("-~-1", "0");
    CHECK_EVAL("~~-1", "-1");
    CHECK_EVAL("(~2)^3", "-27");
    CHECK_EVAL("~(2^3)", "-9");
    CHECK_EVAL("~2^3", "-9");
    CHECK_EVAL("~(-5)", "4");
    CHECK_EVAL("-~(-1)", "0");
    CHECK_EVAL("-5 & 3", "3");
    CHECK_EVAL("-5 | 3", "-5");
    CHECK_EVAL("-5 ^ 3", "-125");
    CHECK_EVAL("~0 >> 1", "-1");
    CHECK_EVAL("~0 << 1", "-2");
    CHECK_EVAL("-1 >> 1", "-1");
    CHECK_EVAL("-8 >> 2", "-2");
    CHECK_EVAL("-9 >> 2", "-3");
    CHECK_EVAL("~1 & 1", "0");
    CHECK_EVAL("~1 | 1", "-1");
    CHECK_EVAL("1 | 2 & 3", "3");
    CHECK_EVAL("(1 | 2) & 3", "3");
    CHECK_EVAL("1 | (2 & 3)", "3");
    CHECK_EVAL("2*~3", "-8");
    CHECK_EVAL("~3*2", "-8");
    CHECK_EVAL("~(3*2)", "-7");
    CHECK_EVAL("~2^3&7", "7");
    CHECK_EVAL("~(2^3&7)", "-1");
    CHECK_EVAL("(~2^3)&7", "7");
    CHECK_EVAL("~(~(~1))", "-2");
    CHECK_EVAL("~(~(~(~1)))", "1");
    CHECK_EVAL("~5", "-6");
    CHECK_EVAL("~(~5)", "5");
    CHECK_EVAL("~(~(~5))", "-6");
    CHECK_EVAL("~(2^3) + ~3! * (~1 & 3) << 1", "-46");

    // Regression: keep unary minus and bitwise complement/function-not consistent.
    CHECK_EVAL("not(-1)", "0");
    CHECK_EVAL("~(-1)", "0");
    CHECK_EVAL("-not(-1)", "0");
    CHECK_EVAL("-~(-1)", "0");

    CHECK_EVAL("not(not(not(not(1))))", "1");
    CHECK_EVAL("not(-not(1))", "-3");
    CHECK_EVAL("-not(-1)", "0");
    CHECK_EVAL("not(not(-1))", "-1");
    CHECK_EVAL("(not(2))^3", "-27");
    CHECK_EVAL("not(2^3)", "-9");
    CHECK_EVAL("not(2^3)", "-9");
    CHECK_EVAL("not(-5)", "4");
    CHECK_EVAL("not(0) >> 1", "-1");
    CHECK_EVAL("not(0) << 1", "-2");
    CHECK_EVAL("not(1) & 1", "0");
    CHECK_EVAL("not(1) | 1", "-1");
    CHECK_EVAL("2*not(3)", "-8");
    CHECK_EVAL("not(3)*2", "-8");
    CHECK_EVAL("not(3*2)", "-7");
    CHECK_EVAL("not(2^3&7)", "-1");
    CHECK_EVAL("not(2^3&7)", "-1");
    CHECK_EVAL("(not(2^3))&7", "7");
    CHECK_EVAL("not(not(not(1)))", "-2");
    CHECK_EVAL("not(not(not(not(1))))", "1");
    CHECK_EVAL("not(5)", "-6");
    CHECK_EVAL("not(not(5))", "5");
    CHECK_EVAL("not(not(not(5)))", "-6");
    CHECK_EVAL("not(2^3) + not(3!) * (not(1) & 3) << 1", "-46");
}

void test_divide_by_zero()
{
    CHECK_DIV_BY_ZERO("1/0");
    CHECK_DIV_BY_ZERO("1 / sin 0");
    CHECK_DIV_BY_ZERO("1/sin(pi)");
    CHECK_DIV_BY_ZERO("1/sin (pi");
    CHECK_DIV_BY_ZERO("1/sin  pi");
    CHECK_DIV_BY_ZERO("1 / cos (pi/2)");
    CHECK_DIV_BY_ZERO("1 / cos(pi/2");
    CHECK_DIV_BY_ZERO("1/cos(pi/2)");
    CHECK_DIV_BY_ZERO("1/tan(0)");
    CHECK_DIV_BY_ZERO("1/tan 0");
    CHECK_DIV_BY_ZERO("-1/trunc(0.123)");
    CHECK_DIV_BY_ZERO("1/round(0.456)");
    CHECK_DIV_BY_ZERO("-1/binompmf(1;10;0)");
    CHECK_DIV_BY_ZERO("-345.3 / binompmf (1; 10; 0)");
    CHECK_DIV_BY_ZERO("mod(1;0)");
    CHECK_DIV_BY_ZERO("emod(1;0)");
    CHECK_DIV_BY_ZERO("powmod(2;10;0)");
}

void test_radix_char()
{
    // Backup current settings
    Settings* settings = Settings::instance();
    char radixCharacter = settings->radixCharacter();

    settings->setRadixCharacter('*');

    CHECK_EVAL("1+.5", "1.5");
    CHECK_EVAL("1+,5", "1.5");
    CHECK_EVAL(".5*,5", "0.25");
    CHECK_EVAL("1.01+2,02", "3.03");

    CHECK_EVAL("0b1.0 + 1", "2");
    CHECK_EVAL("0b1.1 * 1", "1.5");
    CHECK_EVAL("0b01.010 / 1", "1.25");
    CHECK_EVAL("-0b.010 - 1", "-1.25");

    CHECK_EVAL("0o.7 + 1", "1.875");
    CHECK_EVAL("-0o.7 + 1", "0.125");

    CHECK_EVAL("0x.f + 1", "1.9375");
    CHECK_EVAL("-0x.f + 1", "0.0625");

    CHECK_EVAL("1/.1", "10"); // ISSUE 151
    CHECK_EVAL("1/,1", "10"); // ISSUE 151

    // Test automatic detection of radix point when multiple choices are possible
    CHECK_EVAL("1,234.567", "1234.567");
    CHECK_EVAL("1.234,567", "1234.567");
    CHECK_EVAL_FAIL("1,2,3");
    CHECK_EVAL_FAIL("1.2.3");
    CHECK_EVAL("1,234,567.89", "1234567.89");
    CHECK_EVAL("1.234.567,89", "1234567.89");
    CHECK_EVAL("1,234.567,89", "1234.56789");
    CHECK_EVAL("1.234,567.89", "1234.56789");

    settings->setRadixCharacter('.');

    CHECK_EVAL("1+0.5", "1.5");
    CHECK_EVAL("1+0,5", "1.5");
    CHECK_EVAL("1/.1", "10");
    CHECK_EVAL("1/,1", "10");
    CHECK_EVAL("1,234.567", "1234.567");
    CHECK_EVAL("1.234,567", "1234.567");
    CHECK_EVAL_FAIL("1,2,3");
    CHECK_EVAL_FAIL("1.2.3");
    CHECK_EVAL("1,234,567.89", "1234567.89");
    CHECK_EVAL("1.234.567,89", "1234567.89");
    CHECK_EVAL("1,234.567,89", "1234.56789");
    CHECK_EVAL("1.234,567.89", "1234.56789");

    settings->setRadixCharacter(',');

    CHECK_EVAL("1+0.5", "1.5");
    CHECK_EVAL("1+0,5", "1.5");
    CHECK_EVAL("1/.1", "10");
    CHECK_EVAL("1/,1", "10");
    CHECK_EVAL("1,234.567", "1234.567");
    CHECK_EVAL("1.234,567", "1234.567");
    CHECK_EVAL_FAIL("1,2,3");
    CHECK_EVAL_FAIL("1.2.3");
    CHECK_EVAL("1,234,567.89", "1234567.89");
    CHECK_EVAL("1.234.567,89", "1234567.89");
    CHECK_EVAL("1,234.567,89", "1234.56789");
    CHECK_EVAL("1.234,567.89", "1234.56789");

    // Restore old settings
    settings->setRadixCharacter(radixCharacter);
}

void test_selected_decimal_separator_only()
{
    Settings* settings = Settings::instance();
    const auto previousStyle = settings->numberFormatStyle;
    const bool previousRestriction = settings->useSelectedDecimalSeparatorOnly;
    const auto restore = qScopeGuard([&]() {
        settings->useSelectedDecimalSeparatorOnly = previousRestriction;
        settings->numberFormatStyle = previousStyle;
        settings->applyNumberFormatStyle();
    });

    const auto checkEditorInput = [](const char* expression, const char* expected) {
        checkEval(__FILE__, __LINE__, expression, QString::fromLatin1(expression), expected,
                  0, expected == nullptr, false, Evaluator::ExpressionInput::CalculatorEditor);
    };

    settings->numberFormatStyle = Settings::NumberFormatThreeDigitSpaceDot;
    settings->applyNumberFormatStyle();
    settings->useSelectedDecimalSeparatorOnly = false;
    checkEditorInput("6.2+6,3", "12.5");

    settings->useSelectedDecimalSeparatorOnly = true;
    checkEditorInput("6.2+6,3", nullptr);
    checkEditorInput("6.2+6.3", "12.5");
    checkEditorInput("-0,5", nullptr);
    checkEditorInput(",5", nullptr);
    checkEditorInput("1,234", "1234");
    checkEditorInput("1,234.56", "1234.56");
    checkEditorInput("1.234,56", nullptr);
    checkEditorInput("1,2e3", nullptr);
    checkEditorInput(".12e-2", "0.0012");
    checkEditorInput("0x1,f", nullptr);
    checkEditorInput("0x1.f", "1.9375");
    checkEditorInput("1:02:03,5->[s]", nullptr);
    checkEditorInput("1:02:03.5->[s]", "3723.5 s");
    checkEditorInput("1,234:02->[min]", "74042 min");
    checkEditorInput("6.2+6.3 ? 6,3", "12.5");

    settings->numberFormatStyle = Settings::NumberFormatThreeDigitDotComma;
    settings->applyNumberFormatStyle();
    checkEditorInput("6,2+6.3", nullptr);
    checkEditorInput("6,2+6,3", "12.5");
    checkEditorInput("1.234,56", "1234.56");
    checkEditorInput("1,234.56", nullptr);
    checkEditorInput("0x1,f", "1.9375");
    checkEditorInput("1:02:03.5->[s]", nullptr);
    checkEditorInput("1:02:03,5->[s]", "3723.5 s");
    CHECK_EVAL("6.2+6,3", "12.5");

    settings->numberFormatStyle = Settings::NumberFormatThreeDigitDotCommaFraction;
    settings->applyNumberFormatStyle();
    checkEditorInput("1,234.56", "1.23456");
    checkEditorInput("1:02:03,123.45->[s]", "3723.12345 s");
}

void test_thousand_sep()
{
    // Common separators.
    CHECK_EVAL("12_345.678_9", "12345.6789");
    CHECK_EVAL("1234_5.67_89", "12345.6789");
    CHECK_EVAL("1234_56", "123456");
    CHECK_EVAL("_123456", "123456");
    CHECK_EVAL("123456_", "123456");
    CHECK_EVAL("123___456", "123456");
    CHECK_EVAL("._123456", "0.123456");

    CHECK_EVAL("12 345.678 9", "12345.6789");
//    CHECK_EVAL("12'345.678'9", "12345.6789");
    CHECK_EVAL(QString::fromUtf8("12·345.678·9"), "37333.224");
    CHECK_EVAL(QString::fromUtf8("12٫345.678٫9"), "12345.6789");
    CHECK_EVAL(QString::fromUtf8("12٬345.678٬9"), "12345.6789");
    CHECK_EVAL(QString::fromUtf8("12˙345.678˙9"), "12345.6789");
    CHECK_EVAL(QString::fromUtf8("12⎖345.678⎖9"), "12345.6789");

    // Punctuation/symbol separators.
    CHECK_EVAL("12$345.678~9", "12345.6789");
    CHECK_EVAL("12`345.678@9", "12345.6789");
    CHECK_EVAL(QString::fromUtf8("12€345.678€9"), "12345.6789");
    CHECK_EVAL(QString::fromUtf8("12£345.678£9"), "12345.6789");
    CHECK_EVAL(QString::fromUtf8("12¥345.678¥9"), "12345.6789");
    CHECK_EVAL(QString::fromUtf8("12₩345.678₩9"), "12345.6789");

    // Prefix/suffix separators are still accepted.
    CHECK_EVAL("$ 1234.567", "1234.567");
    CHECK_EVAL("1234.567 $", "1234.567");
    CHECK_EVAL(QString::fromUtf8("€ 1234.567"), "1234.567");
    CHECK_EVAL(QString::fromUtf8("1234.567 ¥"), "1234.567");
    CHECK_EVAL("$-10", "-10");
    CHECK_EVAL("$+10", "10");

    // Unicode letters between digits must not be silently ignored.
    CHECK_EVAL_FAIL(QString::fromUtf8("12天2"));
    CHECK_EVAL_FAIL(QString::fromUtf8("12é2"));
    CHECK_EVAL_FAIL(QString::fromUtf8("12ä2"));
    CHECK_EVAL_FAIL(QString::fromUtf8("12ß2"));
    CHECK_EVAL_FAIL(QString::fromUtf8("12Ж2"));
    CHECK_EVAL_FAIL(QString::fromUtf8("12π2"));
    CHECK_EVAL_FAIL(QString::fromUtf8("12Ω2"));
    CHECK_EVAL_FAIL(QString::fromUtf8("12क2"));
    CHECK_EVAL_FAIL(QString::fromUtf8("12م2"));
    CHECK_EVAL_FAIL(QString::fromUtf8("12あ2"));
    CHECK_EVAL_FAIL(QString::fromUtf8("12한2"));

    CHECK_EVAL_FAIL(QString::fromUtf8("1天234"));
    CHECK_EVAL_FAIL(QString::fromUtf8("12天345.67"));
    CHECK_EVAL_FAIL(QString::fromUtf8("12.34天56"));
    CHECK_EVAL_FAIL(QString::fromUtf8("12e3天4"));
    CHECK_EVAL_FAIL(QString::fromUtf8("0x1天2"));
    CHECK_EVAL_FAIL(QString::fromUtf8("0b10天01"));
    CHECK_EVAL_FAIL(QString::fromUtf8("0o12天34"));
}

void test_number_format_decimal_separator()
{
    Settings* settings = Settings::instance();
    const Settings::NumberFormatStyle oldNumberFormatStyle = settings->numberFormatStyle;

    settings->numberFormatStyle = Settings::NumberFormatNoGroupingDot;
    settings->applyNumberFormatStyle();
    CHECK_EVAL_FORMAT_EXACT("1/2", QStringLiteral("0.5"));

    settings->numberFormatStyle = Settings::NumberFormatNoGroupingComma;
    settings->applyNumberFormatStyle();
    CHECK_EVAL_FORMAT_EXACT("1/2", QStringLiteral("0,5"));

    settings->numberFormatStyle = oldNumberFormatStyle;
    settings->applyNumberFormatStyle();
}

void test_number_format_styles_matrix()
{
    struct NumberFormatCase {
        Settings::NumberFormatStyle style;
        QString base;
        QString shortValue;
        QString negative;
        QString integerOnly;
    };

    const NumberFormatCase cases[] = {
        {Settings::NumberFormatNoGroupingDot, QStringLiteral("1234567.1234567"),
            QStringLiteral("1234.56"), QStringLiteral("-1234567.1234567"), QStringLiteral("1234567")},
        {Settings::NumberFormatNoGroupingComma, QStringLiteral("1234567,1234567"),
            QStringLiteral("1234,56"), QStringLiteral("-1234567,1234567"), QStringLiteral("1234567")},
        {Settings::NumberFormatSIDot, QStringLiteral("1 234 567.123 456 7"),
            QStringLiteral("1 234.56"), QStringLiteral("-1 234 567.123 456 7"), QStringLiteral("1 234 567")},
        {Settings::NumberFormatSIComma, QStringLiteral("1 234 567,123 456 7"),
            QStringLiteral("1 234,56"), QStringLiteral("-1 234 567,123 456 7"), QStringLiteral("1 234 567")},
        {Settings::NumberFormatThreeDigitCommaDot, QStringLiteral("1,234,567.1234567"),
            QStringLiteral("1,234.56"), QStringLiteral("-1,234,567.1234567"), QStringLiteral("1,234,567")},
        {Settings::NumberFormatThreeDigitCommaDotFraction, QStringLiteral("1,234,567.123,456,7"),
            QStringLiteral("1,234.56"), QStringLiteral("-1,234,567.123,456,7"), QStringLiteral("1,234,567")},
        {Settings::NumberFormatThreeDigitDotComma, QStringLiteral("1.234.567,1234567"),
            QStringLiteral("1.234,56"), QStringLiteral("-1.234.567,1234567"), QStringLiteral("1.234.567")},
        {Settings::NumberFormatThreeDigitDotCommaFraction, QStringLiteral("1.234.567,123.456.7"),
            QStringLiteral("1.234,56"), QStringLiteral("-1.234.567,123.456.7"), QStringLiteral("1.234.567")},
        {Settings::NumberFormatThreeDigitSpaceDot, QStringLiteral("1 234 567.1234567"),
            QStringLiteral("1 234.56"), QStringLiteral("-1 234 567.1234567"), QStringLiteral("1 234 567")},
        {Settings::NumberFormatThreeDigitSpaceComma, QStringLiteral("1 234 567,1234567"),
            QStringLiteral("1 234,56"), QStringLiteral("-1 234 567,1234567"), QStringLiteral("1 234 567")},
        {Settings::NumberFormatThreeDigitUnderscoreDot, QStringLiteral("1_234_567.1234567"),
            QStringLiteral("1_234.56"), QStringLiteral("-1_234_567.1234567"), QStringLiteral("1_234_567")},
        {Settings::NumberFormatThreeDigitUnderscoreDotFraction, QStringLiteral("1_234_567.123_456_7"),
            QStringLiteral("1_234.56"), QStringLiteral("-1_234_567.123_456_7"), QStringLiteral("1_234_567")},
        {Settings::NumberFormatThreeDigitUnderscoreComma, QStringLiteral("1_234_567,1234567"),
            QStringLiteral("1_234,56"), QStringLiteral("-1_234_567,1234567"), QStringLiteral("1_234_567")},
        {Settings::NumberFormatThreeDigitUnderscoreCommaFraction, QStringLiteral("1_234_567,123_456_7"),
            QStringLiteral("1_234,56"), QStringLiteral("-1_234_567,123_456_7"), QStringLiteral("1_234_567")},
        {Settings::NumberFormatIndianCommaDot, QStringLiteral("12,34,567.1234567"),
            QStringLiteral("1,234.56"), QStringLiteral("-12,34,567.1234567"), QStringLiteral("12,34,567")}
    };

    Settings* settings = Settings::instance();
    const Settings::NumberFormatStyle oldNumberFormatStyle = settings->numberFormatStyle;
    const bool oldDigitGroupingIntegerPartOnly = settings->digitGroupingIntegerPartOnly;

    auto checkValue = [&](const QString& label, const QString& actual, const QString& expected, int style) {
        ++eval_total_tests;
        if (actual != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << label.toUtf8().constData() << "\t[NEW]" << endl
                 << "\tStyle    : " << style << endl
                 << "\tResult   : " << actual.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    };

    for (const auto& item : cases) {
        settings->numberFormatStyle = item.style;
        settings->applyNumberFormatStyle();

        checkValue(
            QStringLiteral("base literal formatting"),
            DisplayFormatUtils::applyDigitGroupingForDisplay(QStringLiteral("1234567.1234567")),
            item.base,
            static_cast<int>(item.style));

        checkValue(
            QStringLiteral("short literal formatting"),
            DisplayFormatUtils::applyDigitGroupingForDisplay(QStringLiteral("1234.56")),
            item.shortValue,
            static_cast<int>(item.style));

        checkValue(
            QStringLiteral("negative literal formatting"),
            DisplayFormatUtils::applyDigitGroupingForDisplay(QStringLiteral("-1234567.1234567")),
            item.negative,
            static_cast<int>(item.style));

        checkValue(
            QStringLiteral("integer literal formatting"),
            DisplayFormatUtils::applyDigitGroupingForDisplay(QStringLiteral("1234567")),
            item.integerOnly,
            static_cast<int>(item.style));
    }

    settings->numberFormatStyle = oldNumberFormatStyle;
    settings->applyNumberFormatStyle();
    settings->digitGroupingIntegerPartOnly = oldDigitGroupingIntegerPartOnly;
}

void test_multiplication_sign_setting()
{
    Settings* settings = Settings::instance();
    const char oldStyle = MultiplicationSign::runtimeStyle();
    const auto restore = qScopeGuard([oldStyle]() { MultiplicationSign::setRuntimeStyle(oldStyle); });
    Evaluator* evaluator = Evaluator::instance();

    const auto check = [](const char* what, char style, const QString& result, const QString& expected) {
        ++eval_total_tests;
        if (result == expected)
            return;
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "\tmultiplication sign '" << style << "': " << what << "\t[NEW]" << endl
             << "\tResult   : " << result.toUtf8().constData() << endl
             << "\tExpected : " << expected.toUtf8().constData() << endl;
    };
    const auto checkTrue = [&check](const char* what, char style, bool condition) {
        check(what, style, condition ? QStringLiteral("true") : QStringLiteral("false"),
              QStringLiteral("true"));
    };

    // The default is Auto, and a bad value changes nothing.
    check("default", 'a', QString(QLatin1Char(settings->multiplicationSign)), QStringLiteral("a"));
    MultiplicationSign::setRuntimeStyle(MultiplicationSign::Dot);
    MultiplicationSign::setRuntimeStyle('x');
    check("bad style", 'x', QString(QLatin1Char(MultiplicationSign::runtimeStyle())), QStringLiteral("d"));

    struct Case {
        char style;
        QString numbers; // 2 × 3 or 2*3
        QString symbol; // 2·x
        QString typed; // '*' after a digit
        QString groupAfterDigit; // '(' after a digit
        QString groupAfterName; // '(' after a name
        QString mathMlNumbers;
        QString mathMlSymbol;
    };
    const QString cross = QString(MathDsl::MulCrossOp);
    const QString dot = QString(MathDsl::MulDotOp);
    const QList<Case> cases = {
        {MultiplicationSign::Auto, cross, dot, cross, cross, dot,
         QStringLiteral("&#xD7;"), QStringLiteral("&#xB7;")},
        {MultiplicationSign::Dot, dot, dot, dot, dot, dot,
         QStringLiteral("&#xB7;"), QStringLiteral("&#xB7;")},
        {MultiplicationSign::Cross, cross, cross, cross, cross, cross,
         QStringLiteral("&#xD7;"), QStringLiteral("&#xD7;")},
    };
    for (const Case& item : cases) {
        MultiplicationSign::setRuntimeStyle(item.style);
        const char style = item.style;
        const auto spaced = [](const QString& sign) -> QString {
            return QStringLiteral(" ") + sign + QStringLiteral(" ");
        };

        // Expressions and result lines.
        check("number times number", style,
              DisplayFormatUtils::applyDigitGroupingForDisplay(QString::fromUtf8("2×3")),
              QStringLiteral("2") + spaced(item.numbers) + QStringLiteral("3"));
        check("asterisk", style,
              DisplayFormatUtils::applyDigitGroupingForDisplay(QStringLiteral("2*3")),
              QStringLiteral("2") + spaced(item.numbers) + QStringLiteral("3"));
        check("number times name", style,
              DisplayFormatUtils::applyDigitGroupingForDisplay(QString::fromUtf8("2·x")),
              QStringLiteral("2") + spaced(item.symbol) + QStringLiteral("x"));
        check("symbolic result", style,
              DisplayFormatUtils::applyDigitGroupingForDisplay(QString::fromUtf8("3 · cos(pi)")),
              QStringLiteral("3") + spaced(item.symbol) + QString::fromUtf8("cos(π)"));
        check("scientific notation", style,
              DisplayFormatUtils::applyDigitGroupingForDisplay(QString::fromUtf8("1.5 × 10³")),
              QStringLiteral("1.5") + spaced(item.numbers) + QString::fromUtf8("10³"));
        check("spaced symbolic result", style,
              DisplayFormatUtils::applyDigitGroupingForDisplay(QString::fromUtf8("2 · pi")),
              QStringLiteral("2") + spaced(item.symbol) + QString::fromUtf8("π"));
        // Unit products keep the dot.
        checkTrue("spaced unit product has no cross", style,
                  !DisplayFormatUtils::applyDigitGroupingForDisplay(QString::fromUtf8("3 × 2 [m·s]"))
                       .contains(QString::fromUtf8("m×s")));
        checkTrue("unit product has no cross", style,
                  !DisplayFormatUtils::applyDigitGroupingForDisplay(QString::fromUtf8("2[m·s]")).contains(cross));

        // Scientific notation in results.
        checkTrue("scientific notation tail", style,
                  RegExpPatterns::trailingPowerOfTenScientificNotation()
                      .match(QStringLiteral("1.5") + spaced(item.numbers) + QString::fromUtf8("10³"))
                      .hasMatch());

        // Typed signs in the editor.
        check("typed asterisk", style,
              EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
                  QStringLiteral("2"), 1, cross),
              spaced(item.typed));
        check("typed dot", style,
              EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
                  QStringLiteral("2"), 1, dot),
              spaced(item.symbol));
        check("group after digit", style,
              EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
                  QStringLiteral("2"), 1, QStringLiteral("(")),
              spaced(item.groupAfterDigit) + QStringLiteral("("));
        check("group after name", style,
              EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
                  QStringLiteral("x"), 1, QStringLiteral("(")),
              spaced(item.groupAfterName) + QStringLiteral("("));

        // Exports.
        checkTrue("MathML numbers", style,
                  MathExport::expressionMathMl({QStringLiteral("2*3")}, *evaluator).contains(item.mathMlNumbers));
        checkTrue("LaTeX numbers", style,
                  MathExport::expressionLatex({QStringLiteral("2*3")}, *evaluator)
                      .contains(item.numbers == cross ? QStringLiteral("\\times") : QStringLiteral("\\cdot")));
        checkTrue("LaTeX symbol", style,
                  MathExport::expressionLatex({QStringLiteral("2*x")}, *evaluator)
                      .contains(item.symbol == cross ? QStringLiteral("\\times") : QStringLiteral("\\cdot")));
        checkTrue("MathML symbol", style,
                  MathExport::expressionMathMl({QStringLiteral("2*x")}, *evaluator).contains(item.mathMlSymbol));

        // The sign never changes a value.
        evaluator->setExpression(QStringLiteral("2") + item.symbol + QStringLiteral("3")
                                 + item.numbers + QStringLiteral("4"));
        check("value", style, NumberFormatter::format(evaluator->evalNoAssign()), QStringLiteral("24"));
    }

}

void test_digit_group_spaces()
{
    const auto check = [](const QString& text, const QList<int>& actual, const QList<int>& expected) {
        ++eval_total_tests;
        if (actual == expected)
            return;
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        const auto list = [](const QList<int>& positions) {
            QStringList numbers;
            for (int position : positions)
                numbers.append(QString::number(position));
            return numbers.join(QLatin1Char(','));
        };
        cerr << __FILE__ << "[" << __LINE__ << "]\tdigit group spaces\t[NEW]" << endl
             << "\tText     : " << text.toUtf8().constData() << endl
             << "\tResult   : " << list(actual).toUtf8().constData() << endl
             << "\tExpected : " << list(expected).toUtf8().constData() << endl;
    };

    const struct {
        const char* text;
        QList<int> expected;
    } cases[] = {
        {"", {}},
        {"1234567", {}},
        {"1 234 567", {1, 5}},
        {"= 1 234.567 89 m", {3, 11}},
        {"= 1 234,567 89 m", {3, 11}},
        {"0.123 456 7", {5, 9}},
        {"1 234 + 5 678i", {1, 9}},
        {"{1 234; 5 678}", {2, 9}},
        {"= 9.898 989 899 × 10⁹", {7, 11}},
        {"1 234.5 678", {1}},
        // Hexadecimal and binary digits form groups of four.
        {"0x1 11E1", {3}},
        {"0x2 4E06 994b", {3, 8}},
        {"#1 FFFF", {2}},
        {"0b1 0101 1111", {3, 8}},
        {"0o1 234 567", {3, 7}},
        {"0d1 234 567", {3, 7}},
        // Other spaces keep their width.
        {"12 34", {}},
        {"1 2345", {}},
        {"1234 567", {}},
        {"12345 678", {}},
        {"1,234,567 m", {}},
        {"x1 234", {}},
        {"0xAB CD", {}},
        {"0x1F A", {}},
        {"0b1010 2", {}},
        {"12 + 345 - 678", {}},
        {"1\u00A0234", {}}
    };
    for (const auto& item : cases) {
        const QString text = QString::fromUtf8(item.text);
        check(text, NumberFormatter::digitGroupSpaces(text), item.expected);
    }

    // Every space that the number formats add is between two groups.
    Settings* settings = Settings::instance();
    const Settings::NumberFormatStyle oldNumberFormatStyle = settings->numberFormatStyle;
    const bool oldIntegerOnly = settings->digitGroupingIntegerPartOnly;
    for (const auto style : {Settings::NumberFormatThreeDigitSpaceDot, Settings::NumberFormatThreeDigitSpaceComma,
                             Settings::NumberFormatSIDot, Settings::NumberFormatSIComma}) {
        settings->numberFormatStyle = style;
        settings->applyNumberFormatStyle();
        for (const char* literal : {"0", "999", "1000", "-1234567.1234567", "0.0000001", "123456.1234",
                                    "1234567890123456789012345678901234567890", "1234567.5e-1000",
                                    "0x123456789ABCDEF", "0xABCDE.12345", "0b101010101", "0o1234567"}) {
            const QString text = DisplayFormatUtils::applyDigitGroupingForDisplay(QString::fromLatin1(literal));
            QList<int> spaces;
            for (int pos = 0; pos < text.size(); ++pos) {
                if (text.at(pos) == QLatin1Char(' '))
                    spaces.append(pos);
            }
            check(text, NumberFormatter::digitGroupSpaces(text), spaces);
        }
    }
    settings->numberFormatStyle = oldNumberFormatStyle;
    settings->applyNumberFormatStyle();
    settings->digitGroupingIntegerPartOnly = oldIntegerOnly;
}

void test_tolerant_number_input_with_dot_style()
{
    Settings* settings = Settings::instance();
    const Settings::NumberFormatStyle oldNumberFormatStyle = settings->numberFormatStyle;
    settings->numberFormatStyle = Settings::NumberFormatNoGroupingDot;
    settings->applyNumberFormatStyle();

    CHECK_EVAL("1,56", "1.56");
    CHECK_EVAL("12,56", "12.56");
    CHECK_EVAL("123,56", "123.56");
    CHECK_EVAL("1234,56", "1234.56");
    CHECK_EVAL("1,234.56", "1234.56");
    CHECK_EVAL("1.234,56", "1234.56");
    CHECK_EVAL("1,23456", "1.23456");
    CHECK_EVAL("1.23456", "1.23456");
    CHECK_EVAL("1,234,566.789,012", "1234566.789012");
    CHECK_EVAL("1.234.566,789.012", "1234566.789012");

    settings->numberFormatStyle = oldNumberFormatStyle;
    settings->applyNumberFormatStyle();
}

void test_number_format_style_behavior_all_supported_styles()
{
    struct NumberFormatBehaviorCase {
        Settings::NumberFormatStyle style;
        QString displayExpected;
    };

    const NumberFormatBehaviorCase cases[] = {
        {Settings::NumberFormatNoGroupingDot, QStringLiteral("1234567.12345")},
        {Settings::NumberFormatNoGroupingComma, QStringLiteral("1234567,12345")},
        {Settings::NumberFormatThreeDigitCommaDot, QStringLiteral("1,234,567.12345")},
        {Settings::NumberFormatThreeDigitDotComma, QStringLiteral("1.234.567,12345")},
        {Settings::NumberFormatThreeDigitSpaceDot, QStringLiteral("1 234 567.12345")},
        {Settings::NumberFormatSIDot, QStringLiteral("1 234 567.123 45")},
        {Settings::NumberFormatThreeDigitSpaceComma, QStringLiteral("1 234 567,12345")},
        {Settings::NumberFormatSIComma, QStringLiteral("1 234 567,123 45")},
        {Settings::NumberFormatThreeDigitCommaDotFraction, QStringLiteral("1,234,567.123,45")},
        {Settings::NumberFormatThreeDigitDotCommaFraction, QStringLiteral("1.234.567,123.45")},
        {Settings::NumberFormatThreeDigitUnderscoreDot, QStringLiteral("1_234_567.12345")},
        {Settings::NumberFormatThreeDigitUnderscoreDotFraction, QStringLiteral("1_234_567.123_45")},
        {Settings::NumberFormatThreeDigitUnderscoreComma, QStringLiteral("1_234_567,12345")},
        {Settings::NumberFormatThreeDigitUnderscoreCommaFraction, QStringLiteral("1_234_567,123_45")},
        {Settings::NumberFormatIndianCommaDot, QStringLiteral("12,34,567.12345")}
    };

    Settings* settings = Settings::instance();
    const Settings::NumberFormatStyle oldNumberFormatStyle = settings->numberFormatStyle;

    auto checkValue = [&](const QString& label, const QString& actual, const QString& expected, int style) {
        ++eval_total_tests;
        if (actual != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << label.toUtf8().constData() << "\t[NEW]" << endl
                 << "\tStyle    : " << style << endl
                 << "\tResult   : " << actual.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    };

    for (const auto& item : cases) {
        settings->numberFormatStyle = item.style;
        settings->applyNumberFormatStyle();

        checkValue(
            QStringLiteral("style display sample formatting"),
            DisplayFormatUtils::applyDigitGroupingForDisplay(QStringLiteral("1234567.12345")),
            item.displayExpected,
            static_cast<int>(item.style));

        eval->setExpression(QStringLiteral("1234567.12345"));
        Quantity evaluated = eval->evalUpdateAns();
        QString exact = NumberFormatter::format(evaluated);
        exact.replace(QString::fromUtf8("−"), "-");

        QString exactExpected = QStringLiteral("1234567");
        exactExpected += QChar(settings->decimalSeparator());
        exactExpected += QStringLiteral("12345");
        checkValue(
            QStringLiteral("style selected exact evaluation formatting"),
            exact,
            exactExpected,
            static_cast<int>(item.style));
    }

    settings->numberFormatStyle = oldNumberFormatStyle;
    settings->applyNumberFormatStyle();
}

void test_tolerant_number_input_all_styles()
{
    Settings* settings = Settings::instance();
    const Settings::NumberFormatStyle oldNumberFormatStyle = settings->numberFormatStyle;

    const Settings::NumberFormatStyle styles[] = {
        Settings::NumberFormatNoGroupingDot,
        Settings::NumberFormatNoGroupingComma,
        Settings::NumberFormatSIDot,
        Settings::NumberFormatSIComma,
        Settings::NumberFormatThreeDigitCommaDot,
        Settings::NumberFormatThreeDigitCommaDotFraction,
        Settings::NumberFormatThreeDigitDotComma,
        Settings::NumberFormatThreeDigitDotCommaFraction,
        Settings::NumberFormatThreeDigitSpaceDot,
        Settings::NumberFormatThreeDigitSpaceComma,
        Settings::NumberFormatThreeDigitUnderscoreDot,
        Settings::NumberFormatThreeDigitUnderscoreDotFraction,
        Settings::NumberFormatThreeDigitUnderscoreComma,
        Settings::NumberFormatThreeDigitUnderscoreCommaFraction,
        Settings::NumberFormatIndianCommaDot
    };

    const struct {
        const char* expr;
        const char* expected;
    } cases[] = {
        {"1,56", "1.56"},
        {"12,56", "12.56"},
        {"123,56", "123.56"},
        {"1234,56", "1234.56"},
        {"1,234.56", "1234.56"},
        {"1.234,56", "1234.56"},
        {"1,23456", "1.23456"},
        {"1.23456", "1.23456"},
        {"1,234,566.789,012", "1234566.789012"},
        {"1.234.566,789.012", "1234566.789012"},
        // Malformed punctuation groups must report an error.
        {"1.123123,123123,32", nullptr},
        {"1,234,566.564,454545,45.23", nullptr},
        {"1.23.23,42342 242.4", nullptr},
        {"12,3.23,42342 242.4", nullptr}
    };

    for (const auto style : styles) {
        settings->numberFormatStyle = style;
        settings->applyNumberFormatStyle();
        for (const auto& c : cases) {
            if (!c.expected) {
                CHECK_EVAL_FAIL(c.expr);
                continue;
            }
            const bool selectedFraction =
                (style == Settings::NumberFormatThreeDigitCommaDotFraction && QString::fromLatin1(c.expr) == QStringLiteral("1.234,56"))
                || (style == Settings::NumberFormatThreeDigitDotCommaFraction && QString::fromLatin1(c.expr) == QStringLiteral("1,234.56"));
            CHECK_EVAL(c.expr, selectedFraction ? "1.23456" : c.expected);
        }
    }

    settings->numberFormatStyle = oldNumberFormatStyle;
    settings->applyNumberFormatStyle();
}

void test_single_grouping_separator_uses_number_format()
{
    Settings* settings = Settings::instance();
    const auto oldStyle = settings->numberFormatStyle;
    const bool oldIntegerOnly = settings->digitGroupingIntegerPartOnly;
    for (const auto style : {Settings::NumberFormatThreeDigitCommaDot,
                             Settings::NumberFormatThreeDigitCommaDotFraction,
                             Settings::NumberFormatIndianCommaDot,
                             Settings::NumberFormatThreeDigitDotComma,
                             Settings::NumberFormatThreeDigitDotCommaFraction}) {
        settings->numberFormatStyle = style;
        settings->applyNumberFormatStyle();
        const QString grouping = settings->digitGroupingSeparator();
        const QString decimal(QChar(settings->decimalSeparator()));
        CHECK_EVAL("1" + grouping + "000*2", "2000");
        CHECK_EVAL("-12" + grouping + "345", "-12345");
        CHECK_EVAL("1" + grouping + "234e2", "123400");
        CHECK_EVAL("0d1" + grouping + "234", "1234");
        CHECK_EVAL("1" + grouping + "000 [m] / [m]", "1000");
        CHECK_EVAL("1" + grouping + "000:00 -> [h]", "1000 h");
        CHECK_EVAL("1" + grouping + QString::fromUtf8("000° -> [degree]"), "1000°");
        CHECK_EVAL("1" + decimal + "234", "1.234");
        CHECK_EVAL("0" + decimal + "123", "0.123");
        CHECK_EVAL(grouping + "123", "0.123");
        CHECK_EVAL("1" + grouping + "23", "1.23");
        CHECK_EVAL("1" + grouping + "23456", "1.23456");
        CHECK_EVAL("1" + grouping + "000" + decimal + "0*2", "2000");
        CHECK_EVAL("1" + decimal + "000" + grouping + "23",
                   settings->digitGroupingIntegerPartOnly ? "1000.23" : "1.00023");
        CHECK_EVAL("1" + decimal + "234" + decimal + "567" + grouping + "12345",
                   "1234567.12345");
    }
    settings->numberFormatStyle = oldStyle;
    settings->applyNumberFormatStyle();
    settings->digitGroupingIntegerPartOnly = oldIntegerOnly;
}

void test_grouped_input_without_display_grouping()
{
    Settings* settings = Settings::instance();
    const auto oldStyle = settings->numberFormatStyle;
    const bool oldIntegerOnly = settings->digitGroupingIntegerPartOnly;
    for (const auto style : {Settings::NumberFormatNoGroupingDot,
                             Settings::NumberFormatNoGroupingComma,
                             Settings::NumberFormatSIDot,
                             Settings::NumberFormatSIComma,
                             Settings::NumberFormatThreeDigitSpaceDot,
                             Settings::NumberFormatThreeDigitSpaceComma,
                             Settings::NumberFormatThreeDigitUnderscoreDot,
                             Settings::NumberFormatThreeDigitUnderscoreDotFraction,
                             Settings::NumberFormatThreeDigitUnderscoreComma,
                             Settings::NumberFormatThreeDigitUnderscoreCommaFraction}) {
        settings->numberFormatStyle = style;
        settings->applyNumberFormatStyle();
        const QString decimal(QChar(settings->decimalSeparator()));
        const QString grouping = decimal == QStringLiteral(".") ? QStringLiteral(",") : QStringLiteral(".");
        CHECK_EVAL("1" + grouping + QString::fromUtf8("000 × 2"), "2000");
        CHECK_EVAL("1" + decimal + QString::fromUtf8("000 × 2"), "2");
        CHECK_EVAL("12" + grouping + "345e2", "1234500");
        CHECK_EVAL("1" + grouping + "23", "1.23");
        CHECK_EVAL("1" + grouping + "000" + decimal + "23", "1000.23");
        CHECK_EVAL("1" + decimal + "000" + grouping + "23", "1000.23");
    }
    settings->numberFormatStyle = oldStyle;
    settings->applyNumberFormatStyle();
    settings->digitGroupingIntegerPartOnly = oldIntegerOnly;
}

void test_validated_number_format_examples()
{
    Settings* settings = Settings::instance();
    const auto oldStyle = settings->numberFormatStyle;
    const bool oldIntegerOnly = settings->digitGroupingIntegerPartOnly;
    for (const auto& format : NumberFormatCases::formats) {
        settings->numberFormatStyle = format.style;
        settings->applyNumberFormatStyle();
        for (size_t i = 0; i <= NumberFormatCases::inputs.size(); ++i) {
            const bool example = i == NumberFormatCases::inputs.size();
            const char* input = example ? format.example : NumberFormatCases::inputs.at(i);
            const char* expectedValue = example ? "1234567.12345" : NumberFormatCases::numericValue(format, i);
            const char* expectedOutput = example ? format.example : format.outputs.at(i);
            CHECK_EVAL(QString::fromUtf8(input), expectedValue);
            const Quantity value = eval->getVariable(QStringLiteral("ans")).value();
            ++eval_total_tests;
            const QString displayed = DisplayFormatUtils::applyDigitGroupingForDisplay(
                NumberFormatter::format(value, 'f', -1, false, ComplexForm::Rectangular));
            const QByteArray label = QStringLiteral("format %1: %2")
                .arg(QString::fromUtf8(format.example), QString::fromUtf8(input)).toUtf8();
            DisplayErrorOnMismatch(__FILE__, __LINE__, label.constData(), displayed.toStdString(),
                                   expectedOutput, eval_failed_tests, eval_new_failed_tests);
        }
    }
    settings->numberFormatStyle = oldStyle;
    settings->applyNumberFormatStyle();
    settings->digitGroupingIntegerPartOnly = oldIntegerOnly;
}

void test_ambiguous_fractional_grouping_prefers_ungrouped()
{
    Settings* settings = Settings::instance();
    const auto oldStyle = settings->numberFormatStyle;
    const bool oldIntegerOnly = settings->digitGroupingIntegerPartOnly;
    for (const auto& item : FractionalGroupingCases::cases) {
        settings->numberFormatStyle = item.style;
        settings->applyNumberFormatStyle();
        CHECK_EVAL(QString::fromUtf8(item.input), item.value);
        const Quantity value = eval->getVariable(QStringLiteral("ans")).value();
        const QString displayed = DisplayFormatUtils::applyDigitGroupingForDisplay(
            NumberFormatter::format(value, 'f', -1, false, ComplexForm::Rectangular));
        const QByteArray label = QStringLiteral("fractional grouping style %1: %2")
            .arg(int(item.style)).arg(QString::fromUtf8(item.input)).toUtf8();
        ++eval_total_tests;
        DisplayErrorOnMismatch(__FILE__, __LINE__, label.constData(), displayed.toStdString(),
                               item.output, eval_failed_tests, eval_new_failed_tests);
    }
    settings->numberFormatStyle = oldStyle;
    settings->applyNumberFormatStyle();
    settings->digitGroupingIntegerPartOnly = oldIntegerOnly;
}

void test_number_grouping_edge_cases()
{
    Settings* settings = Settings::instance();
    const auto oldStyle = settings->numberFormatStyle;
    for (auto style : {Settings::NumberFormatNoGroupingDot, Settings::NumberFormatNoGroupingComma}) {
        settings->numberFormatStyle = style;
        settings->applyNumberFormatStyle();
        const auto& cases = style == Settings::NumberFormatNoGroupingDot
            ? NumberGroupingEdgeCases::dotCases : NumberGroupingEdgeCases::commaCases;
        for (const auto& item : cases) {
            if (item.value)
                CHECK_EVAL(item.input, item.value);
            else
                CHECK_EVAL_FAIL(item.input);
        }
        CHECK_EVAL_FAIL("1,,234:00");
        CHECK_EVAL("0xffef,ffff,ffff,ffff", "18442240474082181119");
        CHECK_EVAL("0b1010,1010,1010", "2730");
        CHECK_EVAL("0o123,456,701", "21913025");
        QString formatted;
        const bool ok = NumberFormatter::tryFormatStandaloneNumericLiteralForDisplay(
            QStringLiteral("0x0bad.f"), &formatted);
        ++eval_total_tests;
        DisplayErrorOnMismatch(__FILE__, __LINE__, "hexadecimal mantissa starting with 0b",
                               ok ? formatted.toStdString() : "<invalid>",
                               style == Settings::NumberFormatNoGroupingDot ? "0x0bad.f" : "0x0bad,f",
                               eval_failed_tests, eval_new_failed_tests);
    }
    settings->numberFormatStyle = oldStyle;
    settings->applyNumberFormatStyle();
}

void test_malformed_number_grouping_all_formats()
{
    Settings* settings = Settings::instance();
    const auto oldStyle = settings->numberFormatStyle;
    const bool oldIntegerOnly = settings->digitGroupingIntegerPartOnly;
    for (const auto& format : NumberFormatCases::formats) {
        settings->numberFormatStyle = format.style;
        settings->applyNumberFormatStyle();
        for (const char* input : MalformedNumberGroupingCases::decimal)
            CHECK_EVAL_FAIL(input);
        for (const char* input : MalformedNumberGroupingCases::nondecimal) {
            CHECK_EVAL_FAIL(input);
            QString formatted;
            const bool ok = NumberFormatter::tryFormatStandaloneNumericLiteralForDisplay(
                QString::fromLatin1(input), &formatted);
            const QByteArray label = QStringLiteral("malformed standalone grouping, style %1: %2")
                .arg(int(format.style)).arg(QString::fromLatin1(input)).toUtf8();
            ++eval_total_tests;
            DisplayErrorOnMismatch(__FILE__, __LINE__, label.constData(),
                                   ok ? "accepted" : "rejected", "rejected",
                                   eval_failed_tests, eval_new_failed_tests);
        }
    }
    settings->numberFormatStyle = oldStyle;
    settings->applyNumberFormatStyle();
    settings->digitGroupingIntegerPartOnly = oldIntegerOnly;
}

void test_decimal_input_without_display_grouping()
{
    Settings* settings = Settings::instance();
    const auto oldStyle = settings->numberFormatStyle;
    const bool oldIntegerOnly = settings->digitGroupingIntegerPartOnly;
    settings->numberFormatStyle = Settings::NumberFormatNoGroupingDot;
    settings->applyNumberFormatStyle();
    for (const auto& item : DecimalInputCases::cases)
        CHECK_EVAL(item.input, item.value);
    settings->numberFormatStyle = oldStyle;
    settings->applyNumberFormatStyle();
    settings->digitGroupingIntegerPartOnly = oldIntegerOnly;
}

void test_decimal_input_all_number_formats()
{
    Settings* settings = Settings::instance();
    const auto oldStyle = settings->numberFormatStyle;
    const bool oldIntegerOnly = settings->digitGroupingIntegerPartOnly;
    for (const auto& format : DecimalInputCases::formats) {
        settings->numberFormatStyle = format.style;
        settings->applyNumberFormatStyle();
        for (size_t i = 0; i < DecimalInputCases::cases.size(); ++i) {
            const auto& item = DecimalInputCases::cases.at(i);
            CHECK_EVAL(item.input, item.value);
            const Quantity value = eval->getVariable(QStringLiteral("ans")).value();
            const QString displayed = DisplayFormatUtils::applyDigitGroupingForDisplay(
                NumberFormatter::format(value, 'f', -1, false, ComplexForm::Rectangular));
            const QByteArray label = QStringLiteral("decimal format %1: %2")
                .arg(QString::fromUtf8(format.example), QString::fromLatin1(item.input)).toUtf8();
            ++eval_total_tests;
            DisplayErrorOnMismatch(__FILE__, __LINE__, label.constData(), displayed.toStdString(),
                                   format.outputs.at(i), eval_failed_tests, eval_new_failed_tests);
        }
    }
    settings->numberFormatStyle = oldStyle;
    settings->applyNumberFormatStyle();
    settings->digitGroupingIntegerPartOnly = oldIntegerOnly;
}

void test_number_input_interpreted_expressions_all_formats()
{
    Settings* settings = Settings::instance();
    const auto oldStyle = settings->numberFormatStyle;
    const bool oldIntegerOnly = settings->digitGroupingIntegerPartOnly;
    for (size_t index = 0; index < NumberFormatCases::formats.size(); ++index) {
        const auto& format = NumberFormatCases::formats.at(index);
        settings->numberFormatStyle = format.style;
        settings->applyNumberFormatStyle();
        for (const auto& item : InterpretedNumberCases::forFormat(index)) {
            const QByteArray label = QStringLiteral("interpreted number, format %1: %2")
                .arg(QString::fromUtf8(format.example), item.input).toUtf8();
            const QByteArray expected = item.interpreted.toUtf8();
            checkInterpreted(__FILE__, __LINE__, label.constData(), item.input, expected.constData());
            ++eval_total_tests;
            const QString displayed = ResultLineFormatUtils::formattedExpressionLineForDisplay(
                item.input, eval->interpretedExpression(), eval);
            DisplayErrorOnMismatch(__FILE__, __LINE__, label.constData(), displayed.toStdString(),
                                   item.displayed.toUtf8().constData(), eval_failed_tests, eval_new_failed_tests);
        }
    }
    settings->numberFormatStyle = oldStyle;
    settings->applyNumberFormatStyle();
    settings->digitGroupingIntegerPartOnly = oldIntegerOnly;
}

void test_settings_default_result_line_behavior()
{
    Settings* settings = Settings::instance();

    const bool oldComplexNumbers = settings->complexNumbers;
    const bool oldMultipleLinesEnabled = settings->multipleResultLinesEnabled;
    const bool oldSecondaryEnabled = settings->secondaryResultEnabled;
    const bool oldTertiaryEnabled = settings->tertiaryResultEnabled;
    const bool oldQuaternaryEnabled = settings->quaternaryResultEnabled;
    const bool oldQuinaryEnabled = settings->quinaryResultEnabled;
    const char oldImaginaryUnit = settings->imaginaryUnit;
    const Settings::NumberFormatStyle oldNumberFormatStyle = settings->numberFormatStyle;

    // Emulate first-launch defaults for this behavior check.
    settings->complexNumbers = false;
    settings->multipleResultLinesEnabled = false;
    settings->secondaryResultEnabled = false;
    settings->tertiaryResultEnabled = false;
    settings->quaternaryResultEnabled = false;
    settings->quinaryResultEnabled = false;
    settings->imaginaryUnit = 'i';
    settings->numberFormatStyle = Settings::NumberFormatNoGroupingDot;
    settings->applyNumberFormatStyle();

    auto checkBool = [](const char* file, int line, const char* label, bool actual, bool expected) {
        ++eval_total_tests;
        if (actual != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << file << "[" << line << "]\t" << label << "\t[NEW]" << endl
                 << "\tResult   : " << (actual ? "true" : "false") << endl
                 << "\tExpected : " << (expected ? "true" : "false") << endl;
        }
    };

    auto checkChar = [](const char* file, int line, const char* label, char actual, char expected) {
        ++eval_total_tests;
        if (actual != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << file << "[" << line << "]\t" << label << "\t[NEW]" << endl
                 << "\tResult   : " << actual << endl
                 << "\tExpected : " << expected << endl;
        }
    };

    auto checkInt = [](const char* file, int line, const char* label, int actual, int expected) {
        ++eval_total_tests;
        if (actual != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << file << "[" << line << "]\t" << label << "\t[NEW]" << endl
                 << "\tResult   : " << actual << endl
                 << "\tExpected : " << expected << endl;
        }
    };

    checkBool(__FILE__, __LINE__, "complex numbers default disabled", settings->complexNumbers, false);
    checkBool(__FILE__, __LINE__, "multiple result lines default disabled",
              settings->multipleResultLinesEnabled, false);
    checkBool(__FILE__, __LINE__, "secondary line default disabled", settings->secondaryResultEnabled, false);
    checkBool(__FILE__, __LINE__, "tertiary line default disabled", settings->tertiaryResultEnabled, false);
    checkBool(__FILE__, __LINE__, "quaternary line default disabled", settings->quaternaryResultEnabled, false);
    checkBool(__FILE__, __LINE__, "quinary line default disabled", settings->quinaryResultEnabled, false);
    checkChar(__FILE__, __LINE__, "default imaginary unit", settings->imaginaryUnit, 'i');
    checkInt(__FILE__, __LINE__, "default number format style",
             static_cast<int>(settings->numberFormatStyle),
             static_cast<int>(Settings::NumberFormatNoGroupingDot));

    settings->complexNumbers = oldComplexNumbers;
    settings->multipleResultLinesEnabled = oldMultipleLinesEnabled;
    settings->secondaryResultEnabled = oldSecondaryEnabled;
    settings->tertiaryResultEnabled = oldTertiaryEnabled;
    settings->quaternaryResultEnabled = oldQuaternaryEnabled;
    settings->quinaryResultEnabled = oldQuinaryEnabled;
    settings->imaginaryUnit = oldImaginaryUnit;
    settings->numberFormatStyle = oldNumberFormatStyle;
    settings->applyNumberFormatStyle();
}

void test_extra_result_lines_profile_formatting()
{
    Settings* settings = Settings::instance();
    const bool oldMultipleResultLinesEnabled = settings->multipleResultLinesEnabled;
    const bool oldSecondaryResultEnabled = settings->secondaryResultEnabled;
    const bool oldTertiaryResultEnabled = settings->tertiaryResultEnabled;
    const bool oldQuaternaryResultEnabled = settings->quaternaryResultEnabled;
    const bool oldQuinaryResultEnabled = settings->quinaryResultEnabled;
    const char oldAlternativeResultFormat = settings->alternativeResultFormat;
    const char oldTertiaryResultFormat = settings->tertiaryResultFormat;
    const char oldQuaternaryResultFormat = settings->quaternaryResultFormat;
    const char oldQuinaryResultFormat = settings->quinaryResultFormat;
    const int oldSecondaryResultPrecision = settings->secondaryResultPrecision;
    const int oldTertiaryResultPrecision = settings->tertiaryResultPrecision;
    const int oldQuaternaryResultPrecision = settings->quaternaryResultPrecision;
    const int oldQuinaryResultPrecision = settings->quinaryResultPrecision;
    const bool oldComplexNumbers = settings->complexNumbers;
    const bool oldSecondaryComplexNumbers = settings->secondaryComplexNumbers;
    const bool oldTertiaryComplexNumbers = settings->tertiaryComplexNumbers;
    const bool oldQuaternaryComplexNumbers = settings->quaternaryComplexNumbers;
    const bool oldQuinaryComplexNumbers = settings->quinaryComplexNumbers;
    const char oldSecondaryResultComplexForm = settings->secondaryResultComplexForm;
    const char oldTertiaryResultComplexForm = settings->tertiaryResultComplexForm;
    const char oldQuaternaryResultComplexForm = settings->quaternaryResultComplexForm;
    const char oldQuinaryResultComplexForm = settings->quinaryResultComplexForm;
    const char oldImaginaryUnit = settings->imaginaryUnit;
    const Settings::NumberFormatStyle oldNumberFormatStyle = settings->numberFormatStyle;

    settings->numberFormatStyle = Settings::NumberFormatNoGroupingDot;
    settings->applyNumberFormatStyle();
    settings->multipleResultLinesEnabled = true;
    settings->secondaryResultEnabled = true;
    settings->tertiaryResultEnabled = true;
    settings->quaternaryResultEnabled = true;
    settings->quinaryResultEnabled = true;
    settings->alternativeResultFormat = 'f';
    settings->tertiaryResultFormat = 'e';
    settings->quaternaryResultFormat = 'b';
    settings->quinaryResultFormat = 'r';
    settings->secondaryResultPrecision = 2;
    settings->tertiaryResultPrecision = 4;
    settings->quaternaryResultPrecision = -1;
    settings->quinaryResultPrecision = -1;
    settings->complexNumbers = true;
    settings->secondaryComplexNumbers = true;
    settings->tertiaryComplexNumbers = true;
    settings->quaternaryComplexNumbers = true;
    settings->quinaryComplexNumbers = true;
    settings->secondaryResultComplexForm = ComplexForm::Rectangular;
    settings->tertiaryResultComplexForm = ComplexForm::Exponential;
    settings->quaternaryResultComplexForm = ComplexForm::Phasor;
    settings->quinaryResultComplexForm = ComplexForm::Rectangular;
    settings->imaginaryUnit = 'j';
    CMath::setImaginaryUnitSymbol(QLatin1Char('j'));
    DMath::complexMode = true;
    eval->initializeBuiltInVariables();

    auto checkCondition = [](const char* file, int line, const char* label, bool condition,
                             const QString& result, const QString& expectedHint) {
        ++eval_total_tests;
        if (!condition) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << file << "[" << line << "]\t" << label << "\t[NEW]" << endl
                 << "\tResult   : " << result.toUtf8().constData() << endl
                 << "\tExpected : " << expectedHint.toUtf8().constData() << endl;
        }
    };

    eval->setExpression(QStringLiteral("1234.56789"));
    const Quantity realValue = eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_total_tests;
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\treal value eval for extra line profiles\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        const QString line2 = NumberFormatter::format(realValue,
                                                      settings->alternativeResultFormat,
                                                      settings->secondaryResultPrecision,
                                                      settings->complexNumbers && settings->secondaryComplexNumbers,
                                                      settings->secondaryResultComplexForm);
        const QString line3 = NumberFormatter::format(realValue,
                                                      settings->tertiaryResultFormat,
                                                      settings->tertiaryResultPrecision,
                                                      settings->complexNumbers && settings->tertiaryComplexNumbers,
                                                      settings->tertiaryResultComplexForm);
        const QString line4 = NumberFormatter::format(realValue,
                                                      settings->quaternaryResultFormat,
                                                      settings->quaternaryResultPrecision,
                                                      settings->complexNumbers && settings->quaternaryComplexNumbers,
                                                      settings->quaternaryResultComplexForm);
        const QString line5 = NumberFormatter::format(realValue,
                                                      settings->quinaryResultFormat,
                                                      settings->quinaryResultPrecision,
                                                      settings->complexNumbers && settings->quinaryComplexNumbers,
                                                      settings->quinaryResultComplexForm);

        checkCondition(__FILE__, __LINE__, "line2 fixed precision", line2 == QStringLiteral("1234.57"),
                       line2, QStringLiteral("1234.57"));
        checkCondition(__FILE__, __LINE__, "line3 scientific notation", line3.contains(QLatin1Char('e')),
                       line3, QStringLiteral("contains 'e'"));
        checkCondition(__FILE__, __LINE__, "line4 binary notation", line4.startsWith(QStringLiteral("0b")),
                       line4, QStringLiteral("starts with 0b"));
        checkCondition(__FILE__, __LINE__, "line5 rational notation", line5.contains(QLatin1Char('/')),
                       line5, QStringLiteral("contains '/'"));
    }

    eval->setExpression(QStringLiteral("1+1j"));
    const Quantity complexValue = eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_total_tests;
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tcomplex value eval for extra line profiles\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        const QString cartesian = NumberFormatter::format(complexValue, 'f', 3, true, ComplexForm::Rectangular);
        const QString polarExp = NumberFormatter::format(complexValue, 'f', 3, true, ComplexForm::Exponential);
        const QString trigonometric = NumberFormatter::format(complexValue, 'f', 3, true, ComplexForm::Trigonometric);
        const QString cis = NumberFormatter::format(complexValue, 'f', 3, true, ComplexForm::Cis);
        const QString polarAngle = NumberFormatter::format(complexValue, 'f', 3, true, ComplexForm::Phasor);
        checkCondition(__FILE__, __LINE__, "rectangular complex form", cartesian.contains(QLatin1Char('j')),
                       cartesian, QStringLiteral("contains imaginary unit j"));
        checkCondition(__FILE__, __LINE__, "exponential complex form", polarExp.contains(QStringLiteral("exp(")),
                       polarExp, QStringLiteral("contains exp("));
        checkCondition(__FILE__, __LINE__, "trigonometric complex form", trigonometric.contains(QStringLiteral("cos("))
                       && trigonometric.contains(QStringLiteral("sin(")),
                       trigonometric, QStringLiteral("contains cos( and sin("));
        checkCondition(__FILE__, __LINE__, "cis complex form", cis.contains(QStringLiteral("cis(")),
                       cis, QStringLiteral("contains cis("));
        checkCondition(__FILE__, __LINE__, "phasor complex form", polarAngle.contains(QString::fromUtf8("∠")),
                       polarAngle, QString::fromUtf8("contains ∠"));
    }

    settings->multipleResultLinesEnabled = oldMultipleResultLinesEnabled;
    settings->secondaryResultEnabled = oldSecondaryResultEnabled;
    settings->tertiaryResultEnabled = oldTertiaryResultEnabled;
    settings->quaternaryResultEnabled = oldQuaternaryResultEnabled;
    settings->quinaryResultEnabled = oldQuinaryResultEnabled;
    settings->alternativeResultFormat = oldAlternativeResultFormat;
    settings->tertiaryResultFormat = oldTertiaryResultFormat;
    settings->quaternaryResultFormat = oldQuaternaryResultFormat;
    settings->quinaryResultFormat = oldQuinaryResultFormat;
    settings->secondaryResultPrecision = oldSecondaryResultPrecision;
    settings->tertiaryResultPrecision = oldTertiaryResultPrecision;
    settings->quaternaryResultPrecision = oldQuaternaryResultPrecision;
    settings->quinaryResultPrecision = oldQuinaryResultPrecision;
    settings->complexNumbers = oldComplexNumbers;
    settings->secondaryComplexNumbers = oldSecondaryComplexNumbers;
    settings->tertiaryComplexNumbers = oldTertiaryComplexNumbers;
    settings->quaternaryComplexNumbers = oldQuaternaryComplexNumbers;
    settings->quinaryComplexNumbers = oldQuinaryComplexNumbers;
    settings->secondaryResultComplexForm = oldSecondaryResultComplexForm;
    settings->tertiaryResultComplexForm = oldTertiaryResultComplexForm;
    settings->quaternaryResultComplexForm = oldQuaternaryResultComplexForm;
    settings->quinaryResultComplexForm = oldQuinaryResultComplexForm;
    settings->imaginaryUnit = oldImaginaryUnit;
    CMath::setImaginaryUnitSymbol(QChar(oldImaginaryUnit));
    DMath::complexMode = oldComplexNumbers;
    eval->initializeBuiltInVariables();
    settings->numberFormatStyle = oldNumberFormatStyle;
    settings->applyNumberFormatStyle();
}

void test_sexagesimal()
{
    // Backup current settings
    Settings* settings = Settings::instance();
    char angleUnit = settings->angleUnit;
    char resultFormat = settings->resultFormat;
    int resultPrecision = settings->resultPrecision;

    settings->angleUnit = 'd';
    settings->resultFormat = 's';
    settings->resultPrecision = 2;
    Evaluator::instance()->initializeAngleUnits();

    // Coverage for the documentation tables in doc/src/userguide/syntax.rst
    // ("Sexagesimal Values"): fixed-point decimal and sexagesimal columns.
    CHECK_EVAL("0", "0");
    CHECK_EVAL("°'56", "0.01555555555555555556°");
    CHECK_EVAL("56\"", "0.01555555555555555556°");
    CHECK_EVAL("56[arcsecond]", "0.01555555555555555556°");
    CHECK_EVAL("56[arcsec]", "0.01555555555555555556°");
    CHECK_EVAL("56[mas]", "0.00001555555555555556°");
    CHECK_EVAL("56[milliarcsecond]", "0.00001555555555555556°");
    CHECK_EVAL(QString::fromUtf8("56[µas]"), "0.00000001555555555556°");
    CHECK_EVAL("56[microarcsecond]", "0.00000001555555555556°");
    CHECK_EVAL("[mas] -> [milliarcsecond]", "1 milliarcsecond");
    CHECK_EVAL(QString::fromUtf8("[µas] -> [microarcsecond]"), "1 microarcsecond");
    CHECK_EVAL("[uas] -> [microarcsecond]", "1 microarcsecond");
    CHECK_EVAL("[milliarcsecond] -> [mas]", "1 mas");
    CHECK_EVAL("[microarcsecond] -> [uas]", "1 uas");
    CHECK_EVAL("1[mas] -> [arcsecond]", "0.001 arcsecond");
    CHECK_EVAL("1[mas] -> [arcsec]", "0.001 arcsec");
    CHECK_EVAL("1000[mas] -> [arcsecond]", "1 arcsecond");
    CHECK_EVAL("1000[milliarcsecond] -> [arcsec]", "1 arcsec");
    CHECK_EVAL(QString::fromUtf8("1[µas] -> [arcsecond]"), "0.000001 arcsecond");
    CHECK_EVAL("1[uas] -> [arcsec]", "0.000001 arcsec");
    CHECK_EVAL("1000000[uas] -> [arcsecond]", "1 arcsecond");
    CHECK_EVAL("1000000[microarcsecond] -> [arcsec]", "1 arcsec");
    CHECK_EVAL("1[arcsecond] -> [mas]", "1000 mas");
    CHECK_EVAL("1[arcsec] -> [milliarcsecond]", "1000 milliarcsecond");
    CHECK_EVAL(QString::fromUtf8("1[arcsecond] -> [µas]"), "1000000 µas");
    CHECK_EVAL("1[arcsec] -> [uas]", "1000000 uas");
    CHECK_EVAL("1[arcminute] -> [mas]", "60000 mas");
    CHECK_EVAL("1[arcmin] -> [milliarcsecond]", "60000 milliarcsecond");
    CHECK_EVAL(QString::fromUtf8("1[arcminute] -> [µas]"), "60000000 µas");
    CHECK_EVAL("1[arcmin] -> [uas]", "60000000 uas");
    CHECK_EVAL("60000[mas] -> [arcmin]", "1 arcmin");
    CHECK_EVAL("60000[milliarcsecond] -> [arcminute]", "1 arcminute");
    CHECK_EVAL(QString::fromUtf8("60000000[µas] -> [arcmin]"), "1 arcmin");
    CHECK_EVAL("60000000[uas] -> [arcminute]", "1 arcminute");
    CHECK_EVAL("3600000[mas] -> [degree]", "1°");
    CHECK_EVAL("3600000000[uas] -> [degree]", "1°");
    CHECK_EVAL("((123456789[mas] -> [arcsec]) -> [mas])", "123456789 mas");
    CHECK_EVAL("((123456789[milliarcsecond] -> [arcsecond]) -> [milliarcsecond])", "123456789 milliarcsecond");
    CHECK_EVAL(QString::fromUtf8("((123456789[µas] -> [arcsec]) -> [µas])"), "123456789 µas");
    CHECK_EVAL("((123456789[uas] -> [arcsecond]) -> [uas])", "123456789 uas");
    CHECK_EVAL("56.78\"", "0.01577222222222222222°");
    CHECK_EVAL("8.4381406e4\"", "23.43927944444444444444°");
    CHECK_EVAL(QString::fromUtf8("8.4381406e4″"), "23.43927944444444444444°");
    CHECK_EVAL(QString::fromUtf8("8.4381406e4 ″"), "23.43927944444444444444°");
    CHECK_EVAL("°34", "0.56666666666666666667°");
    CHECK_EVAL("34'", "0.56666666666666666667°");
    CHECK_EVAL(QString::fromUtf8("34′"), "0.56666666666666666667°");
    CHECK_EVAL("34[arcminute]", "0.56666666666666666667°");
    CHECK_EVAL("34[arcmin]", "0.56666666666666666667°");
    CHECK_EVAL("34'56", "0.58222222222222222222°");
    CHECK_EVAL(QString::fromUtf8("34′56″"), "0.58222222222222222222°");
    CHECK_EVAL("12°", "12°");
    CHECK_EVAL("12°34", "12.56666666666666666667°");
    CHECK_EVAL("12°34.5", "12.575°");
    CHECK_EVAL("12°34'56", "12.58222222222222222222°");
    CHECK_EVAL("12°34'56.78", "12.58243888888888888889°");

    CHECK_EVAL("0[second]", "0 second");
    CHECK_EVAL("::56", "56 second");
    CHECK_EVAL("56[second]", "56 second");
    CHECK_EVAL(":34", "2040 second");
    CHECK_EVAL("34[minute]", "2040 second");
    CHECK_EVAL("12:", "43200 second");
    CHECK_EVAL("12[hour]", "43200 second");
    CHECK_EVAL("12:34", "45240 second");
    CHECK_EVAL("12:34.5", "45270 second");
    CHECK_EVAL("12:34:56", "45296 second");
    CHECK_EVAL("12:34:56.78", "45296.78 second");

    CHECK_EVAL_FORMAT("0", "0°00′00″");
    CHECK_EVAL_FORMAT("°'56", "0°00′56.00″");
    CHECK_EVAL_FORMAT("56\"", "0°00′56.00″");
    CHECK_EVAL_FORMAT("56[arcsecond]", "0°00′56.00″");
    CHECK_EVAL_FORMAT("56.78\"", "0°00′56.78″");
    CHECK_EVAL_FORMAT("°34", "0°34′00.00″");
    CHECK_EVAL_FORMAT("34'", "0°34′00.00″");
    CHECK_EVAL_FORMAT("34[arcminute]", "0°34′00.00″");
    CHECK_EVAL_FORMAT("34'56", "0°34′56.00″");
    CHECK_EVAL_FORMAT("12°", "12°00′00.00″");
    CHECK_EVAL_FORMAT("12°34", "12°34′00.00″");
    CHECK_EVAL_FORMAT("12°34.5", "12°34′30.00″");
    CHECK_EVAL_FORMAT("12°34'56", "12°34′56.00″");
    CHECK_EVAL_FORMAT("12°34'56.78", "12°34′56.78″");

    CHECK_EVAL_FORMAT("0[second]", "0:00:00");
    CHECK_EVAL_FORMAT("::56", "0:00:56.00");
    CHECK_EVAL_FORMAT("56[second]", "0:00:56.00");
    CHECK_EVAL_FORMAT(":34", "0:34:00.00");
    CHECK_EVAL_FORMAT("34[minute]", "0:34:00.00");
    CHECK_EVAL_FORMAT("12:", "12:00:00.00");
    CHECK_EVAL_FORMAT("12[hour]", "12:00:00.00");
    CHECK_EVAL_FORMAT("12:34", "12:34:00.00");
    CHECK_EVAL_FORMAT("12:34.5", "12:34:30.00");
    CHECK_EVAL_FORMAT("12:34:56", "12:34:56.00");
    CHECK_EVAL_FORMAT("12:34:56.78", "12:34:56.78");

    CHECK_EVAL_FORMAT_FAIL(":");
    CHECK_EVAL_FORMAT_FAIL("::");
    CHECK_EVAL_FORMAT_FAIL("0:::");
    CHECK_EVAL_FORMAT_FAIL("1.2:34.56");
    CHECK_EVAL_FORMAT_FAIL("12:3.4:56.78");

    CHECK_EVAL_FORMAT("0:", "0:00:00");
    CHECK_EVAL_FORMAT("::56", "0:00:56.00");
    CHECK_EVAL_FORMAT("56[second]", "0:00:56.00");
    CHECK_EVAL_FORMAT(":34", "0:34:00.00");
    CHECK_EVAL_FORMAT(":34:", "0:34:00.00");
    CHECK_EVAL_FORMAT(":34.5:", "0:34:30.00");
    CHECK_EVAL_FORMAT("34.5[minute]", "0:34:30.00");
    CHECK_EVAL_FORMAT("12:", "12:00:00.00");
    CHECK_EVAL_FORMAT("12::", "12:00:00.00");
    CHECK_EVAL_FORMAT("12.3:", "12:18:00.00");
    CHECK_EVAL_FORMAT("12.3[hour]", "12:18:00.00");
    CHECK_EVAL_FORMAT("12:34", "12:34:00.00");
    CHECK_EVAL_FORMAT("12:34:", "12:34:00.00");
    CHECK_EVAL_FORMAT("12:34.", "12:34:00.00");
    CHECK_EVAL_FORMAT("12:34.5", "12:34:30.00");
    CHECK_EVAL_FORMAT("12:34:56", "12:34:56.00");
    CHECK_EVAL_FORMAT("12:34:56.", "12:34:56.00");
    CHECK_EVAL_FORMAT("12:34:56.78", "12:34:56.78");
    CHECK_EVAL("1:30 / 4:00", "0.375");
    CHECK_EVAL("(1:30) / (4:00)", "0.375");

    CHECK_EVAL_FORMAT("-0:", "0:00:00");
    CHECK_EVAL_FORMAT("-::56", "-0:00:56.00");
    CHECK_EVAL_FORMAT("-:34", "-0:34:00.00");
    CHECK_EVAL_FORMAT("-12:", "-12:00:00.00");
    CHECK_EVAL_FORMAT("-12:34", "-12:34:00.00");
    CHECK_EVAL_FORMAT("-12:34.5", "-12:34:30.00");
    CHECK_EVAL_FORMAT("-12:34:56", "-12:34:56.00");
    CHECK_EVAL_FORMAT("-12:34:56.78", "-12:34:56.78");

    CHECK_EVAL_FORMAT_FAIL("°");
    CHECK_EVAL_FORMAT_FAIL("°'");
    CHECK_EVAL_FORMAT_FAIL("°0\"");
    CHECK_EVAL_FORMAT_FAIL("1.2°34.56");
    CHECK_EVAL_FORMAT_FAIL("12°3.4'56.78\"");

    CHECK_EVAL_FORMAT_FAIL("56\"7");
    CHECK_EVAL_FORMAT_FAIL("56.78\"9");
    CHECK_EVAL_FORMAT_FAIL("34'\"5");
    CHECK_EVAL_FORMAT_FAIL("12°'\"3");
    CHECK_EVAL_FORMAT_FAIL("12°34'56.78\"9");

    CHECK_EVAL_FORMAT("0", "0°00′00″");
    CHECK_EVAL_FORMAT("°'56", "0°00′56.00″");
    CHECK_EVAL_FORMAT("'56", "0°00′56.00″");
    CHECK_EVAL_FORMAT("56\"", "0°00′56.00″");
    CHECK_EVAL_FORMAT("56[arcsecond]", "0°00′56.00″");
    CHECK_EVAL_FORMAT("56.78\"", "0°00′56.78″");
    CHECK_EVAL_FORMAT("°34", "0°34′00.00″");
    CHECK_EVAL_FORMAT("34'", "0°34′00.00″");
    CHECK_EVAL_FORMAT("34.5'", "0°34′30.00″");
    CHECK_EVAL_FORMAT("34'\"", "0°34′00.00″");
    CHECK_EVAL_FORMAT("34.5'\"", "0°34′30.00″");
    CHECK_EVAL_FORMAT("34.5[arcminute]", "0°34′30.00″");
    CHECK_EVAL_FORMAT("34'56", "0°34′56.00″");
    eval->setExpression(QStringLiteral("34'56"));
    eval->evalUpdateAns();
    ++eval_total_tests;
    if (eval->error().isEmpty() && eval->interpretedExpression().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tsexagesimal interpreted expression is not empty\t[NEW]" << endl
             << "\tExpression: 34'56" << endl;
    }
    eval->setExpression(QString::fromUtf8("°34"));
    eval->evalUpdateAns();
    ++eval_total_tests;
    if (eval->error().isEmpty() && eval->interpretedExpression().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tsexagesimal interpreted expression is not empty\t[NEW]" << endl
             << "\tExpression: °34" << endl;
    }
    CHECK_EVAL_FORMAT("12°", "12°00′00.00″");
    CHECK_EVAL_FORMAT(QString::fromUtf8("12º"), "12°00′00.00″");
    CHECK_EVAL_FORMAT(QString::fromUtf8("12˚"), "12°00′00.00″");
    CHECK_EVAL_FORMAT(QString::fromUtf8("12∘"), "12°00′00.00″");
    CHECK_EVAL_FORMAT("12°'", "12°00′00.00″");
    CHECK_EVAL_FORMAT("12°'\"", "12°00′00.00″");
    CHECK_EVAL_FORMAT("12.3°", "12°18′00.00″");
    CHECK_EVAL_FORMAT(QString::fromUtf8("12.3º"), "12°18′00.00″");
    CHECK_EVAL_FORMAT("12.3°'", "12°18′00.00″");
    CHECK_EVAL_FORMAT("12.3°'\"", "12°18′00.00″");
    CHECK_EVAL_FORMAT("12°34", "12°34′00.00″");
    CHECK_EVAL_FORMAT(QString::fromUtf8("12º34"), "12°34′00.00″");
    CHECK_EVAL_FORMAT("12°34'", "12°34′00.00″");
    CHECK_EVAL_FORMAT("12°34.", "12°34′00.00″");
    CHECK_EVAL_FORMAT("12°34.5", "12°34′30.00″");
    CHECK_EVAL_FORMAT("12°34.5'", "12°34′30.00″");
    CHECK_EVAL_FORMAT("12°34'56", "12°34′56.00″");
    CHECK_EVAL_FORMAT("12°34'56.", "12°34′56.00″");
    CHECK_EVAL_FORMAT("12°34'56.78", "12°34′56.78″");
    CHECK_EVAL_FORMAT("12°34'56.78\"", "12°34′56.78″");

    CHECK_EVAL_FORMAT("-0", "0°00′00″");
    CHECK_EVAL_FORMAT("-°'56", "-0°00′56.00″");
    CHECK_EVAL_FORMAT("-56\"", "-0°00′56.00″");
    CHECK_EVAL_FORMAT("-°34", "-0°34′00.00″");
    CHECK_EVAL_FORMAT("-34'", "-0°34′00.00″");
    CHECK_EVAL_FORMAT("-12°", "-12°00′00.00″");
    CHECK_EVAL_FORMAT("-12.3°", "-12°18′00.00″");
    CHECK_EVAL_FORMAT("-12°34", "-12°34′00.00″");
    CHECK_EVAL_FORMAT("-12°34.5", "-12°34′30.00″");
    CHECK_EVAL_FORMAT("-12°34'56", "-12°34′56.00″");
    CHECK_EVAL_FORMAT("-12°34'56.78", "-12°34′56.78″");
    CHECK_EVAL_FORMAT("-12°34'56.78\"", "-12°34′56.78″");

    settings->angleUnit = 'g';
    Evaluator::instance()->initializeAngleUnits();

    CHECK_EVAL_FORMAT("100.5", "90°27′00.00″");
    CHECK_EVAL_FORMAT("-200.3", "-180°16′12.00″");
    CHECK_EVAL_FORMAT("12°", "12°00′00.00″");
    CHECK_EVAL_FORMAT("12.3[degree]", "12°18′00.00″");

    settings->angleUnit = 'r';
    Evaluator::instance()->initializeAngleUnits();

    CHECK_EVAL_FORMAT("pi", "180°00′00.00″");
    CHECK_EVAL_FORMAT("-pi", "-180°00′00.00″");
    CHECK_EVAL_FORMAT("2*pi [rad]", "360°00′00.00″");
    CHECK_EVAL_FORMAT("12°", "12°00′00.00″");
    CHECK_EVAL_FORMAT("12.3[degree]", "12°18′00.00″");

    settings->angleUnit = 't';
    Evaluator::instance()->initializeAngleUnits();

    CHECK_EVAL_FORMAT("0.25", "90°00′00.00″");
    CHECK_EVAL_FORMAT("-0.5", "-180°00′00.00″");
    CHECK_EVAL_FORMAT("12°", "12°00′00.00″");
    CHECK_EVAL_FORMAT("12.3[degree]", "12°18′00.00″");

    settings->resultPrecision = 32;

    CHECK_EVAL_FORMAT("::56.78901234567890123456789012345678", "0:00:56.78901234567890123456789012345678");
    CHECK_EVAL_FORMAT(":34.56789012345678901234567890123456", "0:34:34.07340740740734074074073407407360");
    CHECK_EVAL_FORMAT("12.34567890123456789012345678901234:", "12:20:44.44404444444440444444444044442400");

    settings->angleUnit = 'd';
    Evaluator::instance()->initializeAngleUnits();

    CHECK_EVAL_FORMAT("56.78901234567890123456789012345678\"", "0°00′56.78901234567890123456789012345678″");
    CHECK_EVAL_FORMAT("34.56789012345678901234567890123456'", "0°34′34.07340740740734074074073407407360″");
    CHECK_EVAL_FORMAT("12.34567890123456789012345678901234°", "12°20′44.44404444444440444444444044442400″");

    // Round-trip drift checks: arcsec ⇄ DMS ⇄ radians and radians ⇄ arcsec.
    CHECK_EVAL(
        "((((12°34′56.7890123456″ -> [radian]) -> [arcsecond]) -> [radian]) - (12°34′56.7890123456″ -> [radian])) -> [radian]",
        "0 radian");
    CHECK_EVAL(
        "((((1.234567890123456e-4[radian] -> [arcsecond]) -> [radian]) - (1.234567890123456e-4[radian])) -> [radian])",
        "0 radian");

    // Restore old settings
    settings->angleUnit = angleUnit;
    settings->resultFormat = resultFormat;
    settings->resultPrecision = resultPrecision;
    Evaluator::instance()->initializeAngleUnits();
}

void test_dms_function_formats_like_sexagesimal_notation()
{
    Settings* settings = Settings::instance();
    const char oldAngleUnit = settings->angleUnit;
    const char oldResultFormat = settings->resultFormat;
    const int oldResultPrecision = settings->resultPrecision;

    settings->angleUnit = 'd';
    settings->resultFormat = 'g';
    settings->resultPrecision = 2;
    Evaluator::instance()->initializeAngleUnits();

    CHECK_EVAL_FORMAT("dms(62[s])", "0:01:02.00");
    CHECK_EVAL_FORMAT("dms(12.3[degree])", "12°18′00.00″");
    CHECK_EVAL_FORMAT("dms(0.25[turn])", "90°00′00.00″");

    settings->angleUnit = oldAngleUnit;
    settings->resultFormat = oldResultFormat;
    settings->resultPrecision = oldResultPrecision;
    Evaluator::instance()->initializeAngleUnits();
}

void test_rational_format()
{
    Settings* settings = Settings::instance();
    const char angleUnit = settings->angleUnit;
    const char resultFormat = settings->resultFormat;
    const int resultPrecision = settings->resultPrecision;
    const bool complexNumbers = settings->complexNumbers;
    const char imaginaryUnit = settings->imaginaryUnit;
    const char resultComplexForm = settings->resultComplexForm;
    const bool complexMode = DMath::complexMode;

    settings->resultFormat = 'r';
    settings->resultPrecision = -1;
    settings->complexNumbers = false;
    DMath::complexMode = false;
    eval->initializeBuiltInVariables();
    const QString dotOperator(MathDsl::MulDotOp);
    const QString dotSpacing = QString(MathDsl::MulDotWrapSp);
    const QString piSymbol = QStringLiteral("pi");
    const auto piOver = [&](int denominator) -> QString {
        return piSymbol + slash + QString::number(denominator);
    };
    const auto nPiOver = [&](int numerator, int denominator) -> QString {
        return QString::number(numerator) + dotSpacing + dotOperator + dotSpacing + piSymbol
            + slash + QString::number(denominator);
    };
    const auto nPi = [&](int numerator) -> QString {
        return QString::number(numerator) + dotSpacing + dotOperator + dotSpacing + piSymbol;
    };
    const auto signedPiOver = [&](int numerator, int denominator) -> QString {
        if (numerator == 1)
            return piOver(denominator);
        if (numerator == -1)
            return QStringLiteral("-") + piOver(denominator);
        return nPiOver(numerator, denominator);
    };

    ++eval_total_tests;
    QString direct = NumberFormatter::format(Quantity(HNumber("0.5")), 'r');
    direct.replace(QString::fromUtf8("−"), "-");
    const QString expectedDirect = QStringLiteral("1")
        + slash
        + QStringLiteral("2");
    if (direct != expectedDirect) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tdirect NumberFormatter rational formatting\t[NEW]" << endl
             << "\tResult   : " << direct.toLatin1().constData() << endl
             << "\tExpected : " << expectedDirect.toLatin1().constData() << endl;
    }

    CHECK_EVAL_FORMAT_HAS_SLASH("1/3");
    CHECK_EVAL_FORMAT_HAS_SLASH("2/4");
    CHECK_EVAL_FORMAT_HAS_SLASH("-10/4");
    CHECK_EVAL_FORMAT_MEDIUM_SPACED_SLASH("2/4");
    CHECK_EVAL_FORMAT("0", "0");
    CHECK_EVAL_FORMAT_HAS_SLASH("0.1");
    CHECK_EVAL_FORMAT_HAS_SLASH("1000001/1000000");
    CHECK_EVAL_FORMAT_HAS_SLASH("0.5[metre]");
    CHECK_EVAL_FORMAT_HAS_SLASH("-0.5[metre]");
    CHECK_EVAL_FORMAT_MEDIUM_SPACED_SLASH("0.5[metre]");
    CHECK_EVAL_FORMAT_HAS_SLASH("1/1000000");
    CHECK_EVAL_FORMAT_HAS_SLASH("355/113");

    // Must fall back to float for denominator overflow / non-rational / huge numerator.
    CHECK_EVAL_FORMAT_NO_SLASH("1/1000001");
    CHECK_EVAL_FORMAT_NO_SLASH("sqrt(2)");
    CHECK_EVAL_FORMAT_NO_SLASH("0.333333333333333333333333333333");
    CHECK_EVAL_FORMAT_NO_SLASH("3000000000");
    CHECK_EVAL_FORMAT_NO_SLASH("exp(1)");

    settings->angleUnit = 'r';
    Evaluator::instance()->initializeAngleUnits();
    CHECK_EVAL_FORMAT_EXACT("arcsin(-1)", signedPiOver(-1, 2));
    CHECK_EVAL_FORMAT_EXACT("arcsin(-sqrt(3)/2)", signedPiOver(-1, 3));
    CHECK_EVAL_FORMAT_EXACT("arcsin(-sqrt(2)/2)", signedPiOver(-1, 4));
    CHECK_EVAL_FORMAT_EXACT("arcsin(-1/2)", signedPiOver(-1, 6));
    CHECK_EVAL_FORMAT_EXACT("arcsin(0)", "0");
    CHECK_EVAL_FORMAT_EXACT("arcsin(1/2)", piOver(6));
    CHECK_EVAL_FORMAT_EXACT("arcsin(sqrt(2)/2)", piOver(4));
    CHECK_EVAL_FORMAT_EXACT("arcsin(sqrt(3)/2)", piOver(3));
    CHECK_EVAL_FORMAT_EXACT("arcsin(1)", piOver(2));
    CHECK_EVAL_FORMAT_EXACT("arccos(-1)", piSymbol);
    CHECK_EVAL_FORMAT_EXACT("arccos(-sqrt(3)/2)", nPiOver(5, 6));
    CHECK_EVAL_FORMAT_EXACT("arccos(-sqrt(2)/2)", nPiOver(3, 4));
    CHECK_EVAL_FORMAT_EXACT("arccos(-1/2)", nPiOver(2, 3));
    CHECK_EVAL_FORMAT_EXACT("arccos(0)", piOver(2));
    CHECK_EVAL_FORMAT_EXACT("arccos(1/2)", piOver(3));
    CHECK_EVAL_FORMAT_EXACT("arccos(sqrt(2)/2)", piOver(4));
    CHECK_EVAL_FORMAT_EXACT("arccos(sqrt(3)/2)", piOver(6));
    CHECK_EVAL_FORMAT_EXACT("arccos(1)", "0");
    CHECK_EVAL_FORMAT_EXACT("arctan(-sqrt(3))", signedPiOver(-1, 3));
    CHECK_EVAL_FORMAT_EXACT("arctan(-1)", signedPiOver(-1, 4));
    CHECK_EVAL_FORMAT_EXACT("arctan(-sqrt(3)/3)", signedPiOver(-1, 6));
    CHECK_EVAL_FORMAT_EXACT("arctan(0)", "0");
    CHECK_EVAL_FORMAT_EXACT("arctan(sqrt(3)/3)", piOver(6));
    CHECK_EVAL_FORMAT_EXACT("arctan(1)", piOver(4));
    CHECK_EVAL_FORMAT_EXACT("arctan(sqrt(3))", piOver(3));
    CHECK_EVAL_FORMAT_NO_SLASH("sin(1)");
    CHECK_EVAL_FORMAT_NO_SLASH("cos(1)");
    CHECK_EVAL_FORMAT_NO_SLASH("tan(1)");
    CHECK_EVAL_FORMAT_EXACT("arcsin(sqrt(3)/22)", "0.07881114207211010205");
    CHECK_EVAL_FORMAT_NO_SLASH("arcsin(0.1)");
    CHECK_EVAL_FORMAT_NO_SLASH("arccos(0.1)");
    CHECK_EVAL_FORMAT_NO_SLASH("arctan(0.1)");
    CHECK_EVAL_FORMAT_EXACT("sin(pi/4)", QStringLiteral("sqrt(2)") + slash + QStringLiteral("2"));
    CHECK_EVAL_FORMAT_EXACT("sin(pi/3)", QStringLiteral("sqrt(3)") + slash + QStringLiteral("2"));
    CHECK_EVAL_FORMAT_EXACT("cos(pi/6)", QStringLiteral("sqrt(3)") + slash + QStringLiteral("2"));
    CHECK_EVAL_FORMAT_EXACT("tan(pi/3)", QStringLiteral("sqrt(3)"));
    CHECK_EVAL_FORMAT_EXACT("tan(pi/6)", QStringLiteral("sqrt(3)") + slash + QStringLiteral("3"));

    settings->angleUnit = 'd';
    Evaluator::instance()->initializeAngleUnits();
    CHECK_EVAL_FORMAT_EXACT("sin(45)", QStringLiteral("sqrt(2)") + slash + QStringLiteral("2"));
    CHECK_EVAL_FORMAT_EXACT("cos(30)", QStringLiteral("sqrt(3)") + slash + QStringLiteral("2"));
    CHECK_EVAL_FORMAT_EXACT("tan(60)", QStringLiteral("sqrt(3)"));
    CHECK_EVAL_FORMAT_EXACT("tan(30)", QStringLiteral("sqrt(3)") + slash + QStringLiteral("3"));
    CHECK_EVAL_FORMAT_EXACT("radians(0)", "0");
    CHECK_EVAL_FORMAT_EXACT("radians(30)", piOver(6));
    CHECK_EVAL_FORMAT_EXACT("radians(45)", piOver(4));
    CHECK_EVAL_FORMAT_EXACT("radians(60)", piOver(3));
    CHECK_EVAL_FORMAT_EXACT("radians(90)", piOver(2));
    CHECK_EVAL_FORMAT_EXACT("radians(120)", nPiOver(2, 3));
    CHECK_EVAL_FORMAT_EXACT("radians(135)", nPiOver(3, 4));
    CHECK_EVAL_FORMAT_EXACT("radians(150)", nPiOver(5, 6));
    CHECK_EVAL_FORMAT_EXACT("radians(180)", piSymbol);
    CHECK_EVAL_FORMAT_EXACT("radians(210)", nPiOver(7, 6));
    CHECK_EVAL_FORMAT_EXACT("radians(225)", nPiOver(5, 4));
    CHECK_EVAL_FORMAT_EXACT("radians(240)", nPiOver(4, 3));
    CHECK_EVAL_FORMAT_EXACT("radians(270)", nPiOver(3, 2));
    CHECK_EVAL_FORMAT_EXACT("radians(300)", nPiOver(5, 3));
    CHECK_EVAL_FORMAT_EXACT("radians(315)", nPiOver(7, 4));
    CHECK_EVAL_FORMAT_EXACT("radians(330)", nPiOver(11, 6));
    CHECK_EVAL_FORMAT_EXACT("radians(360)", nPi(2));

    settings->complexNumbers = true;
    settings->imaginaryUnit = 'i';
    CMath::setImaginaryUnitSymbol(QLatin1Char('i'));
    settings->resultComplexForm = ComplexForm::Rectangular;
    DMath::complexMode = true;
    eval->initializeBuiltInVariables();
    CHECK_EVAL_FORMAT("1+i", "1+1i");
    CHECK_EVAL_FORMAT_NO_SLASH("1+i");

    settings->imaginaryUnit = 'j';
    CMath::setImaginaryUnitSymbol(QLatin1Char('j'));
    eval->initializeBuiltInVariables();
    CHECK_EVAL_FORMAT("1+j", "1+1j");
    CHECK_EVAL_FORMAT_NO_SLASH("1+j");

    // Explicit non-decimal format should still take precedence.
    CHECK_EVAL_FORMAT("hex(31)", "0x1F");

    settings->angleUnit = angleUnit;
    settings->resultFormat = resultFormat;
    settings->resultPrecision = resultPrecision;
    settings->complexNumbers = complexNumbers;
    settings->imaginaryUnit = imaginaryUnit;
    CMath::setImaginaryUnitSymbol(QChar(imaginaryUnit));
    settings->resultComplexForm = resultComplexForm;
    DMath::complexMode = complexMode;
    eval->initializeBuiltInVariables();
    Evaluator::instance()->initializeAngleUnits();
}

void test_function_root()
{
    Settings* settings = Settings::instance();
    const bool oldComplexNumbers = settings->complexNumbers;
    const bool oldComplexMode = DMath::complexMode;

    for (const bool complex : {false, true}) {
        settings->complexNumbers = complex;
        DMath::complexMode = complex;
        eval->initializeBuiltInVariables();

        CHECK_EVAL("root(5; 32)", "2");
        CHECK_EVAL("root(32; 1)", "1");
        CHECK_EVAL("ROOT(4; 81)", "3");
        CHECK_EVAL("root(5; -32)", "-2");
        CHECK_EVAL("root(7; -128)", "-2");
        CHECK_EVAL("root(5; 0.00032)", "0.2");
        CHECK_EVAL("root(5; -0.00032)", "-0.2");
        CHECK_EVAL("root(5; 0)", "0");
        CHECK_EVAL("root(2; 0)", "0");
        CHECK_EVAL("root(1; -32)", "-32");
        CHECK_EVAL("root(2; 81)", "9");
        CHECK_EVAL("root(3; -27)", "-3");
        CHECK_EVAL("root(2147483648; 1)", "1");
        CHECK_EVAL("root(2147483649; -1)", "-1");
        CHECK_EVAL("root(5; 32 [m^5])/(2 [m])", "1");
        CHECK_EVAL("root(5; -32 [m^5])/(-2 [m])", "1");
        CHECK_EVAL("root(4; 81 [m^4])/(3 [m])", "1");
        CHECK_EVAL("root(2; 4 [m^2])/(2 [m])", "1");
        CHECK_EVAL("root(3; -27 [m^3])/(-3 [m])", "1");
        CHECK_EVAL("root(1; 7 [cm])/(7 [cm])", "1");
        CHECK_EVAL("root(5; 32 [cm^5])/(2 [cm])", "1");
        CHECK_EVAL("root(5; 32 [m^5/s^5])/(2 [m/s])", "1");
        CHECK_EVAL("root(5; 2)^5", "2");

        // The first argument is always the index, even for the old argument order.
        CHECK_EVAL_FAIL("root(-32; 5)");
        CHECK_EVAL_FAIL("root(32)");
        CHECK_EVAL_FAIL("root(5; 32; 1)");
        CHECK_EVAL_FAIL("root(0; 32)");
        CHECK_EVAL_FAIL("root(-5; 32)");
        CHECK_EVAL_FAIL("root(2.5; 32)");
        CHECK_EVAL_FAIL("root(5 [m]; 32)");
        CHECK_EVAL_FAIL("root(2147483648; 1 [m])");
        CHECK_EVAL_FAIL("root(5; {1; 32})");
        CHECK_EVAL_FAIL("root({1; 5}; 32)");

        if (complex) {
            CHECK_EVAL("root(2; -16)", "4i");
            CHECK_EVAL("root(2; -1)", "1i");
            CHECK_EVAL("root(2; -81)", "9i");
            CHECK_EVAL("root(2; -0.25)", "0.5i");
            CHECK_EVAL("root(4; -1)", "0.7071067811865475244+0.7071067811865475244i");
            CHECK_EVAL("root(6; -64)", "1.73205080756887729353+1i");
            CHECK_EVAL("root(8; -256)", "1.84775906502257351226+0.76536686473017954346i");
            CHECK_EVAL("root(2; 3+4i)", "2+1i");
            CHECK_EVAL("root(2; 3-4i)", "2-1i");
            CHECK_EVAL("root(2; -3+4i)", "1+2i");
            CHECK_EVAL("root(2; -3-4i)", "1-2i");
            CHECK_EVAL("root(3; -8i)", "1.73205080756887729353-1i");
            CHECK_EVAL("root(4; 16i)", "1.84775906502257351226+0.76536686473017954346i");
            CHECK_EVAL("root(4; -16i)", "1.84775906502257351226-0.76536686473017954346i");
            CHECK_EVAL("root(5; 32i)", "1.90211303259030714423+0.6180339887498948482i");
            CHECK_EVAL("root(2; -16 [m^2])", "4i metre");
            CHECK_EVAL("root(2; (3+4i) [m^2])", "(2+1i) metre");
            CHECK_EVAL("root(2; -1)+root(2; -81)", "10i");
            CHECK_EVAL("2*root(2; -16)", "8i");
            CHECK_EVAL("root(4; -16)", "1.4142135623730950488+1.4142135623730950488i");
            CHECK_EVAL("root(3; 8i)", "1.73205080756887729353+1i");
            CHECK_EVAL("root(5; 1+i)^5", "1+1i");
            CHECK_EVAL("phase(root(5; 1+i))*5/phase(1+i)", "1");
            CHECK_EVAL("root(1; 1+i)", "1+1i");
            CHECK_EVAL("root(4; -16 [m^4])/(root(4; -16)*1 [m])", "1");
            CHECK_EVAL_FAIL("root(i; 32)");
            CHECK_EVAL_FAIL("root(5+i; 32)");
        } else {
            CHECK_EVAL_FAIL("root(2; -16)");
            CHECK_EVAL_FAIL("root(4; -16)");
        }
    }

    settings->complexNumbers = oldComplexNumbers;
    DMath::complexMode = oldComplexMode;
    eval->initializeBuiltInVariables();
}

void test_rule3()
{
    const auto evaluate = [](const QString& expression) {
        eval->setExpression(expression);
        return eval->evalUpdateAns();
    };
    const auto check = [](bool condition, const QString& message) {
        ++eval_total_tests;
        if (!condition) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << '[' << __LINE__ << "]\t" << qPrintable(message)
                 << "\t[NEW]\n\tError: " << qPrintable(eval->error()) << endl;
        }
    };

    CHECK_EVAL("rule3(2; 10; 6)", "30");
    CHECK_EVAL("rule3(100; 25; 200)", "50");
    CHECK_EVAL("rule3(4; 20; 0)", "0");
    CHECK_EVAL("rule3(4; 0; 20)", "0");
    CHECK_EVAL("rule3(50; 100; 25)", "50");
    CHECK_EVAL("rule3(0.5; 10; 1.5)", "30");
    CHECK_EVAL("rule3(1/3; 2; 1/2)", "3");
    CHECK_EVAL("rule3(-2; 10; 6)", "-30");
    CHECK_EVAL("rule3(-2; 10; -6)", "30");
    CHECK_EVAL("rule3(6; 12; 4)", "8");
    CHECK_EVAL("rule3(pi; 2*pi; 3)", "6");
    CHECK_EVAL("rule3(sqrt(2); sqrt(8); 5)", "10");
    CHECK_EVAL("rule3(3; 1; 3)", "1");
    CHECK_EVAL("rule3(1; rule3(7; 1; 1); 7)", "1");
    CHECK_EVAL("rule3(3; 7; 5) - 35/3", "0");
    CHECK_USERFUNC_SET("proportion(x; y; z) = rule3(x; y; z)");
    CHECK_EVAL("proportion(1; 20; 0.25)", "5");
    eval->unsetUserFunction(QStringLiteral("proportion"));

    const QScopedValueRollback<char> resultFormat(Settings::instance()->resultFormat, 'g');
    CHECK_EVAL_FORMAT("rule3(100[g]; 250[kcal]; 350[g])", "875[kcal]");
    CHECK_EVAL_FORMAT("rule3(2[h]; 120[km]; 5[h])", "300[km]");
    CHECK_EVAL_FORMAT("rule3(1[kg]; 20; 250[g])", "5");
    CHECK_EVAL_FORMAT("rule3(1; 5[m]; 3)", "15[m]");
    CHECK_EVAL_FORMAT("rule3(1[m]; 2[s]; 50[cm])", "1[s]");
    CHECK_EVAL_FORMAT("rule3(8; 6[h]; 4)", "3[h]");
    CHECK_EVAL_FORMAT("rule3(1[m]; 2[s]; 0[cm])", "0[s]");
    CHECK_EVAL_FORMAT("rule3(2[m]; 5[m]; 300[cm]) -> [cm]", "750[cm]");
    // A reading in °C or °F is only kept with a ratio of 1. Temperatures in a
    // and c give a ratio of kelvins.
    CHECK_EVAL_FORMAT(QStringLiteral("rule3(2; 10[°C]; 2)"), u8"10[°C]");
    CHECK_EVAL_FORMAT(QStringLiteral("rule3(10[°C]; 5[J]; 283.15[K])"), "5[J]");
    CHECK_EVAL_FORMAT(QStringLiteral("rule3(10[°C]; 5[J]; 50[°F])"), "5[J]");
    CHECK_EVAL_FORMAT(QStringLiteral("rule3(10[°C]; 5[J]; 20[°C])"), "5.17658484901995408794[J]");
    CHECK_EVAL_FORMAT(QStringLiteral("rule3(2; 10[K]; 6)"), "30[K]");
    for (const char* expression : {"rule3(2; 10[°C]; 6)", "rule3(2; 10[°C]; 0)", "rule3(2; 50[°F]; 1)",
                                   "rule3(1; 10[°C]; inf)", "rule3(inf; 10[°C]; 1)"}) {
        evaluate(QString::fromUtf8(expression));
        check(eval->error().contains(QStringLiteral("ambiguous temperature scaling")),
              QString::fromUtf8(expression) + QStringLiteral(" is an ambiguous scaling"));
    }
    CHECK_EVAL_FORMAT("1[kcal] -> [cal]", "1000[cal]");

    const Quantity fraction = evaluate(QStringLiteral("rule3(3; 7; 5)"));
    check(eval->error().isEmpty() && !fraction.isApproximate()
          && NumberFormatter::format(fraction, 'r') == QStringLiteral("35") + slash + QStringLiteral("3"),
          QStringLiteral("show 35/3 as an exact fraction"));

    {
        Settings* settings = Settings::instance();
        const QScopedValueRollback<int> precision(settings->resultPrecision, 20);
        const QScopedValueRollback<bool> multipleLines(settings->multipleResultLinesEnabled, false);
        const Quantity result = evaluate(QStringLiteral("rule3(3.3;7.2;5)"));
        const auto displayedLines = [&] {
            return ResultLineFormatUtils::formatResultLinesForDisplay(
                eval->expression(), eval->interpretedExpression(), result, false, false, eval);
        };
        check(eval->error().isEmpty() && displayedLines() == QStringList{
                  ResultLineFormatUtils::resultLinePrefix(MathDsl::Approximate)
                      + QStringLiteral("10.90909090909090909091")},
              QStringLiteral("show one decimal line for a real proportion"));

        const QScopedValueRollback<char> rationalFormat(settings->resultFormat, 'r');
        check(displayedLines() == QStringList{QStringLiteral("= 120") + slash + QStringLiteral("11")},
              QStringLiteral("show the exact fraction in Rational notation"));
    }

    const Quantity longFraction = evaluate(QStringLiteral("rule3(100000000000000000003; 1; 2)"));
    check(eval->error().isEmpty() && !longFraction.isApproximate()
          && NumberFormatter::format(longFraction, 'r')
              == QStringLiteral("2") + slash + QStringLiteral("100000000000000000003"),
          QStringLiteral("keep a denominator larger than the rational formatter can infer"));

    const Quantity nearPi = evaluate(QStringLiteral("rule3(1; 3.1415926535897932384626433832795; 1)"));
    check(eval->error().isEmpty() && nearPi.exactExpression().contains(QLatin1Char('/'))
          && !NumberFormatter::format(nearPi, 'r').contains(UnicodeChars::Pi),
          QStringLiteral("keep a decimal near pi as a rational number"));

    const Quantity symbol = evaluate(QStringLiteral("rule3(2; pi; 6)"));
    check(eval->error().isEmpty() && !symbol.isApproximate() && symbol.exactExpression() == QStringLiteral("3*π"),
          QStringLiteral("keep the exact multiple of pi"));
    const auto lines = ResultLineFormatUtils::formatResultLinesForDisplay(
        eval->expression(), eval->interpretedExpression(), symbol, false, false, eval);
    check(lines.contains(QStringLiteral("= 3 · π")), QStringLiteral("show the exact result in decimal mode"));

    const Quantity piProportion = evaluate(QStringLiteral("rule3(7; pi; 7)"));
    check(eval->error().isEmpty() && !piProportion.isApproximate()
          && piProportion.exactExpression() == QStringLiteral("π")
          && NumberFormatter::format(piProportion, 'g') == NumberFormatter::format(DMath::pi(), 'g'),
          QStringLiteral("rule3(7; pi; 7) keeps pi exact"));

    const Quantity fractionWithUnit = evaluate(QStringLiteral("rule3(3[m]; 1[s]; 100[cm])"));
    check(eval->error().isEmpty() && !fractionWithUnit.isApproximate()
          && NumberFormatter::format(fractionWithUnit, 'r') == QStringLiteral("1") + slash + QStringLiteral("3[s]"),
          QStringLiteral("show an exact fraction with its units"));
    QJsonObject saved;
    fractionWithUnit.serialize(saved);
    const Quantity restored = Quantity::deSerialize(saved);
    check(restored.exactExpression() == QStringLiteral("1/3") && !restored.isApproximate(),
          QStringLiteral("keep the exact expression when reopening a result"));
    check((restored * Quantity(3)).exactExpression().isEmpty(),
          QStringLiteral("discard an old exact expression when the value changes"));
    eval->setVariable(QStringLiteral("rule3_saved"), restored);
    CHECK_EVAL_FORMAT("rule3(1; rule3_saved; 3)", "1[s]");
    eval->unsetVariable(QStringLiteral("rule3_saved"));

    Quantity approximate(HNumber("1.2345"));
    approximate.markApproximate();
    eval->setVariable(QStringLiteral("rule3_estimate"), approximate);
    const Quantity estimate = evaluate(QStringLiteral("rule3(1; rule3_estimate; 2)"));
    check(eval->error().isEmpty() && estimate.isApproximate() && estimate.exactExpression().isEmpty(),
          QStringLiteral("keep the approximation marker from an argument"));
    eval->unsetVariable(QStringLiteral("rule3_estimate"));

    const auto checkValue = [&](const QString& expression, const QString& expected) {
        const Quantity result = evaluate(expression);
        check(eval->error().isEmpty() && result == Quantity(HNumber(qPrintable(expected))), expression);
    };
    const QString large = QStringLiteral("e%1").arg(EXPMAX);
    const QString small = QStringLiteral("e%1").arg(EXPMIN);
    checkValue("rule3(1e100; 1e100; 1e100)", "1e100");
    checkValue("rule3(1e-100; 1e-100; 1e-100)", "1e-100");
    checkValue(QStringLiteral("rule3(9.5%1; 9.1%1; 9.5%1)").arg(large), QStringLiteral("9.1") + large);
    checkValue(QStringLiteral("rule3(1%1; 2%1; 3%1)").arg(small), QStringLiteral("6") + small);
    checkValue(QStringLiteral("rule3(1%1; 1%1; 9%2)").arg(small, large), QStringLiteral("9") + large);
    checkValue(QStringLiteral("rule3(2%1; 1%2; 3%1)").arg(large, small), QStringLiteral("1.5") + small);

    const QString infinity(UnicodeChars::Infinity);
    CHECK_EVAL("rule3(inf; 10; 5)", "0");
    CHECK_EVAL("rule3(2; -inf; 4)", qUtf8Printable("-" + infinity));
    CHECK_EVAL("rule3(-2; inf; -inf)", qUtf8Printable(infinity));
    CHECK_EVAL_FORMAT("RULE3(1[m]; 2[s]; -inf[cm])", qUtf8Printable("-" + infinity + "[s]"));
    CHECK_EVAL_FORMAT("rule3(-inf[m]; 2[s]; 100[cm])", "0[s]");

    Function* function = FunctionRepo::instance()->find(QStringLiteral("rule3"));
    check(function && function->domainType() == FunctionDomain::Arithmetic
          && function->minimumArguments() == 3 && function->maximumArguments() == 3
          && function->name() == QStringLiteral("Rule of Three")
          && function->usage() == QStringLiteral("a; b; c")
          && function->description() == QStringLiteral("Calculates the fourth quantity in a direct proportional relationship."),
          QStringLiteral("register the Rule of Three metadata"));
    const auto checkError = [&](const QString& expression, Error expected) {
        const Quantity result = evaluate(expression);
        check(result.isNan() && !eval->error().isEmpty() && function && function->error() == expected, expression);
    };
    checkError("rule3()", InvalidParamCount);
    checkError("rule3(1; 2)", InvalidParamCount);
    checkError("rule3(1; 2; 3; 4)", InvalidParamCount);
    checkError("rule3(0; 10; 5)", ZeroDivide);
    checkError("rule3(0; 0; 0)", ZeroDivide);
    checkError("rule3(1[m]; 2; 3[s])", DimensionMismatch);
    checkError("rule3(1[m]; 0; 0)", DimensionMismatch);
    checkError("rule3(1; 0; inf)", OutOfDomain);
    checkError("rule3(1; inf; 0)", OutOfDomain);
    checkError("rule3(inf; 2; inf)", OutOfDomain);
    checkError("rule3(1; 0; 0^0)", OutOfDomain);
    checkError("rule3(1; ieee754_double_decode(0x7ff8000000000000); 0)", NoOperand);
    checkError("rule3(1; {2; 3}; 4)", OutOfDomain);
    checkError(QStringLiteral("rule3(1; 9%1; 2)").arg(large), Overflow);
    checkError(QStringLiteral("rule3(2; 1%1; 1)").arg(small), Underflow);
    {
        const QScopedValueRollback<bool> complexNumbers(Settings::instance()->complexNumbers, true);
        const QScopedValueRollback<bool> complexMode(DMath::complexMode, true);
        eval->initializeBuiltInVariables();
        CHECK_EVAL("rule3(1/3; -2; 1/2)", "-3");
        checkError("rule3(1; 2; 3*i)", OutOfDomain);
        checkError("rule3(i; 0; 2)", OutOfDomain);
        checkError("rule3(1; i; 0)", OutOfDomain);
    }
    eval->initializeBuiltInVariables();
}

void test_hypot()
{
    CHECK_EVAL("hypot(3; 4)", "5");
    CHECK_EVAL("hypot(5; 12)", "13");
    CHECK_EVAL("hypot(8; 15)", "17");
    CHECK_EVAL("hypot(-3; 4)", "5");
    CHECK_EVAL("hypot(-3; -4)", "5");
    CHECK_EVAL("hypot(0; 0)", "0");
    CHECK_EVAL("hypot(0; -5)", "5");
    CHECK_EVAL("hypot(0.3; 0.4)", "0.5");
    CHECK_EVAL_PRECISE("hypot(1/3; 1/4)", "0.41666666666666666666666666666666666666666666666667");
    CHECK_EVAL_PRECISE("hypot(1; 1)", "1.41421356237309504880168872420969807856967187537695");
    CHECK_EVAL_PRECISE("hypot(1; 1; 1)", "1.73205080756887729352744634150587236694280525381038");
    CHECK_EVAL("hypot(2; 3; 6)", "7");
    CHECK_EVAL("hypot(1; 2; 2; 4)", "5");
    CHECK_EVAL_FORMAT("hypot(3[m]; 4[m])", "5[m]");
    CHECK_EVAL_FORMAT("hypot(3[m]; 400[cm])", "5[m]");
    CHECK_EVAL_FORMAT("hypot(400[cm]; 3[m])", "5[m]");
    const char oldUnitStyle = runtimeUnitNegativeExponentStyle();
    setRuntimeUnitNegativeExponentStyle(Settings::UnitNegativeExponentFraction);
    CHECK_EVAL_FORMAT("hypot(3[m/s]; 4[m/s])", "5[m/s]");
    setRuntimeUnitNegativeExponentStyle(oldUnitStyle);
    CHECK_EVAL_FORMAT("hypot(0[cm]; 0[cm])", "0[cm]");
    CHECK_EVAL("hypot(3[m]; 4[m]) / [cm]", "500");

    const QString infinity(UnicodeChars::Infinity);
    CHECK_EVAL("hypot(inf; 1)", qUtf8Printable(infinity));
    CHECK_EVAL("hypot(-inf; 1)", qUtf8Printable(infinity));
    CHECK_EVAL("hypot(inf; -inf)", qUtf8Printable(infinity));
    CHECK_EVAL("hypot(0; -HYPOT(inf; 1))", qUtf8Printable(infinity));
    CHECK_EVAL("hypot(lim(x^2; inf); 1)", qUtf8Printable(infinity));
    CHECK_EVAL_FORMAT("hypot(-inf[m]; 4[m])", qUtf8Printable(infinity + QStringLiteral("[m]")));
    CHECK_EVAL_FORMAT("hypot(inf[m]; 400[cm]) -> [cm]", qUtf8Printable(infinity + QStringLiteral("[cm]")));
    QJsonObject saved;
    eval->getVariable(QStringLiteral("ans")).value().serialize(saved);
    eval->setVariable(QStringLiteral("ans"), Quantity::deSerialize(saved), Variable::BuiltIn);
    CHECK_EVAL_FORMAT("hypot(ans; 4[m])", qUtf8Printable(infinity + QStringLiteral("[m]")));
    CHECK_EVAL("inf=12", "12");
    CHECK_EVAL("hypot(5; inf)", "13");
    eval->unsetVariable(QStringLiteral("inf"));

    const auto checkValue = [](const QString& expression, const Quantity& expected) {
        ++eval_total_tests;
        eval->setExpression(expression);
        const Quantity result = eval->evalUpdateAns();
        if (!eval->error().isEmpty() || result != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << qPrintable(expression) << "\t[NEW]"
                 << "\n\tError: " << qPrintable(eval->error())
                 << "\n\tResult: " << qPrintable(DMath::format(result, Format::Scientific()))
                 << "\n\tExpected: " << qPrintable(DMath::format(expected, Format::Scientific())) << endl;
        }
    };
    const auto checkScaled = [&](const QString& expression, const QString& result, int exponent) {
        const QString suffix = QStringLiteral("e%1").arg(exponent);
        checkValue(expression.arg(suffix), HNumber(qPrintable(result.arg(suffix))));
    };
    checkScaled("hypot(3%1; -4%1)", "5%1", EXPMAX);
    checkScaled("hypot(-4%1; 0; -3%1)", "5%1", EXPMIN);
    checkScaled("hypot(12%1; 5%1)", "13%1", EXPMAX - 1);
    checkScaled("hypot(5%1; 12%1)", "13%1", EXPMIN);
    checkScaled("hypot(6%1; 8%1)", "10%1", EXPMAX / 2);
    checkScaled("hypot(1.2%1; 0.5%1)", "1.3%1", EXPMIN / 2);
    checkScaled("hypot(3%1; 4%1)", "5%1", EXPMIN / 2);
    checkScaled("hypot(3%1; 4%1)", "5%1", EXPMAX / 2);
    checkValue("hypot(3e-200; 4e-200)", HNumber("5e-200"));
    checkValue("hypot(3e200; 4e200)", HNumber("5e200"));
    checkScaled("hypot(1e-150; -3%1; 4%1)", "5%1", 150);
    checkScaled("hypot(4%1; 3%1; -1e-150)", "5%1", 150);
    checkValue(QStringLiteral("hypot(-2; 1e%1)").arg(EXPMIN), 2);
    checkValue(QStringLiteral("hypot(1e%1; -1e%2)").arg(EXPMAX).arg(EXPMIN),
               HNumber(qPrintable(QStringLiteral("1e%1").arg(EXPMAX))));

    const QString manyArgs = QStringList(64, QStringLiteral("1")).join(QLatin1Char(';'));
    checkValue(QStringLiteral("hypot(%1)").arg(manyArgs), 8);

    // These small squares together change the last digit of the root.
    const QString smallArgs = QStringList(200, QStringLiteral("1e-41")).join(QLatin1Char(';'));
    const Quantity smallContribution = HNumber(1) + HNumber("1e-80");
    checkValue(QStringLiteral("hypot(1; %1)").arg(smallArgs), smallContribution);
    checkValue(QStringLiteral("hypot(%1; -1)").arg(smallArgs), smallContribution);

    Function* function = FunctionRepo::instance()->find(QStringLiteral("hypot"));
    const auto checkError = [&](const QString& expression, Error expected) {
        ++eval_total_tests;
        eval->setExpression(expression);
        const Quantity result = eval->evalUpdateAns();
        if (!result.isNan() || eval->error().isEmpty() || function->error() != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << qPrintable(expression) << "\t[NEW]"
                 << "\n\tError: " << qPrintable(eval->error()) << endl;
        }
    };
    checkError("hypot()", InvalidParamCount);
    checkError("hypot(3)", InvalidParamCount);
    checkError("hypot(3[m]; 4[s])", DimensionMismatch);
    checkError("hypot(0; 4[m])", DimensionMismatch);
    checkError("hypot(inf[m]; 4[s])", DimensionMismatch);
    checkError("hypot(inf; 0^0)", OutOfDomain);
    checkError("hypot(inf; ieee754_double_decode(0x7ff8000000000000))", NoOperand);
    checkError("hypot(1; {2; 3})", OutOfDomain);
    checkError(QStringLiteral("hypot(9e%1; 9e%1)").arg(EXPMAX), Overflow);
    {
        const QScopedValueRollback<bool> complexNumbers(Settings::instance()->complexNumbers, true);
        const QScopedValueRollback<bool> complexMode(DMath::complexMode, true);
        eval->initializeBuiltInVariables();
        checkError("hypot(3; 4*i)", OutOfDomain);
        checkError("hypot(inf; 4*i)", OutOfDomain);
    }
    eval->initializeBuiltInVariables();
}

// The simplified line keeps the sign of a subtracted term, and a fraction
// without a short decimal form stays a fraction.
void test_simplified_line_signs_and_fractions()
{
    struct Example {
        const char* expression;
        const char* expected;
    };
    const Example examples[] = {
        {"y - 1/2", "y − 0.5"},
        {"3*y - 1/2 - y", "2 · y − 0.5"},
        {"y + y - 1/2", "2 · y − 0.5"},
        {"1/8 + y", "y + 0.125"},
        {"y - 2*35/3", "y − 70 / 3"},
        {"y - 35/3", ""},
        {"y + 2/3", ""},
        {"y*35/3", ""},
        {"rule3(3; 7; 5) - 35/3", ""},
    };
    eval->setVariable(QStringLiteral("y"), Quantity(5));
    for (const Example& example : examples) {
        ++eval_total_tests;
        const QString expression = QString::fromUtf8(example.expression);
        eval->setExpression(expression);
        eval->evalUpdateAns();
        const QString line = ResultLineFormatUtils::simplifiedExpressionLineForDisplay(
            eval->interpretedExpression(), expression, true, eval);
        const QString expected = QString::fromUtf8(example.expected);
        if (!eval->error().isEmpty() || line != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << example.expression << "\t[NEW]"
                 << "\n\tError: " << qPrintable(eval->error())
                 << "\n\tLine: " << line.toUtf8().constData()
                 << "\n\tExpected: " << example.expected << endl;
        }
    }
    eval->unsetVariable(QStringLiteral("y"));
}

// The simplified line collects like terms inside parentheses too, such as a
// numerator or a factor of a product. Function arguments stay as they are, and
// terms that would only change their order keep the line hidden.
void test_simplified_line_collects_terms_in_groups()
{
    struct Example {
        const char* expression;
        const char* expected;
    };
    const Example examples[] = {
        {"(2*cos(pi) + sin(pi) + 4*cos(pi) + 4*sin(pi))/2", "(6 · cos(π) + 5 · sin(π)) / 2"},
        {"(y + y)/2", "y"},
        {"(2*cos(pi) + 2*cos(pi))/2", "2 · cos(π)"},
        {"(2 cos(pi) + 4 cos(pi)) / 2", "3 · cos(π)"},
        {"2*(y + y)", "4 · y"},
        {"(y + y)*3", "6 · y"},
        {"y + 2*(y + y)", "5 · y"},
        {"-(y + y)", "−2 · y"},
        {"(-y - y)*2", "−4 · y"},
        {"(y*y + 1)/2", "(y² + 1) / 2"},
        {"(y + y)^2", "(2 · y)²"},
        {"(1 + 2)*y", "3 · y"},
        {"3!*2*(y + y)", "3! · 4 · y"},
        {"(1 + y)/2", ""},
        {"(3 - y)/2", ""},
        {"cos(pi + pi)", ""},
    };
    eval->setVariable(QStringLiteral("y"), Quantity(5));
    for (const Example& example : examples) {
        ++eval_total_tests;
        const QString expression = QString::fromUtf8(example.expression);
        eval->setExpression(expression);
        eval->evalUpdateAns();
        const QString line = ResultLineFormatUtils::simplifiedExpressionLineForDisplay(
            eval->interpretedExpression(), expression, true, eval);
        const QString expected = QString::fromUtf8(example.expected);
        if (!eval->error().isEmpty() || line != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << example.expression << "\t[NEW]"
                 << "\n\tError: " << qPrintable(eval->error())
                 << "\n\tLine: " << line.toUtf8().constData()
                 << "\n\tExpected: " << example.expected << endl;
        }
    }
    eval->unsetVariable(QStringLiteral("y"));
}

void test_geometry_functions()
{
    struct Example {
        const char* expression;
        const char* expected;
    };
    const Example examples[] = {
        {"area_square(4)", "16"},
        {"area_rectangle(4; 3)", "12"},
        {"area_triangle(4; 3)", "6"},
        {"area_triangle_from_sides(3; 4; 5)", "6"},
        {"area_triangle_from_angle(3; 4; 90[deg])", "6"},
        {"area_parallelogram(5; 3)", "15"},
        {"area_trapezoid(3; 7; 2)", "10"},
        {"area_rhombus(4; 6)", "12"},
        {"area_kite(5; 8)", "20"},
        {"area_regular_polygon(4; 3)", "9"},
        {"numval(area_polygon({{0; 0}; {4; 0}; {4; 3}; {0; 3}}; 1[m]) -> [m^2])", "12"},
        {"area_circle(2)", "4*pi"},
        {"area_circular_sector(2; 90[deg])", "pi"},
        {"area_circular_segment(2; 2)", "2*pi"},
        {"area_circular_segment_from_angle(2; 180[deg])", "2*pi"},
        {"area_ellipse(3; 2)", "6*pi"},
        {"area_annulus(3; 2)", "5*pi"},
        {"area_annular_sector(3; 2; 180[deg])", "2.5*pi"},
        {"area_rounded_rectangle(4; 2; 1)", "4 + pi"},
        {"area_stadium(3; 1)", "6 + pi"},
        {"area_parabolic_segment(6; 2)", "8"},
        {"area_circle_overlap(2; 1; 1)", "pi"},
        {"area_cube(2)", "24"},
        {"area_cube_lateral(2)", "16"},
        {"volume_cube(3)", "27"},
        {"area_cuboid(4; 3; 2)", "52"},
        {"area_cuboid_lateral(4; 3; 2)", "28"},
        {"volume_cuboid(4; 3; 2)", "24"},
        {"area_prism(6; 12; 4)", "60"},
        {"area_prism_lateral(12; 4)", "48"},
        {"volume_prism(6; 4)", "24"},
        {"area_triangular_prism(3; 4; 5; 4)", "60"},
        {"area_triangular_prism_lateral(3; 4; 5; 4)", "48"},
        {"volume_triangular_prism(3; 4; 5; 4)", "24"},
        {"area_regular_prism(4; 3; 2)", "42"},
        {"area_regular_prism_lateral(4; 3; 2)", "24"},
        {"volume_regular_prism(4; 3; 2)", "18"},
        {"volume_pyramid(16; 6)", "32"},
        {"area_square_pyramid(6; 4)", "96"},
        {"area_square_pyramid_lateral(6; 4)", "60"},
        {"volume_square_pyramid(6; 4)", "48"},
        {"area_rectangular_pyramid(6; 6; 4)", "96"},
        {"area_rectangular_pyramid_lateral(8; 6; 4)", "40 + 24*sqrt(2)"},
        {"volume_rectangular_pyramid(8; 6; 4)", "64"},
        {"area_regular_pyramid(4; 6; 4)", "96"},
        {"area_regular_pyramid_lateral(4; 6; 4)", "60"},
        {"volume_regular_pyramid(4; 6; 4)", "48"},
        {"area_regular_pyramid_frustum(4; 6; 0; 4)", "96"},
        {"area_regular_pyramid_frustum_lateral(4; 6; 6; 4)", "96"},
        {"volume_regular_pyramid_frustum(4; 6; 3; 4)", "84"},
        {"volume_pyramid_frustum(36; 9; 4)", "84"},
        {"volume_prismoid(9; 16; 25; 3)", "49"},
        {"area_cylinder(2; 3)", "20*pi"},
        {"area_cylinder_lateral(2; 3)", "12*pi"},
        {"numval(volume_cylinder(10[cm]; 20[cm]) -> [L])", "2*pi"},
        {"volume_cylindrical_segment(2; 4; 2)", "8*pi"},
        {"area_cone(3; 4)", "24*pi"},
        {"area_cone_lateral(3; 4)", "15*pi"},
        {"volume_cone(3; 4)", "12*pi"},
        {"area_cone_frustum(3; 0; 4)", "24*pi"},
        {"area_cone_frustum_lateral(3; 3; 4)", "24*pi"},
        {"volume_cone_frustum(3; 2; 3)", "19*pi"},
        {"area_hollow_cylinder(3; 2; 4)", "50*pi"},
        {"area_hollow_cylinder_lateral(3; 2; 4)", "40*pi"},
        {"volume_hollow_cylinder(3; 2; 4)", "20*pi"},
        {"area_sphere(2)", "16*pi"},
        {"volume_sphere(3)", "36*pi"},
        {"area_hemisphere(2)", "12*pi"},
        {"area_hemisphere_lateral(2)", "8*pi"},
        {"volume_hemisphere(3)", "18*pi"},
        {"area_spherical_cap(2; 2)", "12*pi"},
        {"area_spherical_cap_lateral(2; 2)", "8*pi"},
        {"volume_spherical_cap(2; 1)", "5*pi/3"},
        {"area_spherical_segment(2; -1; 1)", "14*pi"},
        {"area_spherical_segment_lateral(2; -1; 1)", "8*pi"},
        {"volume_spherical_segment(2; -1; 1)", "22*pi/3"},
        {"area_spherical_shell(3; 2)", "52*pi"},
        {"volume_spherical_shell(3; 2)", "76*pi/3"},
        {"area_capsule(2; 3)", "28*pi"},
        {"volume_capsule(3; 2)", "54*pi"},
        {"area_torus(3; 1)", "12*pi^2"},
        {"volume_torus(3; 1)", "6*pi^2"},
        {"round(area_ellipsoid(3; 2; 1); 6)", "48.882146"},
        {"volume_ellipsoid(3; 2; 1)", "8*pi"},
        {"area_spheroid(2; 2)", "16*pi"},
        {"volume_spheroid(3; 2)", "24*pi"},
        {"area_elliptical_cylinder(2; 2; 3)", "20*pi"},
        {"round(area_elliptical_cylinder_lateral(3; 2; 1); 6)", "15.865440"},
        {"volume_elliptical_cylinder(3; 2; 4)", "24*pi"},
        {"area_regular_tetrahedron(2)", "4*sqrt(3)"},
        {"volume_regular_tetrahedron(2)", "2*sqrt(2)/3"},
        {"area_regular_octahedron(2)", "8*sqrt(3)"},
        {"volume_regular_octahedron(2)", "8*sqrt(2)/3"},
        {"round(area_regular_dodecahedron(1); 6)", "20.645729"},
        {"round(volume_regular_dodecahedron(1); 6)", "7.663119"},
        {"area_regular_icosahedron(2)", "20*sqrt(3)"},
        {"round(volume_regular_icosahedron(1); 6)", "2.181695"},
        {"area_tetrahedron({{0; 0; 0}; {1; 0; 0}; {0; 1; 0}; {0; 0; 1}})", "(3 + sqrt(3))/2"},
        {"volume_tetrahedron({{0; 0; 0}; {1; 0; 0}; {0; 1; 0}; {0; 0; 1}})", "1/6"},
        {"area_parallelepiped({{4; 0; 0}; {0; 3; 0}; {0; 0; 2}})", "52"},
        {"volume_parallelepiped({{4; 0; 0}; {0; 3; 0}; {0; 0; 2}})", "24"},
        {"area_mesh({{0; 0; 0}; {1; 0; 0}; {0; 1; 0}; {0; 0; 1}}; {{1; 2; 3}})", "0.5"},
        {"volume_mesh({{0; 0; 0}; {1; 0; 0}; {0; 1; 0}; {0; 0; 1}}; {{1; 3; 2}; {1; 2; 4}; {1; 4; 3}; {2; 3; 4}})", "1/6"},
    };
    for (const Example& example : examples) {
        const QString comparison = QStringLiteral("round((%1)-(%2); 35)")
                                       .arg(QLatin1String(example.expression), QLatin1String(example.expected));
        checkEval(__FILE__, __LINE__, example.expression, comparison, "0");
    }

    CHECK_EVAL("area_rectangle(30[cm]; 2[m]) / [cm^2]", "6000");
    CHECK_EVAL("AREA_SQUARE(4)", "16");
    CHECK_EVAL("volume_prism(6[cm^2]; 40[mm]) / [cm^3]", "24");
    CHECK_EVAL("area_cube(20[cm]) / [cm^2]", "2400");
    CHECK_EVAL("volume_cylindrical_segment(1; 3; 0)", "0");
    CHECK_EVAL("round(volume_cylindrical_segment(1; 3; 2) - 3*pi; 35)", "0");
    CHECK_EVAL("round(area_circle_overlap(1; 1; 1) - (2*pi/3-sqrt(3)/2); 35)", "0");
    CHECK_EVAL("area_circle_overlap(2; 1; 3)", "0");
    CHECK_EVAL("round(area_circular_sector(2; 360[deg]) - 4*pi; 35)", "0");
    CHECK_EVAL("round(area_circular_segment_from_angle(2; 360[deg]) - 4*pi; 35)", "0");
    CHECK_EVAL("round(area_circular_segment(1; 1e-40)*1e60 - 4*sqrt(2)/3; 35)", "0");
    CHECK_EVAL("round(area_triangle_from_sides(1; 1; 1e-40)*1e40; 35)", "0.5");
    CHECK_EVAL("round(volume_spherical_cap(2; 4) - volume_sphere(2); 35)", "0");
    CHECK_EVAL("round(area_ellipsoid(1; 3; 2) - area_ellipsoid(3; 2; 1); 35)", "0");
    CHECK_EVAL_PRECISE("area_ellipsoid(3; 2; 1)", "48.88214630258205969571954572881548030819305253684992");
    CHECK_EVAL_PRECISE("area_elliptical_cylinder_lateral(3; 2; 1)",
                       "15.86543958929058979133166302778307249673008284832650");

    const char previousAngleMode = Settings::instance()->angleUnit;
    Settings::instance()->angleUnit = 'd';
    eval->initializeAngleUnits();
    CHECK_EVAL("round(area_triangle_from_angle(3; 4; 90); 35)", "6");
    CHECK_EVAL("round(area_circular_sector(2; pi[rad]) - 2*pi; 35)", "0");
    CHECK_EVAL_FAIL("area_triangle_from_angle(3; 4; 180[deg])");
    Settings::instance()->angleUnit = 'g';
    eval->initializeAngleUnits();
    CHECK_EVAL("round(area_circular_sector(2; 400) - 4*pi; 35)", "0");
    CHECK_EVAL("round(area_triangle_from_angle(3; 4; 90[deg]); 35)", "6");
    Settings::instance()->angleUnit = 't';
    eval->initializeAngleUnits();
    CHECK_EVAL("round(area_circular_sector(2; 1) - 4*pi; 35)", "0");
    Settings::instance()->angleUnit = previousAngleMode;
    eval->initializeAngleUnits();

    CHECK_EVAL("area_polygon({{0; 0}; {0; 3}; {2; 1}; {4; 3}; {4; 0}; {0; 0}})", "8");
    CHECK_EVAL("area_polygon({{0; 0}; {1; 0}; {2; 0}; {2; 1}})", "1");
    CHECK_EVAL("volume_tetrahedron({{0; 0; 0}; {1; 0; 0}; {0; 1; 0}; {0; 0; 1}}; 6[cm]) / [cm^3]",
               "36");
    CHECK_EVAL("volume_parallelepiped({{3; 0; 0}; {2; 4; 0}; {1; 1; 2}})", "24");

    const QString cubeVertices = QStringLiteral(
        "{{0;0;0};{1;0;0};{1;1;0};{0;1;0};{0;0;1};{1;0;1};{1;1;1};{0;1;1}}");
    const QString cubeFaces = QStringLiteral(
        "{{1;3;2};{1;4;3};{5;6;7};{5;7;8};{1;2;6};{1;6;5};"
        "{2;3;7};{2;7;6};{3;4;8};{3;8;7};{4;1;5};{4;5;8}}");
    CHECK_EVAL(QStringLiteral("area_mesh(%1; %2)").arg(cubeVertices, cubeFaces), "6");
    CHECK_EVAL(QStringLiteral("volume_mesh(%1; %2; 3[cm]) / [cm^3]").arg(cubeVertices, cubeFaces), "27");
    CHECK_EVAL("round(volume_mesh({{0;0;0};{1;0;0};{0;1;0};{0;0;1}};"
               "{{1;2;3};{1;4;2};{1;3;4};{2;4;3}}) - 1/6; 35)", "0");

    const QString bipyramidFaces = QStringLiteral("{{1;2;4};{2;3;4};{3;1;4};{2;1;5};{3;2;5};{1;3;5}}");
    const QString bipyramid = QStringLiteral("volume_mesh({{0;0;0};{4;0;0};{0;4;0};{1;1;4};%1}; %2)");
    CHECK_EVAL(bipyramid.arg(QStringLiteral("{1;1;-2}"), bipyramidFaces), "16");
    CHECK_EVAL_FAIL(bipyramid.arg(QStringLiteral("{5;5;2}"), bipyramidFaces));
    CHECK_EVAL_FAIL(bipyramid.arg(QStringLiteral("{1;1;0}"), bipyramidFaces));

    CHECK_EVAL_FAIL("area_square()");
    CHECK_EVAL_FAIL("area_trapezium(3; 7; 2)");
    CHECK_EVAL_FAIL("volume_rectangular_prism(4; 3; 2)");
    CHECK_EVAL_FAIL("area_square(2[rad])");
    CHECK_EVAL_FAIL("area_square(2[kg])");
    CHECK_EVAL_FAIL("area_rectangle(2; 3[m])");
    CHECK_EVAL_FAIL("volume_prism(2[m]; 3[m])");
    CHECK_EVAL_FAIL("area_circle(-1)");
    CHECK_EVAL_FAIL("area_triangle_from_sides(1; 1; 2)");
    CHECK_EVAL_FAIL("area_triangular_prism_lateral(1; 1; 2; 3)");
    CHECK_EVAL_FAIL("area_regular_polygon(2.5; 1)");
    CHECK_EVAL_FAIL("area_regular_polygon(6[m]; 1[m])");
    CHECK_EVAL_FAIL("area_circular_sector(2; 90[m])");
    CHECK_EVAL_FAIL("area_circular_sector(2; 361[deg])");
    CHECK_EVAL_FAIL("area_circular_segment(2; 5)");
    CHECK_EVAL_FAIL("area_annulus(2; 3)");
    CHECK_EVAL_FAIL("area_rounded_rectangle(2; 3; 2)");
    CHECK_EVAL_FAIL("volume_cone_frustum(0; 0; 4)");
    CHECK_EVAL_FAIL("area_regular_pyramid_frustum(4; 0; 0; 4)");
    CHECK_EVAL_FAIL("volume_torus(1; 1)");
    CHECK_EVAL_FAIL("volume_spherical_segment(3; 2; 1)");
    CHECK_EVAL_FAIL("area_polygon({{0;0};{2;3};{0;2};{3;0}})");
    CHECK_EVAL_FAIL("area_polygon({{0;0};{3;0};{1;0};{1;1};{0;1}})");
    CHECK_EVAL_FAIL("area_polygon({{0;0};{1;0};{1;1}}; 1[s])");
    CHECK_EVAL_FAIL("volume_parallelepiped({{1;0;0};{0;1;0};{1;1;0}})");
    CHECK_EVAL_FAIL("area_mesh({{0;0;0};{1;0;0};{0;1;0}}; {{0;1;2}})");
    CHECK_EVAL_FAIL("area_mesh({{0;0;0};{1;0;0};{0;1;0}}; {{1;1;3}})");
    CHECK_EVAL_FAIL("volume_mesh({{0;0;0};{1;0;0};{0;1;0};{0;0;1}}; {{1;2;3}})");
    CHECK_EVAL_FAIL("volume_mesh({{0;0;0};{1;0;0};{0;1;0};{0;0;1}};"
                    "{{1;2;3};{1;2;4};{1;4;3};{2;3;4}})");
}

void test_perimeter_functions()
{
    const struct {
        const char* expression;
        const char* expected;
    } examples[] = {
        {"perimeter_square(4)", "16"},
        {"perimeter_rectangle(2[m]; 30[cm]) / [cm]", "460"},
        {"perimeter_triangle(5; 3; 4)", "12"},
        {"(perimeter_triangle(1; 1; 1e-40) - 2)*1e40", "1"},
        {"perimeter_triangle_from_angle(3; 4; 90[deg])", "12"},
        {"perimeter_right_triangle(30[cm]; 400[mm]) / [cm]", "120"},
        {"perimeter_parallelogram(5; 3)", "16"},
        {"perimeter_trapezoid(3; 9; 4; 5)", "21"},
        {"perimeter_trapezoid(3; 3; 4; 4)", "14"},
        {"perimeter_rhombus(5)", "20"},
        {"perimeter_rhombus_from_diagonals(6; 8)", "20"},
        {"perimeter_kite(3; 4)", "14"},
        {"perimeter_regular_polygon(6; 3[cm]) / [cm]", "18"},
        {"perimeter_polygon({{-1; 0}; {2; 0}; {2; 4}}; 2[cm]) / [cm]", "24"},
        {"perimeter_polygon({{0;0};{0;3};{2;1};{4;3};{4;0};{0;0}})", "10 + 4*sqrt(2)"},
        {"perimeter_circle(2)", "4*pi"},
        {"perimeter_circular_sector(2; 90[deg])", "4 + pi"},
        {"perimeter_circular_sector(2; 360[deg])", "4*pi"},
        {"perimeter_circular_sector(2; 0)", "4"},
        {"perimeter_circular_segment(2; 2)", "4 + 2*pi"},
        {"perimeter_circular_segment(2; 3)", "8*pi/3 + 2*sqrt(3)"},
        {"perimeter_circular_segment(2; 4)", "4*pi"},
        {"perimeter_circular_segment(2; 0)", "0"},
        {"perimeter_circular_segment(1; 1e-40)*1e20", "4*sqrt(2)"},
        {"perimeter_circular_segment_from_angle(2; 270[deg])", "3*pi + 2*sqrt(2)"},
        {"perimeter_circular_segment_from_angle(2; 360[deg])", "4*pi"},
        {"perimeter_circular_segment_from_angle(2; 0)", "0"},
        {"perimeter_ellipse(3; 3)", "6*pi"},
        {"perimeter_ellipse(1e-80; 1)", "4"},
        {"perimeter_annulus(3; 2)", "10*pi"},
        {"perimeter_annulus(3; 3)", "12*pi"},
        {"perimeter_annulus(3; 0)", "6*pi"},
        {"perimeter_annular_sector(3[m]; 200[cm]; 180[deg]) / [m]", "2 + 5*pi"},
        {"perimeter_annular_sector(3; 2; 360[deg])", "10*pi"},
        {"perimeter_annular_sector(3; 2; 0)", "2"},
        {"perimeter_rounded_rectangle(4; 2; 1)", "4 + 2*pi"},
        {"perimeter_rounded_rectangle(4; 2; 0)", "12"},
        {"perimeter_stadium(3; 1)", "6 + 2*pi"},
        {"perimeter_stadium(0; 1)", "2*pi"},
        {"perimeter_parabolic_segment(6; 0)", "12"},
        {"perimeter_circle_overlap(1; 1; 1)", "4*pi/3"},
        {"perimeter_circle_overlap(2; 1; 1)", "2*pi"},
        {"perimeter_circle_overlap(1; 2; 0)", "2*pi"},
        {"perimeter_circle_overlap(2; 2; 0)", "4*pi"},
        {"perimeter_circle_overlap(2; 1; 3)", "0"},
        {"perimeter_circle_overlap(2; 1; 4)", "0"},
    };
    for (const auto& example : examples) {
        const QString comparison = QStringLiteral("round((%1)-(%2); 35)")
                                       .arg(QLatin1String(example.expression), QLatin1String(example.expected));
        checkEval(__FILE__, __LINE__, example.expression, comparison, "0");
    }
    CHECK_EVAL_PRECISE("perimeter_ellipse(2; 3)", "15.86543958929058979133166302778307249673008284832650");
    CHECK_EVAL_PRECISE("perimeter_parabolic_segment(4; 1)",
                       "8.59117429878527614806859609837898077519566440727717");
    CHECK_EVAL_FORMAT("perimeter_rectangle(2[m]; 30[cm]) -> [cm]", "460[cm]");
    CHECK_EVAL_FORMAT("perimeter_circle_overlap(1[m]; 1[m]; 2[m]) -> [cm]", "0[cm]");

    const char previousAngleMode = Settings::instance()->angleUnit;
    Settings::instance()->angleUnit = 'd';
    eval->initializeAngleUnits();
    CHECK_EVAL("round(perimeter_circular_sector(2; 90) - (4 + pi); 35)", "0");
    CHECK_EVAL("round(perimeter_circular_segment_from_angle(2; pi[rad]) - (4 + 2*pi); 35)", "0");
    CHECK_EVAL("round(perimeter_circle_overlap(sqrt(7); 2; 1)"
               " - (2*sqrt(7)*arctan(sqrt(3)/2)*pi/180 + 8*pi/3); 35)", "0");
    Settings::instance()->angleUnit = 't';
    eval->initializeAngleUnits();
    CHECK_EVAL("round(perimeter_annular_sector(3; 2; 1) - 10*pi; 35)", "0");
    Settings::instance()->angleUnit = previousAngleMode;
    eval->initializeAngleUnits();

    const struct {
        const char* expression;
        Error error;
    } invalid[] = {
        {"perimeter_square()", InvalidParamCount},
        {"perimeter_square(0)", OutOfDomain},
        {"perimeter_square({2; 3})", OutOfDomain},
        {"perimeter_circle(-1)", OutOfDomain},
        {"perimeter_circle(2[s])", InvalidDimension},
        {"perimeter_rectangle(2[m]; 3)", InvalidDimension},
        {"perimeter_triangle(1; 2; 3)", OutOfDomain},
        {"perimeter_triangle_from_angle(3; 4; 180[deg])", OutOfDomain},
        {"perimeter_trapezoid(3; 9; 4; 2)", OutOfDomain},
        {"perimeter_trapezoid(3; 3; 4; 5)", OutOfDomain},
        {"perimeter_regular_polygon(2; 4)", OutOfDomain},
        {"perimeter_regular_polygon(3.5; 4)", OutOfDomain},
        {"perimeter_regular_polygon(4[m]; 3[m])", InvalidDimension},
        {"perimeter_circular_sector(2; 90[m])", InvalidDimension},
        {"perimeter_circular_sector(2; 361[deg])", OutOfDomain},
        {"perimeter_circular_segment_from_angle(2; -1[deg])", OutOfDomain},
        {"perimeter_circular_segment(2; 5)", OutOfDomain},
        {"perimeter_annulus(2; 3)", OutOfDomain},
        {"perimeter_annular_sector(2; 3; 180[deg])", OutOfDomain},
        {"perimeter_rounded_rectangle(4; 2; 2)", OutOfDomain},
        {"perimeter_parabolic_segment(4; -1)", OutOfDomain},
        {"perimeter_circle_overlap(2; 1; -1)", OutOfDomain},
        {"perimeter_polygon({{0;0};{1;0}})", OutOfDomain},
        {"perimeter_polygon({{0;0};{1;0};{2;0}})", OutOfDomain},
        {"perimeter_polygon({{0;0};{2;2};{0;2};{2;0}})", OutOfDomain},
        {"perimeter_polygon({{0;0};{1;0};{1;0};{1;1}})", OutOfDomain},
        {"perimeter_polygon({{0;0;0};{1;0;0};{1;1;0}})", OutOfDomain},
        {"perimeter_polygon({{0;0};{1;0};{1;1}}; 0)", OutOfDomain},
        {"perimeter_polygon({{0;0};{1;0};{1;1}}; 1[s])", InvalidDimension},
    };
    for (const auto& example : invalid) {
        const QString expression = QString::fromLatin1(example.expression);
        const Function* function = FunctionRepo::instance()->find(expression.section(MathDsl::GroupStart, 0, 0));
        eval->setExpression(expression);
        const Quantity result = eval->evalUpdateAns();
        ++eval_total_tests;
        if (!result.isNan() || eval->error().isEmpty() || !function || function->error() != example.error) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << '[' << __LINE__ << "]\t" << example.expression << "\t[NEW]"
                 << "\n\tError: " << qPrintable(eval->error()) << endl;
        }
    }
}

void test_function_basic()
{
    CHECK_EVAL("ABS(0)", "0");
    CHECK_EVAL("ABS(1)", "1");
    CHECK_EVAL("ABS(-1)", "1");
    CHECK_EVAL("ABS(--1)", "1");
    CHECK_EVAL("ABS(---1)", "1");
    CHECK_EVAL("ABS((1))", "1");
    CHECK_EVAL("ABS((-1))", "1");

    CHECK_EVAL("ABS(1/2)", "0.5");
    CHECK_EVAL("ABS(-1/2)", "0.5");
    CHECK_EVAL("ABS(-1/-2)", "0.5");
    CHECK_EVAL("ABS(1/-2)", "0.5");

    CHECK_EVAL("INT(0)", "0");
    CHECK_EVAL("INT(1)", "1");
    CHECK_EVAL("INT(-1)", "-1");
    CHECK_EVAL("INT(0.5)", "0");
    CHECK_EVAL("INT(-0.75)", "0");
    CHECK_EVAL("INT(-0.9999*1)", "0");
    CHECK_EVAL("INT(0.9999*1)", "0");
    CHECK_EVAL("INT(2.1)", "2");
    CHECK_EVAL("INT(-3.4)", "-3");

    CHECK_EVAL("log(0.123; 0.1234)", "0.99845065797473594741");
    CHECK_EVAL("log10(0.00000000001)", "-11");
    CHECK_EVAL("log10(1e-3)", "-3");
    CHECK_EVAL("log2(0.00000000001)", "-36.54120904376098582657");
    CHECK_EVAL("log2(32)", "5");
    CHECK_EVAL("ln(100)", "4.60517018598809136804");
    CHECK_EVAL("ln(4.0)", "1.38629436111989061883");

    CHECK_EVAL("0!", "1");
    CHECK_EVAL("1!", "1");
    CHECK_EVAL("2!", "2");
    CHECK_EVAL("3!", "6");
    CHECK_EVAL("4!", "24");
    CHECK_EVAL("5!", "120");
    CHECK_EVAL("6!", "720");
    CHECK_EVAL("7!", "5040");
    CHECK_EVAL("(1+1)!^2", "4");

    CHECK_EVAL("(-27)^(1/3)", "-3");
    CHECK_EVAL("(-27)^(-1/3)", "-0.33333333333333333333");
    CHECK_EVAL("(-1)^(1/3)", "-1");
    CHECK_EVAL("(-1)^(1/7)", "-1");
    CHECK_EVAL("(-1)^(2/3)", "1");
    CHECK_EVAL("(-1)^(1/2)", "NaN");

    CHECK_EVAL_PRECISE("exp((1)/2) + exp((1)/2)", "3.29744254140025629369730157562832714330755220142030");

    CHECK_EVAL("√(81)", "9");
    CHECK_EVAL("∛(-27)", "-3");
    CHECK_EVAL("cbrt(-27)", "-3");
    CHECK_EVAL("2cbrt(8)", "4");
    CHECK_EVAL("2∛(8)", "4");
    CHECK_EVAL("CBRT(8)", "2");
    CHECK_INTERPRETED("sqrt(81)", "√(81)");
    CHECK_INTERPRETED("cbrt(-27)", "cbrt(-27)");
    CHECK_INTERPRETED("√(81)", "√(81)");
    CHECK_INTERPRETED("∛(-27)", "cbrt(-27)");
    CHECK_EVAL("∛ 8", "2");
    CHECK_EVAL("∛(8)+∛(27)", "5");
    CHECK_EVAL_FAIL("∛8");
    CHECK_EVAL_FAIL("∛∛(8)");

    // Test functions composition
    CHECK_EVAL("log(10;log(10;1e100))", "2");
    CHECK_EVAL("log(10;abs(-100))", "2");
    CHECK_EVAL("abs(log(10;100))", "2");
    CHECK_EVAL("abs(abs(-100))", "100");
    CHECK_EVAL("sum({10;abs(-100);1})", "111");
    CHECK_EVAL("sum({abs(-100);10;1})", "111");
    CHECK_EVAL("sum({10;1;abs(-100)})", "111");

    CHECK_EVAL("ieee754_half_decode(0x7E00)", "NaN");
    // Scaling makes these checks independent of fixed-point display rounding.
    CHECK_EVAL("ieee754_double_decode(0x0010000000000000) / 2^(-1022)", "1");
    CHECK_EVAL("ieee754_double_decode(0x8010000000000000) / 2^(-1022)", "-1");
    CHECK_EVAL("ieee754_double_decode(0x0000000000000001) / 2^(-1074)", "1");
    CHECK_EVAL("ieee754_double_decode(0x8000000000000001) / 2^(-1074)", "-1");
    CHECK_EVAL("ieee754_double_decode(0x000fffffffffffff) / ((2^52-1)*2^(-1074))", "1");
    CHECK_EVAL("ieee754_double_decode(0x800fffffffffffff) / ((2^52-1)*2^(-1074))", "-1");
    CHECK_EVAL_FORMAT("sci(ieee754_double_decode(0x0000000000000001))", "4.94065645841246544177e-324");
    CHECK_EVAL("ieee754_double_decode(0xffef ffff ffff ffff) / ieee754_double_decode(0xffefffffffffffff)", "1");
    CHECK_EVAL("ieee754_double_decode(0xffef,ffff,ffff,ffff) / ieee754_double_decode(0xffefffffffffffff)", "1");
    CHECK_EVAL("ieee754_double_decode(0xfff0000000000000)", "NaN");
    CHECK_EVAL("ieee754_double_decode(0x7ff0000000000000)", "NaN");
    CHECK_EVAL("ieee754_double_decode(0x8000000000000000)", "0");
    CHECK_EVAL("ieee754_double_decode(0xfff8000000000001)", "NaN");
    CHECK_EVAL("ieee754_double_decode(0xfff0000000000001)", "NaN");
    CHECK_EVAL("ieee754_double_decode(0xfff4000000000001)", "NaN");
    CHECK_EVAL("ieee754_double_decode(0xfff8000000000000)", "NaN");
    CHECK_EVAL("hex(ieee754_half_encode(1))", "0x3C00");
    CHECK_EVAL("hex(ieee754_half_encode(0.99951171875))", "0x3BFF");
    CHECK_EVAL("hex(ieee754_half_encode(0.999755859375))", "0x3C00");

    CHECK_EVAL("ieee754_round_half(0.999755859375)", "1");
    CHECK_EVAL("ieee754_round_float(pi) - ieee754_single_decode(ieee754_single_encode(pi))", "0");
    CHECK_EVAL("ieee754_round_double(pi) - ieee754_double_decode(ieee754_double_encode(pi))", "0");
    CHECK_EVAL("ieee754_round_quad(pi) - ieee754_quad_decode(ieee754_quad_encode(pi))", "0");

    CHECK_EVAL("ieee754_half_residual(0.999755859375) - (0.999755859375 - ieee754_round_half(0.999755859375))", "0");
    CHECK_EVAL("ieee754_float_residual(pi) - (pi - ieee754_round_float(pi))", "0");
    CHECK_EVAL("ieee754_double_residual(pi) - (pi - ieee754_round_double(pi))", "0");
    CHECK_EVAL("ieee754_quad_residual(pi) - (pi - ieee754_round_quad(pi))", "0");

    CHECK_EVAL("ieee754_double_residual(pi)", "0.00000000000000012246");
    CHECK_EVAL("ieee754_double_residual(pi/2)", "0.00000000000000006123");

    CHECK_EVAL("pi/2", "1.57079632679489661923");
    CHECK_EVAL_PRECISE("ieee754_double_residual(pi/2)", "0.00000000000000006123233995736765886130329661375005");
    CHECK_EVAL_PRECISE("ieee754_double_residual(ieee754_double_residual(pi/2))", "-0.00000000000000000000000000000000149738490485916978");
    CHECK_EVAL_PRECISE("ieee754_double_residual(ieee754_double_residual(ieee754_double_residual(pi/2)))", "0.00000000000000000000000000000000000000000000000006");

    CHECK_EVAL("molmass(H)", u8"1.008 g·mol⁻¹");
    CHECK_EVAL("molmass(He)", u8"4.0026 g·mol⁻¹");
    // Re is rhenium here, not the real part function.
    CHECK_EVAL("molmass(Re)", u8"186.21 g·mol⁻¹");
    CHECK_EVAL("molmass(C6H12O6)", u8"180.156 g·mol⁻¹");
    CHECK_EVAL(QString::fromUtf8("molmass(H₂O)"), u8"18.015 g·mol⁻¹");
    CHECK_EVAL(QString::fromUtf8("molmass(NaCl)"), u8"58.44 g·mol⁻¹");
    CHECK_EVAL(QString::fromUtf8("molmass(C₆H₁₂O₆)"), u8"180.156 g·mol⁻¹");
    CHECK_EVAL(QString::fromUtf8("molmass(Na₂SO₄)"), u8"142.036 g·mol⁻¹");
    CHECK_EVAL("molmass(C6H12O6)*molmass(C6H12O6)", u8"32456.184336 g²·mol⁻²");
    {
        ++eval_total_tests;
        const QString expr = QStringLiteral("molmass(C6H12O6)*molmass(C6H12O6)");
        eval->setExpression(expr);
        const Quantity value = eval->evalNoAssign();
        if (!eval->error().isEmpty()) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tmolmass product tooltip/result formatting eval\t[NEW]" << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
        } else {
            const QStringList lines = ResultLineFormatUtils::formatResultLinesForDisplay(
                expr,
                eval->interpretedExpression(),
                value,
                true,
                true, eval);
            const bool hasCompactSuperscript = lines.last().contains(QString::fromUtf8("g²·mol⁻²"));
            const bool hasCompactFraction = lines.last().contains(QString::fromUtf8("g²/mol²"));
            const bool hasInverseOnlySuperscript = lines.last().contains(QString::fromUtf8("1·mol⁻²"));
            const bool hasInverseOnlyFraction = lines.last().contains(QString::fromUtf8("1/mol²"));
            if (lines.isEmpty()
                || (!hasCompactSuperscript && !hasCompactFraction)
                || hasInverseOnlySuperscript
                || hasInverseOnlyFraction) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << __FILE__ << "[" << __LINE__ << "]\tmolmass product tooltip/result keeps gram numerator\t[NEW]" << endl
                     << "\tResult line: "
                     << (lines.isEmpty() ? "<empty>" : lines.last()).toUtf8().constData() << endl;
            }
        }
    }
    CHECK_EVAL_FAIL("molmass()");
    CHECK_EVAL_FAIL("molmass(C6H12O6;H2O)");
    CHECK_EVAL_FAIL("molmass(c6h12o6)");
    CHECK_EVAL_FAIL("molmass(H0)");
    CHECK_EVAL_FAIL("molmass(H2O1x)");
    CHECK_EVAL_FAIL("molmass(Xx2)");
    CHECK_EVAL_FAIL(QString::fromUtf8("molmass(K4[Fe(CN)6]·3H2O)"));

    CHECK_EVAL("mass(1;C6H12O6)", "180.156 g");
    CHECK_EVAL("mass(2;H2O)", "36.03 g");
    CHECK_EVAL(QString::fromUtf8("mass(0.5;H₂O)"), "9.0075 g");
    CHECK_EVAL("mass(1;C6H12O6)-molmass(C6H12O6)*1[mol]", "0 kilogram");
    CHECK_EVAL_FAIL("mass()");
    CHECK_EVAL_FAIL("mass(1)");
    CHECK_EVAL_FAIL("mass(1;C6H12O6;H2O)");
    CHECK_EVAL_FAIL("mass(1;c6h12o6)");
    CHECK_EVAL_FAIL("mass(1;H0)");

    CHECK_EVAL("molarity(0.50;1.00)", "0.5 mol/L");
    CHECK_EVAL("molarity(1[mol];2[L])", "0.5 mol/L");
    CHECK_EVAL("molarity(1;2[L])", "0.5 mol/L");
    CHECK_EVAL("molarity(1[mol];2)", "0.5 mol/L");
    CHECK_EVAL("molarity(3[mmol];2[mL])", "1.5 mol/L");
    CHECK_EVAL("molarity(250[umol];500[mL])", "0.0005 mol/L");
    CHECK_EVAL("molarity(0.75[mol];300[mL])", "2.5 mol/L");
    CHECK_EVAL("molarity(3[mmol];2[mL])-molarity(0.003[mol];0.002[L])", "0 mol/L");
    CHECK_EVAL("molarity(1[mol];2[L])-0.5[mol/L]", "0 mol/L");
    CHECK_EVAL_FAIL("molarity()");
    CHECK_EVAL_FAIL("molarity(1)");
    CHECK_EVAL_FAIL("molarity(1;2;3)");
    CHECK_EVAL_FAIL("molarity(1[g];1[L])");
    CHECK_EVAL_FAIL("molarity(1[mol];1[s])");

    /* A call whose first argument holds an operator or another call, given
       as the third or later argument, used to break its parent's argument
       count. */
    CHECK_EVAL("max(1;4;abs(2*3))", "6");
    CHECK_EVAL("max(1;4;abs(abs(7)))", "7");
    CHECK_EVAL("max(1;4;5;abs(2*3)+1)", "7");
    CHECK_EVAL("max(1;4;ncr(2+2;2))", "6");
    CHECK_EVAL("max(abs(2*3);1;4)", "6");
}

void test_function_trig()
{
    CHECK_EVAL_PRECISE("pi", "3.14159265358979323846264338327950288419716939937511");

    CHECK_EVAL("sin(0)", "0");
    CHECK_EVAL("cos(0)", "1");
    CHECK_EVAL("tan(0)", "0");

    CHECK_EVAL("sin(pi)", "0");
    CHECK_EVAL("cos(pi)", "-1");
    CHECK_EVAL("tan(pi)", "0");

    CHECK_EVAL("sin(-pi)", "0");
    CHECK_EVAL("cos(-pi)", "-1");
    CHECK_EVAL("tan(-pi)", "0");

    CHECK_EVAL("sin(--pi)", "0");
    CHECK_EVAL("cos(--pi)", "-1");
    CHECK_EVAL("tan(--pi)", "0");

    CHECK_EVAL("sin(pi/2)", "1");
    CHECK_EVAL("cos(pi/2)", "0");

    CHECK_EVAL("sin(-pi/2)", "-1");
    CHECK_EVAL("cos(-pi/2)", "0");

    CHECK_EVAL("sin(-pi/2) + sin(pi/2)", "0");
    CHECK_EVAL("sin(-pi/2) - sin(pi/2)", "-2");
    CHECK_EVAL("cos(-pi/2) + cos(pi/2)", "0");
    CHECK_EVAL("cos(-pi/2) - cos(pi/2)", "0");

    CHECK_EVAL("arcsin(sin(1))", "1");
    CHECK_EVAL("arccos(cos(1))", "1");
    CHECK_EVAL("arctan(tan(1))", "1");
    CHECK_EVAL("arcsin(0)", "0");
    CHECK_EVAL("arccos(1)", "0");
    CHECK_EVAL("arctan(0)", "0");

    CHECK_EVAL("degrees(0)", "0");
    CHECK_EVAL("degrees(pi/2)", "90");
    CHECK_EVAL("degrees(pi)", "180");
    CHECK_EVAL("degrees(3*pi/2)", "270");
    CHECK_EVAL("degrees(2*pi)", "360");

    CHECK_EVAL("radians(0)", "0");
    CHECK_EVAL("radians(90)/pi", "0.5");
    CHECK_EVAL("radians(180)/pi", "1");
    CHECK_EVAL("radians(270)/pi", "1.5");
    CHECK_EVAL("radians(360)/pi", "2");

    CHECK_EVAL("gradians(0)", "0");
    CHECK_EVAL("gradians(pi/2)", "100");
    CHECK_EVAL("gradians(pi)", "200");
    CHECK_EVAL("gradians(3*pi/2)", "300");
    CHECK_EVAL("gradians(2*pi)", "400");

    CHECK_EVAL("turns(0)", "0");
    CHECK_EVAL("turns(pi/2)", "0.25");
    CHECK_EVAL("turns(pi)", "0.5");
    CHECK_EVAL("turns(3*pi/2)", "0.75");
    CHECK_EVAL("turns(2*pi)", "1");
}

void test_function_tanh_range()
{
    CHECK_EVAL("tanh(0)", "0");
    CHECK_EVAL_PRECISE("tanh(58)", "0.99999999999999999999999999999999999999999999999999");
    CHECK_EVAL_PRECISE("tanh(-58)", "-0.99999999999999999999999999999999999999999999999999");
    CHECK_EVAL_PRECISE("tanh(59)", "1.00000000000000000000000000000000000000000000000000");
    CHECK_EVAL_PRECISE("tanh(-59)", "-1.00000000000000000000000000000000000000000000000000");

    // Straddle the old exp(2*x) and exp(x) intermediate range boundaries.
    const char* magnitudes[] = {
        "1e8", "618095478", "618095480", "1e9",
        "1236190956", "1236190958", "1e10", "1e100",
        "9.99999999999999999999e536870911"
    };
    for (const char* magnitude : magnitudes) {
        CHECK_EVAL(QStringLiteral("tanh(%1)").arg(QLatin1String(magnitude)), "1");
        CHECK_EVAL(QStringLiteral("tanh(-%1)").arg(QLatin1String(magnitude)), "-1");
    }

    // Errors from genuinely unrepresentable results must still reach the user.
    CHECK_EVAL_FAIL("exp(1e10)");
    CHECK_EVAL_FAIL("exp(-1e10)");
    CHECK_EVAL_FAIL("sinh(1e10)");
    CHECK_EVAL_FAIL("cosh(1e10)");
}

// Compares results at full working precision with the independent values in
// functionreferencecases.h, from tiny to huge arguments.
static void test_function_reference_values()
{
    Settings* settings = Settings::instance();
    const QScopedValueRollback<char> angle(settings->angleUnit, 'r');
    const QScopedValueRollback<int> precision(settings->resultPrecision, -1);
    const QScopedValueRollback<bool> complex(settings->complexNumbers, false);
    const QScopedValueRollback<bool> dmath(DMath::complexMode, false);
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();

    const auto fail = [](const QString& expression, const QString& detail) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << "reference: " << qPrintable(expression) << " " << qPrintable(detail) << endl;
    };
    // Relative tolerance: 1e-76 allows about one unit in the 78th digit.
    const auto check = [&](const QString& expression, const char* expected, const char* error,
                           const char* tolerance) {
        ++eval_total_tests;
        evaluator.setExpression(expression);
        Quantity result = evaluator.evalNoAssign();
        if (!expected) {
            if (evaluator.error().isEmpty())
                fail(expression, "should fail, returned " + DMath::format(result));
            else if (error && !evaluator.error().contains(QString::fromLatin1(error)))
                fail(expression, "returned the error " + evaluator.error());
            return;
        }
        if (!evaluator.error().isEmpty()) {
            fail(expression, "returned the error " + evaluator.error());
            return;
        }
        if (result.isSymbolic()) {
            evaluator.setExpression(result.symbolicExpression());
            result = evaluator.evalNoAssign();
            if (!evaluator.error().isEmpty() || result.isSymbolic()) {
                fail(expression, "has no numeric value: " + evaluator.error());
                return;
            }
        }
        if (result.isNan() || !result.isReal()) {
            fail(expression, "returned " + DMath::format(result));
            return;
        }
        // Subtraction treats a difference below the last 8 working digits as
        // zero, so compare with more digits than the results have.
        const HMath::ScopedExtraPrecision extra(16);
        const HNumber target(expected);
        const HNumber difference = HMath::abs(result.numericValue().real - target);
        const HNumber bound = HMath::abs(target) * HNumber(tolerance);
        if (!(difference <= bound)) {
            fail(expression, "returned "
                 + DMath::format(result, Format::Scientific() + Format::Precision(78))
                 + ", expected " + QString::fromLatin1(expected));
        }
    };
    const auto checkAll = [&](const auto& cases, const char* tolerance) {
        for (const auto& item : cases)
            check(QString::fromUtf8(item.expression), item.expected, item.error, tolerance);
    };

    checkAll(FunctionReferenceCases::radians, "1e-76");
    checkAll(FunctionReferenceCases::special, "1e-76");
    checkAll(FunctionReferenceCases::zeta, "1e-76");
    settings->angleUnit = 'd';
    checkAll(FunctionReferenceCases::degrees, "1e-76");
    settings->angleUnit = 'g';
    checkAll(FunctionReferenceCases::gradians, "1e-76");
    settings->angleUnit = 't';
    checkAll(FunctionReferenceCases::turns, "1e-76");
    settings->angleUnit = 'r';

    // Sums, products and integrals aim at a few digits beyond the result
    // precision.
    settings->resultPrecision = 78;
    checkAll(FunctionReferenceCases::series, "1e-75");
    checkAll(FunctionReferenceCases::integrals, "1e-75");
    for (const auto& item : FunctionReferenceCases::derivatives) {
        evaluator.setVariable(QStringLiteral("x"), Quantity(HNumber(item.point)));
        check(QString::fromUtf8(item.expression), item.expected, nullptr, "1e-73");
    }
    evaluator.unsetVariable(QStringLiteral("x"));

    // The displayed digits at each result precision are the reference
    // value rounded half away from zero. With 78 decimals a value from 1 on
    // shows more digits than the working precision holds, so only smaller
    // values are compared there.
    struct Displayed {
        const char* expression;
        std::array<const char*, 6> fixed;
    };
    static const int precisions[] = {0, 1, 5, 20, 50, 78};
    static const Displayed displayed[] = {
        {"sin(1)", {"1", "0.8", "0.84147", "0.84147098480789650665", "0.84147098480789650665250232163029899962256306079837", "0.841470984807896506652502321630298999622563060798371065672751709991910404391240"}},
        {"cos(10)", {"-1", "-0.8", "-0.83907", "-0.83907152907645245226", "-0.83907152907645245225886394782406483451993016513317", "-0.839071529076452452258863947824064834519930165133168546835953731048792586866271"}},
        {"tan(-1e20)", {"1", "0.8", "0.84460", "0.84460246301988425418", "0.84460246301988425418409323400055358116535547279258", "0.844602463019884254184093234000553581165355472792584312454258138267983576563831"}},
        {"gamma(0.5)", {"2", "1.8", "1.77245", "1.77245385090551602730", "1.77245385090551602729816748334114518279754945612239", "1.772453850905516027298167483341145182797549456122387128213807789852911284591032"}},
        {"erf(0.5)", {"1", "0.5", "0.52050", "0.52049987781304653768", "0.52049987781304653768274665389196452873645157575796", "0.520499877813046537682746653891964528736451575757963700058805725647193521716854"}},
        {"erfc(3)", {"0", "0.0", "0.00002", "0.00002209049699858544", "0.00002209049699858544137277612958232037984770708740", "0.000022090496998585441372776129582320379847707087399249657238954842942456683620"}},
        {"lngamma(100)", {"359", "359.1", "359.13421", "359.13420536957539877604", "359.13420536957539877604401046028690961262171808562973", "359.134205369575398776044010460286909612621718085629728775612793074840799228624315"}},
        {"zeta(3)", {"1", "1.2", "1.20206", "1.20205690315959428540", "1.20205690315959428539973816151144999076498629234050", ""}},
        {"zeta(2)", {"2", "1.6", "1.64493", "1.64493406684822643647", "1.64493406684822643647241516664602518921894990120680", ""}},
        {"eta(0.5)", {"1", "0.6", "0.60490", "0.60489864342163037025", "0.60489864342163037024726591423595549975976254513025", "0.604898643421630370247265914235955499759762545130247380378546648082187253495060"}},
        {"zeta(-0.5)", {"0", "-0.2", "-0.20789", "-0.20788622497735456602", "-0.20788622497735456601730672539704930222626853128767", "-0.207886224977354566017306725397049302226268531287672537610113557106147291932292"}},
        {"arctan(1e100)", {"2", "1.6", "1.57080", "1.57079632679489661923", "1.57079632679489661923132169163975144209858469968755", "1.570796326794896619231321691639751442098584699687552910487472296153908203143104"}},
        {"sum(1;inf;1/n^2)", {"2", "1.6", "1.64493", "1.64493406684822643647", "1.64493406684822643647241516664602518921894990120680", "1.644934066848226436472415166646025189218949901206798437735558229370007470403201"}},
        {"prod(1;inf;1+1/n^3)", {"2", "2.4", "2.42819", "2.42818979209887032874", "2.42818979209887032873604143617914635811836294478339", "2.428189792098870328736041436179146358118362944783390497632749974726444734120868"}},
        {"integrate(exp(-x^4); 0; 1)", {"1", "0.8", "0.84484", "0.84483859475710240076", "0.84483859475710240076404693069976596613306620228809", "0.844838594757102400764046930699765966133066202288085870322989591873506840378467"}},
    };
    for (const Displayed& item : displayed) {
        for (int i = 0; i < 6; ++i) {
            const char* expected = item.fixed.at(i);
            const bool belowOne = QByteArray(expected).startsWith("0.") || QByteArray(expected).startsWith("-0.");
            if (precisions[i] == 78 && !belowOne)
                continue;
            ++eval_total_tests;
            settings->resultPrecision = precisions[i];
            evaluator.setExpression(QString::fromLatin1(item.expression));
            Quantity value = evaluator.evalNoAssign();
            if (value.isSymbolic()) {
                evaluator.setExpression(value.symbolicExpression());
                value = evaluator.evalNoAssign();
            }
            QString shown = NumberFormatter::format(value, 'f', precisions[i], false, 'c');
            shown.replace(QString::fromUtf8("−"), "-");
            if (!evaluator.error().isEmpty() || shown != QString::fromLatin1(expected)) {
                fail(QString::fromLatin1(item.expression),
                     QStringLiteral("at precision %1 shows %2 %3, expected %4")
                         .arg(precisions[i]).arg(shown, evaluator.error(), QString::fromLatin1(expected)));
            }
        }
    }
}

// Regressions found by comparing with the reference values.
static void test_function_validation_regressions()
{
    Settings* settings = Settings::instance();
    const QScopedValueRollback<char> angle(settings->angleUnit, 'r');
    const QScopedValueRollback<int> precision(settings->resultPrecision, -1);

    // sinh and cosh for x <= -195 needed more than MAXDIGITS digits and gave
    // an internal error. Both follow from their symmetry now.
    CHECK_EVAL("sinh(-195) + sinh(195)", "0");
    CHECK_EVAL_PRECISE("cosh(-500) / cosh(500)", "1.00000000000000000000000000000000000000000000000000");
    CHECK_EVAL_FAIL("sinh(-1e10)");
    CHECK_EVAL_FAIL("cosh(-1e10)");
    // erf(x) for x from about 35150 to 1e7 reported the underflow of erfc(x).
    CHECK_EVAL("erf(40000)", "1");
    CHECK_EVAL("erf(-9e6)", "-1");
    CHECK_EVAL("erfc(-40000)", "2");
    CHECK_EVAL_FAIL("erfc(40000)");

    // Degrees, gradians and turns lose no digits for huge arguments, and
    // multiples of a quarter turn give exact results.
    settings->angleUnit = 'd';
    CHECK_EVAL("sin(1e76) + sin(80)", "0");
    CHECK_EVAL("sin(1e1000) + sin(80)", "0");
    CHECK_EVAL("cos(-1.234e100000) - cos(80)", "0");
    CHECK_EVAL("sin(180)", "0");
    CHECK_EVAL("cos(-270)", "0");
    // -1e70+90 still has all its digits, unlike -1e100+90.
    CHECK_EVAL("sin(-1e70+90) - sin(10)", "0");
    CHECK_DIV_BY_ZERO("tan(90)");
    CHECK_DIV_BY_ZERO("tan(-270)");
    CHECK_DIV_BY_ZERO("sec(1e70+170)");
    CHECK_EVAL("cot(90)", "0");
    // An explicit unit that differs from the angle mode is converted with
    // an exact ratio when both are not radians.
    CHECK_EVAL("sin(1e70[gon])", "0");
    CHECK_EVAL("sin(1[gon]) - sin(0.9)", "0");
    CHECK_EVAL("sin(30[arcmin]) - sin(0.5)", "0");
    CHECK_EVAL("abs(2∠1e76 - 2∠280)", "0");
    settings->angleUnit = 'g';
    CHECK_EVAL("sin(1e1000)", "0");
    CHECK_DIV_BY_ZERO("tan(100)");
    settings->angleUnit = 't';
    CHECK_EVAL("sin(1e70+0.25)", "1");
    CHECK_EVAL("cos(1e70+0.5)", "-1");
    settings->angleUnit = 'r';
    CHECK_EVAL_FAIL("sin(1e77)");
    CHECK_EVAL_FAIL("cos(-1e77)");
    CHECK_EVAL_FAIL("tan(1e100)");

    {
        const QScopedValueRollback<bool> complex(settings->complexNumbers, true);
        const QScopedValueRollback<bool> dmath(DMath::complexMode, true);
        eval->initializeBuiltInVariables();
        // arcosh on [-1, 1] is purely imaginary, with no rounding noise in
        // the real part.
        for (const char* x : {"0.5", "-0.5", "0", "0.999", "-1"}) {
            ++eval_total_tests;
            eval->setExpression(QStringLiteral("arcosh(%1)").arg(QLatin1String(x)));
            const Quantity value = eval->evalUpdateAns();
            eval->setExpression(QStringLiteral("arccos(%1)").arg(QLatin1String(x)));
            const Quantity expected = eval->evalUpdateAns();
            if (!value.numericValue().real.isZero() || value.numericValue().imag != expected.numericValue().real) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << __FILE__ << "[" << __LINE__ << "]\tarcosh(" << x << ") is not i*arccos(" << x
                     << "): " << qPrintable(DMath::format(value)) << endl;
            }
        }
        CHECK_EVAL("arcosh(2)", "1.31695789692481670863");
        // gamma only takes real arguments, like lngamma.
        ++eval_total_tests;
        eval->setExpression(QStringLiteral("gamma(1+i)"));
        eval->evalUpdateAns();
        if (!eval->error().contains(QStringLiteral("undefined for argument domain"))) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tgamma(1+i) returned " << qPrintable(eval->error()) << endl;
        }
    }
    eval->initializeBuiltInVariables();

    // Sums with finite bounds add terms with units, and report a dimension
    // mismatch instead of a bare NaN.
    CHECK_EVAL("sum(1;3;n*[metre])", "6 metre");
    CHECK_EVAL("sum(1;2;[metre])", "2 metre");
    CHECK_EVAL_FAIL("sum(1;2;[metre]^n)");
    // A finite range adds at most a million terms one by one. A billion
    // terms used to keep the app busy for hours.
    CHECK_EVAL("sum(1;1000;n)", "500500");
    CHECK_EVAL_FAIL("sum(1;1000001;n)");
    CHECK_EVAL_FAIL("sum(1;1e30;n)");
    CHECK_EVAL_FAIL("sum(-1e30;1e30;0)");
    CHECK_EVAL_FAIL("prod(1;1e7;1+1/n^2)");
    // Products with an exact form are not limited.
    CHECK_EVAL("prod(2;1e6;1-1/n^2)", "0.5000005");
    CHECK_EVAL("prod(1;1e30;1)", "1");
}

// The Riemann zeta and Dirichlet eta functions as the evaluator calls them.
static void test_function_zeta_eta()
{
    Settings* settings = Settings::instance();
    const QScopedValueRollback<int> precision(settings->resultPrecision, -1);
    const auto check = [](bool condition, const QString& message) {
        ++eval_total_tests;
        if (!condition) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << '[' << __LINE__ << "]\t" << qPrintable(message)
                 << "\t[NEW]\n\tError: " << qPrintable(eval->error()) << endl;
        }
    };
    const auto evaluate = [](const QString& expression) {
        eval->setExpression(expression);
        return eval->evalUpdateAns();
    };
    const auto resultLines = [&](const QString& expression) {
        const Quantity value = evaluate(expression);
        return ResultLineFormatUtils::formatResultLinesForDisplay(
            eval->expression(), eval->interpretedExpression(), value, false, false, eval);
    };

    CHECK_EVAL("zeta(0.5)", "-1.46035450880958681289");
    CHECK_EVAL("zeta(1.5)", "2.61237534868548834335");
    CHECK_EVAL("zeta(3)", "1.2020569031595942854");
    CHECK_EVAL("zeta(5)", "1.03692775514336992633");
    CHECK_EVAL("eta(0.5)", "0.60489864342163037025");
    CHECK_EVAL("eta(1)", "0.69314718055994530942");
    CHECK_EVAL("eta(3)", "0.90154267736969571405");

    // The closed forms at integers.
    CHECK_EVAL("zeta(0)", "-0.5");
    CHECK_EVAL("zeta(-1)", "-0.08333333333333333333");
    CHECK_EVAL("zeta(-2)", "0");
    CHECK_EVAL("zeta(-3)", "0.00833333333333333333");
    CHECK_EVAL("zeta(-4)", "0");
    CHECK_EVAL("zeta(2) - pi^2/6", "0");
    CHECK_EVAL("zeta(4) - pi^4/90", "0");
    CHECK_EVAL("zeta(6) - pi^6/945", "0");
    CHECK_EVAL("zeta(8) - pi^8/9450", "0");
    CHECK_EVAL("eta(0)", "0.5");
    CHECK_EVAL("eta(1) - ln(2)", "0");
    CHECK_EVAL("eta(2) - pi^2/12", "0");
    CHECK_EVAL("eta(4) - 7*pi^4/720", "0");
    CHECK_EVAL("eta(-1)", "0.25");
    CHECK_EVAL("eta(-2)", "0");
    CHECK_EVAL("eta(-3)", "-0.125");
    CHECK_EVAL("eta(-4)", "0");
    // The identity with the functions written out, at integers and between.
    CHECK_EVAL("eta(3) - (1 - 2^(1-3))*zeta(3)", "0");
    CHECK_EVAL("eta(-2.5) - (1 - 2^(1+2.5))*zeta(-2.5)", "0");
    CHECK_EVAL("eta(-11) / zeta(-11)", "-4095");

    // Both sides of the pole of zeta, where eta stays finite.
    CHECK_EVAL_FAIL("zeta(1)");
    check(eval->error().contains(QStringLiteral("division by zero")), QStringLiteral("zeta(1) is a pole"));
    CHECK_EVAL("zeta(1 + 1e-30)", "1000000000000000000000000000000.57721566490153286061");
    CHECK_EVAL("zeta(1 - 1e-30)", "-999999999999999999999999999999.42278433509846713939");
    CHECK_EVAL("eta(1 + 1e-30) - ln(2)", "0");

    // Only dimensionless arguments.
    CHECK_EVAL_FAIL("zeta(2[m])");
    check(eval->error().contains(QStringLiteral("dimension")), QStringLiteral("zeta of a length"));
    CHECK_EVAL_FAIL("eta(1[s])");
    CHECK_EVAL_FAIL("zeta(1;2)");
    CHECK_EVAL_FAIL("eta()");

    // Function names are case insensitive, and lists map element by element.
    CHECK_EVAL("ZETA(3) - Zeta(3)", "0");
    CHECK_EVAL("zeta({2; -2; -3})", "{1.64493406684822643647; 0; 0.00833333333333333333}");
    CHECK_EVAL("eta({{0; 1}})", "{{0.5; 0.69314718055994530942}}");
    // The index of a sum is known only when each term is evaluated.
    CHECK_EVAL("sum(1; 3; zeta(-n))", "-0.075");

    // A closed form shows as an exact result. Arithmetic on it gives a number.
    const QString exact = ResultLineFormatUtils::resultLinePrefix(MathDsl::Equals);
    const QString approximate = ResultLineFormatUtils::resultLinePrefix(MathDsl::Approximate);
    const QString dot = space + QString(MathDsl::MulDotOp) + space;
    const QString pi(UnicodeChars::Pi);
    QStringList lines = resultLines(QStringLiteral("zeta(2)"));
    check(lines == QStringList{exact + pi + MathDsl::Pow2 + slash + QStringLiteral("6"),
                               approximate + QStringLiteral("1.64493406684822643647")},
          QStringLiteral("zeta(2) shows pi^2/6: ") + lines.join(QStringLiteral(" | ")));
    lines = resultLines(QStringLiteral("zeta(12)"));
    check(!lines.isEmpty()
              && lines.first() == exact + QStringLiteral("691") + dot + pi + MathDsl::Pow1 + MathDsl::Pow2
                     + slash + QStringLiteral("638512875"),
          QStringLiteral("zeta(12) shows its closed form: ") + lines.join(QStringLiteral(" | ")));
    lines = resultLines(QStringLiteral("eta(1)"));
    check(lines == QStringList{exact + QStringLiteral("ln(2)"), approximate + QStringLiteral("0.69314718055994530942")},
          QStringLiteral("eta(1) shows ln(2): ") + lines.join(QStringLiteral(" | ")));
    lines = resultLines(QStringLiteral("zeta(3)"));
    check(lines.size() == 1 && lines.first().startsWith(approximate),
          QStringLiteral("zeta(3) has no closed form: ") + lines.join(QStringLiteral(" | ")));
    lines = resultLines(QStringLiteral("2*zeta(2)"));
    check(lines.size() == 1 && !lines.first().contains(pi),
          QStringLiteral("2*zeta(2) is a number: ") + lines.join(QStringLiteral(" | ")));
    check(NumberFormatter::format(evaluate(QStringLiteral("zeta(-11)")), 'r')
              == QStringLiteral("691") + slash + QStringLiteral("32760"),
          QStringLiteral("zeta(-11) as a fraction"));
    check(NumberFormatter::format(evaluate(QStringLiteral("eta(-11)")), 'r')
              == QString(MathDsl::SubOp) + QStringLiteral("691") + slash + QStringLiteral("8"),
          QStringLiteral("eta(-11) as a fraction"));
    // A numeric result is an estimate, even when it rounds to a short number:
    // zeta(s) > 1 and eta(s) < 1 for every finite s > 1. Closed forms stay
    // exact.
    for (const char* expression : {"zeta(1e9)", "eta(1e9)", "zeta(1e300)"}) {
        lines = resultLines(QString::fromLatin1(expression));
        check(lines == QStringList{approximate + QStringLiteral("1")},
              QString::fromLatin1(expression) + QStringLiteral(" is approximate: ") + lines.join(QStringLiteral(" | ")));
    }
    for (const char* expression : {"zeta(-2)", "zeta(-1e100)", "eta(-4)"}) {
        lines = resultLines(QString::fromLatin1(expression));
        check(lines == QStringList{exact + QStringLiteral("0")},
              QString::fromLatin1(expression) + QStringLiteral(" is exact: ") + lines.join(QStringLiteral(" | ")));
    }
    lines = resultLines(QStringLiteral("zeta(0)"));
    check(lines == QStringList{exact + QString(MathDsl::SubOp) + QStringLiteral("0.5")},
          QStringLiteral("zeta(0) is exact: ") + lines.join(QStringLiteral(" | ")));
    // The digits beyond the rounded part are still there, and differences
    // keep the approximate mark.
    for (const auto& [expression, digits, expected] : {
             std::tuple{"zeta(100.5) - 1", 20, "5.57808895494735801374e-31"},
             std::tuple{"zeta(1e-30) + 0.5", 19, "-9.1893853320467274178e-31"},
             std::tuple{"zeta(1 + 1e-30) - 1e30", 19, "5.7721566490153286061e-1"},
             std::tuple{"zeta(1 - 1e-30) + 1e30", 19, "5.7721566490153286061e-1"},
         }) {
        const QString source = QString::fromLatin1(expression);
        const Quantity value = evaluate(source);
        lines = resultLines(source);
        const QString shown = DMath::format(value, Format::Scientific() + Format::Precision(digits));
        check(eval->error().isEmpty() && value.isApproximate() && shown == QString::fromLatin1(expected)
                  && lines.size() == 1 && lines.first().startsWith(approximate),
              source + QStringLiteral(" gives ") + shown + QStringLiteral(" | ") + lines.join(QStringLiteral(" | ")));
    }

    // The closed form evaluates to the same value.
    const Quantity zeta12 = evaluate(QStringLiteral("zeta(12)"));
    const Quantity reread = evaluate(zeta12.exactExpression());
    check(eval->error().isEmpty() && DMath::format(zeta12, Format::Scientific() + Format::Precision(75))
              == DMath::format(reread, Format::Scientific() + Format::Precision(75)),
          QStringLiteral("zeta(12) closed form reads back: ") + zeta12.exactExpression());

    // Complex arguments.
    {
        const QScopedValueRollback<bool> complex(settings->complexNumbers, true);
        const QScopedValueRollback<bool> dmath(DMath::complexMode, true);
        eval->initializeBuiltInVariables();
        CHECK_EVAL("zeta(2+3i)", "0.79802198514627572062-0.11374430805293850022i");
        CHECK_EVAL("zeta(2-3i) - conj(zeta(2+3i))", "0");
        CHECK_EVAL("eta(-2+3i)", "-0.20878218203158581091+1.53156492987465720641i");
        // Near the first nontrivial zero the result is tiny, but not zero.
        const Quantity nearZero = evaluate(
            QStringLiteral("zeta(0.5+14.134725141734693790457251983562470270784257115699i)"));
        check(eval->error().isEmpty() && !nearZero.isZero()
                  && DMath::abs(nearZero) < Quantity(HNumber("2e-49")) && DMath::abs(nearZero) > Quantity(HNumber("1e-49")),
              QStringLiteral("zeta near its first zero: ") + DMath::format(nearZero, Format::Scientific()));
        CHECK_EVAL("zeta(-0.5)", "-0.20788622497735456602");
        CHECK_EVAL_FAIL("zeta(0.5+1e6i)");
        check(eval->error().contains(QStringLiteral("too expensive")), QStringLiteral("zeta(0.5+1e6i)"));
    }
    eval->initializeBuiltInVariables();

    // The catalog lists both functions with the other special functions.
    for (const char* identifier : {"zeta", "eta"}) {
        const Function* function = FunctionRepo::instance()->find(QString::fromLatin1(identifier));
        check(function && function->domainType() == FunctionDomain::SpecialFunctions
                  && function->usage() == QStringLiteral("s") && !function->name().isEmpty()
                  && !function->description().isEmpty() && function->mapsOverCollections(),
              QStringLiteral("catalog entry for %1").arg(QString::fromLatin1(identifier)));
    }
    check(FunctionRepo::instance()->find(QStringLiteral("zeta"))->name() == QStringLiteral("Riemann Zeta Function"),
          QStringLiteral("zeta name"));
    check(FunctionRepo::instance()->find(QStringLiteral("eta"))->name() == QStringLiteral("Dirichlet Eta Function"),
          QStringLiteral("eta name"));
    check(FunctionRepo::instance()->getListedIdentifiers().contains(QStringLiteral("zeta"))
              && FunctionRepo::instance()->getListedIdentifiers().contains(QStringLiteral("eta")),
          QStringLiteral("zeta and eta are listed"));
}

void test_function_stat()
{
    CHECK_EVAL_FAIL("MIN(0)");
    CHECK_EVAL("MIN(0; 1)", "0");
    CHECK_EVAL("MIN(0; 2)", "0");
    CHECK_EVAL("MIN(-1; 0)", "-1");
    CHECK_EVAL("MIN(-1; 1)", "-1");
    CHECK_EVAL("MIN(-0.01; 0)", "-0.01");
    CHECK_EVAL("MIN(0; 1; 2)", "0");
    CHECK_EVAL("MIN(-1; 0; 1; 2)", "-1");
    CHECK_EVAL("MIN(-2; -1; 0; 1; 2)", "-2");

    CHECK_EVAL_FAIL("MAX(0)");
    CHECK_EVAL("MAX(0; 1)", "1");
    CHECK_EVAL("MAX(0; 2)", "2");
    CHECK_EVAL("MAX(-1; 0)", "0");
    CHECK_EVAL("MAX(-1; 1)", "1");
    CHECK_EVAL("MAX(0.01; 0)", "0.01");
    CHECK_EVAL("MAX(0; 1; 2)", "2");
    CHECK_EVAL("MAX(-1; 0; 1; 2)", "2");
    CHECK_EVAL("MAX(-2; -1; 0; 1; 2)", "2");

    // sum takes lower; upper; expression, or one list or matrix.
    CHECK_EVAL_FAIL("SUM()");
    CHECK_EVAL_FAIL("SUM(1)");
    CHECK_EVAL_FAIL("SUM(100;1)");
    CHECK_EVAL_FAIL("SUM(1;2;3;4;5;6)");
    CHECK_EVAL("SUM({100;1})", "101");
    CHECK_EVAL("SUM({-100;1})", "-99");
    CHECK_EVAL("SUM({0;0;0})", "0");
    CHECK_EVAL("SUM({100;-1})", "99");
    CHECK_EVAL("SUM({-100;-1})", "-101");
    CHECK_EVAL("SUM({1;2;3;4;5;6})", "21");
    CHECK_EVAL("SUM({1;-2;3;-4;5;-6})", "-3");
    CHECK_EVAL("SUM({{1;2};{3;4}})", "10");
    CHECK_EVAL("∑({1;2;3})", "6");
    CHECK_EVAL("SUM(1;10;2)", "20");
    CHECK_INTERPRETED("sum({1;2})", "∑({1; 2})");
    // A list sum does not bind n.
    CHECK_EVAL_FAIL("sum({n;1})");
    CHECK_EVAL_FAIL("summation(1;10;n)");

    CHECK_EVAL_FAIL("SUM(1;10)");
    CHECK_EVAL_FAIL("SUM(1;2;3;4)");
    CHECK_EVAL_FAIL("SUM(1.5;10;n)");
    CHECK_EVAL_FAIL("SUM(1[metre];10;n)");
    CHECK_EVAL_FAIL("SUM(1;10;n+unknown_var)");
    CHECK_EVAL("SUM(1;1;n)", "1");
    CHECK_EVAL("SUM(3;3;2+n)", "5");
    CHECK_EVAL("SUM(1;4;3)", "12");
    CHECK_EVAL("SUM(-2;2;n)", "0");
    CHECK_EVAL("SUM(1;10;2+n)", "75");
    CHECK_EVAL("∑(1;10;2+n)", "75");
    CHECK_EVAL("SUM(10;1;n)", "55");
    CHECK_EVAL("SUM(-1;-4;n)", "-10");
    CHECK_EVAL("SUM(1;4;n^2)", "30");
    CHECK_EVAL("SUM(1;4;1/n)", "2.08333333333333333333");
    // Terms with units add up, as they multiply in prod().
    CHECK_EVAL("SUM(1;3;n[metre])", "6 metre");
    CHECK_EVAL("SUM(1;3;n^2+n)", "20");
    /* Functions and the factorial applied to n. Complex mode is the app
       default and the case where n! used to fail. */
    {
        Settings* settings = Settings::instance();
        const bool oldComplexNumbers = settings->complexNumbers;
        const bool oldComplexMode = DMath::complexMode;
        for (const bool complexNumbers : {false, true}) {
            settings->complexNumbers = complexNumbers;
            DMath::complexMode = complexNumbers;
            CHECK_EVAL("sum(1; 5; n!)", "153");
            CHECK_EVAL("sum(0; 20; 1/n!)", "2.71828182845904523534");
            CHECK_EVAL("sum(0; 3; 1/(n+1))", "2.08333333333333333333");
            CHECK_EVAL("sum(0; 10; ncr(10; n))", "1024");
            CHECK_EVAL("sum(0; 4; npr(4; n))", "65");
            CHECK_EVAL("sum(1; 4; gamma(n))", "10");
            CHECK_EVAL("sum(1; 4; gamma(n+1))", "33");
            CHECK_EVAL("sum(1; 4; exp(lngamma(n)))", "10");
            CHECK_EVAL("sum(1; 4; sqrt(n^2))", "10");
            CHECK_EVAL("sum(1; 4; floor(n/2))", "4");
            CHECK_EVAL("sum(1; 4; gcd(n; 6))", "8");
            CHECK_EVAL("sum(1; 4; max(n; 2))", "11");
            CHECK_EVAL("sum(1; 4; binompmf(n; 4; 0.5))", "0.9375");
            CHECK_EVAL("sum(1; 4; n + abs(2*n))", "30");
            CHECK_EVAL_FAIL("sum(1; 3; (-n)!)");
            CHECK_EVAL_FAIL("sum(1; 3; gcd(n; 1.5))");
            CHECK_EVAL_FAIL("sum(1; 3; ncr(n))");
        }
        settings->complexNumbers = oldComplexNumbers;
        DMath::complexMode = oldComplexMode;
    }
    CHECK_INTERPRETED("sum(1;10;n+1)", "∑(1; 10; n+1)");
    CHECK_EVAL_FAIL("sigma(1;10;n+1)");
    CHECK_INTERPRETED("SUM(1;10;n+1)", "∑(1; 10; n+1)");
    CHECK_INTERPRETED("∑(1;10;n+1)", "∑(1; 10; n+1)");
    CHECK_EVAL("SUM(1;3;SUM(1;2;1))", "6");
    CHECK_EVAL_FAIL("SUM(1;3;SUM(1;n;1))");
    CHECK_EVAL("f(k)=k^2", "NaN");
    CHECK_EVAL_FAIL("SUM(1;4;f(n))");
    CHECK_EVAL("x=10", "10");
    CHECK_EVAL("SUM(1;3;n+x)", "36");
    CHECK_EVAL("x", "10");
    CHECK_EVAL("n=123", "123");
    CHECK_EVAL("SUM(1;3;n)", "6");
    CHECK_EVAL("n", "123");

    CHECK_EVAL("sum(0; inf; 0.5^n)", "2");
    CHECK_EVAL("sum(0; inf; 1/2^n)", "2");
    CHECK_EVAL("sum(0; inf; n*0.5^n)", "2");
    CHECK_EVAL("sum(1; inf; 1/n^2)", "1.64493406684822643647");
    CHECK_EVAL("sum(1; inf; (-1)^(n+1)/n)", "0.69314718055994530942");
    CHECK_EVAL("sum(0; inf; 1/n!)", "2.71828182845904523536");
    CHECK_EVAL("sum(1; inf; 1/(n*(n+1)))", "1");
    CHECK_EVAL("sum(1; inf; 1/n-1/(n+1))", "1");
    CHECK_EVAL("sum(2; inf; 1/n-1/(n+1))", "0.5");
    CHECK_EVAL("∑(-INFINITY; 0; 2^n)", "2");
    CHECK_EVAL("sum(∞; 1; 1/2^n)", "1");
    CHECK_EVAL("sum(-inf; inf; 0.5^abs(n))", "3");
    CHECK_EVAL("sum(-inf; inf; exp(-n^2))", "1.77263720482665215303");
    CHECK_EVAL("sum(-inf; inf; 1/(n+0.5)^2)", "9.86960440108935861883");
    CHECK_EVAL("2*sum(1; inf; 2^-n)", "2");
    CHECK_EVAL("sum(0; lim(x; inf); 0.5^n)", "2");
    CHECK_USERFUNC_SET("sumtail(r)=sum(0; inf; r^n)");
    CHECK_EVAL("sumtail(0.5)", "2");
    CHECK_EVAL("n=0", "0");
    CHECK_EVAL("sum(1; inf; 1/n^2)", "1.64493406684822643647");
    CHECK_EVAL("n", "0");
    CHECK_EVAL("inf=3", "3");
    CHECK_EVAL("sum(1; inf; n)", "6");
    eval->unsetVariable(QStringLiteral("inf"));
    CHECK_EVAL("n=123", "123");
    CHECK_EVAL_FAIL("sum(0; inf; (-1)^n)");
    CHECK_EVAL_FAIL("sum(-inf; inf; n)");
    CHECK_EVAL_FAIL("sum(0; inf; 1/n^2)");
    CHECK_EVAL_FAIL("sum(1; inf; 1/(n-5000)^2)");
    CHECK_EVAL_FAIL("sum(0; inf; 0/(n-5000))");
    CHECK_EVAL_FAIL("sum(1; inf; 1/n - 2/(n+1))");
    CHECK_EVAL_FAIL("sum(1; inf; sin(n)/n)");
    CHECK_EVAL_FAIL("sum(inf; inf; 0)");
    CHECK_EVAL_FAIL("sum(-inf; -inf; 0)");
    CHECK_EVAL_FAIL("sum(1; inf[metre]; 0.5^n)");
    CHECK_EVAL_FAIL("sum(0.5; inf; 0.5^n)");

    // prod takes lower; upper; expression, or one list or matrix.
    CHECK_EVAL_FAIL("PROD()");
    CHECK_EVAL_FAIL("PROD(-1)");
    CHECK_EVAL_FAIL("PROD(100;0)");
    CHECK_EVAL_FAIL("PROD(1;2;3;4)");
    CHECK_EVAL_FAIL("product({2;3})");
    CHECK_EVAL("PROD({100;0})", "0");
    CHECK_EVAL("PROD({100;1})", "100");
    CHECK_EVAL("PROD({-100;1})", "-100");
    CHECK_EVAL("PROD({-100;-1})", "100");
    CHECK_EVAL("PROD({1;1;1})", "1");
    CHECK_EVAL("PROD({1;2;3;4;5;6})", "720");
    CHECK_EVAL("PROD({1;-2;3;-4;5;-6})", "-720");
    CHECK_EVAL("PROD({{1;2};{3;4}})", "24");
    CHECK_EVAL("∏({1;2;3;4;5;6})", "720");
    CHECK_EVAL("2∏({3;4})", "24");
    CHECK_INTERPRETED("prod({2;3})", "∏({2; 3})");
    CHECK_INTERPRETED("∏({2;3})", "∏({2; 3})");

    CHECK_EVAL("PROD(1;5;n)", "120");
    CHECK_EVAL("prod(5;1;n)", "120");
    CHECK_EVAL("prod(3;3;n)", "3");
    CHECK_EVAL("prod(1;3;2)", "8");
    CHECK_EVAL("prod(-2;2;n)", "0");
    CHECK_EVAL("prod(1;4;1+1/n)", "5");
    CHECK_EVAL("∏(1;4;n^2)", "576");
    CHECK_EVAL("prod(1;3;n!)", "12");
    CHECK_EVAL("sum(1;3;prod(1;2;n))", "6");
    CHECK_EVAL("prod(1;3;sum(1;2;n))", "27");
    CHECK_EVAL_FAIL("prod(1;10)");
    CHECK_EVAL_FAIL("prod(1.5;3;n)");
    CHECK_EVAL_FAIL("prod(1[metre];3;n)");
    CHECK_EVAL_FAIL("prod(1;3;n+unknown_var)");
    CHECK_INTERPRETED("prod(1;5;n)", "∏(1; 5; n)");
    CHECK_INTERPRETED("∏(1;5;n)", "∏(1; 5; n)");

    CHECK_EVAL_FAIL("AVERAGE(0)");
    CHECK_EVAL("AVERAGE(0;0)", "0");
    CHECK_EVAL("AVERAGE(0;0;0)", "0");
    CHECK_EVAL("AVERAGE(0;1)", "0.5");
    CHECK_EVAL("AVERAGE(0;1;2)", "1");
    CHECK_EVAL("AVERAGE(0;1;0)*3", "1");
    CHECK_EVAL("AVERAGE(1;1;1)", "1");
    CHECK_EVAL("AVERAGE(2;2;2)", "2");
    CHECK_EVAL("AVERAGE(3;3;3)", "3");
    CHECK_EVAL("AVERAGE(0.25;0.75)", "0.5");
    CHECK_EVAL("AVERAGE(2.25;4.75)", "3.5");
    CHECK_EVAL("AVERAGE(1/3;2/3)", "0.5");
    CHECK_EVAL("123 + average(2;3;4;)", "126");

    CHECK_EVAL_FAIL("GEOMEAN(-1e20;0;-1)");
    CHECK_EVAL_FAIL("GEOMEAN(5)");
    CHECK_EVAL("GEOMEAN(1;1)", "1");
    CHECK_EVAL("GEOMEAN(1;4)", "2");
    CHECK_EVAL("GEOMEAN(4;9)", "6");
    CHECK_EVAL("GEOMEAN(3.6;8.1)", "5.4");
    CHECK_EVAL("GEOMEAN(3;4;18)", "6");
    CHECK_EVAL("GEOMEAN(1;1;1)", "1");
    CHECK_EVAL("GEOMEAN(1;1;1;1)", "1");
    CHECK_EVAL_FAIL("GEOMEAN(1;1;1;-1)");

    CHECK_EVAL("VARP(1;-1)", "1");
    CHECK_EVAL("VARS(1;-1)", "2");
    CHECK_EVAL("VARP(5[metre]; 13[metre])", "16 metre²");
    CHECK_EVAL("VARS(5[metre]; 13[metre])", "32 metre²");
    CHECK_EVAL_FAIL("VARIANCE(1;-1)");
    CHECK_EVAL_FAIL("VAR(1;-1)");
    // for complex tests of VARP/VARS see test_complex

    CHECK_EVAL("int(rand())", "0");
    CHECK_EVAL("rand(0)", "0");
    CHECK_EVAL_FAIL("rand(1;2)");
    CHECK_EVAL_FAIL("rand(-1)");
    CHECK_EVAL_FAIL("rand(1.5)");
    CHECK_EVAL_FAIL("rand(1[metre])");
    CHECK_EVAL_FAIL("rand(1000)");

    CHECK_EVAL("randint(0)", "0");
    CHECK_EVAL("randint(5;5)", "5");
    CHECK_EVAL("randint(-3;-3)", "-3");
    CHECK_EVAL("int(randint(9)/10)", "0");
    CHECK_EVAL("int(randint(-9)/10)", "0");
    CHECK_EVAL("int(randint(3;1)/10)", "0");
    CHECK_EVAL_FAIL("randint()");
    CHECK_EVAL_FAIL("randint(1;2;3)");
    CHECK_EVAL_FAIL("randint(1.5)");
    CHECK_EVAL_FAIL("randint(1;2.5)");
    CHECK_EVAL_FAIL("randint(1[metre])");
}

void test_infinite_products()
{
    Evaluator evaluator;
    Settings* settings = Settings::instance();
    const QScopedValueRollback<Evaluator*> useEvaluator(eval, &evaluator);
    const QScopedValueRollback<bool> complexSettings(settings->complexNumbers, true);
    const QScopedValueRollback<bool> complexMath(DMath::complexMode, true);
    const QScopedValueRollback<int> precision(settings->resultPrecision, 56);
    const QScopedValueRollback<char> angle(settings->angleUnit, 'r');
    evaluator.initializeBuiltInVariables();

    const auto evaluate = [&](const QString& expression) {
        evaluator.setExpression(expression);
        return evaluator.evalNoAssign();
    };
    const auto check = [](bool pass, const QString& expression, const QString& detail) {
        ++eval_total_tests;
        if (!pass) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << qPrintable(expression) << " returned " << qPrintable(detail) << endl;
        }
    };
    const auto format = Format::Scientific() + Format::Precision(50);
    for (const auto& [source, formula, exact] : {
             std::tuple{"prod(1;inf;1)", "1", ""},
             std::tuple{"prod(1;inf;0)", "0", ""},
             std::tuple{"prod(1;inf;0.5)", "0", ""},
             std::tuple{"prod(1;inf;0^n)", "0", ""},
             std::tuple{"prod(1;inf;-0.5)", "0", ""},
             std::tuple{"prod(1;inf;-1+1e-110)", "0", ""},
             std::tuple{"prod(1;100;(n+1)/n)", "101", ""},
             std::tuple{"prod(1;3;(n+4)/n)", "35", ""},
             std::tuple{"prod(1;100;(n+2)^2+1)", "prod(100;1;(n+2)^2+1)", ""},
             std::tuple{"prod(1;100;((n+1)^2+1)/(n^2+1))", "5101", ""},
             std::tuple{"prod(1;inf;((n+1)^2+1)/(n^2+1)*(n/(n+1))^2)", "1/2", "1/2"},
             std::tuple{"prod(2;10;1-1/n^2)", "11/20", "11/20"},
             std::tuple{"prod(2;inf;1-1/n^2)", "1/2", "1/2"},
             std::tuple{"prod(3;inf;1-1/n^2)", "2/3", "2/3"},
             std::tuple{"prod(10;inf;1-1/n^2)", "9/10", "9/10"},
             std::tuple{"prod(2;inf;(n-1)/n)", "0", ""},
             std::tuple{"prod(-inf;-2;1-1/n^2)", "1/2", "1/2"},
             std::tuple{"prod(1;inf;4*n^2/(4*n^2-1))", "pi/2", "π/2"},
             std::tuple{"prod(2;inf;(2*n)^2/((2*n-1)*(2*n+1)))", "3*pi/8", "3*π/8"},
             std::tuple{"prod(3;inf;4*n^2/(4*n^2-1))", "45*pi/128", "45*π/128"},
             std::tuple{"prod(1;inf;1-1/(4*n^2))", "2/pi", "2/π"},
             std::tuple{"prod(1;inf;1/(1-1/(4*n^2)))", "pi/2", "π/2"},
             std::tuple{"prod(2;inf;1/(1-1/n^2))", "2", ""},
             std::tuple{"prod(3;inf;1/(1-4/n^2))", "6", ""},
             std::tuple{"∏(1;inf;1-1/(9*n^2))", "3*sqrt(3)/(2*pi)", "3*sqrt(3)/(2*π)"},
             std::tuple{"prod(1;inf;1-1/(16*n^2))", "2*sqrt(2)/pi", "2*sqrt(2)/π"},
             std::tuple{"prod(1;inf;1-1/n^2)", "0", ""},
             std::tuple{"prod(1;inf;1-2/n^2)", "sin(pi*sqrt(2))/(pi*sqrt(2))", "rad"},
             std::tuple{"prod(3;inf;1-4/n^2)", "1/6", "1/6"},
             std::tuple{"prod(4;inf;1-9/n^2)", "1/20", "1/20"},
             std::tuple{"prod(5;inf;1-16/n^2)", "1/70", "1/70"},
             std::tuple{"prod(2;inf;1-1/(2*n-1)^2)", "pi/4", "π/4"},
             std::tuple{"prod(1;inf;1+1/n^2)", "sinh(pi)/pi", "sinh(π)/π"},
             std::tuple{"prod(1;inf;1+4/n^2)", "sinh(2*pi)/(2*pi)", "sinh(2*π)/(2*π)"},
             std::tuple{"prod(1;inf;1+1/(4*n^2))", "2*sinh(pi/2)/pi", "2*sinh(π/2)/π"},
             std::tuple{"prod(1;inf;1+2/n^2)", "sinh(pi*sqrt(2))/(pi*sqrt(2))", "sinh"},
             std::tuple{"prod(1;inf;1-1/(4*(2*n-1)^2))", "sqrt(2)/2", "sqrt(2)/2"},
             std::tuple{"prod(1;inf;1-1/(9*(2*n-1)^2))", "sqrt(3)/2", "sqrt(3)/2"},
             std::tuple{"prod(1;inf;1+1/(2*n-1)^2)", "cosh(pi/2)", "cosh(π/2)"},
             std::tuple{"prod(-inf;inf;1+1/(n+0.5)^2)", "cosh(pi)^2", "cosh(π)^2"},
             std::tuple{"prod(1;inf;exp(1/n^2))", "exp(pi^2/6)", "exp(π^2/6)"},
             std::tuple{"prod(1;inf;exp(1/2^n))", "e", "e"},
             std::tuple{"prod(-inf;0;exp(2^n))", "e^2", "e^2"},
             std::tuple{"prod(-inf;inf;exp(0.5^abs(n)))", "e^3", "e^3"},
             std::tuple{"prod(-inf;inf;exp(-0.5^abs(n)))", "e^(-3)", "e^(-3)"},
             std::tuple{"prod(-inf;inf;exp(1e10*n*0.5^abs(n)))", "1", ""},
             std::tuple{"prod(-inf;2;exp(0.5^abs(n)))*prod(3;inf;exp(0.5^abs(n)))", "e^3", ""},
             std::tuple{"prod(1;inf;exp(1/n-1/(n+1)))", "e", "e"},
             std::tuple{"prod(0;inf;exp(1/n!))", "exp(e)", "exp(e)"},
             std::tuple{"prod(1;inf;1+1/n^2)^2", "sinh(pi)^2/pi^2", "sinh(π)^2/π^2"},
             std::tuple{"prod(1;inf;(1+1/n^2)^2)", "sinh(pi)^2/pi^2", "sinh(π)^2/π^2"},
             std::tuple{"prod(1;inf;1/(1+1/n^2))", "pi/sinh(pi)", "π/sinh(π)"},
             std::tuple{"prod(1;inf;(1+1/n^2)^0.5)", "sqrt(sinh(pi)/pi)", "sqrt"},
             std::tuple{"prod(3;inf;(1-1/n^2)^(-0.5))", "sqrt(3/2)", "sqrt"},
             std::tuple{"prod(1;inf;1+0/n^2)", "1", ""},
             std::tuple{"prod(1;inf;-n/(n+1))", "0", ""},
             std::tuple{"prod(1;inf;i/2)", "0", ""},
             std::tuple{"prod(1;inf;exp(2*pi*i))", "1", ""},
             std::tuple{"prod(1;inf;e^(2*pi*i))", "1", ""},
             std::tuple{"prod(1;inf;exp(2*pi*i*n+i/2^n))", "exp(i)", "exp(i)"},
             std::tuple{"prod(1;inf;exp(pi*i*n*(n+1)))", "1", ""},
             std::tuple{"prod(1;inf;exp(1e8*n)/exp(1e8*n))", "1", ""},
             std::tuple{"prod(2;inf;1-1/n)", "0", ""},
             std::tuple{"prod(1;inf;1-1/n)", "0", ""},
             std::tuple{"prod(3;inf;(n-2)/(n-2))", "1", ""},
             std::tuple{"prod(5;2;n)", "120", ""},
             std::tuple{"prod(1;4;1/n)", "1/24", "1/24"},
             std::tuple{"prod(3;6;2^n)", "2^18", ""},
             std::tuple{"prod(1;4;exp(n))", "e^10", "e^10"},
             std::tuple{"prod(-2;3;exp(n^2))", "e^19", "e^19"},
             std::tuple{"prod(1;4;n*exp(n)/2^n)", "3*e^10/128", "e^10"},
             std::tuple{"prod(1;inf;exp(-n))", "0", ""},
             std::tuple{"prod(-inf;0;2^n)", "0", ""},
             std::tuple{"prod(1;inf;1+1/(n+3)^2)", "sinh(pi)*9/(25*pi)", "sinh"},
             std::tuple{"prod(2;inf;1+(-1)^n/sqrt(n))", "0", ""},
         }) {
        const QString expression = QString::fromUtf8(source);
        const Quantity actual = evaluate(expression);
        const QString error = evaluator.error();
        const Quantity expected = evaluate(QString::fromUtf8(formula));
        check(error.isEmpty() && evaluator.error().isEmpty() && !actual.isNan()
                  && !actual.isApproximate() && DMath::format(actual, format) == DMath::format(expected, format)
                  && (QString::fromUtf8(exact).isEmpty() || actual.exactExpression().contains(QString::fromUtf8(exact))),
              expression, DMath::format(actual, format) + QStringLiteral(" [%1] %2").arg(actual.exactExpression(), error));
    }

    for (const auto& [source, negative] : {
             std::pair{"prod(1;inf;2)", false},
             std::pair{"prod(1;inf;1+1e-110)", false},
             std::pair{"prod(1;inf;(n+1)/n)", false},
             std::pair{"prod(1;inf;1+1/n)", false},
             std::pair{"prod(1;inf;(2*n-3)/n)", true},
             std::pair{"prod(1;inf;1+1/sqrt(n))", false},
             std::pair{"prod(1;lim(x;inf);1+1/n)", false},
         }) {
        const QString expression = QString::fromUtf8(source);
        const Quantity value = evaluate(expression);
        const QString infinity = negative ? MathDsl::SubOpAl1 + QString(UnicodeChars::Infinity)
                                          : QString(UnicodeChars::Infinity);
        check(evaluator.error().isEmpty() && !value.isApproximate() && value.symbolicExpression() == infinity,
              expression, DMath::format(value) + evaluator.error());
    }
    for (const auto& [source, error] : {
             std::pair{"prod(1;inf;-1)", "oscillatory product"},
             std::pair{"prod(1;inf;-2)", "unbounded oscillatory"},
             std::pair{"prod(1;inf;-(n+1)/n)", "unbounded oscillatory"},
             std::pair{"prod(1;inf;(-1)^n)", "oscillatory product"},
             std::pair{"prod(1;inf;i)", "oscillatory product"},
             std::pair{"prod(1;inf;2*i)", "unbounded oscillatory"},
             std::pair{"prod(1;inf;sqrt(-1))", "oscillatory product"},
             std::pair{"prod(1;inf;1+i/n)", "oscillatory product"},
             std::pair{"prod(1;inf;exp(i/n))", "oscillatory product"},
             std::pair{"prod(1;inf;exp(i*n))", "oscillatory product"},
             std::pair{"prod(-inf;inf;exp(n))", "indeterminate"},
             std::pair{"prod(1;inf;1/(1-1/n^2))", "undefined"},
             std::pair{"prod(1;inf;(n-2)/(n-2))", "undefined"},
             std::pair{"prod(1;inf;(n-1)/(n-5000))", "undefined"},
             std::pair{"prod(1;10;(n-2)/(n-2))", "division by zero"},
             std::pair{"prod(0;inf;1+0/n^2)", "undefined"},
             std::pair{"prod(0;inf;0^n)", "undefined"},
             std::pair{"prod(1;inf;0/(n-100000))", "undefined"},
             std::pair{"prod(1.5;inf;1)", "dimensionless integers"},
             std::pair{"prod(1[m];inf;1)", "dimensionless integers"},
             std::pair{"prod(inf;1;1)", "invalid infinite product bounds"},
             std::pair{"prod(inf;inf;1)", "invalid infinite product bounds"},
             std::pair{"prod(1;-inf;1)", "invalid infinite product bounds"},
             std::pair{"prod(1;inf;1+sin(n)/n^2)", "could not establish convergence"},
         }) {
        const QString expression = QString::fromUtf8(source);
        const Quantity result = evaluate(expression);
        check(result.isNan() && evaluator.error().contains(QLatin1String(error)),
              expression, DMath::format(result) + evaluator.error());
    }

    for (const int digits : {-1, 0, 6, 50, 56, 78}) {
        settings->resultPrecision = digits;
        for (const auto& [source, reference] : {
                 std::pair{"prod(1;inf;1+0.5^n)",
                           "2.3842310290313717241498992886783972387716195165084334576921015079891812930360"},
                 std::pair{"prod(1;inf;1+i/2^n)",
                           "0.6698396443906053106097247980841963103478692616364475388418019528240072319155"
                           "+0.9524833461358507132196416096296630306733928253217478391426691086005336012392*i"},
                 std::pair{"prod(2;inf;1+(-1)^n/n)", "1"},
                 std::pair{"prod(1;inf;1+1e-100/2^n)", "1"},
                 std::pair{"prod(1;inf;1+1/n^3)", "cosh(pi*sqrt(3)/2)/pi"},
                 std::pair{"prod(1;inf;1+cos(n)/2^n)",
                           "0.9823359953749805374482744004805885156959765596300498688730165441175556401062"},
             }) {
            const QString expression = QString::fromUtf8(source);
            const Quantity value = evaluate(expression);
            const QString error = evaluator.error();
            const Quantity expected = evaluate(QString::fromUtf8(reference));
            const int comparisonDigits = digits < 0 ? 25 : qMin(digits, 50);
            const HNumber tolerance = HMath::raise(HNumber(10), -comparisonDigits);
            const CNumber difference = value.numericValue() - expected.numericValue();
            check(error.isEmpty() && value.isApproximate() && HMath::abs(difference.real) < tolerance
                      && HMath::abs(difference.imag) < tolerance,
                  expression, DMath::format(value, format) + error);
        }
    }

    const QString largeBound = QStringLiteral("prod(1000;inf;1+1/n^2)");
    const Quantity largeTail = evaluate(largeBound);
    // The logarithm lies between the integral bounds for 1/(n^2 + 1) and 1/n^2.
    check(evaluator.error().isEmpty() && largeTail.isApproximate() && largeTail > Quantity(HNumber("1.001"))
              && largeTail < Quantity(HNumber("1.00101")),
          largeBound, DMath::format(largeTail, format) + evaluator.error());

    // The first two factors approach opposite sides of the logarithm branch cut.
    const QString branch = QStringLiteral("prod(1;inf;1-10000/n^12+i*(2*n-3)/n^12)");
    const Quantity branchValue = evaluate(branch);
    const CNumber branchReference(HNumber("14132.336710652870533776484262841297"),
                                  HNumber("-0.89431307803428563927697054554666"));
    const CNumber branchDifference = branchValue.numericValue() - branchReference;
    check(evaluator.error().isEmpty() && branchValue.isApproximate()
              && HMath::abs(branchDifference.real) < HNumber("1e-25")
              && HMath::abs(branchDifference.imag) < HNumber("1e-25"),
          branch, DMath::format(branchValue, format) + evaluator.error());

    for (const char mode : {'r', 'd', 'g', 't'}) {
        settings->angleUnit = mode;
        evaluator.initializeAngleUnits();
        const QString expression = QStringLiteral("prod(1;inf;1-2/n^2)");
        const Quantity value = evaluate(expression);
        const QString exact = value.exactExpression();
        const auto lines = ResultLineFormatUtils::formatResultLinesForDisplay(
            expression, evaluator.interpretedExpression(), value, false, true, &evaluator);
        const Quantity reused = evaluate(exact);
        check(!value.isNan() && !value.isApproximate() && lines.size() == 2 && exact.contains(QLatin1String("[rad]"))
                  && evaluator.error().isEmpty() && DMath::format(value, format) == DMath::format(reused, format),
              expression, exact + QStringLiteral(" | ") + lines.join(QStringLiteral(" | ")) + evaluator.error());
    }

    CHECK_EVAL("n=9", "9");
    CHECK_USERFUNC_SET("prodtail(a)=prod(1;inf;1+a/n^2)");
    CHECK_EVAL("prodtail(0)", "1");
    CHECK_EVAL("n", "9");
    CHECK_EVAL("inf=3", "3");
    CHECK_EVAL("prod(1;inf;n)", "6");
    settings->angleUnit = 'r';
    evaluator.initializeAngleUnits();
}

void test_infinite_summation()
{
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();
    const QScopedValueRollback<Evaluator*> useEvaluator(eval, &evaluator);
    const QScopedValueRollback<int> precision(Settings::instance()->resultPrecision, 56);

    const auto evaluate = [&](const QString& expression) {
        evaluator.setExpression(expression);
        return evaluator.evalNoAssign();
    };
    const auto check = [](bool passed, const QString& expression, const QString& details) {
        ++eval_total_tests;
        if (!passed) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << qPrintable(expression) << " returned " << qPrintable(details) << endl;
        }
    };
    const auto sum = [](const char* args) -> QString {
        return QString(UnicodeChars::Summation) + QString::fromUtf8(args);
    };
    const auto format = Format::Scientific() + Format::Precision(50);
    for (const auto& [args, formula, approximate] : {
             std::tuple{"(0; inf; 1/n!)", "e", true},
             std::tuple{"(1; inf; 1/n²)", "pi^2/6", true},
             std::tuple{"(0; inf; 1/2^n)", "2", false},
             std::tuple{"(1; inf; 1/n⁴)", "pi^4/90", true},
             std::tuple{"(1; inf; (−1)^(n+1)/n)", "ln(2)", true},
             std::tuple{"(−inf; 0; 2^n)", "2", false},
             std::tuple{"(−inf; inf; 1/2^abs(n))", "3", false},
             std::tuple{"(0; inf; exp(-1e-100*n))", "1e100", true},
             std::tuple{"(0; inf; exp(-1e-60*n))", "1e60", true},
             std::tuple{"(0; inf; exp(-1e-100*n)*exp(-2e-100*n))", "1e100/3", true},
             std::tuple{"(0; inf; 2^(-1e-100*n))", "1e100/ln(2)", true}
         }) {
        const QString expression = sum(args);
        const Quantity result = evaluate(expression);
        const QString error = evaluator.error();
        const Quantity expected = evaluate(QString::fromLatin1(formula));
        const bool matches = approximate
            ? DMath::format(result, format) == DMath::format(expected, format)
            : result == expected;
        check(error.isEmpty() && evaluator.error().isEmpty() && result.isReal() && expected.isReal()
                  && !result.isNan() && !expected.isNan() && matches && result.isApproximate() == approximate,
              expression, DMath::format(result, format) + QStringLiteral(" (%1 expected) ").arg(
                  DMath::format(expected, format)) + error);
    }

    const QString infinity(UnicodeChars::Infinity);
    for (const auto& [args, negative] : {
             std::pair{"(1; inf; 1/n)", false},
             std::pair{"(1; inf; -1/n)", true},
             std::pair{"(1; inf; 1/n + 1/n^2)", false},
             std::pair{"(-inf; inf; 1/(abs(n)+1))", false},
             std::pair{"(1; inf; exp(1e-100*n)/n²)", false},
             std::pair{"(0; inf; exp(1e-100*n²)/n!)", false}
         }) {
        const QString expression = sum(args);
        const Quantity result = evaluate(expression);
        check(evaluator.error().isEmpty() && result.isInfinite() && !result.isApproximate()
                  && result.symbolicExpression() == (negative ? MathDsl::SubOpAl1 + infinity : infinity),
              expression, DMath::format(result) + evaluator.error());
    }
    for (const auto& [args, error] : {
             std::pair{"(0; inf; (−1)^n)", "divergent series"},
             std::pair{"(0; inf; exp(-1e-100*n²))", "within the calculation limits"},
             std::pair{"(0; inf; exp(-1e-100*n)*exp(3*n)*exp(-3*n))", "could not establish convergence"}
         }) {
        const QString expression = sum(args);
        const Quantity result = evaluate(expression);
        check(result.isNan() && evaluator.error().contains(QLatin1String(error)),
              expression, DMath::format(result) + evaluator.error());
    }

    // A sum shows its exact form at any precision, ahead of a rounded numeric result.
    for (const int resultPrecision : {56, -1, 6}) {
        const QScopedValueRollback<int> displayPrecision(Settings::instance()->resultPrecision,
                                                         resultPrecision);
        const auto resultLines = [&](const QString& expression) {
            const Quantity value = evaluate(expression);
            return std::pair{value, ResultLineFormatUtils::formatResultLinesForDisplay(
                expression, evaluator.interpretedExpression(), value, false, true, &evaluator)};
        };
        for (const auto& [expression, exactForm] : {
                 std::pair{"sum(0; inf; 1/n!)", "e"},
                 std::pair{"sum(1; inf; 1/n²)", "π² / 6"},
                 std::pair{"sum(1; inf; 1/n⁴)", "π⁴ / 90"},
                 std::pair{"sum(1; inf; 1/n⁶)", "π⁶ / 945"},
                 std::pair{"sum(1; inf; (-1)^(n+1)/n)", "ln(2)"},
                 std::pair{"sum(0; inf; (-1)^n/(2*n+1))", "π / 4"},
                 std::pair{"sum(0; inf; 1/3^n)", "3 / 2"},
                 std::pair{"sum(1; 10; 1/n)", "7381 / 2520"},
                 std::pair{"sum(0; inf; (-1)^n/n!)", "1 / e"},
                 std::pair{"sum(0; inf; (-1)^n/(2*n+1)^3)", "π³ / 32"},
                 std::pair{"sum(-inf; inf; 1/(n+0.5)^2)", "π²"},
                 std::pair{"2*∑(1; inf; 1/n^2)", "π² / 3"},
                 std::pair{"sum(1; inf; 3/(2^n*n))", "3 · ln(2)"},
                 std::pair{"sum(1; 3; n)/7", "6 / 7"},
             }) {
            const auto [value, lines] = resultLines(QString::fromUtf8(expression));
            const QString expected = ResultLineFormatUtils::resultLinePrefix(
                value.isApproximate() ? MathDsl::Approximate : MathDsl::Equals) + QString::fromUtf8(exactForm);
            const bool mixed = !value.isApproximate()
                && std::any_of(lines.cbegin(), lines.cend(), [](const QString& line) {
                    return line.startsWith(MathDsl::Approximate);
                });
            check(evaluator.error().isEmpty() && lines.size() == 2
                      && lines.at(mixed ? 0 : 1).simplified() == expected.simplified(),
                  QString::fromUtf8(expression), lines.join(QStringLiteral(" | ")) + evaluator.error());
        }

        // No closed form, or the numeric result is already exact.
        for (const char* expression : {
                 "sum(-inf; inf; exp(-n^2))",
                 "sum(1; inf; 1/n^3)",
                 "sum(0; inf; (-1)^n/(2*n+1)^2)",
                 "sum(1; inf; 1/n^2) + 1/10^20",
                 "sum(0; inf; 1/2^n)",
                 "sum(1; 5; n)",
                 // Sums of list elements show no exact form.
                 "sum({1/2; 1/3})",
             }) {
            const auto [value, lines] = resultLines(QString::fromUtf8(expression));
            check(evaluator.error().isEmpty() && lines.size() == 1,
                  QString::fromUtf8(expression), lines.join(QStringLiteral(" | ")) + evaluator.error());
        }
    }
}

void test_function_logic()
{
    CHECK_EVAL_FAIL("and(1)");
    CHECK_EVAL_FAIL("or(2)");
    CHECK_EVAL_FAIL("xor(3)");
    CHECK_EVAL_FAIL("popcount()");
    CHECK_EVAL_FAIL("popcount(1;2)");
    CHECK_EVAL_FAIL("popcount(1[metre])");
    CHECK_EVAL_FAIL("popcount(2^300)");

    CHECK_EVAL("and(0;0)", "0");
    CHECK_EVAL("and(0;1)", "0");
    CHECK_EVAL("and(1;0)", "0");
    CHECK_EVAL("and(1;1)", "1");

    CHECK_EVAL("or(0;0)", "0");
    CHECK_EVAL("or(0;1)", "1");
    CHECK_EVAL("or(1;0)", "1");
    CHECK_EVAL("or(1;1)", "1");

    CHECK_EVAL("xor(0;0)", "0");
    CHECK_EVAL("xor(0;1)", "1");
    CHECK_EVAL("xor(1;0)", "1");
    CHECK_EVAL("xor(1;1)", "0");

    CHECK_EVAL("popcount(0)", "0");
    CHECK_EVAL("popcount(1)", "1");
    CHECK_EVAL("popcount(2^254)", "1");
    CHECK_EVAL("popcount(2^255-1)", "255");
    CHECK_EVAL("popcount(-2^255)", "1");
    CHECK_EVAL("popcount(15)", "4");
    CHECK_EVAL("popcount(0xF0F0)", "8");
    CHECK_EVAL("popcount(3.9)", "2");
    CHECK_EVAL("popcount(-3.9)", "255");
    CHECK_EVAL("popcount(0.9)", "0");
    CHECK_EVAL("popcount(-0.9)", "256");
    CHECK_EVAL("popcount(-1)", "256");
    CHECK_EVAL("popcount(and(0x123456789ABCDEF0; not(0x123456789ABCDEF0)))", "0");
    CHECK_EVAL("popcount(or(0x123456789ABCDEF0; not(0x123456789ABCDEF0)))", "256");
    CHECK_EVAL("popcount(123456789) + popcount(not(123456789))", "256");
    CHECK_EVAL("popcount(-123456789) + popcount(not(-123456789))", "256");
}

void test_function_discrete()
{
    CHECK_EVAL("idiv(10;3)", "3");
    CHECK_EVAL("idiv(-10;3)", "-3");
    CHECK_EVAL("idiv(10;-3)", "-3");
    CHECK_EVAL("idiv(-10;-3)", "3");

    CHECK_EVAL("mod(10;3)", "1");
    CHECK_EVAL("mod(-10;3)", "-1");
    CHECK_EVAL("mod(10;-3)", "1");
    CHECK_EVAL("mod(-10;-3)", "-1");

    CHECK_EVAL("emod(10;3)", "1");
    CHECK_EVAL("emod(-10;3)", "2");
    CHECK_EVAL("emod(10;-3)", "-2");
    CHECK_EVAL("emod(-10;-3)", "-1");
    CHECK_EVAL("emod(-1;360)", "359");
    CHECK_EVAL("emod(360;360)", "0");
    CHECK_EVAL("emod(361;360)", "1");
    CHECK_EVAL("emod(-360;360)", "0");
    CHECK_EVAL("emod(-361;360)", "359");
    CHECK_EVAL("emod(721;360)", "1");
    CHECK_EVAL("emod(-721;360)", "359");
    CHECK_EVAL("emod(0;360)", "0");
    CHECK_EVAL("emod(180;360)", "180");
    CHECK_EVAL("emod(-180;360)", "180");
    CHECK_EVAL("emod(1;-360)", "-359");
    CHECK_EVAL("emod(359;-360)", "-1");
    CHECK_EVAL("emod(360;-360)", "0");
    CHECK_EVAL("emod(-1;-360)", "-1");
    CHECK_EVAL("emod(-361;-360)", "-1");
    CHECK_EVAL("emod(2.5;2)", "0.5");
    CHECK_EVAL("emod(-2.5;2)", "1.5");

    CHECK_EVAL("powmod(2;10;7)", "2");
    CHECK_EVAL("powmod(3;233;353)", "248");
    CHECK_EVAL("powmod(-3;233;353)", "105");
    CHECK_EVAL("powmod(123456789;0;97)", "1");
    CHECK_EVAL("powmod(123456789;1234567;1)", "0");
    CHECK_EVAL("powmod(123456789;1234567;-97)", "-80");
    CHECK_EVAL_FAIL("powmod(2;-1;5)");
    CHECK_EVAL_FAIL("powmod(2;3.5;5)");
    CHECK_EVAL_FAIL("powmod(2.5;3;5)");

    CHECK_EVAL("gcd(12;18)", "6");
    CHECK_EVAL("gcd(36;56;210)", "2");
    CHECK_EVAL("gcd(28;120;126)", "2");
    CHECK_EVAL("lcm(12;18)", "36");
    CHECK_EVAL("lcm(36;56;210)", "2520");
    CHECK_EVAL("lcm(0;5)", "0");
    CHECK_EVAL("lcm(-9;27)", "27");
    CHECK_EVAL("round(5.5e-10;2)", "0");
    CHECK_EVAL("round(5.5*10^-10;2)", "0");
    CHECK_EVAL("round(0.00000000055;2)", "0");

    // Examples from the manual.
    CHECK_EVAL("round(0.5)", "1");
    CHECK_EVAL("round(-0.5)", "-1");
    CHECK_EVAL("round(1.5)", "2");
    CHECK_EVAL("round(12.345; 2)", "12.35");
    CHECK_EVAL("round(12345; -2)", "12300");
    CHECK_EVAL("roundeven(0.5)", "0");
    CHECK_EVAL("roundeven(1.5)", "2");
    CHECK_EVAL("roundeven(2.5)", "2");
    CHECK_EVAL("roundeven(12.345; 2)", "12.34");

    // A negative precision rounds to tens, hundreds and so on.
    CHECK_EVAL("round(-12.345; 2)", "-12.35");
    CHECK_EVAL("round(12345; -1)", "12350");
    CHECK_EVAL("round(-12345; -1)", "-12350");
    CHECK_EVAL("round(12355; -1)", "12360");
    CHECK_EVAL("round(-12355; -1)", "-12360");
    CHECK_EVAL("round(12349.9; -2)", "12300");
    CHECK_EVAL("round(12350; -2)", "12400");
    CHECK_EVAL("round(49; -2)", "0");
    CHECK_EVAL("round(50; -2)", "100");
    CHECK_EVAL("round(-50; -2)", "-100");
    CHECK_EVAL("round(12345; 0)", "12345");
    CHECK_EVAL("round(12345; -3)", "12000");
    CHECK_EVAL("round(12345; -4)", "10000");
    CHECK_EVAL("round(12345; −1)", "12350");
    CHECK_EVAL("round(12345; -5)", "0");
    CHECK_EVAL("round(50000; -5)", "100000");
    CHECK_EVAL("round(155[m]; -1)", "160 metre");
    CHECK_EVAL("roundeven(12345; -1)", "12340");
    CHECK_EVAL("roundeven(12355; -1)", "12360");
    CHECK_EVAL("roundeven(12345; -2)", "12300");
    CHECK_EVAL("trunc(12399; -2)", "12300");
    CHECK_EVAL("trunc(-12399; -2)", "-12300");

    // Precisions far beyond the exponent range keep or clear every digit.
    CHECK_EVAL("round(12345; -1000000000)", "0");
    CHECK_EVAL("round(12345; -1e20)", "0");
    CHECK_EVAL("roundeven(12345; -1e20)", "0");
    CHECK_EVAL("trunc(12345; -1e20)", "0");
    CHECK_EVAL("round(1.5; 1000000000)", "1.5");
    CHECK_EVAL("round(1.5; 1e20)", "1.5");
    CHECK_EVAL("roundeven(1.5; 1e20)", "1.5");

    CHECK_EVAL("ncr(-3;-1)", "0");
    CHECK_EVAL("ncr(-3;0)", "1");
    CHECK_EVAL("ncr(-3;1)", "-3");
    CHECK_EVAL("ncr(-3;2)", "6");
    CHECK_EVAL("ncr(-3;3)", "-10");
    CHECK_EVAL("ncr(-3;4)", "15");
    CHECK_EVAL("ncr(-3;5)", "-21");
    CHECK_EVAL("ncr(-2;-1)", "0");
    CHECK_EVAL("ncr(-2;0)", "1");
    CHECK_EVAL("ncr(-2;1)", "-2");
    CHECK_EVAL("ncr(-2;2)", "3");
    CHECK_EVAL("ncr(-2;3)", "-4");
    CHECK_EVAL("ncr(-2;4)", "5");
    CHECK_EVAL("ncr(-2;5)", "-6");

    CHECK_EVAL("ncr(-1;-1)", "0");
    CHECK_EVAL("ncr(-1;0)", "1");
    CHECK_EVAL("ncr(-1;1)", "-1");
    CHECK_EVAL("ncr(-1;2)", "1");
    CHECK_EVAL("ncr(-1;3)", "-1");
    CHECK_EVAL("ncr(-1;4)", "1");
    CHECK_EVAL("ncr(-1;5)", "-1");

    CHECK_EVAL("ncr(0;-1)", "0");
    CHECK_EVAL("ncr(0;0)", "1");
    CHECK_EVAL("ncr(0;1)", "0");

    CHECK_EVAL("ncr(1;-1)", "0");
    CHECK_EVAL("ncr(1;0)", "1");
    CHECK_EVAL("ncr(1;1)", "1");
    CHECK_EVAL("ncr(1;2)", "0");

    CHECK_EVAL("ncr(2;-1)", "0");
    CHECK_EVAL("ncr(2;0)", "1");
    CHECK_EVAL("ncr(2;1)", "2");
    CHECK_EVAL("ncr(2;2)", "1");
    CHECK_EVAL("ncr(2;3)", "0");

    CHECK_EVAL("ncr(3;-1)", "0");
    CHECK_EVAL("ncr(3;0)", "1");
    CHECK_EVAL("ncr(3;1)", "3");
    CHECK_EVAL("ncr(3;2)", "3");
    CHECK_EVAL("ncr(3;3)", "1");
    CHECK_EVAL("ncr(3;4)", "0");

    CHECK_EVAL("ncr(4;-1)", "0");
    CHECK_EVAL("ncr(4;0)", "1");
    CHECK_EVAL("ncr(4;1)", "4");
    CHECK_EVAL("ncr(4;2)", "6");
    CHECK_EVAL("ncr(4;3)", "4");
    CHECK_EVAL("ncr(4;4)", "1");
    CHECK_EVAL("ncr(4;5)", "0");
}

void test_function_simplified()
{
    /* Tests for standard functions */
    CHECK_EVAL("abs 123", "123");
    CHECK_EVAL("abs -123", "123");       /* (issue #600) */
    CHECK_EVAL("10 + abs 123", "133");
    CHECK_EVAL("10 + abs -123", "133");  /* (issue #600) */
    CHECK_EVAL("abs 123 + 10", "133");
    CHECK_EVAL("abs -123 + 10", "133");  /* (issue #600) */
    CHECK_EVAL("10 * abs 123", "1230");
    CHECK_EVAL("abs 123 * 10", "1230");
    /* Postfix factorial in user function bodies. Complex mode is the app
       default and the case that used to reject the definition. */
    {
        Settings* settings = Settings::instance();
        const bool oldComplexNumbers = settings->complexNumbers;
        const bool oldComplexMode = DMath::complexMode;
        for (const bool complexNumbers : {false, true}) {
            settings->complexNumbers = complexNumbers;
            DMath::complexMode = complexNumbers;
            CHECK_USERFUNC_SET("fact1(n) = n!");
            CHECK_EVAL("fact1(5)", "120");
            CHECK_USERFUNC_SET("fact2(n) = n! / 2");
            CHECK_EVAL("fact2(6)", "360");
            CHECK_USERFUNC_SET("fact3(x) = 2*x!");
            CHECK_EVAL("fact3(3)", "12");
        }
        settings->complexNumbers = oldComplexNumbers;
        DMath::complexMode = oldComplexMode;
    }
    /* Tests for user functions (issue #600, cf. discussion) */
    CHECK_USERFUNC_SET("func2(x) = abs(x)");
    CHECK_EVAL("func2 123", "123");
    CHECK_EVAL("func2 -123", "123");
    CHECK_EVAL("10 + func2 123", "133");
    CHECK_EVAL("10 + func2 -123", "133");
    CHECK_EVAL("func2 123 + 10", "133");
    CHECK_EVAL("func2 -123 + 10", "133");
    CHECK_EVAL("10 * func2 123", "1230");
    CHECK_EVAL("func2 123 * 10", "1230");
    CHECK_USERFUNC_SET("f(x) = 5[metre] + x"); /* (issue #656)  */
    CHECK_EVAL("f(2[metre])", "7 metre");      /* (issue #656)  */
    CHECK_EVAL_FAIL("f(2)");                  /* (issue #656)  */
    /* Tests for priority management (issue #451) */
    CHECK_EVAL("log10 10^2", "2");
    CHECK_EVAL("frac 3!",  "0");
    CHECK_EVAL("-log10 10", "-1");
    CHECK_EVAL("2*-log10 10", "-2");
    CHECK_EVAL("--log10 10", "1");
    CHECK_EVAL("-ln 10", "-2.30258509299404568402");
    CHECK_EVAL("-log2 8", "-3");
    CHECK_EVAL("-sin 1", "-0.84147098480789650665");
    CHECK_EVAL("-cos pi", "1");
    CHECK_EVAL("-tan 1", "-1.55740772465490223051");
    CHECK_EVAL("-arcsin 1", "-1.57079632679489661923");
    CHECK_EVAL("-arccos 0", "-1.57079632679489661923");
    CHECK_EVAL("-arctan 1", "-0.78539816339744830962");
    CHECK_EVAL("2*-sin 1", "-1.68294196961579301331");
    CHECK_EVAL("--sin 1", "0.84147098480789650665");
    CHECK_EVAL("10 + -cos pi", "11");
}

void test_auto_fix_parentheses()
{
    CHECK_AUTOFIX("sin(1)", "sin(1)");
    CHECK_AUTOFIX("sin(1", "sin(1)");

    CHECK_AUTOFIX("x+(8-2", "x+(8-2)");
    CHECK_AUTOFIX("x+(8-2)", "x+(8-2)");

    CHECK_AUTOFIX("x+(8-(2*1", "x+(8-(2*1))");
    CHECK_AUTOFIX("x+(8-(2*1)", "x+(8-(2*1))");
    CHECK_AUTOFIX("x+(8-(2*1))", "x+(8-(2*1))");
    CHECK_AUTOFIX("{1; 2", "{1; 2}");
    CHECK_AUTOFIX("2 * {1; 2", "2 * {1; 2}");
    CHECK_EVAL(eval->autoFix(QStringLiteral("{1; 2")), "{1; 2}");

    CHECK_AUTOFIX("x + sin (pi", "x + sin (pi)");

    CHECK_AUTOFIX("2[m3", "2[m3]");
    CHECK_AUTOFIX("3([m])", "3[m]");
    CHECK_AUTOFIX("3(([[[m]]]))", "3[[[m]]]");
    CHECK_AUTOFIX("3(((([[[m]]])))", "3[[[m]]]");
    CHECK_AUTOFIX("3(((((((([[([m])]]))))", "3[[[m]]]");
    CHECK_AUTOFIX("4[L] -> [dL", "4[L] -> [dL]");
    CHECK_AUTOFIX("3[[m]]", "3[[m]]");
    CHECK_AUTOFIX("3[[m]", "3[[m]]");
    CHECK_AUTOFIX("3[[m", "3[[m]]");
}

void test_auto_fix_ans()
{
    CHECK_AUTOFIX("sin", "sin(ans)");
    CHECK_AUTOFIX("cos", "cos(ans)");
    CHECK_AUTOFIX("tan", "tan(ans)");
    CHECK_AUTOFIX("abs", "abs(ans)");
    CHECK_AUTOFIX("exp", "exp(ans)");
    CHECK_AUTOFIX("log10", "log10(ans)");
    CHECK_AUTOFIX("sqrt", "√(ans)");
    CHECK_AUTOFIX("cbrt", "cbrt(ans)");
    CHECK_AUTOFIX("∛", "cbrt(ans)");
}

void test_auto_fix_trailing_equal()
{
    CHECK_AUTOFIX("1+2=", "1+2");
    CHECK_AUTOFIX("1==", "1");
    CHECK_AUTOFIX("1/3====", "1/3");
    CHECK_AUTOFIX("sin(x+y)=", "sin(x+y)");
    CHECK_AUTOFIX("1+2+", "1+2");
    CHECK_AUTOFIX("1++++", "1");
    CHECK_AUTOFIX("2**", "2");
    CHECK_AUTOFIX("3/", "3");
    CHECK_AUTOFIX("5+cos pi (", "5+cos pi");
    CHECK_AUTOFIX("123 + average(2;3;4;", "123 + average(2;3;4)");

    ++eval_total_tests;
    const QString fixedTrailingPlus = eval->autoFix(QString::fromUtf8("1+2+"));
    eval->setExpression(fixedTrailingPlus);
    const Quantity trailingPlusResult = eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\tautofix trailing plus eval\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl
             << "\tAutoFix: " << fixedTrailingPlus.toUtf8().constData() << endl;
    } else {
        QString formatted = DMath::format(trailingPlusResult, Format::Fixed());
        formatted.replace(QString::fromUtf8("−"), "-");
        if (formatted != QStringLiteral("3")) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\tautofix trailing plus eval\t[NEW]" << endl
                 << "\tResult   : " << formatted.toLatin1().constData() << endl
                 << "\tExpected : 3" << endl
                 << "\tAutoFix  : " << fixedTrailingPlus.toUtf8().constData() << endl;
        }
    }

    ++eval_total_tests;
    const QString fixedTrailingFunctionSep =
        eval->autoFix(QString::fromUtf8("123 + average(2;3;4;"));
    eval->setExpression(fixedTrailingFunctionSep);
    const Quantity trailingFunctionSepResult = eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\tautofix trailing function separator eval\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl
             << "\tAutoFix: " << fixedTrailingFunctionSep.toUtf8().constData() << endl;
    } else {
        QString formatted = DMath::format(trailingFunctionSepResult, Format::Fixed());
        formatted.replace(QString::fromUtf8("−"), "-");
        if (formatted != QStringLiteral("126")) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\tautofix trailing function separator eval\t[NEW]" << endl
                 << "\tResult   : " << formatted.toLatin1().constData() << endl
                 << "\tExpected : 126" << endl
                 << "\tAutoFix  : " << fixedTrailingFunctionSep.toUtf8().constData() << endl;
        }
    }
}

void test_auto_fix_untouch()
{
    CHECK_AUTOFIX("sin(x)", "sin(x)");
    CHECK_AUTOFIX("sin((x/y))", "sin((x/y))");
    CHECK_AUTOFIX("ans", "ans");
    CHECK_AUTOFIX("sin(ans)", "sin(ans)");
    CHECK_AUTOFIX("tan(ans)", "tan(ans)");
    CHECK_AUTOFIX("x=1.2", "x=1.2");
    CHECK_AUTOFIX("1/sin pi", "1/sin pi");
}

void test_auto_fix_powers()
{
    CHECK_AUTOFIX("3¹", "3^1");
    CHECK_AUTOFIX("3⁻¹", "3^(-1)");
    CHECK_AUTOFIX("3¹²³⁴⁵⁶⁷⁸⁹", "3^123456789");
    CHECK_AUTOFIX("3²⁰", "3^20");
    CHECK_AUTOFIX("cos²(pi)", "cos(pi)^2");
    CHECK_AUTOFIX("cos² (pi)", "cos(pi)^2");
    CHECK_AUTOFIX("cos^2(pi)", "cos(pi)^2");
    CHECK_AUTOFIX("cos^(-1)(pi)", "cos(pi)^(-1)");
    CHECK_AUTOFIX("2cos^3(pi)", "2cos(pi)^3");
    CHECK_AUTOFIX("7 + 3²⁰ * 4", "7 + 3^20 * 4");
    CHECK_AUTOFIX("2×pi", "2·pi");
    CHECK_AUTOFIX("2×a", "2·a");
    CHECK_AUTOFIX("4·5", "4·5");
    CHECK_AUTOFIX("2   ×    pi   pi", "2·pi·pi");
    CHECK_AUTOFIX("2          ×pi×  pi", "2·pi·pi");
    CHECK_AUTOFIX("Ω+μ", "Ω+µ");
    CHECK_AUTOFIX("uV+uA", "uV+uA");
    CHECK_AUTOFIX("2×sin(33×3×sin(23)×cos(−pi))×sin(23234)×23⧸2−sin(−12) − 12−12",
                  "2·sin(33×3·sin(23)·cos(−pi))·sin(23234)·23⧸2−sin(−12) − 12−12");
    CHECK_AUTOFIX("2          ×pi×  pi + 2^12.000−2",
                  "2·pi·pi + 2^12.000−2");
    CHECK_AUTOFIX("4/2[s]", "4/2·[s]");
    // A unit after the exponent or the digits of a number keeps its space.
    // Other names still get a dot.
    CHECK_AUTOFIX("1e3 m", "1e3 m");
    CHECK_AUTOFIX("1E3   km", "1E3   km");
    CHECK_AUTOFIX("si(1e300 mi)", "si(1e300 mi)");
    CHECK_AUTOFIX("0x1F m", "0x1F m");
    CHECK_AUTOFIX("0xab cd m", "0xab cd m");
    CHECK_AUTOFIX("1e3 kg m", "1e3 kg·m");
    CHECK_AUTOFIX("1e3 pi", "1e3·pi");
    CHECK_AUTOFIX("1[metre] in [metre]", "1[metre] in [metre]");
    CHECK_AUTOFIX("1[metre] IN [metre]", "1[metre] IN [metre]");
    CHECK_AUTOFIX("sqrt(16)+cbrt(27)", "√(16)+cbrt(27)");
    CHECK_AUTOFIX("√(16)+∛(27)", "√(16)+cbrt(27)");
    CHECK_AUTOFIX("asqrt(16)+cbrtfoo(27)", "asqrt(16)+cbrtfoo(27)");
    CHECK_AUTOFIX("prod({2;3})+sum(1;2;n)+prods+summary", "∏({2;3})+∑(1;2;n)+prods+summary");
    CHECK_AUTOFIX("2 + 3^() + 4", "2 + 3 + 4");
    CHECK_AUTOFIX("2 + 3 ^ (   ) + 4", "2 + 3  + 4");

    ++eval_total_tests;
    eval->setExpression(eval->autoFix(QStringLiteral("4/2[s]")));
    const Quantity autoFixedValueUnitDivisionResult = eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tautofix value-unit denominator grouping eval\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        const QString formatted = DMath::format(autoFixedValueUnitDivisionResult, Format::Fixed());
        if (formatted != QStringLiteral("2 second")) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tautofix value-unit denominator grouping eval\t[NEW]" << endl
                 << "\tResult   : " << formatted.toUtf8().constData() << endl
                 << "\tExpected : 2 second" << endl;
        }
    }

    ++eval_total_tests;
    const QString fixedNoOpPower = eval->autoFix(QString::fromUtf8("2 + 3^() + 4"));
    eval->setExpression(fixedNoOpPower);
    const Quantity fixedNoOpPowerResult = eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\tautofix empty parenthesized power eval\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl
             << "\tAutoFix: " << fixedNoOpPower.toUtf8().constData() << endl;
    } else {
        QString formatted = DMath::format(fixedNoOpPowerResult, Format::Fixed());
        formatted.replace(QString::fromUtf8("−"), "-");
        if (formatted != QStringLiteral("9")) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\tautofix empty parenthesized power eval\t[NEW]" << endl
                 << "\tResult   : " << formatted.toLatin1().constData() << endl
                 << "\tExpected : 9" << endl
                 << "\tAutoFix  : " << fixedNoOpPower.toUtf8().constData() << endl;
        }
    }

    // Selection text copied from result display may contain medium spaces and
    // paragraph separators; auto-fix should still produce a valid expression.
    ++eval_total_tests;
    const QString selectionText = QString::fromUtf8(
        "−1 · (2²) · 69\u2029− 39 × 2⁵ − 828 · (2²) + 39");
    const QString fixedSelectionText = eval->autoFix(selectionText);
    eval->setExpression(fixedSelectionText);
    Quantity selectionResult = eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\tautofix display selection text eval\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl
             << "\tAutoFix: " << fixedSelectionText.toUtf8().constData() << endl;
    } else {
        QString formatted = DMath::format(selectionResult, Format::Fixed());
        formatted.replace(QString::fromUtf8("−"), "-");
        if (formatted != QStringLiteral("-4797")) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\tautofix display selection text eval\t[NEW]" << endl
                 << "\tResult   : " << formatted.toLatin1().constData() << endl
                 << "\tExpected : -4797" << endl
                 << "\tAutoFix  : " << fixedSelectionText.toUtf8().constData() << endl;
        }
    }

    ++eval_total_tests;
    const QString fixedFunctionPowerSelection =
        eval->autoFix(QString::fromUtf8("1+cos²(pi)"));
    eval->setExpression(fixedFunctionPowerSelection);
    const Quantity fixedFunctionPowerResult = eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\tautofix function superscript eval\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl
             << "\tAutoFix: " << fixedFunctionPowerSelection.toUtf8().constData() << endl;
    } else {
        QString formatted = DMath::format(fixedFunctionPowerResult, Format::Fixed());
        formatted.replace(QString::fromUtf8("−"), "-");
        if (formatted != QStringLiteral("2")) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\tautofix function superscript eval\t[NEW]" << endl
                 << "\tResult   : " << formatted.toUtf8().constData() << endl
                 << "\tExpected : 2" << endl
                 << "\tAutoFix  : " << fixedFunctionPowerSelection.toUtf8().constData() << endl;
        }
    }

    ++eval_total_tests;
    const QString fixedImplicitMulFunctionPower =
        eval->autoFix(QString::fromUtf8("2cos³(pi)"));
    eval->setExpression(fixedImplicitMulFunctionPower);
    const Quantity fixedImplicitMulFunctionPowerResult = eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\tautofix implicit mul function superscript eval\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl
             << "\tAutoFix: " << fixedImplicitMulFunctionPower.toUtf8().constData() << endl;
    } else {
        QString formatted = DMath::format(fixedImplicitMulFunctionPowerResult, Format::Fixed());
        formatted.replace(QString::fromUtf8("−"), "-");
        if (formatted != QStringLiteral("-2")) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\tautofix implicit mul function superscript eval\t[NEW]" << endl
                 << "\tResult   : " << formatted.toUtf8().constData() << endl
                 << "\tExpected : -2" << endl
                 << "\tAutoFix  : " << fixedImplicitMulFunctionPower.toUtf8().constData() << endl;
        }
    }

    ++eval_total_tests;
    const QString fixedImplicitMulFunctionPower2 =
        eval->autoFix(QString::fromUtf8("2cos²(pi)"));
    eval->setExpression(fixedImplicitMulFunctionPower2);
    const Quantity fixedImplicitMulFunctionPowerResult2 = eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\tautofix implicit mul function superscript eval 2\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl
             << "\tAutoFix: " << fixedImplicitMulFunctionPower2.toUtf8().constData() << endl;
    } else {
        QString formatted = DMath::format(fixedImplicitMulFunctionPowerResult2, Format::Fixed());
        formatted.replace(QString::fromUtf8("−"), "-");
        if (formatted != QStringLiteral("2")) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\tautofix implicit mul function superscript eval 2\t[NEW]" << endl
                 << "\tResult   : " << formatted.toUtf8().constData() << endl
                 << "\tExpected : 2" << endl
                 << "\tAutoFix  : " << fixedImplicitMulFunctionPower2.toUtf8().constData() << endl;
        }
    }

    ++eval_total_tests;
    const QString fixedCaretFunctionPower = eval->autoFix(QString::fromUtf8("2cos^3(pi)"));
    eval->setExpression(fixedCaretFunctionPower);
    const Quantity fixedCaretFunctionPowerResult = eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\tautofix caret function power eval\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl
             << "\tAutoFix: " << fixedCaretFunctionPower.toUtf8().constData() << endl;
    } else {
        QString formatted = DMath::format(fixedCaretFunctionPowerResult, Format::Fixed());
        formatted.replace(QString::fromUtf8("−"), "-");
        if (formatted != QStringLiteral("-2")) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\tautofix caret function power eval\t[NEW]" << endl
                 << "\tResult   : " << formatted.toUtf8().constData() << endl
                 << "\tExpected : -2" << endl
                 << "\tAutoFix  : " << fixedCaretFunctionPower.toUtf8().constData() << endl;
        }
    }
}

void test_auto_fix_hex_grouping()
{
    CHECK_AUTOFIX("0xffef ffff ffff ffff", "0xffef ffff ffff ffff");
    CHECK_AUTOFIX("ieee754_double_decode(0xffef ffff ffff ffff)",
                  "ieee754_double_decode(0xffef ffff ffff ffff)");
    CHECK_AUTOFIX("0XAB CD EF", "0XAB CD EF");
    CHECK_AUTOFIX("#AB CD EF", "#AB CD EF");
    CHECK_AUTOFIX("0x12AB CD34 EF56", "0x12AB CD34 EF56");
    CHECK_AUTOFIX("0xab cd + pi pi", "0xab cd + pi·pi");
    CHECK_AUTOFIX("0xab cd pi", "0xab cd·pi");
    CHECK_EVAL(eval->autoFix("0xab cd"), "43981");
    CHECK_EVAL(eval->autoFix("ieee754_double_decode(0xffef ffff ffff ffff) / ieee754_double_decode(0xffefffffffffffff)"), "1");
}

void test_auto_fix_shift_add_sub()
{
    CHECK_AUTOFIX("0x4f<<8+0x4c", "(0x4f << 8) + 0x4c");
    CHECK_AUTOFIX("0x4f >> 8 + 0x4c", "(0x4f >> 8) + 0x4c");
    CHECK_AUTOFIX("0x4f<<8-0x4c", "(0x4f << 8) - 0x4c");

    // Keep explicit RHS grouping untouched.
    CHECK_AUTOFIX("0x4f<<(8+0x4c)", "0x4f<<(8+0x4c)");
}

void test_comments()
{
    CHECK_EVAL("ncr(3;3) ? this is because foo",  "1");
    CHECK_EVAL("? this is a comment-only line", "NaN");
    CHECK_EVAL("   ? this is an indented comment-only line", "NaN");
    CHECK_EVAL("21", "21");
    CHECK_EVAL("? foo", "NaN");
    CHECK_EVAL("1+ans", "22");
}

void test_comments_do_not_change_result_formatting()
{
    Settings* settings = Settings::instance();
    const char oldAngleUnit = settings->angleUnit;
    const char oldResultFormat = settings->resultFormat;
    const bool oldSimplify = settings->simplifyResultExpressions;
    const bool oldMultipleResultLines = settings->multipleResultLinesEnabled;
    settings->resultFormat = 'g';
    settings->simplifyResultExpressions = true;

    Session session;
    Evaluator* evaluator = session.evaluator();
    const struct {
        const char* expression;
        const char* comment;
    } cases[] = {
        { "2", "\"" },
        { "2", "'" },
        { "2", u8"° ′ ″" },
        { "2", "[rad]" },
        { "2", "sin(pi)" },
        { "pi", "\"" },
        { "pi", "arctan(1) -> [rad]" },
        { u8"180°", u8"∠" },
        { u8"180°", "sin(pi)" },
        { u8"180° -> [rad]", "-> [degree]" },
        { "arctan(1)", "-> [degree]" },
        { "1:30", "-> [s]" },
        { "2[m]", "[rad] \"" },
        { "cos(pi)*cos(pi)", "? \" [rad] -> [degree]" },
        { "2", "([} = 1/0 ? \"" }
    };

    for (char angleUnit : {'r', 'd'}) {
        settings->angleUnit = angleUnit;
        evaluator->initializeBuiltInVariables();
        for (bool multipleLines : {false, true}) {
            settings->multipleResultLinesEnabled = multipleLines;
            for (const auto& tc : cases) {
                const QString expression = QString::fromUtf8(tc.expression);
                evaluator->setExpression(expression);
                const Quantity expectedValue = evaluator->evalUpdateAns();
                const QString expectedInterpreted = evaluator->interpretedExpression();
                const QStringList expectedLines = ResultLineFormatUtils::formatResultLinesForDisplay(
                    expression, expectedInterpreted, expectedValue, false, true, evaluator);
                const QStringList expectedResultOnly = ResultLineFormatUtils::formatResultLinesForDisplay(
                    expression, expectedInterpreted, expectedValue, false, true, evaluator, true);
                const QString expectedSimplified = ResultLineFormatUtils::simplifiedExpressionLineForDisplay(
                    expectedInterpreted, expression, true, evaluator);

                // Match compact comments too, since whitespace is optional before '?'.
                for (const QString& separator : {QStringLiteral("?"), QStringLiteral(" ? ")}) {
                    const QString commented = expression + separator + QString::fromUtf8(tc.comment);
                    evaluator->setExpression(evaluator->autoFix(commented));
                    const Quantity value = evaluator->evalUpdateAns();
                    const QString interpreted = evaluator->interpretedExpression();
                    const QStringList lines = ResultLineFormatUtils::formatResultLinesForDisplay(
                        commented, interpreted, value, true, true, evaluator);
                    const QStringList resultOnly = ResultLineFormatUtils::formatResultLinesForDisplay(
                        commented, interpreted, value, false, true, evaluator, true);
                    const QString simplified = ResultLineFormatUtils::simplifiedExpressionLineForDisplay(
                        interpreted, commented, true, evaluator);

                    ++eval_total_tests;
                    if (!evaluator->error().isEmpty()
                        || DMath::format(value, Format::Fixed()) != DMath::format(expectedValue, Format::Fixed())
                        || lines.mid(1) != expectedLines
                        || resultOnly != expectedResultOnly
                        || simplified != expectedSimplified
                        || !lines.first().endsWith(QString::fromUtf8(tc.comment))) {
                        ++eval_failed_tests;
                        ++eval_new_failed_tests;
                        cerr << __FILE__ << "[" << __LINE__ << "]\tcomments leave results unchanged\t[NEW]" << endl
                             << "\tExpression: " << commented.toUtf8().constData() << endl
                             << "\tError     : " << qPrintable(evaluator->error()) << endl
                             << "\tResult    : " << lines.join(QLatin1Char('\n')).toUtf8().constData() << endl
                             << "\tExpected  : " << expectedLines.join(QLatin1Char('\n')).toUtf8().constData() << endl;
                    }
                }
            }
        }
    }

    settings->angleUnit = oldAngleUnit;
    settings->resultFormat = oldResultFormat;
    settings->simplifyResultExpressions = oldSimplify;
    settings->multipleResultLinesEnabled = oldMultipleResultLines;
}

void test_comment_and_description_edge_cases()
{
    // Autofix should normalize spacing before comments while preserving comment text.
    CHECK_AUTOFIX("x=1?foo", "x=1 ? foo");
    CHECK_AUTOFIX("x=1    ?    foo bar", "x=1 ? foo bar");
    CHECK_AUTOFIX("1+2 ? foo ? bar", "1+2 ? foo ? bar");

    // Interpreted and display-interpreted output should preserve comment tails.
    CHECK_INTERPRETED("2×pi ? calc area", "2·pi ? calc area");
    CHECK_DISPLAY_INTERPRETED(
        "2*3?c",
        QStringLiteral("2") + space + QString(MathDsl::MulCrossOp)
            + space + QStringLiteral("3 ? c"));
    CHECK_INTERPRETED("1[metre] -> [cm]",
                      u8"1[metre]→cm");
    CHECK_INTERPRETED("1[metre] in [cm]",
                      u8"1[metre]→cm");
    CHECK_INTERPRETED(QString::fromUtf8("1° in [rad]"),
                      u8"1[degree]→rad");
    CHECK_INTERPRETED(QString::fromUtf8("1′ in [rad]"),
                      u8"1[arcminute]→rad");
    CHECK_INTERPRETED(QString::fromUtf8("1″ in [rad]"),
                      u8"1[arcsecond]→rad");
    const QString compactAngleConversionCases[][2] = {
        {QString::fromUtf8("1° in [rad]"), QString::fromUtf8("1° → [rad]")},
        {QString::fromUtf8("1′ in [rad]"), QString::fromUtf8("1′ → [rad]")},
        {QString::fromUtf8("1″ in [rad]"), QString::fromUtf8("1″ → [rad]")}
    };
    for (const auto& tc : compactAngleConversionCases) {
        eval->setExpression(tc[0]);
        eval->evalUpdateAns();
        ++eval_total_tests;
        const QString displayed = ResultLineFormatUtils::formattedExpressionLineForDisplay(
            tc[0], eval->interpretedExpression(), eval);
        if (displayed != tc[1]) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tcompact angle in-conversion display\t[NEW]" << endl
                 << "\tExpression: " << tc[0].toUtf8().constData() << endl
                 << "\tDisplayed : " << displayed.toUtf8().constData() << endl
                 << "\tExpected  : " << tc[1].toUtf8().constData() << endl;
        }
    }

    // Explicit empty description should be stored as empty.
    CHECK_EVAL("vardesc2 = 1 ? ", "1");
    CHECK_USERVAR_DESC("vardesc2", "");
    CHECK_USERFUNC_SET("funcdesc2(x) = x + 1 ? ");
    CHECK_USERFUNC_DESC("funcdesc2", "");

    // Description text should preserve punctuation and additional question marks.
    CHECK_EVAL("vardesc3 = 3 ? unit m/s ? approx", "3");
    CHECK_USERVAR_DESC("vardesc3", "unit m/s ? approx");
}

void test_user_functions()
{
    // Check user functions can be defined and used
    CHECK_USERFUNC_SET("func1(x;b) = x * b + 10");
    CHECK_USERFUNC_SET("gf(x) = cos x^-pi");
    CHECK_USERFUNC_INTERPRETED("gf", "cos(x^(-pi))");
    CHECK_EVAL("func1(2;5)", "20"); // = 2 * 5 + 10
    // Check some expected error conditions
    CHECK_EVAL_FAIL("func1()");
    CHECK_EVAL_FAIL("func1(2)");
    CHECK_EVAL_FAIL("func1(2;5;1)");

    // Check user functions can call other user functions
    CHECK_USERFUNC_SET("func2(x;b) = func1(x;b) - 10");
    CHECK_EVAL("func2(2;5)", "10"); // = (2 * 5 + 10) - 10

    // Check user functions can be redefined
    CHECK_USERFUNC_SET("func2(x;b) = 10 + func1(x;b)");
    CHECK_EVAL("func2(2;5)", "30"); // = 10 + (2 * 5 + 10)

    // Check user functions can refer to other user functions not defined
    CHECK_USERFUNC_SET("func2(x;b) = 10 * x + func3(x;b)");
    CHECK_EVAL_FAIL("func2(2;5)");
    CHECK_USERFUNC_SET("func3(x;b) = x - b");
    CHECK_EVAL("func2(2;5)", "17"); // = 10 * 2 + (2 - 5)

    // Check user functions can call builtin functions
    CHECK_USERFUNC_SET("func2(x;b) = sum({func1(x;b);5})");
    CHECK_EVAL("func2(2;5)", "25"); // = sum({2 * 5 + 10; 5})

    // Check recursive user functions are not allowed
    CHECK_USERFUNC_SET("func_r(x) = x * func_r(x)");
    CHECK_EVAL_FAIL("func_r(1)");
    CHECK_USERFUNC_SET("func_r1(x) = x * func_r2(x)");
    CHECK_USERFUNC_SET("func_r2(x) = x + func_r1(x)");
    CHECK_EVAL_FAIL("func_r1(1)");

    // Check user functions can refer to user variables
    CHECK_USERFUNC_SET("func1(x;b) = x * b - var1");
    CHECK_EVAL_FAIL("func1(2;5)");
    CHECK_EVAL("var1 = 5", "5");
    CHECK_EVAL("func1(2;5)", "5");  // = 2 * 5 - 5

    // Check conflicts between the names of user functions arguments and user variables
    CHECK_EVAL("arg1 = 10", "10");
    CHECK_USERFUNC_SET("func1(arg1;arg2) = arg1 * arg2");
    CHECK_EVAL("func1(2;5)", "10"); // = 2 * 5 (not 10 * 5)

    // Check user functions names can not mask builtin functions
    CHECK_USERFUNC_SET_FAIL("sum(x;b) = x * b");

    // Check user functions names can not mask user variables
    CHECK_EVAL("var1 = 5", "5");
    CHECK_USERFUNC_SET_FAIL("var1(x;b) = x * b");

    // Check user functions can take no argument
    CHECK_EVAL("func1() = 2 * 10", "20");
    // NOTE: we use CHECK_EVAL to define the function, because its result is known at definition
    //       time. CHECK_USERFUNC_SET expects NaN, which is what is returned when the function body
    //       contains at least one component whose value can not be known at definition time
    //       (e.g., reference to user function arguments or to user/builtin functions).
    CHECK_EVAL("func1()", "20");    // = 2 * 5

    // Check optional descriptions on user function definitions.
    CHECK_USERFUNC_SET("funcdesc(x) = x + 1 ? Calculate Foo");
    CHECK_USERFUNC_DESC("funcdesc", "Calculate Foo");
    CHECK_EVAL("funcdesc(2)", "3");
    CHECK_USERFUNC_SET(
        QStringLiteral("testshift(x)=1") + space + QStringLiteral("<<")
            + space + QStringLiteral("x+0"));
    CHECK_EVAL("testshift(8)", "256");

    // Check redefining a function without description clears it.
    CHECK_USERFUNC_SET("funcdesc(x) = x + 2");
    CHECK_USERFUNC_DESC("funcdesc", "");

    // Check optional descriptions on user variable definitions.
    CHECK_EVAL("vardesc = 7 ? Lucky seven", "7");
    CHECK_USERVAR_DESC("vardesc", "Lucky seven");
    CHECK_EVAL("vardesc", "7");

    // Check redefining a variable without description clears it.
    CHECK_EVAL("vardesc = 8", "8");
    CHECK_USERVAR_DESC("vardesc", "");
}

void test_user_function_conversions()
{
    CHECK_EVAL_SUCCESS("tocm(x) = x in [cm]");
    CHECK_EVAL("tocm(2 [m])", "200 cm");
    CHECK_EVAL_FAIL("tocm(2 [s])");
    CHECK_EVAL_FAIL("tocm(2)");

    CHECK_EVAL_SUCCESS("tomm(x) = tocm(x) -> [mm]");
    CHECK_EVAL("tomm(2 [m])", "2000 mm");
    CHECK_EVAL_SUCCESS("lengthcount(x) = (((x + 1 [m]) -> [cm]) / [m])!");
    CHECK_EVAL("lengthcount(2 [m])", "6");

    CHECK_USERFUNC_SET_FAIL("scaledlength(x) = 1 [m] in (x * [s])");
    CHECK_USERFUNC_SET_FAIL("scaledlength(x) = 1 [m] in (@x * [s])");

    CHECK_USERFUNC_SET_FAIL("badconversion(x) = x + (1 [s] in [cm])");
    CHECK_USERFUNC_SET_FAIL("badconversion(x) = x + ((1 [s] + 1 [m]) in [cm])");
    CHECK_USERFUNC_SET_FAIL("badconversion(x) = x in 2");
    CHECK_USERFUNC_SET_FAIL("badconversion(x) = x in (0 [m])");

    CHECK_EVAL_SUCCESS(eval->autoFix(QString::fromUtf8(
        "majoraxisc3(a) = −(6.67430e−11 [m³·kg⁻¹·s⁻²]·5.9722 [Rg]) / a in [km²·s⁻²]")));
    CHECK_EVAL("round(numval(majoraxisc3(7000 [km])); 4)", "-56.9432");
}

// A user function gets its arguments with their values, dimensions and units.
// A call gives the same value, unit and result line as its body typed with
// the arguments, in every angle mode. A temperature is not an angle, so a
// result without a unit gets no angle suffix. The expected values are exact:
// 283.15 / 40 = 7.07875 and 323.15 / 40 = 8.07875. 4.00375838926174496644 is
// 2237.1 / 558.75, checked with mpmath at 120 digits.
void test_user_function_temperature_arguments()
{
    Settings* settings = Settings::instance();
    const char oldAngleUnit = settings->angleUnit;
    const bool oldSimplify = settings->simplifyResultExpressions;
    const bool oldMultiple = settings->multipleResultLinesEnabled;
    settings->simplifyResultExpressions = false;
    settings->multipleResultLinesEnabled = false;
    const auto u = [](const char* text) { return QString::fromUtf8(text); };
    const auto setAngleMode = [settings](char angleUnit) {
        settings->angleUnit = angleUnit;
        Evaluator::instance()->initializeAngleUnits();
    };

    const char* const functions[] = {
        "carnotcopcool(HotTemperature;ColdTemperature) = ColdTemperature / (HotTemperature - ColdTemperature)",
        "tempdiff(Hot;Cold) = Hot - Cold",
        "carnotcopcool2(Hot;Cold) = Cold / tempdiff(Hot;Cold)",
        "carnotcopheat(Hot;Cold) = Hot / tempdiff(Hot;Cold)",
        "sametemp(t) = t",
        "tokelvin(t) = t -> [K]",
        "tofahrenheit(t) = t -> [°F]",
        "coolfrom50c(Cold) = Cold / (50 °C - Cold)",
        "coolfrom50cbracket(Cold) = Cold / (50[°C] - Cold)",
        "sameangle(a) = a",
        "tempsum(a;b) = a + b",
        "twicetemp(t) = 2 * t",
        "meantemp(a;b) = mean(a;b)",
    };
    for (const char* function : functions)
        CHECK_EVAL_SUCCESS(u(function));

    struct Result {
        Quantity value;
        QString text;
        QString lines;
        QString error;
    };
    const auto evaluate = [&](const QString& expression) {
        eval->setExpression(expression);
        Result result;
        result.value = eval->evalUpdateAns();
        result.error = eval->error();
        if (!result.error.isEmpty())
            return result;
        result.text = DMath::format(result.value, Format::Fixed());
        result.lines = ResultLineFormatUtils::formatResultLinesForDisplay(
            expression, eval->interpretedExpression(), result.value, false, true, eval)
            .join(QStringLiteral(" | "));
        for (QString* text : {&result.text, &result.lines}) {
            text->replace(QString::fromUtf8("−"), "-");
            text->replace(MathDsl::QuantSp, QLatin1Char(' '));
        }
        return result;
    };
    const auto fail = [](int line, const QString& what, const QString& result, const QString& expected) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << line << "]\t" << qPrintable(what) << "\t[NEW]" << endl
             << "\tResult   : " << qPrintable(result) << endl
             << "\tExpected : " << qPrintable(expected) << endl;
    };

    struct Case {
        int line;
        const char* call;
        const char* direct;
        const char* value;
        const char* resultLine;
    };
    const Case cases[] = {
        // The reported calls.
        {__LINE__, "carnotcopcool(50 °C;10 °C)",
         "10 °C / (50 °C - 10 °C)", "7.07875", "= 7.07875"},
        {__LINE__, "carnotcopcool(50 °C → K;10 °C → K)",
         "(10 °C → K) / ((50 °C → K) - (10 °C → K))", "7.07875", "= 7.07875"},
        {__LINE__, "carnotcopcool(323.15 K;283.15 K)",
         "283.15 K / (323.15 K - 283.15 K)", "7.07875", "= 7.07875"},
        // Other scales, mixed scales, aliases and conversions.
        {__LINE__, "carnotcopcool(122 °F;50 °F)",
         "50 °F / (122 °F - 50 °F)", "7.07875", "= 7.07875"},
        {__LINE__, "carnotcopcool(50 °C;50 °F)",
         "50 °F / (50 °C - 50 °F)", "7.07875", "= 7.07875"},
        {__LINE__, "carnotcopcool(122 °F;10 °C)",
         "10 °C / (122 °F - 10 °C)", "7.07875", "= 7.07875"},
        {__LINE__, "carnotcopcool(323.15 K;10 °C)",
         "10 °C / (323.15 K - 10 °C)", "7.07875", "= 7.07875"},
        {__LINE__, "carnotcopcool(50 °C;283.15 K)",
         "283.15 K / (50 °C - 283.15 K)", "7.07875", "= 7.07875"},
        {__LINE__, "carnotcopcool(50 °C → °F;10 °C → °F)",
         "(10 °C → °F) / ((50 °C → °F) - (10 °C → °F))", "7.07875", "= 7.07875"},
        {__LINE__, "carnotcopcool(323.15 K → °C;283.15 K → °C)",
         "(283.15 K → °C) / ((323.15 K → °C) - (283.15 K → °C))", "7.07875", "= 7.07875"},
        {__LINE__, "carnotcopcool(50[degC];10[degC])",
         "10[degC] / (50[degC] - 10[degC])", "7.07875", "= 7.07875"},
        {__LINE__, "carnotcopcool(50 ºC;10 ˚C)",
         "10 ˚C / (50 ºC - 10 ˚C)", "7.07875", "= 7.07875"},
        {__LINE__, "carnotcopcool(37.5 °C;(-12.25 °F))",
         "(-12.25 °F) / (37.5 °C - (-12.25 °F))",
         "4.00375838926174496644", "≈ 4.00375838926174496644"},
        // Nested user functions, and bodies with bare and bracketed units.
        {__LINE__, "carnotcopcool2(50 °C;10 °C)",
         "10 °C / (50 °C - 10 °C)", "7.07875", "= 7.07875"},
        {__LINE__, "carnotcopheat(50 °C;10 °C)",
         "50 °C / (50 °C - 10 °C)", "8.07875", "= 8.07875"},
        {__LINE__, "carnotcopcool(sametemp(50 °C);sametemp(10 °C))",
         "10 °C / (50 °C - 10 °C)", "7.07875", "= 7.07875"},
        {__LINE__, "carnotcopcool(tokelvin(50 °C);tokelvin(10 °C))",
         "(10 °C → K) / ((50 °C → K) - (10 °C → K))", "7.07875", "= 7.07875"},
        {__LINE__, "carnotcopcool2(tofahrenheit(50 °C);10 °C)",
         "10 °C / ((50 °C → °F) - 10 °C)", "7.07875", "= 7.07875"},
        {__LINE__, "carnotcopcool(carnotcopheat(50 °C;10 °C) * 40 K;10 °C)",
         "10 °C / (50 °C / (50 °C - 10 °C) * 40 K - 10 °C)", "7.07875", "= 7.07875"},
        {__LINE__, "coolfrom50c(10 °C)",
         "10 °C / (50 °C - 10 °C)", "7.07875", "= 7.07875"},
        {__LINE__, "coolfrom50cbracket(283.15 K)",
         "283.15 K / (50[°C] - 283.15 K)", "7.07875", "= 7.07875"},
        // Differences and readings keep their units.
        {__LINE__, "tempdiff(50 °C;10 °C)", "50 °C - 10 °C", "40 kelvin", "= 40 K"},
        {__LINE__, "tempdiff(50 °C;50 °F)", "50 °C - 50 °F", "40 kelvin", "= 40 K"},
        {__LINE__, "tempdiff(50 °C;10 K)", "50 °C - 10 K", "40 °C", "= 40 °C"},
        {__LINE__, "tokelvin(tempdiff(50 °F;32 °F))", "(50 °F - 32 °F) → K", "10 K", "= 10 K"},
        {__LINE__, "sametemp(10 °C)", "10 °C", "10 °C", "= 10 °C"},
        {__LINE__, "sametemp(10 °C → K)", "10 °C → K", "283.15 K", "= 283.15 K"},
        {__LINE__, "sametemp(283.15 K → °F)", "283.15 K → °F", "50 °F", "= 50 °F"},
        {__LINE__, "tofahrenheit(10 °C)", "10 °C → °F", "50 °F", "= 50 °F"},
        // A change in K, and the mean of readings.
        {__LINE__, "tempsum(5 °C;3 K)", "5 °C + 3 K", "8 °C", "= 8 °C"},
        {__LINE__, "tempsum(3 K;5 °C)", "3 K + 5 °C", "8 °C", "= 8 °C"},
        {__LINE__, "twicetemp(5 °C → K)", "2 * (5 °C → K)", "556.3 K", "= 556.3 K"},
        {__LINE__, "meantemp(5 °C;37.4 °F)", "mean(5 °C; 37.4 °F)", "4 °C", "= 4 °C"},
        {__LINE__, "carnotcopcool(meantemp(60 °C;40 °C);10 °C)", "10 °C / (mean(60 °C; 40 °C) - 10 °C)",
         "7.07875", "= 7.07875"},
        // Ratios, products and rounding of readings.
        {__LINE__, "sametemp(5 °C) / sametemp(41 °F)", "5 °C / 41 °F", "1", "= 1"},
        {__LINE__, "sametemp(5 °C) / sametemp(3 °C)", "5 °C / 3 °C", "1.00724244070251674814",
         "≈ 1.00724244070251674814"},
        {__LINE__, "sametemp(5 °C) * sametemp(3 °C)", "5 °C * 3 °C", "76811.1225 K²", "= 76811.1225 K²"},
        {__LINE__, "sametemp(round(5.4 °C))", "round(5.4 °C)", "5 °C", "= 5 °C"},
        // Angles and temperatures in one expression.
        {__LINE__, "sin(sameangle(30°)) * carnotcopcool(50 °C;10 °C)",
         "sin(30°) * (10 °C / (50 °C - 10 °C))", "3.539375", "= 3.539375"},
    };

    for (const char angleUnit : {'r', 'd', 'g', 't', 'v'}) {
        setAngleMode(angleUnit);
        const QString mode = QStringLiteral(" (angle mode %1)").arg(QLatin1Char(angleUnit));
        for (const Case& c : cases) {
            const QString call = u(c.call);
            const QString direct = u(c.direct);
            const QString expectedLine = u(c.resultLine);
            const Result called = evaluate(call);
            const Result typed = evaluate(direct);
            ++eval_total_tests;
            if (!called.error.isEmpty() || !typed.error.isEmpty()) {
                fail(c.line, call + mode, called.error + QStringLiteral(" / ") + typed.error, u(c.value));
                continue;
            }
            ++eval_total_tests;
            const QString expectedValue = u(c.value);
            if (called.text != expectedValue)
                fail(c.line, call + mode, called.text, expectedValue);
            ++eval_total_tests;
            if (typed.text != expectedValue)
                fail(c.line, direct + mode, typed.text, expectedValue);
            ++eval_total_tests;
            if (called.lines != expectedLine)
                fail(c.line, call + mode + QStringLiteral(" result line"), called.lines, expectedLine);
            ++eval_total_tests;
            if (typed.lines != expectedLine)
                fail(c.line, direct + mode + QStringLiteral(" result line"), typed.lines, expectedLine);
            // Same value, dimension and unit, digit for digit.
            ++eval_total_tests;
            if (!(called.value.numericValue() == typed.value.numericValue())
                || called.value.getDimension() != typed.value.getDimension()
                || called.value.unitName() != typed.value.unitName())
            {
                fail(c.line, call + mode + QStringLiteral(" against ") + direct,
                     DMath::format(called.value, Format::Fixed() + Format::Precision(50))
                         + QLatin1Char(' ') + called.value.unitName(),
                     DMath::format(typed.value, Format::Fixed() + Format::Precision(50))
                         + QLatin1Char(' ') + typed.value.unitName());
            }
            // A unit that cancels leaves a plain number.
            const bool expectsUnit = u(c.value).contains(QLatin1Char(' '));
            ++eval_total_tests;
            if (!expectsUnit && (called.value.hasUnit() || !called.value.isDimensionless()))
                fail(c.line, call + mode + QStringLiteral(" has no unit"), called.value.unitName(), QString());
        }

        // A sum or scaling of readings fails in a user function too.
        const struct {
            int line;
            const char* call;
            const char* error;
        } errors[] = {
            {__LINE__, "tempsum(5 °C;3 °C)", "ambiguous temperature sum"},
            {__LINE__, "tempsum(5 °C;37.4 °F)", "ambiguous temperature sum"},
            {__LINE__, "twicetemp(5 °C)", "ambiguous temperature scaling"},
            {__LINE__, "twicetemp(sametemp(41 °F))", "ambiguous temperature scaling"},
            {__LINE__, "tempsum(5 °C;3 °C) + 1 K", "ambiguous temperature sum"},
            {__LINE__, "carnotcopcool(tempsum(50 °C;10 °C);10 °C)", "ambiguous temperature sum"},
            {__LINE__, "meantemp(twicetemp(5 °C);3 °C)", "ambiguous temperature scaling"},
        };
        for (const auto& e : errors) {
            const Result called = evaluate(u(e.call));
            ++eval_total_tests;
            if (!called.error.contains(u(e.error)))
                fail(e.line, u(e.call) + mode, called.error.isEmpty() ? called.text : called.error, u(e.error));
        }
    }

    // A real angle keeps its unit, also through a user function.
    const struct {
        char angleUnit;
        const char* expression;
        const char* value;
        const char* resultLine;
    } angles[] = {
        {'r', "sameangle(30°)", "0.52359877559829887308 rad",
         "= π / 6 rad | ≈ 0.52359877559829887308 rad"},
        {'d', "sameangle(30°)", "30°", "= 30°"},
        {'d', "sameangle(12°30')", "12.5°", "= 12.5°"},
        {'g', "sameangle(30°)", "33.33333333333333333333 gon", "≈ 33.33333333333333333333 gon"},
        {'t', "sameangle(30°)", "0.08333333333333333333 tr", "≈ 0.08333333333333333333 tr"},
        {'r', "sin(sameangle(30°))", "0.5", "= 0.5 | = 1 / 2"},
        {'d', "sin(sameangle(30°))", "0.5", "= 0.5 | = 1 / 2"},
        {'d', "sameangle(30°) + sameangle(15°)", "45°", "= 45°"},
        {'r', "sameangle(30°) -> [°]", "30°", "= 30° | = π / 6 rad"},
    };
    for (const auto& angle : angles) {
        setAngleMode(angle.angleUnit);
        const QString expression = u(angle.expression);
        const Result result = evaluate(expression);
        ++eval_total_tests;
        if (!result.error.isEmpty()) {
            fail(__LINE__, expression, result.error, u(angle.value));
            continue;
        }
        ++eval_total_tests;
        if (result.text != u(angle.value))
            fail(__LINE__, expression, result.text, u(angle.value));
        ++eval_total_tests;
        if (result.lines != u(angle.resultLine))
            fail(__LINE__, expression + QStringLiteral(" result line"), result.lines, u(angle.resultLine));
    }

    for (const char* function : functions) {
        const QString definition = u(function);
        eval->unsetUserFunction(definition.left(definition.indexOf(QLatin1Char('('))));
    }
    settings->simplifyResultExpressions = oldSimplify;
    settings->multipleResultLinesEnabled = oldMultiple;
    setAngleMode(oldAngleUnit);
}

// The degree sign of °C or °F starts a unit name and is not an angle mark.
void test_temperature_degree_sign_is_not_an_angle_mark()
{
    const auto check = [](int line, const char* text, bool expected, bool actual) {
        ++eval_total_tests;
        if (actual == expected)
            return;
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << line << "]\t" << text << "\t[NEW]" << endl
             << "\tResult   : " << (actual ? "true" : "false") << endl
             << "\tExpected : " << (expected ? "true" : "false") << endl;
    };
    const auto unitName = [](const char* text, qsizetype position) {
        return UnicodeChars::startsDegreeUnitName(QString::fromUtf8(text), position);
    };
    const auto angleMarks = [](const char* text) {
        return ResultLineFormatUtils::containsExplicitSexagesimalAngleMarkers(QString::fromUtf8(text));
    };

    check(__LINE__, "°C", true, unitName("°C", 0));
    check(__LINE__, "°F", true, unitName("°F", 0));
    check(__LINE__, "ºC", true, unitName("ºC", 0));
    check(__LINE__, "˚F", true, unitName("˚F", 0));
    check(__LINE__, "30°", false, unitName("30°", 2));
    check(__LINE__, "30° ", false, unitName("30° ", 2));
    check(__LINE__, "12°30'", false, unitName("12°30'", 2));
    check(__LINE__, "[°]", false, unitName("[°]", 1));
    check(__LINE__, "C at 0", false, unitName("C", 0));
    check(__LINE__, "out of range", false, unitName("°C", 2));
    check(__LINE__, "negative position", false, unitName("°C", -1));

    check(__LINE__, "10 °C", false, angleMarks("10 °C"));
    check(__LINE__, "10[°F]", false, angleMarks("10[°F]"));
    check(__LINE__, "10 ºC / 10 ºC", false, angleMarks("10 ºC / 10 ºC"));
    check(__LINE__, "carnotcopcool(50 °C;10 °C)", false, angleMarks("carnotcopcool(50 °C;10 °C)"));
    check(__LINE__, "30°", true, angleMarks("30°"));
    check(__LINE__, "12°30'", true, angleMarks("12°30'"));
    check(__LINE__, "1°2′3″", true, angleMarks("1°2′3″"));
    check(__LINE__, "30º", true, angleMarks("30º"));
    check(__LINE__, "30° + 10 °C", true, angleMarks("30° + 10 °C"));
    check(__LINE__, "10 °C * 30°", true, angleMarks("10 °C * 30°"));
}

void test_user_units()
{
    CHECK_INTERPRETED(QString::fromUtf8("[foounit] = [m⁵]"), "[foounit]=[m^5]");
    CHECK_INTERPRETED("[M] = [mol/L]", "[M]=[mol/L]");
    CHECK_DISPLAY_INTERPRETED("[M] = [mol/L]", QString::fromUtf8("[M] = 1 [mol/L]"));
    CHECK_DISPLAY_INTERPRETED("2[M]", QString::fromUtf8("2 [M]"));
    CHECK_EVAL("[two_cubic_metres] = 2[m^3]", "2 cubic_metre");
    CHECK_EVAL("1[two_cubic_metres] -> [m^3]", "2 m³");

    CHECK_EVAL("[ten_metres] = 10[m]", "10 metre");
    CHECK_EVAL("3[ten_metres] -> [m]", "30 m");

    CHECK_EVAL("[cm_s] = [cm/s]", "0.01 metre·second⁻¹");
    CHECK_EVAL("100[cm_s] -> [m/s]", "1 m·s⁻¹");

    CHECK_EVAL("[unit_desc] = [m/s] ? speed alias", "1 metre·second⁻¹");
    CHECK_USERUNIT_DESC("unit_desc", "speed alias");
}

static void test_copy_global_symbol_context()
{
    const auto check = [](bool passed, const QString& description) {
        ++eval_total_tests;
        if (!passed) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << "global symbols: " << qPrintable(description) << "\t[NEW]" << endl;
        }
    };

    Evaluator session;
    session.initializeBuiltInVariables();
    const auto define = [&](const QString& expression) {
        session.setExpression(expression);
        session.evalUpdateAns();
        check(session.error().isEmpty(), expression + " returned " + session.error());
    };
    define("globvar = 2");
    define("globfunc(arg) = 2*arg");
    define("[globunit] = 2[m]");
    session.registerGlobalUserVariable("globvar");
    session.registerGlobalUserFunction("globfunc");
    session.registerGlobalUserUnit("globunit");
    // Registered but not defined in this session.
    session.registerGlobalUserVariable("globmissing");
    define("sessvar = 5");
    define("sessfunc(t) = t + 1");
    define("[sessunit] = 3[m]");
    define("7");

    // Like the plot dock: built-in functions only, with old symbols to replace.
    Evaluator plot(QStringList{QStringLiteral("sin"), QStringLiteral("sqrt")});
    plot.initializeBuiltInVariables();
    plot.setVariable("oldvar", Quantity(1));
    plot.copyGlobalSymbolContextFrom(session);

    check(plot.hasVariable("globvar") && plot.getVariable("globvar").value() == Quantity(2),
          "global variable is copied");
    check(plot.hasUserFunction("globfunc"), "global function is copied");
    check(plot.hasUserUnit("globunit"), "global unit is copied");
    check(!plot.hasVariable("sessvar"), "session variable is not copied");
    check(!plot.hasUserFunction("sessfunc"), "session function is not copied");
    check(!plot.hasUserUnit("sessunit"), "session unit is not copied");
    check(!plot.hasVariable("ans"), "ans is not copied");
    check(!plot.hasVariable("globmissing"), "a global name missing from the session is not added");
    check(!plot.hasVariable("oldvar"), "old symbols of the target are replaced");
    check(plot.hasVariable("pi") && plot.isBuiltInVariable("pi") && plot.hasVariable("e"),
          "built-in variables are copied");

    // The source keeps everything.
    check(session.hasVariable("sessvar") && session.hasUserFunction("sessfunc")
              && session.hasUserUnit("sessunit")
              && session.getVariable("ans").value() == Quantity(7),
          "the source keeps its session symbols");

    const auto value = [&](const QString& expression) {
        plot.setExpression(expression);
        return plot.evalNoAssign();
    };
    plot.setVariable("x", Quantity(3), Variable::BuiltIn);
    Quantity result = value("x + globvar");
    check(plot.error().isEmpty() && result == Quantity(5), "x + globvar returned " + plot.error());
    result = value("1[globunit]/[m]");
    check(plot.error().isEmpty() && result == Quantity(2), "a global unit evaluates: " + plot.error());
    result = value("sqrt(globvar^2)");
    check(plot.error().isEmpty() && result == Quantity(2), "allowed functions still work: " + plot.error());

    value("x + sessvar");
    check(plot.error().contains("sessvar"), "session variable is unknown: " + plot.error());
    value("x + ans");
    check(plot.error().contains("ans"), "ans is unknown: " + plot.error());
    value("1[sessunit]/[m]");
    check(plot.error().contains("sessunit"), "session unit is unknown: " + plot.error());
    value("sessfunc(x)");
    check(!plot.error().isEmpty(), "session function is unavailable");

    // A later copy follows changes to the session and to the registry.
    define("globvar2 = 4");
    session.clearGlobalUserDefinitionRegistry();
    session.registerGlobalUserVariable("globvar2");
    plot.copyGlobalSymbolContextFrom(session);
    check(plot.hasVariable("globvar2") && !plot.hasVariable("globvar")
              && !plot.hasUserFunction("globfunc") && !plot.hasUserUnit("globunit"),
          "a new copy uses the current global definitions");
    check(!plot.hasVariable("x"), "a new copy drops variables set on the target");

    // With no global definitions, only built-in variables remain.
    session.clearGlobalUserDefinitionRegistry();
    plot.copyGlobalSymbolContextFrom(session);
    check(plot.getUserDefinedVariables().isEmpty() && plot.getUserFunctions().isEmpty()
              && plot.getUserUnits().isEmpty() && plot.hasVariable("pi"),
          "no global definitions leaves only built-in variables");
}

static void test_delete_user_definitions()
{
    Evaluator evaluator;
    evaluator.initializeBuiltInVariables();

    const auto check = [](bool passed, const QString& description) {
        ++eval_total_tests;
        if (!passed) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << "del: " << qPrintable(description) << "\t[NEW]" << endl;
        }
    };
    const auto evaluate = [&](const QString& expression) {
        evaluator.setExpression(expression);
        return evaluator.evalUpdateAns();
    };
    const auto define = [&](const QString& expression) {
        evaluate(expression);
        check(evaluator.error().isEmpty(), expression + " returned " + evaluator.error());
    };
    const auto expectDeleted = [&](const QString& expression) {
        const Quantity result = evaluate(expression);
        check(evaluator.error().isEmpty() && result.isNan()
                  && evaluator.isUserDefinitionDelete(),
              expression + " returned " + evaluator.error());
    };
    const auto expectError = [&](const QString& expression, const QString& message) {
        const Quantity result = evaluate(expression);
        check(result.isNan() && evaluator.error().contains(message),
              expression + " returned " + evaluator.error());
    };

    define("delvar = 5");
    define("delfunc(x) = x + 1");
    define("[delunit] = 3[m]");
    define("7");

    // One call can delete each kind of user definition.
    expectDeleted("del(delvar; delfunc; [delunit])");
    check(!evaluator.hasVariable("delvar"), "del removes the variable");
    check(!evaluator.hasUserFunction("delfunc"), "del removes the function");
    check(!evaluator.hasUserUnit("delunit"), "del removes the unit");
    check(evaluator.interpretedExpression() == "del(delvar;delfunc;[delunit])",
          "interpreted del is " + evaluator.interpretedExpression());
    check(evaluator.getVariable("ans").value() == Quantity(7), "del keeps ans");
    expectError("delvar", "");
    expectError("delfunc(1)", "");
    expectError("1[delunit]", "");

    // A bare name finds a unit, and @name means a variable.
    define("[bareunit] = 2[s]");
    expectDeleted("del(bareunit)");
    check(!evaluator.hasUserUnit("bareunit"), "del removes a unit given by a bare name");
    define("explicitvar = 3");
    expectDeleted("del(@explicitvar)");
    check(!evaluator.hasVariable("explicitvar"), "del removes an explicit variable");
    define("casevar = 4");
    expectDeleted("DEL(casevar)");
    check(!evaluator.hasVariable("casevar"), "del works in any letter case");

    // The parentheses are optional.
    define("nopar1 = 1");
    define("nopar2(x) = x");
    define("[nopar3] = 1[m]");
    expectDeleted("del nopar1");
    check(!evaluator.hasVariable("nopar1"), "del without parentheses removes a variable");
    expectDeleted("del nopar2; [nopar3]");
    check(!evaluator.hasUserFunction("nopar2") && !evaluator.hasUserUnit("nopar3"),
          "del without parentheses removes several names");
    check(evaluator.interpretedExpression() == "del(nopar2;[nopar3])",
          "interpreted del without parentheses is " + evaluator.interpretedExpression());

    // Without parentheses, spaces can separate the names.
    define("spaced1 = 1");
    define("spaced2(x) = x");
    define("[spaced3] = 1[m]");
    define("spaced4 = 4");
    define("[spaced5] = 1[s]");
    expectDeleted("del spaced1 spaced2 spaced3");
    check(!evaluator.hasVariable("spaced1") && !evaluator.hasUserFunction("spaced2")
              && !evaluator.hasUserUnit("spaced3"),
          "del x y z removes every name");
    check(evaluator.interpretedExpression() == "del(spaced1;spaced2;spaced3)",
          "interpreted spaced del is " + evaluator.interpretedExpression());
    expectDeleted("del @spaced4 [spaced5]");
    check(!evaluator.hasVariable("spaced4") && !evaluator.hasUserUnit("spaced5"),
          "spaced del takes @name and [name]");

    // autoFix never gives del an implicit ans argument.
    check(evaluator.autoFix("del") == "del", "autoFix(del) is " + evaluator.autoFix("del"));
    check(evaluator.autoFix("DEL") == "DEL", "autoFix(DEL) is " + evaluator.autoFix("DEL"));
    check(evaluator.autoFix("sin") == "sin(ans)", "autoFix(sin) is " + evaluator.autoFix("sin"));
    for (const char* text : {"del x", "del x y z", "del x @y [u]", "del x; [u]", "del(x; @y; [u])"}) {
        const QString fixed = evaluator.autoFix(QString::fromLatin1(text));
        check(fixed == QString::fromLatin1(text), QString::fromLatin1(text) + " autoFixed to " + fixed);
    }
    expectError(evaluator.autoFix("del"), "usage");
    check(evaluator.autoFix("del x y ? note") == "del x y ? note",
          "autoFix(del x y ? note) is " + evaluator.autoFix("del x y ? note"));

    // A bare name is ambiguous when a variable and a unit share it.
    define("samename = 1");
    define("[samename] = 2[m]");
    expectError("del(samename)", "samename is both a user variable and a user unit");
    expectError("del samename", "use @samename or [samename]");
    check(evaluator.hasVariable("samename") && evaluator.hasUserUnit("samename"),
          "an ambiguous name deletes nothing");
    expectDeleted("del([samename])");
    check(evaluator.hasVariable("samename") && !evaluator.hasUserUnit("samename"),
          "[name] deletes only the unit");
    define("[samename] = 2[m]");
    expectDeleted("del(@samename)");
    check(!evaluator.hasVariable("samename") && evaluator.hasUserUnit("samename"),
          "@name deletes only the variable");
    expectDeleted("del samename");
    check(!evaluator.hasUserUnit("samename"), "the bare name then deletes the unit");

    // A built-in variable does not hide a user unit with the same name.
    define("[e] = 3[m]");
    expectDeleted("del e");
    check(!evaluator.hasUserUnit("e") && evaluator.hasVariable("e"),
          "del e deletes the user unit and keeps the built-in e");
    expectError("del e", "e is built in");

    // Nothing is deleted when one of the names is wrong.
    define("keepvar = 1");
    define("keepfunc(x) = x");
    expectError("del(keepvar; keepfunc; missing)", "missing is not a user function, variable or unit");
    check(evaluator.hasVariable("keepvar") && evaluator.hasUserFunction("keepfunc"),
          "a failed del keeps every definition");

    // Repeated names and comments are allowed.
    expectDeleted("del(keepvar; keepvar) ? clean up");
    check(!evaluator.hasVariable("keepvar"), "del removes a repeated name once");
    check(evaluator.interpretedExpression() == "del(keepvar;keepvar) ? clean up",
          "interpreted del with a comment is " + evaluator.interpretedExpression());

    // Only names of user definitions are accepted.
    expectError("del()", "at least one name");
    expectError("del", "usage");
    expectError("del keepfunc keepvar_gone", "keepvar_gone is not a user function");
    expectError("del keepfunc 2", "only names");
    expectError("del keepfunc;; keepfunc", "only names");
    expectError("del(keepfunc keepfunc)", "only names");
    expectError("del keepfunc;", "only names");
    expectError("del keepfunc + 1", "only names");
    expectError("del 1", "only names");
    expectError("del )", "only names");
    expectError("del(keepfunc", "usage");
    expectError("del(1)", "only names");
    expectError("del(keepfunc + 1)", "only names");
    expectError("del(keepfunc;)", "only names");
    expectError("del(keepfunc; 2)", "only names");
    expectError("del([m/s])", "only names");
    expectError("del(pi)", "pi is built in");
    expectError("del(sin)", "sin is built in");
    expectError("del(ans)", "ans is built in");
    expectError("del(del)", "del is built in");
    expectError("del([m])", "m is built in");
    expectError("del(m)", "m is built in");
    expectError("del([nounit])", "nounit is not a user unit");
    expectError("del(@novar)", "novar is not a user variable");
    expectError("del(@keepfunc)", "keepfunc is not a user variable");
    check(evaluator.hasUserFunction("keepfunc"), "invalid del calls keep the function");

    // del must be the whole expression.
    const char* const notStandalone[] = {
        "1 + del(keepfunc)",
        "del(keepfunc) + 1",
        "del(keepfunc) 2",
        "2 del(keepfunc)",
        "-del(keepfunc)",
        "(del(keepfunc))",
        "sin(del(keepfunc))",
        "{del(keepfunc)}",
        "del(keepfunc)(1)",
        "del(keepfunc) -> [m]",
        "delresult = del(keepfunc)",
        "delbody(x) = del(keepfunc)",
        "[delresultunit] = del(keepfunc)",
        "del(keepfunc) = 1",
    };
    for (const char* expression : notStandalone)
        expectError(QString::fromLatin1(expression), "del must be used on its own");
    check(evaluator.hasUserFunction("keepfunc"), "del inside an expression keeps the function");
    check(!evaluator.hasVariable("delresult") && !evaluator.hasUserFunction("delbody")
              && !evaluator.hasUserUnit("delresultunit"),
          "del inside an assignment defines nothing");

    // The name del is reserved.
    expectError("del = 3", "reserved");
    expectError("del(x) = x", "must be used on its own");

    // A live result checks the names but deletes nothing.
    evaluator.setExpression("del(keepfunc)");
    Quantity result = evaluator.evalNoAssign();
    check(evaluator.error().isEmpty() && result.isNan() && evaluator.isUserDefinitionDelete()
              && evaluator.hasUserFunction("keepfunc"),
          "evalNoAssign does not delete");
    evaluator.setExpression("del(nothere)");
    evaluator.evalNoAssign();
    check(evaluator.error().contains("nothere"), "evalNoAssign reports unknown names");

    // Evaluating the same text again checks the current definitions.
    evaluator.setExpression("del(keepfunc)");
    evaluator.eval();
    check(evaluator.error().isEmpty() && !evaluator.hasUserFunction("keepfunc"),
          "first del of a function");
    evaluator.eval();
    check(evaluator.error().contains("keepfunc is not a user function"),
          "second del of the same function returned " + evaluator.error());

    // Other expressions are not marked as deletions.
    define("1 + 1");
    check(!evaluator.isUserDefinitionDelete(), "plain expression is not a del");

    // Global user definitions stay.
    define("globalvar = 1");
    evaluator.registerGlobalUserVariable("globalvar");
    expectError("del(globalvar)", "global user definition");
    check(evaluator.hasVariable("globalvar"), "del keeps a global variable");
    evaluator.clearGlobalUserDefinitionRegistry();
    expectDeleted("del(globalvar)");

    // Restricted evaluators, such as the plot dock, reject del.
    Evaluator restricted(QStringList{QStringLiteral("sin")});
    restricted.initializeBuiltInVariables();
    restricted.setVariable("plotvar", Quantity(1));
    restricted.setExpression("del(plotvar)");
    restricted.eval();
    check(restricted.error().contains("unavailable") && restricted.hasVariable("plotvar"),
          "restricted evaluator returned " + restricted.error());

    const Function* function = FunctionRepo::instance()->find("del");
    check(function && function->domainType() == FunctionDomain::UserDefinitions,
          "del is listed with the user definition functions");
}

void test_cubic_centimetre_display()
{
    // A typed cubic length keeps its form; litres need an explicit target.
    CHECK_EVAL(u8"0.999 [cm³]", u8"0.999 cm³");
    CHECK_EVAL(u8"1 [cm³]", u8"1 cm³");
    CHECK_EVAL(u8"-1 [cm³]", u8"-1 cm³");
    CHECK_EVAL(u8"1000 [cm³]", u8"1000 cm³");
    CHECK_EVAL(u8"1 [km³]", u8"1 km³");
    CHECK_EVAL("(2 cm)^3", u8"8 cm³");
    CHECK_EVAL(u8"1 [cm³] -> [µL]", u8"1000 µL");
    CHECK_EVAL(u8"1 [cm³] -> [mL]", "1 mL");
    CHECK_EVAL(u8"1000 [cm³] -> [L]", "1 L");
    CHECK_EVAL(u8"1 [km³] -> [TL]", "1 TL");
    CHECK_EVAL(u8"numval(1000 [cm³])", "1000");
    CHECK_EVAL(u8"[cmcub] = 1 [cm³]", u8"1 cm³");
    CHECK_EVAL("1 [cmcub]", u8"1 cm³");
    CHECK_EVAL("3 [cmcub]", u8"3 cm³");
    eval->unsetUserUnit(QStringLiteral("cmcub"));

    // A computed volume without a unit of its own still shows in litres.
    CHECK_EVAL("0.001 [m^3]", "1 L");
    CHECK_EVAL("0.000001 [m^3] * 1", "1 mL");
}

void test_complex()
{
    // Check for basic complex number processing
    CHECK_EVAL("1j", "1i");
    CHECK_EVAL("0.1j", "0.1i");
    CHECK_EVAL(".1j", "0.1i");
    CHECK_EVAL("1E12j", "1000000000000i");
    CHECK_EVAL("0.1E12j", "100000000000i");
    CHECK_EVAL("1E-12j", "0.000000000001i");
    CHECK_EVAL("0.1E-12j", "0.0000000000001i");
    // Check for some bugs introduced by first versions of complex number processing
    CHECK_EVAL("0.1", "0.1");
    // Check for basic complex number evaluation
    CHECK_EVAL("(1+1j)*(1-1j)", "2");
    CHECK_EVAL("(1+1j)*(1+1j)", "2i");

    // re and im are aliases of real and imag, so they cannot name variables
    // or user functions.
    CHECK_EVAL("real(3-4j)", "3");
    CHECK_EVAL("imag(3-4j)", "-4");
    CHECK_EVAL("re(3-4j)", "3");
    CHECK_EVAL("im(3-4j)", "-4");
    CHECK_EVAL("Re(2+5j) + IM(2+5j)", "7");
    CHECK_EVAL("re({1+2j; 3-4j})", "{1; 3}");
    CHECK_EVAL("im({1+2j; 3-4j})", "{2; -4}");
    CHECK_EVAL_FAIL("re = 5");
    CHECK_EVAL_FAIL("im(x) = x");

    CHECK_EVAL("VARP(1j;-1j)", "1");
    CHECK_EVAL("VARS(1j;-1j)", "2");
    CHECK_EVAL("VARP(1j;-1j;1;-1)", "1");
    CHECK_EVAL("VARP(2j;-2j;1;-1)", "2.5");
    CHECK_EVAL("VARS(2j;-2j;1;-1)", "3.33333333333333333333");
}

void test_angle_mode(Settings* settings)
{
    const char savedExponentStyle =
        settings->unitNegativeExponentStyle;
    settings->unitNegativeExponentStyle = Settings::UnitNegativeExponentSuperscript;
    setRuntimeUnitNegativeExponentStyle(Settings::UnitNegativeExponentSuperscript);

    const auto checkAngularRateDisplayContains = [&](const QString& expression,
                                                     char angleUnit,
                                                     const QString& angleSymbol) {
        settings->angleUnit = angleUnit;
        Evaluator::instance()->initializeAngleUnits();
        ++eval_total_tests;
        eval->setExpression(expression);
        const QString display = NumberFormatter::format(eval->evalUpdateAns());
        const QString expectedAngleToken =
            angleUnit == 'd' ? Units::degreeAliasSymbol() : angleSymbol;
        const bool hasAngleSymbol = display.contains(expectedAngleToken);
        const bool hasSuperscriptPerSecond = display.contains(QString::fromUtf8("s⁻¹"));
        const bool hasSlashPerSecond = display.contains(QStringLiteral("/s"))
                                       || display.contains(QStringLiteral("/ s"));
        if (!eval->error().isEmpty()
            || !hasAngleSymbol
            || !hasSuperscriptPerSecond
            || hasSlashPerSecond) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tangle mode angular-rate display unit\t[NEW]" << endl
                 << "\tExpression: " << expression.toUtf8().constData() << endl
                 << "\tResult: " << display.toUtf8().constData() << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
        }
    };
    const auto checkAngleCompositeProductDisplayContains = [&](const QString& expression,
                                                               char angleUnit,
                                                               const QString& angleSymbol,
                                                               const QStringList& requiredTokens
                                                               = QStringList{QString(::unitSymbol(UnitId::Second))},
                                                               const QStringList& forbiddenTokens
                                                               = QStringList{}) {
        settings->angleUnit = angleUnit;
        Evaluator::instance()->initializeAngleUnits();
        ++eval_total_tests;
        eval->setExpression(expression);
        const QString display = NumberFormatter::format(eval->evalUpdateAns());
        const QString expectedAngleToken =
            angleUnit == 'd' ? Units::degreeAliasSymbol() : angleSymbol;
        const bool hasAngleToken = display.contains(expectedAngleToken);
        bool hasRequiredTokens = true;
        for (const QString& token : requiredTokens) {
            if (!display.contains(token)) {
                hasRequiredTokens = false;
                break;
            }
        }
        bool hasForbiddenTokens = false;
        for (const QString& token : forbiddenTokens) {
            if (display.contains(token)) {
                hasForbiddenTokens = true;
                break;
            }
        }
        if (!eval->error().isEmpty()
            || !hasAngleToken
            || !hasRequiredTokens
            || hasForbiddenTokens)
        {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tangle mode composite-angle product display unit\t[NEW]" << endl
                 << "\tExpression: " << expression.toUtf8().constData() << endl
                 << "\tResult: " << display.toUtf8().constData() << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
        }
    };
    const auto checkCompositeAngleAliasDisplay = [&](const QString& expression,
                                                     const QString& expectedAlias,
                                                     const QString& forbiddenSymbol) {
        ++eval_total_tests;
        eval->setExpression(expression);
        const QString display = NumberFormatter::format(eval->evalUpdateAns());
        if (!eval->error().isEmpty()
            || !display.contains(expectedAlias)
            || display.contains(forbiddenSymbol))
        {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tcomposite angle alias display unit\t[NEW]" << endl
                 << "\tExpression: " << expression.toUtf8().constData() << endl
                 << "\tResult: " << display.toUtf8().constData() << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
        }
    };
    const auto checkDivByAngleKeepsAngleDisplay = [&](const QString& expression,
                                                       const QString& expectedAngleToken) {
        ++eval_total_tests;
        eval->setExpression(expression);
        const QString display = NumberFormatter::format(eval->evalUpdateAns());
        if (!eval->error().isEmpty()
            || !display.contains(QString(::unitSymbol(UnitId::Metre)))
            || !display.contains(expectedAngleToken)
            || display.endsWith(QStringLiteral("[m]")))
        {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tlength-per-angle keeps angle denominator display unit\t[NEW]" << endl
                 << "\tExpression: " << expression.toUtf8().constData() << endl
                 << "\tResult: " << display.toUtf8().constData() << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
        }
    };
    const auto checkAngleExponentAliasInInterpretedExpression =
        [&](const QString& expression,
            const QString& expectedToken,
            const QString& forbiddenToken) {
        ++eval_total_tests;
        eval->setExpression(expression);
        eval->evalUpdateAns();
        const QString interpreted = Evaluator::formatInterpretedExpressionForDisplay(
            eval->interpretedExpression(), eval);
        if (!eval->error().isEmpty()
            || !interpreted.contains(expectedToken)
            || interpreted.contains(forbiddenToken))
        {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tangle exponent alias preserved in interpreted expression\t[NEW]" << endl
                 << "\tExpression: " << expression.toUtf8().constData() << endl
                 << "\tInterpreted: " << interpreted.toUtf8().constData() << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
        }
    };
    const auto checkAngleInversePowerUnitDisplay = [&](const QString& expression,
                                                       const QString& expectedUnitToken) {
        ++eval_total_tests;
        eval->setExpression(expression);
        const QString display = NumberFormatter::format(eval->evalUpdateAns());
        const QString bracketedExpectedToken =
            QString(MathDsl::UnitStart) + expectedUnitToken + QString(MathDsl::UnitEnd);
        if (!eval->error().isEmpty()
            || !display.contains(bracketedExpectedToken))
        {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\texplicit angle inverse-power keeps display unit\t[NEW]" << endl
                 << "\tExpression: " << expression.toUtf8().constData() << endl
                 << "\tResult: " << display.toUtf8().constData() << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
        }
    };

    settings->angleUnit = 'r';
    Evaluator::instance()->initializeAngleUnits();
    CHECK_EVAL("sin(pi)", "0");
    CHECK_EVAL("arcsin(-1)", "-1.57079632679489661923");
    CHECK_EVAL("arccos(0)", "1.57079632679489661923");
    CHECK_EVAL("tan(arctan(1))", "1");
    CHECK_EVAL("tan(arctan2(1;1))", "1");
    CHECK_EVAL("sin(arcsin(0.25))", "0.25");
    CHECK_EVAL("cos(arccos(0.25))", "0.25");
    CHECK_EVAL("tan(arctan(0.25))", "0.25");
    CHECK_EVAL("sin(1j)", "1.17520119364380145688i");
    CHECK_EVAL("arcsin(-2)", "-1.57079632679489661923+1.31695789692481670863i");
    CHECK_EVAL("[radian]","1 rad");
    CHECK_EVAL("[rad]","1 rad");
    CHECK_EVAL("cos(pi*[rad])", "-1");
    CHECK_EVAL(QString::fromUtf8("cos(180°)"), "-1");
    CHECK_EVAL("cos(180*[degree])", "-1");
    CHECK_EVAL("cos(200*[gradian])", "-1");
    CHECK_EVAL("cos(200*[gon])", "-1");
    CHECK_EVAL("cos(0.5*[turn])", "-1");
    CHECK_EVAL("cos(0.5*[revolution])", "-1");
    CHECK_EVAL("cos(0.5*[rev])", "-1");
    CHECK_EVAL("[degree]","0.01745329251994329577 rad");
    CHECK_EVAL("[deg]","0.01745329251994329577 rad");
    CHECK_EVAL(QString::fromUtf8("[˚]"), "0.01745329251994329577 rad");
    CHECK_EVAL("[gradian]","0.01570796326794896619 rad");
    CHECK_EVAL("[gon]","0.01570796326794896619 rad");
    CHECK_EVAL("[turn]","6.28318530717958647693 rad");
    CHECK_EVAL("[tr]","6.28318530717958647693 rad");
    CHECK_EVAL("[revolution]","6.28318530717958647693 rad");
    CHECK_EVAL("[rev]","6.28318530717958647693 rad");
    CHECK_EVAL("1 [tr]", "6.28318530717958647693 rad");
    CHECK_EVAL(QString::fromUtf8("2 [µrad]"), "0.000002 rad");
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg second]"), 'r', Units::angleModeUnitSymbol('r'));
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg second metre]"), 'r', Units::angleModeUnitSymbol('r'));
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·s·m]"), 'r', Units::angleModeUnitSymbol('r'));
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·J·m·J·s/J²]"), 'r', Units::angleModeUnitSymbol('r'),
                                              QStringList{QString(::unitSymbol(UnitId::Metre)),
                                                          QString(::unitSymbol(UnitId::Second))},
                                              QStringList{QString(::unitSymbol(UnitId::Joule))});
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·m·N]"), 'r', Units::angleModeUnitSymbol('r'),
                                              QStringList{QString(::unitSymbol(UnitId::Metre)),
                                                          QString(::unitSymbol(UnitId::Newton))});
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·kg·m^3·s^-1]"), 'r', Units::angleModeUnitSymbol('r'),
                                              QStringList{QString(::unitSymbol(UnitId::Joule)),
                                                          QString(::unitSymbol(UnitId::Metre)),
                                                          QString(::unitSymbol(UnitId::Second))},
                                              QStringList{QString(::unitSymbol(UnitId::Kilogram))});
    checkCompositeAngleAliasDisplay(QString::fromUtf8("1 [rad/m] -> [°/m]"),
                                    Units::degreeAliasSymbol(),
                                    QString(UnicodeChars::DegreeSign));
    checkCompositeAngleAliasDisplay(QString::fromUtf8("1 [rad/m] -> [′/m]"),
                                    Units::arcminuteAliasSymbol(),
                                    QString(UnicodeChars::Prime));
    checkCompositeAngleAliasDisplay(QString::fromUtf8("1 [rad/m] -> [″/m]"),
                                    Units::arcsecondAliasSymbol(),
                                    QString(UnicodeChars::DoublePrime));
    checkAngleExponentAliasInInterpretedExpression(
        QStringLiteral("1 [arcmin²]"),
        QStringLiteral("arcmin") + MathDsl::Pow2,
        QString(UnicodeChars::Prime) + MathDsl::Pow2);
    checkAngleExponentAliasInInterpretedExpression(
        QStringLiteral("1 [arcmin") + MathDsl::PowNeg + MathDsl::Pow1 + QStringLiteral("]"),
        QStringLiteral("arcmin") + MathDsl::PowNeg + MathDsl::Pow1,
        QString(UnicodeChars::Prime) + MathDsl::PowNeg + MathDsl::Pow1);
    checkDivByAngleKeepsAngleDisplay(QStringLiteral("1 [m/arcmin]"), Units::angleModeUnitSymbol('r'));
    checkAngularRateDisplayContains(QStringLiteral("360 [deg second^-1]"), 'r', Units::angleModeUnitSymbol('r'));
    checkAngularRateDisplayContains(QStringLiteral("1 [rev/min]"), 'r', Units::angleModeUnitSymbol('r'));
    checkAngularRateDisplayContains(QStringLiteral("1 [rev*min^-1]"), 'r', Units::angleModeUnitSymbol('r'));
    checkAngularRateDisplayContains(QStringLiteral("1 [rpm]"), 'r', Units::angleModeUnitSymbol('r'));

    settings->angleUnit = 'd';
    Evaluator::instance()->initializeAngleUnits();
    CHECK_EVAL("sin(180)", "0");
    CHECK_EVAL("arcsin(-1)", "-90");
    CHECK_EVAL("arccos(0)", "90");
    CHECK_EVAL("arctan(1)", "45");
    CHECK_EVAL("arctan2(1;1)", "45");
    CHECK_EVAL("sin(arcsin(0.25))", "0.25");
    CHECK_EVAL("cos(arccos(0.25))", "0.25");
    CHECK_EVAL("tan(arctan(0.25))", "0.25");
    CHECK_EVAL_FAIL("sin(1j)");
    CHECK_EVAL("arcsin(-2)", "-90+75.4561292902168920041i");
    CHECK_EVAL("[radian]","57.2957795130823208768°");
    CHECK_EVAL("[rad]","57.2957795130823208768°");
    CHECK_EVAL("cos(pi*[rad])", "-1");
    CHECK_EVAL("cos(180[rad])", "-0.59846006905785813897");
    CHECK_EVAL("cos(180*[degree])", "-1");
    CHECK_EVAL("cos(200*[gradian])", "-1");
    CHECK_EVAL("cos(200*[gon])", "-1");
    CHECK_EVAL("cos(0.5*[turn])", "-1");
    CHECK_EVAL("cos(0.5*[revolution])", "-1");
    CHECK_EVAL("cos(0.5*[rev])", "-1");
    CHECK_EVAL("pi [rad]", "180°");
    CHECK_EVAL("pi[rad] -> [°]", "180°");
    CHECK_EVAL("[degree]","1°");
    CHECK_EVAL("[deg]","1°");
    CHECK_EVAL("1 -> [degree]", "1°");
    CHECK_EVAL("1 -> [deg]", "1°");
    CHECK_EVAL("[gradian]","0.9°");
    CHECK_EVAL("[gon]","0.9°");
    CHECK_EVAL("[turn]","360°");
    CHECK_EVAL("[tr]","360°");
    CHECK_EVAL("[revolution]","360°");
    CHECK_EVAL("[rev]","360°");
    CHECK_EVAL("1 [tr]", "360°");
    CHECK_EVAL(QString::fromUtf8("2 [µrad]"), "0.00011459155902616464°");
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg second]"), 'd', Units::angleModeUnitSymbol('d'));
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg second metre]"), 'd', Units::angleModeUnitSymbol('d'));
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·s·m]"), 'd', Units::angleModeUnitSymbol('d'));
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·J·m·J·s/J²]"), 'd', Units::angleModeUnitSymbol('d'),
                                              QStringList{QString(::unitSymbol(UnitId::Metre)),
                                                          QString(::unitSymbol(UnitId::Second))},
                                              QStringList{QString(::unitSymbol(UnitId::Joule))});
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·m·N]"), 'd', Units::angleModeUnitSymbol('d'),
                                              QStringList{QString(::unitSymbol(UnitId::Metre)),
                                                          QString(::unitSymbol(UnitId::Newton))});
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·kg·m^3·s^-1]"), 'd', Units::angleModeUnitSymbol('d'),
                                              QStringList{QString(::unitSymbol(UnitId::Joule)),
                                                          QString(::unitSymbol(UnitId::Metre)),
                                                          QString(::unitSymbol(UnitId::Second))},
                                              QStringList{QString(::unitSymbol(UnitId::Kilogram))});
    ++eval_total_tests;
    eval->setExpression(QStringLiteral("360 [deg second^-1]"));
    {
        const QString display = NumberFormatter::format(eval->evalUpdateAns());
        if (!eval->error().isEmpty()
            || !display.contains(QStringLiteral("deg"))
            || !display.contains(QString::fromUtf8("s⁻¹"))
            || display.contains(QString::fromUtf8("°")))
        {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tdegree alias preserved in composite angle unit\t[NEW]" << endl
                 << "\tResult: " << display.toUtf8().constData() << endl
                 << "\tError : " << qPrintable(eval->error()) << endl;
        }
    }
    checkAngularRateDisplayContains(QStringLiteral("360 [deg second^-1]"), 'd', Units::angleModeUnitSymbol('d'));
    checkAngularRateDisplayContains(QStringLiteral("1 [rev/min]"), 'd', Units::angleModeUnitSymbol('d'));
    checkAngularRateDisplayContains(QStringLiteral("1 [rev*min^-1]"), 'd', Units::angleModeUnitSymbol('d'));
    checkAngularRateDisplayContains(QStringLiteral("1 [rpm]"), 'd', Units::angleModeUnitSymbol('d'));
    checkDivByAngleKeepsAngleDisplay(QStringLiteral("1 [m/arcmin]"), Units::degreeAliasSymbol());
    CHECK_EVAL_KNOWN_ISSUE("arcsin(0.25)", "14.47751218592992387877", 781);

    settings->angleUnit = 'g';
    Evaluator::instance()->initializeAngleUnits();
    CHECK_EVAL("sin(200)", "0");
    CHECK_EVAL("arcsin(-1)", "-100");
    CHECK_EVAL("arccos(0)", "100");
    CHECK_EVAL("arctan(1)", "50");
    CHECK_EVAL("arctan2(1;1)", "50");
    CHECK_EVAL("sin(arcsin(0.25))", "0.25");
    CHECK_EVAL("cos(arccos(0.25))", "0.25");
    CHECK_EVAL("tan(arctan(0.25))", "0.25");
    CHECK_EVAL_FAIL("sin(1j)");
    CHECK_EVAL("arcsin(-2)", "-100+83.84014365579654667122i");
    CHECK_EVAL("[radian]","63.66197723675813430755 gon");
    CHECK_EVAL("[rad]","63.66197723675813430755 gon");
    CHECK_EVAL("cos(pi*[rad])", "-1");
    CHECK_EVAL("cos(180*[degree])", "-1");
    CHECK_EVAL("cos(200*[gradian])", "-1");
    CHECK_EVAL("cos(200*[gon])", "-1");
    CHECK_EVAL("cos(0.5*[turn])", "-1");
    CHECK_EVAL("cos(0.5*[revolution])", "-1");
    CHECK_EVAL("cos(0.5*[rev])", "-1");
    CHECK_EVAL("[degree]","1.11111111111111111111 gon");
    CHECK_EVAL("[deg]","1.11111111111111111111 gon");
    CHECK_EVAL("[gradian]","1 gon");
    CHECK_EVAL("[gon]","1 gon");
    CHECK_EVAL("[turn]","400 gon");
    CHECK_EVAL("[tr]","400 gon");
    CHECK_EVAL("[revolution]","400 gon");
    CHECK_EVAL("[rev]","400 gon");
    CHECK_EVAL("1 [tr]", "400 gon");
    checkAngleInversePowerUnitDisplay(
        QStringLiteral("1 [arcmin") + MathDsl::PowNeg + MathDsl::Pow2 + QStringLiteral("]"),
        Units::angleModeUnitSymbol('g') + QString(MathDsl::PowNeg) + QString(MathDsl::Pow2));
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg second]"), 'g', Units::angleModeUnitSymbol('g'));
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg second metre]"), 'g', Units::angleModeUnitSymbol('g'));
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·s·m]"), 'g', Units::angleModeUnitSymbol('g'));
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·J·m·J·s/J²]"), 'g', Units::angleModeUnitSymbol('g'),
                                              QStringList{QString(::unitSymbol(UnitId::Metre)),
                                                          QString(::unitSymbol(UnitId::Second))},
                                              QStringList{QString(::unitSymbol(UnitId::Joule))});
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·m·N]"), 'g', Units::angleModeUnitSymbol('g'),
                                              QStringList{QString(::unitSymbol(UnitId::Metre)),
                                                          QString(::unitSymbol(UnitId::Newton))});
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·kg·m^3·s^-1]"), 'g', Units::angleModeUnitSymbol('g'),
                                              QStringList{QString(::unitSymbol(UnitId::Joule)),
                                                          QString(::unitSymbol(UnitId::Metre)),
                                                          QString(::unitSymbol(UnitId::Second))},
                                              QStringList{QString(::unitSymbol(UnitId::Kilogram))});
    checkAngularRateDisplayContains(QStringLiteral("1 [rev/min]"), 'g', Units::angleModeUnitSymbol('g'));
    checkAngularRateDisplayContains(QStringLiteral("1 [rev*min^-1]"), 'g', Units::angleModeUnitSymbol('g'));
    checkAngularRateDisplayContains(QStringLiteral("1 [rpm]"), 'g', Units::angleModeUnitSymbol('g'));

    settings->angleUnit = 't';
    Evaluator::instance()->initializeAngleUnits();
    CHECK_EVAL("sin(0.5)", "0");
    CHECK_EVAL("arcsin(-1)", "-0.25");
    CHECK_EVAL("arccos(0)", "0.25");
    CHECK_EVAL("arctan(1)", "0.125");
    CHECK_EVAL("arctan2(1;1)", "0.125");
    CHECK_EVAL("sin(arcsin(0.25))", "0.25");
    CHECK_EVAL("cos(arccos(0.25))", "0.25");
    CHECK_EVAL("tan(arctan(0.25))", "0.25");
    CHECK_EVAL_FAIL("sin(1j)");
    CHECK_EVAL("arcsin(-2)", "-0.25+0.20960035913949136668i");
    CHECK_EVAL("[radian]","0.15915494309189533577 tr");
    CHECK_EVAL("[rad]","0.15915494309189533577 tr");
    CHECK_EVAL("cos(pi*[rad])", "-1");
    CHECK_EVAL("cos(180*[degree])", "-1");
    CHECK_EVAL("cos(200*[gradian])", "-1");
    CHECK_EVAL("cos(200*[gon])", "-1");
    CHECK_EVAL("cos(0.5*[turn])", "-1");
    CHECK_EVAL("cos(0.5*[revolution])", "-1");
    CHECK_EVAL("cos(0.5*[rev])", "-1");
    CHECK_EVAL("[degree]","0.00277777777777777778 tr");
    CHECK_EVAL("[deg]","0.00277777777777777778 tr");
    CHECK_EVAL("[gradian]","0.0025 tr");
    CHECK_EVAL("[gon]","0.0025 tr");
    CHECK_EVAL("[turn]","1 tr");
    CHECK_EVAL("[tr]","1 tr");
    CHECK_EVAL("[revolution]","1 tr");
    CHECK_EVAL("[rev]","1 tr");
    CHECK_EVAL("1 [tr]", "1 tr");
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg second]"), 't', Units::angleModeUnitSymbol('t'));
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg second metre]"), 't', Units::angleModeUnitSymbol('t'));
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·s·m]"), 't', Units::angleModeUnitSymbol('t'));
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·J·m·J·s/J²]"), 't', Units::angleModeUnitSymbol('t'),
                                              QStringList{QString(::unitSymbol(UnitId::Metre)),
                                                          QString(::unitSymbol(UnitId::Second))},
                                              QStringList{QString(::unitSymbol(UnitId::Joule))});
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·m·N]"), 't', Units::angleModeUnitSymbol('t'),
                                              QStringList{QString(::unitSymbol(UnitId::Metre)),
                                                          QString(::unitSymbol(UnitId::Newton))});
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·kg·m^3·s^-1]"), 't', Units::angleModeUnitSymbol('t'),
                                              QStringList{QString(::unitSymbol(UnitId::Joule)),
                                                          QString(::unitSymbol(UnitId::Metre)),
                                                          QString(::unitSymbol(UnitId::Second))},
                                              QStringList{QString(::unitSymbol(UnitId::Kilogram))});
    checkAngularRateDisplayContains(QStringLiteral("1 [rev/min]"), 't', Units::angleModeUnitSymbol('t'));
    checkAngularRateDisplayContains(QStringLiteral("1 [rev*min^-1]"), 't', Units::angleModeUnitSymbol('t'));
    checkAngularRateDisplayContains(QStringLiteral("1 [rpm]"), 't', Units::angleModeUnitSymbol('t'));

    settings->angleUnit = 'v';
    Evaluator::instance()->initializeAngleUnits();
    CHECK_EVAL("sin(0.5)", "0");
    CHECK_EVAL("arcsin(-1)", "-0.25");
    CHECK_EVAL("arccos(0)", "0.25");
    CHECK_EVAL("arctan(1)", "0.125");
    CHECK_EVAL("arctan2(1;1)", "0.125");
    CHECK_EVAL("sin(arcsin(0.25))", "0.25");
    CHECK_EVAL("cos(arccos(0.25))", "0.25");
    CHECK_EVAL("tan(arctan(0.25))", "0.25");
    CHECK_EVAL_FAIL("sin(1j)");
    CHECK_EVAL("arcsin(-2)", "-0.25+0.20960035913949136668i");
    CHECK_EVAL("[radian]","0.15915494309189533577 rev");
    CHECK_EVAL("[rad]","0.15915494309189533577 rev");
    CHECK_EVAL("cos(pi*[rad])", "-1");
    CHECK_EVAL("cos(180*[degree])", "-1");
    CHECK_EVAL("cos(200*[gradian])", "-1");
    CHECK_EVAL("cos(200*[gon])", "-1");
    CHECK_EVAL("cos(0.5*[turn])", "-1");
    CHECK_EVAL("cos(0.5*[revolution])", "-1");
    CHECK_EVAL("cos(0.5*[rev])", "-1");
    CHECK_EVAL("[degree]","0.00277777777777777778 rev");
    CHECK_EVAL("[deg]","0.00277777777777777778 rev");
    CHECK_EVAL("[gradian]","0.0025 rev");
    CHECK_EVAL("[gon]","0.0025 rev");
    CHECK_EVAL("[turn]","1 rev");
    CHECK_EVAL("[tr]","1 rev");
    CHECK_EVAL("[revolution]","1 rev");
    CHECK_EVAL("[rev]","1 rev");
    CHECK_EVAL("1 [tr]", "1 rev");
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg second]"), 'v', Units::angleModeUnitSymbol('v'));
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg second metre]"), 'v', Units::angleModeUnitSymbol('v'));
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·s·m]"), 'v', Units::angleModeUnitSymbol('v'));
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·J·m·J·s/J²]"), 'v', Units::angleModeUnitSymbol('v'),
                                              QStringList{QString(::unitSymbol(UnitId::Metre)),
                                                          QString(::unitSymbol(UnitId::Second))},
                                              QStringList{QString(::unitSymbol(UnitId::Joule))});
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·m·N]"), 'v', Units::angleModeUnitSymbol('v'),
                                              QStringList{QString(::unitSymbol(UnitId::Metre)),
                                                          QString(::unitSymbol(UnitId::Newton))});
    checkAngleCompositeProductDisplayContains(QStringLiteral("360 [deg·kg·m^3·s^-1]"), 'v', Units::angleModeUnitSymbol('v'),
                                              QStringList{QString(::unitSymbol(UnitId::Joule)),
                                                          QString(::unitSymbol(UnitId::Metre)),
                                                          QString(::unitSymbol(UnitId::Second))},
                                              QStringList{QString(::unitSymbol(UnitId::Kilogram))});
    checkAngularRateDisplayContains(QStringLiteral("1 [rev/min]"), 'v', Units::angleModeUnitSymbol('v'));
    checkAngularRateDisplayContains(QStringLiteral("1 [rev*min^-1]"), 'v', Units::angleModeUnitSymbol('v'));
    checkAngularRateDisplayContains(QStringLiteral("1 [rpm]"), 'v', Units::angleModeUnitSymbol('v'));

    settings->unitNegativeExponentStyle = savedExponentStyle;
    setRuntimeUnitNegativeExponentStyle(savedExponentStyle);
}

void test_implicit_multiplication()
{
    CHECK_EVAL("av = 5", "5");
    CHECK_EVAL("5av", "25");
    CHECK_EVAL("5.av", "25");
    CHECK_EVAL("5.0av", "25");
    CHECK_EVAL("5e2av", "2500");
    CHECK_EVAL_FAIL("a5");
    CHECK_EVAL("av 5", "25");
    CHECK_EVAL("2av^3", "250");
    CHECK_EVAL("bb=2", "2");
    CHECK_EVAL_FAIL("ab");
    CHECK_EVAL("b=3", "3");
    CHECK_EVAL("av b", "15");
    CHECK_EVAL("av[b]", "5 b");
    CHECK_EVAL("eps = 10", "10");
    CHECK_EVAL("5 eps", "50");
    CHECK_EVAL("Eren = 1001", "1001");
    CHECK_EVAL("7 Eren", "7007");
    CHECK_EVAL("Eren 5", "5005");
    CHECK_EVAL("f() = 123", "123");
    CHECK_EVAL("2f()", "246");
    CHECK_EVAL("5   5", "55");
    CHECK_INTERPRETED("av*b", "av·b");
    CHECK_INTERPRETED("av*(b)", "av·b");
    CHECK_INTERPRETED("sin(pi)*cos(pi)", "sin(pi)·cos(pi)");
    CHECK_INTERPRETED("f()*av", "f()·av");
    CHECK_INTERPRETED("sqrt(4)*av", "√(4)·av");
    CHECK_INTERPRETED("av*2", "av·2");
    CHECK_INTERPRETED("2*av", "2·av");
    CHECK_INTERPRETED("2*3", "2×3");

    // Check implicit multiplication between numbers fails
    // CHECK_EVAL_FAIL("10.   0.2");
    CHECK_EVAL_FAIL("10 0x10");
    CHECK_EVAL_FAIL("10 #10");
    CHECK_EVAL_FAIL("0b104");
    CHECK_EVAL_FAIL("0b10 4");
    CHECK_EVAL_FAIL("0b10 0x4");
    CHECK_EVAL_FAIL("0o109");
    CHECK_EVAL_FAIL("0o10 9");
    CHECK_EVAL_FAIL("0o10 0x9");
    // CHECK_EVAL_FAIL("12.12.12");
    CHECK_EVAL_FAIL("12e12.12");
    CHECK_EVAL("0b10av", "10");
    CHECK_EVAL("0o2av", "10");
    CHECK_EVAL("5(5)", "25");

    CHECK_EVAL("av sin(pi/2)", "5");
    CHECK_EVAL("av sqrt(4)",   "10");
    CHECK_EVAL("av sqrt(av^2)", "25");
    CHECK_INTERPRETED("2×sin pi", "2·sin(pi)");
    CHECK_INTERPRETED("av sin(pi/2)", "av·sin(pi/2)");
    CHECK_INTERPRETED("av sqrt(4)", "av·√(4)");
    CHECK_INTERPRETED("av sqrt(av^2)", "av·√(av^2)");

    /* Tests issue 538 */
    /* 3 sin (3 pi) was evaluated but not 3 sin (3) */
    CHECK_EVAL("3 sin (3 pi)", "0");
    CHECK_EVAL("3 sin (3)",    "0.4233600241796016663");
    CHECK_INTERPRETED("3 sin (3 pi)", "3·sin(3·pi)");
    CHECK_INTERPRETED("3 sin (3)", "3·sin(3)");

    CHECK_EVAL("2 (2 + 1)", "6");
    CHECK_EVAL("2 (av)", "10");
    CHECK_INTERPRETED("2 (2 + 1)", "2·(2+1)");
    CHECK_INTERPRETED("2 (av)", "2·av");
    CHECK_INTERPRETED("(1+2)(3+4)", "(1+2)·(3+4)");
    CHECK_INTERPRETED("(-1+2)(3-4)", "(-1+2)·(3-4)");

    /* Tests issue 598 */
    CHECK_EVAL("2(av)^3", "250");
    CHECK_INTERPRETED("2(av)^3", "2·av^3");

    CHECK_EVAL("6/2(2+1)", "9");
    CHECK_INTERPRETED("6/2(2+1)", "(6/2)·(2+1)");
    CHECK_INTERPRETED("1/2 sqrt(3)", "(1/2)·√(3)");
    CHECK_INTERPRETED("1/2(2+3)", "(1/2)·(2+3)");
    CHECK_INTERPRETED("4/2[s]", "4/2[s]");
    CHECK_INTERPRETED("2/3(4/5)", "(2/3)·((4/5))");
    CHECK_INTERPRETED("10\\3(2)", "(10\\3)·2");
    CHECK_INTERPRETED("-2(3+4)", "-(2·(3+4))");
    CHECK_INTERPRETED("~2(3)", "~(2·3)");
    CHECK_INTERPRETED("2^2(2)", "2^2·2");
    CHECK_INTERPRETED("2^2(2)(2)", "2^2·(2·2)");
    CHECK_INTERPRETED("2^2(2*2)", "2^2·(2×2)");
    CHECK_INTERPRETED("2^2(2)+3", "2^2·2+3");
    CHECK_INTERPRETED("2 sin pi cos pi + 2", "2·sin(pi)·cos(pi)+2");
    CHECK_INTERPRETED("1[metre second^-1]", "1[metre·second^(-1)]");
    CHECK_INTERPRETED("1[second^-2]", "1[second^(-2)]");
    CHECK_INTERPRETED("1/2^3", "1/2^3");
    CHECK_INTERPRETED("2^12!", "2^(12!)");
    CHECK_INTERPRETED("2^12.1!", "2^(12.1!)");
    CHECK_INTERPRETED("1/2!", "1/(2!)");
    CHECK_INTERPRETED("2^12-2", "2^12-2");
    CHECK_INTERPRETED("2^12.-2", "2^12-2");
    CHECK_INTERPRETED("2^12.000-2", "2^12-2");
    CHECK_INTERPRETED("2^12.12", "2^(12.12)");
    CHECK_INTERPRETED("2^12.000-2+1/(1×2^3×3)-2^12!+2^12.1!",
                      "2^12-2+1/(1·(2^3)·3)-2^(12!)+2^(12.1!)");
    CHECK_INTERPRETED("123.567 × 10^0", "123.567·10^0");
    CHECK_INTERPRETED(QString::fromUtf8("pi  −−−−−3"), "pi-3");
    CHECK_INTERPRETED(QString::fromUtf8("pi  −−−−−−3"), "pi-(-3)");
    CHECK_INTERPRETED("1/(1×2^3×3)", "1/(1·(2^3)·3)");
    CHECK_INTERPRETED("x=1/2 sqrt(3)", "x=(1/2)·√(3)");
    CHECK_INTERPRETED("gf(t)=t/2 sqrt(3)", "gf(t)=(t/2)·√(3)");
    CHECK_INTERPRETED("sin 23       cos 232323×pi×pi   2",
                      "sin(23)·cos(232323)·pi·pi·2");
    CHECK_INTERPRETED("sin 23       cos 232323×pi×pi   2×cos pi×pi×23",
                      "sin(23)·cos(232323)·pi·pi·2·cos(pi)·pi·23");
    CHECK_INTERPRETED("sin 23       cos 232323×pi×pi   2×cos pi×pi×23  23 × 323",
                      "sin(23)·cos(232323)·pi·pi·2·cos(pi)·pi·2323×323");
    CHECK_DISPLAY_INTERPRETED(QString::fromUtf8("123.567 × 10⁰"),
                              QString::fromUtf8("123.567 × 10⁰"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(QString::fromUtf8("123.567 × 10⁰"),
                                         QString::fromUtf8("123.567 × 10⁰"));
    CHECK_EVAL("2^2(2)", "8");
    CHECK_EVAL("2^2(2)(2)", "16");
    CHECK_EVAL("2^2(2*2)", "16");
    CHECK_EVAL("2^2(2)+3", "11");
    CHECK_EVAL_FAIL("pi (2)");

    CHECK_EVAL_KNOWN_ISSUE("2(7.5−0.5)+4(12−0.75)", "59", 1155);
    CHECK_EVAL_KNOWN_ISSUE("2+2(5)", "12", 1155);
}

void test_display_interpreted_spacing()
{
    Settings* settings = Settings::instance();
    const QString dot(MathDsl::MulDotOp);
    const QString multiplication = QString(MathDsl::MulCrossOp);
    const QString unicodeMinusSign(UnicodeChars::MinusSign);
    const QString dotSpaced = space + dot + space;
    const QString plus = space + QStringLiteral("+") + space;
    const QString minus = space + unicodeMinusSign + space;
    const QString times = space + multiplication + space;
    const QString divide = space + QStringLiteral("/") + space;
    const QString integerDivide = space + QStringLiteral("\\") + space;
    const QString equals = space + QStringLiteral("=") + space;
    const QString shiftLeft = space + QStringLiteral("<<") + space;
    const QString shiftRight = space + QStringLiteral(">>") + space;

    CHECK_DISPLAY_INTERPRETED(
        "sin(2·pi+3)-1+2×3·sin(pi)",
        QString::fromUtf8("sin(2")
            + dotSpaced
            + QStringLiteral("pi")
            + plus
            + QStringLiteral("3)")
            + minus
            + QStringLiteral("1")
            + plus
            + QStringLiteral("2")
            + times
            + QStringLiteral("3")
            + dotSpaced
            + QStringLiteral("sin(pi)"));
    CHECK_DISPLAY_INTERPRETED(
        QString::fromUtf8("2×sin pi"),
        QString::fromUtf8("2")
            + dotSpaced
            + QStringLiteral("sin(pi)"));
    CHECK_DISPLAY_INTERPRETED(
        QString::fromUtf8("2 * 358 [deg]"),
        QString::fromUtf8("2")
            + times
            + QStringLiteral("358")
            + QString::fromUtf8("°"));
    CHECK_DISPLAY_INTERPRETED(
        QString::fromUtf8("2 [deg] * 3"),
        QStringLiteral("2")
            + QString::fromUtf8("°")
            + times
            + QStringLiteral("3"));
    CHECK_DISPLAY_INTERPRETED(
        QString::fromUtf8("360 [°]"),
        QStringLiteral("360")
            + QString::fromUtf8("°"));
    CHECK_DISPLAY_INTERPRETED(
        QString::fromUtf8("360 [deg]"),
        QStringLiteral("360")
            + QString::fromUtf8("°"));
    CHECK_DISPLAY_INTERPRETED(
        QString::fromUtf8("360 [degree]"),
        QStringLiteral("360")
            + QString::fromUtf8("°"));
    CHECK_DISPLAY_INTERPRETED(
        QString::fromUtf8("360 [°/s]"),
        QString::fromUtf8("360")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[deg/s]"));
    CHECK_DISPLAY_INTERPRETED(
        QString::fromUtf8("360 [deg/s]"),
        QString::fromUtf8("360")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[deg/s]"));
    CHECK_DISPLAY_INTERPRETED(
        QString::fromUtf8("360 [degree/s]"),
        QString::fromUtf8("360")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[deg/s]"));
    CHECK_DISPLAY_INTERPRETED(
        QString::fromUtf8("360 [s⁻¹·°]"),
        QString::fromUtf8("360")
            + QString(MathDsl::QuantSp)
            + QString::fromUtf8("[deg · s⁻¹]"));
    CHECK_DISPLAY_INTERPRETED(
        QString::fromUtf8("2 * x"),
        QString::fromUtf8("2")
            + dotSpaced
            + QStringLiteral("x"));
    CHECK_DISPLAY_INTERPRETED(
        QString::fromUtf8("2 sin pi cos pi + 2"),
        QString::fromUtf8("2")
            + dotSpaced
            + QStringLiteral("sin(pi)")
            + dotSpaced
            + QStringLiteral("cos(pi)")
            + plus
            + QStringLiteral("2"));
    CHECK_DISPLAY_INTERPRETED(
        QString::fromUtf8("2 sin pi cos pi + 2 × 23 / cos pi − sin −pi^2"),
        QString::fromUtf8("2")
            + dotSpaced
            + QStringLiteral("sin(pi)")
            + dotSpaced
            + QStringLiteral("cos(pi)")
            + plus
            + QStringLiteral("2")
            + times
            + QStringLiteral("23")
            + divide
            + QStringLiteral("cos(pi)")
            + minus
            + QStringLiteral("sin((")
            + unicodeMinusSign
            + QString::fromUtf8("pi)²)"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("23/2+10\\3"),
        QStringLiteral("23")
            + divide
            + QStringLiteral("2")
            + plus
            + QStringLiteral("10")
            + integerDivide
            + QStringLiteral("3"));
    const bool complexNumbers = settings->complexNumbers;
    const char imaginaryUnit = settings->imaginaryUnit;
    const bool complexMode = DMath::complexMode;
    settings->complexNumbers = true;
    settings->imaginaryUnit = 'i';
    CMath::setImaginaryUnitSymbol(QLatin1Char('i'));
    DMath::complexMode = true;
    eval->initializeBuiltInVariables();
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("2+3i"),
        QStringLiteral("2+3i"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("2-3i"),
        QString::fromUtf8("2−3i"));
    settings->imaginaryUnit = 'j';
    CMath::setImaginaryUnitSymbol(QLatin1Char('j'));
    eval->initializeBuiltInVariables();
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("2+3j"),
        QStringLiteral("2+3j"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("2-3j"),
        QString::fromUtf8("2−3j"));
    DMath::complexMode = complexMode;
    settings->complexNumbers = complexNumbers;
    settings->imaginaryUnit = imaginaryUnit;
    CMath::setImaginaryUnitSymbol(QChar(imaginaryUnit));
    eval->initializeBuiltInVariables();
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("1<<2"),
        QStringLiteral("1")
            + shiftLeft
            + QStringLiteral("2"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("1>>2"),
        QStringLiteral("1")
            + shiftRight
            + QStringLiteral("2"));
    CHECK_DISPLAY_INTERPRETED(
        QString::fromUtf8("sin -12"),
        QString::fromUtf8("sin(") + unicodeMinusSign + QStringLiteral("12)"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("1[metre second^-1]"),
        QStringLiteral("1")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[")
            + QStringLiteral("m")
            + dotSpaced
            + QString::fromUtf8("s⁻¹]")
            );
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("1[second^-2]"),
        QStringLiteral("1")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[")
            + QString::fromUtf8("s⁻²]"));
    ++eval_total_tests;
    eval->setExpression(QStringLiteral("4.0015061833e-3[kg*mol^-1]"));
    eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tunit spacing with narrow no-break space\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        const QString unitJoin = QString(MathDsl::QuantSp) + QStringLiteral("[");
        const QString interpretedDisplayed =
            Evaluator::formatInterpretedExpressionForDisplay(eval->interpretedExpression(), eval);
        const QString simplifiedDisplayed = DisplayFormatUtils::applyDigitGroupingForDisplay(
            Evaluator::formatInterpretedExpressionSimplifiedForDisplay(eval->interpretedExpression(), eval));
        const QString resultDisplayed = DisplayFormatUtils::applyDigitGroupingForDisplay(
            NumberFormatter::format(eval->evalUpdateAns()));
        if (!interpretedDisplayed.contains(unitJoin)
            || !simplifiedDisplayed.contains(unitJoin)
            || !resultDisplayed.contains(unitJoin)) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tunit spacing with narrow no-break space\t[NEW]" << endl
                 << "\tInterpreted: " << interpretedDisplayed.toUtf8().constData() << endl
                 << "\tSimplified : " << simplifiedDisplayed.toUtf8().constData() << endl
                 << "\tResult     : " << resultDisplayed.toUtf8().constData() << endl;
        }
    }
    ++eval_total_tests;
    eval->setExpression(QStringLiteral("x=0.5"));
    eval->evalUpdateAns();
    eval->setExpression(QStringLiteral("x[m]"));
    eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tvalue-unit spacing for variable attachment\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        const QString interpretedDisplayed =
            Evaluator::formatInterpretedExpressionForDisplay(eval->interpretedExpression(), eval);
        const QString expected =
            QStringLiteral("x")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[m]");
        if (interpretedDisplayed != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tvalue-unit spacing for variable attachment\t[NEW]" << endl
                 << "\tDisplayed: " << interpretedDisplayed.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }
    ++eval_total_tests;
    eval->setExpression(QStringLiteral("ffff()=1"));
    eval->evalUpdateAns();
    eval->setExpression(QStringLiteral("ffff()[m]"));
    eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tvalue-unit spacing for function attachment\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        const QString interpretedDisplayed =
            Evaluator::formatInterpretedExpressionForDisplay(eval->interpretedExpression(), eval);
        const QString expected =
            QStringLiteral("ffff()")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[m]");
        if (interpretedDisplayed != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tvalue-unit spacing for function attachment\t[NEW]" << endl
                 << "\tDisplayed: " << interpretedDisplayed.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }
    ++eval_total_tests;
    const QString valueUnitMulDisplayed =
        DisplayFormatUtils::applyDigitGroupingForDisplay(QStringLiteral("750 · [h]"));
    const QString valueUnitMulExpected = QStringLiteral("750")
        + QString(MathDsl::QuantSp)
        + QStringLiteral("[h]");
    if (valueUnitMulDisplayed != valueUnitMulExpected) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tvalue-unit multiplication keeps bracketed unit formatting\t[NEW]" << endl
             << "\tDisplayed : " << valueUnitMulDisplayed.toUtf8().constData() << endl
             << "\tExpected  : " << valueUnitMulExpected.toUtf8().constData() << endl;
    }
    ++eval_total_tests;
    eval->setExpression(QStringLiteral("750 · [h]"));
    const Quantity valueUnitMulResult = eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tresult lines keep bracketed unit attachment\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        const QStringList lines = ResultLineFormatUtils::formatResultLinesForDisplay(
            QStringLiteral("750 · [h]"),
            eval->interpretedExpression(),
            valueUnitMulResult,
            true,
            true, eval);
        const QString expectedLine = QStringLiteral("750")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[h]");
    if (lines.isEmpty() || lines.first() != expectedLine) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tresult lines keep bracketed unit attachment\t[NEW]" << endl
             << "\tFirst line: " << (lines.isEmpty() ? "<empty>" : lines.first().toUtf8().constData()) << endl
             << "\tExpected  : " << expectedLine.toUtf8().constData() << endl;
        }
    }
    ++eval_total_tests;
    {
        const QString explicitGrouped = ResultLineFormatUtils::formattedExpressionLineForDisplay(
            QStringLiteral("4/(2[s])"),
            QStringLiteral("4/2[s]"));
        const QString expected = QStringLiteral("4")
            + divide
            + QStringLiteral("(2")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[s])");
        if (explicitGrouped != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tpreserve explicit denominator grouping for unit attachment\t[NEW]" << endl
                 << "\tDisplayed: " << explicitGrouped.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }
    ++eval_total_tests;
    {
        const QString implicitGrouped = ResultLineFormatUtils::formattedExpressionLineForDisplay(
            QStringLiteral("4/2[s]"),
            QStringLiteral("4/2[s]"));
        const QString expected = QStringLiteral("4")
            + divide
            + QStringLiteral("2")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[s]");
        if (implicitGrouped != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tkeep implicit denominator unit attachment ungrouped\t[NEW]" << endl
                 << "\tDisplayed: " << implicitGrouped.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }
    ++eval_total_tests;
    eval->setExpression(QString::fromUtf8("4[s·s]/(2[s])"));
    eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tcombine repeated unit factors in interpreted display\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        const QString interpretedDisplayed =
            ResultLineFormatUtils::formattedExpressionLineForDisplay(
                QString::fromUtf8("4[s·s]/(2[s])"),
                eval->interpretedExpression(), eval);
        const QString expected = QStringLiteral("4")
            + QString(MathDsl::QuantSp)
            + QString::fromUtf8("[s²]")
            + divide
            + QStringLiteral("(2")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[s])");
        if (interpretedDisplayed != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tcombine repeated unit factors in interpreted display\t[NEW]" << endl
                 << "\tDisplayed: " << interpretedDisplayed.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }
    ++eval_total_tests;
    eval->setExpression(QString::fromUtf8("4[s·s/s]/(2[s])"));
    eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tcancel unit factors in interpreted display\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        const QString interpretedDisplayed =
            ResultLineFormatUtils::formattedExpressionLineForDisplay(
                QString::fromUtf8("4[s·s/s]/(2[s])"),
                eval->interpretedExpression(), eval);
        const QString expected = QStringLiteral("4")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[s]")
            + divide
            + QStringLiteral("(2")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[s])");
        if (interpretedDisplayed != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tcancel unit factors in interpreted display\t[NEW]" << endl
                 << "\tDisplayed: " << interpretedDisplayed.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("cos(pi)^2"),
        QStringLiteral("cos")
            + QString::fromUtf8("²")
            + QStringLiteral("(pi)"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("1/2^3"),
        QStringLiteral("1")
            + divide
            + QStringLiteral("2³"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("2^12!"),
        QStringLiteral("2^(12!)"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("2^12.1!"),
        QStringLiteral("2^(12.1!)"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("1/2!"),
        QStringLiteral("1")
            + divide
            + QStringLiteral("(2!)"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("2^12-2"),
        QString::fromUtf8("2¹²")
            + minus
            + QStringLiteral("2"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("2^12.-2"),
        QString::fromUtf8("2¹²")
            + minus
            + QStringLiteral("2"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("2^12.000-2"),
        QString::fromUtf8("2¹²")
            + minus
            + QStringLiteral("2"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("2^12.000-2+1/(1×2^3×3)-2^12!+2^12.1!"),
        QString::fromUtf8("2¹²")
            + minus
            + QStringLiteral("2")
            + plus
            + QStringLiteral("1")
            + divide
            + QStringLiteral("(1")
            + times
            + QStringLiteral("(2³)")
            + times
            + QStringLiteral("3)")
            + minus
            + QStringLiteral("2^(12!)")
            + plus
            + QStringLiteral("2^(12.1!)"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("1/(1×2^3×3)"),
        QStringLiteral("1")
            + divide
            + QStringLiteral("(1")
            + times
            + QStringLiteral("(2³)")
            + times
            + QStringLiteral("3)"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("2^123"),
        QString::fromUtf8("2¹²³"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("2^12.12"),
        QStringLiteral("2^(12.12)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("2*e*e-1"),
        QStringLiteral("2")
            + dotSpaced
            + QString::fromUtf8("e²")
            + minus
            + QStringLiteral("1"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("1+2*2*2+pi*pi^2+average(2;3;4)"),
        QString::fromUtf8("2³")
            + plus
            + QString::fromUtf8("pi³")
            + plus
            + QStringLiteral("average(2;3;4)")
            + plus
            + QStringLiteral("1"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QString::fromUtf8("1+2*2*2+π*π^2+average(2;3;4)"),
        QString::fromUtf8("2³")
            + plus
            + QString::fromUtf8("π³")
            + plus
            + QStringLiteral("average(2;3;4)")
            + plus
            + QStringLiteral("1"));
    CHECK_EVAL("foo1=2", "2");
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("foo1 foo1 + foo1 foo1 foo1 foo1 foo1 × 2 × foo1^4"),
        QString::fromUtf8("foo1²")
            + plus
            + QString::fromUtf8("foo1⁹")
            + dotSpaced
            + QStringLiteral("2"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("sin(pi)*sin(pi)"),
        QString::fromUtf8("sin²(pi)"));
    CHECK_USERFUNC_SET("f(x)=x");
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("f(pi)*f(pi)"),
        QString::fromUtf8("f²(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QString::fromUtf8("f(pi)·f(pi)"),
        QString::fromUtf8("f²(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QString::fromUtf8("f(pi) · f(pi)"),
        QString::fromUtf8("f²(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("sin(pi)*2*sin(pi)^2"),
        QString::fromUtf8("sin³(pi)")
            + dotSpaced
            + QStringLiteral("2"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("2*cos(pi)^2*cos(pi)^2/(3*cos(pi))"),
        QStringLiteral("2")
            + slash
            + QStringLiteral("3")
            + dotSpaced
            + QString::fromUtf8("cos³(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("1*cos(pi)^2*cos(pi)^2/(2*cos(pi))"),
        QStringLiteral("1")
            + slash
            + QStringLiteral("2")
            + dotSpaced
            + QString::fromUtf8("cos³(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("1*cos(pi)^2*cos(pi)^2/(13*cos(pi))"),
        QStringLiteral("1")
            + slash
            + QStringLiteral("13")
            + dotSpaced
            + QString::fromUtf8("cos³(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-1024*cos(pi)^2*cos(pi)^2/(64*cos(pi))"),
        QString(UnicodeChars::MinusSign)
            + QStringLiteral("16")
            + dotSpaced
            + QString::fromUtf8("cos³(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("1024*cos(pi)^2*cos(pi)^2/(-64*cos(pi))"),
        QString(UnicodeChars::MinusSign)
            + QStringLiteral("16")
            + dotSpaced
            + QString::fromUtf8("cos³(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-1024*cos(pi)^2*cos(pi)^2/(-64*cos(pi))"),
        QStringLiteral("16")
            + dotSpaced
            + QString::fromUtf8("cos³(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("5*cos(pi)^4/(10*cos(pi))"),
        QStringLiteral("1")
            + slash
            + QStringLiteral("2")
            + dotSpaced
            + QString::fromUtf8("cos³(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("6*cos(pi)^4/(3*cos(pi))"),
        QStringLiteral("2")
            + dotSpaced
            + QString::fromUtf8("cos³(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-6*cos(pi)^4/(3*cos(pi))"),
        QString(UnicodeChars::MinusSign)
            + QStringLiteral("2")
            + dotSpaced
            + QString::fromUtf8("cos³(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("6*cos(pi)^4/(-3*cos(pi))"),
        QString(UnicodeChars::MinusSign)
            + QStringLiteral("2")
            + dotSpaced
            + QString::fromUtf8("cos³(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-6*cos(pi)^4/(-3*cos(pi))"),
        QStringLiteral("2")
            + dotSpaced
            + QString::fromUtf8("cos³(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("14*cos(pi)^7/(21*cos(pi)^2)"),
        QStringLiteral("2")
            + slash
            + QStringLiteral("3")
            + dotSpaced
            + QString::fromUtf8("cos⁵(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("14*cos(pi)^7/(7*cos(pi)^2)"),
        QStringLiteral("2")
            + dotSpaced
            + QString::fromUtf8("cos⁵(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("(2*cos(pi)/(3*pi*4))*(343+4343)"),
        QStringLiteral("781")
            + dotSpaced
            + QStringLiteral("cos(pi)")
            + slash
            + QStringLiteral("pi"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("(2*cos(pi)/(3*pi*4))*(343+4343)+2*e"),
        QStringLiteral("781")
            + dotSpaced
            + QStringLiteral("cos(pi)")
            + slash
            + QStringLiteral("pi")
            + plus
            + QStringLiteral("2")
            + dotSpaced
            + QStringLiteral("e"));
    CHECK_EVAL("(-1024*cos(pi)^2*cos(pi)^2/(64*cos(pi)))", "16");
    CHECK_EVAL("(1024*cos(pi)^2*cos(pi)^2/(-64*cos(pi)))", "16");
    CHECK_EVAL("(-1024*cos(pi)^2*cos(pi)^2/(-64*cos(pi)))", "-16");
    CHECK_EVAL("(1*cos(pi)^2*cos(pi)^2/(13*cos(pi)))", "-0.07692307692307692308");
    CHECK_EVAL("(1*cos(pi)^2*cos(pi)^2/(2*cos(pi)))", "-0.5");
    CHECK_EVAL("(2*cos(pi)^2*cos(pi)^2/(3*cos(pi)))", "-0.66666666666666666667");
    CHECK_AUTOFIX("2*cos(pi)^2*cos^2(pi)/(3*cos(pi))",
                  "2·cos(pi)^2·cos(pi)^2/(3·cos(pi))");
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("1+pi pi pi/2+3"),
        QStringLiteral("1")
            + slash
            + QStringLiteral("2")
            + dotSpaced
            + QString::fromUtf8("pi³")
            + plus
            + QStringLiteral("4"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("1+2*3/pi*pi*pi/2+3"),
        QStringLiteral("3")
            + dotSpaced
            + QStringLiteral("pi")
            + plus
            + QStringLiteral("4"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("1+2*3/pi*pi*pi*pi/2+3"),
        QStringLiteral("3")
            + dotSpaced
            + QString::fromUtf8("pi²")
            + plus
            + QStringLiteral("4"));
    CHECK_EVAL("abc()=2", "2");
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("abc()*abc()^3/abc()"),
        QString::fromUtf8("abc³()"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("2*abc()^4/(8*abc())"),
        QStringLiteral("1")
            + slash
            + QStringLiteral("4")
            + dotSpaced
            + QString::fromUtf8("abc³()"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-2*abc()^4/(8*abc())"),
        QString(UnicodeChars::MinusSign)
            + QStringLiteral("1")
            + slash
            + QStringLiteral("4")
            + dotSpaced
            + QString::fromUtf8("abc³()"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("2*abc()^4/(-8*abc())"),
        QString(UnicodeChars::MinusSign)
            + QStringLiteral("1")
            + slash
            + QStringLiteral("4")
            + dotSpaced
            + QString::fromUtf8("abc³()"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-2*abc()^4/(-8*abc())"),
        QStringLiteral("1")
            + slash
            + QStringLiteral("4")
            + dotSpaced
            + QString::fromUtf8("abc³()"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("1+(2*3/abc())*abc()*abc()/2+3*pi*pi*2+1"),
        QStringLiteral("3")
            + dotSpaced
            + QStringLiteral("abc()")
            + plus
            + QStringLiteral("6")
            + dotSpaced
            + QString::fromUtf8("pi²")
            + plus
            + QStringLiteral("2"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("1+(2*3/abc())*4*abc()*abc()/2+3*pi*pi*2+1"),
        QStringLiteral("12")
            + dotSpaced
            + QStringLiteral("abc()")
            + plus
            + QStringLiteral("6")
            + dotSpaced
            + QString::fromUtf8("pi²")
            + plus
            + QStringLiteral("2"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("2+3+1+2*3/e*4*e*e/2+3*pi*pi*2+1+cos(pi)^8/cos(pi)^2"),
        QStringLiteral("12")
            + dotSpaced
            + QStringLiteral("e")
            + plus
            + QStringLiteral("6")
            + dotSpaced
            + QString::fromUtf8("pi²")
            + plus
            + QString::fromUtf8("cos⁶(pi)")
            + plus
            + QStringLiteral("7"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("2+3*pi*pi*pi/pi*pi*pi/pi+1+e^5/e^2-23-1/(cos(pi)*cos(pi))"),
        QStringLiteral("3")
            + dotSpaced
            + QString::fromUtf8("pi³")
            + plus
            + QString::fromUtf8("e³")
            + minus
            + QStringLiteral("1")
            + divide
            + QString::fromUtf8("cos²(pi)")
            + minus
            + QStringLiteral("20"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("2+3*pi*pi*pi/pi*pi*pi/pi+1+e^5/e^2-23-1/(5.5+3*cos(pi)*cos(pi)+2)"),
        QStringLiteral("3")
            + dotSpaced
            + QString::fromUtf8("pi³")
            + plus
            + QString::fromUtf8("e³")
            + minus
            + QStringLiteral("1")
            + divide
            + QStringLiteral("(3")
            + dotSpaced
            + QString::fromUtf8("cos²(pi)")
            + plus
            + QStringLiteral("7.5)")
            + minus
            + QStringLiteral("20"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("1-5.5*2+3*pi*pi*pi/pi/pi+1+e^5/e^2-23-1/(5.67+4*cos(pi)*cos(pi)+2-8/2+1)+9/3+2"),
        QStringLiteral("3")
            + dotSpaced
            + QStringLiteral("pi")
            + plus
            + QString::fromUtf8("e³")
            + minus
            + QStringLiteral("1")
            + divide
            + QStringLiteral("(4")
            + dotSpaced
            + QString::fromUtf8("cos²(pi)")
            + plus
            + QStringLiteral("4.67)")
            + minus
            + QStringLiteral("27"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("(12/68)[metre]"),
        QStringLiteral("(12")
            + slash
            + QStringLiteral("68)")
            + QStringLiteral("[m]"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("12/(68[metre])"),
        QStringLiteral("12")
            + divide
            + QStringLiteral("68")
            + QString(MathDsl::QuantSp)
            + QStringLiteral("[m]"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("12/68*1000"),
        QString::fromUtf8("12 / 68 × 1000"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("2+cos(-pi^2)+pi+3+pi"),
        QStringLiteral("cos(")
            + QString(UnicodeChars::MinusSign)
            + QString::fromUtf8("pi²)")
            + plus
            + QStringLiteral("2")
            + dotSpaced
            + QStringLiteral("pi")
            + plus
            + QStringLiteral("5"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-1+1e78+cos(pi)-1e78-1"),
        QStringLiteral("cos(pi)")
            + minus
            + QStringLiteral("2"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-1-1e7+cos(pi)-1e7+1e7-1+1e7"),
        QStringLiteral("cos(pi)")
            + minus
            + QStringLiteral("2"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-1-100+cos(pi)-100+100-1+100"),
        QStringLiteral("cos(pi)")
            + minus
            + QStringLiteral("2"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-1-e+cos(pi)-e+e-1+e"),
        QStringLiteral("cos(pi)")
            + minus
            + QStringLiteral("2"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-2*3*2"),
        QString(UnicodeChars::MinusSign)
            + QStringLiteral("2")
            + times
            + QStringLiteral("3")
            + times
            + QStringLiteral("2"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("2*3*(-2)"),
        QStringLiteral("2")
            + times
            + QStringLiteral("3")
            + times
            + QStringLiteral("(")
            + QString(UnicodeChars::MinusSign)
            + QStringLiteral("2)"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("−1/2/cos pi −1.345 sin(−pi^2+2.5/cos(e))  × 4 sin(−pi^2+2.5/cos(e))+ 4 tan(2) ×5 tan(2) ×6 tan 2 ×7 −1.23"),
        QString(UnicodeChars::MinusSign)
            + QStringLiteral("1")
            + slash
            + QStringLiteral("2")
            + slash
            + QStringLiteral("cos(")
            + QStringLiteral("pi)")
            + minus
            + QStringLiteral("1.345")
            + dotSpaced
            + QStringLiteral("sin(")
            + QString(UnicodeChars::MinusSign)
            + QString::fromUtf8("pi²")
            + plus
            + QStringLiteral("2.5")
            + slash
            + QStringLiteral("cos(e))")
            + dotSpaced
            + QStringLiteral("4")
            + dotSpaced
            + QStringLiteral("sin(")
            + QString(UnicodeChars::MinusSign)
            + QString::fromUtf8("pi²")
            + plus
            + QStringLiteral("2.5")
            + slash
            + QStringLiteral("cos(e))")
            + plus
            + QStringLiteral("4")
            + dotSpaced
            + QStringLiteral("tan(2)")
            + dotSpaced
            + QStringLiteral("5")
            + dotSpaced
            + QStringLiteral("tan(2)")
            + dotSpaced
            + QStringLiteral("6")
            + dotSpaced
            + QStringLiteral("tan(2)")
            + dotSpaced
            + QStringLiteral("7")
            + minus
            + QStringLiteral("1.23"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("−1/2/cos pi −1.345 sin(−pi^2+2.5/cos(e))  × 4 sin(−pi^2+2.5/cos(e))+ 4 tan(2) ×5 tan(2) ×6 tan 2 ×7 −1.23"),
        QString(UnicodeChars::MinusSign)
            + QStringLiteral("1")
            + slash
            + QStringLiteral("2")
            + slash
            + QStringLiteral("cos(")
            + QStringLiteral("pi)")
            + minus
            + QStringLiteral("5.38")
            + dotSpaced
            + QStringLiteral("sin²(")
            + QString(UnicodeChars::MinusSign)
            + QString::fromUtf8("pi²")
            + plus
            + QStringLiteral("2.5")
            + slash
            + QStringLiteral("cos(e))")
            + plus
            + QStringLiteral("840")
            + dotSpaced
            + QStringLiteral("tan³(2)")
            + minus
            + QStringLiteral("1.23"));
    ++eval_total_tests;
    eval->setExpression(QStringLiteral("-1+1e78+cos(pi)-1e78-1"));
    Quantity largeCancellationBase = eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tlarge cancellation base eval\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        const QString simplifiedLargeCancellationExpr =
            Evaluator::simplifyInterpretedExpression(eval->interpretedExpression());
        eval->setExpression(simplifiedLargeCancellationExpr);
        Quantity largeCancellationSimplified = eval->evalNoAssign();
        const QString simplifiedValue = DMath::format(largeCancellationSimplified, Format::Fixed());
        if (!eval->error().isEmpty() || simplifiedValue != QLatin1String("-3")) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tlarge cancellation simplified eval\t[NEW]" << endl
                 << "\tSimplified expression: " << simplifiedLargeCancellationExpr.toUtf8().constData() << endl
                 << "\tResult   : " << simplifiedValue.toUtf8().constData() << endl
                 << "\tExpected : -3" << endl;
        }
    }
    CHECK_DISPLAY_INTERPRETED(
        QString::fromUtf8("12×1/2/3/4×23+23−sin(2)+23 cos(23)"),
        QStringLiteral("12")
            + times
            + QStringLiteral("1")
            + divide
            + QStringLiteral("2")
            + divide
            + QStringLiteral("3")
            + divide
            + QStringLiteral("4")
            + times
            + QStringLiteral("23")
            + plus
            + QStringLiteral("23")
            + minus
            + QStringLiteral("sin(2)")
            + plus
            + QStringLiteral("23")
            + dotSpaced
            + QStringLiteral("cos(23)"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("x=1/2 sqrt(3)"),
        QStringLiteral("x")
            + equals
            + QStringLiteral("(1")
            + divide
            + QStringLiteral("2)")
            + dotSpaced
            + QStringLiteral("√(3)"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("gf(t)=t/2 sqrt(3)"),
        QStringLiteral("gf(t)")
            + equals
            + QStringLiteral("(t")
            + divide
            + QStringLiteral("2)")
            + dotSpaced
            + QStringLiteral("√(3)"));
}

void test_format()
{
    Settings* settings = Settings::instance();
    const char savedResultFormat = settings->resultFormat;

    CHECK_EVAL("bin(123)", "0b1111011");
    CHECK_EVAL("oct(123)", "0o173");
    CHECK_EVAL("hex(123)", "0x7B");
    CHECK_EVAL("sci(123)", "1.23e2");
    CHECK_EVAL("eng(123)", "123e0");
    CHECK_EVAL("sci(12341)", "1.2341e4");
    CHECK_EVAL("eng(12341)", "12.341e3");
    CHECK_EVAL("1+sci(123456.789)", "123457.789");
    CHECK_EVAL("sci(123456.789)+1", "123457.789");
    CHECK_EVAL("1+eng(123456.789)", "123457.789");
    CHECK_EVAL("eng(123456.789)+1", "123457.789");
    CHECK_EVAL("eng(0.000123456)", "123.456e-6");
    CHECK_EVAL("eng(0.000123456; -3)", "0.123456e-3");
    CHECK_EVAL("eng(0.000123456; -6)", "123.456e-6");
    CHECK_EVAL("eng(0.000123456; 0)", "0.000123456");
    CHECK_EVAL("eng(0.000123456; 3)", "0.000000123456e3");
    CHECK_EVAL("eng(0.000123456; 6)", "0.000000000123456e6");
    CHECK_EVAL("eng(0.000123456; -3)", "0.123456e-3");
    CHECK_EVAL("eng(0.000123456; -12)", "123456000e-12");
    // A power of ten works like its exponent.
    CHECK_EVAL("eng(0.000123456; 1e-3)", "0.123456e-3");
    CHECK_EVAL("eng(0.000123456; 0.001)", "0.123456e-3");
    CHECK_EVAL("eng(123456789.123456789; 1e-6)", "123456789123456.789e-6");
    CHECK_EVAL("eng(123456789.123456789; 1e6)", "123.456789123456789e6");
    CHECK_EVAL_FAIL("eng(0.000123456; 1e-4)");
    CHECK_EVAL("si(123)", "123");
    CHECK_EVAL("si(-0.5)", "-0.5");
    CHECK_EVAL("1+si(2)", "3");
    CHECK_EVAL("si(sci(123))", "1.23e2");
    CHECK_EVAL("sci(si(123))", "1.23e2");
    CHECK_EVAL_FAIL("si()");
    CHECK_EVAL_FAIL("si(1; 2)");
    CHECK_EVAL_FORMAT_EXACT("rat(0.5)", QStringLiteral("1") + slash + QStringLiteral("2"));
    CHECK_EVAL_FORMAT_EXACT("ratio(0.5)", QStringLiteral("1") + slash + QStringLiteral("2"));
    CHECK_EVAL_FORMAT_EXACT("rational(0.5)", QStringLiteral("1") + slash + QStringLiteral("2"));
    CHECK_EVAL_FORMAT_NO_SLASH("rat(exp(1))");

    CHECK_EVAL("binpad(15)", "0b00001111");
    CHECK_EVAL("hexpad(15)", "0x0F");
    CHECK_EVAL("octpad(15)", "0o017");

    CHECK_EVAL("binpad(1536)", "0b0000011000000000");
    CHECK_EVAL("hexpad(1536)", "0x0600");
    CHECK_EVAL("octpad(1536)", "0o003000");

    CHECK_EVAL("binpad(1536; 32)", "0b00000000000000000000011000000000");
    CHECK_EVAL("hexpad(1536; 32)", "0x00000600");
    CHECK_EVAL("octpad(1536; 32)", "0o00000003000");

    CHECK_EVAL("binpad(-5)", "-0b00000101");
    CHECK_EVAL("hexpad(-255; 16)", "-0x00FF");
    CHECK_EVAL("octpad(-9)", "-0o011");

    // Explicit widths below current representation should not truncate.
    CHECK_EVAL("binpad(255; 7)", "0b11111111");
    CHECK_EVAL("hexpad(255; 4)", "0xFF");
    CHECK_EVAL("octpad(511; 8)", "0o777");

    // Width rounding per radix digit size.
    CHECK_EVAL("binpad(5; 9)", "0b000000101");
    CHECK_EVAL("hexpad(5; 9)", "0x005");
    CHECK_EVAL("octpad(5; 9)", "0o005");
    CHECK_EVAL("octpad(9; 10)", "0o0011");

    // Zero and byte boundary transitions.
    CHECK_EVAL("binpad(0)", "0");
    CHECK_EVAL("hexpad(0)", "0");
    CHECK_EVAL("octpad(0)", "0");
    CHECK_EVAL("binpad(256)", "0b0000000100000000");
    CHECK_EVAL("hexpad(256)", "0x0100");
    CHECK_EVAL("octpad(256)", "0o000400");

    settings->resultFormat = 's';
    CHECK_EVAL("bin(23.45)", "0b10111.01110011001100110011");
    CHECK_EVAL("hex(23.45)", "0x17.73333333333333333333");
    CHECK_EVAL("oct(23.45)", "0o27.34631463146314631463");
    CHECK_EVAL("sci(23.45)", "2.345e1");
    CHECK_EVAL("eng(23.45)", "23.45e0");
    CHECK_EVAL("binpad(23)", "0b00010111");
    CHECK_EVAL("hexpad(23)", "0x17");
    CHECK_EVAL("octpad(23)", "0o027");

    settings->resultFormat = 'r';
    CHECK_EVAL("sci(23.45)", "2.345e1");
    CHECK_EVAL("eng(23.45)", "23.45e0");
    CHECK_EVAL("bin(23.45)", "0b10111.01110011001100110011");
    CHECK_EVAL("hex(23.45)", "0x17.73333333333333333333");
    CHECK_EVAL("oct(23.45)", "0o27.34631463146314631463");
    CHECK_EVAL("binpad(23)", "0b00010111");
    CHECK_EVAL("hexpad(23)", "0x17");
    CHECK_EVAL("octpad(23)", "0o027");
    settings->resultFormat = savedResultFormat;

    CHECK_EVAL_FAIL("binpad(1.5)");
    CHECK_EVAL_FAIL("binpad(1[metre])");
    CHECK_EVAL_FAIL("hexpad(1+j)");
    CHECK_EVAL_FAIL("hexpad(10; 0)");
    CHECK_EVAL_FAIL("octpad(10; -8)");
    CHECK_EVAL_FAIL("binpad(10; 3.5)");
    CHECK_EVAL_FAIL("binpad(10; 1e1000)");
    CHECK_EVAL_FAIL("eng(1; [metre])");
    CHECK_EVAL_FAIL("eng(1; 3.14)");
    CHECK_EVAL_FAIL("eng(0.000123456; -1)");
    CHECK_EVAL_FAIL("eng(0.000123456; -2)");
    CHECK_EVAL_FAIL("eng(0.000123456; -4)");
    CHECK_EVAL_FAIL("eng(0.000123456; 2)");

    CHECK_EVAL("expform(3+4j)", "5 · exp(i · 0.92729521800161223243)");
    CHECK_EVAL("rectform(3+4j)", "3+4i");
    CHECK_EVAL("trigform(3+4j)", "5 · (cos(0.92729521800161223243) + i · sin(0.92729521800161223243))");
    CHECK_EVAL("cisform(3+4j)", "5 · cis(0.92729521800161223243)");
    CHECK_EVAL_FORMAT_EXACT("phasorform(3+4j)", QString::fromUtf8("5 ∠ 0.92729521800161223243"));
    CHECK_EVAL("cis(pi)", "-1");

    const char savedComplexForm = settings->resultComplexForm;
    const char savedAngleUnit = settings->angleUnit;
    const char savedImaginaryUnit = settings->imaginaryUnit;

    const QString phasorOp(MathDsl::PhasorOp);
    const QString piOver2 = QStringLiteral("pi") + space + MathDsl::DivOp + space + QStringLiteral("2");
    const QString piOver4 = QStringLiteral("pi") + space + MathDsl::DivOp + space + QStringLiteral("4");
    settings->imaginaryUnit = 'i';
    CMath::setImaginaryUnitSymbol(QLatin1Char('i'));

    settings->angleUnit = 'r';
    Evaluator::instance()->initializeAngleUnits();
    CHECK_EVAL(QStringLiteral("3 ") + phasorOp + QStringLiteral(" pi"), "-3");
    CHECK_EVAL(QStringLiteral("3 ") + phasorOp + QStringLiteral(" (pi/2)"), "3i");
    CHECK_EVAL(QStringLiteral("3 ") + phasorOp + QString::fromUtf8(" 90°"), "3i");
    CHECK_EVAL(QStringLiteral("3 ") + phasorOp + QStringLiteral(" 200[gon]"), "-3");
    // A sign right after an operator is unary and keeps the unit with the angle.
    CHECK_EVAL(QStringLiteral("2 ") + phasorOp + QStringLiteral(" -90[deg]"), "-2i");
    CHECK_EVAL(QStringLiteral("2") + phasorOp + QStringLiteral("-90[deg]"), "-2i");
    CHECK_EVAL(QStringLiteral("2 ") + phasorOp + QStringLiteral(" +90[deg]"), "2i");
    CHECK_EVAL(QStringLiteral("2 ") + phasorOp + QStringLiteral(" -200[gon]"), "-2");
    CHECK_EVAL("2 * -45[deg] -> [deg]", u8"-90°");
    CHECK_EVAL(QStringLiteral("1 ") + phasorOp + QStringLiteral(" 90[deg] + 1 ") + phasorOp
               + QStringLiteral(" -90[deg]"), "0");
    // A phasor is a complex number, so it can be added to a plain number.
    CHECK_EVAL(QStringLiteral("10 ") + phasorOp + QStringLiteral(" 90[deg] + 5"), "5+10i");
    CHECK_EVAL(QStringLiteral("5 + 2 ") + phasorOp + QStringLiteral(" 90[deg]"), "5+2i");
    CHECK_EVAL(QStringLiteral("5 - 2 ") + phasorOp + QStringLiteral(" -90[deg]"), "5+2i");
    // A bare angle still cannot be added to a plain number.
    CHECK_EVAL_FAIL("2 - -45[deg]");
    CHECK_EVAL_FAIL("-45[deg] + 2");
    CHECK_EVAL_FAIL(QStringLiteral("10 ") + phasorOp + QStringLiteral(" 90[deg] + 45[deg]"));

    settings->angleUnit = 'd';
    Evaluator::instance()->initializeAngleUnits();
    CHECK_EVAL(QStringLiteral("3 ") + phasorOp + QStringLiteral(" 90"), "3i");
    CHECK_EVAL(QStringLiteral("2 * 3 ") + phasorOp + QStringLiteral(" 180"), "-6");
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("3") + phasorOp + QString::fromUtf8("90°"),
        QStringLiteral("3") + space + phasorOp + space + QString::fromUtf8("90°"));

    settings->resultComplexForm = ComplexForm::Phasor;
    settings->angleUnit = 'r';
    Evaluator::instance()->initializeAngleUnits();
    CHECK_EVAL_FORMAT_EXACT("1+1j", QString::fromUtf8("1.4142135623730950488 ∠ (") + piOver4 + QStringLiteral(")"));
    CHECK_EVAL_FORMAT_EXACT("rectform(1+1j)", QString::fromUtf8("1+1i"));
    CHECK_EVAL_FORMAT_EXACT("expform(1+1j)", QString::fromUtf8("1.4142135623730950488 · exp(i · ") + piOver4 + QStringLiteral(")"));
    CHECK_EVAL_FORMAT_EXACT("trigform(1+1j)", QString::fromUtf8("1.4142135623730950488 · (cos(") + piOver4 + QString::fromUtf8(") + i · sin(") + piOver4 + QStringLiteral("))"));
    CHECK_EVAL_FORMAT_EXACT("cisform(1+1j)", QString::fromUtf8("1.4142135623730950488 · cis(") + piOver4 + QStringLiteral(")"));
    CHECK_EVAL_FORMAT_EXACT("phasorform(1+1j)", QString::fromUtf8("1.4142135623730950488 ∠ (") + piOver4 + QStringLiteral(")"));

    settings->imaginaryUnit = 'j';
    CMath::setImaginaryUnitSymbol(QLatin1Char('j'));
    settings->resultComplexForm = ComplexForm::Cis;
    CHECK_EVAL_FORMAT_EXACT("sqrt(-1)", QString::fromUtf8("1 · cis(") + piOver2 + QStringLiteral(")"));
    settings->resultComplexForm = ComplexForm::Phasor;
    CHECK_EVAL_FORMAT_EXACT("sqrt(-1)", QString::fromUtf8("1 ∠ (") + piOver2 + QStringLiteral(")"));
    settings->resultComplexForm = ComplexForm::Exponential;
    CHECK_EVAL_FORMAT_EXACT("sqrt(-1)", QString::fromUtf8("1 · exp(j · ") + piOver2 + QStringLiteral(")"));
    settings->resultComplexForm = ComplexForm::Trigonometric;
    CHECK_EVAL_FORMAT_EXACT("sqrt(-1)", QString::fromUtf8("1 · (cos(") + piOver2 + QString::fromUtf8(") + j · sin(") + piOver2 + QStringLiteral("))"));

    settings->imaginaryUnit = 'i';
    CMath::setImaginaryUnitSymbol(QLatin1Char('i'));
    settings->resultComplexForm = ComplexForm::Phasor;
    settings->angleUnit = 'd';
    Evaluator::instance()->initializeAngleUnits();
    CHECK_EVAL_FORMAT_EXACT("1+1j", QString::fromUtf8("1.4142135623730950488 ∠ 45"));
    CHECK_EVAL_FORMAT_EXACT("expform(1+1j)", QString::fromUtf8("1.4142135623730950488 · exp(i · 0.78539816339744830962)"));
    CHECK_EVAL_FORMAT_EXACT("trigform(1+1j)", QString::fromUtf8("1.4142135623730950488 · (cos(45) + i · sin(45))"));
    CHECK_EVAL_FORMAT_EXACT("cisform(1+1j)", QString::fromUtf8("1.4142135623730950488 · cis(45)"));
    CHECK_EVAL("cis(180)", "-1");

    settings->angleUnit = 'g';
    Evaluator::instance()->initializeAngleUnits();
    CHECK_EVAL_FORMAT_EXACT("1+1j", QString::fromUtf8("1.4142135623730950488 ∠ 50"));

    settings->angleUnit = 't';
    Evaluator::instance()->initializeAngleUnits();
    CHECK_EVAL_FORMAT_EXACT("1+1j", QString::fromUtf8("1.4142135623730950488 ∠ 0.125"));
    settings->angleUnit = 'v';
    Evaluator::instance()->initializeAngleUnits();
    CHECK_EVAL_FORMAT_EXACT("1+1j", QString::fromUtf8("1.4142135623730950488 ∠ 0.125"));

    settings->resultComplexForm = savedComplexForm;
    settings->angleUnit = savedAngleUnit;
    settings->imaginaryUnit = savedImaginaryUnit;
    CMath::setImaginaryUnitSymbol(QChar(savedImaginaryUnit));
    Evaluator::instance()->initializeAngleUnits();
}

void test_result_rounding_mode_formatting()
{
    Settings* settings = Settings::instance();
    const char savedMode = settings->resultRoundingMode;

    auto checkFixed0 = [&](const char* label, const char* value, const char* expected) {
        ++eval_total_tests;
        QString formatted = NumberFormatter::format(
            Quantity(HNumber(value)), 'f', 0, false, 'c');
        formatted.replace(QString::fromUtf8("−"), "-");
        if (formatted != QString::fromUtf8(expected)) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << label << "\t[NEW]" << endl
                 << "\tResult   : " << formatted.toUtf8().constData() << endl
                 << "\tExpected : " << expected << endl;
        }
    };

    settings->resultRoundingMode = Settings::ResultRoundingHalfAwayFromZero;
    setRuntimeResultRoundingMode(settings->resultRoundingMode);
    checkFixed0("half-away +2.5", "2.5", "3");
    checkFixed0("half-away -2.5", "-2.5", "-3");
    // Values below one unit used to show as 0 even when they round to 1.
    checkFixed0("half-away +0.84", "0.84", "1");
    checkFixed0("half-away -0.84", "-0.84", "-1");
    checkFixed0("half-away +0.5", "0.5", "1");
    checkFixed0("half-away -0.5", "-0.5", "-1");
    checkFixed0("half-away +0.49", "0.49", "0");
    checkFixed0("half-away +0.09", "0.09", "0");
    CHECK_EVAL("round(2.5)", "3");
    CHECK_EVAL("round(2.5[m])", "3 metre");
    CHECK_EVAL("round(123.45[cm]; 1)", "123.5 cm");
    CHECK_EVAL("roundeven(2.5)", "2");
    CHECK_EVAL("roundeven(3.5)", "4");
    CHECK_EVAL("roundeven(2.5[m])", "2 metre");
    CHECK_EVAL("roundeven(124.5[cm])", "124 cm");

    settings->resultRoundingMode = Settings::ResultRoundingHalfEven;
    setRuntimeResultRoundingMode(settings->resultRoundingMode);
    checkFixed0("half-even +2.5", "2.5", "2");
    checkFixed0("half-even +3.5", "3.5", "4");
    checkFixed0("half-even -2.5", "-2.5", "-2");
    checkFixed0("half-even +0.5", "0.5", "0");
    checkFixed0("half-even -0.5", "-0.5", "0");
    checkFixed0("half-even +0.51", "0.51", "1");
    checkFixed0("half-even -0.84", "-0.84", "-1");
    CHECK_EVAL("round(2.5)", "3");
    CHECK_EVAL("round(2.5[m])", "3 metre");
    CHECK_EVAL("roundeven(-2.5)", "-2");

    settings->resultRoundingMode = Settings::ResultRoundingTowardZero;
    setRuntimeResultRoundingMode(settings->resultRoundingMode);
    checkFixed0("toward-zero +2.9", "2.9", "2");
    checkFixed0("toward-zero -2.9", "-2.9", "-2");
    checkFixed0("toward-zero +2.5", "2.5", "2");
    checkFixed0("toward-zero +0.99", "0.99", "0");
    checkFixed0("toward-zero -0.99", "-0.99", "0");
    CHECK_EVAL("trunc(2.9[m])", "2 metre");
    CHECK_EVAL("trunc(-2.9[m])", "-2 metre");
    CHECK_EVAL("trunc(123.45[cm]; 1)", "123.4 cm");

    settings->resultRoundingMode = Settings::ResultRoundingTowardPositiveInfinity;
    setRuntimeResultRoundingMode(settings->resultRoundingMode);
    checkFixed0("toward-plus-inf +2.1", "2.1", "3");
    checkFixed0("toward-plus-inf -2.1", "-2.1", "-2");
    checkFixed0("toward-plus-inf +0.01", "0.01", "1");
    checkFixed0("toward-plus-inf -0.99", "-0.99", "0");
    CHECK_EVAL("ceil(2.1[m])", "3 metre");
    CHECK_EVAL("ceil(-2.1[m])", "-2 metre");
    CHECK_EVAL("ceil(123.1[cm])", "124 cm");

    settings->resultRoundingMode = Settings::ResultRoundingTowardNegativeInfinity;
    setRuntimeResultRoundingMode(settings->resultRoundingMode);
    checkFixed0("toward-minus-inf +2.9", "2.9", "2");
    checkFixed0("toward-minus-inf -2.1", "-2.1", "-3");
    checkFixed0("toward-minus-inf +0.99", "0.99", "0");
    checkFixed0("toward-minus-inf -0.01", "-0.01", "-1");
    CHECK_EVAL("floor(2.9[m])", "2 metre");
    CHECK_EVAL("floor(-2.1[m])", "-3 metre");
    CHECK_EVAL("floor(123.9[cm])", "123 cm");

    settings->resultRoundingMode = savedMode;
    setRuntimeResultRoundingMode(savedMode);
}


void test_datetime()
{
    // NOTE We cannot test datetime() with only 1 argument as it depends on current timezone (and DST?)

    CHECK_EVAL("datetime(1538242871;    0)", "20180929.174111");
    CHECK_EVAL("datetime(1514761200;    1)", "20180101.000000");
    CHECK_EVAL("datetime(1514764800;   -1)", "20171231.230000");
    CHECK_EVAL("datetime(1551464695;13.75)", "20190302.080955");  // GMT +13:45
    CHECK_EVAL("datetime(1551464695; -3.5)", "20190301.145455");  // GMT -03:30
}

void test_epoch()
{
    // NOTE We avoid testing epoch() with only 1 argument because it depends on local timezone (and DST).
    CHECK_EVAL("epoch(20180929.174111; 0)", "1538242871");
    CHECK_EVAL("epoch(20180101.000000; 1)", "1514761200");
    CHECK_EVAL("epoch(20171231.230000; -1)", "1514764800");
    CHECK_EVAL("epoch(20190302.080955; 13.75)", "1551464695");
    CHECK_EVAL("epoch(20190301.145455; -3.5)", "1551464695");
}

void test_expression_operator_normalization()
{
    const QString normalized = EditorUtils::normalizeExpressionOperators(
        QString::fromUtf8("1＋2 8/4÷2 "
                          "9-4 9－4 9﹣4 9‐4 9‑4 9–4 9—4 9―4 9⁃4 "
                          "2∗3·4·5∙6*7⨉8⨯9✕10✖11 2**3*4"));
    const std::string normalizedStd = normalized.toStdString();
    ++eval_total_tests;
    DisplayErrorOnMismatch(__FILE__, __LINE__, "normalizeExpressionOperators",
                           normalizedStd,
                           "1+2 8⧸4⧸2 "
                           "9−4 9−4 9−4 9−4 9−4 9−4 9−4 9−4 9−4 "
                           "2×3×4×5×6×7×8×9×10×11 2^3×4",
                           eval_failed_tests, eval_new_failed_tests);

    const QStringList parsed = EditorUtils::parsePastedExpressions(
        QString::fromUtf8("1＋2\n"
                          "8/4\n"
                          "10÷2\n"
                          "9-4\n"
                          "9－4\n"
                          "9﹣4\n"
                          "9‐4\n"
                          "9‑4\n"
                          "9–4\n"
                          "9—4\n"
                          "9―4\n"
                          "9⁃4\n"
                          "2∗3\n"
                          "4·5\n\n"
                          "6✖7"));
    if (parsed.size() != 15
        || parsed.at(0) != QString::fromUtf8("1+2")
        || parsed.at(1) != QString::fromUtf8("8⧸4")
        || parsed.at(2) != QString::fromUtf8("10⧸2")
        || parsed.at(3) != QString::fromUtf8("9−4")
        || parsed.at(4) != QString::fromUtf8("9−4")
        || parsed.at(5) != QString::fromUtf8("9−4")
        || parsed.at(6) != QString::fromUtf8("9−4")
        || parsed.at(7) != QString::fromUtf8("9−4")
        || parsed.at(8) != QString::fromUtf8("9−4")
        || parsed.at(9) != QString::fromUtf8("9−4")
        || parsed.at(10) != QString::fromUtf8("9−4")
        || parsed.at(11) != QString::fromUtf8("9−4")
        || parsed.at(12) != QString::fromUtf8("2×3")
        || parsed.at(13) != QString::fromUtf8("4×5")
        || parsed.at(14) != QString::fromUtf8("6×7")) {
        ++eval_total_tests;
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tparsePastedExpressions\t[NEW]" << endl
             << "\tResult   : " << parsed.join("|").toUtf8().constData() << endl
             << "\tExpected : 1+2|8⧸4|10⧸2|"
                "9−4|9−4|9−4|9−4|9−4|9−4|9−4|9−4|9−4|"
                "2×3|4×5|6×7" << endl;
    } else {
        ++eval_total_tests;
    }

    const QString editorNormalized = EditorUtils::normalizeExpressionOperatorsForEditorInput(
        QString::fromUtf8("2**3 2·3 4·5 6*7 8/4 10÷2 9⧸3 𝜋 𝝅 𝞹 𝛑 Ω μ sqrt cbrt ∛ ∛8 asqrt cbrtfoo sum prod product"));
    const std::string editorNormalizedStd = editorNormalized.toStdString();
    ++eval_total_tests;
    DisplayErrorOnMismatch(__FILE__, __LINE__, "normalizeExpressionOperatorsForEditorInput",
                           editorNormalizedStd,
                           "2^3 2·3 4·5 6×7 8/4 10/2 9/3 π π π π Ω µ √ cbrt ∛ ∛8 asqrt cbrtfoo ∑ ∏ product",
                           eval_failed_tests, eval_new_failed_tests);

    const QString implicitMulWithLatinLetter =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QStringLiteral("2"), 1, QStringLiteral("a"));
    {
        const QString expected = QStringLiteral("a");
        ++eval_total_tests;
        if (implicitMulWithLatinLetter != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped implicit multiplication after digit (latin)\t[NEW]" << endl
                 << "\tResult   : " << implicitMulWithLatinLetter.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString implicitMulWithNonLatinLetter =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QString::fromUtf8("2"), 1, QString::fromUtf8("β"));
    {
        const QString expected = QString::fromUtf8("β");
        ++eval_total_tests;
        if (implicitMulWithNonLatinLetter != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped implicit multiplication after digit (non-latin)\t[NEW]" << endl
                 << "\tResult   : " << implicitMulWithNonLatinLetter.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString implicitMulWithSuperscriptDigit =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QString::fromUtf8("2³"), 2, QStringLiteral("x"));
    {
        const QString expected = QStringLiteral("x");
        ++eval_total_tests;
        if (implicitMulWithSuperscriptDigit != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped implicit multiplication after superscript digit\t[NEW]" << endl
                 << "\tResult   : " << implicitMulWithSuperscriptDigit.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString implicitMulWithOpeningParAfterDigit =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QStringLiteral("2"), 1, QStringLiteral("("));
    {
        const QString expected = QString(MathDsl::MulCrossWrapSp)
            + QString(MathDsl::MulCrossOp)
            + QString(MathDsl::MulCrossWrapSp)
            + QStringLiteral("(");
        ++eval_total_tests;
        if (implicitMulWithOpeningParAfterDigit != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped implicit multiplication before opening par after digit\t[NEW]" << endl
                 << "\tResult   : " << implicitMulWithOpeningParAfterDigit.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString implicitMulWithOpeningBracketAfterLetterAndSpaces =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QString::fromUtf8("β   "), 4, QStringLiteral("["));
    {
        const QString expected = QString(MathDsl::MulDotWrapSp)
            + QString(MathDsl::MulDotOp)
            + QString(MathDsl::MulDotWrapSp)
            + QStringLiteral("[");
        ++eval_total_tests;
        if (implicitMulWithOpeningBracketAfterLetterAndSpaces != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped implicit multiplication before opening bracket after non-latin letter and spaces\t[NEW]" << endl
                 << "\tResult   : " << implicitMulWithOpeningBracketAfterLetterAndSpaces.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString implicitMulWithOpeningParAfterSuperscriptAndSpaces =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QString::fromUtf8("2³   "), 5, QStringLiteral("("));
    {
        const QString expected = QString(MathDsl::MulCrossWrapSp)
            + QString(MathDsl::MulCrossOp)
            + QString(MathDsl::MulCrossWrapSp)
            + QStringLiteral("(");
        ++eval_total_tests;
        if (implicitMulWithOpeningParAfterSuperscriptAndSpaces != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped implicit multiplication before opening par after superscript and spaces\t[NEW]" << endl
                 << "\tResult   : " << implicitMulWithOpeningParAfterSuperscriptAndSpaces.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString implicitMulWithOpeningParAfterVariableSuperscript =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QString::fromUtf8("pi³"), 3, QStringLiteral("("));
    {
        const QString expected = QString(MathDsl::MulDotWrapSp)
            + QString(MathDsl::MulDotOp)
            + QString(MathDsl::MulDotWrapSp)
            + QStringLiteral("(");
        ++eval_total_tests;
        if (implicitMulWithOpeningParAfterVariableSuperscript != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped implicit multiplication before opening par after variable superscript\t[NEW]" << endl
                 << "\tResult   : " << implicitMulWithOpeningParAfterVariableSuperscript.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString noImplicitMulWithOpeningParAfterOperator =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QStringLiteral("2+"), 2, QStringLiteral("("));
    {
        const QString expected = QStringLiteral("(");
        ++eval_total_tests;
        if (noImplicitMulWithOpeningParAfterOperator != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\tno implicit multiplication before opening par after operator\t[NEW]" << endl
                 << "\tResult   : " << noImplicitMulWithOpeningParAfterOperator.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString noImplicitMulWithLetterAfterLetter =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QStringLiteral("ab"), 2, QStringLiteral("c"));
    {
        const QString expected = QStringLiteral("c");
        ++eval_total_tests;
        if (noImplicitMulWithLetterAfterLetter != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\tno implicit multiplication with letter typed after letter\t[NEW]" << endl
                 << "\tResult   : " << noImplicitMulWithLetterAfterLetter.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString noImplicitMulWithDigitAfterLetter =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QStringLiteral("a"), 1, QStringLiteral("2"));
    {
        const QString expected = QStringLiteral("2");
        ++eval_total_tests;
        if (noImplicitMulWithDigitAfterLetter != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\tno implicit multiplication with digit typed after letter\t[NEW]" << endl
                 << "\tResult   : " << noImplicitMulWithDigitAfterLetter.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString typedAdditionAfterDigit =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QStringLiteral("2"), 1, QStringLiteral("+"));
    {
        const QString expected = QString(MathDsl::AddWrap)
            + QString(MathDsl::AddOp)
            + QString(MathDsl::AddWrap);
        ++eval_total_tests;
        if (typedAdditionAfterDigit != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped addition after digit uses configured spacing\t[NEW]" << endl
                 << "\tResult   : " << typedAdditionAfterDigit.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString typedSubtractionAfterSuperscriptDigit =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QString::fromUtf8("2³"), 2, QString::fromUtf8("−"));
    {
        const QString expected = QString(MathDsl::SubWrapSp)
            + QString(MathDsl::SubOp)
            + QString(MathDsl::SubWrapSp);
        ++eval_total_tests;
        if (typedSubtractionAfterSuperscriptDigit != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped subtraction after superscript uses configured spacing\t[NEW]" << endl
                 << "\tResult   : " << typedSubtractionAfterSuperscriptDigit.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString typedDivisionAfterDigit =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QStringLiteral("2"), 1, QStringLiteral("/"));
    {
        const QString expected = QString(MathDsl::DivWrap)
            + QString(MathDsl::DivOp)
            + QString(MathDsl::DivWrap);
        ++eval_total_tests;
        if (typedDivisionAfterDigit != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped division after digit uses configured spacing\t[NEW]" << endl
                 << "\tResult   : " << typedDivisionAfterDigit.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString typedMultiplicationAfterDigit =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QStringLiteral("2"), 1, QString::fromUtf8("×"));
    {
        const QString expected = QString(MathDsl::MulCrossWrapSp)
            + QString(MathDsl::MulCrossOp)
            + QString(MathDsl::MulCrossWrapSp);
        ++eval_total_tests;
        if (typedMultiplicationAfterDigit != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped multiplication after digit uses configured spacing\t[NEW]" << endl
                 << "\tResult   : " << typedMultiplicationAfterDigit.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString typedAdditionAfterNonLatinLetterAndSpaces =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QString::fromUtf8("β   "), 4, QStringLiteral("+"));
    {
        const QString expected = QString(MathDsl::AddOp)
            + QString(MathDsl::AddWrap);
        ++eval_total_tests;
        if (typedAdditionAfterNonLatinLetterAndSpaces != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped addition after non-latin letter and spaces uses configured spacing\t[NEW]" << endl
                 << "\tResult   : " << typedAdditionAfterNonLatinLetterAndSpaces.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString typedDivisionAfterSuperscriptAndSpaces =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QString::fromUtf8("2³   "), 5, QStringLiteral("/"));
    {
        const QString expected = QString(MathDsl::DivOp)
            + QString(MathDsl::DivWrap);
        ++eval_total_tests;
        if (typedDivisionAfterSuperscriptAndSpaces != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped division after superscript and spaces uses configured spacing\t[NEW]" << endl
                 << "\tResult   : " << typedDivisionAfterSuperscriptAndSpaces.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString typedSubtractionAfterClosingParenAndSpaces =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QStringLiteral("(2)   "), 5, QString::fromUtf8("−"));
    {
        const QString expected = QString(MathDsl::SubOp)
            + QString(MathDsl::SubWrapSp);
        ++eval_total_tests;
        if (typedSubtractionAfterClosingParenAndSpaces != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped subtraction after closing paren and spaces uses configured spacing\t[NEW]" << endl
                 << "\tResult   : " << typedSubtractionAfterClosingParenAndSpaces.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString typedAdditionAfterClosingBracket =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QStringLiteral("[2]"), 3, QStringLiteral("+"));
    {
        const QString expected = QString(MathDsl::AddWrap)
            + QString(MathDsl::AddOp)
            + QString(MathDsl::AddWrap);
        ++eval_total_tests;
        if (typedAdditionAfterClosingBracket != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped addition after closing bracket uses configured spacing\t[NEW]" << endl
                 << "\tResult   : " << typedAdditionAfterClosingBracket.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString typedAdditionAfterLetter =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QStringLiteral("a"), 1, QStringLiteral("+"));
    {
        const QString expected = QString(MathDsl::AddWrap)
            + QString(MathDsl::AddOp)
            + QString(MathDsl::AddWrap);
        ++eval_total_tests;
        if (typedAdditionAfterLetter != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped addition after letter uses configured spacing\t[NEW]" << endl
                 << "\tResult   : " << typedAdditionAfterLetter.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString typedAdditionAfterTrailingSpace =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QStringLiteral("2 "), 2, QStringLiteral("+"));
    {
        const QString expected = QString(MathDsl::AddOp)
            + QString(MathDsl::AddWrap);
        ++eval_total_tests;
        if (typedAdditionAfterTrailingSpace != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped addition after trailing space avoids duplicate left space\t[NEW]" << endl
                 << "\tResult   : " << typedAdditionAfterTrailingSpace.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString scientificNotationWithLowerE =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QStringLiteral("2"), 1, QStringLiteral("e"));
    {
        const QString expected = QStringLiteral("e");
        ++eval_total_tests;
        if (scientificNotationWithLowerE != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped scientific notation lower e exception\t[NEW]" << endl
                 << "\tResult   : " << scientificNotationWithLowerE.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString scientificNotationWithUpperE =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QStringLiteral("2"), 1, QStringLiteral("E"));
    {
        const QString expected = QStringLiteral("E");
        ++eval_total_tests;
        if (scientificNotationWithUpperE != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped scientific notation upper E exception\t[NEW]" << endl
                 << "\tResult   : " << scientificNotationWithUpperE.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString inOperatorPrefixWithLowerI =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QStringLiteral("2"), 1, QStringLiteral("i"));
    {
        const QString expected = QStringLiteral("i");
        ++eval_total_tests;
        if (inOperatorPrefixWithLowerI != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped lower i stays next to the number\t[NEW]" << endl
                 << "\tResult   : " << inOperatorPrefixWithLowerI.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString inOperatorPrefixWithUpperI =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QStringLiteral("2"), 1, QStringLiteral("I"));
    {
        const QString expected = QStringLiteral("I");
        ++eval_total_tests;
        if (inOperatorPrefixWithUpperI != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped upper I stays next to the number\t[NEW]" << endl
                 << "\tResult   : " << inOperatorPrefixWithUpperI.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString inOperatorPrefixWithExistingSpace =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QStringLiteral("2 "), 2, QStringLiteral("i"));
    {
        const QString expected = QStringLiteral("i");
        ++eval_total_tests;
        if (inOperatorPrefixWithExistingSpace != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped in-operator prefix keeps existing spacing\t[NEW]" << endl
                 << "\tResult   : " << inOperatorPrefixWithExistingSpace.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    const QString plainIdentifierContinuationWithI =
        EditorUtils::adjustedTypedTextForImplicitMultiplicationAfterDigit(
            QStringLiteral("p"), 1, QStringLiteral("i"));
    {
        const QString expected = QStringLiteral("i");
        ++eval_total_tests;
        if (plainIdentifierContinuationWithI != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\ttyped i after identifier keeps plain identifier continuation\t[NEW]" << endl
                 << "\tResult   : " << plainIdentifierContinuationWithI.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    }

    ++eval_total_tests;
    if (!EditorUtils::shouldIgnoreTypedSpaceAfterDigit(QStringLiteral("2"), 1)
        || !EditorUtils::shouldIgnoreTypedSpaceAfterDigit(QStringLiteral("pi"), 2)
        || !EditorUtils::shouldIgnoreTypedSpaceAfterDigit(QStringLiteral("cos(3)"), 6)
        || !EditorUtils::shouldIgnoreTypedSpaceAfterDigit(QString::fromUtf8("2³"), 2)
        || EditorUtils::shouldIgnoreTypedSpaceAfterDigit(QStringLiteral("2+"), 2)) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tignore typed space after digit/superscript\t[NEW]" << endl
             << "\tResult   : mismatch" << endl
             << "\tExpected : true,true,true,true,false" << endl;
    }

    const QStringList parsedForEditor = EditorUtils::parsePastedExpressionsForEditorInput(
        QString::fromUtf8("2·3\n"
                          "4·5\n"
                          "6*7\n"
                          "8/4\n"
                          "10÷2\n"
                          "9⧸3\n"
                          "𝜋+1\n"
                          "𝝅+1\n"
                          "𝞹+1\n"
                          "𝛑+1\n"
                          "sqrt(4)\n"
                          "cbrt(8)\n"
                          "asqrt(4)"));
    if (parsedForEditor.size() != 13
        || parsedForEditor.at(0) != QString::fromUtf8("2·3")
        || parsedForEditor.at(1) != QString::fromUtf8("4·5")
        || parsedForEditor.at(2) != QString::fromUtf8("6×7")
        || parsedForEditor.at(3) != QString::fromUtf8("8/4")
        || parsedForEditor.at(4) != QString::fromUtf8("10/2")
        || parsedForEditor.at(5) != QString::fromUtf8("9/3")
        || parsedForEditor.at(6) != QString::fromUtf8("π+1")
        || parsedForEditor.at(7) != QString::fromUtf8("π+1")
        || parsedForEditor.at(8) != QString::fromUtf8("π+1")
        || parsedForEditor.at(9) != QString::fromUtf8("π+1")
        || parsedForEditor.at(10) != QString::fromUtf8("√(4)")
        || parsedForEditor.at(11) != QStringLiteral("cbrt(8)")
        || parsedForEditor.at(12) != QString::fromUtf8("asqrt(4)")) {
        ++eval_total_tests;
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tparsePastedExpressionsForEditorInput\t[NEW]" << endl
             << "\tResult   : " << parsedForEditor.join("|").toUtf8().constData() << endl
             << "\tExpected : 2·3|4·5|6×7|8/4|10/2|9/3|π+1|π+1|π+1|π+1|√(4)|cbrt(8)|asqrt(4)" << endl;
    } else {
        ++eval_total_tests;
    }

    const QString piDisplay = UnicodeChars::normalizePiForDisplay(
        QString::fromUtf8("pi 𝜋 𝝅 𝞹 𝛑 alpha_pi beta pi2 pi² -pi +pi/pi"));
    ++eval_total_tests;
    DisplayErrorOnMismatch(__FILE__, __LINE__, "normalizePiForDisplay",
                           piDisplay.toStdString(),
                           "π π π π π alpha_pi beta pi2 π² -π +π/π",
                           eval_failed_tests, eval_new_failed_tests);

    ++eval_total_tests;
    eval->setExpression(QString::fromUtf8("2pi pi^2"));
    eval->evalUpdateAns();
    const QString threadExpressionDisplay = UnicodeChars::normalizePiForDisplay(
        Evaluator::formatInterpretedExpressionForDisplay(eval->interpretedExpression(), eval));
    DisplayErrorOnMismatch(__FILE__, __LINE__, "normalizePiForDisplay thread expression",
                           threadExpressionDisplay.toStdString(),
                           "2 · π · π²",
                           eval_failed_tests, eval_new_failed_tests);

    ++eval_total_tests;
    QString ignoredTrailing;
    const bool ignoreTrailingPlus =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("1+2+"),
                                                             &ignoredTrailing);
    if (!ignoreTrailingPlus || ignoredTrailing != QString::fromUtf8("1+2")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken trailing plus\t[NEW]" << endl
             << "\tResult   : " << (ignoreTrailingPlus ? ignoredTrailing : QString("<none>")).toUtf8().constData()
             << endl
             << "\tExpected : 1+2" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool ignoreTrailingMultiPlus =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("1++++"),
                                                             &ignoredTrailing);
    if (!ignoreTrailingMultiPlus || ignoredTrailing != QString::fromUtf8("1")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken multi plus\t[NEW]" << endl
             << "\tResult   : " << (ignoreTrailingMultiPlus ? ignoredTrailing : QString("<none>")).toUtf8().constData()
             << endl
             << "\tExpected : 1" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool ignoreTrailingMultiMinus =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("2-------"),
                                                             &ignoredTrailing);
    if (!ignoreTrailingMultiMinus || ignoredTrailing != QString::fromUtf8("2")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken multi minus\t[NEW]" << endl
             << "\tResult   : " << (ignoreTrailingMultiMinus ? ignoredTrailing : QString("<none>")).toUtf8().constData()
             << endl
             << "\tExpected : 2" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool ignoreTrailingSingleMinus =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("1-"),
                                                             &ignoredTrailing);
    if (!ignoreTrailingSingleMinus || ignoredTrailing != QString::fromUtf8("1")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken single minus\t[NEW]" << endl
             << "\tResult   : " << (ignoreTrailingSingleMinus ? ignoredTrailing : QString("<none>")).toUtf8().constData()
             << endl
             << "\tExpected : 1" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool ignoreTrailingDoubleMinus =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("1--"),
                                                             &ignoredTrailing);
    if (!ignoreTrailingDoubleMinus || ignoredTrailing != QString::fromUtf8("1")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken double minus\t[NEW]" << endl
             << "\tResult   : " << (ignoreTrailingDoubleMinus ? ignoredTrailing : QString("<none>")).toUtf8().constData()
             << endl
             << "\tExpected : 1" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool ignoreTrailingTripleMinus =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("1---"),
                                                             &ignoredTrailing);
    if (!ignoreTrailingTripleMinus || ignoredTrailing != QString::fromUtf8("1")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken triple minus\t[NEW]" << endl
             << "\tResult   : " << (ignoreTrailingTripleMinus ? ignoredTrailing : QString("<none>")).toUtf8().constData()
             << endl
             << "\tExpected : 1" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool ignoreTrailingUnicodeMinus =
        EditorUtils::expressionWithoutIgnorableTrailingToken(
            QString::fromUtf8("1−−−"),
            &ignoredTrailing);
    if (!ignoreTrailingUnicodeMinus || ignoredTrailing != QString::fromUtf8("1")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken unicode minus\t[NEW]" << endl
             << "\tResult   : " << (ignoreTrailingUnicodeMinus ? ignoredTrailing : QString("<none>")).toUtf8().constData()
             << endl
             << "\tExpected : 1" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool ignoreTrailingMixedPlusMinusA =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("1++--++-"),
                                                             &ignoredTrailing);
    if (!ignoreTrailingMixedPlusMinusA || ignoredTrailing != QString::fromUtf8("1")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken mixed +/- A\t[NEW]" << endl
             << "\tResult   : " << (ignoreTrailingMixedPlusMinusA ? ignoredTrailing : QString("<none>")).toUtf8().constData()
             << endl
             << "\tExpected : 1" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool ignoreTrailingMixedPlusMinusB =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("1--+++-"),
                                                             &ignoredTrailing);
    if (!ignoreTrailingMixedPlusMinusB || ignoredTrailing != QString::fromUtf8("1")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken mixed +/- B\t[NEW]" << endl
             << "\tResult   : " << (ignoreTrailingMixedPlusMinusB ? ignoredTrailing : QString("<none>")).toUtf8().constData()
             << endl
             << "\tExpected : 1" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool ignoreTrailingSemicolon =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("average(2;3;4;"),
                                                             &ignoredTrailing);
    if (!ignoreTrailingSemicolon || ignoredTrailing != QString::fromUtf8("average(2;3;4")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken trailing semicolon\t[NEW]" << endl
             << "\tResult   : " << (ignoreTrailingSemicolon ? ignoredTrailing : QString("<none>")).toUtf8().constData()
             << endl
             << "\tExpected : average(2;3;4" << endl;
    }

    ignoredTrailing.clear();
    const bool ignoreTrailingSingleStar =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("1*"),
                                                             &ignoredTrailing);
    if (!ignoreTrailingSingleStar || ignoredTrailing != QString::fromUtf8("1")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken single star\t[NEW]" << endl
             << "\tResult   : " << (ignoreTrailingSingleStar ? ignoredTrailing : QString("<none>")).toUtf8().constData()
             << endl
             << "\tExpected : 1" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool ignoreTrailingDoubleStar =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("1**"),
                                                             &ignoredTrailing);
    if (!ignoreTrailingDoubleStar || ignoredTrailing != QString::fromUtf8("1")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken double star\t[NEW]" << endl
             << "\tResult   : " << (ignoreTrailingDoubleStar ? ignoredTrailing : QString("<none>")).toUtf8().constData()
             << endl
             << "\tExpected : 1" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool ignoreTrailingCaret =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("1^"),
                                                             &ignoredTrailing);
    if (!ignoreTrailingCaret || ignoredTrailing != QString::fromUtf8("1")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken caret\t[NEW]" << endl
             << "\tResult   : " << (ignoreTrailingCaret ? ignoredTrailing : QString("<none>")).toUtf8().constData()
             << endl
             << "\tExpected : 1" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool ignoreTrailingBackslash =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("3\\"),
                                                             &ignoredTrailing);
    if (!ignoreTrailingBackslash || ignoredTrailing != QString::fromUtf8("3")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken trailing backslash\t[NEW]" << endl
             << "\tResult   : " << (ignoreTrailingBackslash ? ignoredTrailing : QString("<none>")).toUtf8().constData()
             << endl
             << "\tExpected : 3" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool ignoreTrailingSinglePar =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("4("),
                                                             &ignoredTrailing);
    if (!ignoreTrailingSinglePar || ignoredTrailing != QString::fromUtf8("4")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken single parenthesis\t[NEW]" << endl
             << "\tResult   : " << (ignoreTrailingSinglePar ? ignoredTrailing : QString("<none>")).toUtf8().constData()
             << endl
             << "\tExpected : 4" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool ignoreTrailingMultiPar =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("5(((("),
                                                             &ignoredTrailing);
    if (!ignoreTrailingMultiPar || ignoredTrailing != QString::fromUtf8("5")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken multi parenthesis\t[NEW]" << endl
             << "\tResult   : " << (ignoreTrailingMultiPar ? ignoredTrailing : QString("<none>")).toUtf8().constData()
             << endl
             << "\tExpected : 5" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool ignoreTrailingDiv =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("3/"),
                                                             &ignoredTrailing);
    if (!ignoreTrailingDiv || ignoredTrailing != QString::fromUtf8("3")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken trailing slash\t[NEW]" << endl
             << "\tResult   : " << (ignoreTrailingDiv ? ignoredTrailing : QString("<none>")).toUtf8().constData()
             << endl
             << "\tExpected : 3" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool ignoreTrailingPar =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("5+cos pi ("),
                                                             &ignoredTrailing);
    if (!ignoreTrailingPar || ignoredTrailing != QString::fromUtf8("5+cos pi")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken trailing open parenthesis\t[NEW]" << endl
             << "\tResult   : " << (ignoreTrailingPar ? ignoredTrailing : QString("<none>")).toUtf8().constData()
             << endl
             << "\tExpected : 5+cos pi" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool rejectTrailingStar =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("1+2+*"),
                                                             &ignoredTrailing);
    if (rejectTrailingStar) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken reject +*\t[NEW]" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool rejectTrailingDoubleDiv =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("3//"),
                                                             &ignoredTrailing);
    if (rejectTrailingDoubleDiv) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken reject //\t[NEW]" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool rejectInvalidParen =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("5+cos pi ()"),
                                                             &ignoredTrailing);
    if (rejectInvalidParen) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken reject ()\t[NEW]" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool rejectTrailingTripleStar =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("1***"),
                                                             &ignoredTrailing);
    if (rejectTrailingTripleStar) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken reject ***\t[NEW]" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool rejectClosingParen =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("1)"),
                                                             &ignoredTrailing);
    if (rejectClosingParen) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken reject )\t[NEW]" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool rejectClosingParens =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("1)))"),
                                                             &ignoredTrailing);
    if (rejectClosingParens) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken reject )))\t[NEW]" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool rejectOnlyPlus =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("+"),
                                                             &ignoredTrailing);
    if (rejectOnlyPlus) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken reject +\t[NEW]" << endl;
    }

    ++eval_total_tests;
    ignoredTrailing.clear();
    const bool rejectOnlyMixedPlusMinus =
        EditorUtils::expressionWithoutIgnorableTrailingToken(QString::fromUtf8("-+-+-++--+"),
                                                             &ignoredTrailing);
    if (rejectOnlyMixedPlusMinus) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\texpressionWithoutIgnorableTrailingToken reject mixed +/- only\t[NEW]" << endl;
    }
}

void test_session_history_limit()
{
    Session defaultSession;
    ++eval_total_tests;
    if (defaultSession.historyLimit() != 1000) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tdefault history limit\t[NEW]" << endl;
    }

    Session session;
    session.setHistoryLimit(3);
    ++eval_total_tests;
    if (session.nextHistoryEntryReachesLimit()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\thistory limit warning before first entry\t[NEW]" << endl;
    }
    session.addHistoryEntry(HistoryEntry("1+1", Quantity(2)));
    session.addHistoryEntry(HistoryEntry("2+2", Quantity(4)));
    ++eval_total_tests;
    if (!session.nextHistoryEntryReachesLimit()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\thistory limit warning at final free slot\t[NEW]" << endl;
    }
    session.addHistoryEntry(HistoryEntry("3+3", Quantity(6)));
    ++eval_total_tests;
    if (session.nextHistoryEntryReachesLimit()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\thistory limit warning after limit reached\t[NEW]" << endl;
    }
    session.addHistoryEntry(HistoryEntry("4+4", Quantity(8)));
    session.addHistoryEntry(HistoryEntry("5+5", Quantity(10)));

    ++eval_total_tests;
    const QList<HistoryEntry> history = session.historyToList();
    if (history.size() != 3 || history.at(0).expr() != "3+3" || history.at(2).expr() != "5+5") {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\thistory trim on add\t[NEW]" << endl;
    }

    QJsonObject serializedSession;
    session.serialize(serializedSession);
    ++eval_total_tests;
    const QString serializedSchema =
        serializedSession.value(QLatin1String(SessionJsonKeys::Schema)).toString();
    const QString serializedId =
        serializedSession.value(QLatin1String(SessionJsonKeys::Id)).toString();
    if (serializedSession.value(QLatin1String(SessionJsonKeys::Limit)).toInt(-1) != 3
            || serializedSchema != QLatin1String(SessionJsonKeys::SchemaDialect)
            || serializedId != QLatin1String(SessionJsonKeys::SchemaId)
            || serializedSession.contains(QLatin1String("scheme"))) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tsession serializes schema metadata and history limit\t[NEW]" << endl;
    }

    session.setHistoryLimit(2);

    ++eval_total_tests;
    const QList<HistoryEntry> trimmedHistory = session.historyToList();
    if (trimmedHistory.size() != 2 || trimmedHistory.at(0).expr() != "4+4" || trimmedHistory.at(1).expr() != "5+5") {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\thistory trim on apply limit\t[NEW]" << endl;
    }

    QJsonObject json = sessionJson();
    QJsonArray histEntries;
    for (int i = 1; i <= 4; ++i) {
        QJsonObject entry;
        HistoryEntry(QString::number(i), Quantity(i)).serialize(entry);
        histEntries.append(entry);
    }
    json[QLatin1String(SessionJsonKeys::Limit)] = 2;
    json["history"] = histEntries;

    Session loaded;
    loaded.deSerialize(json, false);

    ++eval_total_tests;
    const QList<HistoryEntry> loadedHistory = loaded.historyToList();
    if (loaded.historyLimit() != 2
        || loadedHistory.size() != 2
        || loadedHistory.at(0).expr() != "3"
        || loadedHistory.at(1).expr() != "4") {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\thistory trim on deserialize\t[NEW]" << endl;
    }

    QJsonObject jsonWithCommentTail = sessionJson();
    QJsonArray histWithCommentTail;
    {
        QJsonObject entry;
        HistoryEntry("21", Quantity(21)).serialize(entry);
        histWithCommentTail.append(entry);
    }
    {
        QJsonObject entry;
        HistoryEntry("? foo", CMath::nan()).serialize(entry);
        histWithCommentTail.append(entry);
    }
    jsonWithCommentTail["history"] = histWithCommentTail;

    Session loadedWithCommentTail;
    loadedWithCommentTail.setHistoryLimit(0);
    loadedWithCommentTail.deSerialize(jsonWithCommentTail, false);

    ++eval_total_tests;
    if (!loadedWithCommentTail.hasVariable("ans")
        || DMath::format(loadedWithCommentTail.getVariable("ans").value(), Format::Fixed()) != "21") {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tans recovery on deserialize with comment tail\t[NEW]" << endl;
    }

    Session unlimited;
    unlimited.setHistoryLimit(0);
    for (int i = 0; i < 4; ++i)
        unlimited.addHistoryEntry(HistoryEntry(QString("u%1").arg(i), Quantity(i)));

    ++eval_total_tests;
    if (unlimited.historyToList().size() != 4) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\thistory unlimited mode\t[NEW]" << endl;
    }
}

void test_session_deserialize_without_history()
{
    Session source;
    Session restored;
    Evaluator* sourceEvaluator = source.evaluator();
    Evaluator* restoredEvaluator = restored.evaluator();

    source.addVariable(Variable("persistedVar", Quantity(42), Variable::UserDefined,
                                "Saved variable"));
    source.addUserFunction(UserFunction("persistedFunc", QStringList() << "x", "x+1"));
    source.addHistoryEntry(HistoryEntry("1+1", Quantity(2)));
    source.setEditorText("2+2");

    QJsonObject json;
    source.serialize(json);
    json.remove("history");

    restored.deSerialize(json, false);

    ++eval_total_tests;
    const bool hasVar = restored.hasVariable("persistedVar")
        && DMath::format(restored.getVariable("persistedVar").value(), Format::Fixed()) == "42";
    const bool hasVarDescription = restored.hasVariable("persistedVar")
        && restored.getVariable("persistedVar").description() == "Saved variable";
    const bool hasFunc = restored.hasUserFunction("persistedFunc");
    const bool omitsEditorText = restored.editorText().isEmpty();
    const bool hasNoHistory = restored.historyToList().isEmpty();
    if (!hasVar || !hasVarDescription || !hasFunc || !omitsEditorText || !hasNoHistory) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tsession deserialize without history keeps vars/functions\t[NEW]" << endl;
    }
    ++eval_total_tests;
    if (sourceEvaluator != source.evaluator() || restoredEvaluator != restored.evaluator()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tsession deserialize keeps evaluators session-owned\t[NEW]" << endl;
    }
}

void test_session_owns_distinct_evaluator_state()
{
    Session left;
    Session right;

    left.evaluator()->setExpression(QStringLiteral("left_only = 11"));
    left.evaluator()->evalUpdateAns();
    right.evaluator()->setExpression(QStringLiteral("right_only = 22"));
    right.evaluator()->evalUpdateAns();

    ++eval_total_tests;
    if (left.evaluator() == right.evaluator()
            || !left.evaluator()->hasVariable(QStringLiteral("left_only"))
            || left.evaluator()->hasVariable(QStringLiteral("right_only"))
            || !right.evaluator()->hasVariable(QStringLiteral("right_only"))
            || right.evaluator()->hasVariable(QStringLiteral("left_only"))) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tsessions own isolated evaluators\t[NEW]" << endl;
    }
}

void test_session_globals_deserialize_preserves_existing_definitions()
{
    Settings* settings = Settings::instance();
    const QString previousDefinitions = settings->startupUserDefinitions;
    settings->startupUserDefinitions.clear();

    QJsonObject sessionWithGlobals = sessionJson();
    sessionWithGlobals[QLatin1String(SessionJsonKeys::Session)] = QStringLiteral("Untitled-1");
    QJsonArray globals;
    globals.append(QStringLiteral("global_var=42"));
    sessionWithGlobals[QLatin1String(SessionJsonKeys::Globals)] = globals;

    Session first;
    first.deSerialize(sessionWithGlobals, false);

    QJsonObject sessionWithEmptyGlobals = sessionJson();
    sessionWithEmptyGlobals[QLatin1String(SessionJsonKeys::Session)] = QStringLiteral("Untitled-2");
    sessionWithEmptyGlobals[QLatin1String(SessionJsonKeys::Globals)] = QJsonArray();

    Session second;
    second.deSerialize(sessionWithEmptyGlobals, false);

    ++eval_total_tests;
    if (settings->startupUserDefinitions != QStringLiteral("global_var=42")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tsession empty globals do not clear loaded globals\t[NEW]" << endl
             << "\tActual   : " << settings->startupUserDefinitions.toUtf8().constData() << endl
             << "\tExpected : global_var=42" << endl;
    }

    QJsonObject sessionWithOtherGlobals = sessionJson();
    sessionWithOtherGlobals[QLatin1String(SessionJsonKeys::Session)] = QStringLiteral("Untitled-3");
    QJsonArray otherGlobals;
    otherGlobals.append(QStringLiteral("other_global=24"));
    sessionWithOtherGlobals[QLatin1String(SessionJsonKeys::Globals)] = otherGlobals;

    Session third;
    third.deSerialize(sessionWithOtherGlobals, false);

    ++eval_total_tests;
    if (settings->startupUserDefinitions != QStringLiteral("global_var=42")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tsession globals do not replace existing startup definitions\t[NEW]" << endl
             << "\tActual   : " << settings->startupUserDefinitions.toUtf8().constData() << endl
             << "\tExpected : global_var=42" << endl;
    }

    settings->startupUserDefinitions = previousDefinitions;
}

void test_session_deserialize_rejects_invalid_schema_without_mutating()
{
    Session session;
    session.addHistoryEntry(HistoryEntry("1+1", Quantity(2)));
    session.addVariable(Variable("kept", Quantity(7), Variable::UserDefined));
    session.setEditorText("kept editor");

    QJsonObject invalid;
    invalid[QLatin1String(SessionJsonKeys::Schema)] =
        QLatin1String(SessionJsonKeys::SchemaDialect);
    invalid[QLatin1String(SessionJsonKeys::Id)] =
        QStringLiteral("https://speedcrunch.org/schemas/session-v2.schema.json");
    invalid[QLatin1String(SessionJsonKeys::History)] = QJsonArray();
    invalid[QLatin1String(SessionJsonKeys::Variables)] = QJsonArray();

    const int deserializeResult = session.deSerialize(invalid, false);

    ++eval_total_tests;
    const bool historyKept = session.historySize() == 1
        && session.historyEntryAt(0).expr() == QStringLiteral("1+1");
    const bool variableKept = session.hasVariable(QStringLiteral("kept"))
        && DMath::format(session.getVariable(QStringLiteral("kept")).value(), Format::Fixed()) == "7";
    if (deserializeResult != false
            || !historyKept
            || !variableKept
            || session.editorText() != QStringLiteral("kept editor")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tsession deserialize rejects invalid schema without mutating\t[NEW]" << endl;
    }

    QJsonObject obsolete = sessionJson();
    obsolete[QLatin1String("scheme")] = 1;
    obsolete[QLatin1String(SessionJsonKeys::History)] = QJsonArray();
    obsolete[QLatin1String(SessionJsonKeys::Variables)] = QJsonArray();

    const int obsoleteResult = session.deSerialize(obsolete, false);

    ++eval_total_tests;
    const bool historyStillKept = session.historySize() == 1
        && session.historyEntryAt(0).expr() == QStringLiteral("1+1");
    const bool variableStillKept = session.hasVariable(QStringLiteral("kept"))
        && DMath::format(session.getVariable(QStringLiteral("kept")).value(), Format::Fixed()) == "7";
    if (obsoleteResult != false
            || !historyStillKept
            || !variableStillKept
            || session.editorText() != QStringLiteral("kept editor")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tsession deserialize rejects obsolete scheme key without mutating\t[NEW]" << endl;
    }
}

void test_function_usage_tooltip()
{
    auto checkTooltip = [](const QString& expression,
                           int cursorPosition,
                           const QString& expected,
                           const char* label)
    {
        ++eval_total_tests;
        const QString actual = FunctionTooltipUtils::activeFunctionUsageTooltip(
            eval, expression, cursorPosition);
        if (actual != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << label << "\t[NEW]" << endl
                 << "\tActual   : " << actual.toUtf8().constData() << endl
                 << "\tExpected : " << expected.toUtf8().constData() << endl;
        }
    };

    checkTooltip(
        "gcd(",
        4,
        "<b>gcd</b>(<b>n<sub>1</sub></b>; n<sub>2</sub>; ...)",
        "tooltip shows built-in usage with HTML subscript"
    );

    checkTooltip(
        "gcd(3;",
        6,
        "<b>gcd</b>(n<sub>1</sub>; <b>n<sub>2</sub></b>; ...)",
        "tooltip highlights second parametre after first separator"
    );

    checkTooltip(
        "gcd(3;4;",
        8,
        "<b>gcd</b>(n<sub>1</sub>; n<sub>2</sub>; <b>...</b>)",
        "tooltip highlights variadic placeholder when typing further arguments"
    );

    checkTooltip(
        "gcd(abs(3);",
        11,
        "<b>gcd</b>(n<sub>1</sub>; <b>n<sub>2</sub></b>; ...)",
        "tooltip tracks outer function in nested calls"
    );

    checkTooltip(
        "lcm(",
        4,
        "<b>lcm</b>(<b>n<sub>1</sub></b>; n<sub>2</sub>; ...)",
        "tooltip shows usage for lcm"
    );

    checkTooltip(
        "lcm",
        3,
        "<b>lcm</b>(<b>n<sub>1</sub></b>; n<sub>2</sub>; ...)",
        "tooltip shows usage when cursor is after typed function name"
    );

    checkTooltip(
        "mass()",
        5,
        "<b>mass</b>(<b>mol</b>; formula)",
        "tooltip shows usage when cursor is inside empty function call"
    );

    checkTooltip(
        "mass()",
        6,
        "<b>mass</b>(<b>mol</b>; formula)",
        "tooltip shows usage at closing parenthesis boundary of empty function call"
    );

    checkTooltip(
        "sum(",
        4,
        "<b>sum</b>(<b>lower</b>; upper; expression)<br><b>sum</b>(<b>list-or-matrix</b>)",
        "tooltip shows each form of sum on its own line"
    );

    checkTooltip(
        "prod(1;5;",
        9,
        "<b>prod</b>(lower; upper; <b>expression</b>)<br><b>prod</b>(list-or-matrix)",
        "tooltip highlights only forms that have the current argument"
    );

    checkTooltip(
        "2+3",
        3,
        "",
        "no tooltip outside function calls"
    );

    eval->setExpression("fff(pao;barro;gis)=pao+barro+gis");
    eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tsetup user function for tooltip\t[NEW]" << endl
             << "\tError: " << eval->error().toUtf8().constData() << endl;
        return;
    }

    checkTooltip(
        "fff(1;",
        6,
        "<b>fff</b>(pao;<b>barro</b>;gis)",
        "tooltip highlights current user-function parametre"
    );

    checkTooltip("sec(", 4, "<b>sec</b>(<b>x</b>)", "sec tooltip has no extra parenthesis");

    // Every built-in usage keeps its parentheses balanced.
    for (const QString& identifier : FunctionRepo::instance()->getIdentifiers()) {
        ++eval_total_tests;
        const QString usage = FunctionRepo::instance()->find(identifier)->usage();
        int depth = 0;
        for (const QChar ch : usage) {
            if (ch == MathDsl::GroupStart)
                ++depth;
            else if (ch == MathDsl::GroupEnd && --depth < 0)
                break;
        }
        if (depth != 0) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tunbalanced usage for " << qPrintable(identifier)
                 << ": " << qPrintable(usage) << "\t[NEW]" << endl;
        }
    }
}

void test_grouped_numeric_literal_display_format()
{
    Settings* settings = Settings::instance();
    const Settings::NumberFormatStyle oldNumberFormatStyle = settings->numberFormatStyle;
    const bool oldDigitGroupingIntegerPartOnly = settings->digitGroupingIntegerPartOnly;
    struct GroupingCase {
        Settings::NumberFormatStyle style;
        QString separator;
        bool indian;
    };
    const GroupingCase cases[] = {
        {Settings::NumberFormatThreeDigitCommaDot, QStringLiteral(","), false},
        {Settings::NumberFormatThreeDigitUnderscoreDot, QStringLiteral("_"), false},
        {Settings::NumberFormatIndianCommaDot, QStringLiteral(","), true}
    };

    for (const auto& groupingCase : cases) {
        settings->numberFormatStyle = groupingCase.style;
        settings->applyNumberFormatStyle();
        settings->digitGroupingIntegerPartOnly = false;

        ++eval_total_tests;
        const QString groupedLiteral =
            DisplayFormatUtils::applyDigitGroupingForDisplay(QStringLiteral("234936"));
        const QString expectedLiteral = groupingCase.indian
            ? QString(QStringLiteral("2") + groupingCase.separator
                      + QStringLiteral("34") + groupingCase.separator
                      + QStringLiteral("936"))
            : QString(QStringLiteral("234") + groupingCase.separator + QStringLiteral("936"));
        if (groupedLiteral != expectedLiteral) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tgroup numeric literal for display\t[NEW]" << endl
                 << "\tStyle    : " << static_cast<int>(groupingCase.style) << endl
                 << "\tResult   : " << groupedLiteral.toUtf8().constData() << endl
                 << "\tExpected : " << expectedLiteral.toUtf8().constData() << endl;
        }

        ++eval_total_tests;
        const QString groupedFractional =
            DisplayFormatUtils::applyDigitGroupingForDisplay(QStringLiteral("12345.6789"));
        const QString expectedFractional =
            (groupingCase.indian
                ? QStringLiteral("12") + groupingCase.separator + QStringLiteral("345.")
                : QStringLiteral("12") + groupingCase.separator + QStringLiteral("345."))
            + QStringLiteral("678") + groupingCase.separator + QStringLiteral("9");
        if (groupedFractional != expectedFractional) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tgroup fractional when integer-only is off\t[NEW]" << endl
                 << "\tStyle    : " << static_cast<int>(groupingCase.style) << endl
                 << "\tResult   : " << groupedFractional.toUtf8().constData() << endl
                 << "\tExpected : " << expectedFractional.toUtf8().constData() << endl;
        }

        settings->digitGroupingIntegerPartOnly = true;
        ++eval_total_tests;
        const QString groupedIntegerOnly =
            DisplayFormatUtils::applyDigitGroupingForDisplay(QStringLiteral("12345.6789"));
        const QString expectedIntegerOnly = QStringLiteral("12") + groupingCase.separator + QStringLiteral("345.6789");
        if (groupedIntegerOnly != expectedIntegerOnly) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tkeep fractional ungrouped when integer-only is on\t[NEW]" << endl
                 << "\tStyle    : " << static_cast<int>(groupingCase.style) << endl
                 << "\tResult   : " << groupedIntegerOnly.toUtf8().constData() << endl
                 << "\tExpected : " << expectedIntegerOnly.toUtf8().constData() << endl;
        }

        settings->digitGroupingIntegerPartOnly = false;
        eval->setExpression("234234+234+234+234");
        const Quantity value = eval->evalUpdateAns();
        ++eval_total_tests;
        if (!eval->error().isEmpty()) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate grouped dedup baseline\t[NEW]" << endl
                 << "\tStyle    : " << static_cast<int>(groupingCase.style) << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
        } else {
            const QString groupedResult =
                DisplayFormatUtils::applyDigitGroupingForDisplay(NumberFormatter::format(value));
            if (groupedResult != expectedLiteral) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << __FILE__ << "[" << __LINE__ << "]\tgrouped literal matches formatted result\t[NEW]" << endl
                     << "\tStyle    : " << static_cast<int>(groupingCase.style) << endl
                     << "\tLiteral  : " << expectedLiteral.toUtf8().constData() << endl
                     << "\tResult   : " << groupedResult.toUtf8().constData() << endl;
            }
        }
    }

    settings->numberFormatStyle = oldNumberFormatStyle;
    settings->applyNumberFormatStyle();
    settings->digitGroupingIntegerPartOnly = oldDigitGroupingIntegerPartOnly;
}

void test_pasted_standalone_numeric_literal_reformatting()
{
    Settings* settings = Settings::instance();
    const Settings::NumberFormatStyle oldStyle = settings->numberFormatStyle;
    const bool oldIntegerOnly = settings->digitGroupingIntegerPartOnly;

    settings->numberFormatStyle = Settings::NumberFormatNoGroupingDot;
    settings->applyNumberFormatStyle();
    settings->digitGroupingIntegerPartOnly = true;

    QString formatted;

    ++eval_total_tests;
    const bool okFlatDotDecimal =
        NumberFormatter::tryFormatStandaloneNumericLiteralForDisplay(
            QStringLiteral("15.999"), &formatted);
    if (!okFlatDotDecimal || formatted != QStringLiteral("15.999")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\tpreserve decimal dot in no-grouping dot style paste\t[NEW]" << endl
             << "\tResult   : " << (okFlatDotDecimal ? formatted : QString("<invalid>")).toUtf8().constData() << endl
             << "\tExpected : 15.999" << endl;
    }

    settings->numberFormatStyle = Settings::NumberFormatNoGroupingComma;
    settings->applyNumberFormatStyle();
    settings->digitGroupingIntegerPartOnly = true;

    ++eval_total_tests;
    const bool okFlatCommaDecimal =
        NumberFormatter::tryFormatStandaloneNumericLiteralForDisplay(
            QStringLiteral("15,999"), &formatted);
    if (!okFlatCommaDecimal || formatted != QStringLiteral("15,999")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\tpreserve decimal comma in no-grouping comma style paste\t[NEW]" << endl
             << "\tResult   : " << (okFlatCommaDecimal ? formatted : QString("<invalid>")).toUtf8().constData() << endl
             << "\tExpected : 15,999" << endl;
    }

    settings->numberFormatStyle = Settings::NumberFormatThreeDigitDotComma;
    settings->applyNumberFormatStyle();
    settings->digitGroupingIntegerPartOnly = true;

    ++eval_total_tests;
    const bool okUsGrouped =
        NumberFormatter::tryFormatStandaloneNumericLiteralForDisplay(
            QStringLiteral("1,234,567.890123"), &formatted);
    if (!okUsGrouped || formatted != QStringLiteral("1.234.567,890123")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\tformat pasted standalone grouped decimal\t[NEW]" << endl
             << "\tResult   : " << (okUsGrouped ? formatted : QString("<invalid>")).toUtf8().constData() << endl
             << "\tExpected : 1.234.567,890123" << endl;
    }

    ++eval_total_tests;
    const bool okPlain =
        NumberFormatter::tryFormatStandaloneNumericLiteralForDisplay(
            QStringLiteral("-1234567.890123"), &formatted);
    if (!okPlain || formatted != QStringLiteral("-1.234.567,890123")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\tformat pasted standalone plain decimal\t[NEW]" << endl
             << "\tResult   : " << (okPlain ? formatted : QString("<invalid>")).toUtf8().constData() << endl
             << "\tExpected : -1.234.567,890123" << endl;
    }

    ++eval_total_tests;
    const bool okExpression =
        NumberFormatter::tryFormatStandaloneNumericLiteralForDisplay(
            QStringLiteral("1,234+5"), &formatted);
    if (okExpression) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\tdo not treat expressions as standalone numeric literal\t[NEW]" << endl
             << "\tResult   : " << formatted.toUtf8().constData() << endl
             << "\tExpected : <invalid>" << endl;
    }

    ++eval_total_tests;
    const bool okUpperExponent =
        NumberFormatter::tryFormatStandaloneNumericLiteralForDisplay(
            QStringLiteral("1.23E+45"), &formatted);
    if (!okUpperExponent || formatted != QStringLiteral("1,23e+45")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\tnormalize standalone numeric exponent marker to lower e\t[NEW]" << endl
             << "\tResult   : " << (okUpperExponent ? formatted : QString("<invalid>")).toUtf8().constData() << endl
             << "\tExpected : 1,23e+45" << endl;
    }

    settings->numberFormatStyle = oldStyle;
    settings->applyNumberFormatStyle();
    settings->digitGroupingIntegerPartOnly = oldIntegerOnly;
}

void test_display_root_aliases_for_result_lines()
{
    ++eval_total_tests;
    const QString sqrtDisplay =
        DisplayFormatUtils::applyDigitGroupingForDisplay(QStringLiteral("sqrt(2)/2"));
    if (sqrtDisplay != QString::fromUtf8("√(2) / 2")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tformat sqrt alias for display\t[NEW]" << endl
             << "\tResult   : " << sqrtDisplay.toUtf8().constData() << endl
             << "\tExpected : √(2) / 2" << endl;
    }

    ++eval_total_tests;
    const QString cbrtDisplay =
        DisplayFormatUtils::applyDigitGroupingForDisplay(QStringLiteral("cbrt(8)"));
    if (cbrtDisplay != QStringLiteral("cbrt(8)")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tformat cbrt alias for display\t[NEW]" << endl
             << "\tResult   : " << cbrtDisplay.toUtf8().constData() << endl
             << "\tExpected : cbrt(8)" << endl;
    }

    ++eval_total_tests;
    const QString cubeRootDisplay =
        DisplayFormatUtils::applyDigitGroupingForDisplay(QString::fromUtf8("∛(8)"));
    if (cubeRootDisplay != QStringLiteral("cbrt(8)")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tformat ∛ as cbrt for display\t[NEW]" << endl
             << "\tResult   : " << cubeRootDisplay.toUtf8().constData() << endl
             << "\tExpected : cbrt(8)" << endl;
    }

    ++eval_total_tests;
    const QString untouchedIdentifier =
        DisplayFormatUtils::applyDigitGroupingForDisplay(QStringLiteral("asqrt(2)+cbrtfoo(8)"));
    if (untouchedIdentifier != QStringLiteral("asqrt(2) + cbrtfoo(8)")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tdo not rewrite root-like identifiers\t[NEW]" << endl
             << "\tResult   : " << untouchedIdentifier.toUtf8().constData() << endl
             << "\tExpected : asqrt(2) + cbrtfoo(8)" << endl;
    }
}

void test_display_spacing_stability_for_unit_conversion()
{
    ++eval_total_tests;
    const QString input =
        QStringLiteral("3")
        + QString(MathDsl::QuantSp)
        + QString::fromUtf8("[kg·m²/s⁴] → [kg·m²/s⁴]");
    const QString output = DisplayFormatUtils::applyDigitGroupingForDisplay(input);
    if (output != input) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tunit conversion display stability\t[NEW]" << endl
             << "\tResult   : " << output.toUtf8().constData() << endl
             << "\tExpected : " << input.toUtf8().constData() << endl;
    }
}

void test_display_conversion_with_unicode_spaces_and_cross_units()
{
    ++eval_total_tests;
    const QString expr = QString::fromUtf8("3 [kg×m²/s⁴] → [kg×m²/s⁴]");

    eval->setExpression(eval->autoFix(expr));
    eval->evalUpdateAns();
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tunicode conversion display\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        return;
    }

    const QString interpreted = eval->interpretedExpression();
    const QString displayed = DisplayFormatUtils::applyDigitGroupingForDisplay(
        Evaluator::formatInterpretedExpressionForDisplay(interpreted, eval));
    const QString expected = QStringLiteral("3")
        + QString(MathDsl::QuantSp)
        + QString::fromUtf8("[kg·m²/s⁴] → kg·m²/s⁴");

    if (displayed != expected) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tunicode conversion display\t[NEW]" << endl
             << "\tDisplayed : " << displayed.toUtf8().constData() << endl
             << "\tExpected  : " << expected.toUtf8().constData() << endl
             << "\tDisplayed code points: " << toCodePointList(displayed) << endl
             << "\tExpected  code points: " << toCodePointList(expected) << endl;
    }

    ++eval_total_tests;
    const QString simplifiedDisplayed = DisplayFormatUtils::applyDigitGroupingForDisplay(
        Evaluator::formatInterpretedExpressionSimplifiedForDisplay(interpreted, eval));
    const bool corrupted = simplifiedDisplayed.contains(QStringLiteral("//"))
        || simplifiedDisplayed.contains(QStringLiteral("··"))
        || hasSpacedOperatorsInsideUnitBrackets(simplifiedDisplayed);
    if (corrupted) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tunicode conversion simplified display\t[NEW]" << endl
             << "\tSimplified: " << simplifiedDisplayed.toUtf8().constData() << endl
             << "\tSimplified code points: " << toCodePointList(simplifiedDisplayed) << endl;
    }
}

void test_preserve_brackets_for_displayed_conversion_target()
{
    ++eval_total_tests;
    const QString source = QString::fromUtf8("3[kg·m²/s⁴] -> [kg·m²/s⁴]");
    const QString interpretedDisplayed = QStringLiteral("3")
        + QString(MathDsl::QuantSp)
        + QString::fromUtf8("[kg·m²/s⁴] → kg·m²/s⁴");
    const QString expected = QStringLiteral("3")
        + QString(MathDsl::QuantSp)
        + QString::fromUtf8("[kg·m²/s⁴] → [kg·m²/s⁴]");

    const QString preserved = DisplayFormatUtils::preserveConversionTargetBracketsForDisplay(
        interpretedDisplayed, source);
    if (preserved != expected) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tpreserve conversion target brackets\t[NEW]" << endl
             << "\tResult   : " << preserved.toUtf8().constData() << endl
             << "\tExpected : " << expected.toUtf8().constData() << endl;
    }
}

void test_preserve_brackets_for_displayed_conversion_target_without_source_hint()
{
    ++eval_total_tests;
    const QString source = QString::fromUtf8("3[m] -> km");
    const QString interpretedDisplayed = QStringLiteral("3")
        + QString(MathDsl::QuantSp)
        + QString::fromUtf8("[m] → km");
    const QString expected = QStringLiteral("3")
        + QString(MathDsl::QuantSp)
        + QString::fromUtf8("[m] → [km]");

    const QString preserved = DisplayFormatUtils::preserveConversionTargetBracketsForDisplay(
        interpretedDisplayed, source);
    if (preserved != expected) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tpreserve conversion target brackets without source hint\t[NEW]" << endl
             << "\tResult   : " << preserved.toUtf8().constData() << endl
             << "\tExpected : " << expected.toUtf8().constData() << endl;
    }
}

void test_result_display_preserves_conversion_target_brackets()
{
    Session* session = evalSession;
    session->clearHistory();
    session->addHistoryEntry(HistoryEntry(
        QString::fromUtf8("3 [m] → [km]"),
        Quantity(3) / Quantity(1000),
        QString::fromUtf8("3[m]→km")));

    TestableResultDisplay display;
    display.resize(800, 600);
    display.refresh();

    ++eval_total_tests;
    const QString displayed = display.document()->findBlockByNumber(0).text();
    const QString expected = QStringLiteral("3")
        + QString(MathDsl::QuantSp)
        + QString::fromUtf8("[m] → [km]");
    if (displayed != expected) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tresult display preserve conversion target brackets\t[NEW]" << endl
             << "\tDisplayed: " << displayed.toUtf8().constData() << endl
             << "\tExpected : " << expected.toUtf8().constData() << endl;
    }

    session->clearHistory();
}

void test_result_display_preserves_converted_sexagesimal_expression_line()
{
    Settings* settings = Settings::instance();
    const char oldAngleUnit = settings->angleUnit;
    settings->angleUnit = 'r';
    Evaluator::instance()->initializeAngleUnits();

    const QString expression = QString::fromUtf8("179°59′59″ → [rad]");
    eval->setExpression(expression);
    eval->evalUpdateAns();

    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate converted sexagesimal expression display\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        const QString displayed = ResultLineFormatUtils::formattedExpressionLineForDisplay(
            expression,
            eval->interpretedExpression(), eval);
        const QString expected = QString::fromUtf8("179°59′59″ → [rad]");

        ++eval_total_tests;
        if (displayed != expected) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tpreserve converted sexagesimal expression line\t[NEW]" << endl
                 << "\tDisplayed  : " << displayed.toUtf8().constData() << endl
                 << "\tExpected   : " << expected.toUtf8().constData() << endl
                 << "\tInterpreted: " << eval->interpretedExpression().toUtf8().constData() << endl;
        }
    }

    settings->angleUnit = oldAngleUnit;
    Evaluator::instance()->initializeAngleUnits();
}

void test_result_display_adds_normalized_sexagesimal_simplification_line()
{
    Settings* settings = Settings::instance();
    const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
    settings->simplifyResultExpressions = true;

    eval->setExpression(QStringLiteral("1:120:3600"));
    const Quantity value = eval->evalUpdateAns();

    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate sexagesimal normalization case\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        settings->simplifyResultExpressions = oldSimplifyResultExpressions;
        return;
    }

    Session* session = evalSession;
    session->clearHistory();
    session->addHistoryEntry(HistoryEntry(
        QStringLiteral("1:120:3600"),
        value,
        eval->interpretedExpression()));

    TestableResultDisplay display;
    display.resize(800, 600);
    display.refresh();

    ++eval_total_tests;
    const QString simplifiedLine = display.document()->findBlockByNumber(1).text();
    if (simplifiedLine != QStringLiteral("= 4:00:00")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tnormalized sexagesimal line\t[NEW]" << endl
             << "\tLine     : " << simplifiedLine.toUtf8().constData() << endl
             << "\tExpected : = 4:00:00" << endl;
    }

    ++eval_total_tests;
    const QString scalarLine = display.document()->findBlockByNumber(2).text();
    if (!scalarLine.contains(QStringLiteral("s"))
        || scalarLine.contains(QString(MathDsl::UnitStart))
        || scalarLine.contains(QString(MathDsl::UnitEnd))) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tscalar seconds line keeps unit\t[NEW]" << endl
             << "\tLine     : " << scalarLine.toUtf8().constData() << endl
             << "\tExpected : contains s without []" << endl;
    }

    session->clearHistory();
    settings->simplifyResultExpressions = oldSimplifyResultExpressions;
}

void test_result_display_colors_simplified_line_as_result()
{
    Settings* settings = Settings::instance();
    const bool oldSyntaxHighlighting = settings->syntaxHighlighting;
    const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
    const QString oldColorScheme = settings->colorScheme;
    const QString oldCustomColorSchemeJson = settings->customColorSchemeJson;
    const char oldAngleUnit = settings->angleUnit;

    settings->syntaxHighlighting = true;
    settings->simplifyResultExpressions = true;
    settings->angleUnit = 'd';
    Evaluator::instance()->initializeAngleUnits();

    QJsonObject colors;
    colors.insert(QStringLiteral("number"), QStringLiteral("#101010"));
    colors.insert(QStringLiteral("function"), QStringLiteral("#123456"));
    colors.insert(QStringLiteral("operator"), QStringLiteral("#654321"));
    colors.insert(QStringLiteral("result"), QStringLiteral("#abcdef"));
    settings->colorScheme = QStringLiteral("Custom");
    settings->customColorSchemeJson = themeJsonString(colors);

    eval->setExpression(QStringLiteral("2 * cos(pi) * sin(pi) * cos(pi)"));
    const Quantity value = eval->evalUpdateAns();

    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\thighlight simplified expression line setup\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        Session* session = evalSession;
        session->clearHistory();
        session->addHistoryEntry(HistoryEntry(
            QStringLiteral("2 * cos(pi) * sin(pi) * cos(pi)"),
            value,
            eval->interpretedExpression()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();
        display.rehighlight();

        auto colorAt = [](const QTextBlock& block, int position) {
            const auto formats = block.layout()->formats();
            for (const QTextLayout::FormatRange& range : formats) {
                if (position >= range.start && position < range.start + range.length)
                    return range.format.foreground().color();
            }
            return QColor();
        };

        const QTextBlock simplifiedBlock = display.document()->findBlockByNumber(1);
        const QTextBlock resultBlock = display.document()->findBlockByNumber(2);
        const int simplifiedFunctionPos = simplifiedBlock.text().indexOf(QString::fromUtf8("cos²"));
        const int simplifiedExponentPos = simplifiedBlock.text().indexOf(QString::fromUtf8("²"));
        const int resultTextPos = resultBlock.text().startsWith(QStringLiteral("= ")) ? 2 : 1;

        // The simplified line is printed like every other result line.
        ++eval_total_tests;
        const QColor simplifiedFunctionColor = colorAt(simplifiedBlock, simplifiedFunctionPos);
        if (simplifiedFunctionPos < 0 || simplifiedFunctionColor != QColor(QStringLiteral("#abcdef"))) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tsimplified expression line has the result color\t[NEW]" << endl
                 << "\tLine : " << simplifiedBlock.text().toUtf8().constData() << endl
                 << "\tColor: " << simplifiedFunctionColor.name().toUtf8().constData() << endl;
        }

        ++eval_total_tests;
        const QColor simplifiedExponentColor = colorAt(simplifiedBlock, simplifiedExponentPos);
        if (simplifiedExponentPos < 0 || simplifiedExponentColor != QColor(QStringLiteral("#abcdef"))) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tsimplified expression exponent has the result color\t[NEW]" << endl
                 << "\tLine : " << simplifiedBlock.text().toUtf8().constData() << endl
                 << "\tColor: " << simplifiedExponentColor.name().toUtf8().constData() << endl;
        }

        ++eval_total_tests;
        const QColor resultColor = colorAt(resultBlock, resultTextPos);
        if (resultColor != QColor(QStringLiteral("#abcdef"))) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tformatted result line keeps result highlighting\t[NEW]" << endl
                 << "\tLine : " << resultBlock.text().toUtf8().constData() << endl
                 << "\tColor: " << resultColor.name().toUtf8().constData() << endl;
        }

        session->clearHistory();
    }

    settings->syntaxHighlighting = oldSyntaxHighlighting;
    settings->simplifyResultExpressions = oldSimplifyResultExpressions;
    settings->colorScheme = oldColorScheme;
    settings->customColorSchemeJson = oldCustomColorSchemeJson;
    settings->angleUnit = oldAngleUnit;
    Evaluator::instance()->initializeAngleUnits();
}

void test_result_display_highlights_primary_result_with_extra_result_line()
{
    Settings* settings = Settings::instance();
    const bool oldSyntaxHighlighting = settings->syntaxHighlighting;
    const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
    const QString oldColorScheme = settings->colorScheme;
    const QString oldCustomColorSchemeJson = settings->customColorSchemeJson;
    const bool oldMultipleResultLinesEnabled = settings->multipleResultLinesEnabled;
    const bool oldSecondaryResultEnabled = settings->secondaryResultEnabled;
    const char oldAlternativeResultFormat = settings->alternativeResultFormat;
    const int oldSecondaryResultPrecision = settings->secondaryResultPrecision;
    const bool oldComplexNumbers = settings->complexNumbers;
    const bool oldSecondaryComplexNumbers = settings->secondaryComplexNumbers;
    const char oldSecondaryResultComplexForm = settings->secondaryResultComplexForm;

    settings->syntaxHighlighting = true;
    settings->simplifyResultExpressions = true;
    settings->multipleResultLinesEnabled = true;
    settings->secondaryResultEnabled = true;
    settings->alternativeResultFormat = 'b';
    settings->secondaryResultPrecision = -1;
    settings->complexNumbers = false;
    settings->secondaryComplexNumbers = false;
    settings->secondaryResultComplexForm = ComplexForm::Rectangular;

    QJsonObject colors;
    colors.insert(QStringLiteral("number"), QStringLiteral("#101010"));
    colors.insert(QStringLiteral("operator"), QStringLiteral("#654321"));
    colors.insert(QStringLiteral("result"), QStringLiteral("#abcdef"));
    settings->colorScheme = QStringLiteral("Custom");
    settings->customColorSchemeJson = themeJsonString(colors);

    Session* session = evalSession;
    session->clearHistory();
    session->addHistoryEntry(HistoryEntry(QStringLiteral("12 + 1212"), Quantity(1224)));

    TestableResultDisplay display;
    display.resize(800, 600);
    display.refresh();
    display.rehighlight();

    auto colorAt = [](const QTextBlock& block, int position) {
        const auto formats = block.layout()->formats();
        for (const QTextLayout::FormatRange& range : formats) {
            if (position >= range.start && position < range.start + range.length)
                return range.format.foreground().color();
        }
        return QColor();
    };

    const QTextBlock primaryResultBlock = display.document()->findBlockByNumber(1);
    const QTextBlock secondaryResultBlock = display.document()->findBlockByNumber(2);

    ++eval_total_tests;
    const QColor primaryResultColor = colorAt(primaryResultBlock, 2);
    if (primaryResultColor != QColor(QStringLiteral("#abcdef"))) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tprimary result keeps result highlighting with extra result line\t[NEW]" << endl
             << "\tLine : " << primaryResultBlock.text().toUtf8().constData() << endl
             << "\tColor: " << primaryResultColor.name().toUtf8().constData() << endl;
    }

    ++eval_total_tests;
    const QColor secondaryResultColor = colorAt(secondaryResultBlock, 2);
    if (secondaryResultColor != QColor(QStringLiteral("#abcdef"))) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tsecondary result keeps result highlighting\t[NEW]" << endl
             << "\tLine : " << secondaryResultBlock.text().toUtf8().constData() << endl
             << "\tColor: " << secondaryResultColor.name().toUtf8().constData() << endl;
    }

    session->clearHistory();
    settings->syntaxHighlighting = oldSyntaxHighlighting;
    settings->simplifyResultExpressions = oldSimplifyResultExpressions;
    settings->colorScheme = oldColorScheme;
    settings->customColorSchemeJson = oldCustomColorSchemeJson;
    settings->multipleResultLinesEnabled = oldMultipleResultLinesEnabled;
    settings->secondaryResultEnabled = oldSecondaryResultEnabled;
    settings->alternativeResultFormat = oldAlternativeResultFormat;
    settings->secondaryResultPrecision = oldSecondaryResultPrecision;
    settings->complexNumbers = oldComplexNumbers;
    settings->secondaryComplexNumbers = oldSecondaryComplexNumbers;
    settings->secondaryResultComplexForm = oldSecondaryResultComplexForm;
}

void test_result_display_highlights_primary_sexagesimal_result_with_extra_result_line()
{
    Settings* settings = Settings::instance();
    const bool oldSyntaxHighlighting = settings->syntaxHighlighting;
    const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
    const QString oldColorScheme = settings->colorScheme;
    const QString oldCustomColorSchemeJson = settings->customColorSchemeJson;
    const bool oldMultipleResultLinesEnabled = settings->multipleResultLinesEnabled;
    const bool oldSecondaryResultEnabled = settings->secondaryResultEnabled;
    const char oldResultFormat = settings->resultFormat;
    const char oldAlternativeResultFormat = settings->alternativeResultFormat;
    const int oldResultPrecision = settings->resultPrecision;
    const int oldSecondaryResultPrecision = settings->secondaryResultPrecision;
    const bool oldComplexNumbers = settings->complexNumbers;
    const bool oldSecondaryComplexNumbers = settings->secondaryComplexNumbers;
    const char oldResultComplexForm = settings->resultComplexForm;
    const char oldSecondaryResultComplexForm = settings->secondaryResultComplexForm;

    settings->syntaxHighlighting = true;
    settings->simplifyResultExpressions = true;
    settings->multipleResultLinesEnabled = true;
    settings->secondaryResultEnabled = true;
    settings->resultFormat = 's';
    settings->alternativeResultFormat = 'h';
    settings->resultPrecision = -1;
    settings->secondaryResultPrecision = -1;
    settings->complexNumbers = false;
    settings->secondaryComplexNumbers = false;
    settings->resultComplexForm = ComplexForm::Rectangular;
    settings->secondaryResultComplexForm = ComplexForm::Rectangular;

    QJsonObject colors;
    colors.insert(QStringLiteral("number"), QStringLiteral("#101010"));
    colors.insert(QStringLiteral("operator"), QStringLiteral("#654321"));
    colors.insert(QStringLiteral("result"), QStringLiteral("#abcdef"));
    settings->colorScheme = QStringLiteral("Custom");
    settings->customColorSchemeJson = themeJsonString(colors);

    Session* session = evalSession;
    session->clearHistory();
    session->addHistoryEntry(HistoryEntry(QStringLiteral("12"), Quantity(12)));

    TestableResultDisplay display;
    display.resize(800, 600);
    display.refresh();
    display.rehighlight();

    auto colorAt = [](const QTextBlock& block, int position) {
        const auto formats = block.layout()->formats();
        for (const QTextLayout::FormatRange& range : formats) {
            if (position >= range.start && position < range.start + range.length)
                return range.format.foreground().color();
        }
        return QColor();
    };

    const QTextBlock sexagesimalResultBlock = display.document()->findBlockByNumber(1);
    const QTextBlock hexResultBlock = display.document()->findBlockByNumber(2);

    ++eval_total_tests;
    const QColor sexagesimalResultColor = colorAt(sexagesimalResultBlock, 2);
    if (sexagesimalResultColor != QColor(QStringLiteral("#abcdef"))) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tprimary sexagesimal result keeps result highlighting with extra result line\t[NEW]" << endl
             << "\tLine : " << sexagesimalResultBlock.text().toUtf8().constData() << endl
             << "\tColor: " << sexagesimalResultColor.name().toUtf8().constData() << endl;
    }

    ++eval_total_tests;
    const QColor hexResultColor = colorAt(hexResultBlock, 2);
    if (hexResultColor != QColor(QStringLiteral("#abcdef"))) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\textra hex result keeps result highlighting after sexagesimal result\t[NEW]" << endl
             << "\tLine : " << hexResultBlock.text().toUtf8().constData() << endl
             << "\tColor: " << hexResultColor.name().toUtf8().constData() << endl;
    }

    session->clearHistory();
    settings->syntaxHighlighting = oldSyntaxHighlighting;
    settings->simplifyResultExpressions = oldSimplifyResultExpressions;
    settings->colorScheme = oldColorScheme;
    settings->customColorSchemeJson = oldCustomColorSchemeJson;
    settings->multipleResultLinesEnabled = oldMultipleResultLinesEnabled;
    settings->secondaryResultEnabled = oldSecondaryResultEnabled;
    settings->resultFormat = oldResultFormat;
    settings->alternativeResultFormat = oldAlternativeResultFormat;
    settings->resultPrecision = oldResultPrecision;
    settings->secondaryResultPrecision = oldSecondaryResultPrecision;
    settings->complexNumbers = oldComplexNumbers;
    settings->secondaryComplexNumbers = oldSecondaryComplexNumbers;
    settings->resultComplexForm = oldResultComplexForm;
    settings->secondaryResultComplexForm = oldSecondaryResultComplexForm;
}

void test_result_display_highlights_primary_radian_result_with_pi_factor_line()
{
    Settings* settings = Settings::instance();
    const bool oldSyntaxHighlighting = settings->syntaxHighlighting;
    const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
    const QString oldColorScheme = settings->colorScheme;
    const QString oldCustomColorSchemeJson = settings->customColorSchemeJson;
    const bool oldMultipleResultLinesEnabled = settings->multipleResultLinesEnabled;
    const bool oldSecondaryResultEnabled = settings->secondaryResultEnabled;
    const char oldAngleUnit = settings->angleUnit;
    const char oldResultFormat = settings->resultFormat;
    const char oldAlternativeResultFormat = settings->alternativeResultFormat;
    const int oldResultPrecision = settings->resultPrecision;
    const int oldSecondaryResultPrecision = settings->secondaryResultPrecision;
    const bool oldComplexNumbers = settings->complexNumbers;
    const bool oldSecondaryComplexNumbers = settings->secondaryComplexNumbers;
    const char oldResultComplexForm = settings->resultComplexForm;
    const char oldSecondaryResultComplexForm = settings->secondaryResultComplexForm;

    settings->syntaxHighlighting = true;
    settings->simplifyResultExpressions = true;
    settings->multipleResultLinesEnabled = true;
    settings->secondaryResultEnabled = true;
    settings->angleUnit = 'r';
    settings->resultFormat = 'g';
    settings->alternativeResultFormat = 'p';
    settings->resultPrecision = -1;
    settings->secondaryResultPrecision = -1;
    settings->complexNumbers = false;
    settings->secondaryComplexNumbers = false;
    settings->resultComplexForm = ComplexForm::Rectangular;
    settings->secondaryResultComplexForm = ComplexForm::Rectangular;
    Evaluator::instance()->initializeAngleUnits();

    QJsonObject colors;
    colors.insert(QStringLiteral("number"), QStringLiteral("#101010"));
    colors.insert(QStringLiteral("operator"), QStringLiteral("#654321"));
    colors.insert(QStringLiteral("result"), QStringLiteral("#abcdef"));
    settings->colorScheme = QStringLiteral("Custom");
    settings->customColorSchemeJson = themeJsonString(colors);

    eval->setExpression(QString::fromUtf8("12°"));
    const Quantity value = eval->evalUpdateAns();

    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate radian pi-factor display case\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        Session* session = evalSession;
        session->clearHistory();
        session->addHistoryEntry(HistoryEntry(QString::fromUtf8("12°"), value, eval->interpretedExpression()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();
        display.rehighlight();

        auto colorAt = [](const QTextBlock& block, int position) {
            const auto formats = block.layout()->formats();
            for (const QTextLayout::FormatRange& range : formats) {
                if (position >= range.start && position < range.start + range.length)
                    return range.format.foreground().color();
            }
            return QColor();
        };

        const QTextBlock radianResultBlock = display.document()->findBlockByNumber(1);
        const QTextBlock piFactorResultBlock = display.document()->findBlockByNumber(2);

        ++eval_total_tests;
        const QColor radianResultColor = colorAt(radianResultBlock, 2);
        if (radianResultColor != QColor(QStringLiteral("#abcdef"))) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tprimary radian result keeps result highlighting with pi-factor result line\t[NEW]" << endl
                 << "\tLine : " << radianResultBlock.text().toUtf8().constData() << endl
                 << "\tColor: " << radianResultColor.name().toUtf8().constData() << endl;
        }

        ++eval_total_tests;
        const QColor piFactorResultColor = colorAt(piFactorResultBlock, 2);
        if (piFactorResultColor != QColor(QStringLiteral("#abcdef"))) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tpi-factor result keeps result highlighting\t[NEW]" << endl
                 << "\tLine : " << piFactorResultBlock.text().toUtf8().constData() << endl
                 << "\tColor: " << piFactorResultColor.name().toUtf8().constData() << endl;
        }

        session->clearHistory();
    }

    settings->syntaxHighlighting = oldSyntaxHighlighting;
    settings->simplifyResultExpressions = oldSimplifyResultExpressions;
    settings->colorScheme = oldColorScheme;
    settings->customColorSchemeJson = oldCustomColorSchemeJson;
    settings->multipleResultLinesEnabled = oldMultipleResultLinesEnabled;
    settings->secondaryResultEnabled = oldSecondaryResultEnabled;
    settings->angleUnit = oldAngleUnit;
    settings->resultFormat = oldResultFormat;
    settings->alternativeResultFormat = oldAlternativeResultFormat;
    settings->resultPrecision = oldResultPrecision;
    settings->secondaryResultPrecision = oldSecondaryResultPrecision;
    settings->complexNumbers = oldComplexNumbers;
    settings->secondaryComplexNumbers = oldSecondaryComplexNumbers;
    settings->resultComplexForm = oldResultComplexForm;
    settings->secondaryResultComplexForm = oldSecondaryResultComplexForm;
    Evaluator::instance()->initializeAngleUnits();
}

void test_result_display_adds_normalized_sexagesimal_simplification_line_for_arithmetic()
{
    Settings* settings = Settings::instance();
    const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
    settings->simplifyResultExpressions = true;

    eval->setExpression(QStringLiteral("23:50:40 + 5:20:50"));
    const Quantity value = eval->evalUpdateAns();

    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate sexagesimal arithmetic normalization case\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        settings->simplifyResultExpressions = oldSimplifyResultExpressions;
        return;
    }

    Session* session = evalSession;
    session->clearHistory();
    session->addHistoryEntry(HistoryEntry(
        QStringLiteral("23:50:40 + 5:20:50"),
        value,
        eval->interpretedExpression()));

    TestableResultDisplay display;
    display.resize(800, 600);
    display.refresh();

    ++eval_total_tests;
    const QString simplifiedLine = display.document()->findBlockByNumber(1).text();
    if (simplifiedLine != QStringLiteral("= 29:11:30")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tnormalized sexagesimal arithmetic line\t[NEW]" << endl
             << "\tLine     : " << simplifiedLine.toUtf8().constData() << endl
             << "\tExpected : = 29:11:30" << endl;
    }

    ++eval_total_tests;
    const QString scalarLine = display.document()->findBlockByNumber(2).text();
    if (!scalarLine.contains(QStringLiteral("s"))
        || scalarLine.contains(QString(MathDsl::UnitStart))
        || scalarLine.contains(QString(MathDsl::UnitEnd))) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tscalar seconds arithmetic line keeps unit\t[NEW]" << endl
             << "\tLine     : " << scalarLine.toUtf8().constData() << endl
             << "\tExpected : contains s without []" << endl;
    }

    session->clearHistory();
    settings->simplifyResultExpressions = oldSimplifyResultExpressions;
}

void test_result_display_preserves_fractional_seconds_in_normalized_sexagesimal_line()
{
    Settings* settings = Settings::instance();
    const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
    settings->simplifyResultExpressions = true;

    eval->setExpression(QStringLiteral("12:34:56.75 + 1:25:30.50"));
    const Quantity value = eval->evalUpdateAns();

    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate fractional sexagesimal arithmetic normalization case\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        settings->simplifyResultExpressions = oldSimplifyResultExpressions;
        return;
    }

    Session* session = evalSession;
    session->clearHistory();
    session->addHistoryEntry(HistoryEntry(
        QStringLiteral("12:34:56.75 + 1:25:30.50"),
        value,
        eval->interpretedExpression()));

    TestableResultDisplay display;
    display.resize(800, 600);
    display.refresh();

    ++eval_total_tests;
    const QString simplifiedLine = display.document()->findBlockByNumber(1).text();
    if (simplifiedLine != QStringLiteral("= 14:00:27.25")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tnormalized sexagesimal arithmetic fractional seconds line\t[NEW]" << endl
             << "\tLine     : " << simplifiedLine.toUtf8().constData() << endl
             << "\tExpected : = 14:00:27.25" << endl;
    }

    ++eval_total_tests;
    const QString scalarLine = display.document()->findBlockByNumber(2).text();
    if (!scalarLine.contains(QStringLiteral("50427.25"))
        || !scalarLine.contains(QStringLiteral("s"))
        || scalarLine.contains(QString(MathDsl::UnitStart))
        || scalarLine.contains(QString(MathDsl::UnitEnd))) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tscalar seconds fractional arithmetic line keeps value and unit\t[NEW]" << endl
             << "\tLine     : " << scalarLine.toUtf8().constData() << endl
             << "\tExpected : contains 50427.25 and s without []" << endl;
    }

    session->clearHistory();
    settings->simplifyResultExpressions = oldSimplifyResultExpressions;
}

void test_result_display_normalized_sexagesimal_line_with_time_conversion_target()
{
    Settings* settings = Settings::instance();
    const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
    settings->simplifyResultExpressions = true;

    eval->setExpression(QStringLiteral("5:59:59.875 + 0:00:00.250 -> [ms]"));
    const Quantity value = eval->evalUpdateAns();

    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate sexagesimal conversion normalization case\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        settings->simplifyResultExpressions = oldSimplifyResultExpressions;
        return;
    }

    Session* session = evalSession;
    session->clearHistory();
    session->addHistoryEntry(HistoryEntry(
        QStringLiteral("5:59:59.875 + 0:00:00.250 -> [ms]"),
        value,
        eval->interpretedExpression()));

    TestableResultDisplay display;
    display.resize(800, 600);
    display.refresh();

    ++eval_total_tests;
    const QString simplifiedLine = display.document()->findBlockByNumber(1).text();
    if (simplifiedLine != QString::fromUtf8("= 6:00:00.125 → [ms]")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tnormalized sexagesimal conversion line\t[NEW]" << endl
             << "\tLine     : " << simplifiedLine.toUtf8().constData() << endl
             << "\tExpected : = 6:00:00.125 → [ms]" << endl;
    }

    ++eval_total_tests;
    const QString scalarLine = display.document()->findBlockByNumber(2).text();
    if (!scalarLine.contains(QStringLiteral("21600125"))
        || !scalarLine.contains(QStringLiteral("ms"))
        || scalarLine.contains(QString(MathDsl::UnitStart))
        || scalarLine.contains(QString(MathDsl::UnitEnd))) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tscalar milliseconds conversion line keeps value and unit\t[NEW]" << endl
             << "\tLine     : " << scalarLine.toUtf8().constData() << endl
             << "\tExpected : contains 21600125 and ms without []" << endl;
    }

    session->clearHistory();
    settings->simplifyResultExpressions = oldSimplifyResultExpressions;
}

void test_sexagesimal_arithmetic_with_per_term_conversion_targets()
{
    eval->setExpression(QString::fromUtf8("−5:59:59.875 → [ms] + 0:00:00.250 → [ms]"));
    const Quantity value = eval->evalUpdateAns();

    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate per-term converted sexagesimal arithmetic\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        return;
    }

    ++eval_total_tests;
    const QString scalar = NumberFormatter::format(value);
    // Result rendering may use Unicode minus and omit a space before [unit].
    // Normalize only the minus sign so the assertion focuses on numeric value.
    const QString scalarAsciiMinus = QString(scalar).replace(UnicodeChars::MinusSign, QLatin1Char('-'));
    if (!scalarAsciiMinus.contains(QStringLiteral("-21599625"))
        || !scalar.contains(QStringLiteral("[ms]"))) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tper-term converted sexagesimal arithmetic scalar result\t[NEW]" << endl
             << "\tResult   : " << scalar.toUtf8().constData() << endl
             << "\tExpected : contains -21599625 and [ms]" << endl;
    }
}

void test_result_display_mixed_per_term_time_conversions()
{
    Settings* settings = Settings::instance();
    const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
    settings->simplifyResultExpressions = true;

    eval->setExpression(QString::fromUtf8("−5:59:59.875 → [h] + 0:00:00.250 → [s] − 10:0:0 → [ms]"));
    const Quantity value = eval->evalUpdateAns();

    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate mixed per-term time conversions\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        settings->simplifyResultExpressions = oldSimplifyResultExpressions;
        return;
    }

    Session* session = evalSession;
    session->clearHistory();
    session->addHistoryEntry(HistoryEntry(
        QString::fromUtf8("−5:59:59.875 → [h] + 0:00:00.250 → [s] − 10:0:0 → [ms]"),
        value,
        eval->interpretedExpression()));

    TestableResultDisplay display;
    display.resize(800, 600);
    display.refresh();

    ++eval_total_tests;
    const QString simplifiedLine = display.document()->findBlockByNumber(1).text();
    if (simplifiedLine != QString::fromUtf8("= −15:59:59.625 → [ms]")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tmixed per-term time conversions normalized line\t[NEW]" << endl
             << "\tLine     : " << simplifiedLine.toUtf8().constData() << endl
             << "\tExpected : = −15:59:59.625 → [ms]" << endl;
    }

    ++eval_total_tests;
    const QString scalarLine = display.document()->findBlockByNumber(2).text();
    if (!scalarLine.contains(QStringLiteral("57599625"))
        || !scalarLine.contains(QStringLiteral("ms"))
        || scalarLine.contains(QString(MathDsl::UnitStart))
        || scalarLine.contains(QString(MathDsl::UnitEnd))
        || !scalarLine.contains(QString(UnicodeChars::MinusSign))) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tmixed per-term time conversions scalar line\t[NEW]" << endl
             << "\tLine     : " << scalarLine.toUtf8().constData() << endl
             << "\tExpected : contains −57599625 and ms without []" << endl;
    }

    session->clearHistory();
    settings->simplifyResultExpressions = oldSimplifyResultExpressions;
}

void test_result_display_mixed_per_term_time_conversions_in_sexagesimal_notation()
{
    Settings* settings = Settings::instance();
    const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
    const char oldResultFormat = settings->resultFormat;
    settings->simplifyResultExpressions = true;
    settings->resultFormat = 's';

    eval->setExpression(QString::fromUtf8("−5:59:59.875 → [h] + 0:00:00.250 → [s] − 10:0:0 → [ms]"));
    const Quantity value = eval->evalUpdateAns();

    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate mixed per-term time conversions in sexagesimal notation\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        settings->simplifyResultExpressions = oldSimplifyResultExpressions;
        settings->resultFormat = oldResultFormat;
        return;
    }

    Session* session = evalSession;
    session->clearHistory();
    session->addHistoryEntry(HistoryEntry(
        QString::fromUtf8("−5:59:59.875 → [h] + 0:00:00.250 → [s] − 10:0:0 → [ms]"),
        value,
        eval->interpretedExpression()));

    TestableResultDisplay display;
    display.resize(800, 600);
    display.refresh();

    ++eval_total_tests;
    const QString simplifiedLine = display.document()->findBlockByNumber(1).text();
    if (simplifiedLine != QString::fromUtf8("= −15:59:59.625 → [ms]")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tmixed per-term sexagesimal normalized line keeps conversion target brackets\t[NEW]" << endl
             << "\tLine     : " << simplifiedLine.toUtf8().constData() << endl
             << "\tExpected : = −15:59:59.625 → [ms]" << endl;
    }

    ++eval_total_tests;
    const QString scalarLine = display.document()->findBlockByNumber(2).text();
    if (scalarLine != QString::fromUtf8("= −15:59:59.625")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tmixed per-term sexagesimal final value line\t[NEW]" << endl
             << "\tLine     : " << scalarLine.toUtf8().constData() << endl
             << "\tExpected : = −15:59:59.625" << endl;
    }

    session->clearHistory();
    settings->simplifyResultExpressions = oldSimplifyResultExpressions;
    settings->resultFormat = oldResultFormat;
}

void test_result_display_time_unit_sum_respects_decimal_and_sexagesimal_notation_modes()
{
    Settings* settings = Settings::instance();
    Session* session = evalSession;
    const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
    const bool oldMultipleResultLinesEnabled = settings->multipleResultLinesEnabled;
    const char oldResultFormat = settings->resultFormat;
    const int oldResultPrecision = settings->resultPrecision;

    settings->simplifyResultExpressions = false;
    settings->multipleResultLinesEnabled = false;
    settings->resultPrecision = -1;

    struct Case {
        const char* expression;
        char resultFormat;
        QString expectedLine;
        const char* label;
    };
    const Case cases[] = {
        {
            "0.00000001 [min] + 1 [s] + 0.9997 [h] ? sexagesimal notation mode",
            's',
            QStringLiteral("= 0:59:59.9200006"),
            "time unit sum in sexagesimal notation"
        },
        {
            "0.00000001 [min] + 1 [s] + 0.9997 [h] ? automatic decimal notation mode",
            'g',
            ResultLineFormatUtils::resultLinePrefix(MathDsl::Approximate) + QStringLiteral("0.99997777794444444444")
                + QString(MathDsl::QuantSp)
                + QStringLiteral("h"),
            "time unit sum in automatic decimal notation"
        }
    };

    for (const Case& tc : cases) {
        settings->resultFormat = tc.resultFormat;
        const QString expression = QString::fromLatin1(tc.expression);
        eval->setExpression(expression);
        const Quantity value = eval->evalUpdateAns();

        ++eval_total_tests;
        if (!eval->error().isEmpty()) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate " << tc.label << "\t[NEW]" << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
            continue;
        }

        session->clearHistory();
        session->addHistoryEntry(HistoryEntry(
            expression,
            value,
            eval->interpretedExpression()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();

        const QString resultLine = display.document()->findBlockByNumber(1).text();
        ++eval_total_tests;
        if (resultLine != tc.expectedLine) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << tc.label << "\t[NEW]" << endl
                 << "\tLine     : " << resultLine.toUtf8().constData() << endl
                 << "\tExpected : " << tc.expectedLine.toUtf8().constData() << endl;
        }
    }

    session->clearHistory();
    settings->simplifyResultExpressions = oldSimplifyResultExpressions;
    settings->multipleResultLinesEnabled = oldMultipleResultLinesEnabled;
    settings->resultFormat = oldResultFormat;
    settings->resultPrecision = oldResultPrecision;
}

void test_result_display_strips_unit_brackets_and_double_click_restores_canonical_unit_expression()
{
    Session* session = evalSession;
    session->clearHistory();
    eval->setExpression(QStringLiteral("2[s]"));
    const Quantity value = eval->evalUpdateAns();
    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate result display unit strip case\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        session->clearHistory();
        return;
    }
    session->addHistoryEntry(HistoryEntry(
        QStringLiteral("2[s]"),
        value,
        eval->interpretedExpression()));

    TestableResultDisplay display;
    display.resize(800, 600);
    display.refresh();

    ++eval_total_tests;
    const QString displayedResultLine = display.document()->findBlockByNumber(1).text();
    if (!displayedResultLine.contains(QStringLiteral("s"))
        || displayedResultLine.contains(QString(MathDsl::UnitStart))
        || displayedResultLine.contains(QString(MathDsl::UnitEnd))) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tresult display strips unit brackets\t[NEW]" << endl
             << "\tDisplayed: " << displayedResultLine.toUtf8().constData() << endl
             << "\tExpected : contains s and no []" << endl;
    }

    QString selectedExpression;
    QObject::connect(&display, &ResultDisplay::expressionSelected,
                     [&selectedExpression](const QString& text) {
                         selectedExpression = text;
                     });

    QTextCursor cursor(display.document()->findBlockByNumber(1));
    display.setTextCursor(cursor);
    const QPoint eventPos = display.pointForBlockStart(1);
    QMouseEvent event(
        QEvent::MouseButtonDblClick,
        QPointF(eventPos),
        QPointF(display.mapToGlobal(eventPos)),
        Qt::LeftButton,
        Qt::LeftButton,
        Qt::NoModifier);
    display.mouseDoubleClickEvent(&event);

    const QString expectedSelectedExpression = QStringLiteral("2")
        + QString(MathDsl::QuantSp)
        + QString(MathDsl::UnitStart)
        + QStringLiteral("s")
        + QString(MathDsl::UnitEnd);

    ++eval_total_tests;
    if (selectedExpression != expectedSelectedExpression) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tdouble-click restores canonical unit expression\t[NEW]" << endl
             << "\tSelected: " << selectedExpression.toUtf8().constData() << endl
             << "\tExpected: " << expectedSelectedExpression.toUtf8().constData() << endl;
    }

    session->clearHistory();
}

void test_result_display_double_click_selects_list_result()
{
    Session* session = evalSession;
    session->clearHistory();
    eval->setExpression(QStringLiteral("{1; 2; 3}"));
    const Quantity value = eval->evalUpdateAns();
    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate list result display case\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        session->clearHistory();
        return;
    }
    session->addHistoryEntry(HistoryEntry(
        QStringLiteral("{1; 2; 3}"),
        value,
        eval->interpretedExpression()));

    TestableResultDisplay display;
    display.resize(800, 600);
    display.refresh();

    QString selectedExpression;
    QObject::connect(&display, &ResultDisplay::expressionSelected,
                     [&selectedExpression](const QString& text) {
                         selectedExpression = text;
                     });

    QTextCursor cursor(display.document()->findBlockByNumber(1));
    display.setTextCursor(cursor);
    const QPoint eventPos = display.pointForBlockStart(1);
    QMouseEvent event(
        QEvent::MouseButtonDblClick,
        QPointF(eventPos),
        QPointF(display.mapToGlobal(eventPos)),
        Qt::LeftButton,
        Qt::LeftButton,
        Qt::NoModifier);
    display.mouseDoubleClickEvent(&event);

    ++eval_total_tests;
    if (selectedExpression != QStringLiteral("{1; 2; 3}")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tdouble-click selects list result\t[NEW]" << endl
             << "\tSelected: " << selectedExpression.toUtf8().constData() << endl
             << "\tExpected: {1; 2; 3}" << endl;
    }

    session->clearHistory();
}

void test_result_display_uses_base10_exponent_notation()
{
    Session* session = evalSession;
    Settings* settings = Settings::instance();
    const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
    const char oldResultFormat = settings->resultFormat;
    const int oldResultPrecision = settings->resultPrecision;

    settings->simplifyResultExpressions = false;
    settings->resultFormat = 'g';
    settings->resultPrecision = -1;
    session->clearHistory();

    const struct {
        const char* expr;
        QString expectedResultLine;
    } cases[] = {
        { "1.23e45", QString::fromUtf8("= 1.23 × 10⁴⁵") },
        { "123e-45", QString::fromUtf8("= 1.23 × 10⁻⁴³") }
    };

    for (const auto& tc : cases) {
        eval->setExpression(QString::fromLatin1(tc.expr));
        const Quantity value = eval->evalUpdateAns();
        ++eval_total_tests;
        if (!eval->error().isEmpty()) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate scientific result display case\t[NEW]" << endl
                 << "\tExpression: " << tc.expr << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
            settings->simplifyResultExpressions = oldSimplifyResultExpressions;
            settings->resultFormat = oldResultFormat;
            settings->resultPrecision = oldResultPrecision;
            session->clearHistory();
            return;
        }

        session->clearHistory();
        session->addHistoryEntry(HistoryEntry(
            QString::fromLatin1(tc.expr),
            value,
            eval->interpretedExpression()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();

        ++eval_total_tests;
        const QString resultLine = display.document()->findBlockByNumber(1).text();
        if (resultLine != tc.expectedResultLine) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tresult display uses base-10 exponent notation\t[NEW]" << endl
                 << "\tExpression: " << tc.expr << endl
                 << "\tResult   : " << resultLine.toUtf8().constData() << endl
                 << "\tExpected : " << tc.expectedResultLine.toUtf8().constData() << endl;
        }
    }

    settings->simplifyResultExpressions = oldSimplifyResultExpressions;
    settings->resultFormat = oldResultFormat;
    settings->resultPrecision = oldResultPrecision;
    session->clearHistory();
}

void test_result_display_scientific_units_use_unprefixed_si_units()
{
    Session* session = evalSession;
    Settings* settings = Settings::instance();
    const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
    const char oldResultFormat = settings->resultFormat;
    const int oldResultPrecision = settings->resultPrecision;

    settings->simplifyResultExpressions = false;
    settings->resultFormat = 'e';
    settings->resultPrecision = -1;
    session->clearHistory();

    const QString quantitySpace(MathDsl::QuantSp);
    // Without automatic prefix scaling, scientific results use the unprefixed
    // unit. With it, the prefix comes first and the notation follows.
    const struct {
        const char* expr;
        bool scalePrefixes;
        QString expectedResultLine;
    } cases[] = {
        {
            "0.0000000001234234235234 [m]", false,
            QString::fromUtf8("= 1.234234235234 × 10⁻¹⁰") + quantitySpace + QStringLiteral("m")
        },
        // mg is a gram prefix and mG a gauss prefix. They must not mix.
        {
            "0.002 [mg]", false,
            QString::fromUtf8("= 2 × 10⁻⁶") + quantitySpace + QStringLiteral("g")
        },
        {
            "0.002 [mG]", false,
            QString::fromUtf8("= 2 × 10⁻⁶") + quantitySpace + QStringLiteral("G")
        },
        {
            "0.0000000001234234235234 [m]", true,
            QString::fromUtf8("= 1.234234235234 × 10²") + quantitySpace + QStringLiteral("pm")
        },
        {
            "0.002 [mg]", true,
            QStringLiteral("= 2") + quantitySpace + QString::fromUtf8("µg")
        },
        {
            "0.002 [mG]", true,
            QStringLiteral("= 2") + quantitySpace + QString::fromUtf8("µG")
        }
    };

    for (const auto& tc : cases) {
        setRuntimeAutoScaleUnitPrefixes(tc.scalePrefixes);
        eval->setExpression(QString::fromLatin1(tc.expr));
        const Quantity value = eval->evalUpdateAns();
        ++eval_total_tests;
        if (!eval->error().isEmpty()) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate scientific unit display case\t[NEW]" << endl
                 << "\tExpression: " << tc.expr << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
            continue;
        }

        session->clearHistory();
        session->addHistoryEntry(HistoryEntry(
            QString::fromLatin1(tc.expr),
            value,
            eval->interpretedExpression()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();

        ++eval_total_tests;
        const QString resultLine = display.document()->findBlockByNumber(1).text();
        if (resultLine != tc.expectedResultLine) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tresult display uses unprefixed SI unit in scientific notation\t[NEW]" << endl
                 << "\tExpression: " << tc.expr << endl
                 << "\tResult   : " << resultLine.toUtf8().constData() << endl
                 << "\tExpected : " << tc.expectedResultLine.toUtf8().constData() << endl;
        }
    }

    setRuntimeAutoScaleUnitPrefixes(true);
    settings->simplifyResultExpressions = oldSimplifyResultExpressions;
    settings->resultFormat = oldResultFormat;
    settings->resultPrecision = oldResultPrecision;
    session->clearHistory();
}

void test_result_display_omits_zero_power_of_ten_generically()
{
    Session* session = evalSession;
    Settings* settings = Settings::instance();
    const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
    const char oldResultFormat = settings->resultFormat;
    const int oldResultPrecision = settings->resultPrecision;

    settings->simplifyResultExpressions = false;
    settings->resultPrecision = -1;
    session->clearHistory();

    const struct {
        const char* expr;
        char resultFormat;
        QString expectedResultLine;
    } cases[] = {
        { "4.091", 'g', QString::fromUtf8("= 4.091") },
        { "4.091", 'e', QString::fromUtf8("= 4.091") },
        { "4.091", 'n', QString::fromUtf8("= 4.091") },
        { "4.091", 'f', QString::fromUtf8("= 4.091") },
        { "2 [m]", 'e', QStringLiteral("= 2") + QString(MathDsl::QuantSp) + QStringLiteral("m") },
        { "2 [m]", 'n', QStringLiteral("= 2") + QString(MathDsl::QuantSp) + QStringLiteral("m") },
        { "sci(4.091)", 'e', QString::fromUtf8("= 4.091") },
        { "eng(4.091)", 'e', QString::fromUtf8("= 4.091") },
        { "sci(4.091)", 'n', QString::fromUtf8("= 4.091") },
        { "eng(4.091)", 'n', QString::fromUtf8("= 4.091") },
        { "sci(4.091) ? automatic decimal", 'g', QString::fromUtf8("= 4.091") },
        { "eng(4.091) ? automatic decimal", 'g', QString::fromUtf8("= 4.091") },
        { "4.091 ? here notation = engineering", 'g', QString::fromUtf8("= 4.091") },
        { "4.091 ? here notation = scientific", 'g', QString::fromUtf8("= 4.091") }
    };

    for (const auto& tc : cases) {
        settings->resultFormat = tc.resultFormat;
        eval->setExpression(QString::fromLatin1(tc.expr));
        const Quantity value = eval->evalUpdateAns();
        ++eval_total_tests;
        if (!eval->error().isEmpty()) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate zero exponent omission case\t[NEW]" << endl
                 << "\tExpression: " << tc.expr << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
            continue;
        }

        session->clearHistory();
        session->addHistoryEntry(HistoryEntry(
            QString::fromLatin1(tc.expr),
            value,
            eval->interpretedExpression()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();

        ++eval_total_tests;
        const QString resultLine = display.document()->findBlockByNumber(1).text();
        if (resultLine != tc.expectedResultLine) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tresult display omits zero scientific power generically\t[NEW]" << endl
                 << "\tExpression: " << tc.expr << endl
                 << "\tResult   : " << resultLine.toUtf8().constData() << endl
                 << "\tExpected : " << tc.expectedResultLine.toUtf8().constData() << endl;
        }
    }

    settings->simplifyResultExpressions = oldSimplifyResultExpressions;
    settings->resultFormat = oldResultFormat;
    settings->resultPrecision = oldResultPrecision;
    session->clearHistory();
}

void test_result_display_double_click_preserves_compact_angle_suffix()
{
    Session* session = evalSession;
    Settings* settings = Settings::instance();
    const char oldAngleUnit = settings->angleUnit;
    settings->angleUnit = 'd';
    Evaluator::instance()->initializeAngleUnits();
    session->clearHistory();

    eval->setExpression(QStringLiteral("(21600 / 2)[arcminute]"));
    const Quantity value = eval->evalUpdateAns();
    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate compact angle suffix paste case\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        settings->angleUnit = oldAngleUnit;
        Evaluator::instance()->initializeAngleUnits();
        session->clearHistory();
        return;
    }

    session->addHistoryEntry(HistoryEntry(
        QStringLiteral("(21600 / 2)[arcminute]"),
        value,
        eval->interpretedExpression()));

    TestableResultDisplay display;
    display.resize(800, 600);
    display.refresh();

    QString selectedExpression;
    QObject::connect(&display, &ResultDisplay::expressionSelected,
                     [&selectedExpression](const QString& text) {
                         selectedExpression = text;
                     });

    QTextCursor cursor(display.document()->findBlockByNumber(1));
    display.setTextCursor(cursor);
    const QPoint eventPos = display.pointForBlockStart(1);
    QMouseEvent event(
        QEvent::MouseButtonDblClick,
        QPointF(eventPos),
        QPointF(display.mapToGlobal(eventPos)),
        Qt::LeftButton,
        Qt::LeftButton,
        Qt::NoModifier);
    display.mouseDoubleClickEvent(&event);

    ++eval_total_tests;
    if (selectedExpression != QString::fromUtf8("180°")) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tdouble-click preserves compact angle suffix\t[NEW]" << endl
             << "\tSelected: " << selectedExpression.toUtf8().constData() << endl
             << "\tExpected: 180°" << endl;
    }

    settings->angleUnit = oldAngleUnit;
    Evaluator::instance()->initializeAngleUnits();
    session->clearHistory();
}

void test_result_display_keeps_quantsp_before_degree_celsius_and_fahrenheit()
{
    Session* session = evalSession;
    session->clearHistory();

    eval->setExpression(QString::fromUtf8("77 [°F] -> [°C]"));
    const Quantity value = eval->evalUpdateAns();
    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate fahrenheit to celsius display spacing case\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        session->clearHistory();
        return;
    }

    session->addHistoryEntry(HistoryEntry(
        QString::fromUtf8("77 [°F] -> [°C]"),
        value,
        eval->interpretedExpression()));

    TestableResultDisplay display;
    display.resize(800, 600);
    display.refresh();

    ++eval_total_tests;
    const QString resultLine = display.document()->findBlockByNumber(1).text();
    const QString expectedSuffix = QString(MathDsl::QuantSp) + QString::fromUtf8("°C");
    if (!resultLine.endsWith(expectedSuffix)) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tresult display keeps QuantSp before °C\t[NEW]" << endl
             << "\tLine     : " << resultLine.toUtf8().constData() << endl
             << "\tExpected : ends with "
             << expectedSuffix.toUtf8().constData() << endl;
    }

    session->clearHistory();
}

void test_result_display_shows_angle_mode_unit_suffix_for_explicit_angle_input()
{
    Settings* settings = Settings::instance();
    const char oldAngleUnit = settings->angleUnit;
    const char oldImaginaryUnit = settings->imaginaryUnit;
    const char oldResultFormat = settings->resultFormat;
    const char oldResultComplexForm = settings->resultComplexForm;
    const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
    Session* session = evalSession;
    session->clearHistory();
    auto checkAngleModeSuffix = [&](char angleUnit,
                                    const QString& expectedSuffix,
                                    bool expectNoSpaceBeforeUnit,
                                    const char* label) {
        settings->angleUnit = angleUnit;
        Evaluator::instance()->initializeAngleUnits();
        session->clearHistory();
        eval->setExpression(QStringLiteral("2 [arcsecond]"));
        const Quantity value = eval->evalUpdateAns();

        ++eval_total_tests;
        if (!eval->error().isEmpty()) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << label << "\t[NEW]" << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
            return;
        }

        session->addHistoryEntry(HistoryEntry(
            QStringLiteral("2 [arcsecond]"),
            value,
            eval->interpretedExpression()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();

        ++eval_total_tests;
        const QString resultLine = display.document()->findBlockByNumber(1).text();
        const QString expectedEnding = expectNoSpaceBeforeUnit
            ? expectedSuffix
            : (QString(MathDsl::QuantSp) + expectedSuffix);
        const bool degreeSpacingOk = !expectNoSpaceBeforeUnit
            || (!resultLine.endsWith(QString(MathDsl::QuantSp) + expectedSuffix)
                && !resultLine.endsWith(QStringLiteral(" ") + expectedSuffix));
        if (!resultLine.endsWith(expectedEnding)
            || resultLine.contains(QString(MathDsl::UnitStart))
            || resultLine.contains(QString(MathDsl::UnitEnd))
            || !degreeSpacingOk)
        {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << label << "\t[NEW]" << endl
                 << "\tLine     : " << resultLine.toUtf8().constData() << endl
                 << "\tExpected : ends with "
                 << expectedEnding.toUtf8().constData()
                 << " and has no []" << endl;
        }
    };
    auto checkSingleFieldAngleLiteralsKeepAutomaticDegreeOutput = [&]() {
        settings->angleUnit = 'd';
        settings->resultFormat = 'g';
        settings->simplifyResultExpressions = true;
        Evaluator::instance()->initializeAngleUnits();

        struct Case {
            QString expression;
            QString expectedResultLine;
        };
        const Case cases[] = {
            {QStringLiteral("12 [deg]"), QString::fromUtf8("= 12°")},
            {QString::fromUtf8("12°"), QString::fromUtf8("= 12°")},
            {QString::fromUtf8("12 [′]"), QString::fromUtf8("= 0.2°")},
            {QStringLiteral("12 [arcmin]"), QString::fromUtf8("= 0.2°")},
            {QString::fromUtf8("12′"), QString::fromUtf8("= 0.2°")}
        };

        for (const Case& tc : cases) {
            session->clearHistory();
            eval->setExpression(tc.expression);
            const Quantity value = eval->evalUpdateAns();

            ++eval_total_tests;
            if (!eval->error().isEmpty()) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << __FILE__ << "[" << __LINE__ << "]\tresult display single-field angle literal output\t[NEW]" << endl
                     << "\tExpression: " << tc.expression.toUtf8().constData() << endl
                     << "\tError: " << qPrintable(eval->error()) << endl;
                continue;
            }

            session->addHistoryEntry(HistoryEntry(
                tc.expression,
                value,
                eval->interpretedExpression()));

            TestableResultDisplay display;
            display.resize(800, 600);
            display.refresh();

            ++eval_total_tests;
            const QString resultLine = display.document()->findBlockByNumber(1).text();
            if (resultLine != tc.expectedResultLine) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << __FILE__ << "[" << __LINE__ << "]\tresult display single-field angle literal output\t[NEW]" << endl
                     << "\tExpression: " << tc.expression.toUtf8().constData() << endl
                     << "\tLine      : " << resultLine.toUtf8().constData() << endl
                     << "\tExpected  : " << tc.expectedResultLine.toUtf8().constData() << endl;
            }
        }
    };
    auto checkTrigOutputHasNoAngleSuffix = [&](char angleUnit, const char* label) {
        settings->angleUnit = angleUnit;
        Evaluator::instance()->initializeAngleUnits();
        session->clearHistory();
        eval->setExpression(QString::fromUtf8("uf_trig_wrap(x)=sin(x)"));
        eval->evalUpdateAns();

        const QString expressions[] = {
            QString::fromUtf8("cos(180°)"),
            QString::fromUtf8("uf_trig_wrap(90°)"),
            QStringLiteral("uf_trig_wrap((pi/2)[rad])")
        };

        for (const QString& expr : expressions) {
            session->clearHistory();
            eval->setExpression(expr);
            const Quantity value = eval->evalUpdateAns();

            ++eval_total_tests;
            if (!eval->error().isEmpty()) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << __FILE__ << "[" << __LINE__ << "]\t" << label << "\t[NEW]" << endl
                     << "\tExpression: " << expr.toUtf8().constData() << endl
                     << "\tError: " << qPrintable(eval->error()) << endl;
                continue;
            }

            session->addHistoryEntry(HistoryEntry(
                expr,
                value,
                eval->interpretedExpression()));

            TestableResultDisplay display;
            display.resize(800, 600);
            display.refresh();

            ++eval_total_tests;
            const QString resultLine = display.document()->findBlockByNumber(1).text();
            const QString angleSuffixSpaced = QString(MathDsl::QuantSp) + Units::angleModeUnitSymbol(angleUnit);
            const QString angleSuffixCompact = Units::angleModeUnitSymbol(angleUnit);
            if (resultLine.endsWith(angleSuffixSpaced)
                || resultLine.endsWith(angleSuffixCompact)
                || resultLine.contains(QString(MathDsl::UnitStart))
                || resultLine.contains(QString(MathDsl::UnitEnd))) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << __FILE__ << "[" << __LINE__ << "]\t" << label << "\t[NEW]" << endl
                     << "\tExpression: " << expr.toUtf8().constData() << endl
                     << "\tLine     : " << resultLine.toUtf8().constData() << endl
                     << "\tExpected : scalar trig result with no angle suffix or []" << endl;
            }
        }
    };
    auto checkScientificAngleUnitSpacing = [&](const QString& expr,
                                               const QString& expectedSuffix,
                                               const char* label) {
        const char previousResultFormat = settings->resultFormat;
        settings->angleUnit = 'd';
        settings->resultFormat = 'e';
        settings->simplifyResultExpressions = false;
        Evaluator::instance()->initializeAngleUnits();
        session->clearHistory();
        eval->setExpression(expr);
        const Quantity value = eval->evalUpdateAns();

        ++eval_total_tests;
        if (!eval->error().isEmpty()) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << label << "\t[NEW]" << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
            settings->resultFormat = previousResultFormat;
            return;
        }

        session->addHistoryEntry(HistoryEntry(
            expr,
            value,
            eval->interpretedExpression()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();

        ++eval_total_tests;
        const QString resultLine = display.document()->findBlockByNumber(1).text();
        const QString expectedEnding = QString(MathDsl::QuantSp) + expectedSuffix;
        const bool hasScientificPower = resultLine.contains(QString::fromUtf8("× 10"));
        if (!hasScientificPower
            || !resultLine.endsWith(expectedEnding)
            || resultLine.endsWith(QStringLiteral(" ") + expectedSuffix)) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << label << "\t[NEW]" << endl
                 << "\tLine     : " << resultLine.toUtf8().constData() << endl
                 << "\tExpected : scientific notation and ending with "
                 << expectedEnding.toUtf8().constData() << endl;
        }
        settings->resultFormat = previousResultFormat;
    };
    auto checkSimplifiedLineForRepeatedTrigWithDegreeSignInResultDisplay = [&]() {
        settings->angleUnit = 'd';
        settings->simplifyResultExpressions = true;
        Evaluator::instance()->initializeAngleUnits();
        session->clearHistory();
        eval->setExpression(QString::fromUtf8(
            "cos(180°) + cos(180°) + cos(180°) + cos(180°)"));
        const Quantity value = eval->evalUpdateAns();

        ++eval_total_tests;
        if (!eval->error().isEmpty()) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tresult display simplified line for repeated trig degree-sign input\t[NEW]" << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
            return;
        }

        session->addHistoryEntry(HistoryEntry(
            QString::fromUtf8("cos(180°) + cos(180°) + cos(180°) + cos(180°)"),
            value,
            eval->interpretedExpression()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();

        ++eval_total_tests;
        const QString line1 = display.document()->findBlockByNumber(1).text();
        QString line2 = display.document()->findBlockByNumber(2).text();
        line2.replace(QString(MathDsl::SubOp), QString(MathDsl::SubOpAl1));
        const QString wrappedDot = QString(MathDsl::MulDotWrapSp)
            + QString(MathDsl::MulDotOp)
            + QString(MathDsl::MulDotWrapSp);
        // Guard the exact display contract: grouped coefficients must keep
        // wrapped middle-dot spacing ("4 · cos(...)"), not compact "4·cos(...)".
        const bool hasBracketedDegreeArg =
            line1.contains(QString::fromUtf8("cos(180"))
            && line1.contains(QString::fromUtf8("[°])"));
        const bool hasCompactDegreeArg =
            line1.contains(QString::fromUtf8("cos(180"))
            && line1.contains(QString::fromUtf8("°)"));
        const bool hasSimplifiedTrigLine =
            line1.startsWith(QStringLiteral("= "))
            && line1.contains(QString::fromUtf8("4"))
            && line1.contains(wrappedDot)
            && (hasBracketedDegreeArg || hasCompactDegreeArg);
        const bool hasFinalResultLine = line2.startsWith(QStringLiteral("= "))
            && line2.contains(QStringLiteral("-4"));
        if (!hasSimplifiedTrigLine || !hasFinalResultLine) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tresult display simplified line for repeated trig degree-sign input\t[NEW]" << endl
                 << "\tText     : " << display.document()->toPlainText().toUtf8().constData() << endl
                 << "\tExpected : simplified trig line and final = -4 line" << endl;
        }
    };
    auto checkSimplifiedLineForMixedDegreeAliasesInResultDisplay = [&]() {
        settings->angleUnit = 'd';
        settings->simplifyResultExpressions = true;
        Evaluator::instance()->initializeAngleUnits();
        session->clearHistory();
        const QString expr = QString::fromUtf8(
            "cos(180[deg]) + cos(180[degree]) + cos(180 [°])+ cos(180 [deg])");
        eval->setExpression(expr);
        const Quantity value = eval->evalUpdateAns();

        ++eval_total_tests;
        if (!eval->error().isEmpty()) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tresult display simplified line for mixed degree aliases\t[NEW]" << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
            return;
        }

        session->addHistoryEntry(HistoryEntry(
            expr,
            value,
            eval->interpretedExpression()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();

        const QString line1 = display.document()->findBlockByNumber(1).text();
        QString line2 = display.document()->findBlockByNumber(2).text();
        line2.replace(QString(MathDsl::SubOp), QString(MathDsl::SubOpAl1));
        const bool hasBracketedDegreeArg =
            line1.contains(QString::fromUtf8("cos(180"))
            && line1.contains(QString::fromUtf8("[°])"));
        const bool hasCompactDegreeArg =
            line1.contains(QString::fromUtf8("cos(180"))
            && line1.contains(QString::fromUtf8("°)"));
        const bool hasSimplifiedTrigLine =
            line1.startsWith(QStringLiteral("= "))
            && line1.contains(QString::fromUtf8("4"))
            && (hasBracketedDegreeArg || hasCompactDegreeArg);
        const bool hasFinalResultLine = line2.startsWith(QStringLiteral("= "))
            && line2.contains(QStringLiteral("-4"));

        ++eval_total_tests;
        if (!hasSimplifiedTrigLine || !hasFinalResultLine) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tresult display simplified line for mixed degree aliases\t[NEW]" << endl
                 << "\tText     : " << display.document()->toPlainText().toUtf8().constData() << endl
                 << "\tExpected : simplified trig line with coefficient 4 and final = -4 line" << endl;
        }
    };
    auto checkCisOutputsWithExplicitAngleUnitsHaveNoRadianSuffix = [&]() {
        settings->angleUnit = 'r';
        settings->imaginaryUnit = 'j';
        settings->resultFormat = 'g';
        settings->resultComplexForm = ComplexForm::Rectangular;
        CMath::setImaginaryUnitSymbol(QLatin1Char('j'));
        Evaluator::instance()->initializeAngleUnits();

        struct Case {
            QString expression;
            QString expectedExpressionLine;
            QString expectedResultLine;
        };
        const Case cases[] = {
            {
                QString::fromUtf8("3cis(90°)"),
                QStringLiteral("3")
                    + QString(MathDsl::MulDotWrapSp)
                    + QString(MathDsl::MulDotOp)
                    + QString(MathDsl::MulDotWrapSp)
                    + QString::fromUtf8("cis(90°)"),
                QStringLiteral("= 3j")
            },
            {
                QStringLiteral("3 * cis(200 [gon])"),
                QString(),
                QString::fromUtf8("= −3")
            }
        };

        for (const Case& tc : cases) {
            session->clearHistory();
            eval->setExpression(tc.expression);
            const Quantity value = eval->evalUpdateAns();

            ++eval_total_tests;
            if (!eval->error().isEmpty()) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << __FILE__ << "[" << __LINE__ << "]\tresult display cis with explicit angle input has no radian suffix\t[NEW]" << endl
                     << "\tExpression: " << tc.expression.toUtf8().constData() << endl
                     << "\tError     : " << qPrintable(eval->error()) << endl;
                continue;
            }

            session->addHistoryEntry(HistoryEntry(
                tc.expression,
                value,
                eval->interpretedExpression()));

            TestableResultDisplay display;
            display.resize(800, 600);
            display.refresh();

            ++eval_total_tests;
            const QString expressionLine = display.document()->findBlockByNumber(0).text();
            const QString resultLine = display.document()->findBlockByNumber(1).text();
            const bool expressionLineOk =
                tc.expectedExpressionLine.isEmpty()
                || expressionLine == tc.expectedExpressionLine;
            if (!expressionLineOk || resultLine != tc.expectedResultLine) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << __FILE__ << "[" << __LINE__ << "]\tresult display cis with explicit angle input has no radian suffix\t[NEW]" << endl
                     << "\tExpression: " << tc.expression.toUtf8().constData() << endl
                     << "\tExpr line : " << expressionLine.toUtf8().constData() << endl
                     << "\tExpected  : " << tc.expectedExpressionLine.toUtf8().constData() << endl
                     << "\tLine      : " << resultLine.toUtf8().constData() << endl
                     << "\tExpected  : " << tc.expectedResultLine.toUtf8().constData() << endl;
            }
        }
    };
    auto checkPhasorOutputsWithExplicitAngleUnitsHaveNoRadianSuffix = [&]() {
        settings->angleUnit = 'r';
        settings->imaginaryUnit = 'j';
        settings->resultFormat = 'g';
        settings->resultComplexForm = ComplexForm::Rectangular;
        CMath::setImaginaryUnitSymbol(QLatin1Char('j'));
        Evaluator::instance()->initializeAngleUnits();

        const QString phasorOp(MathDsl::PhasorOp);
        struct Case {
            QString expression;
            QString expectedResultLine;
        };
        const Case cases[] = {
            {
                QStringLiteral("3 ") + phasorOp + QStringLiteral(" 200 [gon]"),
                QString::fromUtf8("= −3")
            },
            {
                QStringLiteral("3 ") + phasorOp + QString::fromUtf8(" 200°"),
                QString()
            },
            {
                QStringLiteral("3 ") + phasorOp + QStringLiteral(" 200 [rev]"),
                QStringLiteral("= 3")
            },
            {
                QStringLiteral("pi ") + phasorOp + QString::fromUtf8(" 0°"),
                QString()
            }
        };

        for (const Case& tc : cases) {
            session->clearHistory();
            eval->setExpression(tc.expression);
            const Quantity value = eval->evalUpdateAns();

            ++eval_total_tests;
            if (!eval->error().isEmpty()) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << __FILE__ << "[" << __LINE__ << "]\tresult display phasor with explicit angle input has no radian suffix\t[NEW]" << endl
                     << "\tExpression: " << tc.expression.toUtf8().constData() << endl
                     << "\tError     : " << qPrintable(eval->error()) << endl;
                continue;
            }

            session->addHistoryEntry(HistoryEntry(
                tc.expression,
                value,
                eval->interpretedExpression()));

            TestableResultDisplay display;
            display.resize(800, 600);
            display.refresh();

            ++eval_total_tests;
            const QString resultLine = display.document()->findBlockByNumber(1).text();
            const bool expectedLineOk =
                tc.expectedResultLine.isEmpty()
                || resultLine == tc.expectedResultLine;
            const bool hasAngleSuffix =
                resultLine.endsWith(QString(MathDsl::QuantSp) + Units::angleModeUnitSymbol('r'))
                || resultLine.endsWith(QStringLiteral(" ") + Units::angleModeUnitSymbol('r'))
                || resultLine.endsWith(Units::angleModeUnitSymbol('r'));
            if (!expectedLineOk
                || hasAngleSuffix
                || resultLine.contains(QString(MathDsl::UnitStart))
                || resultLine.contains(QString(MathDsl::UnitEnd))) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << __FILE__ << "[" << __LINE__ << "]\tresult display phasor with explicit angle input has no radian suffix\t[NEW]" << endl
                     << "\tExpression: " << tc.expression.toUtf8().constData() << endl
                     << "\tLine      : " << resultLine.toUtf8().constData() << endl
                     << "\tExpected  : complex phasor result with no angle suffix or []" << endl;
            }
        }
    };

    checkAngleModeSuffix('r', Units::angleModeUnitSymbol('r'), false,
                         "result display angle suffix in radian mode");
    checkAngleModeSuffix('d', Units::angleModeUnitSymbol('d'), true,
                         "result display angle suffix in degree mode");
    checkAngleModeSuffix('g', Units::angleModeUnitSymbol('g'), false,
                         "result display angle suffix in gradian mode");
    checkAngleModeSuffix('t', Units::angleModeUnitSymbol('t'), false,
                         "result display angle suffix in turn mode");
    checkAngleModeSuffix('v', Units::angleModeUnitSymbol('v'), false,
                         "result display angle suffix in revolution mode");
    checkSingleFieldAngleLiteralsKeepAutomaticDegreeOutput();
    checkTrigOutputHasNoAngleSuffix('r',
                                    "result display trig output has no radian suffix");
    checkTrigOutputHasNoAngleSuffix('d',
                                    "result display trig output has no degree suffix");
    checkCisOutputsWithExplicitAngleUnitsHaveNoRadianSuffix();
    checkPhasorOutputsWithExplicitAngleUnitsHaveNoRadianSuffix();
    checkSimplifiedLineForRepeatedTrigWithDegreeSignInResultDisplay();
    checkSimplifiedLineForMixedDegreeAliasesInResultDisplay();
    checkScientificAngleUnitSpacing(
        QStringLiteral("1e8 [arcsecond]"),
        QString::fromUtf8("°"),
        "result display scientific degree suffix keeps QuantSp");
    checkScientificAngleUnitSpacing(
        QStringLiteral("1e8 [arcsecond] -> [arcminute]"),
        QString::fromUtf8("′"),
        "result display scientific arcminute suffix keeps QuantSp");
    checkScientificAngleUnitSpacing(
        QStringLiteral("1e8 [arcsecond] -> [arcsecond]"),
        QString::fromUtf8("″"),
        "result display scientific arcsecond suffix keeps QuantSp");

    settings->angleUnit = 'r';
    Evaluator::instance()->initializeAngleUnits();
    session->clearHistory();
    eval->setExpression(QString::fromUtf8("1°2′3″"));
    const Quantity sexagesimalValue = eval->evalUpdateAns();
    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tresult display angle suffix for sexagesimal literal\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        session->addHistoryEntry(HistoryEntry(
            QString::fromUtf8("1°2′3″"),
            sexagesimalValue,
            eval->interpretedExpression()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();

        ++eval_total_tests;
        const QString resultLine = display.document()->findBlockByNumber(1).text();
        const QString expectedEnding = QString(MathDsl::QuantSp) + Units::angleModeUnitSymbol('r');
        if (!resultLine.endsWith(expectedEnding)
            || resultLine.contains(QString(MathDsl::UnitStart))
            || resultLine.contains(QString(MathDsl::UnitEnd))) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tresult display angle suffix for sexagesimal literal\t[NEW]" << endl
                 << "\tLine     : " << resultLine.toUtf8().constData() << endl
                 << "\tExpected : ends with "
                 << expectedEnding.toUtf8().constData()
                 << " and has no []" << endl;
        }
    }

    settings->angleUnit = 'r';
    Evaluator::instance()->initializeAngleUnits();
    session->clearHistory();
    eval->setExpression(QString::fromUtf8("−57°17′44.80624709635515647336″"));
    const Quantity negativeSexagesimalValue = eval->evalUpdateAns();
    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tresult display angle suffix for negative sexagesimal literal\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        session->addHistoryEntry(HistoryEntry(
            QString::fromUtf8("−57°17′44.80624709635515647336″"),
            negativeSexagesimalValue,
            eval->interpretedExpression()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();

        ++eval_total_tests;
        const QString resultLine = display.document()->findBlockByNumber(1).text();
        const QString expectedEnding = QString(MathDsl::QuantSp) + Units::angleModeUnitSymbol('r');
        if (!resultLine.endsWith(expectedEnding)
            || resultLine.contains(QString(MathDsl::UnitStart))
            || resultLine.contains(QString(MathDsl::UnitEnd))) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tresult display angle suffix for negative sexagesimal literal\t[NEW]" << endl
                 << "\tLine     : " << resultLine.toUtf8().constData() << endl
                 << "\tExpected : ends with "
                 << expectedEnding.toUtf8().constData()
                 << " and has no []" << endl;
        }
    }

    settings->angleUnit = 'd';
    Evaluator::instance()->initializeAngleUnits();
    session->clearHistory();
    eval->setExpression(QStringLiteral("1 [rev]→[°]"));
    const Quantity degreeConversionValue = eval->evalUpdateAns();
    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tresult display spacing for degree conversion target\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        session->addHistoryEntry(HistoryEntry(
            QStringLiteral("1 [rev]→[°]"),
            degreeConversionValue,
            eval->interpretedExpression()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();

        ++eval_total_tests;
        const QString resultLine = display.document()->findBlockByNumber(1).text();
        if (!resultLine.endsWith(QStringLiteral("360°"))) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tresult display spacing for degree conversion target\t[NEW]" << endl
                 << "\tLine     : " << resultLine.toUtf8().constData() << endl
                 << "\tExpected : ends with 360°" << endl;
        }
    }

    settings->angleUnit = 'd';
    Evaluator::instance()->initializeAngleUnits();
    session->clearHistory();
    eval->setExpression(QStringLiteral("1 [rev] -> [arcmin]"));
    const Quantity arcminuteConversionValue = eval->evalUpdateAns();
    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tresult display spacing for arcminute conversion target\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        session->addHistoryEntry(HistoryEntry(
            QStringLiteral("1 [rev] -> [arcmin]"),
            arcminuteConversionValue,
            eval->interpretedExpression()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();

        ++eval_total_tests;
        const QString resultLine = display.document()->findBlockByNumber(1).text();
        if (!resultLine.endsWith(QString::fromUtf8("21600′"))) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tresult display spacing for arcminute conversion target\t[NEW]" << endl
                 << "\tLine     : " << resultLine.toUtf8().constData() << endl
                 << "\tExpected : ends with 21600′" << endl;
        }
    }

    settings->angleUnit = oldAngleUnit;
    settings->imaginaryUnit = oldImaginaryUnit;
    settings->resultFormat = oldResultFormat;
    settings->resultComplexForm = oldResultComplexForm;
    settings->simplifyResultExpressions = oldSimplifyResultExpressions;
    CMath::setImaginaryUnitSymbol(QChar(oldImaginaryUnit));
    Evaluator::instance()->initializeAngleUnits();
    session->clearHistory();
}

void test_value_unit_separator_normalization()
{
    const QString expectedWithSeparator = QStringLiteral("1")
        + QString(MathDsl::QuantSp)
        + QStringLiteral("[kg]");
    const QString expectedHexWithSeparator = QStringLiteral("0xA")
        + QString(MathDsl::QuantSp)
        + QStringLiteral("[kg]");

    ++eval_total_tests;
    const QString noSpaceInput =
        DisplayFormatUtils::applyValueUnitSpacingForDisplay(QStringLiteral("1[kg]"));
    if (noSpaceInput != expectedWithSeparator) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tnormalize value-unit without space\t[NEW]" << endl
             << "\tResult   : " << noSpaceInput.toUtf8().constData() << endl
             << "\tExpected : " << expectedWithSeparator.toUtf8().constData() << endl;
    }

    ++eval_total_tests;
    const QString regularSpaceInput =
        DisplayFormatUtils::applyValueUnitSpacingForDisplay(QStringLiteral("1 [kg]"));
    if (regularSpaceInput != expectedWithSeparator) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tnormalize value-unit regular space\t[NEW]" << endl
             << "\tResult   : " << regularSpaceInput.toUtf8().constData() << endl
             << "\tExpected : " << expectedWithSeparator.toUtf8().constData() << endl;
    }

    ++eval_total_tests;
    const QString noSpaceHexInput =
        DisplayFormatUtils::applyValueUnitSpacingForDisplay(QStringLiteral("0xA[kg]"));
    if (noSpaceHexInput != expectedHexWithSeparator) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tnormalize value-unit hex without space\t[NEW]" << endl
             << "\tResult   : " << noSpaceHexInput.toUtf8().constData() << endl
             << "\tExpected : " << expectedHexWithSeparator.toUtf8().constData() << endl;
    }

    ++eval_total_tests;
    const QString regularSpaceHexInput =
        DisplayFormatUtils::applyValueUnitSpacingForDisplay(QStringLiteral("0xA [kg]"));
    if (regularSpaceHexInput != expectedHexWithSeparator) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tnormalize value-unit hex regular space\t[NEW]" << endl
             << "\tResult   : " << regularSpaceHexInput.toUtf8().constData() << endl
             << "\tExpected : " << expectedHexWithSeparator.toUtf8().constData() << endl;
    }
}

void test_result_display_preserves_standalone_sexagesimal_angles_without_implicit_conversion()
{
    Settings* settings = Settings::instance();
    Session* session = evalSession;
    const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
    const bool oldMultipleResultLinesEnabled = settings->multipleResultLinesEnabled;
    const char oldResultFormat = settings->resultFormat;
    const int oldResultPrecision = settings->resultPrecision;
    const char oldAngleUnit = settings->angleUnit;

    settings->simplifyResultExpressions = false;
    settings->multipleResultLinesEnabled = false;
    settings->resultPrecision = -1;
    settings->angleUnit = 'd';
    Evaluator::instance()->initializeAngleUnits();

    struct Case {
        char format;
        const char* label;
    };
    const Case cases[] = {
        {'s', "sexagesimal format preserves standalone sexagesimal angle"},
        {'g', "automatic decimal format preserves standalone sexagesimal angle"}
    };

    for (const Case& tc : cases) {
        settings->resultFormat = tc.format;
        session->clearHistory();
        eval->setExpression(QString::fromUtf8("1°2′3″"));
        const Quantity value = eval->evalUpdateAns();

        ++eval_total_tests;
        if (!eval->error().isEmpty()) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << tc.label << "\t[NEW]" << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
            continue;
        }

        session->addHistoryEntry(HistoryEntry(
            QString::fromUtf8("1°2′3″"),
            value,
            eval->interpretedExpression()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();

        const QString resultLine = display.document()->findBlockByNumber(1).text();
        const QString expressionLine = display.document()->findBlockByNumber(0).text();

        ++eval_total_tests;
        if (expressionLine != QString::fromUtf8("1°2′3″")) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << tc.label << " expression line\t[NEW]" << endl
                 << "\tLine     : " << expressionLine.toUtf8().constData() << endl
                 << "\tExpected : 1°2′3″" << endl;
        }

        ++eval_total_tests;
        if (!resultLine.contains(QString::fromUtf8("°"))
            || !resultLine.contains(QString::fromUtf8("′"))
            || !resultLine.contains(QString::fromUtf8("″"))
            || resultLine.contains(QString::fromUtf8("[″]"))
            || resultLine.contains(QString::fromUtf8("1.034"))) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << tc.label << " result line\t[NEW]" << endl
                 << "\tLine     : " << resultLine.toUtf8().constData() << endl
                 << "\tExpected : sexagesimal angle with no implicit [″] or decimal degrees" << endl;
        }
    }

    settings->simplifyResultExpressions = oldSimplifyResultExpressions;
    settings->multipleResultLinesEnabled = oldMultipleResultLinesEnabled;
    settings->resultFormat = oldResultFormat;
    settings->resultPrecision = oldResultPrecision;
    settings->angleUnit = oldAngleUnit;
    Evaluator::instance()->initializeAngleUnits();
    session->clearHistory();
}

void test_result_display_adds_simplified_line_for_unit_conversion_when_interpreted_is_empty()
{
    Settings* settings = Settings::instance();
    Session* session = evalSession;
    const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
    const char oldUnitExponentStyle = settings->unitNegativeExponentStyle;

    settings->simplifyResultExpressions = true;
    settings->unitNegativeExponentStyle = Settings::UnitNegativeExponentSuperscript;
    setRuntimeUnitNegativeExponentStyle(Settings::UnitNegativeExponentSuperscript);
    session->clearHistory();

    const QString expression =
        QStringLiteral("molmass(C6H12O6) * molmass(C6H12O6) -> [g²/mol²]");
    eval->setExpression(expression);
    const Quantity value = eval->evalUpdateAns();

    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\tresult display simplified line for conversion expression\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        // Reproduce the display path where interpreted text may be empty.
        session->addHistoryEntry(HistoryEntry(expression, value, QString()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();

        ++eval_total_tests;
        const QString line1 = display.document()->findBlockByNumber(1).text();
        const QString line2 = display.document()->findBlockByNumber(2).text();
        const bool hasSimplifiedLine =
            line1.startsWith(QStringLiteral("= "))
            && line1.contains(QString::fromUtf8("molmass²(C6H12O6)"));
        const bool hasFinalResultLine =
            line2.startsWith(QStringLiteral("= "))
            && line2.contains(QString::fromUtf8("32456.184336"))
            && line2.contains(QString::fromUtf8("g²"))
            && line2.contains(QString::fromUtf8("mol⁻²"));
        if (!hasSimplifiedLine || !hasFinalResultLine) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\tresult display simplified line for conversion expression\t[NEW]" << endl
                 << "\tText     : " << display.document()->toPlainText().toUtf8().constData() << endl
                 << "\tExpected : simplified molmass² line and final result line" << endl;
        }
    }

    settings->simplifyResultExpressions = oldSimplifyResultExpressions;
    settings->unitNegativeExponentStyle = oldUnitExponentStyle;
    setRuntimeUnitNegativeExponentStyle(oldUnitExponentStyle);
    session->clearHistory();
}

void test_result_display_adds_simplified_line_for_unit_conversion_with_interpreted_expression()
{
    Settings* settings = Settings::instance();
    Session* session = evalSession;
    const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
    const char oldUnitExponentStyle = settings->unitNegativeExponentStyle;

    settings->simplifyResultExpressions = true;
    settings->unitNegativeExponentStyle = Settings::UnitNegativeExponentSuperscript;
    setRuntimeUnitNegativeExponentStyle(Settings::UnitNegativeExponentSuperscript);
    session->clearHistory();

    const QString expression =
        QStringLiteral("molmass(C6H12O6) * molmass(C6H12O6) -> [g²/mol²]");
    eval->setExpression(expression);
    const Quantity value = eval->evalUpdateAns();

    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__
             << "]\tresult display simplified line for conversion with interpreted expression\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
    } else {
        session->addHistoryEntry(HistoryEntry(expression, value, eval->interpretedExpression()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();

        ++eval_total_tests;
        const QString line1 = display.document()->findBlockByNumber(1).text();
        const QString line2 = display.document()->findBlockByNumber(2).text();
        const bool hasSimplifiedLine =
            line1.startsWith(QStringLiteral("= "))
            && line1.contains(QString::fromUtf8("molmass²(C6H12O6)"));
        const bool hasFinalResultLine =
            line2.startsWith(QStringLiteral("= "))
            && line2.contains(QString::fromUtf8("32456.184336"))
            && line2.contains(QString::fromUtf8("g²"))
            && line2.contains(QString::fromUtf8("mol⁻²"));
        if (!hasSimplifiedLine || !hasFinalResultLine) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__
                 << "]\tresult display simplified line for conversion with interpreted expression\t[NEW]" << endl
                 << "\tText     : " << display.document()->toPlainText().toUtf8().constData() << endl
                 << "\tExpected : simplified molmass² line and final result line" << endl;
        }
    }

    settings->simplifyResultExpressions = oldSimplifyResultExpressions;
    settings->unitNegativeExponentStyle = oldUnitExponentStyle;
    setRuntimeUnitNegativeExponentStyle(oldUnitExponentStyle);
    session->clearHistory();
}

void test_result_display_shows_pi_multiples_for_radian_angle_results()
{
    Settings* settings = Settings::instance();
    Session* session = evalSession;
    const char oldAngleUnit = settings->angleUnit;
    const char oldResultFormat = settings->resultFormat;
    const bool oldSimplify = settings->simplifyResultExpressions;
    const bool oldMultipleResultLinesEnabled = settings->multipleResultLinesEnabled;

    settings->resultFormat = 'g';
    settings->simplifyResultExpressions = false;
    settings->multipleResultLinesEnabled = false;

    auto normalizeDisplaySpaces = [](QString text) {
        text.replace(MathDsl::QuantSp, QLatin1Char(' '));
        text.replace(UnicodeChars::NoBreakSpace, QLatin1Char(' '));
        return text;
    };

    auto checkPiLine = [&](char angleUnit,
                           const QString& expression,
                           const QString& expectedPiLine,
                           const char* label) {
        settings->angleUnit = angleUnit;
        Evaluator::instance()->initializeAngleUnits();
        session->clearHistory();

        eval->setExpression(expression);
        const Quantity value = eval->evalUpdateAns();

        ++eval_total_tests;
        if (!eval->error().isEmpty()) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << label << "\t[NEW]" << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
            return;
        }

        session->addHistoryEntry(HistoryEntry(expression, value, eval->interpretedExpression()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();

        const QString text = display.document()->toPlainText();
        const QString normalizedText = normalizeDisplaySpaces(text);
        const QString normalizedExpected = normalizeDisplaySpaces(expectedPiLine);
        ++eval_total_tests;
        if (!normalizedText.contains(normalizedExpected)) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << label << "\t[NEW]" << endl
                 << "\tExpression: " << expression.toUtf8().constData() << endl
                 << "\tText      : " << text.toUtf8().constData() << endl
                 << "\tExpected  : contains "
                 << expectedPiLine.toUtf8().constData() << endl;
        }
    };

    const QString radSuffix = QString(MathDsl::QuantSp) + Units::angleModeUnitSymbol('r');
    const QString multiplication = QString(MathDsl::MulDotWrapSp)
        + QString(MathDsl::MulDotOp)
        + QString(MathDsl::MulDotWrapSp);
    const QString division = QString(MathDsl::DivWrap)
        + QString(MathDsl::DivOp)
        + QString(MathDsl::DivWrap);

    checkPiLine(
        'r',
        QString::fromUtf8("360°"),
        QStringLiteral("= 2") + multiplication + QString::fromUtf8("π") + radSuffix,
        "result display adds 2·pi rad line for 360 degree input in radian mode");
    checkPiLine(
        'd',
        QString::fromUtf8("180° -> [rad]"),
        QStringLiteral("= ") + QString::fromUtf8("π") + radSuffix,
        "result display adds pi rad line for explicit degree-to-radian conversion");
    checkPiLine(
        'r',
        QString::fromUtf8("270°"),
        QStringLiteral("= 3") + division + QStringLiteral("2")
            + multiplication + QString::fromUtf8("π") + radSuffix,
        "result display adds 3/2·pi rad line for 270 degree input in radian mode");
    checkPiLine(
        'd',
        QStringLiteral("50 [gon] -> [rad]"),
        QStringLiteral("= ") + QString::fromUtf8("π") + division + QStringLiteral("4") + radSuffix,
        "result display adds pi/4 rad line for gradian-to-radian conversion");
    checkPiLine(
        'r',
        QString::fromUtf8("180″"),
        QStringLiteral("= ") + QString::fromUtf8("π") + division + QStringLiteral("3600") + radSuffix,
        "result display adds pi/3600 rad line for arcsecond input in radian mode");
    checkPiLine(
        'r',
        QString::fromUtf8("180°"),
        QStringLiteral("= ") + QString::fromUtf8("π") + radSuffix,
        "result display adds pi rad line for degree input in radian mode");
    checkPiLine(
        'r',
        QString::fromUtf8("180′"),
        QStringLiteral("= ") + QString::fromUtf8("π") + division + QStringLiteral("60") + radSuffix,
        "result display adds pi/60 rad line for arcminute input in radian mode");

    auto checkArctanDedup = [&](const QString& expression,
                                const QString& expectedPiLine,
                                const QString& redundantLine,
                                const char* label) {
        settings->angleUnit = 'r';
        Evaluator::instance()->initializeAngleUnits();
        session->clearHistory();
        eval->setExpression(expression);
        const Quantity arctanValue = eval->evalUpdateAns();
        ++eval_total_tests;
        if (!eval->error().isEmpty()) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << label << "\t[NEW]" << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
            return;
        }

        session->addHistoryEntry(HistoryEntry(expression, arctanValue, eval->interpretedExpression()));

        TestableResultDisplay display;
        display.resize(800, 600);
        display.refresh();

        const QString text = display.document()->toPlainText();
        const QStringList lines = normalizeDisplaySpaces(text).split(QLatin1Char('\n'));
        const bool hasPiLine = lines.contains(normalizeDisplaySpaces(expectedPiLine));
        const bool hasRedundantLine = lines.contains(normalizeDisplaySpaces(redundantLine));

        ++eval_total_tests;
        if (!hasPiLine || hasRedundantLine) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\t" << label << "\t[NEW]" << endl
                 << "\tText     : " << text.toUtf8().constData() << endl
                 << "\tExpected : contains "
                 << expectedPiLine.toUtf8().constData()
                 << " and does not contain "
                 << redundantLine.toUtf8().constData() << endl;
        }
    };

    checkArctanDedup(
        QStringLiteral("arctan(1)"),
        QStringLiteral("= ") + QString::fromUtf8("π") + division + QStringLiteral("4") + radSuffix,
        QStringLiteral("= ") + QString::fromUtf8("π") + division + QStringLiteral("4"),
        "result display omits redundant trig symbolic line when pi/4 rad line exists");
    checkArctanDedup(
        QString::fromUtf8("arctan(−1)"),
        QStringLiteral("= ") + QString::fromUtf8("−π") + division + QStringLiteral("4") + radSuffix,
        QStringLiteral("= ") + QString::fromUtf8("-π") + division + QStringLiteral("4"),
        "result display omits redundant trig symbolic line when -pi/4 rad line exists");

    settings->angleUnit = oldAngleUnit;
    settings->resultFormat = oldResultFormat;
    settings->simplifyResultExpressions = oldSimplify;
    settings->multipleResultLinesEnabled = oldMultipleResultLinesEnabled;
    Evaluator::instance()->initializeAngleUnits();
    session->clearHistory();
}

void test_result_display_shows_exact_geometry_results()
{
    Settings* settings = Settings::instance();
    const char oldAngle = settings->angleUnit;
    const char oldFormat = settings->resultFormat;
    const bool oldMultiple = settings->multipleResultLinesEnabled;
    settings->multipleResultLinesEnabled = false;

    struct Example {
        const char* expression;
        const char* exactLine;
        qsizetype lineCount;
        char angle = 'r';
        char format = 'g';
    };
    const Example examples[] = {
        {"hypot(1; 1)", "√(2)", 2},
        {"hypot(1; 1; 1)", "√(3)", 1, 'r', 'r'},
        {"hypot(1/3; 1/4)", "5/12", 2},
        {"area_circle(2)", "4·π", 2},
        {"area_circle 2", "4·π", 2},
        {"(2*AREA_CIRCLE(2))", "8·π", 2},
        {"area_circular_sector(1; 90[deg])", "π/4", 2},
        {"area_circular_sector(1; 90°)", "π/4", 2, 'd'},
        {"area_circular_sector(1; arccos(0))", "π/4", 2},
        {"area_circular_sector(1; 90[deg])", "π/4", 1, 'd', 'r'},
        {"area_annular_sector(3; 2; 180[deg])", "5/2·π", 1, 'r', 'r'},
        {"area_torus(3; 1)", "12·π²", 2},
        {"volume_sphere(3)", "36·π", 2},
        {"volume_cylinder(10[cm]; 20[cm]) -> [L]", "2·πL", 2},
        {"area_circular_sector(1[m]; 90[deg]) -> [m^2]", "(π/4)m²", 2},
        {"area_circle(1[cm]) -> [m^2]", "(π/10000)m²", 2},
        {"area_circle(2) - area_circle(3)", "−5·π", 2},
        {"arccos(-area_square(1))", "πrad", 2},
        {"area_square(2)", "4", 1},
        {"area_circular_sector(1; 0[deg])", "0", 1},
        {"area_circular_sector(1; 89.999999999999999999999999[deg])", nullptr, 1},
        {"area_rounded_rectangle(4; 2; 1)", "4+π", 2},
        {"area_stadium(3; 1)", "6+π", 2},
        {"area_square(1) - area_circle(1)", "1−π", 2},
        {"area_stadium(3[m]; 1[m]) -> [m^2]", "(6+π)m²", 2},
        {"area_rectangular_pyramid_lateral(8; 6; 4)", "40+24·√(2)", 2},
        {"area_regular_tetrahedron(2)", "4·√(3)", 2},
        {"volume_regular_tetrahedron(2)", "2·√(2)/3", 2},
        {"volume_regular_dodecahedron(1)", "(15+7·√(5))/4", 2},
        {"area_tetrahedron({{0;0;0}; {1;0;0}; {0;1;0}; {0;0;1}})", "(3+√(3))/2", 2},
        {"-area_tetrahedron({{0;0;0}; {1;0;0}; {0;1;0}; {0;0;1}})", "(−3−√(3))/2", 2},
        {"area_tetrahedron({{0;0;0}; {1;0;0}; {0;1;0}; {0;0;1}})", "(3+√(3))/2", 1, 'r', 'r'},
        {"area_tetrahedron({{0;0;0}; {1;0;0}; {0;1;0}; {0;0;1}}; 1[cm]) -> [m^2]",
         "((3+√(3))/20000)m²", 2},
        {"volume_tetrahedron({{0;0;0}; {1;0;0}; {0;1;0}; {0;0;1}})", "1/6", 2},
        {"area_rectangle(1/2; 1)", "0.5", 1},
        {"area_ellipsoid(3; 2; 1)", nullptr, 1},
        {"area_square(1) + sqrt(3) + 1e-27", nullptr, 1},
        {"pi ? area_circle(1)", nullptr, 1}
    };

    for (const Example& example : examples) {
        settings->angleUnit = example.angle;
        settings->resultFormat = example.format;
        eval->initializeAngleUnits();
        const QString expression = QString::fromUtf8(example.expression);
        eval->setExpression(expression);
        const Quantity result = eval->evalUpdateAns();
        const QStringList lines = ResultLineFormatUtils::formatResultLinesForDisplay(
            expression, eval->interpretedExpression(), result, false, true, eval, true);
        QString compactFirstLine = lines.value(0);
        compactFirstLine.remove(QRegularExpression(QStringLiteral("[\\s\\p{Zs}]+")));
        const bool incorrectAngleUnit = expression.startsWith(QStringLiteral("area_"))
            && std::any_of(lines.cbegin(), lines.cend(), [](const QString& line) {
                return line.simplified().endsWith(QStringLiteral(" rad")) || line.endsWith(MathDsl::Deg);
            });
        ++eval_total_tests;
        if (!eval->error().isEmpty() || lines.size() != example.lineCount
            || incorrectAngleUnit
            || (example.exactLine && compactFirstLine != QString::fromUtf8(example.exactLine))) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\texact geometry result line\t[NEW]"
                 << "\n\tExpression: " << example.expression
                 << "\n\tResult: " << qPrintable(lines.join(QStringLiteral(" | "))) << endl;
        }
    }

    settings->angleUnit = oldAngle;
    settings->resultFormat = oldFormat;
    settings->multipleResultLinesEnabled = oldMultiple;
    eval->initializeAngleUnits();
}

void test_result_display_compacts_bracketed_degree_inside_trig_call()
{
    Settings* settings = Settings::instance();
    Session* session = evalSession;
    const char oldAngleUnit = settings->angleUnit;

    settings->angleUnit = 'r';
    Evaluator::instance()->initializeAngleUnits();
    session->clearHistory();

    const QString expr = QString::fromUtf8("tan(180°)");
    eval->setExpression(expr);
    const Quantity value = eval->evalUpdateAns();

    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate tan(180°) compact-degree display case\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        settings->angleUnit = oldAngleUnit;
        Evaluator::instance()->initializeAngleUnits();
        session->clearHistory();
        return;
    }

    session->addHistoryEntry(HistoryEntry(expr, value, eval->interpretedExpression()));

    TestableResultDisplay display;
    display.resize(800, 600);
    display.refresh();

    const QString expressionLine = display.document()->findBlockByNumber(0).text();
    const QString resultLine = display.document()->findBlockByNumber(1).text();

    ++eval_total_tests;
    if (expressionLine != expr) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tresult display keeps compact degree suffix in trig expression line\t[NEW]" << endl
             << "\tLine     : " << expressionLine.toUtf8().constData() << endl
             << "\tExpected : " << expr.toUtf8().constData() << endl;
    }

    ++eval_total_tests;
    if (!resultLine.startsWith(QStringLiteral("= 0"))) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tresult display tan(180°) numeric line\t[NEW]" << endl
             << "\tLine     : " << resultLine.toUtf8().constData() << endl
             << "\tExpected : starts with '= 0'" << endl;
    }

    settings->angleUnit = oldAngleUnit;
    Evaluator::instance()->initializeAngleUnits();
    session->clearHistory();
}

void test_trig_symbolic_fraction_half()
{
    eval->setExpression(QStringLiteral("cos(pi/3)"));
    const Quantity value = eval->evalUpdateAns();

    ++eval_total_tests;
    if (!eval->error().isEmpty()) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tevaluate cos(pi/3) for trig symbolic fraction\t[NEW]" << endl
             << "\tError: " << qPrintable(eval->error()) << endl;
        return;
    }

    const QString expected = QStringLiteral("1")
        + QString(MathDsl::AddWrap)
        + QStringLiteral("/")
        + QString(MathDsl::AddWrap)
        + QStringLiteral("2");
    const QString symbolic = NumberFormatter::formatTrigSymbolic(value);
    ++eval_total_tests;
    if (symbolic != expected) {
        ++eval_failed_tests;
        ++eval_new_failed_tests;
        cerr << __FILE__ << "[" << __LINE__ << "]\tformat trig symbolic half\t[NEW]" << endl
             << "\tResult   : " << symbolic.toUtf8().constData() << endl
             << "\tExpected : " << expected.toUtf8().constData() << endl;
    }
}

void test_interpreted_quotient_simplification()
{
    const QString dot = space + QString(MathDsl::MulDotOp) + space;
    const QString plus = space + QString(MathDsl::AddOp) + space;
    const QString minus(UnicodeChars::MinusSign);
    struct SimplificationCase {
        QString expression;
        QString simplified;
        QString displayed;
    };
    const SimplificationCase cases[] = {
        {QStringLiteral("ans/9"), QStringLiteral("ans/9"),
         QStringLiteral("ans") + slash + QStringLiteral("9")},
        {QStringLiteral("ans/0.25"), QStringLiteral("ans/0.25"),
         QStringLiteral("ans") + slash + QStringLiteral("0.25")},
        {QStringLiteral("e/7"), QStringLiteral("e/7"),
         QStringLiteral("e") + slash + QStringLiteral("7")},
        {QStringLiteral("cos(pi)/11"), QStringLiteral("cos(pi)/11"),
         QStringLiteral("cos(pi)") + slash + QStringLiteral("11")},
        {QStringLiteral("ans^2/13"), QStringLiteral("ans^2/13"),
         QString::fromUtf8("ans²") + slash + QStringLiteral("13")},
        {QStringLiteral("ans*e/5"), QString::fromUtf8("ans·e/5"),
         QStringLiteral("ans") + dot + QStringLiteral("e") + slash + QStringLiteral("5")},
        {QStringLiteral("ans/(17*e)"), QString::fromUtf8("ans/(17·e)"),
         QStringLiteral("ans") + slash + QStringLiteral("(17") + dot + QStringLiteral("e)")},
        {QStringLiteral("(-ans)/8"), QStringLiteral("-ans/8"),
         minus + QStringLiteral("ans") + slash + QStringLiteral("8")},
        {QStringLiteral("ans/(-6)"), QStringLiteral("ans/(-6)"),
         QStringLiteral("ans") + slash + QStringLiteral("(") + minus + QStringLiteral("6)")},
        {QStringLiteral("ans/10+e/7"), QStringLiteral("ans/10+e/7"),
         QStringLiteral("ans") + slash + QStringLiteral("10")
             + plus + QStringLiteral("e") + slash + QStringLiteral("7")},
        {QStringLiteral("ans/12 ? previous answer"), QStringLiteral("ans/12"),
         QStringLiteral("ans") + slash + QStringLiteral("12")},
        {QString::fromUtf8("ans÷16"), QStringLiteral("ans/16"),
         QStringLiteral("ans") + slash + QStringLiteral("16")},
        {QStringLiteral("ans*ans/25"), QStringLiteral("1/25*ans^2"),
         QStringLiteral("1") + slash + QStringLiteral("25") + dot + QString::fromUtf8("ans²")},
        {QStringLiteral("6*ans/15"), QStringLiteral("2/5*ans"),
         QStringLiteral("2") + slash + QStringLiteral("5") + dot + QStringLiteral("ans")},
        {QStringLiteral("ans/2/7"), QStringLiteral("1/14*ans"),
         QStringLiteral("1") + slash + QStringLiteral("14") + dot + QStringLiteral("ans")},
        {QStringLiteral("ans*e/e/8"), QStringLiteral("1/8*ans"),
         QStringLiteral("1") + slash + QStringLiteral("8") + dot + QStringLiteral("ans")},
        {QStringLiteral("ans/1"), QStringLiteral("ans"), QStringLiteral("ans")}
    };

    for (const SimplificationCase& testCase : cases) {
        CHECK_EVAL("4", "4");
        CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(testCase.expression, testCase.displayed);
        if (!eval->error().isEmpty())
            continue;

        ++eval_total_tests;
        const QString simplified = Evaluator::simplifyInterpretedExpression(eval->interpretedExpression());
        if (simplified != testCase.simplified) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tinterpreted quotient simplification\t[NEW]" << endl
                 << "\tExpression : " << qPrintable(testCase.expression) << endl
                 << "\tSimplified : " << qPrintable(simplified) << endl
                 << "\tExpected   : " << qPrintable(testCase.simplified) << endl;
        }
    }
}

void test_random_result_simplification()
{
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "hide simplification for rand",
        QStringLiteral("2*rand()+3*rand()"), true);
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "hide simplification for randint",
        QStringLiteral("2*randint(23)+3*randint(23)"), true);
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "hide simplification for a nested random call",
        QStringLiteral("2*cos(RAND ())+3*cos(RAND ())"), true);
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "keep simplification when rand is only in a comment",
        QStringLiteral("2*cos(pi)+3*cos(pi) ? rand()"), false);

    CHECK_USERFUNC_SET("random_roll()=randint(23)");
    CHECK_USERFUNC_SET("wrapped_roll()=random_roll()");
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "hide simplification for a user function that calls randint",
        QStringLiteral("2*wrapped_roll()+3*wrapped_roll()"), true);
    eval->unsetUserFunction(QStringLiteral("wrapped_roll"));
    eval->unsetUserFunction(QStringLiteral("random_roll"));

    CHECK_USERFUNC_SET("rand_total(x)=x");
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "keep simplification for a similarly named user function",
        QStringLiteral("2*rand_total(2)+3*rand_total(2)"), false);
    eval->unsetUserFunction(QStringLiteral("rand_total"));

    // Saved lines are shown exactly as saved, even a random simplification
    // from an older version: nothing is checked or formatted again.
    Settings* settings = Settings::instance();
    const QScopedValueRollback<bool> simplify(settings->simplifyResultExpressions, false);
    const QString expression = QStringLiteral("2 · randint(23) + 3 · randint(23)");
    const QString result = QStringLiteral("= 92");
    EvaluationContext context;
    context.extras.append({'e', -1, ComplexForm::Default});
    QStringList savedLines = {expression, result, QStringLiteral("= 9.2e1")};
    savedLines.insert(1, QStringLiteral("= 5 · randint(23)"));
    HistoryEntry entry(expression, Quantity(92), expression, context);
    entry.setRenderedLines(savedLines);

    Session session;
    session.addHistoryEntry(entry);
    ResultDisplay display;
    display.setSession(&session);
    display.setInlineResults(false);

    ++eval_total_tests;
    const QString expected = savedLines.join(QLatin1Char('\n'));
    DisplayErrorOnMismatch(__FILE__, __LINE__, "show a saved random simplification as saved",
                           display.toPlainText().trimmed().toStdString(), qUtf8Printable(expected),
                           eval_failed_tests, eval_new_failed_tests);
}

void test_non_informative_numeric_simplified_row_suppression()
{
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "suppress simplified line for 1+2-3/2",
        QStringLiteral("1+2-3/2"), true);
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "suppress simplified line for 1+.5-1.5+3",
        QStringLiteral("1+.5-1.5+3"), true);
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "suppress simplified line for unicode multiply/divide arithmetic",
        QString::fromUtf8("2/3×4"), true);
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "suppress simplified line for numeric arithmetic with superscript power",
        QString::fromUtf8("213+12312+123+123×123/1×(312.12312312³)"), true);
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "suppress simplified line for numeric arithmetic with suffix comment",
        QString::fromUtf8("213+12312+123+123×123/1×(312.12312312³) ? ?????"), true);
    ++eval_total_tests;
    {
        Settings* settings = Settings::instance();
        const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
        const bool oldMultipleResultLinesEnabled = settings->multipleResultLinesEnabled;
        const char oldResultFormat = settings->resultFormat;
        const int oldResultPrecision = settings->resultPrecision;

        settings->simplifyResultExpressions = true;
        settings->multipleResultLinesEnabled = false;
        settings->resultFormat = 'f';
        settings->resultPrecision = 3;

        const QStringList expressions = {
            QString::fromUtf8("213+12312+123+123×123/1×(312.12312312³)"),
            QString::fromUtf8("213+12312+123+123×123/1×(312.12312312³) ? ?????")
        };
        for (const QString& expr : expressions) {
            eval->setExpression(expr);
            const Quantity value = eval->evalUpdateAns();
            if (!eval->error().isEmpty()) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << __FILE__ << "[" << __LINE__ << "]\tresult lines suppress duplicate numeric simplification\t[NEW]" << endl
                     << "\tError: " << qPrintable(eval->error()) << endl;
            } else {
                const QStringList lines = ResultLineFormatUtils::formatResultLinesForDisplay(
                    expr,
                    eval->interpretedExpression(),
                    value,
                    true,
                    true,
                    eval);
                if (lines.size() != 2 || lines.last().contains(QStringLiteral("876131"))) {
                    ++eval_failed_tests;
                    ++eval_new_failed_tests;
                    cerr << __FILE__ << "[" << __LINE__ << "]\tresult lines suppress duplicate numeric simplification\t[NEW]" << endl
                         << "\tExpression: " << expr.toUtf8().constData() << endl
                         << "\tLine count: " << lines.size() << endl;
                    for (const QString& line : lines)
                        cerr << "\tLine: " << line.toUtf8().constData() << endl;
                }
            }
        }

        settings->simplifyResultExpressions = oldSimplifyResultExpressions;
        settings->multipleResultLinesEnabled = oldMultipleResultLinesEnabled;
        settings->resultFormat = oldResultFormat;
        settings->resultPrecision = oldResultPrecision;
    }
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "do not suppress symbolic simplification",
        QStringLiteral("2*e*e-1"), false);
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "suppress commutative swap for 1+cos(pi)",
        QStringLiteral("1+cos(pi)"), true);
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "suppress additive reorder for 2*cos(3)+3-cbrt(3)",
        QStringLiteral("2*cos(3)+3-cbrt(3)"), true);
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "suppress removal of a leading factor of 1",
        QStringLiteral("1 · area_cube(23)"), true);
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "suppress removal of a trailing factor of 1",
        QStringLiteral("area_cube(23) * 1"), true);
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "suppress removal of 1 in a product",
        QStringLiteral("2 * 1 * area_cube(23)"), true);
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "suppress removal of a decimal factor of 1",
        QStringLiteral("1.0 * area_cube(23)"), true);
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "suppress removal of a factor of 1 from a group",
        QStringLiteral("1 * (area_cube(23) + 2)"), true);
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "do not suppress symbolic reduction with trailing 1 multiplier",
        QStringLiteral("cos (pi)^2/ cos pi  1"), false);
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "do not suppress symbolic reduction with explicit multiplication by 1",
        QStringLiteral("1*cos(pi)^2/cos(pi)"), false);
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("cos (pi)^2/ cos pi  1"),
        QStringLiteral("cos(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("1*cos(pi)^2/cos(pi)"),
        QStringLiteral("cos(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("2*cos(pi)^2/cos(pi)"),
        QStringLiteral("2")
            + QString(MathDsl::AddWrap)
            + QString(MathDsl::MulDotOp)
            + QString(MathDsl::AddWrap)
            + QStringLiteral("cos(pi)"));
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "do not suppress symbolic reduction when wrapped factor is multiplied",
        QStringLiteral("(cos(pi)^2/cos(pi))*2"), false);
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("(cos(pi)^2/cos(pi))*2"),
        QStringLiteral("2")
            + QString(MathDsl::AddWrap)
            + QString(MathDsl::MulDotOp)
            + QString(MathDsl::AddWrap)
            + QStringLiteral("cos(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QString::fromUtf8("cos(π) · cos(π) · cos(π) · cos(π)"),
        QString::fromUtf8("cos⁴(π)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QString::fromUtf8("cos(π) · cos(π) · cos(π) · cos(pi)"),
        QString::fromUtf8("cos⁴(π)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QString::fromUtf8("cos(π) · cos(pi) · cos(π) · cos(pi)"),
        QString::fromUtf8("cos⁴(π)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QString::fromUtf8("cos(π) · cos(π) · cos(π) ? foo"),
        QString::fromUtf8("cos³(π)"));
    ++eval_total_tests;
    {
        Settings* settings = Settings::instance();
        const bool oldSimplifyResultExpressions = settings->simplifyResultExpressions;
        settings->simplifyResultExpressions = true;

        const QString expr = QString::fromUtf8("cos(π) · cos(π) · cos(π) ? foo");
        eval->setExpression(expr);
        const Quantity value = eval->evalUpdateAns();
        if (!eval->error().isEmpty()) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tresult lines omit comment from simplified expression\t[NEW]" << endl
                 << "\tError: " << qPrintable(eval->error()) << endl;
        } else {
            const QStringList lines = ResultLineFormatUtils::formatResultLinesForDisplay(
                expr,
                eval->interpretedExpression(),
                value,
                true,
                true,
                eval);
            const QString expectedSimplified = QString::fromUtf8("= cos³(π)");
            if (lines.size() < 3
                || !lines.first().contains(QStringLiteral("? foo"))
                || lines.at(1) != expectedSimplified
                || lines.at(1).contains(QStringLiteral("? foo"))) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << __FILE__ << "[" << __LINE__ << "]\tresult lines omit comment from simplified expression\t[NEW]" << endl
                     << "\tLine count: " << lines.size() << endl;
                for (const QString& line : lines)
                    cerr << "\tLine: " << line.toUtf8().constData() << endl;
            }
        }

        settings->simplifyResultExpressions = oldSimplifyResultExpressions;
    }
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("(2*cos(pi)/(3*pi*4))*(343+4343)-2*e"),
        QStringLiteral("781")
            + QString(MathDsl::AddWrap)
            + QString(MathDsl::MulDotOp)
            + QString(MathDsl::AddWrap)
            + QStringLiteral("cos(pi)")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("/")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("pi")
            + QString(MathDsl::AddWrap)
            + QString(UnicodeChars::MinusSign)
            + QString(MathDsl::AddWrap)
            + QStringLiteral("2")
            + QString(MathDsl::AddWrap)
            + QString(MathDsl::MulDotOp)
            + QString(MathDsl::AddWrap)
            + QStringLiteral("e"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("cos(pi)^2/cos(pi)"),
        QStringLiteral("cos²(pi)")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("/")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("cos(pi)"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("cos(pi)^2/cos(pi) 1"),
        QStringLiteral("cos²(pi)")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("/")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("cos(pi)")
            + QString(MathDsl::AddWrap)
            + QString(MathDsl::MulDotOp)
            + QString(MathDsl::AddWrap)
            + QStringLiteral("1"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("cos(pi/3)^2^3"),
        QStringLiteral("cos(")
            + QStringLiteral("pi")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("/")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("3)^(2")
            + QString::fromUtf8("³)")
            );
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("cos(pi/3)^2^3"),
        QString::fromUtf8("cos⁸(pi")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("/")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("3)"));
    CHECK_DISPLAY_INTERPRETED(
        QStringLiteral("(cos(pi/3))^2^3"),
        QStringLiteral("cos(")
            + QStringLiteral("pi")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("/")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("3)^(2")
            + QString::fromUtf8("³)")
            );
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("(cos(pi/3))^2^3"),
        QString::fromUtf8("cos⁸(pi")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("/")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("3)"));
    ++eval_total_tests;
    {
        const QString superscriptInput = QString::fromUtf8("cos²(pi/3)³");
        const QString normalized = eval->autoFix(superscriptInput);
        const QString expectedNormalized = QStringLiteral("(cos(pi/3)^2)^3");
        if (normalized != expectedNormalized) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tcos²(pi/3)^3 autofix\t[NEW]" << endl
                 << "\tNormalized: " << normalized.toUtf8().constData() << endl
                 << "\tExpected  : " << expectedNormalized.toUtf8().constData() << endl;
        } else {
            eval->setExpression(normalized);
            eval->evalUpdateAns();
            if (!eval->error().isEmpty()) {
                ++eval_failed_tests;
                ++eval_new_failed_tests;
                cerr << __FILE__ << "[" << __LINE__ << "]\tcos²(pi/3)^3 eval\t[NEW]" << endl
                     << "\tError: " << qPrintable(eval->error()) << endl;
            } else {
                const QString displayed = Evaluator::formatInterpretedExpressionForDisplay(
                    eval->interpretedExpression(), eval);
                const QString expectedDisplayed =
                    QString::fromUtf8("(cos²(pi")
                    + QString(MathDsl::AddWrap)
                    + QStringLiteral("/")
                    + QString(MathDsl::AddWrap)
                    + QStringLiteral("3))")
                    + QString::fromUtf8("³");
                const QString expectedSimplified =
                    QString::fromUtf8("cos⁶(pi")
                    + QString(MathDsl::AddWrap)
                    + QStringLiteral("/")
                    + QString(MathDsl::AddWrap)
                    + QStringLiteral("3)");
                const QString simplifiedDisplayed = Evaluator::formatInterpretedExpressionSimplifiedForDisplay(
                    eval->interpretedExpression(), eval);
                if (displayed != expectedDisplayed || simplifiedDisplayed != expectedSimplified) {
                    ++eval_failed_tests;
                    ++eval_new_failed_tests;
                    cerr << __FILE__ << "[" << __LINE__ << "]\tcos²(pi/3)^3 display\t[NEW]" << endl
                         << "\tDisplayed: " << displayed.toUtf8().constData() << endl
                         << "\tExpected : " << expectedDisplayed.toUtf8().constData() << endl
                         << "\tSimplif. : " << simplifiedDisplayed.toUtf8().constData() << endl
                         << "\tExpected : " << expectedSimplified.toUtf8().constData() << endl;
                }
            }
        }
    }
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "do not suppress symbolic reduction with -1 multiplier",
        QStringLiteral("-1*cos(pi)^2/cos(pi)+1"), false);
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-1*cos(pi)^2/cos(pi)+1"),
        QString(UnicodeChars::MinusSign)
            + QStringLiteral("cos(pi)")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("+")
            + QString(MathDsl::AddWrap)
            + QStringLiteral("1"));
    checkSuppressSimplifiedExpressionLine(
        __FILE__, __LINE__, "do not suppress symbolic reduction with divide by -1",
        QStringLiteral("-1*cos(pi)^2/cos(pi)/-1"), false);
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-1*cos(pi)^2/cos(pi)/-1"),
        QStringLiteral("cos(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-1*cos(pi)^2/cos(pi)/(-1)"),
        QStringLiteral("cos(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-1*cos(pi)^2/cos(pi)/1"),
        QString(UnicodeChars::MinusSign)
            + QStringLiteral("cos(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-1*cos(pi)^2/cos(pi)*1"),
        QString(UnicodeChars::MinusSign)
            + QStringLiteral("cos(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-1*cos(pi)^2/cos(pi)*(-1)"),
        QStringLiteral("cos(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("cos(pi)*(-1)"),
        QString(UnicodeChars::MinusSign)
            + QStringLiteral("cos(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("cos(pi)*-1"),
        QString(UnicodeChars::MinusSign)
            + QStringLiteral("cos(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-1*cos(pi)"),
        QString(UnicodeChars::MinusSign)
            + QStringLiteral("cos(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("(-1)*cos(pi)"),
        QString(UnicodeChars::MinusSign)
            + QStringLiteral("cos(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("(-1) cos(pi)"),
        QString(UnicodeChars::MinusSign)
            + QStringLiteral("cos(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-1*cos(pi)^2*cos(pi)*cos(pi)/cos(pi)^2"),
        QString::fromUtf8("−cos²(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-1*cos(pi)^2*cos(pi)*cos(pi)/-cos(pi)^2"),
        QString::fromUtf8("cos²(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("-1*cos(pi)^2*cos(pi)*cos(pi)/(-cos(pi)^2)"),
        QString::fromUtf8("cos²(pi)"));
    CHECK_DISPLAY_SIMPLIFIED_INTERPRETED(
        QStringLiteral("0-1*cos(pi)^2*cos(pi)*cos(pi)/(-cos(pi)^2)"),
        QString::fromUtf8("cos²(pi)"));

    {
        Settings* settings = Settings::instance();
        const char oldAngleUnit = settings->angleUnit;
        settings->angleUnit = 'd';
        Evaluator::instance()->initializeAngleUnits();

        eval->setExpression(QStringLiteral("cos(pi)*cos(pi)*cos(pi)+cos(pi[rad])+cos(pi[rad])"));
        eval->evalUpdateAns();
        const QString interpreted = eval->interpretedExpression();
        const QString simplified = Evaluator::simplifyInterpretedExpression(interpreted);

        ++eval_total_tests;
        if (eval->error().isEmpty() && simplified == interpreted) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tsimplify trig expression with explicit angle unit\t[NEW]" << endl
                 << "\tInterpreted: " << interpreted.toUtf8().constData() << endl
                 << "\tSimplified : " << simplified.toUtf8().constData() << endl;
        }
        const QString interpretedDisplay =
            Evaluator::formatInterpretedExpressionForDisplay(interpreted, eval);
        const QString simplifiedDisplay =
            Evaluator::formatInterpretedExpressionSimplifiedForDisplay(interpreted, eval);
        ++eval_total_tests;
        if (eval->error().isEmpty() && simplifiedDisplay == interpretedDisplay) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tshow simplified display line for trig with explicit angle unit\t[NEW]" << endl
                 << "\tInterpreted: " << interpretedDisplay.toUtf8().constData() << endl
                 << "\tSimplified : " << simplifiedDisplay.toUtf8().constData() << endl;
        }

        settings->angleUnit = oldAngleUnit;
        Evaluator::instance()->initializeAngleUnits();
    }

    {
        Settings* settings = Settings::instance();
        const char oldAngleUnit = settings->angleUnit;
        settings->angleUnit = 'd';
        Evaluator::instance()->initializeAngleUnits();

        const QString expr = QString::fromUtf8(
            "cos(pi)*cos(pi)*cos(pi)+cos(pi[rad])+cos(pi[°])+cos(pi[rad])");
        CHECK_EVAL(expr, "-0.00600462826322460879");

        eval->setExpression(expr);
        eval->evalUpdateAns();
        const QString interpreted = eval->interpretedExpression();
        const QString simplified = Evaluator::simplifyInterpretedExpression(interpreted);

        ++eval_total_tests;
        const QString expectedSimplified =
            QStringLiteral("cos(pi)^3+2")
            + QString(MathDsl::MulDotOp)
            + QString::fromUtf8("cos(pi[rad])+cos(pi[°])");
        if (eval->error().isEmpty() && simplified != expectedSimplified) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << __FILE__ << "[" << __LINE__ << "]\tsimplify mixed explicit angle units in degree mode\t[NEW]" << endl
                 << "\tInterpreted: " << interpreted.toUtf8().constData() << endl
                 << "\tSimplified : " << simplified.toUtf8().constData() << endl
                 << "\tExpected   : " << expectedSimplified.toUtf8().constData() << endl;
        }

        settings->angleUnit = oldAngleUnit;
        Evaluator::instance()->initializeAngleUnits();
    }
}


void test_unit_name_aliases()
{
    Session session;
    Evaluator& evaluator = *session.evaluator();
    const auto evaluate = [&](const QString& expression) {
        evaluator.setExpression(evaluator.autoFix(expression));
        return evaluator.evalUpdateAns();
    };
    const auto check = [](bool passed, const QString& message) {
        ++eval_total_tests;
        if (!passed) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << "Unit name alias: " << qPrintable(message) << "\t[NEW]" << endl;
        }
    };
    const auto expect = [&](const QString& expression, const Quantity& expected) {
        const Quantity result = evaluate(expression);
        check(evaluator.error().isEmpty() && result.sameDimension(expected)
              && result.numericValue() == expected.numericValue(),
              expression + QStringLiteral(": ") + evaluator.error());
    };

    const std::pair<const char*, const char*> aliases[] = {
        {"meter", "metre"}, {"kilometer", "kilometre"}, {"liter", "litre"},
        {"milliliter", "millilitre"}, {"decameter", "decametre"},
        {"dekameter", "decametre"}, {"dekametre", "decametre"},
        {"square_meter", "square_metre"}, {"cubic_centimeter", "cubic_centimetre"},
        {"kilometer_per_hour", "kilometre_per_hour"},
        {"millimeter_of_mercury", "millimetre_of_mercury"}, {"metric_ton", "tonne"},
        {"litres", "litre"}, {"liters", "litre"}, {"meters", "metre"},
        {"kilometres", "kilometre"}, {"kilometers", "kilometre"},
        {"centimeters", "centimetre"}, {"kilograms", "kilogram"},
        {"square_miles", "square_mile"}, {"square_inches", "square_inch"},
        {"feet", "foot"}, {"square_feet", "square_foot"}, {"cubic_feet", "cubic_foot"},
        {"inches", "inch"}, {"cubic_yards", "cubic_yard"},
        {"kibibytes", "kibibyte"}, {"millihenries", "millihenry"},
        {"gallons_us", "gallon_us"}, {"centuries_julian", "century_julian"},
        {"kilometers_per_hour", "kilometre_per_hour"},
        {"millimeters_of_mercury", "millimetre_of_mercury"},
        {"degrees_celsius", "degree_celsius"}, {"arcseconds", "arcsecond"},
        {"milliradians", "milliradian"}, {"revolutions_per_minute", "revolution_per_minute"},
    };
    for (const auto& [alias, canonical] : aliases) {
        const QString name = QString::fromLatin1(alias);
        const QString source = QStringLiteral("2[%1]").arg(QString::fromLatin1(canonical));
        const Quantity expected = evaluate(source);
        check(evaluator.error().isEmpty(), source + QStringLiteral(": ") + evaluator.error());
        expect(QStringLiteral("2%1").arg(name), expected);
        expect(QStringLiteral("2[%1]").arg(name), expected);
        expect(source + QStringLiteral(" -> ") + name, expected);
    }

    const Quantity fuelConsumption = evaluate(QStringLiteral("65[mpg_us] -> [L100km]"));
    check(evaluator.error().isEmpty(), QStringLiteral("canonical fuel conversion"));
    expect(QStringLiteral("65 miles_per_gallon_us -> liters_per_100km"), fuelConsumption);
    const Quantity fahrenheit = evaluate(QStringLiteral("0[°C] -> [°F]"));
    check(evaluator.error().isEmpty(), QStringLiteral("canonical temperature conversion"));
    expect(QStringLiteral("0 degrees_celsius -> degrees_fahrenheit"), fahrenheit);
    expect(QStringLiteral("2 meters + 30 centimeters"), Quantity(HNumber("2.3")) * Units::metre());
    expect(QStringLiteral("2 liters -> milliliters"), Quantity(2) * Units::litre());

    for (const QString& name : {QStringLiteral("Meters"), QStringLiteral("Kilometers"),
                                QStringLiteral("fts"), QStringLiteral("kgs"),
                                QStringLiteral("hertzs"), QStringLiteral("stokeses")}) {
        evaluate(QStringLiteral("2[%1]").arg(name));
        check(evaluator.error().contains(QStringLiteral("unknown unit")), name);
    }
    expect(QStringLiteral("2 ms"), Units::second() / Quantity(500));
    expect(QStringLiteral("meters = 4"), Quantity(4));
    evaluate(QStringLiteral("2 meters"));
    check(evaluator.hasBareUnitAmbiguity(), QStringLiteral("a plural name can also be a variable"));
    expect(QStringLiteral("2[meters]"), Quantity(2) * Units::metre());
    expect(QStringLiteral("2@meters"), Quantity(8));
}

void test_unit_lookup_registry_aliases()
{
    const auto check = [](bool passed, const QString& message) {
        ++eval_total_tests;
        if (!passed) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << "Unit lookup: " << message.toUtf8().constData() << "\t[NEW]" << endl;
        }
    };
    const auto& registered = Units::builtInUnitValues();
    const QStringList identifiers {QStringLiteral("Pa"), QStringLiteral("pA"),
        QStringLiteral("hPa"), QStringLiteral("hectopascal"), QStringLiteral("KiB"),
        QStringLiteral("sr")};
    const QHash<QString, QString> displayNames {
        {QStringLiteral("Pa"), QStringLiteral("pascal")},
        {QStringLiteral("hPa"), QStringLiteral("hPa")},
        {QStringLiteral("hectopascal"), QStringLiteral("hectopascal")},
        {QStringLiteral("KiB"), QStringLiteral("KiB")},
        {QStringLiteral("sr"), QStringLiteral("sr")}
    };
    for (const char mode : {'r', 'd', 'g', 't', 'v'}) {
        const auto lookup = Units::builtInUnitLookup(mode);
        const QString context = QStringLiteral("angle mode %1: ").arg(QLatin1Char(mode));
        QStringList missing;
        for (auto it = registered.constBegin(); it != registered.constEnd(); ++it) {
            if (!lookup.contains(it.key()))
                missing.append(it.key());
        }
        check(missing.isEmpty(), context + QStringLiteral("missing identifiers: ")
              + missing.join(QLatin1Char(' ')));
        for (const QString& identifier : identifiers) {
            const auto actual = lookup.constFind(identifier);
            const auto expected = registered.constFind(identifier);
            check(actual != lookup.constEnd() && expected != registered.constEnd()
                  && actual.value() == expected.value(),
                  context + identifier + QStringLiteral(" changes value or dimension"));
        }
        for (auto it = displayNames.constBegin(); it != displayNames.constEnd(); ++it) {
            const auto actual = lookup.constFind(it.key());
            check(actual != lookup.constEnd() && actual.value().hasUnit()
                  && actual.value().unitName() == it.value()
                  && actual.value().unit() == actual.value().numericValue(),
                  context + it.key() + QStringLiteral(" loses its display unit"));
        }
        check(!lookup.value(QStringLiteral("Pa")).sameDimension(lookup.value(QStringLiteral("pA"))),
              context + QStringLiteral("Pa and pA must remain distinct"));
    }
    Units::builtInUnitLookup(Settings::instance()->angleUnit);
}

void test_unit_registry_prefix_values_and_display_units()
{
    const auto& registered = Units::builtInUnitValues();
    const auto checkPrefixes = [&](const QList<UnitPrefixSpec>& prefixes, bool binary) {
        for (int index = int(UnitId::Second); index <= int(UnitId::Oersted); ++index) {
            const UnitId id = static_cast<UnitId>(index);
            if (id == UnitId::SquareMetre || id == UnitId::CubicMetre)
                continue;
            const QString name = unitName(id);
            const auto base = registered.constFind(name);
            if (base == registered.constEnd())
                continue;
            for (const UnitPrefixSpec& prefix : prefixes) {
                if (!unitPrefixPolicyAllows(unitPrefixPolicy(id), prefix, binary))
                    continue;
                const QString identifier = prefix.longName + name;
                // A prefixed unit whose base has a display unit is named by
                // its own prefix, as in kW. Arithmetic itself never picks it.
                Quantity expected = prefix.value * base.value();
                const QString baseSymbol = unitSiPrefixBaseSymbol(id);
                if (base.value().hasUnit() && !baseSymbol.isEmpty()) {
                    expected.setDisplayUnit(base.value().unit() * prefix.value.numericValue(),
                                            prefix.symbol + baseSymbol);
                }
                const Quantity actual = registered.value(identifier);
                QJsonObject expectedJson;
                QJsonObject actualJson;
                expected.serialize(expectedJson);
                actual.serialize(actualJson);
                ++eval_total_tests;
                if (actualJson != expectedJson) {
                    ++eval_failed_tests;
                    ++eval_new_failed_tests;
                    cerr << "Unit prefix changes value or display metadata: "
                         << identifier.toUtf8().constData() << "\t[NEW]" << endl;
                }
            }
        }
    };
    checkPrefixes(siPrefixes(), false);
    checkPrefixes(binaryIecPrefixes(), true);
}

void test_unit_lookup_angle_changes_and_caller_isolation()
{
    const auto check = [](bool passed, const QString& message) {
        ++eval_total_tests;
        if (!passed) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << "Unit lookup: " << message.toUtf8().constData() << "\t[NEW]" << endl;
        }
    };
    const auto serializeLookup = [](const QHash<QString, Quantity>& lookup) {
        QJsonObject json;
        for (auto it = lookup.constBegin(); it != lookup.constEnd(); ++it) {
            QJsonObject value;
            it.value().serialize(value);
            json.insert(it.key(), value);
        }
        return json;
    };
    QHash<char, QJsonObject> initialLookups;
    for (char mode : {'r', 'd', 'g', 't', 'v'})
        initialLookups.insert(mode, serializeLookup(Units::builtInUnitLookup(mode)));

    for (char mode : {'v', 't', 'g', 'd', 'r', 'd', 'r'}) {
        auto lookup = Units::builtInUnitLookup(mode);
        const QString context = QStringLiteral("angle mode %1: ").arg(QLatin1Char(mode));
        check(serializeLookup(lookup) == initialLookups.value(mode),
              context + QStringLiteral("mode switching changes values or display metadata"));
        Quantity reference = Units::radian();
        if (mode == 'd')
            reference = Units::degree();
        else if (mode == 'g')
            reference = Units::gradian();
        else if (mode == 't' || mode == 'v')
            reference = Units::turn();
        Quantity radian = Units::radian() / reference;
        radian.setDisplayUnit(CNumber(1), Units::angleModeUnitSymbol(mode));
        check(lookup.value(QStringLiteral("rad")) == radian,
              context + QStringLiteral("radian has the wrong scale"));
        for (const UnitPrefixSpec& prefix : siPrefixes()) {
            if (!unitPrefixPolicyAllows(unitPrefixPolicy(UnitId::Radian), prefix))
                continue;
            const Quantity expected = prefix.value * radian;
            for (const QString& suffix : {QStringLiteral("rad"), QStringLiteral("radian")}) {
                const QString identifier = (suffix == QLatin1String("rad")
                    ? prefix.symbol : prefix.longName) + suffix;
                const Quantity actual = lookup.value(identifier);
                check(actual == expected && actual.hasUnit()
                      && actual.unit() == expected.unit()
                      && actual.unitName() == expected.unitName(),
                      context + identifier + QStringLiteral(" has the wrong scale or display unit"));
            }
        }

        // Callers receive an independent table, including its Quantity values.
        lookup.remove(QStringLiteral("mrad"));
        lookup.insert(QStringLiteral("caller_only"), Quantity(123));
        lookup[QStringLiteral("metre")] = Quantity(456);
        lookup[QStringLiteral("Pa")].setDisplayUnit(CNumber(7), QStringLiteral("caller display"));
        check(serializeLookup(Units::builtInUnitLookup(mode)) == initialLookups.value(mode),
              context + QStringLiteral("caller changes leak into another lookup"));
    }
    Units::builtInUnitLookup(Settings::instance()->angleUnit);
}

void test_on_demand_unit_lookup_matches_complete_tables()
{
    const auto check = [](bool passed, const QString& message) {
        ++eval_total_tests;
        if (!passed) {
            ++eval_failed_tests;
            ++eval_new_failed_tests;
            cerr << "On-demand units: " << message.toUtf8().constData() << "\t[NEW]" << endl;
        }
    };
    const QStringList identifiers = Units::builtInUnitIdentifiers();
    for (char mode : {'r', 'd', 'g', 't', 'v', 'd', 'r'}) {
        QHash<QString, QJsonObject> requested;
        for (const QString& identifier : identifiers) {
            Quantity value;
            check(Units::tryGetBuiltInUnitQuantity(identifier, mode, &value), identifier);
            QJsonObject json;
            value.serialize(json);
            requested.insert(identifier, json);
        }
        const auto complete = Units::builtInUnitLookup(mode);
        check(requested.size() == complete.size(), QStringLiteral("identifier list differs"));
        for (auto it = complete.constBegin(); it != complete.constEnd(); ++it) {
            QJsonObject expected;
            it.value().serialize(expected);
            check(requested.value(it.key()) == expected,
                  QStringLiteral("%1 in mode %2").arg(it.key()).arg(QLatin1Char(mode)));
        }
    }
    const auto& rawValues = Units::builtInUnitValues();
    for (auto it = rawValues.constBegin(); it != rawValues.constEnd(); ++it) {
        Quantity value;
        check(Units::tryGetBuiltInUnitValue(it.key(), &value), it.key());
        QJsonObject actual;
        QJsonObject expected;
        value.serialize(actual);
        it.value().serialize(expected);
        check(actual == expected, it.key() + QStringLiteral(" raw value differs"));
    }
    Quantity value(123);
    check(!Units::tryGetBuiltInUnitQuantity(QStringLiteral("unknown_unit"), 'r', &value)
          && value == Quantity(123), QStringLiteral("unknown lookup changes the output"));
    check(!Units::tryGetBuiltInUnitValue(QStringLiteral("unknown_unit"), &value)
          && value == Quantity(123), QStringLiteral("unknown raw lookup changes the output"));
    check(!Units::isBuiltInUnitIdentifier(QStringLiteral("unknown_unit")),
          QStringLiteral("unknown identifier is accepted"));
    for (const QString& identifier : {QStringLiteral("Pa"), QStringLiteral("pA"),
                                      QStringLiteral("mrad"), QStringLiteral("deg")}) {
        check(Units::tryGetBuiltInUnitQuantity(identifier, 'r', &value), identifier);
        QJsonObject original;
        value.serialize(original);
        value.setDisplayUnit(CNumber(7), QStringLiteral("caller display"));
        check(Units::tryGetBuiltInUnitQuantity(identifier, 'r', &value), identifier);
        QJsonObject restored;
        value.serialize(restored);
        check(restored == original, identifier + QStringLiteral(" cache changes with caller"));
    }
    Units::setRuntimeAngleMode(Settings::instance()->angleUnit);
}

int main(int argc, char* argv[])
{
    TestPlatform::useOffscreenByDefault();
    QApplication app(argc, argv);

    Settings* settings = Settings::instance();
    settings->angleUnit = 'r';
    settings->numberFormatStyle = Settings::NumberFormatNoGroupingDot;
    settings->applyNumberFormatStyle();
    settings->complexNumbers = false;
    settings->imaginaryUnit = 'i';
    settings->resultRoundingMode = Settings::ResultRoundingHalfAwayFromZero;
    setRuntimeResultRoundingMode(settings->resultRoundingMode);
    // The display checks describe SI results, which are the same as before
    // the result units setting. The As typed and Both checks set their mode.
    settings->resultUnits = Settings::ResultUnitsSi;
    setRuntimeResultUnits(settings->resultUnits);
    CMath::setImaginaryUnitSymbol(QLatin1Char('i'));
    DMath::complexMode = false;

    static Session mainSession;
    evalSession = &mainSession;
    eval = evalSession->evaluator();

    eval->initializeBuiltInVariables();

    test_on_demand_unit_lookup_matches_complete_tables();

    test_error_kinds();
    test_constants();
    test_symbolic_differentiation();
    test_calculus_integration();
    test_calculus_limits();
    test_exponentiation();
    test_unary();
    test_binary();
    test_units();
    test_unit_name_aliases();
    test_unit_lookup_registry_aliases();
    test_unit_registry_prefix_values_and_display_units();
    test_unit_lookup_angle_changes_and_caller_isolation();
    test_unit_expression_powers();
    test_power_grouping_display();
    test_percent_operator();
    test_bitwise_complement_operator();

    test_divide_by_zero();
    test_radix_char();
    test_selected_decimal_separator_only();

    test_thousand_sep();
    test_number_format_decimal_separator();
    test_number_format_styles_matrix();
    test_digit_group_spaces();
    test_multiplication_sign_setting();
    test_tolerant_number_input_with_dot_style();
    test_number_format_style_behavior_all_supported_styles();
    test_tolerant_number_input_all_styles();
    test_single_grouping_separator_uses_number_format();
    test_grouped_input_without_display_grouping();
    test_validated_number_format_examples();
    test_ambiguous_fractional_grouping_prefers_ungrouped();
    test_number_grouping_edge_cases();
    test_malformed_number_grouping_all_formats();
    test_decimal_input_without_display_grouping();
    test_decimal_input_all_number_formats();
    test_number_input_interpreted_expressions_all_formats();
    test_settings_default_result_line_behavior();
    test_extra_result_lines_profile_formatting();
    test_sexagesimal();
    test_dms_function_formats_like_sexagesimal_notation();
    test_rational_format();

    test_function_basic();
    test_function_root();
    test_rule3();
    test_hypot();
    test_simplified_line_signs_and_fractions();
    test_simplified_line_collects_terms_in_groups();
    test_geometry_functions();
    test_perimeter_functions();
    test_function_trig();
    test_function_tanh_range();
    test_function_reference_values();
    test_function_validation_regressions();
    test_function_zeta_eta();
    test_function_stat();
    test_infinite_summation();
    test_infinite_products();
    test_function_logic();
    test_function_discrete();
    test_function_simplified();
    test_lists_and_matrices();
    test_elementwise_functions();

    test_auto_fix_parentheses();
    test_auto_fix_ans();
    test_auto_fix_trailing_equal();
    test_auto_fix_powers();
    test_auto_fix_hex_grouping();
    test_auto_fix_shift_add_sub();
    test_auto_fix_untouch();

    test_comments();
    test_comments_do_not_change_result_formatting();
    test_comment_and_description_edge_cases();
    test_result_display_history_mapping_after_multiple_lines_toggle_with_comment_only_entry();
    test_result_display_scroll_edge_gradient_height_scales_with_font_zoom();

    test_user_functions();
    test_user_function_conversions();
    test_user_function_temperature_arguments();
    test_temperature_degree_sign_is_not_an_angle_mark();
    test_user_units();
    test_delete_user_definitions();
    test_copy_global_symbol_context();
    test_cubic_centimetre_display();

    test_implicit_multiplication();
    test_display_interpreted_spacing();

    settings->complexNumbers = true;
    DMath::complexMode = true;
    eval->initializeBuiltInVariables();
    test_complex();
    test_cubic_centimetre_display();
    test_function_tanh_range();
    test_format();
    test_result_rounding_mode_formatting();
    test_datetime();
    test_epoch();
    test_expression_operator_normalization();
    test_session_history_limit();
    test_session_deserialize_without_history();
    test_session_owns_distinct_evaluator_state();
    test_session_globals_deserialize_preserves_existing_definitions();
    test_session_deserialize_rejects_invalid_schema_without_mutating();
    test_function_usage_tooltip();
    test_grouped_numeric_literal_display_format();
    test_pasted_standalone_numeric_literal_reformatting();
    test_display_root_aliases_for_result_lines();
    test_display_spacing_stability_for_unit_conversion();
    test_display_conversion_with_unicode_spaces_and_cross_units();
    test_preserve_brackets_for_displayed_conversion_target();
    test_preserve_brackets_for_displayed_conversion_target_without_source_hint();
    test_result_display_preserves_conversion_target_brackets();
    test_result_display_preserves_converted_sexagesimal_expression_line();
    test_result_display_adds_normalized_sexagesimal_simplification_line();
    test_result_display_colors_simplified_line_as_result();
    test_result_display_highlights_primary_result_with_extra_result_line();
    test_result_display_highlights_primary_sexagesimal_result_with_extra_result_line();
    test_result_display_highlights_primary_radian_result_with_pi_factor_line();
    test_result_display_adds_normalized_sexagesimal_simplification_line_for_arithmetic();
    test_result_display_preserves_fractional_seconds_in_normalized_sexagesimal_line();
    test_result_display_normalized_sexagesimal_line_with_time_conversion_target();
    test_sexagesimal_arithmetic_with_per_term_conversion_targets();
    test_result_display_mixed_per_term_time_conversions();
    test_result_display_mixed_per_term_time_conversions_in_sexagesimal_notation();
    test_result_display_time_unit_sum_respects_decimal_and_sexagesimal_notation_modes();
    test_result_display_strips_unit_brackets_and_double_click_restores_canonical_unit_expression();
    test_result_display_double_click_selects_list_result();
    test_result_display_uses_base10_exponent_notation();
    test_result_display_scientific_units_use_unprefixed_si_units();
    test_result_display_omits_zero_power_of_ten_generically();
    test_result_display_double_click_preserves_compact_angle_suffix();
    test_result_display_shows_angle_mode_unit_suffix_for_explicit_angle_input();
    test_result_display_keeps_quantsp_before_degree_celsius_and_fahrenheit();
    test_value_unit_separator_normalization();
    test_result_display_preserves_standalone_sexagesimal_angles_without_implicit_conversion();
    test_result_display_adds_simplified_line_for_unit_conversion_when_interpreted_is_empty();
    test_result_display_adds_simplified_line_for_unit_conversion_with_interpreted_expression();
    test_result_display_shows_pi_multiples_for_radian_angle_results();
    test_result_display_shows_exact_geometry_results();
    test_result_display_compacts_bracketed_degree_inside_trig_call();
    test_trig_symbolic_fraction_half();
    test_interpreted_quotient_simplification();
    test_random_result_simplification();
    test_non_informative_numeric_simplified_row_suppression();

    test_angle_mode(settings);

    if (!eval_failed_tests)
        return 0;

    cout << eval_total_tests  << " total, "
         << eval_failed_tests << " failed, "
         << eval_new_failed_tests << " new" << endl;
    return eval_new_failed_tests;
}
