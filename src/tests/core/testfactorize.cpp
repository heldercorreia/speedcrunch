// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

// factorize() and factor() through the public evaluation path: parsing,
// evaluation, the result display, the clipboard text and sessions.

#include "core/evaluator/evaluator.h"
#include "core/evaluator/functions.h"
#include "core/format/factoredformformat.h"
#include "core/settings/settings.h"
#include "gui/display/resultlineformatutils.h"
#include "math/algebra/factoredform.h"
#include "math/units/units.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QTest>

#include <memory>

namespace {

QString minusToAscii(QString text)
{
    return text.replace(QChar(0x2212), QLatin1Char('-'));
}

} // namespace

class TestFactorize : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();

    void integers_data();
    void integers();
    void bothNamesAgree_data();
    void bothNamesAgree();
    void integerErrors_data();
    void integerErrors();
    void resultsKeepTheirValue();
    void namesWithValues();
    void interpretedExpressionKeepsName();
    void resultLinesAndNotes();
    void displayedTextIsValidInput();
    void sessionRoundTrip();
    void liveDeadlineStopsWithoutPartialResult();
    void liveDeadlineStopsPolynomials();
    void cancelLeavesEvaluatorUsable();
    void busyEvaluatorIgnoresNewExpressions();
    void functionCatalog();
    void rationalPolynomials_data();
    void rationalPolynomials();
    void signaturesAndDomainNames_data();
    void signaturesAndDomainNames();
    void polynomialErrors_data();
    void polynomialErrors();
    void polynomialNames();
    void polynomialResultsAreSymbolic();
    void polynomialIdempotence();
    void realPolynomials_data();
    void realPolynomials();
    void complexPolynomials_data();
    void complexPolynomials();
    void domainInference_data();
    void domainInference();
    void fieldErrors_data();
    void fieldErrors();
    void radicalInputs_data();
    void radicalInputs();
    void fieldIdempotence();
    void fieldResults();
    void partialFieldResults();
    void imaginaryUnitSetting();
    void rootOfValues();
    void rootOfErrors_data();
    void rootOfErrors();

private:
    // The factored form as shown, or "error: ...".
    QString shown(const QString& expression);
    // The same with square roots as the result display shows them.
    QString displayed(const QString& expression);
    Quantity evaluate(const QString& expression);

    std::unique_ptr<Evaluator> m_evaluator;
};

void TestFactorize::initTestCase()
{
    Settings* settings = Settings::instance();
    settings->angleUnit = 'r';
    settings->numberFormatStyle = Settings::NumberFormatNoGroupingDot;
    settings->applyNumberFormatStyle();
    settings->complexNumbers = true;
    settings->imaginaryUnit = 'i';
    settings->resultFormat = 'g';
    settings->resultUnits = Settings::ResultUnitsSi;
    setRuntimeResultUnits(settings->resultUnits);
}

void TestFactorize::init()
{
    m_evaluator = std::make_unique<Evaluator>();
    m_evaluator->initializeBuiltInVariables();
    Evaluator::setLongTaskRunner({});
}

void TestFactorize::cleanup()
{
    Evaluator::setLongTaskRunner({});
    m_evaluator.reset();
}

Quantity TestFactorize::evaluate(const QString& expression)
{
    m_evaluator->setExpression(expression);
    return m_evaluator->evalUpdateAns();
}

QString TestFactorize::shown(const QString& expression)
{
    const Quantity result = evaluate(expression);
    if (!m_evaluator->error().isEmpty())
        return QStringLiteral("error: ") + m_evaluator->error();
    const FactoredForm* form = result.factoredForm();
    if (!form)
        return QStringLiteral("no factored form: ") + DMath::format(result);
    return FactoredFormFormat::text(*form, m_evaluator.get());
}

QString TestFactorize::displayed(const QString& expression)
{
    return ResultLineFormatUtils::formatSymbolicRootsForDisplay(shown(expression));
}

void TestFactorize::integers_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QString>("expected");
    QTest::newRow("12") << "factor(12)" << QString::fromUtf8("2² × 3");
    QTest::newRow("360") << "factor(360)" << QString::fromUtf8("2³ × 3² × 5");
    QTest::newRow("1024") << "factor(1024)" << QString::fromUtf8("2¹⁰");
    QTest::newRow("97") << "factor(97)" << QStringLiteral("97");
    QTest::newRow("-360") << "factor(-360)" << QString::fromUtf8("−1 × 2³ × 3² × 5");
    QTest::newRow("1") << "factor(1)" << QStringLiteral("1");
    QTest::newRow("-1") << "factor(-1)" << QString::fromUtf8("−1");
    QTest::newRow("-7") << "factor(-7)" << QString::fromUtf8("−1 × 7");
    QTest::newRow("F7") << "factor(2^128+1)" << QString::fromUtf8("59649589127497217 × 5704689200685129054721");
    QTest::newRow("perfect power") << "factor(3^40*7^3)" << QString::fromUtf8("3⁴⁰ × 7³");
    QTest::newRow("prime above HNumber precision")
        << "factor(2^521-1)"
        << QStringLiteral("6864797660130609714981900799081393217269435300143305409394463459185543183397656052"
                          "122559640661454554977296311391480858037121987999716643812574028291115057151");
    QTest::newRow("factorial") << "factor(20!)" << QString::fromUtf8("2¹⁸ × 3⁸ × 5⁴ × 7² × 11 × 13 × 17 × 19");
    QTest::newRow("decimal literal") << "factor(1.2e3)" << QString::fromUtf8("2⁴ × 3 × 5²");
    QTest::newRow("hexadecimal literal") << "factor(0x1F4)" << QString::fromUtf8("2² × 5³");
    QTest::newRow("exact quotient") << "factor(144/12)" << QString::fromUtf8("2² × 3");
    QTest::newRow("percent") << "factor(500%)" << QStringLiteral("5");
    QTest::newRow("integer division") << "factor(100\\7)" << QStringLiteral("2 × 7");
    QTest::newRow("exact function value") << "factor(nCr(30;15))"
                                         << QString::fromUtf8("2⁴ × 3² × 5 × 17 × 19 × 23 × 29");
    QTest::newRow("nested") << "factor(factor(360))" << QString::fromUtf8("2³ × 3² × 5");
    QTest::newRow("calculus value") << "factor(diff(x^5; 5))" << QString::fromUtf8("2³ × 3 × 5");
}

