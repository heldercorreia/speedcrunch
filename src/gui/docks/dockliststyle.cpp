// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/docks/dockliststyle.h"

#include "core/settings/settings.h"
#include "gui/text/scriptedtext.h"
#include "gui/theme/uiconfig.h"

#include <algorithm>

#include <QAbstractItemView>
#include <QAbstractItemModel>
#include <QDockWidget>
#include <QEvent>
#include <QFrame>
#include <QHeaderView>
#include <QHoverEvent>
#include <QLabel>
#include <QListView>
#include <QMainWindow>
#include <QModelIndex>
#include <QMouseEvent>
#include <QObject>
#include <QPalette>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QTabBar>
#include <QTreeView>
#include <QVector>
#include <QWidget>

namespace {

QColor hoverColorForView(const QAbstractItemView* view)
{
    const QColor themedHover = view->property("dockListHoverBackground").value<QColor>();
    if (themedHover.isValid())
        return themedHover;

    const QPalette palette = view->palette();
    const QColor base = palette.color(QPalette::Base);
    QColor hover = palette.color(QPalette::Highlight);
    if (hover == base)
        hover = base.lightness() < 128 ? base.lighter(135) : base.darker(108);
    return hover;
}

QColor hoverTextColorForView(const QAbstractItemView* view)
{
    const QColor themedText = view->property("dockListHoverForeground").value<QColor>();
    if (themedText.isValid())
        return themedText;

    const QPalette palette = view->palette();
    const QColor text = palette.color(QPalette::HighlightedText);
    return text.isValid() ? text : palette.color(QPalette::Text);
}

QColor selectedColorForView(const QAbstractItemView* view)
{
    const QColor themedSelection = view->property(
        view->hasFocus() ? "dockListActiveSelectionBackground"
                         : "dockListInactiveSelectionBackground").value<QColor>();
    if (themedSelection.isValid())
        return themedSelection;

    return view->palette().color(QPalette::Highlight);
}

QColor selectedTextColorForView(const QAbstractItemView* view)
{
    const QColor themedText = view->property(
        view->hasFocus() ? "dockListActiveSelectionForeground"
                         : "dockListInactiveSelectionForeground").value<QColor>();
    if (themedText.isValid())
        return themedText;

    return view->palette().color(QPalette::HighlightedText);
}

bool columnIsHidden(const QAbstractItemView* view, int column)
{
    const QTreeView* treeView = qobject_cast<const QTreeView*>(view);
    return treeView != nullptr && treeView->isColumnHidden(column);
}

QVector<int> visibleColumnsForIndex(const QAbstractItemView* view, const QModelIndex& index)
{
    QVector<int> columns;
    const QAbstractItemModel* model = view->model();
    if (model == nullptr)
        return columns;

    const int columnCount = model->columnCount(index.parent());
    const QTreeView* treeView = qobject_cast<const QTreeView*>(view);
    const QHeaderView* header = treeView != nullptr ? treeView->header() : nullptr;
    if (header != nullptr && header->count() == columnCount) {
        for (int visualIndex = 0; visualIndex < header->count(); ++visualIndex) {
            const int column = header->logicalIndex(visualIndex);
            if (!columnIsHidden(view, column))
                columns.append(column);
        }
        return columns;
    }

    for (int column = 0; column < columnCount; ++column) {
        if (!columnIsHidden(view, column))
            columns.append(column);
    }
    return columns;
}

QRect rowRectForIndex(const QAbstractItemView* view, const QModelIndex& index)
{
    QRect rowRect;
    for (const int column : visibleColumnsForIndex(view, index)) {
        const QRect cellRect = view->visualRect(index.sibling(index.row(), column));
        if (!cellRect.isEmpty())
            rowRect = rowRect.united(cellRect);
    }

    if (rowRect.isEmpty())
        rowRect = view->visualRect(index);

    return rowRect;
}

bool isFirstVisibleColumnForIndex(const QAbstractItemView* view, const QModelIndex& index)
{
    const QVector<int> columns = visibleColumnsForIndex(view, index);
    if (columns.isEmpty())
        return index.column() == 0;

    return index.column() == columns.first();
}

void fillRoundedRow(QPainter* painter, const QRect& rowRect, const QColor& color)
{
    if (rowRect.isEmpty())
        return;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    painter->drawRoundedRect(QRectF(rowRect).adjusted(1.0, 1.0, -1.0, -1.0),
                             UiConfig::DockHoveredItemCornerRadius,
                             UiConfig::DockHoveredItemCornerRadius);
    painter->restore();
}

class DockListItemDelegate : public QStyledItemDelegate {
public:
    explicit DockListItemDelegate(QAbstractItemView* view)
        : QStyledItemDelegate(view)
        , m_view(view)
    {
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        if (Settings::instance()->dockAppearance == Settings::DockAppearanceSystem) {
            paintItem(painter, option, index);
            return;
        }
        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);
        const bool selected = opt.state & QStyle::State_Selected;
        if (selected) {
            painter->save();
            painter->fillRect(opt.rect, selectedColorForView(m_view));
            painter->restore();
            opt.palette.setColor(QPalette::Text, selectedTextColorForView(m_view));
            opt.palette.setColor(QPalette::WindowText, selectedTextColorForView(m_view));
            opt.palette.setColor(QPalette::HighlightedText, selectedTextColorForView(m_view));
            opt.backgroundBrush = Qt::NoBrush;
            // The selected fill is painted above; suppress style hover/focus backgrounds.
            opt.state &= ~(QStyle::State_Selected | QStyle::State_MouseOver | QStyle::State_HasFocus);
        } else if (index.row() == m_view->property("dockListHoveredRow").toInt()) {
            if (isFirstVisibleColumnForIndex(m_view, index))
                fillRoundedRow(painter, rowRectForIndex(m_view, index), hoverColorForView(m_view));
            opt.palette.setColor(QPalette::Text, hoverTextColorForView(m_view));
            opt.palette.setColor(QPalette::WindowText, hoverTextColorForView(m_view));
            opt.backgroundBrush = Qt::NoBrush;
            opt.state &= ~QStyle::State_MouseOver;
        }
        paintItem(painter, opt, index);
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        if (!usesTreeRowLayout())
            return QStyledItemDelegate::sizeHint(option, index);

        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);
        opt.widget = nullptr;
        return m_view->style()->sizeFromContents(QStyle::CT_ItemViewItem, &opt, QSize(), nullptr);
    }

