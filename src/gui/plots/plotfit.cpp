// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/plots/plotfit.h"

#include "core/evaluator/evaluator.h"
#include "base/mathdsl.h"
#include "gui/plots/parametricplotsampler.h"
#include "gui/plots/plotequation.h"
#include "gui/plots/plotlogicsampler.h"
#include "gui/plots/plotpolar.h"
#include "gui/plots/plotsampler.h"
#include "math/hmath.h"

#include <QHash>
#include <QScopedValueRollback>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

namespace {

constexpr double infinity = std::numeric_limits<double>::infinity();
constexpr double undefined = std::numeric_limits<double>::quiet_NaN();
constexpr double padding = 0.05;
constexpr int functionIntervals = 192;
constexpr double searchPixels = 128;
constexpr double searchCell = 3;
constexpr qsizetype maxComparisons = 12;
constexpr qsizetype maxCurveSamples = 2600;
// A parametric curve first samples its interval of t on this grid to find
// the typical size of each coordinate.
constexpr int curvePilotIntervals = 256;
constexpr qsizetype maxPlaneSamples = 2200;
constexpr qsizetype maxTurningPoints = 8;
constexpr int turningPointSteps = 12;
// Count operand evaluations as well as samples. Cache hits count too, so
// the same fit visits the same points with or without a warm render cache.
constexpr qsizetype maxEvaluations = 72000;
constexpr qsizetype maxRowEvaluations = 24000;
constexpr int sampleDeadlineMs = 12 * PlotSampler::timeScale;
// A polar region is first searched along this many rays from the origin, or
// fewer if each one takes many evaluations, and along fewer still where no
// ray differs from another.
constexpr qsizetype maxRays = 4096;
constexpr qsizetype minRays = 512;
constexpr qsizetype circularRays = 64;
// The last ray lies just before the first one.
constexpr double lastRay = 1 - 0x1p-30;
// Where the search between rays narrows down on the edges of sectors, to find
// sectors that lie between two rays.
constexpr int maxWedgeDepth = 40;
// The farthest points to the right, left, top and bottom, and from the
// origin, each start from a few of the best rays.
constexpr int rayGoals = 5;
constexpr qsizetype maxRayPeaks = 4;
// Conditions that single rays cannot answer are searched over all bearings,
// for radii of up to this power of two either way, and then up to the
// farthest one found.
constexpr double polarOctaves = 10;
constexpr double polarBearingPixels = 768;
constexpr double polarRadiusPixels = 192;
constexpr double polarMargin = 1.1;
constexpr qsizetype maxPolarSamples = 8000;

struct Extent {
    double low = infinity;
    double high = -infinity;

    bool found() const { return low <= high; }
    double span() const { return high - low; }

    void add(double value)
    {
        if (std::isfinite(value)) {
            low = std::min(low, value);
            high = std::max(high, value);
        }
    }

    void unite(const Extent& other)
    {
        if (other.found()) {
            add(other.low);
            add(other.high);
        }
    }

    Extent within(double minimum, double maximum) const
    {
        return {std::max(low, minimum), std::min(high, maximum)};
    }
};

struct Bounds {
    Extent x;
    Extent y;
    bool found() const { return x.found() && y.found(); }
};

Extent padded(Extent extent, PlotScale scale, double currentSpan)
{
    const auto& limits = PlotAxis::limits(scale);
    extent = extent.within(limits.lowest, limits.highest);
    if (!extent.found())
        return {};
    double margin = padding * extent.span();
    if (extent.span() == 0)
        margin = std::min(scale == PlotScale::Linear ? 0.5 : 0.1, currentSpan / 2);
    return {extent.low - margin, extent.high + margin};
}

void fitAxis(const Extent& extent, const Extent& kept, PlotScale scale, double& low, double& high)
{
    Extent result = padded(extent, scale, high - low);
    result.unite(kept);
    if (!result.found())
        return;
    const auto& limits = PlotAxis::limits(scale);
    result = result.within(limits.lowest, limits.highest);
    if (result.span() > limits.maximumSpan && scale == PlotScale::Log10) {
        const double usablePadding = padding * limits.maximumSpan;
        double highEnd = std::max(extent.high + usablePadding, kept.high);
        if (kept.found() && kept.span() <= limits.maximumSpan) {
            // Keep the requested span on this axis, expanding toward the
            // bounds only as far as the span limit allows.
            highEnd = std::min(highEnd, std::max(kept.high, kept.low + limits.maximumSpan));
        }
        // When the bounds cover too many decades, keep the upper end in
        // view. Centering in a gap could miss every detected point.
        result.high = std::clamp(highEnd, limits.lowest + limits.maximumSpan, limits.highest);
        result.low = result.high - limits.maximumSpan;
    }
    low = result.low;
    high = result.high;
    PlotAxis::constrain(limits, low, high);
}

double fullTurn(char angle)
{
    switch (angle) {
    case 'd': return 360;
    case 'g': return 400;
    case 't':
    case 'v': return 1;
    default: return 2 * std::acos(-1.0);
    }
}

bool isX(const Token& token)
{
    return (token.isIdentifier() || token.isExplicitVariable()) && token.text() == QLatin1String("x");
}

// Recognize a single built-in call with an affine argument of the form
// x, a*x or x/a, with an optional sign and constant offset. Other syntax
// goes through numerical sampling. No period is inferred from samples.
struct AffineCall {
    QString name;
    double slope;
    double offset;
};

std::optional<AffineCall> affineCall(const Tokens& tokens)
{
    if (tokens.size() < 4 || !tokens.first().isIdentifier()
        || tokens.at(1).asOperator() != Token::AssociationStart
        || tokens.last().asOperator() != Token::AssociationEnd) {
        return std::nullopt;
    }
    const auto end = tokens.cend() - 1;
    auto it = tokens.cbegin() + 2;
    double slope = 1;
    if (it->asOperator() == Token::Addition || it->asOperator() == Token::Subtraction) {
        if (it->asOperator() == Token::Subtraction)
            slope = -1;
        ++it;
    }
    if (it == end)
        return std::nullopt;
    if (it->isNumber()) {
        slope *= PlotSampler::valueOf(it++->asNumber());
        if (it != end && it->asOperator() == Token::Multiplication)
            ++it;
        if (it == end || !isX(*it++))
            return std::nullopt;
    } else if (isX(*it++)) {
        if (end - it >= 2 && (it->asOperator() == Token::Multiplication || it->asOperator() == Token::Division)
            && (it + 1)->isNumber()) {
            const double factor = PlotSampler::valueOf((it + 1)->asNumber());
            slope = it->asOperator() == Token::Division ? slope / factor : slope * factor;
            it += 2;
        }
    } else {
        return std::nullopt;
    }
    double offset = 0;
    if (end - it == 2 && (it + 1)->isNumber()) {
        if (it->asOperator() != Token::Addition && it->asOperator() != Token::Subtraction)
            return std::nullopt;
        offset = PlotSampler::valueOf((it + 1)->asNumber());
        if (it->asOperator() == Token::Subtraction)
            offset = -offset;
        it += 2;
    }
    if (it != end || slope == 0 || !std::isfinite(slope) || !std::isfinite(offset))
        return std::nullopt;
    return AffineCall{tokens.first().text(), slope, offset};
}

Extent periodicWindow(double period, PlotScale scale)
{
    const auto& limits = PlotAxis::limits(scale);
    const auto window = [&](double count) -> Extent {
        const double first = scale == PlotScale::Linear ? -count * period / 2 : period;
        const double last = first + count * period;
        const Extent extent{PlotAxis::forward(scale, first), PlotAxis::forward(scale, last)};
        // The view can show more periods than a window below its minimum span.
        const auto error = PlotAxis::checkTransformedBounds(limits, extent.low, extent.high);
        if (error == PlotAxis::BoundsError::None
            || (error == PlotAxis::BoundsError::TooNarrow
                && extent.span() >= PlotAxis::samplingSpan(limits, extent.low, extent.high))) {
            return extent;
        }
        return {};
    };
    const Extent two = window(2);
    return two.found() ? two : window(1);
}

void appendGrid(QVector<double>& points, const Extent& extent, int intervals)
{
    for (int i = 0; i < intervals; ++i)
        points.append(std::fma(extent.span(), double(i) / intervals, extent.low));
    points.append(extent.high);
}

// Start with a useful Y scale for the adaptive sampler. The quantiles only
// set its scale and identify candidates near a discontinuity. They do not
// clip the bounds of continuous curves.
Extent typicalY(QVector<double> values, PlotScale scale)
{
    if (values.isEmpty())
        return {-1, 1};
    std::sort(values.begin(), values.end());
    const qsizetype last = values.size() - 1;
    const double low = values.at(last / 5);
    const double high = values.at(last * 4 / 5);
    const auto& limits = PlotAxis::limits(scale);
    const double span = std::max(high - low, PlotAxis::samplingSpan(limits, low, high));
    return {low - std::min(low - limits.lowest, 2 * span), high + std::min(limits.highest - high, 2 * span)};
}

// Trim a tail only next to a break and only if it grows faster toward the
// break. A large value on a flat step or a turning point is kept. Look a few
// grid steps away so a pole does not dominate even when one side leaves the
// provisional view early in the adaptive pass.
void markDivergingTail(const QVector<QPointF>& samples, qsizetype start, int direction, double step,
                       const Extent& typical, QVector<bool>& excluded)
{
    if (start < 0 || start >= samples.size())
        return;
    const QPointF near = samples.at(start);
    if (!std::isfinite(near.y()) || (near.y() >= typical.low && near.y() <= typical.high))
        return;

    QPointF middle;
    bool hasMiddle = false;
    const double sign = near.y() > typical.high ? 1 : -1;
    double previous = near.y();
    for (qsizetype i = start + direction; i >= 0 && i < samples.size(); i += direction) {
        const QPointF point = samples.at(i);
        const double distance = std::abs(point.x() - near.x());
        if (!std::isfinite(point.y()) || sign * (previous - point.y()) < 0)
            return;
        previous = point.y();
        if (!hasMiddle && distance >= step / 2) {
            middle = point;
            hasMiddle = true;
        } else if (hasMiddle && distance >= 1.5 * step) {
            const double inner = sign * (near.y() - middle.y());
            const double outer = sign * (middle.y() - point.y());
            if (!(inner > 0 && inner >= outer && outer > 0))
                return;
            for (qsizetype j = start; j != i && std::abs(samples.at(j).x() - near.x()) <= 3 * step;
                 j += direction) {
                const double y = samples.at(j).y();
                if (y >= typical.low && y <= typical.high)
                    break;
                excluded[j] = true;
            }
            return;
        }
    }
}

struct PlaneResult {
    PlotRange search;
    Bounds bounds;
    Bounds closed;
    bool openX = false;
    bool openY = false;
    bool complete = false;
};

// A ray from the origin, at a share of a full turn.
struct Ray {
    double turn;
    PlotChain::Reach reach;
};

// How far a ray reaches to the right, left, top or bottom, or from the origin.
double rayGoal(const Ray& ray, int goal)
{
    if (!ray.reach.holds)
        return -infinity;
    if (goal == rayGoals - 1)
        return ray.reach.farthest;
    const auto [cosine, sine] = PlotPolar::cosSin(ray.turn, AngleMode::Turn);
    const double along = goal == 0 ? cosine : goal == 1 ? -cosine : goal == 2 ? sine : -sine;
    return along * (along > 0 ? ray.reach.farthest : ray.reach.nearest);
}

struct TurningPoint {
    qsizetype index;
    double sign;
    double change;
};

// A turning point of one coordinate of a parametric curve, 0 for x and 1
// for y.
struct CurveTurningPoint {
    int axis;
    qsizetype index;
    double sign;
    double change;
};

struct TurningPointSearch {
    double low;
    double high;
    double best;
    std::optional<double> leftValue;
    double earlyGrowth = 0;
    double laterGrowth = 0;
    int step = 0;
};

void trimPole(const QVector<QPointF>& samples, qsizetype index, int direction, double sign, double threshold,
              QVector<bool>& excluded)
{
    double previous = infinity;
    for (qsizetype i = index; i >= 0 && i < samples.size(); i += direction) {
        const double current = sign * samples.at(i).y();
        if (!std::isfinite(current) || current <= threshold || current > previous)
            break;
        excluded[i] = true;
        previous = current;
    }
}

bool reachesEdge(const Extent& extent, double low, double high)
{
    const double margin = (high - low) / searchPixels;
    return extent.span() > margin && (extent.low <= low + margin || extent.high >= high - margin);
}

bool encloses(const PlotRange& view, const Bounds& bounds)
{
    return bounds.found() && view.xMin <= bounds.x.low && view.xMax >= bounds.x.high
        && view.yMin <= bounds.y.low && view.yMax >= bounds.y.high;
}

PlotRange searchRange(const PlotScales& scales, double linear, double logarithmic)
{
    const double x = scales.x == PlotScale::Linear ? linear : logarithmic;
    const double y = scales.y == PlotScale::Linear ? linear : logarithmic;
    return {-x, x, -y, y};
}

}