void TestFactorize::integers()
{
    QFETCH(QString, expression);
    QFETCH(QString, expected);
    QCOMPARE(shown(expression), expected);
}

void TestFactorize::bothNamesAgree_data()
{
    QTest::addColumn<QString>("arguments");
    for (const char* arguments : {"360", "-1", "1", "2^128+1", "0", "3.5", "2+3i", "pi"})
        QTest::newRow(arguments) << QString::fromLatin1(arguments);
}

void TestFactorize::bothNamesAgree()
{
    QFETCH(QString, arguments);
    const QString primary = shown(QStringLiteral("factorize(%1)").arg(arguments));
    const QString alias = shown(QStringLiteral("factor(%1)").arg(arguments));
    QCOMPARE(QString(alias).replace(QStringLiteral("<b>factor</b>"), QStringLiteral("<b>factorize</b>")), primary);
}

void TestFactorize::integerErrors_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QString>("error");
    QTest::newRow("zero") << "factor(0)" << "0 has no prime factorization";
    QTest::newRow("fraction") << "factor(3.5)" << "expected an integer";
    QTest::newRow("pi") << "factor(pi)" << QString::fromUtf8("π is not an integer");
    QTest::newRow("π") << QString::fromUtf8("factor(π)") << QString::fromUtf8("π is not an integer");
    QTest::newRow("Gaussian integer i") << "factor(2+3i)" << "complex numbers cannot be factorized";
    QTest::newRow("Gaussian integer j") << "factor(2+3j)" << "complex numbers cannot be factorized";
    QTest::newRow("no arguments") << "factor()" << "";
    QTest::newRow("too many arguments") << "factor(1;2;3;4)" << "wrong number of arguments";
    QTest::newRow("unit conversion") << "factor(12 [m] -> [cm])" << "";
    QTest::newRow("too large") << "factor(2^5000)" << "too large to factorize";
    QTest::newRow("huge power") << "factor(10^(10^9))" << "too large to factorize";
    QTest::newRow("division by zero") << "factor(1/0)" << "division by zero";
    QTest::newRow("radical") << "factor(sqrt(2))" << "sqrt(2) is not an integer";
    QTest::newRow("inexact value") << "factor(sin(1))" << "expected an exact number";
}

void TestFactorize::integerErrors()
{
    QFETCH(QString, expression);
    QFETCH(QString, error);
    evaluate(expression);
    QVERIFY2(!m_evaluator->error().isEmpty(), qPrintable(expression));
    QVERIFY2(m_evaluator->error().contains(error), qPrintable(m_evaluator->error()));
}

void TestFactorize::resultsKeepTheirValue()
{
    QCOMPARE(DMath::format(evaluate(QStringLiteral("factor(360)+1"))), QStringLiteral("361"));
    QCOMPARE(DMath::format(evaluate(QStringLiteral("factor(360)*2"))), QStringLiteral("720"));
    QCOMPARE(minusToAscii(DMath::format(evaluate(QStringLiteral("-factor(360)")))), QStringLiteral("-360"));
    // Formatting functions show the value, not the factors.
    const Quantity hexadecimal = evaluate(QStringLiteral("hex(factor(255))"));
    QVERIFY(!hexadecimal.factoredForm());
    // Arithmetic drops the factored form.
    QVERIFY(!evaluate(QStringLiteral("factor(12)+0")).factoredForm());
    // ans keeps the form, and factor(ans) gives the same result again.
    QCOMPARE(shown(QStringLiteral("factor(360)")), QString::fromUtf8("2³ × 3² × 5"));
    QCOMPARE(shown(QStringLiteral("ans")), QString::fromUtf8("2³ × 3² × 5"));
    QCOMPARE(shown(QStringLiteral("factor(ans)")), QString::fromUtf8("2³ × 3² × 5"));
    QCOMPARE(DMath::format(evaluate(QStringLiteral("ans/8"))), QStringLiteral("45"));
    // A value longer than HNumber's precision is exact in the factored
    // form, and calculations with it are marked approximate.
    const Quantity large = evaluate(QStringLiteral("factor(2^300)"));
    QVERIFY(large.factoredForm());
    QCOMPARE(large.factoredForm()->expression(), QStringLiteral("2^300"));
    QVERIFY(evaluate(QStringLiteral("ans+1")).isApproximate());
    QCOMPARE(shown(QStringLiteral("factor(2^300)")), QString::fromUtf8("2³⁰⁰"));
    QCOMPARE(shown(QStringLiteral("factor(ans)")), QString::fromUtf8("2³⁰⁰"));
}

void TestFactorize::namesWithValues()
{
    // Names with values stand for those values, as in user functions.
    evaluate(QStringLiteral("n = 84"));
    QCOMPARE(shown(QStringLiteral("factor(n)")), QString::fromUtf8("2² × 3 × 7"));
    QCOMPARE(shown(QStringLiteral("factor(n^2)")), QString::fromUtf8("2⁴ × 3² × 7²"));
    evaluate(QStringLiteral("f(a) = factor(a+1)"));
    QVERIFY(m_evaluator->error().isEmpty());
    QCOMPARE(shown(QStringLiteral("f(99)")), QString::fromUtf8("2² × 5²"));
    evaluate(QStringLiteral("r = sqrt(2)"));
    QVERIFY(shown(QStringLiteral("factor(r)")).contains(QStringLiteral("r has no exact value")));
}

void TestFactorize::interpretedExpressionKeepsName()
{
    evaluate(QStringLiteral("factor(12)"));
    QVERIFY(m_evaluator->interpretedExpression().startsWith(QStringLiteral("factor(")));
    evaluate(QStringLiteral("factorize(12)"));
    QVERIFY(m_evaluator->interpretedExpression().startsWith(QStringLiteral("factorize(")));
}

