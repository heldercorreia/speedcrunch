// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_IMPLICITPLOTSAMPLER_H
#define GUI_IMPLICITPLOTSAMPLER_H

#include "gui/plots/plotlogic.h"
#include "gui/plots/plotsampler.h"

#include <QHash>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QSet>
#include <QSizeF>
#include <QVector>

#include <functional>
#include <optional>

// Traces the curve F(x, y) = 0 for a plot view, such as the curve of the
// equation x^2 + y^2 = 1 with F = x^2 + y^2 - 1. Each step evaluates at most
// one point, so the caller can spread the work over several event loop passes.
//
// F is first sampled on a grid of cells tied to the axes, 8 to 16 pixels wide
// and high, so panning and zooming by powers of two reuse earlier values. X
// and Y have their own cell sizes, so each axis can have its own scale. A
// cell is split in four where F changes sign, where its second differences
// could take it to zero between the samples, or next to a point without a
// value. All such cells are split one level at a time, until they are at
// most a pixel wide and high, or the next level would cost more evaluations
// than a pass can make. Marching squares then joins the points where F
// changes sign along the edges of these cells. In an ambiguous cell, with
// the same sign on opposite corners, F at the saddle tells which corners
// join, or that the curve crosses itself there. Where cells stay bigger than
// asked for, an edge between corners of the same sign can still hide two
// sign changes, as where the curve crosses itself close to the edge. Such an
// edge is checked in the middle and at the lowest point of a parabola
// through its samples, and split where F changes sign.
//
// Before a sign change counts, its edge is halved until F looks straight
// there. Across a pole the middle lies past both ends again and again, and
// across a jump the change stays the same, so neither gives a point of the
// curve, also where F jumps to exactly zero, as floor(x) does at x = 0.
// Toward a point without a value, the edge is halved until F changes sign
// or the domain ends. Where F does not change sign but its samples have
// a minimum close to zero, as for x^2 + y^2 = 0 or (y - x)^2 = 0, the
// minimum is followed between the samples, and kept if F reaches zero there.
// A corner of |F| that reaches zero, as for abs(x - 1.3) = 0, which
// parabolas through the samples approach only slowly, is followed along its
// straight sides. A single point where corners along both axes meet, as for
// max(abs(x - 0.3), abs(y - 0.3)) = 0, is found only where it is a sample,
// since following one axis at a time does not reach it.
//
// Where F is exactly zero at the corners and the center of a cell, as
// everywhere for 0 = 0 or x/x = 1, the cell is part of an area of solutions.
// It is not split further, and its edges draw no lines: the edges of an
// area are those of a region, which a pass for joined conditions draws (see
// PlotLogicSampler). Only exact zeros count, so multiplying F by a constant
// other than zero gives the same curve, and a tiny value such as in
// 1e-30 = 0 is no solution.
//
// For an inequality, F < 0 or F <= 0, the boundary of the region lies
// wherever a point stops being part of it. Cells where F has the matching
// sign at the corners and the center, far from the boundary, fill the
// region the same way. Cells of the last level that the boundary crosses
// fill the part on its side, cut along the boundary, also next to points
// without a value. A zero of F does not make a boundary by itself: where F
// has a maximum of zero along a line of the region, as along y = x for
// -(y - x)^2 <= 0, no boundary crosses from a sample of the region to that
// line where the next sample past it is in the region again. A pole or a
// jump of F makes one where the region changes across it, as the pole of
// 1/x does for 1/x > 0, and a jump that does not change the region makes
// none. So does the edge of the domain, where the region reaches it, and a
// line or a point without a value, as x = 0 for x/x > 0, which the region
// leaves out on both sides.
//
// The boundary is solid where it is part of the region and dashed where it
// is not, for every kind of region and every kind of boundary. Where F
// crosses zero, the relation there tells. Elsewhere, the comparisons tell
// at the place where the region changes: a comparison that changes little
// across it has the value it is close to there, and one that grows past
// both samples on either side, as at a pole, has none. Toward the edge of
// the domain, the sizes of the operands grow without bound for ln(x) at
// x = 0, which has no value there, also where the operands cancel, as in
// ln(x) = ln(x), so that edge is left out. This is a rule of thumb from a
// few samples, not a proof: they cannot tell growth without bound from
// growth that stops just short of the edge. Where they settle at a value,
// the edge could still have no value, as sqrt(x - 0.3)/sqrt(x - 0.3) at
// x = 0.3, so a limit says nothing about the edge itself. A comparison
// that jumps by a finite step could have either value at the jump itself,
// or another one. Where the samples cannot tell, that part of the boundary
// draws no line, as for sqrt(x - 0.3) <= sqrt(x - 0.3) at x = 0.3, or for
// floor(x - 0.3) <= 0 at x = 1.3. A jump or an edge of the domain that lies
// at a sample of the grid, as a point a tiny step from the sample shows,
// takes the membership of that sample, which tells: floor(x) <= 0 leaves
// x = 1 out, sqrt(x) <= sqrt(x) keeps x = 0, and x/x > 0 leaves x = 0 out.
//
// An inequality chain, as in 0 < x <= y < 2, gives the value of each of its
// comparisons, which holds where that value is negative, or not positive for
// <= and >=. Each value is divided by how much it changes from one point of
// the first grid to the next, typically, along the axis where it changes
// most, so that it is about the distance to its boundary in pixels. F is the
// largest of them, which holds exactly where all comparisons hold, and its
// curve is the boundary of the region. With values of the same size near
// that boundary, the comparison that bounds the region decides F there, so a
// steep comparison next to a flat one gives no false jump, and a factor on a
// comparison changes nothing. A comparison known to be constant, such as
// 1 < 2 or x <= x, bounds nothing: it keeps only whether it holds, as a
// value farther from zero than any other, so that it never decides where
// the boundary lies. One whose samples only happen not to change, as
// x - round(x) at whole x, is sized by its largest value instead, so that
// it keeps its sign and shape everywhere. No division ever changes whether a
// comparison holds, and a finite value stays finite.
// A chain that mixes strict and inclusive
// comparisons fills where F <= 0 and S < 0, with S the largest of the strict
// ones, so S <= F. Where F is zero, S tells whether a strict comparison is
// zero there too, which leaves the point out. The boundary is dashed where S
// reaches F, outside the region next to it, so that a strict comparison
// draws that part, and solid elsewhere. A comparison without a value is
// undefined: the chain is false where another comparison fails, and has no
// value otherwise, as three-valued logic says.
//
// Conditions joined with and, or, xor and not give the values of their
// comparisons the same way, sized the same way, and combine them into F and
// S as PlotLogic describes, so that the region is again where F < 0, or
// where F = 0 and S < 0, and F = 0 is its boundary, dashed where S reaches
// F. Such a pass always has the Mixed region. Where F has a minimum or a
// maximum of zero without a sign change, each comparison as good as zero
// there counts as on its boundary, and the whole expression then tells
// whether that point is part of the region. An equation is false here,
// apart from where it is zero in or next to the areas that the pass of its
// curve found, or where it never changes and holds, as 0 = 0 does: its
// curve takes a pass of its own (see PlotLogicSampler).
//
// Chains and joined conditions also refine cells with crossings of their
// individual comparisons. In a smooth cell, those contours cut the cell
// into parts. The solution on the contour and on each side gives its style,
// while the signs in each part decide its fill. This finds regions that run
// between the samples and keeps both contours when a region is far thinner
// than a pixel. The combined values still guide the search for isolated
// zeros and for boundaries next to jumps, poles and undefined values.
class HNumber;
class Quantity;