struct PlotFit::State {
    enum class Phase {
        Done, Constant, Domain, Pilot, Curve, Extrema, Plane, Restriction, CurvePilot, CurveSample, CurveExtrema, Rays, Wedges,
        RayExtrema, PolarPlane
    };

    State(const PlotRange& view, const PlotScales& scales, char angle, const Evaluator& source,
          const QStringList& functions, qsizetype rowCount)
        : view(view), scales(scales), angle(angle), evaluator(functions), chain(functions), plotFunctions(functions),
          rowBudget(std::min(maxRowEvaluations, maxEvaluations / std::max(qsizetype(1), rowCount))),
          parametricCurve(functions)
    {
        evaluator.copyGlobalSymbolContextFrom(source);
        globalSymbols = evaluator.symbolContext();
        evaluator.setVariable(QStringLiteral("x"), Quantity(0), Variable::BuiltIn);
    }

    void start(const QString& text, bool legacyPolarGlobals, std::shared_ptr<const PlotRestriction::Result> restriction);
    bool step(const Cache& cache);
    std::optional<double> functionAt(double x, const Cache& cache);
    void startPilot();
    void startCurve();
    void startExtrema();
    void refineExtremum(const Cache& cache);
    void finishCurve();
    void addFunctionBounds(const Bounds& bounds);
    void startPlane();
    void finishPlane();
    void combinePlane();
    std::optional<ImplicitPlotSampler::Comparisons> relationAt(double x, double y, bool sizes, const Cache& cache);
    void startParametric();
    void startCurvePilot();
    std::optional<QPointF> curveAt(double t, const Cache& cache);
    void startCurveSample();
    void startCurveExtrema();
    void refineCurveTurn(const Cache& cache);
    void finishCurveFit();
    void startPolar();
    // Samples a ray and adds its reach to the bounds. Returns nothing, and
    // goes on with the search of the plane, where it cannot or where the
    // region has no bounds.
    std::optional<Ray> rayAt(double turn);
    void startWedges();
    void startRayExtrema();
    void refineRay();
    void finishPolar();
    void startPolarPlane();
    std::optional<ImplicitPlotSampler::Comparisons> polarRelationAt(double turn, double radius, bool sizes);
    void finishPolarPlane();
    void addPolarPoint(double turn, double radius);

    PlotRange view;
    PlotScales scales;
    char angle;
    Evaluator evaluator;
    SymbolContext globalSymbols;
    PlotChain chain;
    QStringList plotFunctions;
    const qsizetype rowBudget;
    qsizetype remaining = 0;
    Phase phase = Phase::Done;
    Bounds combined;
    Bounds kept;

    PlotSampler curve;
    QHash<double, double> functionValues;
    QVector<double> probes;
    qsizetype probeIndex = 0;
    Extent xWindow;
    Extent typical;
    bool fitX = false;
    bool completePeriods = false;
    bool unitAmplitude = false;
    bool periodicPoles = false;
    QVector<bool> excluded;
    QVector<TurningPoint> extrema;
    QVector<double> refinedValues;
    std::optional<TurningPointSearch> extremum;

    PlotEquation equation;
    ImplicitPlotSampler plane;
    PlotLogicSampler logic;
    QVector<PlotRange> searches;
    qsizetype searchIndex = 0;
    qsizetype planeRemaining = 0;
    QVector<PlaneResult> planeResults;
    std::optional<PlaneResult> refinement;
    QVector<ImplicitPlotSampler::Scale> comparisonScales;
    bool refinePlane = false;
    bool useLogic = false;
    bool invalid = false;

    // A parametric curve: its points by t, transformed, NaN where it has
    // none the axes can show, and each coordinate as a series in t, with a
    // NaN between parts that the curve does not join.
    PlotParametricCurve parametricCurve;
    PlotParametric::Domain curveDomain;
    std::shared_ptr<const PlotRestriction::Result> restriction;
    std::unique_ptr<PlotRestriction> restrictionSearch;
    ParametricPlotSampler curveSampler;
    QHash<double, QPointF> curvePoints;
    std::array<Extent, 2> curveTypical;
    std::array<QVector<QPointF>, 2> curveSeries;
    std::array<QVector<bool>, 2> curveExcluded;
    std::array<QVector<double>, 2> curveRefined;
    QVector<CurveTurningPoint> curveTurns;
    double curveStep = 0;

