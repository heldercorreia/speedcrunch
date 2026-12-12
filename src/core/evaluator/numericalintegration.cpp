// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "core/evaluator/numericalintegration.h"
#include "math/floatnum/floatconfig.h"

#include <QVector>

#include <optional>

namespace {

constexpr int MaxEvaluations = 12000;
constexpr int MaxDepth = 18;

struct Node {
    HNumber point;
    HNumber weight;
};

struct Legendre {
    HNumber value;
    HNumber slope;
};

Legendre legendre(int order, const HNumber& x)
{
    HNumber previous = 1;
    HNumber current = x;
    for (int n = 2; n <= order; ++n) {
        const HNumber next = (HNumber(2 * n - 1) * x * current - HNumber(n - 1) * previous) / n;
        previous = current;
        current = next;
    }
    return {current, HNumber(order) * (previous - x * current) / (HNumber(1) - x * x)};
}

QVector<Node> gaussLegendre(int order)
{
    const HNumber rootTolerance = HMath::raise(HNumber(10), 6 - DECPRECISION);
    QVector<Node> nodes;
    for (int i = 1; i <= order / 2; ++i) {
        HNumber x = HMath::cos(HMath::pi() * HNumber(4 * i - 1) / (4 * order + 2));
        bool converged = false;
        for (int step = 0; step < 24; ++step) {
            const Legendre polynomial = legendre(order, x);
            const HNumber correction = polynomial.value / polynomial.slope;
            if (correction.isNan())
                return {};
            x -= correction;
            if (HMath::abs(correction) <= rootTolerance) {
                converged = true;
                break;
            }
        }
        if (!converged)
            return {};
        const HNumber slope = legendre(order, x).slope;
        nodes.append({x, HNumber(2) / ((HNumber(1) - x * x) * slope * slope)});
    }
    return nodes;
}

struct Estimate {
    HNumber value = 0;
    HNumber magnitude = 0;
};

struct Panel {
    HNumber lower;
    HNumber upper;
    Estimate estimate;
    int depth;
    // Only the first panels have a quick error estimate from the coarse rule.
    std::optional<HNumber> error;
};

// Double exponential (tanh-sinh) quadrature over [lower, upper]. With
// x = c + r*tanh(pi/2*sinh(t)), the transformed integrand falls doubly
// exponentially in t at both ends, so the trapezoidal rule in t converges
// exponentially even when the integrand has an infinite slope at an
// endpoint, as sqrt(1-x^2) at 1 or sqrt(x) at 0. There, bisection with a
// Gauss-Legendre rule gains only a factor of about 2^1.5 per level and runs
// out of depth long before the tolerance.
NumericalIntegration::Result tanhSinh(const HNumber& lower, const HNumber& upper,
                                      const HNumber& tolerance,
                                      const std::function<HNumber(const HNumber&)>& sample)
{
    using Result = NumericalIntegration::Result;
    constexpr int MaxLevels = 9;
    constexpr int MaxTanhSinhEvaluations = 12000;
    const HNumber halfPi = HMath::pi() / 2;
    const HNumber middle = lower + (upper - lower) / 2;
    const HNumber radius = (upper - lower) / 2;
    // Nodes with a smaller weight cannot change a bounded integrand's
    // integral, and an unbounded one shows up in the tail check below.
    const HNumber smallestWeight = HMath::raise(HNumber(10), -(DECPRECISION + 40));
    const HNumber firstStep("0.25");
    int evaluations = 0;

    struct Side {
        bool open = true;
        // |f| times the distance to the endpoint at the outermost node,
        // which estimates the part of the integral beyond it.
        HNumber tail = 0;
    };
    HNumber sum = 0;
    HNumber magnitude = 0;
    HNumber lastStep = firstStep;
    HNumber previous;
    bool havePrevious = false;

    const auto add = [&](const HNumber& weight, const HNumber& point, const HNumber& distance,
                         Side& side) -> std::optional<Result> {
        const HNumber value = sample(point);
        ++evaluations;
        if (value.isNan()) {
            return Result{value.error() == TooExpensive ? Result::LimitExceeded : Result::InvalidSample,
                          0, 0};
        }
        sum += weight * value;
        magnitude += weight * HMath::abs(value);
        side.tail = HMath::abs(value) * distance;
        return std::nullopt;
    };

    for (int level = 0; level < MaxLevels; ++level) {
        const HNumber step = level == 0 ? firstStep : lastStep / 2;
        Side right;
        Side left;
        if (level == 0) {
            const auto failed = add(halfPi, middle, HNumber(1), right);
            if (failed)
                return *failed;
        }
        // The first level visits every multiple of the step, later levels the
        // odd multiples that are new. Each level goes out to where the
        // weights vanish or the nodes reach the endpoints.
        for (HNumber t = step; ; t += level == 0 ? step : step * 2) {
            if (evaluations > MaxTanhSinhEvaluations)
                return {Result::LimitExceeded, 0, 0};
            const HNumber shrink = HMath::exp(-HNumber(2) * halfPi * HMath::sinh(t));
            // d = 1 - tanh(u) without cancellation, and the weight
            // pi/2*cosh(t)*(1 - tanh(u)^2) = pi/2*cosh(t)*d*(2 - d).
            const HNumber distance = HNumber(2) * shrink / (HNumber(1) + shrink);
            const HNumber weight = halfPi * HMath::cosh(t) * distance * (HNumber(2) - distance);
            const HNumber rightPoint = upper - radius * distance;
            const HNumber leftPoint = lower + radius * distance;
            right.open = right.open && rightPoint != upper;
            left.open = left.open && leftPoint != lower;
            if (shrink.isNan() || weight.isNan() || weight < smallestWeight
                || (!right.open && !left.open)) {
                break;
            }
            if (right.open) {
                if (const auto failed = add(weight, rightPoint, distance, right))
                    return *failed;
            }
            if (left.open) {
                if (const auto failed = add(weight, leftPoint, distance, left))
                    return *failed;
            }
        }
        lastStep = step;
        const HNumber estimate = radius * step * sum;
        const HNumber errorBudget = tolerance * radius * step * magnitude;
        // The part beyond the outermost nodes must be negligible. Its
        // estimate is small for a bounded integrand and rejects one that
        // grows too fast at an endpoint.
        const HNumber tail = radius * (right.tail + left.tail);
        if (estimate.isNan() || errorBudget.isNan())
            return {Result::LimitExceeded, 0, 0};
        if (havePrevious && level >= 2) {
            const HNumber error = HMath::abs(estimate - previous) + tail;
            if (error <= errorBudget)
                return {Result::Converged, estimate, error};
        }
        previous = estimate;
        havePrevious = true;
    }
    return {Result::LimitExceeded, 0, 0};
}

}