class ImplicitPlotSampler {
public:
    using Viewport = PlotSampler::Viewport;
    // Gives F at (x, y) as PlotSampler::Function does for a function of x.
    using Function = std::function<std::optional<double>(double x, double y)>;

    struct Point {
        double x;
        double y;
        bool operator==(const Point& other) const { return x == other.x && y == other.y; }
    };

    // What a pass fills besides the curve F = 0: where F is zero everywhere,
    // as for an equation, or where F is negative, or not positive, as for
    // the inequalities F < 0 and F <= 0. Mixed fills where F is not positive
    // and S is negative, as for a chain such as -1 < x <= 1.
    enum class Region { Zero, Negative, NotPositive, Mixed };
    // Gives the value of each comparison of a chain at (x, y), NaN where it
    // has none, or nothing if the chain stopped.
    using ChainFunction = std::function<std::optional<QVector<double>>(double x, double y)>;
    // The values of the comparisons of a pass at a point, as a chain gives
    // them, or F alone for one relation, and the size of the larger operand
    // of each comparison. Toward the edge of the domain, sizes that grow
    // without bound show an edge without a value, as for ln(x) at x = 0,
    // also where the operands cancel, as in ln(x) = ln(x). Without sizes,
    // each value is its own size.
    struct Comparisons {
        QVector<double> values;
        QVector<double> sizes;
    };
    // Gives the comparisons at (x, y), with the sizes of their operands
    // where sizes is true, which the sampler asks for only at a few points
    // next to the edge of the domain.
    using ComparisonFunction = std::function<std::optional<Comparisons>(double x, double y, bool sizes)>;
    // The size, in pixels, of a comparison that does not change, farther
    // from zero than any distance in a view.
    static constexpr double flatComparisonPx = 1e6;
    // The value of a comparison of a chain divided by its scale, how much it
    // changes for each pixel. Whether it holds, as a strict comparison or
    // not, never changes: zero stays zero, and the sign of any other value
    // stays, also where the quotient is too small for a double. A finite
    // value stays finite, also where the quotient is too large for one, and
    // an infinity, the sign of a value too large to tell its size, stays
    // one. A scale that is zero or not finite is for a constant comparison,
    // which gives -flatComparisonPx where it holds, or else flatComparisonPx.
    static double normalizeComparison(double value, double scale, bool strict);