    // A polar region: the rays sampled so far in order, the pairs of them
    // that have the edge of a sector between them, and the peaks to refine.
    struct Wedge {
        Ray first;
        Ray last;
        int depth;
    };
    struct RayPeak {
        int goal;
        double low;
        double high;
        double value;
    };
    PlotLogic reachLogic;
    QVector<Ray> rays;
    qsizetype rayCount = 0;
    qsizetype polarRemaining = 0;
    QVector<Wedge> wedges;
    int wedgeDepth = 0;
    QVector<RayPeak> rayPeaks;
    double typicalReach = 0;
    Bounds polarBounds;
    // The farthest radius found over all bearings, or zero before.
    double polarFarthest = 0;
    bool polarFine = false;
    bool uncertain = false;
};

void PlotFit::State::start(const QString& text, bool legacyPolarGlobals,
                           std::shared_ptr<const PlotRestriction::Result> cachedRestriction)
{
    phase = Phase::Done;
    restriction = std::move(cachedRestriction);
    restrictionSearch.reset();
    if (rowBudget == 0)
        return;
    equation = PlotEquation::parse(text, evaluator, legacyPolarGlobals);
    if (equation.error != PlotEquation::Error::None)
        return;
    remaining = rowBudget;
    invalid = false;
    if (equation.curve()) {
        startParametric();
        return;
    }
    if (equation.implicit()) {
        if (equation.comparisons.isEmpty() || equation.comparisons.size() > maxComparisons)
            return;
        {
            const QScopedValueRollback restore(evaluator.symbolContext());
            if (equation.polarRegion())
                evaluator.symbolContext() = globalSymbols;
            chain.setUp(equation, evaluator, angle);
        }
        useLogic = equation.hasLogic() || !equation.inequality();
        searches = {view};
        for (const PlotRange& search : {searchRange(scales, 4, 2), searchRange(scales, 24, 8),
                                        searchRange(scales, 100, 100)}) {
            if (!searches.contains(search))
                searches.append(search);
        }
        searchIndex = 0;
        planeResults.clear();
        refinement.reset();
        refinePlane = false;
        if (equation.polarRegion() && scales.linear())
            startPolar();
        else
            startPlane();
        return;
    }

    const QString expression = evaluator.autoFix(equation.function, Evaluator::ImplicitFunctionArgument::Disabled);
    const Tokens tokens = evaluator.scan(expression.section(MathDsl::CommentSep, 0, 0));
    evaluator.setExpression(expression);
    functionValues.clear();
    xWindow = {view.xMin, view.xMax};
    fitX = false;
    completePeriods = false;
    unitAmplitude = false;
    periodicPoles = false;
    if (std::none_of(tokens.cbegin(), tokens.cend(), isX)) {
        phase = Phase::Constant;
        return;
    }
    if (const auto call = affineCall(tokens)) {
        const QString& name = call->name;
        const bool halfTurn = name == QLatin1String("tan") || name == QLatin1String("cot");
        const bool full = name == QLatin1String("sin") || name == QLatin1String("cos");
        periodicPoles = halfTurn || name == QLatin1String("sec") || name == QLatin1String("csc");
        if (full || periodicPoles) {
            const double period = fullTurn(angle) / (std::abs(call->slope) * (halfTurn ? 2 : 1));
            if (const Extent periodic = periodicWindow(period, scales.x); periodic.found()) {
                xWindow = periodic;
                fitX = true;
                completePeriods = true;
                unitAmplitude = full;
            }
        } else if (name == QLatin1String("arcsin") || name == QLatin1String("arccos")) {
            const double a = (-1 - call->offset) / call->slope;
            const double b = (1 - call->offset) / call->slope;
            const auto& limits = PlotAxis::limits(scales.x);
            const Extent domain = Extent{std::min(a, b), std::max(a, b)}.within(limits.lowestCoordinate,
                                                                             limits.highestCoordinate);
            if (domain.span() > 0) {
                const double high = PlotAxis::forward(scales.x, domain.high);
                const double low = PlotAxis::forward(scales.x, domain.low);
                xWindow = {std::max(low, high - limits.maximumSpan), high};
                fitX = true;
            }
        }
    }

    if (fitX) {
        startPilot();
    } else {
        probes.clear();
        const PlotRange outer = searchRange(scales, 100, 100);
        appendGrid(probes, {outer.xMin, outer.xMax}, 128);
        const PlotRange central = searchRange(scales, 4, 2);
        appendGrid(probes, {central.xMin, central.xMax}, 64);
        appendGrid(probes, xWindow, 32);
        std::sort(probes.begin(), probes.end());
        probes.erase(std::unique(probes.begin(), probes.end()), probes.end());
        probeIndex = 0;
        phase = Phase::Domain;
    }
}

std::optional<double> PlotFit::State::functionAt(double u, const Cache& cache)
{
    if (remaining <= 0)
        return std::nullopt;
    const auto stored = functionValues.constFind(u);
    if (stored != functionValues.constEnd())
        return *stored;
    --remaining;
    const double x = PlotAxis::inverse(scales.x, u);
    if (const auto cached = cache.function ? cache.function(x) : std::nullopt) {
        functionValues.insert(u, *cached);
        return cached;
    }
    evaluator.setVariable(QStringLiteral("x"), Quantity(HNumber(QByteArray::number(x, 'g', 17).constData())),
                          Variable::BuiltIn);
    evaluator.setTimeLimit(QDeadlineTimer(sampleDeadlineMs));
    const Quantity result = evaluator.evalNoAssign();
    if (evaluator.stoppedForTimeLimit())
        return std::nullopt;
    const QString error = evaluator.error();
    if (PlotEquation::invalidEvaluation(evaluator, error) || result.isCollection()
        || (!result.isNan() && !result.isDimensionless())) {
        invalid = true;
        return std::nullopt;
    }
    const double value = error.isEmpty() ? PlotSampler::valueOf(result) : undefined;
    functionValues.insert(u, value);
    return value;
}

void PlotFit::State::startPilot()
{
    probes.clear();
    appendGrid(probes, xWindow, functionIntervals / 2);
    probeIndex = 0;
    phase = Phase::Pilot;
}

void PlotFit::State::startCurve()
{
    // At very small spans an anchored grid can run out of distinct doubles.
    // Use the exact interval's probes in that case.
    if (xWindow.span() < PlotAxis::samplingSpan(PlotAxis::limits(scales.x), xWindow.low, xWindow.high)) {
        Bounds found;
        for (double u : std::as_const(probes)) {
            const double v = PlotAxis::forward(scales.y, functionValues.value(u, undefined));
            if (std::isfinite(v)) {
                found.x.add(u);
                found.y.add(v);
            }
        }
        addFunctionBounds(found);
        return;
    }
    const auto& limits = PlotAxis::limits(scales.y);
    QVector<double> values;
    for (double u : std::as_const(probes)) {
        const double v = PlotAxis::forward(scales.y, functionValues.value(u, undefined));
        if (std::isfinite(v))
            values.append(std::clamp(v, limits.lowest, limits.highest));
    }
    typical = typicalY(std::move(values), scales.y);
    Extent yView = typical;
    if (const Extent shown = yView.within(limits.lowest, limits.highest); shown.found())
        yView = shown;
    else
        yView = {view.yMin, view.yMax};
    PlotAxis::constrain(limits, yView.low, yView.high);
    curve.start({xWindow.low, xWindow.high, yView.low, yView.high, 384, 256,
                 PlotAxis::sampleResolution(PlotAxis::limits(scales.x), xWindow.low, xWindow.high)},
                PlotSampler::gridStepFor(xWindow.span(), functionIntervals), true);
    phase = Phase::Curve;
}

void PlotFit::State::startExtrema()
{
    const auto& samples = curve.samples();
    excluded = QVector<bool>(samples.size(), false);
    extrema.clear();
    refinedValues.clear();
    extremum.reset();
    for (qsizetype i = 0; i < samples.size(); ++i) {
        const double y = samples.at(i).y();
        if (!std::isfinite(y)) {
            markDivergingTail(samples, i - 1, -1, curve.gridStep(), typical, excluded);
            markDivergingTail(samples, i + 1, 1, curve.gridStep(), typical, excluded);
        } else if (periodicPoles && (y < typical.low || y > typical.high)) {
            // These recognized trig calls have known poles. Their typical
            // range shows the branches without following them to infinity.
            excluded[i] = true;
        }
    }
    if (!samples.isEmpty()) {
        if (!std::isfinite(PlotAxis::forward(scales.y, functionValues.value(xWindow.low, undefined))))
            markDivergingTail(samples, 0, 1, curve.gridStep(), typical, excluded);
        if (!std::isfinite(PlotAxis::forward(scales.y, functionValues.value(xWindow.high, undefined))))
            markDivergingTail(samples, samples.size() - 1, -1, curve.gridStep(), typical, excluded);
    }
    if (!periodicPoles && !unitAmplitude) {
        for (qsizetype i = 1; i + 1 < samples.size(); ++i) {
            const double a = samples.at(i - 1).y();
            const double b = samples.at(i).y();
            const double c = samples.at(i + 1).y();
            if (excluded.at(i) || !std::isfinite(a) || !std::isfinite(b) || !std::isfinite(c))
                continue;
            if ((b > a && b > c) || (b < a && b < c))
                extrema.append({i, b > a ? 1.0 : -1.0, std::min(std::abs(b - a), std::abs(b - c))});
        }
        std::stable_sort(extrema.begin(), extrema.end(), [](const TurningPoint& a, const TurningPoint& b) {
            return a.change < b.change;
        });
        if (extrema.size() > maxTurningPoints)
            extrema.remove(0, extrema.size() - maxTurningPoints);
    }
    phase = Phase::Extrema;
}

