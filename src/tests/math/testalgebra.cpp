// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "math/algebra/bigint.h"
#include "math/algebra/bigrational.h"
#include "math/algebra/factoredform.h"
#include "math/algebra/integerfactorization.h"
#include "math/algebra/montgomery.h"
#include "math/algebra/workcontrol.h"

#include <QTest>

#include <chrono>
#include <random>
#include <thread>

using namespace Algebra;

namespace {

// Fixed seeds keep every run the same. A failure message names the seed.
constexpr std::uint64_t Seeds[] = {1, 2, 3};

BigInt randomBigInt(std::mt19937_64& random, std::size_t bits)
{
    BigInt value;
    for (std::size_t done = 0; done < bits; done += 32) {
        value <<= 32;
        value += BigInt(static_cast<unsigned long long>(random() & 0xFFFFFFFFull));
    }
    if (bits % 32)
        value >>= 32 - bits % 32;
    return value;
}

// A primality check that shares no code with the factorizer: trial
// division for small values, else Fermat tests with plain modular powers.
bool independentlyPrime(const BigInt& n)
{
    if (n < 2)
        return false;
    if (n.fitsUInt64() && n.magnitudeLow64() < 1000000000000ull) {
        const std::uint64_t value = n.magnitudeLow64();
        for (std::uint64_t d = 2; d * d <= value; ++d) {
            if (value % d == 0)
                return false;
        }
        return true;
    }
    for (int base = 2; base < 60; ++base) {
        if (!powMod(BigInt(base), n - 1, n).isOne())
            return false;
    }
    return true;
}

WorkControl controlWithin(std::chrono::milliseconds limit)
{
    WorkControl control;
    control.setDeadline(WorkControl::Clock::now() + limit);
    return control;
}

QString factorText(const IntegerFactorization& factorization)
{
    QStringList parts;
    if (factorization.sign < 0)
        parts.append(QStringLiteral("-1"));
    for (const PrimePower& power : factorization.factors) {
        QString part = QString::fromStdString(power.base.toString());
        if (power.exponent != 1)
            part += QLatin1Char('^') + QString::number(power.exponent);
        if (power.certainty == PrimeCertainty::Probable)
            part += QLatin1Char('?');
        else if (power.certainty == PrimeCertainty::Composite)
            part += QLatin1Char('C');
        parts.append(part);
    }
    return parts.join(QLatin1Char('*'));
}

void checkFactorization(const BigInt& n, const IntegerFactorization& result, const char* context)
{
    QVERIFY2(result.product() == n, context);
    for (std::size_t i = 0; i < result.factors.size(); ++i) {
        const PrimePower& power = result.factors[i];
        QVERIFY2(power.exponent >= 1, context);
        QVERIFY2(power.base > 1, context);
        if (i > 0)
            QVERIFY2(result.factors[i - 1].base < power.base, context);
        if (power.certainty != PrimeCertainty::Composite)
            QVERIFY2(independentlyPrime(power.base), context);
        else
            QVERIFY2(!independentlyPrime(power.base), context);
    }
}

} // namespace

class TestAlgebra : public QObject {
    Q_OBJECT

private slots:
    void bigIntIdentities();
    void bigIntStrings_data();
    void bigIntStrings();
    void bigIntRoots();
    void bigRationalArithmetic();
    void montgomeryMatchesPlainPowers();
    void primality_data();
    void primality();
    void primalityProofs();
    void factorizeKnownValues_data();
    void factorizeKnownValues();
    void factorizeRandomValues();
    void factorizeConstructedValues();
    void factorizeStopsAtDeadline();
    void factorizeCancels();
    void factoredFormText();
    void factoredFormSerialization();
};

