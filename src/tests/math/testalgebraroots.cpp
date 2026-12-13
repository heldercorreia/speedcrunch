// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "math/algebra/gaussianpoly.h"
#include "math/algebra/polynomialsplit.h"
#include "math/algebra/radicalexpression.h"
#include "math/algebra/rootisolation.h"
#include "math/algebra/workcontrol.h"

#include <QTest>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <random>

using namespace Algebra;

Q_DECLARE_METATYPE(Algebra::IntPoly)
Q_DECLARE_METATYPE(Algebra::GaussianPoly)

namespace {

using Complex = std::complex<long double>;

// Fixed seeds keep every run the same. A failure message names the seed.
constexpr std::uint64_t Seeds[] = {1, 2, 3};

// A number from low to high. std::uniform_int_distribution gives other
// numbers with other standard libraries, so the tests would differ.
int uniform(std::mt19937_64& random, int low, int high)
{
    return low + int(random() % std::uint64_t(high - low + 1));
}

// Coefficients from x^0 up.
IntPoly poly(std::initializer_list<long long> coefficients)
{
    IntPoly result;
    for (long long c : coefficients)
        result.emplace_back(c);
    IntPolys::trim(result);
    return result;
}

IntPoly cyclotomic(int n)
{
    IntPoly result(std::size_t(n + 1));
    result[0] = -1;
    result[std::size_t(n)] = 1;
    for (int d = 1; d < n; ++d) {
        if (n % d == 0) {
            IntPoly quotient;
            IntPolys::divideExact(result, cyclotomic(d), &quotient);
            result = quotient;
        }
    }
    return result;
}

Complex evaluate(const IntPoly& f, Complex x)
{
    Complex result = 0;
    for (auto it = f.rbegin(); it != f.rend(); ++it)
        result = result * x + static_cast<long double>(it->toDouble());
    return result;
}

Complex evaluate(const SplitFactor& f, Complex x)
{
    Complex result = 0;
    for (auto it = f.coefficients.rbegin(); it != f.coefficients.rend(); ++it)
        result = result * x + it->value();
    return result;
}

Complex evaluate(const GaussianPoly& f, Complex x)
{
    Complex result = 0;
    for (auto it = f.rbegin(); it != f.rend(); ++it)
        result = result * x + Complex(static_cast<long double>(it->re.toDouble()), static_cast<long double>(it->im.toDouble()));
    return result;
}

std::string rootText(const IntPoly& f, int index)
{
    std::string text = "rootof(";
    for (const BigInt& c : f)
        text += c.toString() + ",";
    return text + ";" + std::to_string(index) + ")";
}

// The split times its scale equals g at a few points, and the factors
// have the degrees and coefficients the target allows.
void checkSplit(const IntPoly& g, SplitTarget target, const Split& split, const QString& name)
{
    int degree = 0;
    for (const SplitFactor& factor : split.factors) {
        const int d = int(factor.coefficients.size()) - 1;
        degree += d;
        QVERIFY2(d >= 1 && d <= (target == SplitTarget::Real ? 2 : 1), qPrintable(name));
        if (target == SplitTarget::Real) {
            for (const RadicalExpression& c : factor.coefficients)
                QVERIFY2(std::abs(c.value().imag()) < 1e-15L * (1 + std::abs(c.value())), qPrintable(name));
        }
    }
    QCOMPARE(degree, IntPolys::degree(g));
    for (const Complex x : {Complex(0.3L, 0.7L), Complex(1.1L, -0.4L), Complex(-0.9L, 0.2L), Complex(2.5L, 0)}) {
        Complex product = static_cast<long double>(split.scale.toDouble());
        for (const SplitFactor& factor : split.factors)
            product *= evaluate(factor, x);
        const Complex expected = evaluate(g, x);
        QVERIFY2(std::abs(product - expected) <= 1e-9L * (1 + std::abs(expected)),
                 qPrintable(name + QStringLiteral(" at x = %1%2i").arg(double(x.real())).arg(double(x.imag()))));
    }
}

GaussianPoly gaussian(std::initializer_list<std::pair<long long, long long>> coefficients)
{
    GaussianPoly result;
    for (const auto& [re, im] : coefficients)
        result.emplace_back(BigRational(re), BigRational(im));
    return result;
}

QStringList texts(const Split& split)
{
    QStringList result;
    for (const SplitFactor& factor : split.factors) {
        QStringList parts;
        for (const RadicalExpression& c : factor.coefficients)
            parts.append(QString::fromStdString(c.text()));
        result.append(parts.join(QLatin1Char(',')));
    }
    result.sort();
    return result;
}

} // namespace