void PlotFit::State::refineExtremum(const Cache& cache)
{
    if (extrema.isEmpty() || remaining <= 0) {
        finishCurve();
        return;
    }
    const auto& samples = curve.samples();
    const TurningPoint target = extrema.last();
    if (!extremum) {
        extremum = TurningPointSearch{std::max(xWindow.low, samples.at(target.index - 1).x()),
                                      std::min(xWindow.high, samples.at(target.index + 1).x()),
                                      samples.at(target.index).y()};
    }
    auto& search = *extremum;
    const double third = (search.high - search.low) / 3;
    const double x = search.leftValue ? search.high - third : search.low + third;
    const auto sample = functionAt(x, cache);
    if (!sample) {
        finishCurve();
        return;
    }
    const double y = PlotAxis::forward(scales.y, *sample);
    const double value = std::isfinite(y) ? target.sign * y : -infinity;
    if (value > target.sign * search.best)
        search.best = y;
    if (!search.leftValue) {
        search.leftValue = value;
        return;
    }
    if (value < *search.leftValue)
        search.high = x;
    else
        search.low += third;
    search.leftValue.reset();

    // At a smooth turning point the estimate settles as the bracket narrows.
    // Continued growth at two later resolutions indicates a possible pole
    // with the same sign on both sides, such as 1/(x - 0.31)^2.
    const double center = typical.low + typical.span() / 2;
    const double growth = target.sign * (search.best - center);
    if (++search.step == turningPointSteps / 3)
        search.earlyGrowth = growth;
    if (search.step == 2 * turningPointSteps / 3)
        search.laterGrowth = growth;
    if (search.step < turningPointSteps)
        return;
    const double threshold = target.sign > 0 ? typical.high : -typical.low;
    if (target.sign * search.best > threshold && search.earlyGrowth > 0
        && search.laterGrowth > 1.6 * search.earlyGrowth && growth > 1.6 * search.laterGrowth) {
        trimPole(samples, target.index, -1, target.sign, threshold, excluded);
        trimPole(samples, target.index, 1, target.sign, threshold, excluded);
    } else {
        refinedValues.append(search.best);
    }
    extrema.removeLast();
    extremum.reset();
}

void PlotFit::State::finishCurve()
{
    const auto& samples = curve.samples();
    const auto& limits = PlotAxis::limits(scales.y);
    Bounds found;
    Bounds branch;
    const auto addBranch = [&]() {
        if (const Extent shown = branch.y.within(limits.lowest, limits.highest); shown.found()) {
            found.x.unite(branch.x);
            found.y.unite(shown);
        }
        branch = {};
    };
    for (qsizetype i = 0; i < samples.size(); ++i) {
        const QPointF point = samples.at(i);
        if (!excluded.at(i) && std::isfinite(point.y())) {
            branch.x.add(std::clamp(point.x(), xWindow.low, xWindow.high));
            branch.y.add(point.y());
        } else {
            addBranch();
        }
    }
    addBranch();
    // Two branches that lie off opposite edges do not pass through the
    // view. A refined turning point can extend a branch that does show.
    if (found.y.found()) {
        for (double y : std::as_const(refinedValues))
            found.y.add(std::clamp(y, limits.lowest, limits.highest));
    }
    if (unitAmplitude && found.y.found()) {
        found.y.add(1);
        if (scales.y == PlotScale::Linear)
            found.y.add(-1);
    }
    addFunctionBounds(found);
}

void PlotFit::State::addFunctionBounds(const Bounds& bounds)
{
    const auto& limits = PlotAxis::limits(scales.y);
    const Extent y = bounds.y.within(limits.lowest, limits.highest);
    if (!invalid && y.found()) {
        combined.y.unite(y);
        if (fitX)
            combined.x.unite(completePeriods ? xWindow : bounds.x);
        else
            kept.x.unite({view.xMin, view.xMax});
    }
    phase = Phase::Done;
}

void PlotFit::State::startPlane()
{
    const PlotRange& search = searches.at(searchIndex);
    const PlotSampler::Viewport box{search.xMin, search.xMax, search.yMin, search.yMax, searchPixels, searchPixels,
        PlotAxis::sampleResolution(PlotAxis::limits(scales.x), search.xMin, search.xMax),
        PlotAxis::sampleResolution(PlotAxis::limits(scales.y), search.yMin, search.yMax)};
    comparisonScales = QVector<ImplicitPlotSampler::Scale>(equation.comparisons.size());
    const qsizetype passes = searches.size() - searchIndex;
    planeRemaining = remaining / (passes + (refinePlane ? 0 : 1));
    const auto polarLinearAxes = chain.usesPolarAngle() ? std::optional(scales.linear()) : std::nullopt;
    if (useLogic) {
        const PlotLogic condition = equation.hasLogic() ? equation.logic : PlotLogic::allOf({PlotLogic::Relation::Equal});
        logic.start(box, searchCell, condition, chain.constant(), chain.sameCurves(), polarLinearAxes);
    } else if (equation.chain()) {
        plane.startChain(box, searchCell, chain.strict(), chain.constant());
    } else {
        using Region = ImplicitPlotSampler::Region;
        plane.start(box, searchCell, equation.strict() ? Region::Negative : Region::NotPositive);
    }
    if (!useLogic && polarLinearAxes)
        plane.setPolarAngles(*polarLinearAxes);
    phase = Phase::Plane;
}

std::optional<ImplicitPlotSampler::Comparisons> PlotFit::State::relationAt(double u, double v, bool sizes,
                                                                          const Cache& cache)
{
    remaining -= chain.operandCount();
    planeRemaining -= chain.operandCount();
    if (planeRemaining < 0)
        return std::nullopt;
    const double x = PlotAxis::inverse(scales.x, u);
    const double y = PlotAxis::inverse(scales.y, v);
    auto sample = cache.relation ? cache.relation(x, y, sizes) : std::nullopt;
    if (!sample)
        sample = chain.evaluate(x, y, QDeadlineTimer(sampleDeadlineMs), sizes);
    if (!sample)
        return std::nullopt;
    if (sample->invalidExpression) {
        invalid = true;
        return std::nullopt;
    }
    ImplicitPlotSampler::Comparisons result{{}, std::move(sample->sizes)};
    result.values.reserve(sample->values.size());
    for (qsizetype i = 0; i < sample->values.size(); ++i)
        result.values.append(comparisonScales[i](sample->values.at(i)));
    return result;
}

void PlotFit::State::finishPlane()
{
    const PlotRange& search = searches.at(searchIndex);
    PlaneResult result{search, {}, {}};
    result.complete = useLogic ? !logic.incomplete() && !logic.overflow() : !plane.incomplete() && !plane.overflow();
    for (const auto* contour : {&(useLogic ? logic.curve() : plane.curve()),
                                &(useLogic ? logic.dashedCurve() : plane.dashedCurve())}) {
        for (qsizetype first = 0, end = 0; first < contour->size(); first = end + 1) {
            Bounds part;
            Bounds inside;
            for (end = first; end < contour->size(); ++end) {
                const QPointF point = contour->at(end);
                if (!std::isfinite(point.x()) || !std::isfinite(point.y()))
                    break;
                part.x.add(point.x());
                part.y.add(point.y());
                if (point.x() >= search.xMin && point.x() <= search.xMax
                    && point.y() >= search.yMin && point.y() <= search.yMax) {
                    inside.x.add(point.x());
                    inside.y.add(point.y());
                }
            }
            if (!inside.found())
                continue;
            result.bounds.x.unite(inside.x);
            result.bounds.y.unite(inside.y);
            result.openX = result.openX || part.x.low < search.xMin || part.x.high > search.xMax;
            result.openY = result.openY || part.y.low < search.yMin || part.y.high > search.yMax;
            if (end - first >= 4 && contour->at(first).x() == contour->at(end - 1).x()
                && contour->at(first).y() == contour->at(end - 1).y() && encloses(search, part)) {
                result.closed.x.unite(part.x);
                result.closed.y.unite(part.y);
            }
        }
    }
    // Use fill only when its whole detected extent is interior. A filled
    // half-plane or the whole plane must not set the view bounds.
    Bounds fill;
    const auto addFill = [&fill](const QPointF& point) {
        fill.x.add(point.x());
        fill.y.add(point.y());
    };
    for (const QRectF& rect : useLogic ? logic.areas() : plane.areas()) {
        addFill(rect.topLeft());
        addFill(rect.bottomRight());
    }
    for (const QPolygonF& polygon : useLogic ? logic.polygons() : plane.polygons()) {
        for (const QPointF& point : polygon)
            addFill(point);
    }
    if (encloses(search, fill) && fill.x.low > search.xMin && fill.x.high < search.xMax
        && fill.y.low > search.yMin && fill.y.high < search.yMax) {
        result.bounds.x.unite(fill.x);
        result.bounds.y.unite(fill.y);
    }
    if (result.bounds.found()) {
        result.openX = result.openX || reachesEdge(result.bounds.x, search.xMin, search.xMax);
        result.openY = result.openY || reachesEdge(result.bounds.y, search.yMin, search.yMax);
        if (refinePlane)
            refinement = result;
        else
            planeResults.append(result);
    }
}