    // The first grid has cells at most this many pixels wide and high.
    static constexpr double baseCellPx = 16;
    // Full passes split cells down to this size, and rough passes to a
    // coarser one that shows the curve sooner.
    static constexpr double fineCellPx = 1;
    static constexpr double roughCellPx = 4;

    // The most evaluations a pass can make for a graph of this size.
    static qsizetype maxEvaluations(double width, double height);
    // A value of F as a mantissa and a power of ten, so that values past the
    // range of a double keep their size. The mantissa is zero, NaN where F
    // has no real value, or at least 1 and less than 10 in size.
    struct WideValue {
        double mantissa = 0;
        int exponent = 0;
    };
    // F from an evaluation result, with the checks of PlotSampler::valueOf.
    static WideValue wideValueOf(const Quantity& result);
    // F from a real number that passed those checks.
    static WideValue wideValueOf(const HNumber& value);

    // Turns the wide values of one pass into doubles, all divided by the
    // same power of ten: that of the first value other than zero. F only
    // matters up to a positive factor, so 1e400 * (x^2 + y^2 - 1) = 0 draws
    // the same curve as x^2 + y^2 = 1. Values more than about 300 powers of
    // ten above or below that first value keep only their sign, as
    // infinities or as the smallest double, which no longer tell how far
    // they are from zero. Which values lose their size depends on that
    // reference, not only on the range of all values: a range under 600
    // powers of ten still loses some when the first value lies near one end.
    // A value that is not zero never becomes zero.
    class Scale {
    public:
        double operator()(const WideValue& value);

    private:
        std::optional<int> m_exponent;
    };