void TestAlgebra::bigIntIdentities()
{
    for (std::uint64_t seed : Seeds) {
        std::mt19937_64 random(seed);
        for (int i = 0; i < 400; ++i) {
            const std::size_t sizes[] = {1, 31, 32, 33, 64, 65, 200, 1400, 3000};
            BigInt a = randomBigInt(random, sizes[random() % 9]);
            BigInt b = randomBigInt(random, sizes[random() % 9]);
            if (random() & 1)
                a = -a;
            if (random() & 1)
                b = -b;
            const QByteArray context = QByteArray("seed ") + QByteArray::number(qulonglong(seed))
                + " a=" + QByteArray::fromStdString(a.toString()) + " b=" + QByteArray::fromStdString(b.toString());
            QVERIFY2((a + b) - b == a, context);
            QVERIFY2(a * b == b * a, context);
            QVERIFY2((a - b) + b == a, context);
            if (!b.isZero()) {
                BigInt q;
                BigInt r;
                BigInt::divMod(a, b, &q, &r);
                QVERIFY2(q * b + r == a, context);
                QVERIFY2(compareMagnitude(r, b) < 0, context);
                QVERIFY2(r.isZero() || r.isNegative() == a.isNegative(), context);
                QVERIFY2((a * b) / b == a, context);
                BigInt::floorDivMod(a, b, &q, &r);
                QVERIFY2(q * b + r == a, context);
                QVERIFY2(r.isZero() || r.isNegative() == b.isNegative(), context);
            }
            const BigInt g = gcd(a, b);
            if (!g.isZero()) {
                QVERIFY2((a % g).isZero() && (b % g).isZero(), context);
                QVERIFY2(gcd(a / g, b / g).isOne(), context);
            }
            BigInt x;
            BigInt y;
            QVERIFY2(extendedGcd(a, b, &x, &y) == g, context);
            QVERIFY2(a * x + b * y == g, context);
            const std::size_t shift = random() % 100;
            QVERIFY2((a << shift) >> shift == a, context);
            QVERIFY2((a << shift) == a * BigInt::powerOfTwo(shift), context);
            BigInt floorShift;
            BigInt::floorDivMod(a, BigInt::powerOfTwo(shift), &floorShift, nullptr);
            QVERIFY2((a >> shift) == floorShift, context);
        }
    }
}

void TestAlgebra::bigIntStrings_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("canonical");
    QTest::newRow("zero") << "0" << "0";
    QTest::newRow("minus zero") << "-0" << "0";
    QTest::newRow("small") << "12345" << "12345";
    QTest::newRow("negative") << "-987654321987654321" << "-987654321987654321";
    QTest::newRow("leading zeros") << "000123" << "123";
    QTest::newRow("hex") << "0xFF" << "255";
    QTest::newRow("binary") << "0b1011" << "11";
    QTest::newRow("octal") << "0o777" << "511";
    QTest::newRow("2^128") << "340282366920938463463374607431768211456" << "340282366920938463463374607431768211456";
}

void TestAlgebra::bigIntStrings()
{
    QFETCH(QString, text);
    QFETCH(QString, canonical);
    BigInt value;
    QVERIFY(BigInt::fromString(text.toStdString(), &value));
    QCOMPARE(QString::fromStdString(value.toString()), canonical);
    BigInt invalid;
    QVERIFY(!BigInt::fromString("12a", &invalid));
    QVERIFY(!BigInt::fromString("", &invalid));
    QVERIFY(!BigInt::fromString("-", &invalid));
}

void TestAlgebra::bigIntRoots()
{
    std::mt19937_64 random(7);
    for (int i = 0; i < 300; ++i) {
        const BigInt n = randomBigInt(random, 1 + random() % 600);
        const unsigned k = 2 + unsigned(random() % 9);
        bool exact = false;
        const BigInt r = iroot(n, k, &exact);
        QVERIFY(pow(r, k) <= n);
        QVERIFY(pow(r + 1, k) > n);
        QCOMPARE(exact, pow(r, k) == n);
        const BigInt s = isqrt(n);
        QVERIFY(s * s <= n && (s + 1) * (s + 1) > n);
        const BigInt square = n * n;
        BigInt root;
        QVERIFY(square.isPerfectSquare(&root));
        QCOMPARE(root, n);
        if (!n.isZero())
            QVERIFY(!(square + 1).isPerfectSquare() || n.isZero());
    }
}

void TestAlgebra::bigRationalArithmetic()
{
    const BigRational half(1, 2);
    const BigRational third(1, 3);
    QCOMPARE(QString::fromStdString((half + third).toString()), QStringLiteral("5/6"));
    QCOMPARE(QString::fromStdString((half - third).toString()), QStringLiteral("1/6"));
    QCOMPARE(QString::fromStdString((half * third).toString()), QStringLiteral("1/6"));
    QCOMPARE(QString::fromStdString((half / third).toString()), QStringLiteral("3/2"));
    QCOMPARE(QString::fromStdString(BigRational(BigInt(6), BigInt(-4)).toString()), QStringLiteral("-3/2"));
    QCOMPARE(QString::fromStdString(pow(BigRational(-2, 3), -3).toString()), QStringLiteral("-27/8"));
    QCOMPARE(BigRational(BigInt(-7), BigInt(2)).floor(), BigInt(-4));
    QVERIFY(BigRational(1, 3) < BigRational(1, 2));
    QVERIFY_THROWS_EXCEPTION(std::domain_error, BigRational(0).inverse());
}

