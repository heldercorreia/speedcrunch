// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "math/zeta.h"

#include "core/mathdsl.h"
#include "core/unicodechars.h"
#include "math/cmath.h"
#include "math/exactinteger.h"

#include <QByteArray>

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace {

using Exact::Integer;

// Digits kept beyond the working precision while a value is computed.
constexpr int GuardDigits = 16;
// The series stop when their error bound falls below this many digits. It
// lies just past the working precision with the guard digits, so the bound
// is never what limits the result.
constexpr int TargetDigits = MATHPRECISION;
// Bernoulli numbers up to B(2 * BernoulliPairs). The tangent numbers that
// give them stay within MAXDIGITS, the limit of exact floatnum arithmetic.
constexpr int BernoulliPairs = 70;
// Limits the cost of one value to well under a second. Euler–Maclaurin
// summation needs about 0.9 |Im(s)| terms, so an imaginary part above
// about 10^5 is too expensive.
constexpr int MaxTerms = 100000;
// Above this real part, 2^(-s) is below the smallest number, so
// zeta(s) = eta(s) = 1 within the number range.
const char* const HugeRealPart = "1e10";

constexpr double DoublePi = 3.14159265358979323846;
constexpr double DoubleLn10 = 2.30258509299404568402;
constexpr double DoubleLn2 = 0.69314718055994530942;

struct Fraction {
    QString numerator;
    QString denominator;
};

struct Plan {
    int terms;
    int corrections;
};

bool isPrime(int n)
{
    if (n < 2)
        return false;
    for (int d = 2; d * d <= n; ++d) {
        if (n % d == 0)
            return false;
    }
    return true;
}

// B(2), B(4), ... B(2 * BernoulliPairs) as reduced fractions.
const std::vector<Fraction>& evenBernoulliNumbers()
{
    static const std::vector<Fraction> table = [] {
        // The tangent numbers T(k) need only integer arithmetic (Knuth and
        // Buckholtz, 1967). Then B(2k) = (-1)^(k-1) 2k T(k) / (4^k (4^k - 1)),
        // and the reduced denominator is the product of the primes p for
        // which p - 1 divides 2k (von Staudt and Clausen).
        const int n = BernoulliPairs;
        std::vector<Integer> tangent(n + 1);
        tangent[1] = 1;
        for (int k = 2; k <= n; ++k)
            tangent[k] = tangent[k - 1] * (k - 1);
        for (int k = 2; k <= n; ++k) {
            for (int j = k; j <= n; ++j)
                tangent[j] = tangent[j - 1] * (j - k) + tangent[j] * (j - k + 2);
        }

        std::vector<Fraction> result;
        result.reserve(n);
        Integer powerOfFour = 1;
        for (int k = 1; k <= n; ++k) {
            powerOfFour = powerOfFour * 4;
            Integer denominator = 1;
            for (int p = 2; p <= 2 * k + 1; ++p) {
                if ((2 * k) % (p - 1) == 0 && isPrime(p))
                    denominator = denominator * p;
            }
            Integer numerator = tangent[k] * (2 * k) * denominator / (powerOfFour * (powerOfFour - 1));
            if (k % 2 == 0)
                numerator = -numerator;
            Q_ASSERT(numerator.isValid());
            result.push_back({numerator.toString(), denominator.toString()});
        }
        return result;
    }();
    return table;
}

HNumber ratio(const QString& numerator, const QString& denominator)
{
    return HMath::fromIntegerRatio(numerator.toLatin1().constData(), denominator.toLatin1().constData());
}

// B(2k) for 1 <= k <= BernoulliPairs.
HNumber evenBernoulli(int k)
{
    const Fraction& b = evenBernoulliNumbers().at(k - 1);
    return ratio(b.numerator, b.denominator);
}

// An upper bound for ln |B(2k)|: |B(2k)| = 2 (2k)! zeta(2k) / (2 pi)^(2k)
// and zeta(2k) < 2.
double logBernoulliBound(int twoK)
{
    return std::log(4.0) + std::lgamma(twoK + 1.0) - twoK * std::log(2 * DoublePi);
}

double toDouble(const HNumber& x)
{
    return HMath::formatAllDigits(x).toDouble();
}

Error nanError(const CNumber& x)
{
    return x.error() == Success ? NoOperand : x.error();
}

// Rounds to the working precision, as the other functions do.
HNumber rounded(const HNumber& x)
{
    return x * HNumber(1);
}

CNumber rounded(const CNumber& x)
{
    return CNumber(rounded(x.real), rounded(x.imag));
}

// The phase is the angle of the point, which keeps its digits for a point
// close to the real axis. CMath::ln() takes the arc cosine there.
CNumber logarithm(const CNumber& z)
{
    return CNumber(HMath::ln(CMath::abs(z).real), HMath::arctan2(z.real, z.imag));
}

// n^(-s) for an integer n >= 1. A term below the number range is zero.
CNumber inversePower(int n, const CNumber& s)
{
    const HNumber logN = HMath::ln(HNumber(n));
    const HNumber magnitude = HMath::exp(-s.real * logN);
    if (magnitude.isNan())
        return magnitude.error() == Underflow ? CNumber(0) : CMath::nan(magnitude.error());
    if (s.imag.isZero())
        return CNumber(magnitude);
    const HNumber angle = -s.imag * logN;
    return CNumber(magnitude * HMath::cos(angle), magnitude * HMath::sin(angle));
}

// A product of two powers. Below the number range, it is zero: it is then
// far smaller than the leading terms it is added to.
CNumber product(const CNumber& a, const CNumber& b)
{
    if (a.isZero() || b.isZero())
        return CNumber(0);
    const CNumber result = a * b;
    if (result.isNan() && result.error() == Underflow)
        return CNumber(0);
    return result;
}

// Calls visit(k, k^(-s)) for 1 <= k <= n. The powers are completely
// multiplicative, so only the primes need a logarithm and an exponential.
// A composite k is p * (k / p) with p its smallest prime factor, and both
// factors are at most k / 2, so only those powers are kept.
template<typename Visit>
void forEachInversePower(int n, const CNumber& s, Visit visit)
{
    std::vector<int> smallestFactor(n + 1, 0);
    for (int p = 2; p <= n; ++p) {
        if (smallestFactor[p])
            continue;
        for (qint64 multiple = qint64(p) * p; multiple <= n; multiple += p) {
            if (!smallestFactor[multiple])
                smallestFactor[multiple] = p;
        }
    }
    std::vector<CNumber> kept(n / 2 + 1);
    for (int k = 1; k <= n; ++k) {
        const int p = smallestFactor[k];
        const CNumber power = k == 1 ? CNumber(1) : p == 0 ? inversePower(k, s) : product(kept[p], kept[k / p]);
        if (k <= n / 2)
            kept[k] = power;
        visit(k, power);
    }
}

// The Euler–Maclaurin remainder after M corrections is at most
// 4 |s (s+1) ... (s+2M-1)| / (2 pi)^(2M) * N^(1 - sigma - 2M) / (sigma + 2M - 1)
// (F. Johansson, Rigorous high-precision computation of the Hurwitz zeta
// function and its derivatives, 2015). Picks the fewest terms N, as each
// prime below N needs transcendental functions, while a correction costs
// a few multiplications.
std::optional<Plan> eulerMaclaurinPlan(double sigma, double t, double logTolerance)
{
    for (double n = 8; n <= MaxTerms; n = std::ceil(n * 1.25)) {
        const double logN = std::log(n);
        double logRising = 0;
        for (int m = 1; m <= BernoulliPairs; ++m) {
            // Add the integer offsets in one step: (1e-20 + 2) - 2 would be 0.
            logRising += std::log(std::hypot(sigma + (2 * m - 2), t))
                + std::log(std::hypot(sigma + (2 * m - 1), t));
            const double exponent = sigma + (2 * m - 1);
            if (exponent <= 0)
                continue;
            const double bound = std::log(4.0) + logRising - 2 * m * std::log(2 * DoublePi) - exponent * logN
                - std::log(exponent);
            if (bound <= logTolerance)
                return Plan{int(n), m};
        }
    }
    return std::nullopt;
}

// zeta(s) by Euler–Maclaurin summation, for Re(s) >= -1/2 and s != 1:
// zeta(s) = sum(n < N; n^-s) + N^(1-s)/(s-1) + N^-s/2
//           + sum(k = 1..M; B(2k)/(2k)! s (s+1) ... (s+2k-2) N^(1-s-2k)).
CNumber eulerMaclaurin(const CNumber& s)
{
    const double sigma = toDouble(s.real);
    const double t = toDouble(s.imag);
    // The error is measured against 2^-sigma, about zeta(s) - 1, so that
    // the digits of zeta(s) - 1 and of a small imaginary part are right.
    const double logTolerance = -(TargetDigits + 2) * DoubleLn10 - std::max(sigma, 0.0) * DoubleLn2;
    const auto plan = eulerMaclaurinPlan(sigma, t, logTolerance);
    if (!plan)
        return CMath::nan(TooExpensive);

    const int n = plan->terms;
    CNumber sum(0);
    CNumber last;
    forEachInversePower(n, s, [&](int k, const CNumber& power) {
        if (k < n)
            sum += power;
        else
            last = power;
    });

    const HNumber terms(n);
    const CNumber one(1);
    sum += last * (CNumber(terms) / (s - one) + CNumber(HNumber("0.5")));

    const HNumber squaredTerms = terms * terms;
    CNumber rising = s * last / terms; // s N^(-s-1)
    HNumber factorial(2);
    for (int k = 1; k <= plan->corrections; ++k) {
        if (k > 1) {
            rising = rising * (s + CNumber(2 * k - 3)) * (s + CNumber(2 * k - 2)) / squaredTerms;
            factorial *= HNumber((2 * k - 1) * (2 * k));
        }
        sum += rising * (evenBernoulli(k) / factorial);
    }
    return sum;
}

// sin(pi s / 2). The real part of s is reduced exactly modulo 4 first, so a
// result near a zero keeps its digits.
CNumber sinHalfPi(const CNumber& s)
{
    const HNumber nearest = HMath::round(s.real);
    const HNumber fraction = s.real - nearest;
    const HNumber quarter = nearest - HNumber(4) * HMath::floor(nearest / HNumber(4));
    const HNumber x = HMath::pi() * fraction / HNumber(2);
    const HNumber sinX = HMath::sin(x);
    const HNumber cosX = HMath::cos(x);
    HNumber sine;
    HNumber cosine;
    switch (quarter.toInt()) {
    case 0: sine = sinX; cosine = cosX; break;
    case 1: sine = cosX; cosine = -sinX; break;
    case 2: sine = -sinX; cosine = -cosX; break;
    default: sine = -cosX; cosine = sinX; break;
    }
    if (s.imag.isZero())
        return CNumber(sine);
    const HNumber u = HMath::pi() * s.imag / HNumber(2);
    return CNumber(sine * HMath::cosh(u), cosine * HMath::sinh(u));
}

// The Stirling series for ln(Gamma(w)) with Re(w) > 0 has the remainder
// |B(2M+2)| / ((2M+2)(2M+1) |w|^(2M+1)) / cos(arg(w)/2)^(2M+2) after M terms.
// Picks a shift K, so that the series runs for w = z + K.
std::optional<Plan> stirlingPlan(double x, double y, double logTolerance)
{
    for (int shift = 0; shift <= MaxTerms; shift += 8) {
        const double re = x + shift;
        const double modulus = std::hypot(re, y);
        const double logSecantSquared = std::log(2 * modulus / (modulus + re));
        for (int m = 1; 2 * m + 2 <= 2 * BernoulliPairs; ++m) {
            const double bound = logBernoulliBound(2 * m + 2) - std::log((2.0 * m + 2) * (2.0 * m + 1))
                - (2 * m + 1) * std::log(modulus) + (m + 1) * logSecantSquared;
            if (bound <= logTolerance)
                return Plan{shift, m};
        }
    }
    return std::nullopt;
}

// ln(Gamma(w)) for Re(w) > 0 by the Stirling series with the given terms.
CNumber stirlingSeries(const CNumber& w, int terms)
{
    const HNumber half("0.5");
    CNumber result = (w - CNumber(half)) * logarithm(w) - w
        + CNumber(half * HMath::ln(HNumber(2) * HMath::pi()));
    const CNumber inverse = CNumber(1) / w;
    const CNumber inverseSquared = inverse * inverse;
    CNumber power = inverse;
    for (int k = 1; k <= terms; ++k) {
        result += power * (evenBernoulli(k) / HNumber((2 * k) * (2 * k - 1)));
        power = power * inverseSquared;
    }
    return result;
}

CNumber zetaValue(const CNumber& s);

// zeta(s) = 2^s pi^(s-1) sin(pi s/2) Gamma(1-s) zeta(1-s), for Re(s) < -1/2.
CNumber zetaReflected(const CNumber& s)
{
    const CNumber one(1);
    const CNumber z = one - s;
    const CNumber zetaOfZ = zetaValue(z);
    if (zetaOfZ.isNan())
        return zetaOfZ;
    const CNumber factor = sinHalfPi(s) * zetaOfZ;
    const HNumber ln2 = HMath::ln(HNumber(2));
    const HNumber lnPi = HMath::ln(HMath::pi());

    if (s.imag.isZero()) {
        // Gamma(z) > 0 for z > 3/2.
        const HNumber logMagnitude = s.real * ln2 + (s.real - HNumber(1)) * lnPi + HMath::lnGamma(z.real);
        const HNumber magnitude = HMath::exp(logMagnitude);
        if (magnitude.isNan())
            return CMath::nan(magnitude.error());
        return CNumber(magnitude) * factor;
    }

    const double logTolerance = -(TargetDigits + 2) * DoubleLn10;
    const auto plan = stirlingPlan(toDouble(z.real), toDouble(z.imag), logTolerance);
    if (!plan)
        return CMath::nan(TooExpensive);
    // Gamma(z) = Gamma(z + K) / (z (z+1) ... (z+K-1)). The logarithm of the
    // product would need its branch, but its exponential does not.
    CNumber product(1);
    for (int j = 0; j < plan->terms; ++j)
        product = product * (z + CNumber(j));
    const CNumber logMagnitude = s * CNumber(ln2) + (s - one) * CNumber(lnPi)
        + stirlingSeries(z + CNumber(plan->terms), plan->corrections);
    return CMath::exp(logMagnitude) / product * factor;
}

CNumber zetaValue(const CNumber& s)
{
    if (s.real > HNumber(HugeRealPart))
        return CNumber(1);
    // Euler–Maclaurin summation also holds a little left of 0, where its
    // terms grow only slowly. Reflecting a tiny s would need 1 - s - 1,
    // which loses all its digits.
    if (s.real < HNumber("-0.5"))
        return zetaReflected(s);
    return eulerMaclaurin(s);
}

// 1 - 2^(1-s) = -expm1((1-s) ln 2). The imaginary part of the exponent is
// reduced modulo 2 pi first, so the factor keeps its digits near its zeros
// at s = 1 + 2 pi i k / ln 2.
CNumber etaFactor(const CNumber& s)
{
    const HNumber ln2 = HMath::ln(HNumber(2));
    const HNumber a = (HNumber(1) - s.real) * ln2;
    const HNumber expMinusOne = HMath::expMinusOne(a);
    if (s.imag.isZero())
        return CNumber(-expMinusOne);
    const HNumber twoPi = HNumber(2) * HMath::pi();
    HNumber b = -s.imag * ln2;
    b -= twoPi * HMath::round(b / twoPi);
    const HNumber halfSine = HMath::sin(b / HNumber(2));
    const HNumber re = expMinusOne * HMath::cos(b) - HNumber(2) * halfSine * halfSine;
    const HNumber im = (expMinusOne + HNumber(1)) * HMath::sin(b);
    return CNumber(-re, -im);
}

// eta(s) by the alternating series of Cohen, Rodriguez Villegas and Zagier
// (Algorithm 1 of Convergence acceleration of alternating series, 2000), which
// gives the weights of P. Borwein's algorithm without factorials. For
// Re(s) >= 1/2, the error is at most Gamma(sigma) / (d |Gamma(s)|), with
// d = cosh(n acosh(3)) >= (3 + sqrt(8))^n / 2, and
// Gamma(sigma) / |Gamma(s)| <= sqrt(cosh(pi t)) <= exp(pi |t| / 2).
CNumber etaAlternating(const CNumber& s)
{
    const double sigma = toDouble(s.real);
    const double t = toDouble(s.imag);
    const double logTolerance = -(TargetDigits + 2) * DoubleLn10 - sigma * DoubleLn2;
    const int n = int(std::ceil((DoublePi * std::abs(t) / 2 + std::log(2.0) - logTolerance)
                                / std::log(3 + std::sqrt(8.0))));

    const HNumber root = HNumber(3) + HMath::sqrt(HNumber(8));
    const HNumber power = HMath::raise(root, n);
    const HNumber d = (power + HNumber(1) / power) / HNumber(2);
    HNumber b(-1);
    HNumber c = -d;
    CNumber sum(0);
    // The term of index k holds (k+1)^(-s).
    forEachInversePower(n, s, [&](int k1, const CNumber& value) {
        const int k = k1 - 1;
        c = b - c;
        sum += value * c;
        b = b * HNumber(2 * (k + n)) * HNumber(k - n) / (HNumber(2 * k + 1) * HNumber(k + 1));
    });
    return sum / d;
}

CNumber etaValue(const CNumber& s)
{
    if (s.real > HNumber(HugeRealPart))
        return CNumber(1);
    const CNumber factor = etaFactor(s);
    // The alternating series is independent of zeta(s). Near s = 1 and the
    // other zeros of the factor, eta(s) is the product, which keeps the
    // digits of a small result.
    const bool nearFactorZero = CMath::abs(factor).real < HNumber("0.125");
    if (!nearFactorZero && s.real >= HNumber("0.5") && s.real <= HNumber(64)
        && HMath::abs(s.imag) <= HNumber(64)) {
        return etaAlternating(s);
    }
    const CNumber zeta = zetaValue(s);
    if (zeta.isNan())
        return zeta;
    return factor * zeta;
}

QString fractionText(const Integer& numerator, const Integer& denominator)
{
    if (denominator == 1)
        return numerator.toString();
    return numerator.toString() + MathDsl::DivOp + denominator.toString();
}

bool fitsResult(const Integer& numerator, const Integer& denominator)
{
    return numerator.isValid() && denominator.isValid()
        && numerator.digits() <= DECPRECISION && denominator.digits() <= DECPRECISION;
}

// p/q as a value and as an expression, which is left out for an integer and
// for a fraction with more digits than a result has.
Zeta::ExactValue rationalValue(Integer numerator, Integer denominator)
{
    const Integer divisor = gcd(numerator, denominator);
    numerator = numerator / divisor;
    denominator = denominator / divisor;
    Zeta::ExactValue result{ratio(numerator.toString(), denominator.toString()), QString()};
    if (denominator != 1 && fitsResult(numerator, denominator))
        result.expression = fractionText(numerator, denominator);
    return result;
}

// p/q pi^n as an expression, or an empty string.
QString piMultipleText(Integer numerator, Integer denominator, int exponent)
{
    const Integer divisor = gcd(numerator, denominator);
    numerator = numerator / divisor;
    denominator = denominator / divisor;
    if (!fitsResult(numerator, denominator))
        return QString();
    QString text = QString(UnicodeChars::Pi) + MathDsl::PowOp + QString::number(exponent);
    if (numerator != 1)
        text = numerator.toString() + MathDsl::MulOpAl1 + text;
    if (denominator != 1)
        text += MathDsl::DivOp + denominator.toString();
    return text;
}

Integer powerOfTwo(int exponent)
{
    Integer result = 1;
    for (int i = 0; i < exponent; ++i)
        result = result * 2;
    return result;
}

Integer factorial(int n)
{
    Integer result = 1;
    for (int i = 2; i <= n; ++i)
        result = result * i;
    return result;
}

// zeta(2k) = |B(2k)| 2^(2k-1) / (2k)! pi^(2k). Long coefficients have no
// expression; their digits would exceed a result long before the table ends.
constexpr int MaxExactEvenExpression = 64;

// zeta(2k) as p/q pi^(2k), with p and q not yet reduced.
void evenZetaCoefficient(int k, Integer* numerator, Integer* denominator)
{
    const Fraction& b = evenBernoulliNumbers().at(k - 1);
    *numerator = abs(Integer::fromDigits(b.numerator)) * powerOfTwo(2 * k - 1);
    *denominator = Integer::fromDigits(b.denominator) * factorial(2 * k);
}

HNumber evenZetaValue(int k)
{
    const HNumber b = HMath::abs(evenBernoulli(k));
    return b * HMath::raise(HNumber(2) * HMath::pi(), 2 * k) / (HNumber(2) * HMath::factorial(HNumber(2 * k)));
}

// zeta(-m) = (-1)^m B(m+1) / (m+1) for odd m, as -B(m+1) / (m+1) unreduced.
void negativeZetaFraction(int m, Integer* numerator, Integer* denominator)
{
    const Fraction& b = evenBernoulliNumbers().at((m + 1) / 2 - 1);
    *numerator = -Integer::fromDigits(b.numerator);
    *denominator = Integer::fromDigits(b.denominator) * (m + 1);
}

std::optional<int> tableInteger(const HNumber& s, int limit)
{
    if (!s.isInteger() || HMath::abs(s) > HNumber(limit))
        return std::nullopt;
    return s.toInt();
}

bool isEven(const HNumber& s)
{
    return (s / HNumber(2)).isInteger();
}

std::optional<Zeta::ExactValue> exactZetaValue(const HNumber& s)
{
    if (!s.isInteger() || s == HNumber(1))
        return std::nullopt;
    if (s.isZero())
        return Zeta::ExactValue{HNumber(-1) / HNumber(2), QStringLiteral("-1") + MathDsl::DivOp + QStringLiteral("2")};
    if (s.isNegative() && isEven(s))
        return Zeta::ExactValue{HNumber(0), QString()};
    const auto n = tableInteger(s, 2 * BernoulliPairs);
    if (!n)
        return std::nullopt;
    if (*n < 0) {
        Integer numerator;
        Integer denominator;
        negativeZetaFraction(-*n, &numerator, &denominator);
        return rationalValue(numerator, denominator);
    }
    if (*n % 2)
        return std::nullopt;
    const int k = *n / 2;
    Zeta::ExactValue result{evenZetaValue(k), QString()};
    if (*n <= MaxExactEvenExpression) {
        Integer numerator;
        Integer denominator;
        evenZetaCoefficient(k, &numerator, &denominator);
        result.expression = piMultipleText(numerator, denominator, *n);
    }
    return result;
}

std::optional<Zeta::ExactValue> exactEtaValue(const HNumber& s)
{
    if (!s.isInteger())
        return std::nullopt;
    if (s == HNumber(1))
        return Zeta::ExactValue{HMath::ln(HNumber(2)), QStringLiteral("ln(2)")};
    if (s.isZero())
        return Zeta::ExactValue{HNumber(1) / HNumber(2), QStringLiteral("1") + MathDsl::DivOp + QStringLiteral("2")};
    if (s.isNegative() && isEven(s))
        return Zeta::ExactValue{HNumber(0), QString()};
    const auto n = tableInteger(s, 2 * BernoulliPairs);
    if (!n)
        return std::nullopt;
    if (*n < 0) {
        // eta(-m) = (1 - 2^(m+1)) zeta(-m).
        const int m = -*n;
        Integer numerator;
        Integer denominator;
        negativeZetaFraction(m, &numerator, &denominator);
        return rationalValue(numerator * (Integer(1) - powerOfTwo(m + 1)), denominator);
    }
    if (*n % 2)
        return std::nullopt;
    // eta(2k) = (1 - 2^(1-2k)) zeta(2k).
    const int k = *n / 2;
    const HNumber factor = HNumber(1) - HNumber(1) / HMath::raise(HNumber(2), 2 * k - 1);
    Zeta::ExactValue result{factor * evenZetaValue(k), QString()};
    if (*n <= MaxExactEvenExpression) {
        Integer numerator;
        Integer denominator;
        evenZetaCoefficient(k, &numerator, &denominator);
        const Integer power = powerOfTwo(2 * k - 1);
        result.expression = piMultipleText(numerator * (power - 1), denominator * power, *n);
    }
    return result;
}

Zeta::ExactValue roundedValue(Zeta::ExactValue value)
{
    value.value = rounded(value.value);
    return value;
}

CNumber zetaOf(const CNumber& s)
{
    if (s.isNan())
        return CMath::nan(nanError(s));
    if (s.imag.isZero() && s.real == HNumber(1))
        return CMath::nan(ZeroDivide);
    CNumber result;
    {
        const HMath::ScopedExtraPrecision precision(GuardDigits);
        if (s.imag.isZero()) {
            if (const auto exact = exactZetaValue(s.real))
                result = CNumber(exact->value);
            else
                result = zetaValue(s);
        } else {
            result = zetaValue(s);
        }
    }
    return result.isNan() ? result : rounded(result);
}

CNumber etaOf(const CNumber& s)
{
    if (s.isNan())
        return CMath::nan(nanError(s));
    CNumber result;
    {
        const HMath::ScopedExtraPrecision precision(GuardDigits);
        if (s.imag.isZero()) {
            if (const auto exact = exactEtaValue(s.real))
                result = CNumber(exact->value);
            else
                result = etaValue(s);
        } else {
            result = etaValue(s);
        }
    }
    return result.isNan() ? result : rounded(result);
}

} // namespace