void TestFactorize::resultLinesAndNotes()
{
    const Quantity result = evaluate(QStringLiteral("factor(360)"));
    const QStringList lines = ResultLineFormatUtils::formatResultLinesForDisplay(
        QStringLiteral("factor(360)"), m_evaluator->interpretedExpression(), result, false, true,
        m_evaluator.get());
    QCOMPARE(lines, QStringList{QString::fromUtf8("= 2³ × 3² × 5")});

    // Factors without a proof are named in a comment line.
    using F = FactoredForm;
    Quantity partial(HNumber(3 * 221));
    partial.setFactoredForm(std::make_shared<const F>(
        F::Domain::Integer, QString(),
        QVector<F::Factor>{{QStringLiteral("3"), 1, F::Status::Prime},
                           {QStringLiteral("221"), 1, F::Status::Composite}}));
    const QStringList partialLines = ResultLineFormatUtils::formatResultLinesForDisplay(
        QStringLiteral("factor(663)"), QStringLiteral("factor(663)"), partial, false, true, m_evaluator.get());
    QCOMPARE(partialLines.size(), 2);
    QCOMPARE(partialLines.at(0), QString::fromUtf8("= 3 × 221"));
    QVERIFY(partialLines.at(1).startsWith(QStringLiteral("? incomplete")));
    QVERIFY(partialLines.at(1).contains(QStringLiteral("221")));

    Quantity probable(HNumber(7));
    probable.setFactoredForm(std::make_shared<const F>(
        F::Domain::Integer, QString(),
        QVector<F::Factor>{{QStringLiteral("1000000000000000000000000000057"), 1, F::Status::ProbablePrime}}));
    const QString note = FactoredFormFormat::note(*probable.factoredForm());
    QVERIFY(note.contains(QStringLiteral("probable prime")));
    QVERIFY(note.contains(QString::fromUtf8("10000000…00000057")));
}

void TestFactorize::displayedTextIsValidInput()
{
    for (const char* expression : {"factor(360)", "factor(-360)", "factor(2^128+1)", "factor(-1)", "factor(1)"}) {
        const Quantity original = evaluate(QString::fromLatin1(expression));
        const QString text = FactoredFormFormat::text(*original.factoredForm(), m_evaluator.get());
        const Quantity again = evaluate(text);
        QVERIFY2(m_evaluator->error().isEmpty(), qPrintable(text));
        QCOMPARE(DMath::format(again), DMath::format(original));
    }
}

void TestFactorize::sessionRoundTrip()
{
    const Quantity original = evaluate(QStringLiteral("factor(-2^130+2)"));
    QVERIFY(original.factoredForm());
    QJsonObject json;
    original.serialize(json);
    const Quantity restored = Quantity::deSerialize(json);
    QVERIFY(restored.factoredForm());
    QVERIFY(*restored.factoredForm() == *original.factoredForm());
    QCOMPARE(restored.isApproximate(), original.isApproximate());
}

void TestFactorize::liveDeadlineStopsWithoutPartialResult()
{
    // Two primes with 31 and 32 digits.
    const QString hard = QStringLiteral(
        "factor(3769528717035544271286137622997*41863724374937236502989683789227)");
    m_evaluator->setTimeLimit(QDeadlineTimer(50));
    m_evaluator->setExpression(hard);
    m_evaluator->evalNoAssign();
    QVERIFY(!m_evaluator->error().isEmpty());
    QVERIFY(m_evaluator->stoppedForTimeLimit());
    m_evaluator->setTimeLimit(QDeadlineTimer(QDeadlineTimer::Forever));
}

void TestFactorize::liveDeadlineStopsPolynomials()
{
    // Reading a large power and factoring over Q both stop soon after the
    // deadline, long before the 30 second limit.
    for (const char* hard : {"factor((x+1)^2000)", "factor(x^719*(x^2+x+1)-x-3; Q)"}) {
        QElapsedTimer timer;
        timer.start();
        m_evaluator->setTimeLimit(QDeadlineTimer(50));
        m_evaluator->setExpression(QString::fromLatin1(hard));
        m_evaluator->evalNoAssign();
        QVERIFY2(!m_evaluator->error().isEmpty(), hard);
        QVERIFY2(m_evaluator->stoppedForTimeLimit(), hard);
        QVERIFY2(timer.elapsed() < 5000, hard);
        m_evaluator->setTimeLimit(QDeadlineTimer(QDeadlineTimer::Forever));
    }
}

void TestFactorize::cancelLeavesEvaluatorUsable()
{
    QCOMPARE(shown(QStringLiteral("factor(12)")), QString::fromUtf8("2² × 3"));
    // A runner whose user cancels at once.
    Evaluator::setLongTaskRunner([](const Evaluator::LongTask& task) {
        std::atomic<bool> cancel{true};
        task(cancel);
    });
    const QString hard = QStringLiteral(
        "factor(3769528717035544271286137622997*41863724374937236502989683789227)");
    QVERIFY(shown(hard).contains(QStringLiteral("cancelled")));
    // ans and later calculations are unaffected.
    Evaluator::setLongTaskRunner({});
    QCOMPARE(shown(QStringLiteral("ans")), QString::fromUtf8("2² × 3"));
    QCOMPARE(shown(QStringLiteral("factor(10)")), QString::fromUtf8("2 × 5"));
}

void TestFactorize::busyEvaluatorIgnoresNewExpressions()
{
    Evaluator* evaluator = m_evaluator.get();
    bool sawBusy = false;
    // A runner whose event loop tries to evaluate something else.
    Evaluator::setLongTaskRunner([evaluator, &sawBusy](const Evaluator::LongTask& task) {
        sawBusy = evaluator->isRunningLongTask();
        evaluator->setExpression(QStringLiteral("1+1"));
        const Quantity ignored = evaluator->evalNoAssign();
        sawBusy = sawBusy && ignored.isNan();
        std::atomic<bool> cancel{false};
        task(cancel);
    });
    QCOMPARE(shown(QStringLiteral("factor(360)")), QString::fromUtf8("2³ × 3² × 5"));
    QVERIFY(sawBusy);
    QVERIFY(!evaluator->isRunningLongTask());
}

void TestFactorize::functionCatalog()
{
    const Function* function = FunctionRepo::instance()->find(QStringLiteral("factor"));
    QVERIFY(function);
    QCOMPARE(function->identifier(), QStringLiteral("factorize"));
    QCOMPARE(FunctionRepo::instance()->find(QStringLiteral("factorize")), function);
    QCOMPARE(function->domainType(), FunctionDomain::Algebra);
    QVERIFY(!function->name().isEmpty());
    QVERIFY(!function->usage().isEmpty());
    QVERIFY(!function->description().isEmpty());
    QVERIFY(FunctionRepo::instance()->getCompletionIdentifiers().contains(QStringLiteral("factor")));
    QVERIFY(FunctionRepo::instance()->getCompletionIdentifiers().contains(QStringLiteral("factorize")));
}