void TestAlgebra::montgomeryMatchesPlainPowers()
{
    std::mt19937_64 random(11);
    for (int i = 0; i < 200; ++i) {
        BigInt modulus = randomBigInt(random, 2 + random() % 700);
        if (modulus.isEven())
            modulus += 1;
        if (modulus < 3)
            continue;
        const BigInt base = randomBigInt(random, 1 + random() % 700);
        const BigInt exponent = randomBigInt(random, 1 + random() % 300);
        const MontgomeryRing ring(modulus);
        const BigInt fast = ring.fromForm(ring.power(ring.toForm(base), exponent));
        QCOMPARE(fast, powMod(base, exponent, modulus));
        // Halving undoes doubling.
        MontgomeryRing::Residue x = ring.toForm(base);
        MontgomeryRing::Residue doubled;
        ring.add(x, x, doubled);
        MontgomeryRing::Residue halved;
        ring.half(doubled, halved);
        QCOMPARE(ring.fromForm(halved), base.mod(modulus));
        if (modulus.fitsUInt64()) {
            const Montgomery64 ring64(modulus.magnitudeLow64());
            const std::uint64_t b = base.mod(modulus).magnitudeLow64();
            const std::uint64_t e = exponent.magnitudeLow64();
            QCOMPARE(BigInt(static_cast<unsigned long long>(ring64.fromForm(ring64.power(ring64.toForm(b), e)))),
                     powMod(BigInt(static_cast<unsigned long long>(b)), BigInt(static_cast<unsigned long long>(e)),
                            modulus));
        }
    }
}

void TestAlgebra::primality_data()
{
    QTest::addColumn<QString>("value");
    QTest::addColumn<bool>("prime");
    QTest::newRow("2") << "2" << true;
    QTest::newRow("3") << "3" << true;
    QTest::newRow("4") << "4" << false;
    QTest::newRow("Carmichael 561") << "561" << false;
    QTest::newRow("Carmichael 41041") << "41041" << false;
    // Strong pseudoprimes to the first bases.
    QTest::newRow("spsp(2,3,5,7)") << "3215031751" << false;
    QTest::newRow("spsp(2..41)") << "3317044064679887385961981" << false;
    QTest::newRow("spsp(2..37)") << "318665857834031151167461" << false;
    // Arnault's composite, a strong pseudoprime to every base below 307.
    QTest::newRow("Arnault") << "2887148238050771212671429597130393991977609459279722700926516024197432303799152733116328983144639225941977803110929349655578418949441740933805615113979999421542416933972905423711002751042080134966731755152859226962916775325475044445856101949404200039904432116776619949629539250452698719329070373564032273701278453899126120309244841494728976885406024976768122077071687938121709811322297802059565867" << false;
    QTest::newRow("2^61-1") << "2305843009213693951" << true;
    QTest::newRow("2^64-59") << "18446744073709551557" << true;
    QTest::newRow("2^64-1") << "18446744073709551615" << false;
    QTest::newRow("2^89-1") << "618970019642690137449562111" << true;
    QTest::newRow("2^127-1") << "170141183460469231731687303715884105727" << true;
    QTest::newRow("2^67-1") << "147573952589676412927" << false;
    QTest::newRow("10^30+57") << "1000000000000000000000000000057" << true;
    QTest::newRow("p^2") << "1000000014000000049" << false;
    QTest::newRow("perfect square") << "340282366920938463463374607431768211456" << false;
}

void TestAlgebra::primality()
{
    QFETCH(QString, value);
    QFETCH(bool, prime);
    const BigInt n = BigInt::fromString(value.toStdString());
    QCOMPARE(IntegerFactorizer::isProbablePrime(n), prime);
    WorkControl control = controlWithin(std::chrono::seconds(10));
    const PrimeCertainty certainty = IntegerFactorizer::primality(n, control);
    if (prime)
        QVERIFY(certainty != PrimeCertainty::Composite);
    else
        QCOMPARE(certainty, PrimeCertainty::Composite);
}