    // The grid of a region reaches a cell past the view also where the view
    // ends on one of its lines, unless pastEdges says otherwise. With
    // pastEdges, so does the grid of a curve, as for the curve of an
    // equation in joined conditions, whose areas count in the region.
    void start(const Viewport& view, double cellPx = fineCellPx, Region region = Region::Zero,
               std::optional<bool> pastEdges = std::nullopt);
    // Starts a pass for a chain with comparisons that are strict or not, and
    // known to be constant or not. Its region is Negative where all of them
    // are strict, NotPositive where none is, and Mixed otherwise.
    void startChain(const Viewport& view, double cellPx, const QVector<bool>& strict,
                    const QVector<bool>& constant = {});
    // Starts a pass for conditions joined with and, or, xor and not, with
    // comparisons known to be constant or not. stepChain() then gives the
    // value of each comparison. Its region is Mixed.
    // An equation holds where it is zero in the areas the pass of its curve
    // found, given by its comparison, or within equationMargin of them,
    // where the cells that the area ends in lie. Elsewhere it holds only
    // along its curve, which this pass does not draw.
    void startLogic(const Viewport& view, double cellPx, const PlotLogic& logic, const QVector<bool>& constant = {},
                    const QVector<QVector<QRectF>>& equationAreas = {}, const QSizeF& equationMargin = {},
                    bool pastEdges = true);
    // Lowers the number of evaluations the pass can make, such as for an F
    // that takes long to evaluate. Later levels then stop at bigger cells.
    void setEvaluationLimit(qsizetype limit);
    // Resolves closely spaced angular contours. On linear axes the origin
    // also needs separate membership from the contours that reach it.
    void setPolarAngles(bool linearAxes);
    // Checks the cells where the samples are too uneven to tell what lies
    // between them, as where a boundary turns back and forth without end.
    // Cells that further samples contradict, or that the budget leaves
    // without a check, draw and fill nothing, and the pass is limited.
    void checkUnevenCells() { m_checkUneven = true; }
    bool atEnd() const;
    // Evaluates the next point. Returns false if the function stopped.
    bool step(const Function& function);
    // The same for a pass of startChain() or startLogic().
    bool stepChain(const ChainFunction& function);
    // The same for any pass, with the sizes of the operands.
    bool stepComparisons(const ComparisonFunction& function);
    Region region() const { return m_region; }
    // What each comparison of a chain or of joined conditions is divided by,
    // about how much it changes for each pixel, once the first grid gave
    // it. Zero for a constant comparison. Empty until then.
    const QVector<double>& comparisonScales() const { return m_chainScales; }

    qsizetype evaluations() const { return m_evaluations; }
    // Width and height of the smallest cells, in pixels.
    QSizeF cellSize() const;
    // Whether F has a finite value somewhere in the view.
    bool hasValue() const { return m_hasValue; }
    // Whether the pass ran out of evaluations before it checked all places
    // where the curve could be, so that parts of it may be missing. A
    // complete pass checked all the places its samples point to, but can
    // still miss solutions between them.
    bool incomplete() const { return m_incomplete; }
    // Whether values too large for a double, which keep only their sign,
    // hid where some sign changes lie, so that parts of the curve may be
    // missing.
    bool overflow() const { return m_overflow; }
    // Whether the evaluations a pass can make kept its cells more than twice
    // as big as asked for, so that the curve shows less detail.
    bool limited() const { return m_limited || m_precisionLimited; }
    bool precisionLimited() const { return m_precisionLimited; }
    // Whether the samples could not tell what some cells hold, so that they
    // were left out.
    bool unresolved() const { return m_unresolved; }
    // The curve as polylines in plot coordinates, each one followed by a
    // point with NaN coordinates. A polyline with a single point is a point
    // of the curve with no other points near it, such as the only point of
    // x^2 + y^2 = 0. A closed polyline ends with its first point. For an
    // inequality, only the parts of the boundary that are part of the region.
    const QVector<QPointF>& curve() const { return m_curve; }
    QVector<QPointF> takeCurve();
    // For an inequality, the parts of the boundary that are not part of the
    // region, as polylines in the same form, and its single points left out.
    const QVector<QPointF>& dashedCurve() const { return m_dashedCurve; }
    QVector<QPointF> takeDashedCurve();
    // Rectangles in plot coordinates where the relation holds everywhere,
    // such as all of the view for 0 = 0, or inside the circle for
    // x^2 + y^2 < 1.
    const QVector<QRectF>& areas() const { return m_areas; }
    QVector<QRectF> takeAreas();
    // The parts of the cells along the boundary of an inequality where it
    // holds, in plot coordinates. With the areas, they fill the region.
    const QVector<QPolygonF>& polygons() const { return m_polygons; }
    QVector<QPolygonF> takePolygons();

private:
    struct Cell {
        qint64 i;
        qint64 j;
        bool operator==(const Cell& other) const { return i == other.i && j == other.j; }
        friend size_t qHash(const Cell& cell, size_t seed = 0) { return qHashMulti(seed, cell.i, cell.j); }
    };