class TestAlgebraRoots : public QObject {
    Q_OBJECT

private slots:
    void radicalProducts();
    void radicalRoots_data();
    void radicalRoots();
    void squareRoots();
    void cosineValues();
    void rootIsolationCounts_data();
    void rootIsolationCounts();
    void rootIsolationSparse();
    void rootIsolationOrder();
    void rootBoxesContainRoots();
    void splitKnownForms_data();
    void splitKnownForms();
    void splitProductsMatch_data();
    void splitProductsMatch();
    void splitRandomIrreducible();
    void gaussianFactorization_data();
    void gaussianFactorization();
    void gaussianConstructed();
    void splitStopsAtDeadline();
};

void TestAlgebraRoots::radicalProducts()
{
    const RadicalExpression r2 = Radicals::realRoot(2, 2);
    const RadicalExpression c2 = Radicals::realRoot(2, 3);
    QCOMPARE(QString::fromStdString((r2 * r2).text()), QStringLiteral("2"));
    QCOMPARE(QString::fromStdString((c2 * c2).text()), QStringLiteral("cbrt(4)"));
    QCOMPARE(QString::fromStdString((c2 * c2 * c2).text()), QStringLiteral("2"));
    QCOMPARE(QString::fromStdString((r2 * Radicals::realRoot(3, 2)).text()), QStringLiteral("sqrt(6)"));
    QCOMPARE(QString::fromStdString((r2 * c2).text()), QStringLiteral("root(6;32)"));
    const RadicalExpression i = RadicalExpression::imaginaryUnit();
    QCOMPARE(QString::fromStdString((i * i).text()), QStringLiteral("-1"));
    QCOMPARE(QString::fromStdString((RadicalExpression(2) + r2.scaled(-3) + i).text()), QStringLiteral("2-3*sqrt(2)+i"));
    QCOMPARE(QString::fromStdString((r2.scaled(BigRational(3, 2)) * i).text()), QStringLiteral("3*sqrt(2)*i/2"));
    // Equal values compare equal, whatever the way they were built.
    QVERIFY(Radicals::realRoot(8, 2) == r2.scaled(2));
    QVERIFY(Radicals::realRoot(BigRational(1, 2), 2) == r2.scaled(BigRational(1, 2)));
    QVERIFY((r2 + RadicalExpression(1)) * (r2 - RadicalExpression(1)) == RadicalExpression(1));
    QVERIFY(((RadicalExpression(2) + i) * (RadicalExpression(2) + i)) == RadicalExpression(3) + i.scaled(4));
    QVERIFY((RadicalExpression(3) + i.scaled(4)).conjugate() == RadicalExpression(3) - i.scaled(4));
    QVERIFY(std::abs((c2 * Radicals::realRoot(3, 2)).value() - Complex(std::cbrt(2.0L) * std::sqrt(3.0L))) < 1e-15L);
}

void TestAlgebraRoots::radicalRoots_data()
{
    QTest::addColumn<qlonglong>("numerator");
    QTest::addColumn<qlonglong>("denominator");
    QTest::addColumn<int>("index");
    QTest::addColumn<QString>("expected");
    QTest::newRow("square") << 9LL << 1LL << 2 << "3";
    QTest::newRow("sqrt(8)") << 8LL << 1LL << 2 << "2*sqrt(2)";
    QTest::newRow("cbrt(-16)") << -16LL << 1LL << 3 << "-2*cbrt(2)";
    QTest::newRow("sqrt(1/2)") << 1LL << 2LL << 2 << "sqrt(2)/2";
    QTest::newRow("cbrt(1/4)") << 1LL << 4LL << 3 << "cbrt(2)/2";
    QTest::newRow("root(4;4)") << 4LL << 1LL << 4 << "sqrt(2)";
    QTest::newRow("root(6;72)") << 72LL << 1LL << 6 << "sqrt(2)*cbrt(3)";
    QTest::newRow("root(6;32)") << 32LL << 1LL << 6 << "root(6;32)";
    QTest::newRow("sqrt(12/5)") << 12LL << 5LL << 2 << "2*sqrt(15)/5";
    QTest::newRow("zero") << 0LL << 1LL << 5 << "0";
}