void TestAlgebra::primalityProofs()
{
    // Pocklington and Brillhart-Lehmer-Selfridge certificates.
    for (const char* text : {"170141183460469231731687303715884105727", "1000000000000000000000000000057",
                             "1267650600228229401496703205653", "5704689200685129054721"}) {
        WorkControl control = controlWithin(std::chrono::seconds(10));
        QCOMPARE(IntegerFactorizer::primality(BigInt::fromString(text), control), PrimeCertainty::Proven);
    }
}

void TestAlgebra::factorizeKnownValues_data()
{
    QTest::addColumn<QString>("value");
    QTest::addColumn<QString>("expected");
    QTest::newRow("12") << "12" << "2^2*3";
    QTest::newRow("360") << "360" << "2^3*3^2*5";
    QTest::newRow("1024") << "1024" << "2^10";
    QTest::newRow("97") << "97" << "97";
    QTest::newRow("-360") << "-360" << "-1*2^3*3^2*5";
    QTest::newRow("1") << "1" << "";
    QTest::newRow("-1") << "-1" << "-1";
    QTest::newRow("F5") << "4294967297" << "641*6700417";
    QTest::newRow("F6") << "18446744073709551617" << "274177*67280421310721";
    QTest::newRow("F7") << "340282366920938463463374607431768211457" << "59649589127497217*5704689200685129054721";
    QTest::newRow("2^64-1") << "18446744073709551615" << "3*5*17*257*641*65537*6700417";
    QTest::newRow("prime square") << "1000000014000000049" << "1000000007^2";
    QTest::newRow("prime power")
        << "109418989131512359209"
        << "3^42";
    QTest::newRow("power of a large prime")
        << "1000000000000000000000000000114000000000000000000000000003249"
        << "1000000000000000000000000000057^2";
    QTest::newRow("semiprime 64-bit") << "1000000016000000063" << "1000000007*1000000009";
    QTest::newRow("Carmichael") << "41041" << "7*11*13*41";
}

void TestAlgebra::factorizeKnownValues()
{
    QFETCH(QString, value);
    QFETCH(QString, expected);
    const BigInt n = BigInt::fromString(value.toStdString());
    WorkControl control = controlWithin(std::chrono::seconds(20));
    const IntegerFactorization result = IntegerFactorizer::factorize(n, control);
    QCOMPARE(factorText(result), expected);
    QVERIFY(result.isComplete());
    checkFactorization(n, result, qPrintable(value));
}

void TestAlgebra::factorizeRandomValues()
{
    for (std::uint64_t seed : Seeds) {
        std::mt19937_64 random(seed);
        for (int i = 0; i < 150; ++i) {
            BigInt n = randomBigInt(random, 2 + random() % 110);
            if (n.isZero())
                n = 1;
            if (random() & 1)
                n = -n;
            WorkControl control = controlWithin(std::chrono::seconds(20));
            const IntegerFactorization result = IntegerFactorizer::factorize(n, control);
            const QByteArray context = "seed " + QByteArray::number(qulonglong(seed)) + " n="
                + QByteArray::fromStdString(n.toString());
            QCOMPARE(result.sign, n.isNegative() ? -1 : 1);
            QVERIFY2(result.isComplete(), context);
            checkFactorization(n, result, context);
        }
    }
}

void TestAlgebra::factorizeConstructedValues()
{
    // Known prime powers, multiplied out and recovered.
    for (std::uint64_t seed : Seeds) {
        std::mt19937_64 random(seed * 101);
        for (int i = 0; i < 40; ++i) {
            std::map<BigInt, int> expected;
            BigInt n = 1;
            const int count = 1 + int(random() % 5);
            for (int k = 0; k < count; ++k) {
                BigInt p;
                do {
                    p = randomBigInt(random, 2 + random() % 40);
                } while (!independentlyPrime(p));
                const int exponent = 1 + int(random() % 4);
                expected[p] += exponent;
                n *= pow(p, unsigned(exponent));
            }
            WorkControl control = controlWithin(std::chrono::seconds(20));
            const IntegerFactorization result = IntegerFactorizer::factorize(n, control);
            const QByteArray context = "seed " + QByteArray::number(qulonglong(seed)) + " n="
                + QByteArray::fromStdString(n.toString());
            QVERIFY2(result.factors.size() == expected.size(), context);
            std::size_t index = 0;
            for (const auto& [prime, exponent] : expected) {
                QVERIFY2(result.factors[index].base == prime, context);
                QVERIFY2(result.factors[index].exponent == exponent, context);
                QVERIFY2(result.factors[index].certainty == PrimeCertainty::Proven, context);
                ++index;
            }
        }
    }
}