    // Identifies an end of a segment, so that segments of neighboring cells
    // join into polylines.
    struct Vertex {
        // A half edge has twice the index of its edge along the edge, plus
        // one for the half farther from the axes origin of the index.
        enum Kind : quint8 { LatticePoint, HorizontalEdge, VerticalEdge, HorizontalHalf, VerticalHalf, CellCenter,
                             Touch, Comparison };
        qint64 i;
        qint64 j;
        Kind kind;
        bool operator==(const Vertex& other) const
        {
            return i == other.i && j == other.j && kind == other.kind;
        }
        friend size_t qHash(const Vertex& vertex, size_t seed = 0)
        {
            return qHashMulti(seed, vertex.i, vertex.j, int(vertex.kind));
        }
    };

    // Whether the points of a part of the boundary are part of the region,
    // or whether the samples cannot tell, as at a jump between two samples,
    // where the value at the jump itself could be either one.
    enum class Membership : quint8 { Included, Excluded, Unknown };

    struct Crossing {
        // On the curve.
        bool found;
        // The place where F changes sign is known, also at a pole or a jump.
        bool placed;
        Vertex vertex;
        QPointF point;
        Membership membership = Membership::Included;
        // On the edge of the domain, where the region meets points without
        // a value.
        bool domain = false;
    };

    struct Segment {
        Vertex a;
        QPointF pa;
        Vertex b;
        QPointF pb;
        Membership membership;
    };

    struct Touch {
        QPointF point;
        bool strict;
    };

    // F at a point, and S for Region::Mixed.
    struct Value {
        double f;
        double strict;
    };
    using ValueFunction = std::function<std::optional<Value>(double x, double y)>;

    enum class Phase { Base, Areas, Split, Edges, Check, Touches, Done };
    // Whether an edge of the domain bounds the region there.
    enum class DomainEdge { None, Found };
    // Jump is a sign change without a zero, at a pole or a jump, at a known
    // place.
    enum class Status { NeedValue, Found, None, Jump };
    // How a comparison behaves where the region changes between samples, as
    // the samples around that place tell.
    enum class Behavior { Continuous, Pole, Jump };