void TestAlgebraRoots::radicalRoots()
{
    QFETCH(qlonglong, numerator);
    QFETCH(qlonglong, denominator);
    QFETCH(int, index);
    QFETCH(QString, expected);
    const RadicalExpression root = Radicals::realRoot(BigRational(BigInt(numerator), BigInt(denominator)), index);
    QCOMPARE(QString::fromStdString(root.text()), expected);
    const long double value = static_cast<long double>(numerator) / static_cast<long double>(denominator);
    const long double exact = std::copysign(std::pow(std::abs(value), 1.0L / index), value);
    QVERIFY(std::abs(root.value().real() - exact) < 1e-15L * (1 + std::abs(exact)));
}

void TestAlgebraRoots::squareRoots()
{
    // sqrt(3 + 2 sqrt(2)) = 1 + sqrt(2).
    const RadicalExpression r2 = Radicals::realRoot(2, 2);
    QVERIFY(Radicals::squareRoot(RadicalExpression(3) + r2.scaled(2)) == RadicalExpression(1) + r2);
    QVERIFY(Radicals::squareRoot(RadicalExpression(3) - r2.scaled(2)) == r2 - RadicalExpression(1));
    // A single term: sqrt(3 cbrt(4) / 4) = sqrt(3) cbrt(2) / 2.
    const RadicalExpression c4 = Radicals::realRoot(4, 3);
    QCOMPARE(QString::fromStdString(Radicals::squareRoot(c4.scaled(BigRational(3, 4))).text()),
             QStringLiteral("sqrt(3)*cbrt(2)/2"));
    // No simpler form: the square part of the content moves out.
    const RadicalExpression nested = Radicals::squareRoot(RadicalExpression(-4) + r2.scaled(4));
    QCOMPARE(QString::fromStdString(nested.text()), QStringLiteral("2*sqrt(-1+sqrt(2))"));
    QVERIFY(std::abs(nested.value().real() - std::sqrt(4 * std::sqrt(2.0L) - 4)) < 1e-15L);
}

void TestAlgebraRoots::cosineValues()
{
    const long double pi = 3.14159265358979323846264338327950288L;
    int known = 0;
    for (long long b = 1; b <= 24; ++b) {
        for (long long a = -2 * b; a <= 2 * b; ++a) {
            const auto value = Radicals::cosPi(a, b);
            if (!value)
                continue;
            ++known;
            const long double expected = std::cos(pi * a / b);
            QVERIFY2(std::abs(value->value().real() - expected) < 1e-15L,
                     qPrintable(QStringLiteral("cos(pi*%1/%2)").arg(a).arg(b)));
            QVERIFY(value->isReal());
        }
    }
    QVERIFY(known > 100);
    QVERIFY(!Radicals::cosPi(1, 7));
}