void PlotFit::State::combinePlane()
{
    phase = Phase::Done;
    if (invalid || planeResults.isEmpty())
        return;

    Bounds found;
    for (const PlaneResult& result : std::as_const(planeResults)) {
        found.x.unite(result.bounds.x);
        found.y.unite(result.bounds.y);
    }
    // Use complete enclosing searches to check for continuation. A smaller
    // box, or one that missed the contour or ran out of samples, cannot
    // clear evidence of a boundary continuing through an edge.
    bool openX = false;
    bool openY = false;
    for (const PlaneResult& result : std::as_const(planeResults)) {
        if (result.complete && encloses(result.search, found)) {
            openX = result.openX;
            openY = result.openY;
        } else {
            openX = openX || result.openX;
            openY = openY || result.openY;
        }
    }
    if (!refinePlane && !openX && !openY && remaining >= 400 * chain.operandCount()) {
        // Revisit a compact boundary at finer resolution, including where
        // the search grids may have missed its outermost points.
        // A small loop may have been sampled along just one row or column.
        // Leave at least a search cell on either side of the estimate.
        const PlotRange& outer = planeResults.last().search;
        const double xMargin = std::max(found.x.span() / 4, outer.width() * searchCell / searchPixels);
        const double yMargin = std::max(found.y.span() / 4, outer.height() * searchCell / searchPixels);
        Extent x{found.x.low - xMargin, found.x.high + xMargin};
        Extent y{found.y.low - yMargin, found.y.high + yMargin};
        PlotAxis::constrain(PlotAxis::limits(scales.x), x.low, x.high);
        PlotAxis::constrain(PlotAxis::limits(scales.y), y.low, y.high);
        const PlotRange refined{x.low, x.high, y.low, y.high};
        if (!searches.contains(refined)) {
            searches.append(refined);
            refinePlane = true;
            startPlane();
            return;
        }
    }

    if (refinement && refinement->complete && !refinement->openX && !refinement->openY) {
        // Prefer the finer measurements. Keep a bound from an earlier
        // search when the difference exceeds its resolution, for example
        // if the finer pass missed a small disconnected part.
        found = refinement->bounds;
        for (const PlaneResult& result : std::as_const(planeResults)) {
            const auto preserve = [](Extent& fine, const Extent& coarse, double span) {
                const double tolerance = span / (8 * searchPixels);
                if (coarse.low < fine.low - tolerance)
                    fine.add(coarse.low);
                if (coarse.high > fine.high + tolerance)
                    fine.add(coarse.high);
            };
            preserve(found.x, result.bounds.x, result.search.width());
            preserve(found.y, result.bounds.y, result.search.height());
        }
    }

    const PlaneResult& representative = planeResults.first();
    if (openX || openY) {
        // A row can have both an open branch and a separate closed loop.
        for (const PlaneResult& result : std::as_const(planeResults)) {
            combined.x.unite(result.closed.x);
            combined.y.unite(result.closed.y);
        }
    }
    if (openX) {
        const bool keepCurrent = !openY && representative.bounds.x.within(view.xMin, view.xMax).found();
        kept.x.unite(keepCurrent ? Extent{view.xMin, view.xMax}
                                 : Extent{representative.search.xMin, representative.search.xMax});
    } else {
        combined.x.unite(openY ? representative.bounds.x : found.x);
    }
    if (openY) {
        const bool keepCurrent = !openX && representative.bounds.y.within(view.yMin, view.yMax).found();
        kept.y.unite(keepCurrent ? Extent{view.yMin, view.yMax}
                                 : Extent{representative.search.yMin, representative.search.yMax});
    } else {
        combined.y.unite(openX ? representative.bounds.y : found.y);
    }
}

void PlotFit::State::startParametric()
{
    const PlotParametric& parametric = equation.parametric;
    if (parametric.error != PlotParametric::Error::None)
        return;
    // The interval belongs to the curve. The view never changes it.
    const QScopedValueRollback restore(evaluator.symbolContext());
    if (parametric.restriction)
        evaluator.symbolContext() = globalSymbols;
    std::array<HNumber, 2> bounds;
    const auto domain = parametric.domain(evaluator, angle, parametric.restriction && !restriction ? &bounds : nullptr);
    if (domain.error != PlotParametric::DomainError::None)
        return;
    curveDomain = domain.domain;
    parametricCurve.setUp(parametric, evaluator, angle);
    if (parametric.restriction && !restriction) {
        restrictionSearch = std::make_unique<PlotRestriction>(parametric, curveDomain, bounds, evaluator, plotFunctions, angle);
        phase = Phase::Restriction;
    } else {
        startCurvePilot();
    }
}

void PlotFit::State::startCurvePilot()
{
    curvePoints.clear();
    probes.clear();
    const double first = curveDomain.first();
    const double last = curveDomain.last();
    const auto append = [&](const PlotParametric::Domain& piece, int intervals) {
        const double low = piece.first();
        const double high = piece.last();
        for (int i = 0; i <= intervals; ++i) {
            const double fraction = intervals > 0 ? double(i) / intervals : 0;
            const double t = std::isfinite(high - low) ? std::fma(high - low, fraction, low)
                : low * (1 - fraction) + high * fraction;
            probes.append(i == intervals ? high : std::clamp(t, low, high));
        }
    };
    const double halfWidth = restriction ? restriction->searchHalfWidth : last / 2 - first / 2;
    const int intervals = restriction ? (halfWidth > 0 ? curvePilotIntervals : 0)
                                      : (first < last ? curvePilotIntervals : 0);
    if (restriction) {
        uncertain |= restriction->limited;
        for (const auto& piece : restriction->pieces) {
            if (probes.size() >= maxCurveSamples / 2) {
                uncertain = true;
                break;
            }
            const double width = piece.domain.last() / 2 - piece.domain.first() / 2;
            const double share = halfWidth > 0 ? qMin(1.0, width / halfWidth) : 0;
            append(piece.domain, piece.domain.first() < piece.domain.last() ? qMax(1, int(intervals * share)) : 0);
        }
    } else {
        append(curveDomain, intervals);
    }
    probes.erase(std::unique(probes.begin(), probes.end()), probes.end());
    curveStep = intervals > 0 ? (halfWidth / intervals) * 2 : 0;
    probeIndex = 0;
    phase = probes.isEmpty() ? Phase::Done : Phase::CurvePilot;
}

std::optional<QPointF> PlotFit::State::curveAt(double t, const Cache& cache)
{
    const auto stored = curvePoints.constFind(t);
    if (stored != curvePoints.constEnd())
        return *stored;
    if (remaining <= 0)
        return std::nullopt;
    // Each sample evaluates both coordinates, or the radius alone.
    remaining -= parametricCurve.expressionCount();
    QPointF original;
    if (const auto cached = cache.parametric ? cache.parametric(t) : std::nullopt) {
        original = *cached;
    } else {
        PlotParametricCurve::Numbers numbers;
        const QDeadlineTimer deadline(sampleDeadlineMs);
        const auto sample = restriction && restriction->anchors.contains(t)
            ? parametricCurve.evaluate(restriction->parameter(t), deadline, numbers)
            : parametricCurve.evaluate(t, deadline);
        if (!sample)
            return std::nullopt;
        if (sample->invalidExpression) {
            invalid = true;
            return std::nullopt;
        }
        original = {sample->x, sample->y};
    }
    QPointF point(PlotAxis::forward(scales.x, original.x()), PlotAxis::forward(scales.y, original.y()));
    // A point needs both coordinates.
    if (std::isnan(point.x()) || std::isnan(point.y()))
        point = {undefined, undefined};
    curvePoints.insert(t, point);
    return point;
}