    double xAt(qint64 i) const { return double(i) * m_xStep; }
    double yAt(qint64 j) const { return double(j) * m_yStep; }
    Point at(qint64 i, qint64 j) const { return {xAt(i), yAt(j)}; }
    bool stepValues(const ValueFunction& function);
    // F and S from the values of the comparisons of a chain.
    Value combine(const Point& point, const QVector<double>& comparisons) const;
    // The value of comparison k of joined conditions, as combine() takes
    // it: divided by its scale once there is one, and far from zero for an
    // equation, on the side that tells whether it holds.
    double logicValue(qsizetype k, double value, const Point& point) const;
    // Whether the pass of the curve of equation k found it zero all over an
    // area at the point, or within one of its cells of such an area.
    bool nearEquationArea(qsizetype k, const Point& point) const;
    // The values of the comparisons at a known point, as the function gave
    // them, and the sizes of their operands.
    QVector<double> comparisonsAt(const Point& point) const;
    QVector<double> sizesAt(const Point& point) const;
    // Whether the sizes of the operands at the point are known, or the
    // budget allows asking for them. Otherwise asks for them.
    std::optional<bool> sizesKnown(const Point& point);
    // A comparison divided by its scale, so that it is about the distance to
    // its boundary in pixels. Unchanged without a scale.
    double sizedComparison(qsizetype k, double value) const;
    // Where a comparison lies at the place where its values are a and b on
    // either side, close together: on its boundary where they have other
    // signs or are as good as zero.
    PlotLogic::State stateBetween(qsizetype k, double a, double b) const;
    // Whether the place is part of the region, where each comparison is in
    // the given state, and those marked unknown could be in any state.
    Membership membershipFor(QVector<PlotLogic::State> states, const QVector<bool>& unknown) const;
    // Whether a known point is part of the region.
    Membership membershipAt(const Point& point) const;
    // Sizes the comparisons of a chain from the first grid.
    void scaleChain();
    std::optional<double> value(const Point& point);
    double known(qint64 i, qint64 j) const;
    bool budgetSpent() const;
    // Notes that the budget keeps the cells at the current level.
    void stayAtLevel();
    // Whether the point is known, or the budget allows evaluating it.
    // Otherwise the pass is incomplete.
    bool affordable(const Point& point);
    bool active(const double corners[4], double curvature) const;
    // Whether the relation holds at a point where F has this value.
    bool holds(const Point& point, double f) const;
    // Whether the boundary next to a point outside the region is left out
    // of it: always for Region::Negative, never for Region::NotPositive, and
    // where S reaches F for Region::Mixed, as a strict comparison then draws
    // it.
    bool strictAt(const Point& point) const;
    // Which side of the curve a point lies on: where F is negative, for an
    // equation, or in the region, for an inequality.
    bool inside(const Point& point, double f) const;
    // Whether a curve or a boundary crosses between two samples: the side
    // changes, or only one of them has a value.
    bool changes(const Point& a, double fa, const Point& b, double fb) const;
    // Whether a point where F has a minimum or a maximum of zero is left out
    // of the region: always for Region::Negative, never for
    // Region::NotPositive, and for Region::Mixed where S is zero too, or as
    // good as zero, as the neighbors tell its size.
    bool strictTouch(const Point& point, const Point neighbors[4]) const;
    // Whether a cell where the relation holds at all corners may be an area.
    bool areaCandidate(const double corners[4], const Point points[4], bool active) const;
    // Whether a zero without a sign change shows, where F has a minimum of
    // zero, or else a maximum, and where a strict comparison is zero or not.
    bool showsTouch(bool minimum, bool strict) const;
    void addArea(int level, const Cell& cell);
    bool onArea(qint64 i, qint64 j) const;
    bool onArea(const Vertex& vertex) const;