void TestAlgebraRoots::rootIsolationCounts_data()
{
    QTest::addColumn<IntPoly>("f");
    QTest::addColumn<int>("count");
    QTest::addColumn<int>("realCount");
    QTest::newRow("x^5-x-1") << poly({-1, -1, 0, 0, 0, 1}) << 5 << 1;
    QTest::newRow("x^2+1") << poly({1, 0, 1}) << 2 << 0;
    QTest::newRow("repeated roots count once") << poly({1, -2, 1}) << 1 << 1;
    IntPoly unity(21);
    unity[0] = -1;
    unity[20] = 1;
    QTest::newRow("x^20-1") << unity << 20 << 2;
    // Swinnerton-Dyer: (x +- sqrt 2 +- sqrt 3) has only real roots.
    QTest::newRow("x^4-10x^2+1") << poly({1, 0, -10, 0, 1}) << 4 << 4;
    // Close real roots: (x - 1)(x - 1 - 1/1000).
    QTest::newRow("close roots") << poly({1001, -2001, 1000}) << 2 << 2;
    QTest::newRow("x^4+5x^2+5") << poly({5, 0, 5, 0, 1}) << 4 << 0;
    // Sparse polynomials, where a remainder drops several degrees at once.
    QTest::newRow("Phi_40") << cyclotomic(40) << 16 << 0;
    QTest::newRow("Phi_60") << cyclotomic(60) << 16 << 0;
    QTest::newRow("Phi_120") << cyclotomic(120) << 32 << 0;
    QTest::newRow("(x^4-2)(x^4-3)(x^4+1)") << poly({6, 0, 0, 0, 1, 0, 0, 0, -4, 0, 0, 0, 1}) << 12 << 4;
}

void TestAlgebraRoots::rootIsolationCounts()
{
    QFETCH(IntPoly, f);
    QFETCH(int, count);
    QFETCH(int, realCount);
    WorkControl control;
    RootIsolation roots(f, control);
    QCOMPARE(roots.count(), count);
    QCOMPARE(roots.realCount(), realCount);
}

void TestAlgebraRoots::rootIsolationSparse()
{
    // g(x^4) has two real roots for each positive root of g, and none for
    // the others; the count must not depend on gaps in the degrees.
    for (const std::uint64_t seed : Seeds) {
        std::mt19937_64 random(seed);
        const auto coefficient = [&random]() { return uniform(random, -9, 9); };
        for (int round = 0; round < 15; ++round) {
            IntPoly g(std::size_t(2 + round % 4));
            for (BigInt& c : g)
                c = coefficient();
            g.front() = 1 + std::abs(coefficient());
            g.back() = round % 2 ? 1 : -1;
            WorkControl control(WorkControl::Clock::now() + std::chrono::seconds(10));
            const IntPoly square = IntPolys::primitivePart(g);
            if (IntPolys::degree(IntPolys::gcd(square, IntPolys::derivative(square), control)) > 0)
                continue;
            IntPoly f(std::size_t(4 * IntPolys::degree(square) + 1));
            for (int k = 0; k <= IntPolys::degree(square); ++k)
                f[std::size_t(4 * k)] = square[std::size_t(k)];
            RootIsolation inner(square, control);
            int positive = 0;
            for (int k = 0; k < inner.realCount(); ++k)
                positive += inner.refine(k, 40, control).reLow.sign() > 0 ? 1 : 0;
            RootIsolation roots(f, control);
            const QString name = QStringLiteral("seed %1 round %2").arg(seed).arg(round);
            QVERIFY2(roots.count() == IntPolys::degree(f), qPrintable(name));
            QVERIFY2(roots.realCount() == 2 * positive, qPrintable(name));
        }
    }
}

void TestAlgebraRoots::rootIsolationOrder()
{
    WorkControl control;
    IntPoly unity(13);
    unity[0] = -1;
    unity[12] = 1;
    RootIsolation roots(unity, control);
    QCOMPARE(roots.count(), 12);
    for (int k = 0; k < roots.count(); ++k)
        roots.refine(k, 60, control);
    // Real roots first and in increasing order; then by real part and
    // imaginary part.
    for (int k = 0; k + 1 < roots.count(); ++k) {
        const RootBox& a = roots.box(k);
        const RootBox& b = roots.box(k + 1);
        if (a.real != b.real) {
            QVERIFY(a.real);
            continue;
        }
        const double ra = a.reMid().toDouble();
        const double rb = b.reMid().toDouble();
        if (a.real || std::abs(ra - rb) > 1e-12)
            QVERIFY(ra < rb);
        else
            QVERIFY(a.imMid() < b.imMid());
    }
    for (int k = 0; k < roots.count(); ++k) {
        const int other = roots.conjugate(k);
        QCOMPARE(roots.conjugate(other), k);
        QVERIFY(std::abs(roots.box(k).imMid().toDouble() + roots.box(other).imMid().toDouble()) < 1e-12);
    }
}