void TestFactorize::rationalPolynomials_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QString>("expected");
    QTest::newRow("x^2-9") << "factor(x^2-9; Q)" << QString::fromUtf8("(x − 3) · (x + 3)");
    QTest::newRow("x^2-2") << "factor(x^2-2; Q)" << QString::fromUtf8("x² − 2");
    QTest::newRow("x^3-8") << "factor(x^3-8; Q)" << QString::fromUtf8("(x − 2) · (x² + 2 · x + 4)");
    QTest::newRow("x^4-1") << "factor(x^4-1; Q)" << QString::fromUtf8("(x − 1) · (x + 1) · (x² + 1)");
    QTest::newRow("x^2-y^2") << "factor(x^2-y^2; Q)" << QString::fromUtf8("(x − y) · (x + y)");
    QTest::newRow("2a^2-4ab+2b^2") << "factor(2a^2-4a*b+2b^2; Q)" << QString::fromUtf8("2 · (a − b)²");
    QTest::newRow("x^3+y^3") << "factor(x^3+y^3; Q)" << QString::fromUtf8("(x + y) · (x² − x · y + y²)");
    QTest::newRow("content") << "factor(6x^3+6x^2; Q)" << QString::fromUtf8("6 · x² · (x + 1)");
    QTest::newRow("rational coefficients") << "factor(x^2/4-1; Q)" << QString::fromUtf8("(1 / 4) · (x − 2) · (x + 2)");
    QTest::newRow("negative leading coefficient") << "factor(1-x^2; Q)" << QString::fromUtf8("−(x − 1) · (x + 1)");
    QTest::newRow("square") << "factor(x^2+2x+1; Q)" << QString::fromUtf8("(x + 1)²");
    QTest::newRow("Unicode names") << QString::fromUtf8("factor(α^2-β^2; Q)") << QString::fromUtf8("(α − β) · (α + β)");
    QTest::newRow("exact quotient") << "factor((x^2-1)/(x-1); Q)" << QString::fromUtf8("x + 1");
    QTest::newRow("i and j cancel") << "factor(x^2+i-j; Q)" << QString::fromUtf8("x²");
    QTest::newRow("unit names are variables") << "factor(m^2-s^2; Q)" << QString::fromUtf8("(m − s) · (m + s)");
    QTest::newRow("derivative") << "factor(diff(x^3-3x); Q)" << QString::fromUtf8("3 · (x − 1) · (x + 1)");
    QTest::newRow("three variables") << "factor(x^2*y*z-y*z; Q)" << QString::fromUtf8("(x − 1) · (x + 1) · y · z");
}

void TestFactorize::rationalPolynomials()
{
    QFETCH(QString, expression);
    QFETCH(QString, expected);
    QCOMPARE(shown(expression), expected);
}

void TestFactorize::signaturesAndDomainNames_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QString>("expected");
    QTest::newRow("variable") << "factor(y-x; y)" << QString::fromUtf8("y − x");
    QTest::newRow("variable first") << "factor(y-x)" << QString::fromUtf8("−(x − y)");
    QTest::newRow("variable and domain") << "factor(y^2-x^2; y; Q)" << QString::fromUtf8("(y − x) · (y + x)");
    QTest::newRow("R as a variable") << "factor(R^2-4; R; Q)" << QString::fromUtf8("(R − 2) · (R + 2)");
    QTest::newRow("Q as a variable") << "factor(Q^2-1; Q; Q)" << QString::fromUtf8("(Q − 1) · (Q + 1)");
    QTest::newRow("lowercase q is a variable") << "factor(q^2-1; q)" << QString::fromUtf8("(q − 1) · (q + 1)");
    QTest::newRow("constant with a domain") << "factor(12; Q)" << QStringLiteral("12");
    QTest::newRow("constant with a variable") << "factor(-3/4; x)" << QString::fromUtf8("−3 / 4");
    QTest::newRow("missing variable") << "factor(x^2-1; y)" << QString::fromUtf8("(x − 1) · (x + 1)");
}

void TestFactorize::signaturesAndDomainNames()
{
    QFETCH(QString, expression);
    QFETCH(QString, expected);
    QCOMPARE(shown(expression), expected);
    QString alias = expression;
    alias.replace(QStringLiteral("factor("), QStringLiteral("factorize("));
    QCOMPARE(shown(alias), expected);
}

void TestFactorize::polynomialErrors_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QString>("error");
    QTest::newRow("not a polynomial") << "factor(sin(x))" << "not a polynomial";
    QTest::newRow("negative power") << "factor(x^-1+1)" << "not a polynomial";
    QTest::newRow("fractional power") << "factor(x^(1/2))" << "whole-number powers";
    QTest::newRow("rational function") << "factor((x^2+1)/(x-1))" << "not a polynomial";
    QTest::newRow("zero polynomial") << "factor(x-x; Q)" << "0 cannot be factorized";
    QTest::newRow("complex coefficient in Q") << "factor(x^2+i; Q)" << "must be rational";
    QTest::newRow("j coefficient in Q") << "factor(x^2+2j; Q)" << "must be rational";
    QTest::newRow("pi coefficient in Q") << "factor(x^2-pi; Q)" << "must be rational";
    QTest::newRow("unknown domain") << "factor(x^2-1; x; D)" << "unknown domain D";
    QTest::newRow("lowercase domain") << "factor(x^2-1; x; q)" << "unknown domain q";
    QTest::newRow("number as variable") << "factor(x^2-1; 2)" << "second argument";
    QTest::newRow("constant as variable") << "factor(x^2-1; i)" << "i cannot be a variable";
    QTest::newRow("function as variable") << "factor(x^2-1; sin)" << "sin cannot be a variable";
    QTest::newRow("too large") << "factor((x+1)^100000)" << "too large";
}

void TestFactorize::polynomialErrors()
{
    QFETCH(QString, expression);
    QFETCH(QString, error);
    evaluate(expression);
    QVERIFY2(m_evaluator->error().contains(error), qPrintable(expression + QStringLiteral(": ") + m_evaluator->error()));
}

