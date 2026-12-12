// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/editor/constantcompletion.h"

#include "core/evaluator/constants.h"
#include "base/unicodechars.h"
#include "gui/docks/constantbrowserutils.h"
#include "gui/docks/dockliststyle.h"
#include "gui/editor/editor.h"
#include "gui/editor/editorcompletionpopup.h"
#include "gui/theme/lineeditstyleutils.h"
#include "gui/theme/menustyleutils.h"
#include "gui/theme/oklchutils.h"
#include "gui/text/scriptedtext.h"
#include "gui/editor/syntaxhighlighter.h"
#include "gui/theme/themedlineedit.h"
#include "gui/theme/tooltipstyleutils.h"
#include "gui/theme/uiconfig.h"

#include <QApplication>
#include <QFont>
#include <QFrame>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QTextLayout>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {
constexpr int constantUnitRole = Qt::UserRole + 1;

class ConstantCompletionDelegate : public QStyledItemDelegate {
public:
    ConstantCompletionDelegate(SyntaxHighlighter* highlighter, QObject* parent)
        : QStyledItemDelegate(parent), m_highlighter(highlighter)
    {
        Q_ASSERT(m_highlighter);
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        QStyleOptionViewItem item(option);
        initStyleOption(&item, index);
        // Keep the full text area for the name and unit we draw below.
        item.showDecorationSelected = true;
        item.text.clear();
        const QStyle* style = item.widget ? item.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &item, painter, item.widget);
        const QRect textRect = style->subElementRect(QStyle::SE_ItemViewItemText, &item, item.widget);
        if (textRect.isEmpty())
            return;

        const QPalette::ColorGroup group = !(item.state & QStyle::State_Enabled)
            ? QPalette::Disabled : (item.state & QStyle::State_Active) ? QPalette::Active : QPalette::Inactive;
        const bool selected = item.state & QStyle::State_Selected;
        const QColor foreground = item.palette.color(group, selected ? QPalette::HighlightedText : QPalette::Text);
        // The scheme's unit color suits the editor background, which can differ
        // from the popup's, e.g. a dark scheme in a light system popup.
        const QColor background = item.palette.color(group, selected ? QPalette::Highlight : QPalette::Base);
        const QColor unitColor = legibleForegroundForBackground(
            background, m_highlighter->colorForRole(ColorScheme::Unit),
            UiConfig::SecondaryTextMinimumContrast);
        QFont unitFont(item.font);
        if (unitFont.pointSizeF() > 0)
            unitFont.setPointSizeF(unitFont.pointSizeF() * 0.93);
        else if (unitFont.pixelSize() > 0)
            unitFont.setPixelSize(qMax(1, qRound(unitFont.pixelSize() * 0.93)));

        const QString name = index.data(Qt::DisplayRole).toString();
        const QString rawUnit = index.data(constantUnitRole).toString();
        const QString unit = ScriptedText::elided(rawUnit, unitFont, textRect.width() / 2);
        const QString gap = unit.isEmpty() ? QString() : QStringLiteral("    ");
        const qreal unitWidth = ScriptedText::width(unit, unitFont)
            + item.fontMetrics.horizontalAdvance(gap);
        const QString displayName = ScriptedText::elided(name, item.font,
                                                         qMax<qreal>(0, textRect.width() - unitWidth));
        // Draw scripts such as "μ₀" with the popup's own font.
        QString text;
        QList<QTextLayout::FormatRange> formats;
        ScriptedText::append(displayName, QTextCharFormat(), item.font, &text, &formats);
        if (!unit.isEmpty()) {
            // Isolate the unit so mixed-direction names do not reorder its symbols.
            text += gap + UnicodeChars::LeftToRightIsolate;
            QTextCharFormat unitFormat;
            unitFormat.setFont(unitFont);
            unitFormat.setForeground(unitColor);
            ScriptedText::append(unit, unitFormat, unitFont, &text, &formats);
            text += UnicodeChars::PopDirectionalIsolate;
        }
        if (text.isEmpty())
            return;
        QTextLayout layout(text, item.font);
        QTextOption textOption;
        textOption.setTextDirection(item.direction);
        textOption.setAlignment(QStyle::visualAlignment(item.direction, Qt::AlignLeft));
        textOption.setWrapMode(QTextOption::NoWrap);
        layout.setTextOption(textOption);
        layout.setFormats(formats);
        layout.beginLayout();
        QTextLine line = layout.createLine();
        line.setLineWidth(textRect.width());
        layout.endLayout();
        painter->save();
        painter->setClipRect(textRect, Qt::IntersectClip);
        painter->setPen(foreground);
        layout.draw(painter, QPointF(textRect.left(), textRect.top() + (textRect.height() - line.height()) / 2));
        painter->restore();
    }

