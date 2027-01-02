// SPDX-FileCopyrightText: 2014-2016, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/docks/userfunctionlistwidget.h"

#include "core/evaluator/evaluator.h"
#include "base/startupdiagnostics.h"
#include "gui/display/displayformatutils.h"
#include "gui/docks/dockliststyle.h"
#include "gui/theme/themedlineedit.h"
#include "gui/theme/uiconfig.h"
#include "core/settings/settings.h"
#include "base/unicodechars.h"

#include <QtCore/QEvent>
#include <QtCore/QTimer>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QShortcut>
#include <QTreeWidget>
#include <QVBoxLayout>


UserFunctionListWidget::UserFunctionListWidget(QWidget* parent)
    : QWidget(parent)
    , m_filterTimer(new QTimer(this))
    , m_userFunctions(new QTreeWidget(this))
    , m_noMatchLabel(new QLabel(m_userFunctions))
    , m_searchFilter(new ThemedLineEdit(this))
    , m_evaluator(Evaluator::instance())
    , m_pendingRefresh(false)
{
    constexpr int kSearchRowHorizontalPadding = 8;

    m_filterTimer->setInterval(500);
    m_filterTimer->setSingleShot(true);

    m_userFunctions->setAutoScroll(true);
    m_userFunctions->setColumnCount(3);
    m_userFunctions->setEditTriggers(QTreeWidget::NoEditTriggers);
    m_userFunctions->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_userFunctions->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_userFunctions->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_userFunctions->setRootIsDecorated(false);
    m_userFunctions->setSelectionBehavior(QTreeWidget::SelectRows);
    DockListStyle::apply(m_userFunctions);

    m_noMatchLabel->setAlignment(Qt::AlignCenter);
    m_noMatchLabel->adjustSize();
    m_noMatchLabel->hide();
    m_searchFilter->setClearButtonEnabled(true);

    QWidget* searchBox = new QWidget(this);
    QHBoxLayout* searchLayout = new QHBoxLayout;
    searchLayout->addWidget(m_searchFilter);
    searchLayout->setContentsMargins(kSearchRowHorizontalPadding,
                                     UiConfig::DockSearchRowVerticalPadding,
                                     kSearchRowHorizontalPadding,
                                     UiConfig::DockSearchRowVerticalPadding);
    searchBox->setLayout(searchLayout);

    QVBoxLayout* layout = new QVBoxLayout;
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(searchBox);
    layout->addWidget(m_userFunctions);
    setLayout(layout);

    QMenu* contextMenu = new QMenu(m_userFunctions);
    m_insertAction = new QAction("", contextMenu);
    m_editAction = new QAction("", contextMenu);
    m_deleteAction = new QAction("", contextMenu);
    m_deleteAllAction = new QAction("", contextMenu);
    m_userFunctions->setContextMenuPolicy(Qt::ActionsContextMenu);
    m_userFunctions->addAction(m_insertAction);
    m_userFunctions->addAction(m_editAction);
    m_userFunctions->addAction(m_deleteAction);
    m_userFunctions->addAction(m_deleteAllAction);

    QWidget::setTabOrder(m_searchFilter, m_userFunctions);
    setFocusProxy(m_searchFilter);

    retranslateText();

    connect(m_filterTimer, &QTimer::timeout, this, &UserFunctionListWidget::updateList);
    connect(m_searchFilter, &QLineEdit::textChanged, this, &UserFunctionListWidget::triggerFilter);
    connect(m_userFunctions, &QTreeWidget::itemActivated, this, &UserFunctionListWidget::activateItem);
    connect(m_insertAction, &QAction::triggered, this, &UserFunctionListWidget::activateItem);
    connect(m_editAction, &QAction::triggered, this, &UserFunctionListWidget::editItem);
    connect(m_deleteAction, &QAction::triggered, this, &UserFunctionListWidget::deleteItem);
    connect(m_deleteAllAction, &QAction::triggered, this, &UserFunctionListWidget::deleteAllItems);
    QShortcut* returnShortcut = new QShortcut(QKeySequence(Qt::Key_Return), this);
    returnShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(returnShortcut, &QShortcut::activated, this, [this]() { activateItem(); });
    QShortcut* enterShortcut = new QShortcut(QKeySequence(Qt::Key_Enter), this);
    enterShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(enterShortcut, &QShortcut::activated, this, [this]() { activateItem(); });

    DockListStyle::refreshWhenExposed(this, [this]() {
        if (m_pendingRefresh)
            updateList();
    });
    updateList();
}

UserFunctionListWidget::~UserFunctionListWidget()
{
    m_filterTimer->stop();
}