NumericalIntegration::Result NumericalIntegration::integrate(
    const HNumber& lower, const HNumber& upper, const HNumber& tolerance, int initialPanels,
    const std::function<HNumber(const HNumber&)>& sample)
{
    const Result result = gaussLegendreIntegrate(lower, upper, tolerance, initialPanels, sample);
    if (result.status != Result::LimitExceeded)
        return result;
    // The panels split the interval where the integrand oscillates. Each one
    // gets its share of the error budget.
    Result total{Result::Converged, 0, 0};
    const HNumber width = (upper - lower) / initialPanels;
    for (int i = 0; i < initialPanels; ++i) {
        const HNumber left = lower + HNumber(i) * width;
        const HNumber right = i + 1 == initialPanels ? upper : lower + HNumber(i + 1) * width;
        const Result part = tanhSinh(left, right, tolerance, sample);
        if (part.status != Result::Converged)
            return part.status == Result::InvalidSample ? part : result;
        total.value += part.value;
        total.error += part.error;
    }
    return total;
}

NumericalIntegration::Result NumericalIntegration::gaussLegendreIntegrate(
    const HNumber& lower, const HNumber& upper, const HNumber& tolerance, int initialPanels,
    const std::function<HNumber(const HNumber&)>& sample)
{
    static const QVector<Node> coarse = gaussLegendre(16);
    static const QVector<Node> fine = gaussLegendre(32);
    if (coarse.isEmpty() || fine.isEmpty())
        return {Result::LimitExceeded, 0, 0};

    int evaluations = 0;
    auto estimate = [&](const HNumber& left, const HNumber& right, const QVector<Node>& nodes) {
        Estimate result;
        const HNumber halfWidth = (right - left) / 2;
        const HNumber middle = left + halfWidth;
        if (evaluations + 2 * nodes.size() > MaxEvaluations)
            return Estimate{HMath::nan(TooExpensive), 0};
        for (const Node& node : nodes) {
            const HNumber offset = halfWidth * node.point;
            const HNumber a = sample(middle - offset);
            const HNumber b = sample(middle + offset);
            evaluations += 2;
            if (a.isNan() || b.isNan())
                return Estimate{a.isNan() ? a : b, 0};
            result.value += node.weight * (a + b);
            result.magnitude += node.weight * (HMath::abs(a) + HMath::abs(b));
        }
        return Estimate{result.value * halfWidth, result.magnitude * halfWidth};
    };
    const auto failure = [](const HNumber& value) {
        return Result{value.error() == TooExpensive ? Result::LimitExceeded : Result::InvalidSample, 0, 0};
    };

    const HNumber width = upper - lower;
    const HNumber panelWidth = width / initialPanels;
    QVector<Panel> pending;
    HNumber magnitude = 0;
    HNumber left = lower;
    for (int i = 0; i < initialPanels; ++i) {
        const HNumber right = i + 1 == initialPanels ? upper : lower + HNumber(i + 1) * panelWidth;
        Panel panel{left, right, estimate(left, right, fine), 0, std::nullopt};
        if (!panel.estimate.value.isNan())
            panel.error = HNumber(4) * HMath::abs(panel.estimate.value - estimate(left, right, coarse).value);
        magnitude += panel.estimate.magnitude;
        pending.append(panel);
        left = right;
    }

    if (magnitude.isZero()) {
        for (const Panel& current : pending) {
            if (current.estimate.value.isNan() && current.estimate.value.error() != TooExpensive)
                return {Result::InvalidSample, 0, 0};
        }
        return {Result::LimitExceeded, 0, 0};
    }
    const HNumber errorBudget = tolerance * magnitude;
    HNumber total = 0;
    HNumber totalError = 0;
    auto accept = [&](const Panel& panel, const HNumber& value, const HNumber& error) {
        if (error > errorBudget * (panel.upper - panel.lower) / width)
            return false;
        total += value;
        totalError += error;
        return true;
    };
    while (!pending.isEmpty()) {
        const Panel current = pending.takeLast();
        if (current.estimate.value.isNan())
            return failure(current.estimate.value);
        if (current.error) {
            if (current.error->isNan())
                return failure(*current.error);
            if (accept(current, current.estimate.value, *current.error))
                continue;
        }

        const HNumber middle = current.lower + (current.upper - current.lower) / 2;
        if (current.depth >= MaxDepth || middle == current.lower || middle == current.upper)
            return {Result::LimitExceeded, 0, 0};
        const Panel first{current.lower, middle, estimate(current.lower, middle, fine), current.depth + 1, std::nullopt};
        if (first.estimate.value.isNan())
            return failure(first.estimate.value);
        const Panel second{middle, current.upper, estimate(middle, current.upper, fine), current.depth + 1, std::nullopt};
        if (second.estimate.value.isNan())
            return failure(second.estimate.value);

        // The coarse rule makes the error look much larger than it is. The halves
        // are far more accurate than the whole panel, so the difference between
        // the two is a closer bound for the error of the halves.
        const HNumber refined = first.estimate.value + second.estimate.value;
        const HNumber error = HMath::abs(refined - current.estimate.value);
        if (error.isNan())
            return failure(error);
        if (accept(current, refined, error))
            continue;
        pending.append(first);
        pending.append(second);
    }

    if (total.isNan() || totalError.isNan() || totalError > errorBudget)
        return {Result::LimitExceeded, 0, 0};
    return {Result::Converged, total, totalError};
}