void PlotFit::State::startCurveSample()
{
    std::array<QVector<double>, 2> values;
    for (double t : std::as_const(probes)) {
        const QPointF point = curvePoints.value(t, QPointF(undefined, undefined));
        if (std::isfinite(point.x()) && std::isfinite(point.y())) {
            values[0].append(point.x());
            values[1].append(point.y());
        }
    }
    if (values[0].isEmpty()) {
        phase = Phase::Done;
        return;
    }
    // Sample the curve for a view of its typical size, so that the sampler
    // finds where it turns, jumps or runs off to a pole there.
    const PlotScale axisScales[] = {scales.x, scales.y};
    for (int axis = 0; axis < 2; ++axis) {
        const auto& limits = PlotAxis::limits(axisScales[axis]);
        for (double& value : values[axis])
            value = std::clamp(value, limits.lowest, limits.highest);
        curveTypical[axis] = typicalY(std::move(values[axis]), axisScales[axis]);
        PlotAxis::constrain(limits, curveTypical[axis].low, curveTypical[axis].high);
    }
    const Extent& x = curveTypical[0];
    const Extent& y = curveTypical[1];
    const PlotSampler::Viewport sampleView{x.low, x.high, y.low, y.high, 384, 384,
        PlotAxis::sampleResolution(PlotAxis::limits(scales.x), x.low, x.high),
        PlotAxis::sampleResolution(PlotAxis::limits(scales.y), y.low, y.high)};
    const ParametricPlotSampler::Limits limits{curvePilotIntervals, maxCurveSamples};
    if (restriction)
        curveSampler.startRestricted(sampleView, restriction->searchHalfWidth, restriction->domains(), limits);
    else
        curveSampler.start(sampleView, curveDomain, limits);
    phase = Phase::CurveSample;
}

void PlotFit::State::startCurveExtrema()
{
    if (restriction)
        uncertain |= curveSampler.limited() || curveSampler.precisionLimited();
    const QVector<ParametricPlotSampler::Sample> samples = curveSampler.samples();
    const auto definedEnd = [&](qsizetype index) {
        const QPointF point = samples.at(index).point;
        return std::isfinite(point.x()) && std::isfinite(point.y());
    };
    curveTurns.clear();
    extremum.reset();
    for (int axis = 0; axis < 2; ++axis) {
        QVector<QPointF>& series = curveSeries[axis];
        series.clear();
        series.reserve(samples.size() + 16);
        for (const ParametricPlotSampler::Sample& sample : samples) {
            const double value = axis == 0 ? sample.point.x() : sample.point.y();
            series.append({sample.t, value});
            // Only a jump or a pole parts the series. Where the sampler
            // could not follow the curve, its samples are still points of
            // it.
            if (sample.breakAfter && !sample.unresolved)
                series.append({sample.t, undefined});
        }
        QVector<bool>& seriesExcluded = curveExcluded[axis];
        seriesExcluded = QVector<bool>(series.size(), false);
        curveRefined[axis].clear();
        const Extent& seriesTypical = curveTypical[axis];
        // Leave out the tails that run off toward a pole, a jump or the
        // edge of the domain, as for a function. The interval of t can be
        // much shorter than a view, so once a tail looks like it diverges,
        // all of it that keeps growing past the typical values goes.
        const auto trimTail = [&](qsizetype start, int direction) {
            markDivergingTail(series, start, direction, curveStep, seriesTypical, seriesExcluded);
            if (start < 0 || start >= series.size() || !seriesExcluded.at(start))
                return;
            const double sign = series.at(start).y() > seriesTypical.high ? 1 : -1;
            trimPole(series, start, direction, sign, sign > 0 ? seriesTypical.high : -seriesTypical.low, seriesExcluded);
        };
        for (qsizetype i = 0; i < series.size(); ++i) {
            if (!std::isfinite(series.at(i).y())) {
                trimTail(i - 1, -1);
                trimTail(i + 1, 1);
            }
        }
        if (!samples.isEmpty() && !definedEnd(0))
            trimTail(0, 1);
        if (!samples.isEmpty() && !definedEnd(samples.size() - 1))
            trimTail(series.size() - 1, -1);
        QVector<CurveTurningPoint> turns;
        for (qsizetype i = 1; i + 1 < series.size(); ++i) {
            const double a = series.at(i - 1).y();
            const double b = series.at(i).y();
            const double c = series.at(i + 1).y();
            if (seriesExcluded.at(i) || !std::isfinite(a) || !std::isfinite(b) || !std::isfinite(c))
                continue;
            if ((b > a && b > c) || (b < a && b < c))
                turns.append({axis, i, b > a ? 1.0 : -1.0, std::min(std::abs(b - a), std::abs(b - c))});
        }
        std::stable_sort(turns.begin(), turns.end(), [](const CurveTurningPoint& a, const CurveTurningPoint& b) {
            return a.change < b.change;
        });
        if (turns.size() > maxTurningPoints)
            turns.remove(0, turns.size() - maxTurningPoints);
        curveTurns += turns;
    }
    phase = Phase::CurveExtrema;
}

void PlotFit::State::refineCurveTurn(const Cache& cache)
{
    if (curveTurns.isEmpty() || remaining <= 0) {
        finishCurveFit();
        return;
    }
    // A turn of one coordinate can lie between two samples. Look for its
    // extreme value there, as for a function.
    const CurveTurningPoint target = curveTurns.last();
    const QVector<QPointF>& series = curveSeries[target.axis];
    if (!extremum) {
        extremum = TurningPointSearch{series.at(target.index - 1).x(), series.at(target.index + 1).x(),
                                      series.at(target.index).y()};
    }
    auto& search = *extremum;
    const double third = (search.high - search.low) / 3;
    const double t = search.leftValue ? search.high - third : search.low + third;
    const auto point = curveAt(t, cache);
    if (!point) {
        finishCurveFit();
        return;
    }
    const double value = target.axis == 0 ? point->x() : point->y();
    const double signedValue = std::isfinite(value) ? target.sign * value : -infinity;
    if (signedValue > target.sign * search.best)
        search.best = value;
    if (!search.leftValue) {
        search.leftValue = signedValue;
        return;
    }
    if (signedValue < *search.leftValue)
        search.high = t;
    else
        search.low += third;
    search.leftValue.reset();
    const Extent& seriesTypical = curveTypical[target.axis];
    const double center = seriesTypical.low + seriesTypical.span() / 2;
    const double growth = target.sign * (search.best - center);
    if (++search.step == turningPointSteps / 3)
        search.earlyGrowth = growth;
    if (search.step == 2 * turningPointSteps / 3)
        search.laterGrowth = growth;
    if (search.step < turningPointSteps)
        return;
    const double threshold = target.sign > 0 ? seriesTypical.high : -seriesTypical.low;
    if (target.sign * search.best > threshold && search.earlyGrowth > 0
        && search.laterGrowth > 1.6 * search.earlyGrowth && growth > 1.6 * search.laterGrowth) {
        // A pole with the same sign on both sides, as in (t; 1/t^2).
        trimPole(series, target.index, -1, target.sign, threshold, curveExcluded[target.axis]);
        trimPole(series, target.index, 1, target.sign, threshold, curveExcluded[target.axis]);
    } else {
        curveRefined[target.axis].append(search.best);
    }
    curveTurns.removeLast();
    extremum.reset();
}

void PlotFit::State::finishCurveFit()
{
    phase = Phase::Done;
    if (invalid)
        return;
    std::array<Extent, 2> found;
    const PlotScale axisScales[] = {scales.x, scales.y};
    for (int axis = 0; axis < 2; ++axis) {
        const auto& limits = PlotAxis::limits(axisScales[axis]);
        const QVector<QPointF>& series = curveSeries[axis];
        for (qsizetype i = 0; i < series.size(); ++i) {
            if (!curveExcluded[axis].at(i) && std::isfinite(series.at(i).y()))
                found[axis].add(std::clamp(series.at(i).y(), limits.lowest, limits.highest));
        }
        if (found[axis].found()) {
            for (double value : std::as_const(curveRefined[axis]))
                found[axis].add(std::clamp(value, limits.lowest, limits.highest));
        }
    }
    if (found[0].found() && found[1].found()) {
        combined.x.unite(found[0]);
        combined.y.unite(found[1]);
    }
}

