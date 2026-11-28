// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/expressionpreviewdock.h"

#include "core/mathdsl.h"
#include "core/mathexport.h"
#include "core/regexpatterns.h"
#include "gui/mathpreviewlayout.h"
#include "gui/menustyleutils.h"

#include <QAbstractScrollArea>
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QFontInfo>
#include <QMenu>
#include <QPaintEvent>
#include <QPainter>
#include <QScrollBar>
#include <QStyleOptionFocusRect>

#include <algorithm>
#include <cmath>
#include <functional>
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
        m_lines = std::move(lines);
        m_evaluator = evaluator;
        updateScrollBars();
        viewport()->update();
    }

    bool hasMath() const { return m_evaluator != nullptr && !m_lines.isEmpty(); }
    QString mathMl() const { return hasMath() ? MathExport::expressionMathMl(m_lines, *m_evaluator) : QString(); }
    QString latex() const { return hasMath() ? MathExport::expressionLatex(m_lines, *m_evaluator) : QString(); }

    std::function<void(const QPoint&)> contextMenuRequested;

protected:
    void contextMenuEvent(QContextMenuEvent* event) override
    {
        if (!contextMenuRequested) {
            QAbstractScrollArea::contextMenuEvent(event);
            return;
        }
        contextMenuRequested(event->globalPos());
        event->accept();
    }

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
    QStringList m_lines;
    const Evaluator* m_evaluator = nullptr;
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
    m_preview->contextMenuRequested = [this](const QPoint& globalPos) { showContextMenu(globalPos); };
}

void ExpressionPreviewDock::showContextMenu(const QPoint& globalPos)
{
    // Copy what the active editor holds now, with its session's definitions.
    emit refreshRequested();
    QMenu menu(m_preview);
    QAction* copyMathMl = menu.addAction(tr("Copy as MathML"));
    QAction* copyLatex = menu.addAction(tr("Copy as LaTeX"));
    copyMathMl->setEnabled(m_preview->hasMath());
    copyLatex->setEnabled(m_preview->hasMath());
    connect(copyMathMl, &QAction::triggered, this, [this]() {
        QApplication::clipboard()->setText(m_preview->mathMl(), QClipboard::Clipboard);
    });
    connect(copyLatex, &QAction::triggered, this, [this]() {
        QApplication::clipboard()->setText(m_preview->latex(), QClipboard::Clipboard);
    });
    MenuStyle::apply(&menu);
    menu.exec(globalPos);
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