void TestFactorize::polynomialNames()
{
    // Names with values stand for them, except the named variable.
    evaluate(QStringLiteral("x = 3"));
    QCOMPARE(shown(QStringLiteral("factor(x^2-1)")), QString::fromUtf8("2³"));
    QCOMPARE(shown(QStringLiteral("factor(x^2-1; x)")), QString::fromUtf8("(x − 1) · (x + 1)"));
    evaluate(QStringLiteral("a = 2"));
    QCOMPARE(shown(QStringLiteral("factor(x^2-a^2; x)")), QString::fromUtf8("(x − 2) · (x + 2)"));
    // A parameter of a user function.
    evaluate(QStringLiteral("g(n) = factor(t^2-n^2; t)"));
    QCOMPARE(shown(QStringLiteral("g(5)")), QString::fromUtf8("(t − 5) · (t + 5)"));
}

void TestFactorize::polynomialResultsAreSymbolic()
{
    const Quantity result = evaluate(QStringLiteral("factor(x^2-1)"));
    QVERIFY(result.isSymbolic());
    QVERIFY(result.factoredForm());
    QCOMPARE(result.factoredForm()->domain(), FactoredForm::Domain::Real);
    QVERIFY(result.factoredForm()->isComplete());
    // Like a derivative, it cannot be used in numeric operations.
    evaluate(QStringLiteral("factor(x^2-1)+1"));
    QVERIFY(m_evaluator->error().contains(QStringLiteral("numeric")));
    // Sessions keep the factored form.
    QJsonObject json;
    result.serialize(json);
    const Quantity restored = Quantity::deSerialize(json);
    QVERIFY(restored.factoredForm() && *restored.factoredForm() == *result.factoredForm());
    QCOMPARE(restored.symbolicExpression(), result.symbolicExpression());
}

void TestFactorize::polynomialIdempotence()
{
    // Factoring a result again, through ans, a variable or the shown
    // text, gives the same factors.
    for (const char* input : {"factor(x^4-1)", "factor(2a^2-4a*b+2b^2)", "factor(x^3+y^3)", "factor(-x^2+1)"}) {
        const QString first = shown(QString::fromLatin1(input));
        QCOMPARE(shown(QStringLiteral("factor(ans)")), first);
        evaluate(QStringLiteral("p = ") + QString::fromLatin1(input));
        QCOMPARE(shown(QStringLiteral("factor(p)")), first);
        QCOMPARE(shown(QStringLiteral("factor(") + minusToAscii(first) + QLatin1Char(')')), first);
        QCOMPARE(shown(QStringLiteral("factor(factor(") + minusToAscii(first) + QStringLiteral("))")), first);
    }
}

void TestFactorize::realPolynomials_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QString>("expected");
    QTest::newRow("t^2-2") << "factor(t^2-2)" << QString::fromUtf8("(t − √2) · (t + √2)");
    QTest::newRow("x^2+1") << "factor(x^2+1)" << QString::fromUtf8("x² + 1");
    QTest::newRow("x^2-6x+7") << "factor(x^2-6x+7)" << QString::fromUtf8("(x − 3 − √2) · (x − 3 + √2)");
    QTest::newRow("x^3-2") << "factor(x^3-2)" << QString::fromUtf8("(x − cbrt(2)) · (x² + cbrt(2) · x + cbrt(4))");
    QTest::newRow("x^4+1") << "factor(x^4+1)" << QString::fromUtf8("(x² − √2 · x + 1) · (x² + √2 · x + 1)");
    QTest::newRow("x^4-4x^2+4") << "factor(x^4-4x^2+4)" << QString::fromUtf8("(x − √2)² · (x + √2)²");
    QTest::newRow("x^4+4x^2+4") << "factor(x^4+4x^2+4)" << QString::fromUtf8("(x² + 2)²");
    QTest::newRow("x^2-pi^2") << "factor(x^2-pi^2)" << QString::fromUtf8("(x − π) · (x + π)");
    QTest::newRow("x^2-2pi x+pi^2") << "factor(x^2-2pi*x+pi^2)" << QString::fromUtf8("(x − π)²");
    QTest::newRow("x^2-2y^2") << "factor(x^2-2y^2)" << QString::fromUtf8("(x − √2 · y) · (x + √2 · y)");
    QTest::newRow("x^2+y^2") << "factor(x^2+y^2)" << QString::fromUtf8("x² + y²");
    QTest::newRow("x^3+y^3") << "factor(x^3+y^3)" << QString::fromUtf8("(x + y) · (x² − x · y + y²)");
    QTest::newRow("explicit R") << "factor(t^2-2; R)" << QString::fromUtf8("(t − √2) · (t + √2)");
    QTest::newRow("variable and R") << "factor(t^2-2; t; R)" << QString::fromUtf8("(t − √2) · (t + √2)");
    QTest::newRow("leading coefficient") << "factor(2x^2-1)" << QString::fromUtf8("2 · (x − √2 / 2) · (x + √2 / 2)");
    QTest::newRow("negative leading coefficient") << "factor(2-x^2)" << QString::fromUtf8("−(x − √2) · (x + √2)");
    QTest::newRow("x^6-1") << "factor(x^6-1)" << QString::fromUtf8("(x − 1) · (x + 1) · (x² − x + 1) · (x² + x + 1)");
    QTest::newRow("x^4+2x^2+3") << "factor(x^4+2x^2+3)"
                                << QString::fromUtf8("(x² − √(−2 + 2 · √3) · x + √3) · (x² + √(−2 + 2 · √3) · x + √3)");
    QTest::newRow("x^5-x-1") << "factor(x^5-x-1)"
                             << QString::fromUtf8("(x − rootof(x⁵ − x − 1;1)) · "
                                                  "(x² − 2 · real(rootof(x⁵ − x − 1;4)) · x + abs²(rootof(x⁵ − x − 1;4))) · "
                                                  "(x² − 2 · real(rootof(x⁵ − x − 1;2)) · x + abs²(rootof(x⁵ − x − 1;2)))");
    QTest::newRow("x^2-pi") << "factor(x^2-pi)" << QString::fromUtf8("(x − √π) · (x + √π)");
    QTest::newRow("x^2+pi") << "factor(x^2+pi)" << QString::fromUtf8("x² + π");
    QTest::newRow("x^2-2pi^2") << "factor(x^2-2pi^2)" << QString::fromUtf8("(x − √2 · π) · (x + √2 · π)");
    QTest::newRow("pi as a factor") << "factor(pi*x^2-pi)" << QString::fromUtf8("π · (x − 1) · (x + 1)");
    QTest::newRow("x^2-2y^4") << "factor(x^2-2y^4)" << QString::fromUtf8("(x − √2 · y²) · (x + √2 · y²)");
    QTest::newRow("(x+y)^2-2") << "factor((x+y)^2-2)" << QString::fromUtf8("(x + y − √2) · (x + y + √2)");
    QTest::newRow("x^2 y^2-2") << "factor(x^2*y^2-2)" << QString::fromUtf8("(x · y − √2) · (x · y + √2)");
    QTest::newRow("x^4+y^4") << "factor(x^4+y^4)" << QString::fromUtf8("(x² − √2 · x · y + y²) · (x² + √2 · x · y + y²)");
    QTest::newRow("conic") << "factor(x^2-2y^2+1)" << QString::fromUtf8("x² − 2 · y² + 1");
    QTest::newRow("Fermat cubic") << "factor(x^3+y^3+1)" << QString::fromUtf8("x³ + y³ + 1");
    QTest::newRow("sphere") << "factor(x^2+y^2+z^2)" << QString::fromUtf8("x² + y² + z²");
    QTest::newRow("constant") << "factor(sqrt(2); R)" << QString::fromUtf8("√2");
}