void PlotFit::State::startPolar()
{
    QVector<PlotLogic::Relation> relations;
    for (const PlotEquation::Comparison& comparison : std::as_const(equation.comparisons))
        relations.append(PlotEquation::logicRelation(comparison.relation));
    reachLogic = equation.hasLogic() ? equation.logic : PlotLogic::allOf(relations);
    polarBounds = {};
    polarFarthest = 0;
    polarFine = false;
    // The search of the plane keeps its own budget, so that regions without
    // bounds fit the same with or without this search before it.
    polarRemaining = rowBudget;
    if (!chain.hasReach()) {
        startPolarPlane();
        return;
    }
    rays.clear();
    rayCount = chain.usesPolarAngle() ? std::min(maxRays, polarRemaining / (2 * chain.reachCost())) : circularRays;
    // Rays along the axes are among them.
    rayCount -= rayCount % 4;
    if (rayCount < circularRays) {
        uncertain = true;
        startPlane();
        return;
    }
    uncertain = uncertain || (chain.usesPolarAngle() && rayCount < minRays);
    rays.reserve(rayCount + 1);
    phase = Phase::Rays;
}

void PlotFit::State::addPolarPoint(double turn, double radius)
{
    const auto [cosine, sine] = PlotPolar::cosSin(turn, AngleMode::Turn);
    polarBounds.x.add(radius * cosine);
    polarBounds.y.add(radius * sine);
}

std::optional<Ray> PlotFit::State::rayAt(double turn)
{
    polarRemaining -= chain.reachCost();
    const double place = turn - std::floor(turn);
    const auto reach = polarRemaining >= 0 ? chain.reachAt(place, reachLogic, QDeadlineTimer(sampleDeadlineMs))
                                           : std::nullopt;
    if (reach && reach->invalidExpression) {
        invalid = true;
        phase = Phase::Done;
        return std::nullopt;
    }
    if (!reach || reach->farthest > PlotAxis::linearCoordinateLimit) {
        uncertain = uncertain || !reach;
        startPlane();
        return std::nullopt;
    }
    if (reach->holds) {
        addPolarPoint(place, reach->nearest);
        addPolarPoint(place, reach->farthest);
    }
    return Ray{place, *reach};
}

void PlotFit::State::startWedges()
{
    wedges.clear();
    for (qsizetype i = 1; i < rays.size(); ++i) {
        if (rays.at(i - 1).reach.angular != rays.at(i).reach.angular)
            wedges.append({rays.at(i - 1), rays.at(i), 0});
    }
    // Each edge takes about one ray for each time its wedge is halved.
    const qsizetype share = polarRemaining / (2 * chain.reachCost());
    wedgeDepth = wedges.isEmpty() ? 0 : int(std::min(qsizetype(maxWedgeDepth), share / wedges.size()));
    phase = Phase::Wedges;
}

void PlotFit::State::startRayExtrema()
{
    rayPeaks.clear();
    std::sort(rays.begin(), rays.end(), [](const Ray& a, const Ray& b) { return a.turn < b.turn; });
    QVector<double> reaches;
    for (const Ray& ray : std::as_const(rays)) {
        if (ray.reach.holds)
            reaches.append(ray.reach.farthest);
    }
    if (reaches.isEmpty()) {
        // Nothing holds along any ray, as for a single bearing.
        startPlane();
        return;
    }
    const auto middle = reaches.begin() + reaches.size() / 2;
    std::nth_element(reaches.begin(), middle, reaches.end());
    typicalReach = *middle;
    const qsizetype count = rays.size();
    for (int goal = 0; goal < rayGoals && chain.usesPolarAngle(); ++goal) {
        QVector<RayPeak> peaks;
        for (qsizetype i = 0; i < count; ++i) {
            const Ray& before = rays.at((i + count - 1) % count);
            const Ray& after = rays.at((i + 1) % count);
            const double value = rayGoal(rays.at(i), goal);
            if (std::isfinite(value) && value >= rayGoal(before, goal) && value >= rayGoal(after, goal)) {
                const double turn = rays.at(i).turn;
                peaks.append({goal, before.turn > turn ? before.turn - 1 : before.turn,
                              after.turn < turn ? after.turn + 1 : after.turn, value});
            }
        }
        const qsizetype peakCount = std::min(maxRayPeaks, qsizetype(peaks.size()));
        std::partial_sort(peaks.begin(), peaks.begin() + peakCount, peaks.end(),
                          [](const RayPeak& a, const RayPeak& b) { return a.value > b.value; });
        peaks.resize(peakCount);
        rayPeaks += peaks;
    }
    extremum.reset();
    phase = Phase::RayExtrema;
}

void PlotFit::State::refineRay()
{
    if (rayPeaks.isEmpty() || polarRemaining < chain.reachCost()) {
        finishPolar();
        return;
    }
    const RayPeak target = rayPeaks.last();
    if (!extremum)
        extremum = TurningPointSearch{target.low, target.high, target.value};
    auto& search = *extremum;
    const double third = (search.high - search.low) / 3;
    const double turn = search.leftValue ? search.high - third : search.low + third;
    const auto ray = rayAt(turn);
    if (!ray)
        return;
    const double value = rayGoal(*ray, target.goal);
    search.best = std::max(search.best, value);
    if (!search.leftValue) {
        search.leftValue = value;
        return;
    }
    if (value < *search.leftValue)
        search.high = turn;
    else
        search.low += third;
    search.leftValue.reset();
    // As for the turning points of a function, a reach that only grows is
    // on its way to a pole.
    const double growth = search.best - typicalReach;
    if (++search.step == turningPointSteps / 3)
        search.earlyGrowth = growth;
    if (search.step == 2 * turningPointSteps / 3)
        search.laterGrowth = growth;
    if (search.step < turningPointSteps)
        return;
    const bool pole = search.earlyGrowth > 0 && search.laterGrowth > 1.6 * search.earlyGrowth
        && growth > 1.6 * search.laterGrowth;
    rayPeaks.removeLast();
    extremum.reset();
    if (pole)
        startPlane();
}

void PlotFit::State::finishPolar()
{
    if (!invalid && polarBounds.found()) {
        combined.x.unite(polarBounds.x);
        combined.y.unite(polarBounds.y);
    }
    phase = Phase::Done;
}

void PlotFit::State::startPolarPlane()
{
    // The bearing grows along X, and the radius, or its logarithm before
    // anything tells how large it gets, along Y.
    const PlotSampler::Viewport box = polarFine
        ? PlotSampler::Viewport{0, 1, 0, polarMargin * polarFarthest, polarBearingPixels, polarRadiusPixels}
        : PlotSampler::Viewport{0, 1, -polarOctaves, polarOctaves, polarBearingPixels / 2, polarRadiusPixels};
    comparisonScales = QVector<ImplicitPlotSampler::Scale>(equation.comparisons.size());
    if (useLogic) {
        const PlotLogic condition = equation.hasLogic() ? equation.logic : PlotLogic::allOf({PlotLogic::Relation::Equal});
        logic.start(box, searchCell, condition, chain.constant(), chain.sameCurves());
    } else if (equation.chain()) {
        plane.startChain(box, searchCell, chain.strict(), chain.constant());
    } else {
        using Region = ImplicitPlotSampler::Region;
        plane.start(box, searchCell, equation.strict() ? Region::Negative : Region::NotPositive);
    }
    phase = Phase::PolarPlane;
}

std::optional<ImplicitPlotSampler::Comparisons> PlotFit::State::polarRelationAt(double turn, double height, bool sizes)
{
    polarRemaining -= chain.operandCount();
    const double radius = polarFine ? std::max(0.0, height) : std::exp2(height);
    // Past its ends, the interval of bearings goes on with the same rays, so
    // that the cut between them looks like no edge of a sector.
    const auto sample = chain.evaluateAt(std::clamp(turn, 0.0, lastRay), radius, QDeadlineTimer(sampleDeadlineMs), sizes);
    if (!sample)
        return std::nullopt;
    if (sample->invalidExpression) {
        invalid = true;
        return std::nullopt;
    }
    ImplicitPlotSampler::Comparisons result{{}, sample->sizes};
    result.values.reserve(sample->values.size());
    for (qsizetype i = 0; i < sample->values.size(); ++i)
        result.values.append(comparisonScales[i](sample->values.at(i)));
    return result;
}