void UserFunctionListWidget::updateList()
{
    m_filterTimer->stop();
    if (!isVisible() || DockListStyle::shouldDeferPopulation(this)) {
        StartupDiagnostics::AppearanceScope timing("Defer hidden user functions dock list", this);
        m_pendingRefresh = true;
        return;
    }

    StartupDiagnostics::AppearanceScope timing("Populate user functions dock list", this);
    setUpdatesEnabled(false);

    StartupDiagnostics::Scope phase("Clear user functions dock rows");
    m_userFunctions->clear();
    QString term = m_searchFilter->text();
    phase.next("Read user functions for dock list");
    QList<UserFunction> userFunctions = m_evaluator->getUserFunctions();
    phase.next("Format and create user functions dock rows");

    for (int i = 0; i < userFunctions.count(); ++i) {
        QString fname = userFunctions.at(i).name() + "(" + userFunctions.at(i).arguments().join(";")  + ")";

        QStringList namesAndValues;
        namesAndValues << fname << userFunctions.at(i).expression() << userFunctions.at(i).description();

        if (term.isEmpty()
            || namesAndValues.at(0).contains(term, Qt::CaseInsensitive)
            || namesAndValues.at(1).contains(term, Qt::CaseInsensitive)
            || namesAndValues.at(2).contains(term, Qt::CaseInsensitive))
        {
            const UserFunction& userFunction = userFunctions.at(i);
            const QString rawExpression = userFunction.expression();
            const QString sourceExpression = userFunction.interpretedExpression().isEmpty()
                ? rawExpression
                : userFunction.interpretedExpression();
            const QString formattedExpression = DisplayFormatUtils::applyDigitGroupingForDisplay(
                UnicodeChars::normalizePiForDisplay(
                    Evaluator::formatInterpretedExpressionForDisplay(sourceExpression, m_evaluator)));
            namesAndValues[1] = formattedExpression;
            QTreeWidgetItem* item = new QTreeWidgetItem(m_userFunctions, namesAndValues);
            item->setData(1, Qt::UserRole, rawExpression);
            item->setTextAlignment(0, Qt::AlignLeft | Qt::AlignVCenter);
            item->setTextAlignment(1, Qt::AlignLeft | Qt::AlignVCenter);
            item->setTextAlignment(2, Qt::AlignLeft | Qt::AlignVCenter);
        }
    }

    phase.next("Size user functions dock columns");
    m_userFunctions->resizeColumnToContents(0);
    m_userFunctions->resizeColumnToContents(1);
    m_userFunctions->resizeColumnToContents(2);

    phase.next("Sort user functions dock rows");
    if (m_userFunctions->topLevelItemCount() > 0) {
        m_noMatchLabel->hide();
        m_userFunctions->sortItems(0, Qt::AscendingOrder);
    } else {
        DockListStyle::showCenteredNoMatchLabel(m_userFunctions, m_noMatchLabel);
    }

    phase.next("Re-enable user functions dock updates");
    setUpdatesEnabled(true);
    phase.finish();
    m_pendingRefresh = false;
}

void UserFunctionListWidget::retranslateText()
{
    QStringList titles;
    titles << tr("Name") << tr("Value") << tr("Description");
    m_userFunctions->setHeaderLabels(titles);

    m_searchFilter->setPlaceholderText(tr("Search"));
    m_searchFilter->setAccessibleName(tr("Search"));
    m_noMatchLabel->setText(tr("No match found"));

    m_insertAction->setText(tr("Insert"));
    m_editAction->setText(tr("Edit"));
    m_deleteAction->setText(tr("Delete"));
    m_deleteAllAction->setText(tr("Delete All"));

    QTimer::singleShot(0, this, &UserFunctionListWidget::updateList);
}

QTreeWidgetItem* UserFunctionListWidget::currentItem() const
{
    return m_userFunctions->currentItem();
}

QString UserFunctionListWidget::getUserFunctionName(const QTreeWidgetItem *item)
{
    return item->text(0).section("(", 0, 0);
}

QString UserFunctionListWidget::searchText() const { return m_searchFilter->text(); }
void UserFunctionListWidget::setEvaluator(Evaluator* evaluator) { m_evaluator = evaluator ? evaluator : Evaluator::instance(); }
void UserFunctionListWidget::setSearchText(const QString& text) { m_searchFilter->setText(text); }

void UserFunctionListWidget::activateItem()
{
    if (!currentItem() || m_userFunctions->selectedItems().isEmpty())
        return;
    emit userFunctionSelected(currentItem()->text(0));
}

void UserFunctionListWidget::editItem()
{
    if (!currentItem() || m_userFunctions->selectedItems().isEmpty())
        return;
    const QString rawExpression = currentItem()->data(1, Qt::UserRole).toString();
    QString editedExpression = currentItem()->text(0) + " = " + rawExpression;
    const QString description = currentItem()->text(2).trimmed();
    if (!description.isEmpty())
        editedExpression += " ? " + description;
    emit userFunctionEdited(editedExpression);
}

void UserFunctionListWidget::deleteItem()
{
    if (!currentItem() || m_userFunctions->selectedItems().isEmpty())
        return;
    m_evaluator->unsetUserFunction(getUserFunctionName(currentItem()));
    updateList();
}

void UserFunctionListWidget::deleteAllItems()
{
    m_evaluator->unsetAllUserFunctions();
    updateList();
}

void UserFunctionListWidget::triggerFilter()
{
    m_filterTimer->stop();
    if (DockListStyle::shouldDeferPopulation(this)) {
        m_pendingRefresh = true;
        return;
    }
    m_filterTimer->start();
}

void UserFunctionListWidget::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        setLayoutDirection(Qt::LeftToRight);
        retranslateText();
        return;
    }
    QWidget::changeEvent(event);
}

void UserFunctionListWidget::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Delete)
        deleteItem();
    else if (event->key() == Qt::Key_E)
        editItem();
    else {
        QWidget::keyPressEvent(event);
        return;
    }
    event->accept();
}

void UserFunctionListWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (m_pendingRefresh)
        updateList();
}