void TestAlgebra::factorizeStopsAtDeadline()
{
    // Two primes with 31 and 32 digits: far out of reach in no time.
    const BigInt p = BigInt::fromString("3769528717035544271286137622997");
    const BigInt q = BigInt::fromString("41863724374937236502989683789227");
    const BigInt n = p * q * 12;
    WorkControl control;
    control.setDeadline(WorkControl::Clock::now());
    const IntegerFactorization result = IntegerFactorizer::factorize(n, control);
    QCOMPARE(result.product(), n);
    QVERIFY(!result.isComplete());
    QCOMPARE(result.stopReason, StopReason::TimeLimit);
    // The unsplit part is never called prime.
    for (const PrimePower& power : result.factors) {
        if (power.base == p * q)
            QCOMPARE(power.certainty, PrimeCertainty::Composite);
    }
}

void TestAlgebra::factorizeCancels()
{
    const BigInt n = BigInt::fromString("3769528717035544271286137622997")
        * BigInt::fromString("41863724374937236502989683789227");
    std::atomic<bool> cancel{false};
    WorkControl control = controlWithin(std::chrono::seconds(60));
    control.setCancelFlag(&cancel);
    std::thread stopper([&cancel]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        cancel.store(true);
    });
    const auto start = std::chrono::steady_clock::now();
    bool cancelled = false;
    try {
        IntegerFactorizer::factorize(n, control);
    } catch (const WorkStopped& stopped) {
        cancelled = stopped.reason == StopReason::Cancelled;
    }
    stopper.join();
    QVERIFY(cancelled);
    // Cancellation is prompt.
    QVERIFY(std::chrono::steady_clock::now() - start < std::chrono::seconds(2));
}

void TestAlgebra::factoredFormText()
{
    using F = FactoredForm;
    QCOMPARE(F(F::Domain::Integer, {}, {{"2", 3, F::Status::Prime}, {"3", 2, F::Status::Prime}, {"5", 1, F::Status::Prime}})
                 .expression(),
             QStringLiteral("2^3*3^2*5"));
    QCOMPARE(F(F::Domain::Integer, QStringLiteral("-1"), {{"2", 1, F::Status::Prime}}).expression(),
             QStringLiteral("-1*2"));
    QCOMPARE(F(F::Domain::Integer, {}, {}).expression(), QStringLiteral("1"));
    QCOMPARE(F(F::Domain::Integer, QStringLiteral("-1"), {}).expression(), QStringLiteral("-1"));
    QCOMPARE(F(F::Domain::Rational, QStringLiteral("2"), {{"a-b", 2, F::Status::Irreducible}}).expression(),
             QStringLiteral("2*(a-b)^2"));
    QCOMPARE(F(F::Domain::Rational, QStringLiteral("-1"), {{"x-y", 1, F::Status::Irreducible}}).expression(),
             QStringLiteral("-(x-y)"));
    QCOMPARE(F(F::Domain::Complex, QStringLiteral("2+i"), {{"x", 1, F::Status::Irreducible}}).expression(),
             QStringLiteral("(2+i)*x"));
    QCOMPARE(F(F::Domain::Real, {}, {{"sqrt(2)", 2, F::Status::Irreducible}}).expression(),
             QStringLiteral("sqrt(2)^2"));
    const F partial(F::Domain::Integer, {}, {{"3", 1, F::Status::Prime}, {"221", 1, F::Status::Composite}});
    QVERIFY(!partial.isComplete());
    QCOMPARE(partial.basesWithStatus(F::Status::Composite), QStringList{QStringLiteral("221")});
}

void TestAlgebra::factoredFormSerialization()
{
    using F = FactoredForm;
    const F form(F::Domain::Integer, QStringLiteral("-1"),
                 {{"2", 3, F::Status::Prime}, {"1000000000000000000000000000057", 1, F::Status::ProbablePrime},
                  {"221", 1, F::Status::Composite}});
    const auto restored = F::deSerialize(form.serialize());
    QVERIFY(restored);
    QVERIFY(*restored == form);
    QCOMPARE(restored->expression(), form.expression());
    QJsonObject broken = form.serialize();
    broken[QStringLiteral("domain")] = QStringLiteral("gaussian");
    QVERIFY(!F::deSerialize(broken));
}

QTEST_GUILESS_MAIN(TestAlgebra)
#include "testalgebra.moc"