protected:
    void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        // Measure scripted text by its stand-ins, which the font has.
        if (usesScriptedText())
            option->text = ScriptedText::plain(option->text);
    }

private:
    // The Windows 11 style makes list rows taller and moves their text right,
    // but only when it is given the list view. Leaving the view out makes list
    // rows use the same layout as the tree rows in other docks.
    bool usesTreeRowLayout() const
    {
#ifdef Q_OS_WIN
        return qobject_cast<const QListView*>(m_view) != nullptr;
#else
        return false;
#endif
    }

    bool usesScriptedText() const
    {
        return m_view->property(ScriptedText::ViewProperty).toBool();
    }

    // Draws the item without its text, then draws the text with scripts.
    void paintScriptedItem(QPainter* painter, const QStyleOptionViewItem& option,
                           const QModelIndex& index, const QString& text) const
    {
        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);
        opt.text.clear();
        const QWidget* widget = usesTreeRowLayout() ? nullptr : opt.widget;
        opt.widget = widget;
        const QStyle* style = m_view->style();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, widget);
        // The style only reserves a text rectangle for items with text.
        opt.text = ScriptedText::plain(text);
        // Inset the text like the style does when it draws item text itself.
        const int textMargin = style->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, widget) + 1;
        const QRect textRect = style->subElementRect(QStyle::SE_ItemViewItemText, &opt, widget)
            .adjusted(textMargin, 0, -textMargin, 0);
        if (textRect.isEmpty())
            return;
        const QPalette::ColorGroup group = !(opt.state & QStyle::State_Enabled)
            ? QPalette::Disabled
            : (opt.state & QStyle::State_Active) ? QPalette::Active : QPalette::Inactive;
        const bool selected = opt.state & QStyle::State_Selected;
        const QColor color = opt.palette.color(group,
            selected ? QPalette::HighlightedText : QPalette::Text);
        ScriptedText::draw(painter, textRect, text, opt.font, color,
                           opt.displayAlignment, opt.direction);
    }

    void paintItem(QPainter* painter, const QStyleOptionViewItem& option,
                   const QModelIndex& index) const
    {
        if (usesScriptedText()) {
            const QString text = index.data(Qt::DisplayRole).toString();
            if (ScriptedText::needsLayout(text)) {
                paintScriptedItem(painter, option, index, text);
                return;
            }
        }
        if (!usesTreeRowLayout()) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }

        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);
        opt.widget = nullptr;
        m_view->style()->drawControl(QStyle::CE_ItemViewItem, &opt, painter, nullptr);
    }

    QAbstractItemView* m_view;
};