void TestFactorize::realPolynomials()
{
    QFETCH(QString, expression);
    QFETCH(QString, expected);
    QCOMPARE(displayed(expression), expected);
    QVERIFY(m_evaluator->error().isEmpty());
    const Quantity result = evaluate(expression);
    QVERIFY(result.factoredForm());
    QCOMPARE(result.factoredForm()->domain(), FactoredForm::Domain::Real);
    QVERIFY(result.factoredForm()->isComplete());
}

void TestFactorize::complexPolynomials_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QString>("expected");
    QTest::newRow("x^2+1") << "factor(x^2+1; C)" << QString::fromUtf8("(x − i) · (x + i)");
    QTest::newRow("x^2+4") << "factor(x^2+4; C)" << QString::fromUtf8("(x − 2i) · (x + 2i)");
    QTest::newRow("x^4-1") << "factor(x^4-1; C)" << QString::fromUtf8("(x − 1) · (x + 1) · (x − i) · (x + i)");
    QTest::newRow("x^4+2x^2+1") << "factor(x^4+2x^2+1; C)" << QString::fromUtf8("(x − i)² · (x + i)²");
    QTest::newRow("x^2-2ix-1") << "factor(x^2-2i*x-1)" << QString::fromUtf8("(x − i)²");
    QTest::newRow("x^2+2ix-1") << "factor(x^2+2i*x-1)" << QString::fromUtf8("(x + i)²");
    QTest::newRow("x^2-(3+4i)") << "factor(x^2-(3+4i))" << QString::fromUtf8("(x − 2 − i) · (x + 2 + i)");
    QTest::newRow("x^2+2ix-2") << "factor(x^2+2i*x-2)" << QString::fromUtf8("(x − 1 + i) · (x + 1 + i)");
    QTest::newRow("x^2+y^2") << "factor(x^2+y^2; C)" << QString::fromUtf8("(x − i · y) · (x + i · y)");
    QTest::newRow("j as i") << "factor(x^2-2j*x-1)" << QString::fromUtf8("(x − i)²");
    QTest::newRow("i and j mixed") << "factor(x^2+i*x+j*x-1)" << QString::fromUtf8("(x + i)²");
    QTest::newRow("x^2-2") << "factor(x^2-2; C)" << QString::fromUtf8("(x − √2) · (x + √2)");
    QTest::newRow("x^3-2") << "factor(x^3-2; C)"
                           << QString::fromUtf8("(x − cbrt(2)) · (x + cbrt(2) / 2 − √3 · cbrt(2) · i / 2) · "
                                                "(x + cbrt(2) / 2 + √3 · cbrt(2) · i / 2)");
    QTest::newRow("x^4+1") << "factor(x^4+1; C)"
                           << QString::fromUtf8("(x − √2 / 2 − √2 · i / 2) · (x − √2 / 2 + √2 · i / 2) · "
                                                "(x + √2 / 2 − √2 · i / 2) · (x + √2 / 2 + √2 · i / 2)");
    QTest::newRow("x^2-i") << "factor(x^2-i)" << QString::fromUtf8("(x − √2 / 2 − √2 · i / 2) · (x + √2 / 2 + √2 · i / 2)");
    QTest::newRow("x^3-i") << "factor(x^3-i)" << QString::fromUtf8("(x − √3 / 2 − i / 2) · (x + i) · (x + √3 / 2 − i / 2)");
    QTest::newRow("Gaussian coefficients") << "factor(x^2+(1+i)*x+i)" << QString::fromUtf8("(x + 1) · (x + i)");
    QTest::newRow("common factor i") << "factor(i*x^2+i)" << QString::fromUtf8("i · (x − i) · (x + i)");
    QTest::newRow("x^2+pi") << "factor(x^2+pi; C)" << QString::fromUtf8("(x − √π · i) · (x + √π · i)");
    QTest::newRow("x^2 y^2+2") << "factor(x^2*y^2+2; C)" << QString::fromUtf8("(x · y − √2 · i) · (x · y + √2 · i)");
    QTest::newRow("conic") << "factor(x^2+y^2-z^2; C)" << QString::fromUtf8("x² + y² − z²");
    QTest::newRow("constant") << "factor(2+3i; C)" << QString::fromUtf8("2+3i");
}

void TestFactorize::complexPolynomials()
{
    QFETCH(QString, expression);
    QFETCH(QString, expected);
    QCOMPARE(displayed(expression), expected);
    const Quantity result = evaluate(expression);
    QVERIFY(result.factoredForm());
    QCOMPARE(result.factoredForm()->domain(), FactoredForm::Domain::Complex);
    QVERIFY(result.factoredForm()->isComplete());
}