void TestAlgebraRoots::rootBoxesContainRoots()
{
    for (const std::uint64_t seed : Seeds) {
        std::mt19937_64 random(seed);
        const auto coefficient = [&random]() { return uniform(random, -20, 20); };
        for (int round = 0; round < 10; ++round) {
            IntPoly f(std::size_t(3 + round % 6));
            for (BigInt& c : f)
                c = coefficient();
            f.back() = 1 + std::abs(coefficient());
            WorkControl control;
            const IntPoly square = IntPolys::primitivePart(f);
            if (IntPolys::degree(IntPolys::gcd(square, IntPolys::derivative(square), control)) > 0)
                continue;
            RootIsolation roots(square, control);
            QCOMPARE(roots.count(), IntPolys::degree(square));
            for (int k = 0; k < roots.count(); ++k) {
                const RootBox& box = roots.refine(k, 50, control);
                const Complex x(box.reMid().toDouble(), box.imMid().toDouble());
                // A Newton step from the center is within the box size.
                const Complex step = evaluate(square, x) / evaluate(IntPolys::derivative(square), x);
                QVERIFY2(std::abs(step) < 1e-12L, qPrintable(QStringLiteral("seed %1 round %2").arg(seed).arg(round)));
            }
        }
    }
}

void TestAlgebraRoots::splitKnownForms_data()
{
    QTest::addColumn<IntPoly>("g");
    QTest::addColumn<bool>("complex");
    QTest::addColumn<QStringList>("expected");
    QTest::newRow("x^2-2") << poly({-2, 0, 1}) << false << QStringList{"-sqrt(2),1", "sqrt(2),1"};
    QTest::newRow("x^2+1 over R") << poly({1, 0, 1}) << false << QStringList{"1,0,1"};
    QTest::newRow("x^2+1 over C") << poly({1, 0, 1}) << true << QStringList{"-i,1", "i,1"};
    QTest::newRow("x^2-6x+7") << poly({7, -6, 1}) << false << QStringList{"-3+sqrt(2),1", "-3-sqrt(2),1"};
    QTest::newRow("x^3-2") << poly({-2, 0, 0, 1}) << false << QStringList{"-cbrt(2),1", "cbrt(4),cbrt(2),1"};
    QTest::newRow("x^4+1") << poly({1, 0, 0, 0, 1}) << false << QStringList{"1,-sqrt(2),1", "1,sqrt(2),1"};
    QTest::newRow("x^4+1 over C") << poly({1, 0, 0, 0, 1}) << true
                                  << QStringList{"-sqrt(2)/2+sqrt(2)*i/2,1", "-sqrt(2)/2-sqrt(2)*i/2,1",
                                                 "sqrt(2)/2+sqrt(2)*i/2,1", "sqrt(2)/2-sqrt(2)*i/2,1"};
    QTest::newRow("x^2+4 over C") << poly({4, 0, 1}) << true << QStringList{"-2*i,1", "2*i,1"};
    QTest::newRow("Phi_5") << cyclotomic(5) << false
                           << QStringList{"1,1/2+sqrt(5)/2,1", "1,1/2-sqrt(5)/2,1"};
}

void TestAlgebraRoots::splitKnownForms()
{
    QFETCH(IntPoly, g);
    QFETCH(bool, complex);
    QFETCH(QStringList, expected);
    WorkControl control;
    const SplitTarget target = complex ? SplitTarget::Complex : SplitTarget::Real;
    const Split split = PolynomialSplit::splitIrreducible(g, target, [&](int k) { return rootText(g, k); }, control);
    QStringList sorted = expected;
    sorted.sort();
    QCOMPARE(texts(split), sorted);
    checkSplit(g, target, split, QString::fromLatin1(QTest::currentDataTag()));
}