class DockListCursorFilter : public QObject {
public:
    explicit DockListCursorFilter(QAbstractItemView* view)
        : QObject(view)
        , m_view(view)
    {
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == m_view) {
            if (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut)
                m_view->viewport()->update();
            return QObject::eventFilter(watched, event);
        }

        if (watched != m_view->viewport())
            return QObject::eventFilter(watched, event);

        if (event->type() == QEvent::MouseMove) {
            const QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);
            updateHoveredIndex(m_view->indexAt(mouseEvent->pos()));
        } else if (event->type() == QEvent::HoverMove) {
            const QHoverEvent* hoverEvent = static_cast<QHoverEvent*>(event);
            updateHoveredIndex(m_view->indexAt(hoverEvent->position().toPoint()));
        } else if (event->type() == QEvent::Leave || event->type() == QEvent::HoverLeave) {
            updateHoveredIndex(QModelIndex());
            m_view->viewport()->setCursor(Qt::ArrowCursor);
        } else if (event->type() == QEvent::Resize) {
            const QList<QLabel*> labels = m_view->viewport()->findChildren<QLabel*>(
                QString(), Qt::FindDirectChildrenOnly);
            for (QLabel* label : labels) {
                if (label->property("dockListNoMatchLabel").toBool() && label->isVisible())
                    label->setGeometry(m_view->viewport()->rect());
            }
        }

        return QObject::eventFilter(watched, event);
    }

private:
    void updateHoveredIndex(const QModelIndex& hoveredIndex)
    {
        const int previousHoveredRow = m_view->property("dockListHoveredRow").toInt();
        const int hoveredRow = hoveredIndex.isValid() ? hoveredIndex.row() : -1;
        if (hoveredRow != previousHoveredRow) {
            m_view->setProperty("dockListHoveredRow", hoveredRow);
            updateRow(previousHoveredRow);
            updateRow(hoveredRow);
        }
        m_view->viewport()->setCursor(
            hoveredIndex.isValid() ? Qt::PointingHandCursor : Qt::ArrowCursor);
    }

    void updateRow(int row)
    {
        if (row < 0 || !m_view->model())
            return;

        const QModelIndex rowIndex = m_view->model()->index(row, 0, m_view->rootIndex());
        const QRect rowRect = rowRectForIndex(m_view, rowIndex);
        if (!rowRect.isEmpty())
            m_view->viewport()->update(rowRect.adjusted(-2, -2, 2, 2));
    }

    QAbstractItemView* m_view;
};

class DockListExposureFilter : public QObject {
public:
    DockListExposureFilter(QWidget* content, QDockWidget* dock, QMainWindow* window,
                           const std::function<void()>& refresh)
        : QObject(content)
        , m_content(content)
        , m_window(window)
        , m_refresh(refresh)
    {
        dock->installEventFilter(this);
        QObject::connect(dock, &QDockWidget::visibilityChanged,
                         this, &DockListExposureFilter::watchTabBars);
        watchTabBars();
    }

protected:
    bool eventFilter(QObject*, QEvent* event) override
    {
        if (event->type() == QEvent::Show) {
            watchTabBars();
            refresh();
        }
        return false;
    }

private:
    void watchTabBars()
    {
        // Qt can switch tabs without emitting either dock activation signal
        // when a covered dock already has an on-screen rectangle. Watch the
        // tab selection too, including bars created after the content.
        for (QTabBar* bar : m_window->findChildren<QTabBar*>(QString(), Qt::FindDirectChildrenOnly)) {
            QObject::connect(bar, &QTabBar::currentChanged, this,
                             &DockListExposureFilter::refresh, Qt::UniqueConnection);
        }
    }

    void refresh()
    {
        if (!DockListStyle::shouldDeferPopulation(m_content))
            m_refresh();
    }

