// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef PLOTTOOLBAR_H
#define PLOTTOOLBAR_H

#include <QWidget>

#include <array>

class PlotCanvas;
class QPushButton;

class PlotToolbar : public QWidget {
    Q_OBJECT

public:
    enum Tool { FitCurves, ResetView, EqualAxes, Trace, Intersections, AxesAndGrid };

    explicit PlotToolbar(PlotCanvas* canvas);
    QPushButton* button(Tool tool) const { return m_buttons[tool]; }
    void updatePosition();

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    PlotCanvas* m_canvas;
    std::array<QPushButton*, AxesAndGrid + 1> m_buttons{};
};

#endif // PLOTTOOLBAR_H