    void classifyBaseCells();
    bool hasComparisonCrossing(const Point points[4]) const;
    bool comparisonsCanChangeRegion(const Point points[4], const QVector<double> values[4]) const;
    void beginLevel();
    bool splitFits() const;
    bool splitCell(const Cell& cell);
    bool traceCell(const Cell& cell);
    Status traceComparisonCell(const Cell& cell, const Point corners[4]);
    using ComparisonRoots = QVector<std::pair<qsizetype, Point>>;
    Status comparisonEdge(Point a, Point b, bool perimeter, bool closedInside, ComparisonRoots& roots);
    bool pairCrossings(const Cell& cell, const Crossing crossings[], const bool found[], int count,
                       const double samples[], const Point points[], int sampleCount, const int after[],
                       int partner[], bool& star, Point& middle);
    void fillCell(const Crossing crossings[], int count, const double samples[], const Point points[],
                  int sampleCount, const int after[], const int partner[], bool star, const Point& middle);
    Status edgeCrossing(const Vertex& edge, Crossing& crossing);
    Status edgeSplit(const Vertex& edge, Point& split);
    Status halfEdgeCrossing(const Vertex& edge, int half, const Point& split, Crossing& crossing);
    bool hasSplitEdge(const Cell& cell) const;
    // Outside is the end of the last interval where F is not negative, or
    // the zero found. Where a region changes at a pole or a jump, the
    // crossing is found there, with the membership of its point. Exact ends
    // are samples of the grid, where a jump that stays next to one lies at
    // that sample.
    Status findCrossing(Point lo, double flo, Point hi, double fhi, double widthPx, Point& result,
                        Point& outside, std::optional<Membership>& membership, bool exactLo = false,
                        bool exactHi = false, qsizetype comparison = -1);
    // Where the region reaches the edge of the domain, the edge is a crossing
    // too, without a sign change.
    Status findDomainCrossing(Point defined, double fd, Point undefinedEnd, double widthPx, Point& result,
                              Point& outside, DomainEdge& edge, std::optional<Membership>& membership,
                              bool exactDefined = false, bool exactUndefined = false);
    // The membership of the place where the region changes abruptly between
    // lo and hi, which lie within a jump width of each other, from the
    // values of each comparison there and at the first ends of the halving.
    Membership jumpMembership(const Point& firstLo, const Point& firstHi, const Point& lo, const Point& hi,
                              double widthPx) const;
    // The membership of the edge of the domain between a defined point and
    // an undefined one close to it, from the values of each comparison and
    // the sizes of their operands at points farther and farther from the
    // edge.
    Status domainMembership(const Point& defined, const Point& undefinedEnd, Membership& membership);
    // A cell of any level that the check looks at, and how many cells of the
    // first grid lie between it and one the budget still had a check for.
    struct CellCheck {
        int level;
        Cell cell;
        int unchecked;
    };
    void startCheck();
    // Evaluates the next point of the check of a cell, or ends its check.
    // Returns false if it needs a value.
    bool checkCell(const CellCheck& check);
    // Leaves out what the pass found in the cell.
    void failCells(const CellCheck& check);
    // Finds the groups of a few cells on their own.
    void findIslands();
    // Checks such a group. Returns false if it needs a value.
    bool checkIsland(const QVector<Cell>& island);
    // Checks the lines that a pass with larger cells than asked for drew in
    // a traced cell. Returns false if it needs a value.
    bool checkOutline(qsizetype index);
    void finishCheck();
    // Whether the points around a single point of the curve, or left out of
    // it, are what makes it show.
    Status checkTouch(const Cell& candidate, const Point& point, bool strict);
    // Whether the cells of the last level are as small as asked for.
    bool smallCells() const;
    // Whether the samples in and around a cell change so abruptly that they
    // say little about the points between them.
    bool uneven(const Cell& cell) const;
    // Whether the pass fills the point so far, or puts it on the negative
    // side of the curve of an equation, and the level of the cell inside an
    // area that does, or -1.
    bool tracedInside(const Point& point, int* areaLevel = nullptr) const;
    bool isUnresolved(const Cell& cell) const;
    void collectTouchCandidates();
    bool followTouch(const Cell& candidate);
    Status minimize(const Point& origin, const Point& direction, double sign, double ref,
                    double below, double at, double above, double& bestOffset, double& best);
    Status staysAboveZero(const Point& point, double sign, double best, const Point directions[2],
                          const double bends[2], bool& above);
    void linkTouches();
    void addSegment(const Vertex& a, const QPointF& pa, const Vertex& b, const QPointF& pb,
                    Membership membership);
    void assemble();
    void resolveAngularOrigin();
    void assembleSegments(const QVector<Segment>& segments, QVector<QPointF>& curve);
    void collectAreas();

