// SPDX-FileCopyrightText: 2009-2011, 2013-2016, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/docks/variablelistwidget.h"

#include "core/evaluator/evaluator.h"
#include "core/settings/settings.h"
#include "core/format/numberformatter.h"
#include "base/startupdiagnostics.h"
#include "gui/docks/dockliststyle.h"
#include "gui/theme/themedlineedit.h"
#include "gui/theme/uiconfig.h"

#include <QEvent>
#include <QTimer>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QSet>
#include <QShortcut>
#include <QTreeWidget>
#include <QVBoxLayout>

static QString formatValue(const Quantity &value);
static QString formatValue(const Variable& variable);

VariableListWidget::VariableListWidget(QWidget* parent)
    : QWidget(parent)
    , m_filterTimer(new QTimer(this))
    , m_variables(new QTreeWidget(this))
    , m_noMatchLabel(new QLabel(m_variables))
    , m_searchFilter(new ThemedLineEdit(this))
    , m_evaluator(Evaluator::instance())
    , m_pendingRefresh(false)
{
    constexpr int kSearchRowHorizontalPadding = 8;

    m_filterTimer->setInterval(500);
    m_filterTimer->setSingleShot(true);

    m_variables->setAutoScroll(true);
    m_variables->setColumnCount(3);
    m_variables->setEditTriggers(QTreeWidget::NoEditTriggers);
    m_variables->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_variables->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_variables->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_variables->setRootIsDecorated(false);
    m_variables->setSelectionBehavior(QTreeWidget::SelectRows);
    DockListStyle::apply(m_variables);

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
    layout->addWidget(m_variables);
    setLayout(layout);

    QMenu* contextMenu = new QMenu(m_variables);
    m_insertAction = new QAction("", contextMenu);
    m_editAction = new QAction("", contextMenu);
    m_deleteAction = new QAction("", contextMenu);
    m_deleteAllAction = new QAction("", contextMenu);
    m_variables->setContextMenuPolicy(Qt::ActionsContextMenu);
    m_variables->addAction(m_insertAction);
    m_variables->addAction(m_editAction);
    m_variables->addAction(m_deleteAction);
    m_variables->addAction(m_deleteAllAction);

    QWidget::setTabOrder(m_searchFilter, m_variables);
    setFocusProxy(m_searchFilter);

    retranslateText();

    connect(m_filterTimer, &QTimer::timeout, this, &VariableListWidget::updateList);
    connect(m_searchFilter, &QLineEdit::textChanged, this, &VariableListWidget::triggerFilter);
    connect(m_variables, &QTreeWidget::itemActivated, this, &VariableListWidget::activateItem);
    connect(m_insertAction, &QAction::triggered, this, &VariableListWidget::activateItem);
    connect(m_editAction, &QAction::triggered, this, &VariableListWidget::editItem);
    connect(m_deleteAction, &QAction::triggered, this, &VariableListWidget::deleteItem);
    connect(m_deleteAllAction, &QAction::triggered, this, &VariableListWidget::deleteAllItems);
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

VariableListWidget::~VariableListWidget()
{
    m_filterTimer->stop();
}

void VariableListWidget::updateList()
{
    m_filterTimer->stop();
    if (!isVisible() || DockListStyle::shouldDeferPopulation(this)) {
        StartupDiagnostics::AppearanceScope timing("Defer hidden variables dock list", this);
        m_pendingRefresh = true;
        return;
    }

    StartupDiagnostics::AppearanceScope timing("Populate variables dock list", this);
    setUpdatesEnabled(false);

    const QString term = m_searchFilter->text();
    StartupDiagnostics::Scope phase("Read variables for dock list");
    const QList<Variable> variables = m_evaluator->getUserDefinedVariables();
    phase.next("Format and update variables dock rows");
    QHash<QString, QTreeWidgetItem*> itemsByName;
    itemsByName.reserve(m_variables->topLevelItemCount());
    for (int i = 0; i < m_variables->topLevelItemCount(); ++i) {
        QTreeWidgetItem* item = m_variables->topLevelItem(i);
        itemsByName.insert(item->text(0), item);
    }
    QSet<QString> visibleNames;
    visibleNames.reserve(variables.count());

    for (int i = 0; i < variables.count(); ++i) {
        const QString varName = variables.at(i).identifier();

        QStringList namesAndValues;
        namesAndValues << varName << formatValue(variables.at(i))
                       << variables.at(i).description();

        if (term.isEmpty()
            || namesAndValues.at(0).contains(term, Qt::CaseInsensitive)
            || namesAndValues.at(1).contains(term, Qt::CaseInsensitive)
            || namesAndValues.at(2).contains(term, Qt::CaseInsensitive))
        {
            visibleNames.insert(varName);
            QTreeWidgetItem* item = itemsByName.value(varName, nullptr);
            if (!item)
                item = new QTreeWidgetItem(m_variables);
            item->setText(0, namesAndValues.at(0));
            item->setText(1, namesAndValues.at(1));
            item->setText(2, namesAndValues.at(2));
            item->setTextAlignment(0, Qt::AlignLeft | Qt::AlignVCenter);
            item->setTextAlignment(1, Qt::AlignLeft | Qt::AlignVCenter);
            item->setTextAlignment(2, Qt::AlignLeft | Qt::AlignVCenter);
        }
    }

    phase.next("Remove stale variables dock rows");
    for (int i = m_variables->topLevelItemCount() - 1; i >= 0; --i) {
        QTreeWidgetItem* item = m_variables->topLevelItem(i);
        if (!visibleNames.contains(item->text(0)))
            delete m_variables->takeTopLevelItem(i);
    }

    phase.next("Size variables dock columns");
    m_variables->resizeColumnToContents(0);
    m_variables->resizeColumnToContents(1);
    m_variables->resizeColumnToContents(2);

    phase.next("Sort variables dock rows");
    if (m_variables->topLevelItemCount() > 0) {
        m_noMatchLabel->hide();
        m_variables->sortItems(0, Qt::AscendingOrder);
    } else {
        DockListStyle::showCenteredNoMatchLabel(m_variables, m_noMatchLabel);
    }

    phase.next("Re-enable variables dock updates");
    setUpdatesEnabled(true);
    phase.finish();
    m_pendingRefresh = false;
}

void VariableListWidget::retranslateText()
{
    QStringList titles;
    titles << tr("Name") << tr("Value") << tr("Description");
    m_variables->setHeaderLabels(titles);

    m_searchFilter->setPlaceholderText(tr("Search"));
    m_searchFilter->setAccessibleName(tr("Search"));
    m_noMatchLabel->setText(tr("No match found"));

    m_insertAction->setText(tr("Insert"));
    m_editAction->setText(tr("Edit"));
    m_deleteAction->setText(tr("Delete"));
    m_deleteAllAction->setText(tr("Delete All"));

    QTimer::singleShot(0, this, &VariableListWidget::updateList);
}

QTreeWidgetItem* VariableListWidget::currentItem() const
{
    return m_variables->currentItem();
}

QString VariableListWidget::searchText() const { return m_searchFilter->text(); }
void VariableListWidget::setEvaluator(Evaluator* evaluator) { m_evaluator = evaluator ? evaluator : Evaluator::instance(); }
void VariableListWidget::setSearchText(const QString& text) { m_searchFilter->setText(text); }

void VariableListWidget::activateItem()
{
    if (!currentItem() || m_variables->selectedItems().isEmpty())
        return;
    emit variableSelected(currentItem()->text(0));
}

void VariableListWidget::deleteItem()
{
    if (!currentItem() || m_variables->selectedItems().isEmpty())
        return;
    m_evaluator->unsetVariable(currentItem()->text(0));
    updateList();
}

void VariableListWidget::editItem()
{
    if (!currentItem() || m_variables->selectedItems().isEmpty())
        return;
    QString editedExpression = currentItem()->text(0) + " = " + currentItem()->text(1);
    const QString description = currentItem()->text(2).trimmed();
    if (!description.isEmpty())
        editedExpression += " ? " + description;
    emit variableEdited(editedExpression);
}

void VariableListWidget::deleteAllItems()
{
    m_evaluator->unsetAllUserDefinedVariables();
    updateList();
}

void VariableListWidget::triggerFilter()
{
    m_filterTimer->stop();
    if (DockListStyle::shouldDeferPopulation(this)) {
        m_pendingRefresh = true;
        return;
    }
    m_filterTimer->start();
}

void VariableListWidget::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        setLayoutDirection(Qt::LeftToRight);
        retranslateText();
        return;
    }
    QWidget::changeEvent(event);
}

void VariableListWidget::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Delete) {
        deleteItem();
        event->accept();
        return;
    } else if (event->key() == Qt::Key_E) {
        editItem();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void VariableListWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (m_pendingRefresh)
        updateList();
}

static QString formatValue(const Quantity& value)
{
    return NumberFormatter::format(value);
}

static QString formatValue(const Variable& variable)
{
    if (!variable.formattedValue().isEmpty())
        return variable.formattedValue();
    return formatValue(variable.value());
}