void PlotFit::State::finishPolarPlane()
{
    const bool complete = useLogic ? !logic.incomplete() && !logic.overflow()
                                   : !plane.incomplete() && !plane.overflow();
    const double top = polarFine ? polarMargin * polarFarthest : polarOctaves;
    const double bottom = polarFine ? 0 : -polarOctaves;
    const double edge = top - (top - bottom) * searchCell / polarRadiusPixels;
    polarBounds = {};
    double farthest = 0;
    bool open = false;
    const auto add = [&](const QPointF& point) {
        if (!(point.x() >= 0 && point.x() <= 1 && point.y() >= bottom))
            return;
        open = open || point.y() >= edge;
        const double radius = polarFine ? point.y() : std::exp2(point.y());
        farthest = std::max(farthest, radius);
        addPolarPoint(point.x(), radius);
    };
    for (const auto* points : {&(useLogic ? logic.curve() : plane.curve()),
                               &(useLogic ? logic.dashedCurve() : plane.dashedCurve())}) {
        for (const QPointF& point : *points)
            add(point);
    }
    for (const QPolygonF& polygon : useLogic ? logic.polygons() : plane.polygons()) {
        for (const QPointF& point : polygon)
            add(point);
    }
    for (const QRectF& rect : useLogic ? logic.areas() : plane.areas()) {
        // An arc reaches farthest along an axis where it crosses one.
        for (double turn : {rect.left(), rect.right(), 0.0, 0.25, 0.5, 0.75, 1.0}) {
            if (turn < rect.left() || turn > rect.right())
                continue;
            add({turn, rect.top()});
            add({turn, rect.bottom()});
        }
    }
    if (invalid) {
        phase = Phase::Done;
    } else if (open || !polarBounds.found()) {
        startPlane();
    } else if (!polarFine) {
        polarFine = true;
        polarFarthest = farthest;
        startPolarPlane();
    } else {
        uncertain = uncertain || !complete;
        finishPolar();
    }
}

bool PlotFit::State::step(const Cache& cache)
{
    const HMath::ScopedWorkingPrecision precision(PlotSampler::workingPrecision);
    switch (phase) {
    case Phase::Done:
        return false;
    case Phase::Constant: {
        Bounds bounds;
        if (const auto value = functionAt(xWindow.low, cache))
            bounds.y.add(PlotAxis::forward(scales.y, *value));
        addFunctionBounds(bounds);
        break;
    }
    case Phase::Domain:
    case Phase::Pilot:
        if (!functionAt(probes.at(probeIndex++), cache)) {
            phase = Phase::Done;
        } else if (probeIndex == probes.size()) {
            if (phase == Phase::Domain) {
                const auto defined = [this](double x) { return !std::isnan(functionValues.value(x, undefined)); };
                const auto first = std::find_if(probes.cbegin(), probes.cend(), defined);
                const auto last = std::find_if(probes.crbegin(), probes.crend(), defined);
                constexpr qsizetype outerProbes = 3;
                if (first != probes.cend() && probes.cend() - last.base() >= outerProbes
                    && (first - probes.cbegin() >= outerProbes || scales.x == PlotScale::Log10)) {
                    // Require several undefined samples beyond the domain,
                    // so one gap near the search limit cannot look finite.
                    const double low = first == probes.cbegin() ? *first : *(first - 1);
                    const double high = *last.base();
                    xWindow = {std::max(low, high - PlotAxis::limits(scales.x).maximumSpan), high};
                    fitX = true;
                }
                startPilot();
            } else {
                startCurve();
            }
        }
        break;
    case Phase::Curve:
        if (curve.atEnd() || curve.evaluations() >= maxCurveSamples
            || !curve.step([&](double u) -> std::optional<double> {
                // The renderer's grid goes past both ends. An out-of-range
                // sample must not affect the fit inside the interval.
                const auto value = functionAt(std::clamp(u, xWindow.low, xWindow.high), cache);
                return value ? std::optional<double>(PlotAxis::forward(scales.y, *value)) : std::nullopt;
            })) {
            startExtrema();
        }
        break;
    case Phase::Extrema:
        refineExtremum(cache);
        break;
    case Phase::Restriction:
        if (restrictionSearch->atEnd()) {
            restriction = std::make_shared<const PlotRestriction::Result>(restrictionSearch->takeResult());
            restrictionSearch.reset();
            startCurvePilot();
        } else if (!restrictionSearch->step(QDeadlineTimer(sampleDeadlineMs))) {
            phase = Phase::Done;
        }
        break;
    case Phase::CurvePilot:
        if (!curveAt(probes.at(probeIndex++), cache))
            phase = Phase::Done;
        else if (probeIndex == probes.size())
            startCurveSample();
        break;
    case Phase::CurveSample:
        if (curveSampler.atEnd() || !curveSampler.step([&](double t) { return curveAt(t, cache); })) {
            if (invalid)
                phase = Phase::Done;
            else
                startCurveExtrema();
        }
        break;
    case Phase::CurveExtrema:
        refineCurveTurn(cache);
        break;
    case Phase::Rays: {
        // A slightly uneven spread, so that it cannot fall in step with the
        // region.
        constexpr double goldenRatioFraction = 0.6180339887498948482;
        constexpr double jitter = 0.3;
        const qsizetype i = rays.size();
        const bool axis = i % (rayCount / 4) == 0;
        const double offset = axis ? 0 : jitter * (2 * std::fmod(double(i) * goldenRatioFraction, 1.0) - 1);
        const auto ray = rayAt(i < rayCount ? (double(i) + offset) / double(rayCount) : lastRay);
        if (!ray)
            break;
        rays.append(*ray);
        if (rays.size() > rayCount)
            startWedges();
        break;
    }
    case Phase::Wedges: {
        if (wedges.isEmpty()) {
            startRayExtrema();
            break;
        }
        const Wedge wedge = wedges.takeLast();
        const double middle = wedge.first.turn + (wedge.last.turn - wedge.first.turn) / 2;
        if (wedge.depth >= wedgeDepth || !(middle > wedge.first.turn && middle < wedge.last.turn))
            break;
        const auto ray = rayAt(middle);
        if (!ray)
            break;
        rays.append(*ray);
        if (wedge.first.reach.angular != ray->reach.angular)
            wedges.append({wedge.first, *ray, wedge.depth + 1});
        if (ray->reach.angular != wedge.last.reach.angular)
            wedges.append({*ray, wedge.last, wedge.depth + 1});
        break;
    }
    case Phase::RayExtrema:
        refineRay();
        break;
    case Phase::PolarPlane: {
        // The first search leaves more than half of the samples to the
        // second, closer one.
        const qsizetype share = std::max(qsizetype(0), polarRemaining) / chain.operandCount() / (polarFine ? 1 : 3);
        const qsizetype limit = std::min(maxPolarSamples, share + (useLogic ? logic.evaluations() : plane.evaluations()));
        const auto sample = [this](double u, double v, bool sizes) { return polarRelationAt(u, v, sizes); };
        if (useLogic)
            logic.setEvaluationLimit(limit);
        else
            plane.setEvaluationLimit(limit);
        if (useLogic ? logic.atEnd() : plane.atEnd()) {
            finishPolarPlane();
        } else if (!(useLogic ? logic.step(sample) : plane.stepComparisons(sample))) {
            if (invalid) {
                phase = Phase::Done;
            } else {
                uncertain = true;
                startPlane();
            }
        }
        break;
    }
    case Phase::Plane: {
        const qsizetype cost = chain.operandCount();
        const qsizetype limit = std::min(maxPlaneSamples, planeRemaining / cost
                                            + (useLogic ? logic.evaluations() : plane.evaluations()));
        const auto sample = [&](double u, double v, bool sizes) { return relationAt(u, v, sizes, cache); };
        if (useLogic)
            logic.setEvaluationLimit(limit);
        else
            plane.setEvaluationLimit(limit);
        if (useLogic ? logic.atEnd() : plane.atEnd()) {
            finishPlane();
        } else if (useLogic ? logic.step(sample) : plane.stepComparisons(sample)) {
            break;
        }
        if (++searchIndex < searches.size() && remaining >= cost && !invalid)
            startPlane();
        else
            combinePlane();
        break;
    }
    }
    return phase != Phase::Done;
}

PlotFit::PlotFit(const PlotRange& view, const PlotScales& scales, char angle, const Evaluator& source,
                 const QStringList& functions, qsizetype rowCount)
    : m_state(std::make_unique<State>(view, scales, angle, source, functions, rowCount))
{
}

PlotFit::~PlotFit() = default;

void PlotFit::startRow(const QString& text, bool legacyPolarGlobals,
                       std::shared_ptr<const PlotRestriction::Result> restriction)
{
    m_state->start(text, legacyPolarGlobals, std::move(restriction));
}

bool PlotFit::step(const Cache& cache)
{
    return m_state->step(cache);
}

bool PlotFit::uncertain() const
{
    return m_state->uncertain;
}

std::optional<PlotRange> PlotFit::fittedView() const
{
    PlotRange result = m_state->view;
    fitAxis(m_state->combined.x, m_state->kept.x, m_state->scales.x, result.xMin, result.xMax);
    fitAxis(m_state->combined.y, m_state->kept.y, m_state->scales.y, result.yMin, result.yMax);
    return result == m_state->view ? std::nullopt : std::optional<PlotRange>(result);
}