protected:
    void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        // Measure scripted names by their stand-ins, which the font has.
        option->text = ScriptedText::plain(option->text);
    }

private:
    SyntaxHighlighter* m_highlighter;
};
} // namespace

ConstantCompletion::ConstantCompletion(Editor* editor)
    : QObject(editor)
    , m_editor(editor)
{
    m_popup = new CompletionPopup<QFrame>;
    m_popup->setObjectName(QStringLiteral("constantCompletionPopup"));
    m_popup->setParent(editor, Qt::Popup | Qt::FramelessWindowHint);
    m_popup->setAttribute(Qt::WA_NoMouseReplay, true);
#ifdef Q_OS_MACOS
    // See-through, so the system style can draw smooth rounded corners.
    m_popup->setAttribute(Qt::WA_TranslucentBackground, true);
#endif
    m_popup->setFrameStyle(QFrame::NoFrame);
    m_popup->setAutoFillBackground(true);

    m_search = new ThemedLineEdit(m_popup);
    m_search->setObjectName(QStringLiteral("constantCompletionSearch"));
    m_search->setPlaceholderText(tr("Search constants"));
    m_search->setAccessibleName(tr("Search constants"));
    m_search->setClearButtonEnabled(true);
    m_popup->setFocusProxy(m_search);

    m_constantWidget = new QTreeWidget(m_popup);
    m_constantWidget->setObjectName(QStringLiteral("constantCompletionConstantsPopup"));
    m_constantWidget->setFrameShape(QFrame::NoFrame);
    m_constantWidget->setColumnCount(1);
    m_constantWidget->header()->hide();
    m_constantWidget->setItemDelegate(new ConstantCompletionDelegate(editor->findChild<SyntaxHighlighter*>(), m_constantWidget));
    m_constantWidget->setRootIsDecorated(false);
    m_constantWidget->setEditTriggers(QTreeWidget::NoEditTriggers);
    m_constantWidget->setSelectionBehavior(QTreeWidget::SelectRows);
    m_constantWidget->setSelectionMode(QTreeWidget::SingleSelection);
    m_constantWidget->setMouseTracking(true);
    m_constantWidget->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);

    m_noMatchLabel = new QLabel(tr("No match found"), m_popup);
    m_noMatchLabel->setAlignment(Qt::AlignCenter);
    m_noMatchLabel->hide();

    auto* layout = new QVBoxLayout(m_popup);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);
    layout->addWidget(m_search);
    layout->addWidget(m_constantWidget, 1);
    QWidget::setTabOrder(m_search, m_constantWidget);

    connect(m_search, &QLineEdit::textChanged, this, &ConstantCompletion::filter);
    connect(m_constantWidget, &QTreeWidget::itemClicked, this, &ConstantCompletion::doneCompletion);
    filter();

    const int rowHeight = qMax(m_constantWidget->sizeHintForRow(0), m_constantWidget->fontMetrics().height());
    m_popupSize = QSize(qMax(480, m_search->fontMetrics().horizontalAdvance(QLatin1Char('M')) * 48),
                       rowHeight * 7 + m_search->sizeHint().height() + 22);
    // Let the compositor shorten the list on small outputs.
    layout->setSizeConstraint(QLayout::SetNoConstraint);
    m_constantWidget->setMinimumSize(0, 0);
    m_popup->resize(m_popupSize);
    m_search->installEventFilter(this);
    m_constantWidget->installEventFilter(this);
    m_constantWidget->viewport()->installEventFilter(this);
    m_popup->installEventFilter(this);
}

ConstantCompletion::~ConstantCompletion()
{
    m_popup->removeEventFilter(this);
    delete m_popup;
}

bool ConstantCompletion::isVisible() const
{
    return m_popup->isVisible();
}

void ConstantCompletion::setThemeColors(const QColor& background,
                                        const QColor& foreground,
                                        const QColor& scrollbarThumb,
                                        const QColor& scrollbarThumbForeground,
                                        const QColor& selectedRow,
                                        const QColor& selectedRowForeground,
                                        const QColor& outline,
                                        int cornerRadius,
                                        const QColor& searchButtonFill,
                                        const QColor& searchButtonCross)
{
    m_backgroundColor = background;
    m_foregroundColor = foreground;
    m_scrollbarThumbColor = scrollbarThumb;
    m_scrollbarThumbForegroundColor = scrollbarThumbForeground;
    m_selectedRowColor = selectedRow;
    m_selectedRowForegroundColor = selectedRowForeground;
    m_outlineColor = outline;
    m_cornerRadius = cornerRadius;
    m_searchButtonFill = searchButtonFill.isValid() ? searchButtonFill : foreground;
    m_searchButtonCross = searchButtonCross.isValid() ? searchButtonCross : background;
    applyThemeColors();
}