std::optional<Zeta::ExactValue> Zeta::exactZeta(const HNumber& s)
{
    std::optional<ExactValue> result;
    {
        const HMath::ScopedExtraPrecision precision(GuardDigits);
        result = exactZetaValue(s);
    }
    if (result)
        result = roundedValue(*result);
    return result;
}

std::optional<Zeta::ExactValue> Zeta::exactEta(const HNumber& s)
{
    std::optional<ExactValue> result;
    {
        const HMath::ScopedExtraPrecision precision(GuardDigits);
        result = exactEtaValue(s);
    }
    if (result)
        result = roundedValue(*result);
    return result;
}

int Zeta::maxBernoulliIndex()
{
    return 2 * BernoulliPairs;
}

bool Zeta::bernoulli(int n, QString* numerator, QString* denominator)
{
    if (n < 0 || n > maxBernoulliIndex())
        return false;
    if (n == 0 || n == 1 || n % 2) {
        *numerator = n == 0 ? QStringLiteral("1") : n == 1 ? QStringLiteral("-1") : QStringLiteral("0");
        *denominator = n == 1 ? QStringLiteral("2") : QStringLiteral("1");
        return true;
    }
    const Fraction& b = evenBernoulliNumbers().at(n / 2 - 1);
    *numerator = b.numerator;
    *denominator = b.denominator;
    return true;
}

HNumber HMath::zeta(const HNumber& s)
{
    return zetaOf(CNumber(s)).real;
}

HNumber HMath::eta(const HNumber& s)
{
    return etaOf(CNumber(s)).real;
}

CNumber CMath::zeta(const CNumber& s)
{
    return zetaOf(s);
}

CNumber CMath::eta(const CNumber& s)
{
    return etaOf(s);
}
