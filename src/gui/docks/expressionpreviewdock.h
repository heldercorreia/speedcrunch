// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GUI_EXPRESSIONPREVIEWDOCK_H
#define GUI_EXPRESSIONPREVIEWDOCK_H

#include "gui/docks/dockwidget.h"

#include <QTimer>

class Evaluator;
class ExpressionPreviewView;

class ExpressionPreviewDock : public DockWidget
{
    Q_OBJECT

public:
    explicit ExpressionPreviewDock(QWidget* parent = nullptr);

    void scheduleRefresh();
    void setExpression(const QString& source, const Evaluator* evaluator);

signals:
    void refreshRequested();

protected:
    void changeEvent(QEvent* event) override;

private:
    void showContextMenu(const QPoint& globalPos);

    ExpressionPreviewView* m_preview;
    QTimer m_refresh;
};

#endif