void ConstantCompletion::applyThemeColors()
{
    if (!m_backgroundColor.isValid() || !m_foregroundColor.isValid()) {
        // Leave the popup, search field and list to the system style.
        m_popup->setFrameShape(m_cornerRadius > 0 ? QFrame::NoFrame : QFrame::StyledPanel);
        m_popup->setStyleSheet(QString());
        m_popup->setPalette(MenuStyle::systemPalette(m_popup));
        m_search->setStyleSheet(QString());
        m_search->setPalette(MenuStyle::systemPalette(m_search));
        static_cast<ThemedLineEdit*>(m_search)->setCursorColor(QColor());
        updateSearchClearButton(m_search->hasFocus());
        ToolTipStyleUtils::applyTreePopupTheme(m_constantWidget, {});
        m_constantWidget->setFrameShape(QFrame::NoFrame);
        ToolTipStyleUtils::setSmoothPopupCorners(m_popup, m_cornerRadius);
        return;
    }

    m_popup->setFrameShape(QFrame::NoFrame);
    ToolTipStyleUtils::setSmoothPopupCorners(m_popup, 0);

    QPalette palette = m_popup->palette();
    for (const QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        palette.setColor(group, QPalette::Window, m_backgroundColor);
        palette.setColor(group, QPalette::WindowText, m_foregroundColor);
        palette.setColor(group, QPalette::Base, m_backgroundColor);
        palette.setColor(group, QPalette::Text, m_foregroundColor);
        palette.setColor(group, QPalette::PlaceholderText, m_foregroundColor);
        palette.setColor(group, QPalette::Button, m_backgroundColor);
        palette.setColor(group, QPalette::ButtonText, m_foregroundColor);
        palette.setColor(group, QPalette::Highlight, m_selectedRowColor);
        palette.setColor(group, QPalette::HighlightedText, m_selectedRowForegroundColor);
    }
    m_popup->setPalette(palette);
    m_search->setPalette(palette);
    m_popup->setStyleSheet(QStringLiteral(
        "QFrame#constantCompletionPopup { background: %1; border: %2px solid %3; border-radius: %4px; }")
        .arg(m_backgroundColor.name()).arg(UiConfig::PopupOutlineStrokeWidth)
        .arg(m_outlineColor.name()).arg(m_cornerRadius));
    static_cast<ThemedLineEdit*>(m_search)->setCursorColor(m_searchButtonFill);
    const int focusInset = UiConfig::OutlineStrokeWidth - 1;
    m_search->setStyleSheet(QStringLiteral(
        "QLineEdit { background: %1; color: %2; border: 1px solid %3;"
        " border-radius: %4px; padding: %11px %12px; selection-background-color: %5; selection-color: %6; }"
        "QLineEdit:focus { border: %7px solid %8; padding: %9px %10px; }")
        .arg(m_backgroundColor.name(), m_foregroundColor.name(), m_outlineColor.name())
        .arg(UiConfig::ControlCornerRadius)
        .arg(m_selectedRowColor.name(), m_selectedRowForegroundColor.name())
        .arg(UiConfig::OutlineStrokeWidth).arg(m_searchButtonFill.name())
        .arg(UiConfig::ConstantSearchVerticalPadding - focusInset)
        .arg(UiConfig::ConstantSearchHorizontalPadding - focusInset)
        .arg(UiConfig::ConstantSearchVerticalPadding)
        .arg(UiConfig::ConstantSearchHorizontalPadding));

    updateSearchClearButton(m_search->hasFocus());

    ToolTipStyleUtils::applyTreePopupTheme(m_constantWidget,
        {m_backgroundColor, m_foregroundColor,
         m_scrollbarThumbColor, m_scrollbarThumbForegroundColor,
         m_selectedRowColor, m_selectedRowForegroundColor, m_outlineColor, m_cornerRadius});
    m_constantWidget->setStyleSheet(m_constantWidget->styleSheet() + QStringLiteral(
        "QTreeWidget { border: 0; border-radius: 0; }"
        "QTreeWidget::item { padding: 5px 6px; border-radius: 3px; }"));
}

void ConstantCompletion::updateSearchClearButton(bool focused)
{
    if (!m_backgroundColor.isValid() || !m_foregroundColor.isValid()) {
        LineEditStyleUtils::restoreClearButton(m_search);
        return;
    }
    LineEditStyleUtils::applyClearButtonColors(m_search,
        focused ? m_searchButtonFill : m_backgroundColor,
        focused ? m_searchButtonCross : m_foregroundColor);
}

