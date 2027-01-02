// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTSWIDGET_H
#define GUI_PLOTSWIDGET_H

#include "core/evaluator/variable.h"
#include "gui/plots/implicitplotsampler.h"
#include "gui/plots/parametricplotsampler.h"
#include "gui/plots/plotrestriction.h"
#include "gui/plots/plotcanvas.h"
#include "gui/plots/plotchain.h"
#include "gui/plots/plotlogicsampler.h"
#include "gui/plots/plotpolargridfields.h"
#include "gui/plots/plotsampler.h"

#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QPointer>
#include <QTimer>

#include <memory>
#include <optional>

class Evaluator;
class PlotFit;
class PlotToolbar;
class PlotToolTip;
class QCheckBox;
class QGroupBox;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QToolButton;
class QVBoxLayout;

class PlotsWidget : public QWidget {
    Q_OBJECT

public:
    explicit PlotsWidget(QWidget* parent);
    ~PlotsWidget() override;

    void setEvaluator(Evaluator* evaluator, char angleUnit);
    void resumeSampling();
    void restoreState(const QJsonArray& expressions, const QJsonObject& view, int focusedExpression = 0);
    QJsonArray expressions() const;
    QJsonObject viewState() const;
    QLineEdit* currentExpression() const;
    int focusedExpression() const;
    void setToolTipTheme(const ToolTipStyleUtils::PopupTheme& theme);

signals:
    void expressionRowAdded();
    void editStateChanged();
    void focusedExpressionChanged();
    void angleUnitChanged(char angleUnit);
    void expressionsChanged();
    void viewChanged();

protected:
    void hideEvent(QHideEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    friend class TestPlotsUi;

    struct EvaluationState;

    void retranslateToolbar();
    void showAngleUnitDialog();
    bool samplingDeferred() const;
    QPointer<QLineEdit> m_lastExpression;

    struct CachedSample {
        // NaN where the expression has no real value. For an equation, the
        // mantissa of the value, which is y * 10^exponent.
        double y;
        // The evaluator error for a value that cannot be plotted.
        EvaluationError error;
        quint32 pass;
        int exponent = 0;
        // For an inequality chain, the value of each comparison.
        QVector<ImplicitPlotSampler::WideValue> comparisons;
        // For a relation, the size of the larger operand of each comparison,
        // where the sampler asked for it.
        QVector<double> sizes;
        // A function value above zero too small for a double, which y gives
        // as zero. A logarithmic Y axis places it far below its view.
        bool belowDoubleRange = false;
        bool invalidExpression = false;
    };

    // The point of a parametric curve at a value of t, in original
    // coordinates.
    struct ParametricSample {
        PlotParametricCurve::Sample value;
        quint32 pass;
    };

    struct Row {
        QWidget* widget;
        QToolButton* handle;
        QCheckBox* visible;
        // Shows the color of the curve and opens its color menu.
        QToolButton* swatch;
        QLineEdit* expression;
        QToolButton* remove;
        QString error;
        int style;
        QVector<QPointF> samples;
        // The samples trace an equation in x and y instead of a function.
        bool contour = false;
        // Where a relation holds, in plot coordinates: the areas, and the
        // parts of cells along the boundary of an inequality.
        QVector<QRectF> areas;
        QVector<QPolygonF> polygons;
        // The parts of the boundary of an inequality that are not part of its
        // region, and its single points left out, as contour polylines.
        QVector<QPointF> dashedSamples;
        // A note about the curve shown, such as that sampling reached its
        // limit.
        // An error, which shows no curve, comes first.
        QString note;
        quint32 fullSamplePass = 0;
        PlotSampler::UnresolvedIntervals unresolved;
        // The color chosen for the curve, or none for the color of its style.
        QColor color;
        double fillOpacity = PlotCanvas::defaultFillOpacity;
        double lineWidth = PlotCanvas::defaultLineWidth;
        // Values by original X from earlier passes. The sample grid is
        // anchored to the X axis, so panning and zooming reuse most of them.
        // Values do not depend on the scales, so a change of scale only
        // stops reusing them.
        QHash<double, CachedSample> cache;
        // Values of an equation by original point, on a grid anchored to
        // both axes.
        QHash<ImplicitPlotSampler::Point, CachedSample> pointCache;
        // Evaluation time of the rough pass, which the full pass continues.
        qint64 roughTimeNs = 0;
        // A missing value means the edited row has not been evaluated yet.
        std::optional<bool> fitEligible;
        // Points of a parametric curve by t. Its grid of t is the same in
        // every view, so a pan or zoom reuses them all.
        QHash<double, ParametricSample> parametricCache;
        mutable std::optional<PlotEquation> restrictedEquation;
        std::shared_ptr<const PlotRestriction::Result> restriction;
        // The ends of a parametric curve from its last pass, and whether the
        // curve shows them and arrows along it.
        std::optional<PlotCanvas::Endpoint> start;
        std::optional<PlotCanvas::Endpoint> end;
        QVector<PlotCanvas::Endpoint> componentStarts;
        QVector<PlotCanvas::Endpoint> componentEnds;
        QVector<QPointF> isolatedPoints;
        // Pixels per unit of the view whose tests vouch for the lines of a
        // parametric curve, or empty while it shows none.
        QSizeF curveScale;
        bool directionArrows = false;
        bool startPoint = false;
        bool endPoint = false;
        // The interval of t that a curve without one of its own uses, which
        // its tooltip names.
        QString domainHint;
        // A zero revision means the row has no current trace geometry.
        quint64 traceRevision = 0;
        PlotEquation::Kind traceKind = PlotEquation::Kind::Function;
        QVector<double> traceParameters;
        // Revisiting the saved text with Undo restores its variable bindings.
        QString restoredText;
        bool restoredPolarRegion = false;
        bool usesLegacyBindings(const QString& text) const { return !restoredPolarRegion && text == restoredText; }
    };

    void addExpression(bool focus, const QString& text = {}, bool enabled = true, int index = -1);
    void removeExpression(QWidget* widget);
    void moveExpression(int from, int to);
    void setRowTabOrder(int index);
    bool filterMoveHandleEvent(QToolButton* handle, QEvent* event);
    // Up and Down move the focus to the same control of the next row.
    bool focusAdjacentRow(QObject* watched, const QKeyEvent* key);
    int expressionDropIndex(int from, const QPoint& globalPosition) const;
    void updateExpressionDrag();
    void cancelExpressionDrag();
    Row* rowFor(const QWidget* widget);
    void chooseColor(QWidget* widget);
    void setRowAppearance(QWidget* widget, const QColor& color, double fillOpacity, double lineWidth);
    // The arrows and end markers of a parametric or polar curve.
    void setRowCurveOptions(QWidget* widget, bool directionArrows, bool startPoint, bool endPoint);
    // Whether the text is a parametric curve, or, before position, starts a
    // pair of coordinates that is still open.
    bool isParametric(const QString& text, int position = -1) const;
    // Whether the text is a polar curve, or, before position, starts with
    // r =.
    bool isPolar(const QString& text, int position = -1) const;
    PlotEquation parseRow(const Row& row) const;
    // Whether the row has anything to draw.
    static bool drawsSomething(const Row& row);
    void configureRow(Row& row);
    void fitExpressionList();
    void showAxesDialog();
    // Calculates a setting of the plots, which can use the same names as
    // their expressions.
    PlotPolarGridFields::Calculation calculate(const QString& text) const;
    void startFit();
    void fitNextBatch();
    void invalidateFit();
    void updateFitAction();
    void scheduleSampling(int delayMs = 40);
    void clearSampleCaches();
    bool samplingPending() const;
    void sampleNextBatch();
    bool beginSampling(Row& row);
    void setPlotVariable(const QString& name, double value);
    void restoreGlobalY();
    // Leaves rows without curves after a change of scale, since their
    // geometry is in the transformed coordinates of the scales before.
    void clearCurves();
    std::optional<CachedSample> evaluateAt(double x, std::optional<double> y = std::nullopt, bool withSizes = false);
    void noteSample(const CachedSample& sample, bool inRange);
    // The samplers work in transformed coordinates, and expressions in
    // original ones. These take a transformed x, or a transformed point, and
    // evaluate at the original one. A function gives its value transformed,
    // or NaN where the Y axis cannot show it, and an equation its values
    // as they are.
    std::optional<double> sampleAt(double x);
    // The point of a parametric curve at t, transformed, with NaN in a
    // coordinate the axes cannot show.
    std::optional<QPointF> parametricSampleAt(double t);
    bool advanceRestriction(Row& row);
    void sampleRestrictedEndpoint(const Row& row);
    std::optional<QPointF> radialSampleAt(double turn, HNumber* precise = nullptr);
    // Starts sampling the outline of r < f(θ) along rays. With parts, it
    // draws what it can follow of an outline that it cannot follow all over.
    void startRadialRegion(bool parts, qsizetype maxSamples);
    bool radialPartsHelp() const;
    bool advanceRadialRegion(Row& row);
    void finishRadialParts(Row& row);
    // Whether the origin belongs to the region, or true where it is not in
    // view. Nothing if it took too long to tell.
    std::optional<bool> radialOriginIncluded();
    QString parametricError(const PlotParametric& curve) const;
    QString domainError(const PlotParametric::DomainResult& domain, bool polar) const;
    void finishParametricSampling(Row& row);

    // The values of the comparisons of a chain.
    std::optional<ImplicitPlotSampler::Comparisons> comparisonSampleAt(double x, double y, bool withSizes);
    // Takes a point in original coordinates.
    const CachedSample* pointSampleAt(double x, double y, bool inRange, bool withSizes = false);
    QSizeF graphSize() const;
    void limitEquationEvaluations();
    // What the pass of an equation, inequality or joined conditions found.
    struct ImplicitResult {
        QVector<QPointF> curve;
        QVector<QPointF> dashedCurve;
        QVector<QRectF> areas;
        QVector<QPolygonF> polygons;
    };
    void finishRadialRegion(Row& row, ImplicitResult result, bool originIncluded, const QString& note);
    ImplicitResult takeImplicitResult();
    void clearImplicitResults();
    bool implicitAtEnd() const;
    // Whether the pass found anything to draw.
    bool implicitFound() const;
    // What a row shows after its pass: the curve the pass found, the curve
    // shown before, or none.
    enum class Shown { Found, Before, None };
    // Shows the curve found, or none with an error.
    void finishSampling(Row& row, QString error = {});
    // With a curve shown, the message is a note about it, else an error.
    void finishSampling(Row& row, QString message, Shown shown);
    void setRowMessage(Row& row, QString error, QString note = {});
    void setRowDomainHint(Row& row, QString hint);
    void updateRowToolTip(Row& row);
    bool roughSamplesMatchFinerGrid();
    void finishRoughSampling(Row& row, bool completed);
    void updateCurves();
    // Pixels per unit of the view of the current pass.
    QSizeF samplingScale() const;
    // Shows the lines of the parametric curve sampled so far.
    void showParametricCurve(Row& row);
    void updateErrorMessage();
    // Why the polar grid does not show, where it is chosen, or nothing.
    QString gridNote() const;
    void selectCurve(QWidget* focus);

    void setIntersectionMode(bool enabled);
    void cancelIntersections();
    void invalidateIntersections(std::optional<int> row = {});
    void startIntersections();
    void advanceIntersections();
    void updateIntersectionMessage();
    void syncIntersectionLabels();

    PlotTrace::View traceView() const;
    PlotTrace::Geometry traceGeometry(const Row& row) const;
    static bool canTrace(const Row& row);
    const Row* tracedRow(int style) const;
    void syncTrace();
    void clearTraceSelection();
    void invalidateTrace(const Row* changedRow = nullptr);
    void tracePointer(const QPointF& point, bool click);
    void traceRow(const QWidget* widget);
    void stepTrace(int pixels);
    void showTrace(const Row& row, std::optional<PlotTrace::Result> result, bool candidate = false);
    std::optional<PlotTrace::Result> evaluateTrace(const Row& row, const PlotTrace::View& view,
        const PlotTrace::Hit& hit, QDeadlineTimer deadline, std::optional<QPointF> pointer = std::nullopt);

    QPointer<Evaluator> m_sourceEvaluator;
    std::unique_ptr<Evaluator> m_evaluator;
    std::unique_ptr<EvaluationState> m_evaluationState;
    PlotCanvas* m_canvas;
    PlotToolbar* m_toolbar;
    QGroupBox* m_functions;
    QScrollArea* m_scroll;
    QWidget* m_rows;
    QVBoxLayout* m_rowsLayout;
    QWidget* m_dropIndicator;
    QPushButton* m_fitCurves;
    QPushButton* m_reset;
    QPushButton* m_equalAxes;
    QPushButton* m_trace;
    QPushButton* m_intersectionButton;
    QPushButton* m_axisRange;
    QLabel* m_errorMessage;
    QLabel* m_intersectionMessage;
    // Shows the tooltips of the rows and of the messages below them.
    PlotToolTip* m_expressionToolTip;
    QTimer m_intersectionTimer;
    bool m_restartIntersections = false;
    std::unique_ptr<PlotIntersections::Search> m_intersectionSearch;
    QVector<PlotIntersections::Point> m_intersections;
    PlotIntersections::Notices m_intersectionNotices;
    QList<Row> m_expressions;
    QPointer<QToolButton> m_pressedHandle;
    QPoint m_dragStart;
    QPoint m_dragPosition;
    bool m_draggingExpression = false;
    int m_dragScrollStep = 0;
    QTimer m_dragScrollTimer;
    int m_nextStyle = 0;
    int m_selectedStyle = -1;
    int m_tracedStyle = -1;
    int m_traceEvaluatorStyle = -1;
    quint64 m_traceRevision = 0;
    std::optional<PlotTrace::Result> m_tracePosition;
    std::unique_ptr<PlotTrace::Expression> m_traceEvaluator;
    bool m_traceDisplayed = false;
    bool m_traceNeedsRefresh = false;
    std::unique_ptr<PlotFit> m_fit;
    QTimer m_fitTimer;
    QVector<qsizetype> m_fitRows;
    qsizetype m_fitRow = 0;
    bool m_fitRowStarted = false;
    bool m_viewFitted = false;
    // The last fit could have missed a part of a region.
    bool m_fitUncertain = false;
    bool m_applyingFit = false;
    QTimer m_samplingTimer;
    qsizetype m_rowIndex = 0;
    quint32 m_samplingPass = 0;
    bool m_roughPhase = false;
    // The view of the pass in transformed coordinates, and its scales.
    PlotRange m_samplingView;
    PlotScales m_samplingScales;
    // The graph size in pixels decides where curves need more samples.
    QSizeF m_samplingSize;
    PlotSampler m_sampler;
    ImplicitPlotSampler m_implicitSampler;
    PlotEquation::Kind m_sampleKind = PlotEquation::Kind::Function;
    // The row being sampled is a condition in Cartesian or polar coordinates.
    bool m_implicitRow = false;
    // Rows are being restored, so changes are not saved.
    bool m_restoring = false;
    // The row being sampled is an inequality chain, which evaluates each
    // operand on its own.
    bool m_chainRow = false;
    std::unique_ptr<PlotChain> m_chain;
    // The row being sampled joins conditions with and, or, xor or not, or
    // puts parentheses around them.
    bool m_logicRow = false;
    PlotLogicSampler m_logicSampler;
    // The row being sampled is a parametric curve, or a polar one, which
    // takes the same passes.
    bool m_parametricRow = false;
    bool m_polarRow = false;
    bool m_radialRow = false;
    bool m_radialFullTurn = false;
    bool m_radialParts = false;
    std::optional<QPointF> m_radialEndpoint;
    std::optional<ImplicitResult> m_radialResult;
    qsizetype m_radialAttempts = 0;
    // The curve being sampled had no lines for this view when its pass
    // started, so it shows the lines of the pass so far, every so often.
    bool m_curveProgress = false;
    QElapsedTimer m_curveProgressTime;
    ParametricPlotSampler m_parametricSampler;
    std::unique_ptr<PlotParametricCurve> m_parametricCurve;
    std::unique_ptr<PlotRestriction> m_restriction;
    PlotSampler::Viewport m_parametricView;
    qsizetype m_restrictionEndpoint = 0;
    bool m_restrictionPrecisionLimited = false;
    QVector<PlotCanvas::Endpoint> m_componentStarts;
    QVector<PlotCanvas::Endpoint> m_componentEnds;
    QVector<QPointF> m_isolatedPoints;
    // Divides the values of an equation in this pass by one power of ten.
    ImplicitPlotSampler::Scale m_scale;
    // The same for each comparison of a chain, so that one far larger than
    // another keeps its size too.
    QVector<ImplicitPlotSampler::Scale> m_comparisonScales;
    // A global y, which equations replace with their own coordinate.
    std::optional<Variable> m_globalY;
    qint64 m_sampleTimeNs = 0;
    // Evaluation time before this pass of the row, from its rough pass.
    qint64 m_passStartTimeNs = 0;
    // Values this pass evaluated, not found in the cache.
    qsizetype m_passEvaluations = 0;
    QString m_sampleError;
    // An operand of an equation or inequality names a function, variable
    // or unit that does not exist.
    QString m_nameError;
    bool m_hasValue = false;
    // A value in view that the Y axis can show, which a logarithmic axis
    // can only for values above zero.
    bool m_hasShownValue = false;
    bool m_samplingRow = false;
    bool m_functionUsesX = false;
};

#endif