void TestFactorize::domainInference_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<int>("domain");
    QTest::newRow("rational coefficients") << "factor(x^2+1)" << int(FactoredForm::Domain::Real);
    QTest::newRow("real coefficients") << "factor(x^2+sqrt(2))" << int(FactoredForm::Domain::Real);
    QTest::newRow("pi") << "factor(x^2+pi)" << int(FactoredForm::Domain::Real);
    QTest::newRow("i") << "factor(x^2+i)" << int(FactoredForm::Domain::Complex);
    QTest::newRow("j") << "factor(x^2+j)" << int(FactoredForm::Domain::Complex);
    QTest::newRow("i and j cancel") << "factor(x^2+i-j)" << int(FactoredForm::Domain::Real);
    QTest::newRow("i squared") << "factor(x^2+i^2)" << int(FactoredForm::Domain::Real);
    QTest::newRow("nonreal root") << "factor(x-rootof(x^2+1;1))" << int(FactoredForm::Domain::Complex);
    QTest::newRow("explicit Q") << "factor(x^2-2; Q)" << int(FactoredForm::Domain::Rational);
    QTest::newRow("explicit C") << "factor(x^2-2; C)" << int(FactoredForm::Domain::Complex);
}

void TestFactorize::domainInference()
{
    QFETCH(QString, expression);
    QFETCH(int, domain);
    const Quantity result = evaluate(expression);
    QVERIFY2(m_evaluator->error().isEmpty(), qPrintable(m_evaluator->error()));
    QVERIFY(result.factoredForm());
    QCOMPARE(int(result.factoredForm()->domain()), domain);
}

void TestFactorize::fieldErrors_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QString>("error");
    QTest::newRow("i in R") << "factor(x^2+i; R)" << "over R the coefficients must be real, but they contain i";
    QTest::newRow("j in R") << "factor(x^2+j; R)" << "over R the coefficients must be real, but they contain i";
    QTest::newRow("nonreal root in R") << "factor(x-rootof(x^2+1;2); R)" << "must be real";
    QTest::newRow("radical in Q") << "factor(x^2-sqrt(2); Q)" << "over Q the coefficients must be rational, but they contain sqrt(2)";
    QTest::newRow("nonreal constant in R") << "factor(2+3i; R)" << "must be real";
    QTest::newRow("Gaussian integer") << "factor(2+3i)" << "complex numbers cannot be factorized";
    QTest::newRow("root of a variable") << "factor(x^2-sqrt(x))" << "sqrt() of a variable is not a polynomial";
    QTest::newRow("even root of a negative number") << "factor(x-root(4;-16))" << "not supported";
    QTest::newRow("root index") << "factor(x-root(0;2))" << "root index";
    QTest::newRow("zero in R") << "factor(x-x; R)" << "0 cannot be factorized";
    QTest::newRow("division by a sum with rootof") << "factor(x/(1+rootof(x^3-x-1;1)))" << "division by";
    QTest::newRow("root sign without parentheses") << QString::fromUtf8("factor(t-√2)") << "not a valid name";
}

void TestFactorize::fieldErrors()
{
    QFETCH(QString, expression);
    QFETCH(QString, error);
    evaluate(expression);
    QVERIFY2(m_evaluator->error().contains(error), qPrintable(expression + QStringLiteral(": ") + m_evaluator->error()));
}

void TestFactorize::radicalInputs_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QString>("expected");
    QTest::newRow("product") << "factor((x-sqrt(2))*(x+sqrt(2)))" << QString::fromUtf8("(x − √2) · (x + √2)");
    QTest::newRow("square") << "factor((x-sqrt(2))^2)" << QString::fromUtf8("(x − √2)²");
    QTest::newRow("expanded square") << "factor(x^2-2*sqrt(2)*x+2)" << QString::fromUtf8("(x − √2)²");
    QTest::newRow("cube roots multiply") << "factor((x-cbrt(2))*(x^2+cbrt(2)*x+cbrt(4)))"
                                         << QString::fromUtf8("(x − cbrt(2)) · (x² + cbrt(2) · x + cbrt(4))");
    QTest::newRow("powers") << "factor(x^2-2^(1/2)*root(4;2)^2)" << QString::fromUtf8("(x − √2) · (x + √2)");
    QTest::newRow("square root symbol") << QString::fromUtf8("factor(x^2-√(2)*√(2))") << QString::fromUtf8("(x − √2) · (x + √2)");
    QTest::newRow("division by a sum of radicals") << "factor(x*(1+cbrt(2)+sqrt(2))/(1+cbrt(2)+sqrt(2)))"
                                                   << QString::fromUtf8("x");
    QTest::newRow("radical leading coefficient") << "factor(sqrt(2)*x^3-2*sqrt(2))"
                                                 << QString::fromUtf8("√2 · (x − cbrt(2)) · (x² + cbrt(2) · x + cbrt(4))");
    QTest::newRow("radical in a quadratic") << "factor(x^2+sqrt(3)*x-1)"
                                            << QString::fromUtf8("(x + √3 / 2 − √7 / 2) · (x + √3 / 2 + √7 / 2)");
    QTest::newRow("no real roots") << "factor(x^2-sqrt(3)*x+1)" << QString::fromUtf8("x² − √3 · x + 1");
    QTest::newRow("power of x") << "factor(x^3-cbrt(4)*x^2)" << QString::fromUtf8("x² · (x − cbrt(4))");
    QTest::newRow("inverse") << "factor(x^2-1/(1+sqrt(2)))" << QString::fromUtf8("(x − √(−1 + √2)) · (x + √(−1 + √2))");
    QTest::newRow("linear with a sum as coefficient") << "factor(x*(1+cbrt(2))-1-cbrt(2))"
                                                      << QString::fromUtf8("(1 + cbrt(2)) · x − 1 − cbrt(2)");
    QTest::newRow("conjugate pair over R") << "factor((x-i)*(x+i)*(x-sqrt(2)))" << QString::fromUtf8("(x − √2) · (x² + 1)");
    QTest::newRow("conjugate pair over C") << "factor((x-i)*(x+i)*(x-sqrt(2)); C)"
                                           << QString::fromUtf8("(x − √2) · (x − i) · (x + i)");
}

void TestFactorize::radicalInputs()
{
    QFETCH(QString, expression);
    QFETCH(QString, expected);
    QCOMPARE(displayed(expression), expected);
}