void TestAlgebraRoots::splitProductsMatch_data()
{
    QTest::addColumn<IntPoly>("g");
    QTest::newRow("2x^2-1") << poly({-1, 0, 2});
    QTest::newRow("3x^2+x+1") << poly({1, 1, 3});
    QTest::newRow("x^5-x-1") << poly({-1, -1, 0, 0, 0, 1});
    QTest::newRow("x^4-10x^2+1") << poly({1, 0, -10, 0, 1});
    QTest::newRow("x^4+2x^2+3") << poly({3, 0, 2, 0, 1});
    QTest::newRow("x^4-2x^2-1") << poly({-1, 0, -2, 0, 1});
    QTest::newRow("5x^3+2") << poly({2, 0, 0, 5});
    QTest::newRow("x^5-2") << poly({-2, 0, 0, 0, 0, 1});
    QTest::newRow("x^6+3") << poly({3, 0, 0, 0, 0, 0, 1});
    QTest::newRow("x^8-3") << poly({-3, 0, 0, 0, 0, 0, 0, 0, 1});
    for (int n : {3, 4, 5, 6, 7, 8, 9, 10, 12, 15, 16, 20, 24, 30})
        QTest::newRow(qPrintable(QStringLiteral("Phi_%1").arg(n))) << cyclotomic(n);
    QTest::newRow("x^7-x+1") << poly({1, -1, 0, 0, 0, 0, 0, 1});
}

void TestAlgebraRoots::splitProductsMatch()
{
    QFETCH(IntPoly, g);
    for (const SplitTarget target : {SplitTarget::Real, SplitTarget::Complex}) {
        WorkControl control;
        const Split split = PolynomialSplit::splitIrreducible(g, target, [&](int k) { return rootText(g, k); }, control);
        checkSplit(g, target, split, QString::fromLatin1(QTest::currentDataTag()));
    }
}

void TestAlgebraRoots::splitRandomIrreducible()
{
    for (const std::uint64_t seed : Seeds) {
        std::mt19937_64 random(seed);
        const auto coefficient = [&random]() { return uniform(random, -9, 9); };
        int checked = 0;
        for (int round = 0; round < 40; ++round) {
            IntPoly f(std::size_t(3 + round % 5));
            for (BigInt& c : f)
                c = coefficient();
            f.back() = 1 + std::abs(coefficient());
            f = IntPolys::primitivePart(f);
            WorkControl control;
            // factorSquareFree() needs a square-free polynomial.
            if (IntPolys::degree(IntPolys::gcd(f, IntPolys::derivative(f), control)) > 0)
                continue;
            bool complete = true;
            for (const IntPoly& g : IntPolys::factorSquareFree(f, control, &complete)) {
                if (IntPolys::degree(g) < 1)
                    continue;
                for (const SplitTarget target : {SplitTarget::Real, SplitTarget::Complex}) {
                    const Split split
                        = PolynomialSplit::splitIrreducible(g, target, [&](int k) { return rootText(g, k); }, control);
                    checkSplit(g, target, split, QStringLiteral("seed %1 round %2").arg(seed).arg(round));
                    ++checked;
                }
            }
        }
        QVERIFY(checked > 40);
    }
}

void TestAlgebraRoots::gaussianFactorization_data()
{
    QTest::addColumn<GaussianPoly>("f");
    QTest::addColumn<QList<int>>("degrees");
    // (x - 2 - i)(x + 2 + i) = x^2 - (3 + 4i).
    QTest::newRow("x^2-(3+4i)") << gaussian({{-3, -4}, {0, 0}, {1, 0}}) << QList<int>{1, 1};
    QTest::newRow("x^2+2ix-2") << gaussian({{-2, 0}, {0, 2}, {1, 0}}) << QList<int>{1, 1};
    QTest::newRow("x^2+1") << gaussian({{1, 0}, {0, 0}, {1, 0}}) << QList<int>{1, 1};
    QTest::newRow("x^2-i") << gaussian({{0, -1}, {0, 0}, {1, 0}}) << QList<int>{2};
    QTest::newRow("x^2-2") << gaussian({{-2, 0}, {0, 0}, {1, 0}}) << QList<int>{2};
    QTest::newRow("x^4+1") << gaussian({{1, 0}, {0, 0}, {0, 0}, {0, 0}, {1, 0}}) << QList<int>{2, 2};
    QTest::newRow("x^3-i") << gaussian({{0, -1}, {0, 0}, {0, 0}, {1, 0}}) << QList<int>{1, 2};
}

