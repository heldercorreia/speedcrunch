// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_PLOTSWIDGET_H
#define GUI_PLOTSWIDGET_H

#include "gui/plotcanvas.h"

#include <QHash>
#include <QJsonArray>
#include <QPointer>
#include <QTimer>

#include <limits>
#include <memory>
#include <optional>

class Evaluator;
class QCheckBox;
class QComboBox;
class QGroupBox;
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
    void restoreState(const QJsonArray& expressions, const QJsonObject& view);
    QJsonArray expressions() const;
    QJsonObject viewState() const;

signals:
    void expressionRowAdded();
    void expressionsChanged();
    void viewChanged();

protected:
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct EvaluationState;

    struct SampleInterval {
        QPointF left;
        QPointF right;
        // The change across the interval this one was split from.
        double parentChange = std::numeric_limits<double>::quiet_NaN();
    };

    struct CachedSample {
        double y;
        // The evaluator error for a value that cannot be plotted.
        QString error;
        quint32 pass;
    };

    struct Row {
        QWidget* widget;
        QCheckBox* visible;
        QLabel* swatch;
        QLineEdit* expression;
        QToolButton* remove;
        QString error;
        int style;
        QVector<QPointF> samples;
        // Values by X from earlier passes. The sample grid is anchored to the
        // X axis, so panning and zooming reuse most of them.
        QHash<double, CachedSample> cache;
        // Evaluation time of the rough pass, which the full pass continues.
        qint64 roughTimeNs = 0;
    };

    void addExpression(bool focus, const QString& text = {}, bool enabled = true);
    void removeExpression(QWidget* widget);
    void configureRow(Row& row);
    void fitExpressionList();
    void showAxisRangeDialog();
    void scheduleSampling(int delayMs = 40);
    void clearSampleCaches();
    bool samplingPending() const;
    void sampleNextBatch();
    bool beginSampling(Row& row);
    std::optional<CachedSample> evaluateAt(double x);
    std::optional<QPointF> sampleAt(double x);
    bool sampleInterval();
    void finishSampling(Row& row, QString error = {});
    void setRowError(Row& row, QString error);
    bool roughSamplesMatchFinerGrid();
    void finishRoughSampling(Row& row, bool completed);
    void updateCurves();
    void updateErrorMessage();
    void selectCurve(QWidget* focus);

    QPointer<Evaluator> m_sourceEvaluator;
    std::unique_ptr<Evaluator> m_evaluator;
    std::unique_ptr<EvaluationState> m_evaluationState;
    PlotCanvas* m_canvas;
    QGroupBox* m_functions;
    QScrollArea* m_scroll;
    QWidget* m_rows;
    QVBoxLayout* m_rowsLayout;
    QPushButton* m_add;
    QPushButton* m_reset;
    QPushButton* m_axisRange;
    QLabel* m_gridLabel;
    QComboBox* m_grid;
    QLabel* m_errorMessage;
    QList<Row> m_expressions;
    int m_nextStyle = 0;
    int m_selectedStyle = -1;
    QTimer m_samplingTimer;
    qsizetype m_rowIndex = 0;
    quint32 m_samplingPass = 0;
    bool m_roughPhase = false;
    PlotRange m_samplingRange;
    QVector<QPointF> m_pendingSamples;
    QVector<SampleInterval> m_pendingIntervals;
    double m_sampleStep = 0;
    double m_sampleIndex = 0;
    double m_lastSampleIndex = 0;
    int m_refinements = 0;
    int m_jumpRefinements = 0;
    qint64 m_sampleTimeNs = 0;
    QString m_sampleError;
    bool m_hasValue = false;
    bool m_samplingRow = false;
};

#endif