    QWidget* m_content;
    QMainWindow* m_window;
    std::function<void()> m_refresh;
};

} // namespace

namespace DockListStyle {

// Docks behind another dock's tab are moved off screen, not hidden, so check
// the main window's dock tab bars. Qt tags each tab with its dock's address.
bool dockIsOffScreen(const QMainWindow* window, QDockWidget* dock)
{
    if (dock->isHidden())
        return true;
    if (dock->isFloating() || window->tabifiedDockWidgets(dock).isEmpty())
        return false;
    const quintptr id = reinterpret_cast<quintptr>(dock);
    for (const QTabBar* bar : window->findChildren<QTabBar*>(QString(), Qt::FindDirectChildrenOnly)) {
        for (int i = 0; i < bar->count(); ++i) {
            if (bar->tabData(i).value<quintptr>() == id)
                return i != bar->currentIndex();
        }
    }
    return false;
}

bool shouldDeferPopulation(const QWidget* content)
{
    auto* dock = qobject_cast<QDockWidget*>(content->parentWidget());
    const auto* window = dock ? qobject_cast<const QMainWindow*>(dock->parentWidget()) : nullptr;
    // Standalone widgets keep their immediate population behavior.
    return window && (!dock->isVisible() || dockIsOffScreen(window, dock));
}

void refreshWhenExposed(QWidget* content, const std::function<void()>& refresh)
{
    auto* dock = qobject_cast<QDockWidget*>(content->parentWidget());
    auto* window = dock ? qobject_cast<QMainWindow*>(dock->parentWidget()) : nullptr;
    if (!window)
        return;
    new DockListExposureFilter(content, dock, window, refresh);
    QObject::connect(dock, &QDockWidget::visibilityChanged, content, [refresh](bool visible) {
        if (visible)
            refresh();
    });
    QObject::connect(dock, &QDockWidget::topLevelChanged, content, [refresh](bool floating) {
        if (floating)
            refresh();
    });
    QObject::connect(window, &QMainWindow::tabifiedDockWidgetActivated, content,
                     [dock, refresh](QDockWidget* active) {
        if (active == dock)
            refresh();
    });
}

int missingColumnsWidth(const QTreeView* view)
{
    const QHeaderView* header = view->header();
    // QTreeView hides the public QAbstractItemView override.
    const QAbstractItemView* itemView = view;
    int contentWidth = 0;
    // Measure the contents instead of the sections, which may be stretched.
    for (int column = 0; column < header->count(); ++column) {
        if (!header->isSectionHidden(column))
            contentWidth += std::max(itemView->sizeHintForColumn(column), header->sectionSizeHint(column));
    }
    return std::max(0, contentWidth - view->viewport()->width());
}

void apply(QAbstractItemView* view)
{
    // The dock already provides a boundary around its content.
    view->setFrameShape(QFrame::NoFrame);
    view->setAlternatingRowColors(false);
    view->setMouseTracking(true);
    view->viewport()->setMouseTracking(true);
    view->viewport()->setAttribute(Qt::WA_Hover, true);
    view->viewport()->setCursor(Qt::ArrowCursor);
    view->setProperty("dockListHoveredRow", -1);
    view->setItemDelegate(new DockListItemDelegate(view));
    DockListCursorFilter* cursorFilter = new DockListCursorFilter(view);
    view->installEventFilter(cursorFilter);
    view->viewport()->installEventFilter(cursorFilter);
}

void showCenteredNoMatchLabel(QAbstractItemView* view, QLabel* label)
{
    if (label->parentWidget() != view->viewport())
        label->setParent(view->viewport());
    const QColor foreground = view->palette().color(QPalette::Text);
    QPalette palette = label->palette();
    palette.setColor(QPalette::WindowText, foreground);
    palette.setColor(QPalette::Text, foreground);
    label->setPalette(palette);
    label->setStyleSheet(QStringLiteral("QLabel { background: transparent; color: %1; }")
                             .arg(foreground.name()));
    label->setProperty("dockListNoMatchLabel", true);
    label->setAttribute(Qt::WA_TransparentForMouseEvents);
    label->setGeometry(view->viewport()->rect());
    label->show();
    label->raise();
}

} // namespace DockListStyle