void TestAlgebraRoots::gaussianFactorization()
{
    QFETCH(GaussianPoly, f);
    QFETCH(QList<int>, degrees);
    WorkControl control;
    bool complete = false;
    const std::vector<GaussianPoly> factors = GaussianPolys::factorSquareFree(f, control, &complete);
    QVERIFY(complete);
    QList<int> found;
    GaussianPoly product{GaussianRational(BigRational(1))};
    for (const GaussianPoly& factor : factors) {
        found.append(GaussianPolys::degree(factor));
        product = GaussianPolys::multiply(product, factor);
    }
    std::sort(found.begin(), found.end());
    QCOMPARE(found, degrees);
    QVERIFY(product == GaussianPolys::monic(f));
    // Each factor then splits into linear factors over C.
    for (const GaussianPoly& factor : factors) {
        const Split split = GaussianPolys::splitIrreducible(factor, rootText, control);
        QCOMPARE(int(split.factors.size()), GaussianPolys::degree(factor));
        for (const Complex x : {Complex(0.3L, 0.7L), Complex(-1.2L, 0.5L)}) {
            Complex value = static_cast<long double>(split.scale.toDouble());
            for (const SplitFactor& linear : split.factors)
                value *= evaluate(linear, x);
            QVERIFY(std::abs(value - evaluate(factor, x)) < 1e-12L * (1 + std::abs(value)));
        }
    }
}

void TestAlgebraRoots::gaussianConstructed()
{
    for (const std::uint64_t seed : Seeds) {
        std::mt19937_64 random(seed);
        const auto small = [&random]() { return uniform(random, -5, 5); };
        for (int round = 0; round < 20; ++round) {
            // A product of distinct monic linear and quadratic factors.
            GaussianPoly f{GaussianRational(BigRational(1))};
            int linear = 0;
            for (int k = 0; k < 2 + round % 3; ++k) {
                if (k % 2 == 0) {
                    f = GaussianPolys::multiply(f, gaussian({{small(), small()}, {1, 0}}));
                    ++linear;
                } else {
                    f = GaussianPolys::multiply(f, gaussian({{small(), small()}, {0, 0}, {1, 0}}));
                }
            }
            WorkControl control;
            const QString name = QStringLiteral("seed %1 round %2").arg(seed).arg(round);
            int degree = 0;
            for (const auto& [part, multiplicity] : GaussianPolys::squareFree(f, control)) {
                bool complete = false;
                GaussianPoly product{GaussianRational(BigRational(1))};
                for (const GaussianPoly& factor : GaussianPolys::factorSquareFree(part, control, &complete)) {
                    product = GaussianPolys::multiply(product, factor);
                    degree += multiplicity * GaussianPolys::degree(factor);
                }
                QVERIFY2(complete, qPrintable(name));
                QVERIFY2(product == part, qPrintable(name));
            }
            QCOMPARE(degree, GaussianPolys::degree(f));
            Q_UNUSED(linear)
        }
    }
}

void TestAlgebraRoots::splitStopsAtDeadline()
{
    std::mt19937_64 random(7);
    IntPoly f(301);
    for (BigInt& c : f)
        c = BigInt(static_cast<long long>(random() % 2001) - 1000);
    f.back() = 1;
    f[0] = 3;
    WorkControl control(WorkControl::Clock::now());
    bool stopped = false;
    try {
        RootIsolation roots(f, control);
        for (int k = 0; k < roots.count(); ++k)
            roots.refine(k, 200, control);
    } catch (const WorkStopped& stop) {
        stopped = stop.reason == StopReason::TimeLimit;
    }
    QVERIFY(stopped);
}

QTEST_GUILESS_MAIN(TestAlgebraRoots)

#include "testalgebraroots.moc"