void ConstantCompletion::filter()
{
    m_constantWidget->clear();
    const auto& constants = Constants::instance()->list();
    for (const Constant& constant : constants) {
        if (!ConstantBrowserUtils::matches(constant, m_search->text()))
            continue;
        auto* item = new QTreeWidgetItem(m_constantWidget,
            {constant.name});
        const QString unit = ConstantBrowserUtils::unit(constant);
        item->setData(0, constantUnitRole, unit);
        item->setData(0, Qt::AccessibleTextRole,
                      unit.isEmpty() ? constant.name : constant.name + QLatin1Char(' ') + unit);
        item->setData(0, Qt::UserRole, ConstantBrowserUtils::expression(constant));
        // Rich text draws scripts such as "μ₀" with the tooltip's own font.
        const QString tip = ScriptedText::toHtml(constant.name) + QLatin1String("<br>")
            + constant.value.toHtmlEscaped()
            + (unit.isEmpty() ? QString() : QLatin1Char(' ') + ScriptedText::toHtml(unit));
        item->setToolTip(0, tip);
    }
    m_constantWidget->sortItems(0, Qt::AscendingOrder);
    m_constantWidget->setCurrentItem(m_constantWidget->topLevelItem(0));
    m_noMatchLabel->hide();
    if (m_constantWidget->topLevelItemCount() == 0)
        DockListStyle::showCenteredNoMatchLabel(m_constantWidget, m_noMatchLabel);
}

void ConstantCompletion::restoreEditorFocus()
{
    m_editor->window()->activateWindow();
    emit m_editor->constantSearchFocusRequested();
    m_editor->setFocus(Qt::OtherFocusReason);
}

bool ConstantCompletion::eventFilter(QObject* object, QEvent* event)
{
    if (event->type() == QEvent::ShortcutOverride && m_popup->isVisible()) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        switch (keyEvent->key()) {
        case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Tab: case Qt::Key_Backtab:
        case Qt::Key_Escape: case Qt::Key_Up: case Qt::Key_Down:
        case Qt::Key_Home: case Qt::Key_End: case Qt::Key_PageUp: case Qt::Key_PageDown:
            event->accept();
            return true;
        default:
            break;
        }
    }
    if (object == m_constantWidget->viewport() && event->type() == QEvent::Resize
        && m_constantWidget->topLevelItemCount() == 0) {
        DockListStyle::showCenteredNoMatchLabel(m_constantWidget, m_noMatchLabel);
    }
    if (object == m_popup) {
        if (event->type() == QEvent::Show || event->type() == QEvent::Hide)
            emit visibilityChanged();
        if (event->type() == QEvent::Hide && !m_finishing)
            emit canceledCompletion();
        return false;
    }
    if (object == m_search && (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut)) {
        updateSearchClearButton(event->type() == QEvent::FocusIn);
    }
    if (event->type() != QEvent::KeyPress)
        return false;

    auto* keyEvent = static_cast<QKeyEvent*>(event);
    const int key = keyEvent->key();
    if (key == Qt::Key_Escape) {
        m_popup->hide();
        restoreEditorFocus();
        return true;
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter
        || (key == Qt::Key_Tab && keyEvent->modifiers() == Qt::NoModifier)) {
        doneCompletion();
        return true;
    }
    if (object == m_search && (key == Qt::Key_Up || key == Qt::Key_Down)) {
        ConstantBrowserUtils::moveSelection(m_constantWidget, key);
        return true;
    }
    const bool editsSearch = (!keyEvent->text().isEmpty() && keyEvent->text().front().isPrint())
        || key == Qt::Key_Backspace || key == Qt::Key_Delete;
    if (object == m_constantWidget && editsSearch
        && !(keyEvent->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
        m_search->setFocus();
        QApplication::sendEvent(m_search, event);
        return true;
    }
    return false;
}

void ConstantCompletion::doneCompletion()
{
    const auto* item = m_constantWidget->currentItem();
    if (!item || m_finishing)
        return;
    const QString expression = item->data(0, Qt::UserRole).toString();
    m_finishing = true;
    CompletionPopupUtils::holdMouseSelection(m_editor);
    m_popup->hide();
    emit selectedCompletion(expression);
    restoreEditorFocus();
}

void ConstantCompletion::showCompletion()
{
    m_finishing = false;
    applyThemeColors();
    m_popup->ensurePolished();
    const int rowHeight = qMax(m_constantWidget->sizeHintForRow(0), m_constantWidget->fontMetrics().height());
    m_popupSize.setHeight(rowHeight * 7 + m_search->sizeHint().height() + 22);
    m_popup->preparePlacement(m_editor, m_editor->textCursor(), m_popupSize, m_cornerRadius);
    const QRect geometry = CompletionPopupUtils::geometry(m_editor, m_editor->textCursor(), m_popupSize);
    if (!geometry.isValid()) {
        emit canceledCompletion();
        return;
    }
    m_popup->setGeometry(geometry);
    ToolTipStyleUtils::applyRoundedPopupMask(m_popup, m_cornerRadius);
    m_popup->show();
    m_search->setFocus(Qt::PopupFocusReason);
}
