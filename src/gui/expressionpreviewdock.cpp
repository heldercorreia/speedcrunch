// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/expressionpreviewdock.h"

#include "core/mathdsl.h"
#include "core/regexpatterns.h"
#include "gui/mathpreviewlayout.h"

#include <QAbstractScrollArea>
#include <QFontInfo>
#include <QPaintEvent>
#include <QPainter>
#include <QScrollBar>
#include <QStyleOptionFocusRect>

#include <algorithm>
#include <cmath>
#include <utility>

class ExpressionPreviewView : public QAbstractScrollArea
{
public:
    explicit ExpressionPreviewView(QWidget* parent)
        : QAbstractScrollArea(parent)
    {
        setFrameShape(QFrame::NoFrame);
        setLayoutDirection(Qt::LeftToRight);
    }

    QSize sizeHint() const override { return {380, 126}; }
    QSize minimumSizeHint() const override { return {96, 88}; }

    void setExpression(const QString& source, const Evaluator* evaluator)
    {
        QStringList lines;
        for (QString line : source.split(RegExpPatterns::lineBreak())) {
            const qsizetype comment = line.indexOf(MathDsl::CommentSep);
            if (comment >= 0)
                line.truncate(comment);
            line = line.trimmed();
            if (!line.isEmpty())
                lines.append(std::move(line));
        }

        if (evaluator != nullptr && !lines.isEmpty()) {
            const int size = std::max(22, qRound(QFontInfo(font()).pixelSize() * 1.5));
            m_layout = std::make_unique<MathPreview::Layout>(lines, *evaluator, font(), size);
        } else {
            m_layout.reset();
        }
        setAccessibleDescription(lines.join(QLatin1Char('\n')));
        updateScrollBars();
        viewport()->update();
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QAbstractScrollArea::resizeEvent(event);
        updateScrollBars();
    }

    void paintEvent(QPaintEvent* event) override
    {
        QPainter painter(viewport());
        const QPalette colors = palette();
        painter.fillRect(event->rect(), colors.brush(QPalette::Base));
        if (m_layout) {
            const QSizeF content = m_layout->size();
            const qreal x = std::max<qreal>(Padding, (viewport()->width() - content.width()) / 2)
                - horizontalScrollBar()->value();
            const qreal y = std::max<qreal>(Padding, (viewport()->height() - content.height()) / 2)
                - verticalScrollBar()->value();
            painter.setPen(colors.color(QPalette::Text));
            painter.setRenderHint(QPainter::TextAntialiasing);
            m_layout->paint(painter, QPointF(x, y));
        }
        if (hasFocus()) {
            QStyleOptionFocusRect option;
            option.initFrom(viewport());
            option.rect = viewport()->rect().adjusted(2, 2, -2, -2);
            option.state |= QStyle::State_HasFocus;
            option.backgroundColor = colors.color(QPalette::Base);
            style()->drawPrimitive(QStyle::PE_FrameFocusRect, &option, &painter, viewport());
        }
    }

private:
    void updateScrollBars()
    {
        const QSizeF content = m_layout ? m_layout->size() : QSizeF(0, 0);
        const int width = m_layout ? int(std::ceil(content.width())) + 2 * Padding : 0;
        const int height = m_layout ? int(std::ceil(content.height())) + 2 * Padding : 0;
        horizontalScrollBar()->setPageStep(viewport()->width());
        horizontalScrollBar()->setRange(0, std::max(0, width - viewport()->width()));
        verticalScrollBar()->setPageStep(viewport()->height());
        verticalScrollBar()->setRange(0, std::max(0, height - viewport()->height()));
    }

    static constexpr int Padding = 12;
    std::unique_ptr<MathPreview::Layout> m_layout;
};

ExpressionPreviewDock::ExpressionPreviewDock(QWidget* parent)
    : DockWidget(parent)
    , m_preview(new ExpressionPreviewView(this))
{
    setObjectName(QStringLiteral("ExpressionPreviewDock"));
    setWindowTitle(tr("Expression Preview"));
    m_preview->setAccessibleName(tr("Expression Preview"));
    setWidget(m_preview);
    m_refresh.setSingleShot(true);
    connect(&m_refresh, &QTimer::timeout, this, [this]() {
        if (isVisible())
            emit refreshRequested();
    });
    connect(this, &QDockWidget::visibilityChanged, this, &ExpressionPreviewDock::scheduleRefresh);
}

void ExpressionPreviewDock::scheduleRefresh()
{
    if (isVisible() && !m_refresh.isActive())
        m_refresh.start();
}

void ExpressionPreviewDock::setExpression(const QString& source, const Evaluator* evaluator)
{
    m_preview->setExpression(source, evaluator);
}

void ExpressionPreviewDock::changeEvent(QEvent* event)
{
    DockWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        setWindowTitle(tr("Expression Preview"));
        m_preview->setAccessibleName(windowTitle());
    } else if (event->type() == QEvent::FontChange || event->type() == QEvent::ScreenChangeInternal) {
        scheduleRefresh();
    }
}