    Viewport m_view{};
    double m_xStep = 0;
    double m_yStep = 0;
    double m_xBaseStep = 0;
    double m_yBaseStep = 0;
    double m_cellPx = fineCellPx;
    int m_level = 0;
    int m_lastLevel = 0;
    qint64 m_i0 = 0;
    qint64 m_i1 = 0;
    qint64 m_j0 = 0;
    qint64 m_j1 = 0;
    Phase m_phase = Phase::Done;
    qsizetype m_index = 0;
    QVector<Cell> m_cells;
    QVector<Cell> m_nextCells;
    QHash<Point, double> m_values;
    // S at each point, for Region::Mixed.
    QHash<Point, double> m_strictValues;
    // Which comparisons of a chain are strict, and what each one is divided
    // by, once the first grid gave it. The values of the first grid until
    // then.
    QVector<bool> m_chainStrict;
    QVector<bool> m_chainConstant;
    QVector<double> m_chainScales;
    QHash<Point, QVector<double>> m_chainBase;
    // How joined conditions combine, and the values of the comparisons of a
    // chain or of joined conditions at each point, as the function gave
    // them, with the sizes of their operands where it gave them.
    PlotLogic m_logic;
    QHash<Point, QVector<double>> m_logicValues;
    QHash<Point, QVector<double>> m_sizes;
    // Whether the relation, the chain or the joined conditions hold, from
    // the state of each comparison.
    PlotLogic m_truth;
    // The areas of each equation of joined conditions, by the cells of the
    // first grid they reach, with how far past them the equation can still
    // hold: a cell of the pass that found them.
    QVector<QHash<std::pair<qint64, qint64>, QVector<QRectF>>> m_equationAreas;
    QSizeF m_equationMargin;
    std::optional<Point> m_request;
    // Whether the request is for the sizes of the operands too.
    bool m_requestSizes = false;
    qsizetype m_evaluations = 0;
    qsizetype m_maxEvaluations = 0;
    // Evaluations before the last split, and how many cells it split.
    qsizetype m_splitStart = 0;
    qsizetype m_splitCells = 0;
    bool m_hasValue = false;
    bool m_incomplete = false;
    bool m_overflow = false;
    bool m_limited = false;
    bool m_precisionLimited = false;
    bool m_polarAngles = false;
    bool m_angularOrigin = false;
    bool m_checkUneven = false;
    bool m_unresolved = false;
    // Where the polygons and segments of each traced cell end, in the order
    // of the cells, and the place of each cell in that order.
    struct TracedEnd {
        qsizetype polygons;
        qsizetype segments;
    };
    QVector<TracedEnd> m_tracedEnds;
    QHash<Cell, qsizetype> m_tracedIndex;
    QVector<CellCheck> m_checks;
    // Parts of cells of the first grid, which wait for all whole ones.
    QVector<CellCheck> m_partChecks;
    QVector<QVector<Cell>> m_islands;
    qsizetype m_island = -1;
    qsizetype m_outline = 0;
    // The cells of the first grid in the check so far, and the cells of the
    // last level that failed it.
    QSet<Cell> m_checkedTiles;
    QSet<Cell> m_failedCells;
    Region m_region = Region::Zero;
    // Cells where the relation holds at all corners, before their centers
    // are checked.
    QVector<Cell> m_areaCandidates;
    // Cells inside areas of solutions, by level.
    QVector<QSet<Cell>> m_areaCells;
    QHash<Vertex, Crossing> m_crossings;
    // Where an edge with the same sign at both ends changes sign, or a NaN
    // point where it does not.
    QHash<Vertex, Point> m_splits;
    // Cells already traced from individual comparisons need no second pass
    // looking for zeros of the combined expression.
    QSet<Cell> m_comparisonCells;
    QHash<std::pair<Point, Point>, std::optional<ComparisonRoots>> m_comparisonEdges;
    QHash<std::pair<Point, qsizetype>, qsizetype> m_comparisonVertices;
    QVector<Segment> m_segments;
    // Samples where F is zero that lines between crossings reach, which
    // need no touch.
    QSet<Cell> m_segmentSamples;
    QVector<Cell> m_candidates;
    QHash<Cell, Touch> m_touches;
    QVector<Cell> m_touchOrder;
    QVector<QPointF> m_curve;
    QVector<QPointF> m_dashedCurve;
    QVector<QRectF> m_areas;
    QVector<QPolygonF> m_polygons;
};

size_t qHash(const ImplicitPlotSampler::Point& point, size_t seed = 0);

#endif