void TestFactorize::fieldIdempotence()
{
    // A result factored again, through ans, a variable, the copied text or
    // the shown text, gives the same factors.
    const char* inputs[] = {"factor(t^2-2)", "factor(x^3-2)", "factor(x^4+1)", "factor(x^2-2y^2)", "factor(x^5-x-1)",
                            "factor(x^4-1; C)", "factor(x^2-(3+4i))", "factor(x^3-2; C)", "factor(x^2-pi)",
                            "factor(x^4+2x^2+3)", "factor(x^5-x-1; C)"};
    for (const char* input : inputs) {
        const QString first = shown(QString::fromLatin1(input));
        QVERIFY2(!first.startsWith(QStringLiteral("error")), input);
        QCOMPARE(shown(QStringLiteral("factor(ans)")), first);
        evaluate(QStringLiteral("p = ") + QString::fromLatin1(input));
        QCOMPARE(shown(QStringLiteral("factor(p)")), first);
        // Typed text has no domain: complex factors with real products
        // need C again.
        const bool complex = evaluate(QString::fromLatin1(input)).factoredForm()->domain() == FactoredForm::Domain::Complex;
        const QString copied = minusToAscii(first) + (complex ? QStringLiteral("; C") : QString());
        QCOMPARE(shown(QStringLiteral("factor(") + copied + QLatin1Char(')')), first);
        QCOMPARE(shown(QStringLiteral("factor(factor(") + copied + QStringLiteral("))")), first);
    }
}

void TestFactorize::fieldResults()
{
    // Results are symbolic and keep their factored form in sessions.
    for (const char* input : {"factor(x^3-2)", "factor(x^2-(3+4i))", "factor(x^5-x-1)"}) {
        const Quantity result = evaluate(QString::fromLatin1(input));
        QVERIFY(result.isSymbolic());
        QVERIFY(result.factoredForm());
        QJsonObject json;
        result.serialize(json);
        const Quantity restored = Quantity::deSerialize(json);
        QVERIFY(restored.factoredForm() && *restored.factoredForm() == *result.factoredForm());
        QCOMPARE(restored.symbolicExpression(), result.symbolicExpression());
    }
    // The text of a result evaluates to the polynomial at a point.
    evaluate(QStringLiteral("x = 1.5"));
    const QString text = minusToAscii(shown(QStringLiteral("factor(x^5-x-1; x)")));
    const Quantity atPoint = evaluate(text);
    QVERIFY2(m_evaluator->error().isEmpty(), qPrintable(m_evaluator->error()));
    QVERIFY(DMath::abs(atPoint - Quantity(HNumber("5.09375"))).numericValue().real < HNumber("1e-30"));
}

void TestFactorize::partialFieldResults()
{
    // Degree 3 with π: the roots have no exact form here.
    const Quantity result = evaluate(QStringLiteral("factor(x^3-pi)"));
    QVERIFY(m_evaluator->error().isEmpty());
    QVERIFY(result.factoredForm());
    QVERIFY(!result.factoredForm()->isComplete());
    QVERIFY(FactoredFormFormat::note(*result.factoredForm()).contains(QStringLiteral("not proven irreducible")));
    const QStringList lines = ResultLineFormatUtils::formatResultLinesForDisplay(
        QStringLiteral("factor(x^3-pi)"), m_evaluator->interpretedExpression(), result, false, true, m_evaluator.get());
    QVERIFY(lines.join(QLatin1Char('\n')).contains(QStringLiteral("incomplete")));
}

void TestFactorize::imaginaryUnitSetting()
{
    Settings* settings = Settings::instance();
    settings->imaginaryUnit = 'j';
    const QString withJ = displayed(QStringLiteral("factor(x^2+1; C)"));
    const QString piFactor = displayed(QStringLiteral("factor(x^2-pi)"));
    settings->imaginaryUnit = 'i';
    QCOMPARE(withJ, QString::fromUtf8("(x − j) · (x + j)"));
    QCOMPARE(piFactor, QString::fromUtf8("(x − √π) · (x + √π)"));
}

void TestFactorize::rootOfValues()
{
    const Quantity first = evaluate(QStringLiteral("rootof(x^5-x-1; 1)"));
    QVERIFY(m_evaluator->error().isEmpty());
    QVERIFY(first.isApproximate());
    QVERIFY(DMath::abs(first - Quantity(HNumber("1.16730397826141868425604589985484218072"))).numericValue().real
            < HNumber("1e-35"));
    // Roots satisfy the polynomial.
    evaluate(QStringLiteral("r = rootof(x^5-x-1; 2)"));
    const Quantity residual = evaluate(QStringLiteral("abs(r^5-r-1)"));
    QVERIFY(residual.numericValue().real < HNumber("1e-70"));
    // Real roots first in increasing order, then the others.
    QVERIFY(DMath::abs(evaluate(QStringLiteral("rootof(x^2-2; 2)")) - DMath::sqrt(Quantity(2))).numericValue().real
            < HNumber("1e-70"));
    QVERIFY(evaluate(QStringLiteral("imag(rootof(x^2+1; 1))")).numericValue().real < HNumber(0));
    // A name with a value is still the variable of the polynomial.
    evaluate(QStringLiteral("x = 3"));
    QVERIFY(DMath::abs(evaluate(QStringLiteral("rootof(x^2-2; 1)")) + DMath::sqrt(Quantity(2))).numericValue().real
            < HNumber("1e-70"));
}

void TestFactorize::rootOfErrors_data()
{
    QTest::addColumn<QString>("expression");
    QTest::addColumn<QString>("error");
    QTest::newRow("two variables") << "rootof(x^2+y; 1)" << "one variable";
    QTest::newRow("index too large") << "rootof(x^2-2; 3)" << "index out of range (expected 1–2)";
    QTest::newRow("index zero") << "rootof(x^2-2; 0)" << "whole number";
    QTest::newRow("irrational coefficient") << "rootof(x^2-pi; 1)" << "rational";
    QTest::newRow("constant") << "rootof(5; 1)" << "one variable";
    QTest::newRow("one argument") << "rootof(x^2-2)" << "wrong number of arguments";
}

void TestFactorize::rootOfErrors()
{
    QFETCH(QString, expression);
    QFETCH(QString, error);
    evaluate(expression);
    QVERIFY2(m_evaluator->error().contains(error), qPrintable(expression + QStringLiteral(": ") + m_evaluator->error()));
}

int main(int argc, char** argv)
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    TestFactorize test;
    return QTest::qExec(&test, argc, argv);
}

#include "testfactorize.moc"
