// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/settings/customkeypadpage.h"
#include "gui/input/keypad.h"

#include <QComboBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStyle>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <utility>

namespace {
const int ColumnIndexRow = 0;
const int ColumnIndexColumn = 1;
const int ColumnIndexLabel = 2;
const int ColumnIndexAction = 3;
const int ColumnIndexText = 4;
const int TableColumns = 5;
const int MaximumGridSize = 20;

QString actionText(Settings::CustomKeypadButtonAction action)
{
    switch (action) {
    case Settings::CustomKeypadActionBackspace:
        return QObject::tr("Backspace");
    case Settings::CustomKeypadActionClearExpression:
        return QObject::tr("Clear expression");
    case Settings::CustomKeypadActionEvaluateExpression:
        return QObject::tr("Evaluate expression");
    case Settings::CustomKeypadActionInsertText:
    default:
        return QObject::tr("Insert text");
    }
}

Settings::CustomKeypad presetKeypad(int layout)
{
    Settings::CustomKeypad keypad;
    Keypad::LayoutMode layoutMode = Keypad::LayoutModeBasicWide;
    if (layout == 1)
        layoutMode = Keypad::LayoutModeScientificWide;
    else if (layout == 2)
        layoutMode = Keypad::LayoutModeScientificNarrow;

    const QList<Keypad::CustomButtonDescription> presetButtons = Keypad::presetCustomButtons(
        layoutMode, Settings::instance()->radixCharacter(), &keypad.rows, &keypad.columns);
    for (const auto& presetButton : presetButtons) {
        Settings::CustomKeypadButton button;
        button.row = presetButton.row;
        button.column = presetButton.column;
        button.label = presetButton.label;
        button.text = presetButton.text;
        button.action = static_cast<Settings::CustomKeypadButtonAction>(presetButton.action);
        keypad.buttons.append(button);
    }

    return keypad;
}

bool sameKeypad(const Settings::CustomKeypad& first, const Settings::CustomKeypad& second)
{
    if (first.rows != second.rows || first.columns != second.columns
            || first.buttons.size() != second.buttons.size()) {
        return false;
    }
    for (int index = 0; index < first.buttons.size(); ++index) {
        const Settings::CustomKeypadButton& a = first.buttons.at(index);
        const Settings::CustomKeypadButton& b = second.buttons.at(index);
        if (a.row != b.row || a.column != b.column || a.label != b.label || a.text != b.text
                || a.action != b.action) {
            return false;
        }
    }
    return true;
}
}

CustomKeypadPage::CustomKeypadPage(QWidget* parent)
    : SettingsPageWidget(parent)
    , m_rowsSpin(new QSpinBox(this))
    , m_columnsSpin(new QSpinBox(this))
    , m_presetCombo(new QComboBox(this))
    , m_table(new QTableWidget(this))
{
    setObjectName(QStringLiteral("CustomKeypadPage"));
    m_rowsSpin->setObjectName(QStringLiteral("CustomKeypadRows"));
    m_columnsSpin->setObjectName(QStringLiteral("CustomKeypadColumns"));
    m_presetCombo->setObjectName(QStringLiteral("CustomKeypadPreset"));
    m_table->setObjectName(QStringLiteral("CustomKeypadTable"));
    m_rowsSpin->setRange(1, MaximumGridSize);
    m_columnsSpin->setRange(1, MaximumGridSize);

    auto* rowsLabel = new QLabel(tr("Rows:"), this);
    rowsLabel->setBuddy(m_rowsSpin);
    auto* columnsLabel = new QLabel(tr("Columns:"), this);
    columnsLabel->setBuddy(m_columnsSpin);
    auto* presetLabel = new QLabel(tr("Preset:"), this);
    presetLabel->setBuddy(m_presetCombo);
    m_presetCombo->addItem(tr("Basic"), PresetLayoutBasicWide);
    m_presetCombo->addItem(tr("Scientific (wide)"), PresetLayoutScientificWide);
    m_presetCombo->addItem(tr("Scientific (narrow)"), PresetLayoutScientificNarrow);
    auto* presetApplyButton = new QPushButton(tr("Copy Preset"), this);
    presetApplyButton->setObjectName(QStringLiteral("CopyKeypadPreset"));
    presetApplyButton->setAutoDefault(false);

    auto* topControlsLayout = new QHBoxLayout;
    topControlsLayout->addWidget(rowsLabel);
    topControlsLayout->addWidget(m_rowsSpin);
    topControlsLayout->addSpacing(style()->pixelMetric(QStyle::PM_LayoutHorizontalSpacing));
    topControlsLayout->addWidget(columnsLabel);
    topControlsLayout->addWidget(m_columnsSpin);
    topControlsLayout->addSpacing(style()->pixelMetric(QStyle::PM_LayoutHorizontalSpacing));
    topControlsLayout->addWidget(presetLabel);
    topControlsLayout->addWidget(m_presetCombo);
    topControlsLayout->addWidget(presetApplyButton);
    topControlsLayout->addStretch();

    m_table->setColumnCount(TableColumns);
    m_table->setAlternatingRowColors(true);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setTextElideMode(Qt::ElideRight);
    m_table->verticalHeader()->setVisible(false);
    auto* header = m_table->horizontalHeader();
    header->setSectionResizeMode(ColumnIndexRow, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(ColumnIndexColumn, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(ColumnIndexLabel, QHeaderView::Interactive);
    header->setSectionResizeMode(ColumnIndexAction, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(ColumnIndexText, QHeaderView::Stretch);
    m_table->setColumnWidth(ColumnIndexLabel,
        m_table->fontMetrics().horizontalAdvance(QStringLiteral("MMMMMMMMMMMM")) + 24);

    QStringList labels;
    labels << tr("Row") << tr("Column") << tr("Label") << tr("Behavior") << tr("Text");
    m_table->setHorizontalHeaderLabels(labels);
    connect(m_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (item->column() != ColumnIndexLabel && item->column() != ColumnIndexText)
            return;
        if (item->toolTip() != item->text())
            item->setToolTip(item->text());
        emit pendingChangesChanged();
    });

    connect(m_rowsSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int value) {
        rebuildCellStorage(value, m_columnsSpin->value());
    });
    connect(m_columnsSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int value) {
        rebuildCellStorage(m_rowsSpin->value(), value);
    });
    connect(presetApplyButton, &QPushButton::clicked, this, [this]() {
        applyPresetLayout(static_cast<PresetLayout>(m_presetCombo->currentData().toInt()));
    });

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->addLayout(topControlsLayout);
    rootLayout->addWidget(SettingsDialog::createFootnote(
        tr("Click Copy Preset to replace the table with the selected layout."), this));
    rootLayout->addWidget(m_table, 1);
    rootLayout->addWidget(SettingsDialog::createFootnote(
        tr("Double-click a Label or Text cell to edit it. Label is shown on the button. "
           "Text is inserted into the expression."), this));

    load(Settings::instance()->customKeypad);
}

void CustomKeypadPage::setApply(std::function<void(const Settings::CustomKeypad&)> apply)
{
    m_apply = std::move(apply);
}

Settings::CustomKeypad CustomKeypadPage::customKeypad() const
{
    Settings::CustomKeypad keypad;
    keypad.rows = m_rowsSpin->value();
    keypad.columns = m_columnsSpin->value();

    const QList<Cell> cells = readCellsFromTable();
    for (int row = 0; row < keypad.rows; ++row) {
        for (int column = 0; column < keypad.columns; ++column) {
            const Cell& cell = cells.at(cellIndex(row, column));
            if (cell.label.isEmpty() && cell.text.isEmpty() && cell.action == Settings::CustomKeypadActionInsertText)
                continue;

            Settings::CustomKeypadButton button;
            button.row = row;
            button.column = column;
            button.label = cell.label;
            button.text = cell.text;
            button.action = cell.action;
            keypad.buttons.append(button);
        }
    }

    return keypad;
}

bool CustomKeypadPage::hasPendingChanges() const
{
    return !sameKeypad(customKeypad(), m_loaded);
}

bool CustomKeypadPage::applyChanges()
{
    const Settings::CustomKeypad keypad = customKeypad();
    if (m_apply)
        m_apply(keypad);
    else
        Settings::instance()->customKeypad = keypad;
    m_saved = Settings::instance()->customKeypad;
    m_loaded = keypad;
    emit pendingChangesChanged();
    return true;
}

void CustomKeypadPage::discardChanges()
{
    load(Settings::instance()->customKeypad);
    emit pendingChangesChanged();
}

void CustomKeypadPage::refresh()
{
    // Follow a layout changed elsewhere, such as by Reset All Settings.
    if (hasPendingChanges())
        return;
    const Settings::CustomKeypad& saved = Settings::instance()->customKeypad;
    if (!sameKeypad(saved, m_saved))
        load(saved);
}

bool CustomKeypadPage::search(const QStringList& words, const QString& context)
{
    QStringList texts;
    // The dialog shows the page in a group with the name of the custom keypad.
    if (const auto* group = qobject_cast<const QGroupBox*>(parentWidget()))
        texts.append(group->title());
    for (const QLabel* label : findChildren<QLabel*>())
        texts.append(label->text());
    for (const QPushButton* button : findChildren<QPushButton*>(Qt::FindDirectChildrenOnly))
        texts.append(button->text());
    for (int index = 0; index < m_presetCombo->count(); ++index)
        texts.append(m_presetCombo->itemText(index));
    for (int column = 0; column < m_table->columnCount(); ++column) {
        if (const QTableWidgetItem* item = m_table->horizontalHeaderItem(column))
            texts.append(item->text());
    }
    return matchesSearch(SettingsDialog::plainText(texts.join(QLatin1Char(' '))), words, context);
}

void CustomKeypadPage::focusFirstMatch()
{
    m_table->setFocus(Qt::OtherFocusReason);
}

void CustomKeypadPage::load(const Settings::CustomKeypad& keypad)
{
    m_saved = keypad;
    setCells(keypad);
    buildTableFromCells();
    // Compare with what the table shows. It drops buttons outside the grid.
    m_loaded = customKeypad();
}

void CustomKeypadPage::setCells(const Settings::CustomKeypad& keypad)
{
    const int rows = qBound(1, keypad.rows, MaximumGridSize);
    const int columns = qBound(1, keypad.columns, MaximumGridSize);
    {
        const QSignalBlocker rowBlocker(m_rowsSpin);
        const QSignalBlocker columnBlocker(m_columnsSpin);
        m_rowsSpin->setValue(rows);
        m_columnsSpin->setValue(columns);
    }

    m_currentRows = rows;
    m_currentColumns = columns;
    m_cells = QList<Cell>(rows * columns);
    for (const auto& button : keypad.buttons) {
        if (button.row < 0 || button.row >= rows || button.column < 0 || button.column >= columns)
            continue;
        const int index = cellIndex(button.row, button.column);
        m_cells[index].label = button.label;
        m_cells[index].text = button.text;
        m_cells[index].action = button.action;
    }
}

int CustomKeypadPage::cellIndex(int row, int column) const
{
    return row * m_currentColumns + column;
}

void CustomKeypadPage::buildTableFromCells()
{
    const int rows = m_rowsSpin->value();
    const int columns = m_columnsSpin->value();
    const int entries = rows * columns;

    // Building the table changes every item. Only the user's changes count.
    const QSignalBlocker tableBlocker(m_table);
    m_table->setRowCount(entries);

    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            const int index = row * columns + column;
            const Cell& cell = m_cells.at(index);

            auto* rowItem = new QTableWidgetItem(QString::number(row + 1));
            rowItem->setFlags(rowItem->flags() & ~Qt::ItemIsEditable);
            m_table->setItem(index, ColumnIndexRow, rowItem);

            auto* columnItem = new QTableWidgetItem(QString::number(column + 1));
            columnItem->setFlags(columnItem->flags() & ~Qt::ItemIsEditable);
            m_table->setItem(index, ColumnIndexColumn, columnItem);

            auto* labelItem = new QTableWidgetItem(cell.label);
            labelItem->setToolTip(cell.label);
            m_table->setItem(index, ColumnIndexLabel, labelItem);

            QComboBox* actionCombo = new QComboBox(m_table);
            actionCombo->addItem(actionText(Settings::CustomKeypadActionInsertText), Settings::CustomKeypadActionInsertText);
            actionCombo->addItem(actionText(Settings::CustomKeypadActionBackspace), Settings::CustomKeypadActionBackspace);
            actionCombo->addItem(actionText(Settings::CustomKeypadActionClearExpression), Settings::CustomKeypadActionClearExpression);
            actionCombo->addItem(actionText(Settings::CustomKeypadActionEvaluateExpression), Settings::CustomKeypadActionEvaluateExpression);
            const int comboIndex = actionCombo->findData(cell.action);
            actionCombo->setCurrentIndex(comboIndex >= 0 ? comboIndex : 0);
            m_table->setCellWidget(index, ColumnIndexAction, actionCombo);

            auto* textItem = new QTableWidgetItem(cell.text);
            textItem->setToolTip(cell.text);
            if (cell.action != Settings::CustomKeypadActionInsertText)
                textItem->setFlags(textItem->flags() & ~Qt::ItemIsEditable);
            m_table->setItem(index, ColumnIndexText, textItem);

            connect(actionCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, index, actionCombo]() {
                if (QTableWidgetItem* textItem = m_table->item(index, ColumnIndexText)) {
                    const auto action = static_cast<Settings::CustomKeypadButtonAction>(actionCombo->currentData().toInt());
                    Qt::ItemFlags flags = textItem->flags();
                    if (action == Settings::CustomKeypadActionInsertText)
                        flags |= Qt::ItemIsEditable;
                    else
                        flags &= ~Qt::ItemIsEditable;
                    textItem->setFlags(flags);
                }
                emit pendingChangesChanged();
            });
        }
    }
}

void CustomKeypadPage::rebuildCellStorage(int rows, int columns)
{
    const QList<Cell> oldCells = readCellsFromTable();
    const int oldRows = m_currentRows;
    const int oldColumns = m_currentColumns;

    QList<Cell> newCells(rows * columns);
    const int copyRows = qMin(rows, oldRows);
    const int copyColumns = qMin(columns, oldColumns);
    for (int row = 0; row < copyRows; ++row) {
        for (int column = 0; column < copyColumns; ++column)
            newCells[row * columns + column] = oldCells.at(row * oldColumns + column);
    }

    m_cells = newCells;
    m_currentRows = rows;
    m_currentColumns = columns;
    buildTableFromCells();
    emit pendingChangesChanged();
}

void CustomKeypadPage::applyPresetLayout(CustomKeypadPage::PresetLayout presetLayout)
{
    setCells(presetKeypad(static_cast<int>(presetLayout)));
    buildTableFromCells();
    emit pendingChangesChanged();
}

QList<CustomKeypadPage::Cell> CustomKeypadPage::readCellsFromTable() const
{
    // A spin box can already show the new size while the table still holds the old grid.
    const int entries = m_currentRows * m_currentColumns;
    QList<Cell> cells(entries);

    for (int index = 0; index < entries; ++index) {
        const auto* labelItem = m_table->item(index, ColumnIndexLabel);
        const auto* textItem = m_table->item(index, ColumnIndexText);
        const auto* actionCombo = qobject_cast<QComboBox*>(m_table->cellWidget(index, ColumnIndexAction));

        cells[index].label = labelItem ? labelItem->text() : QString();
        cells[index].text = textItem ? textItem->text() : QString();
        cells[index].action = actionCombo
            ? static_cast<Settings::CustomKeypadButtonAction>(actionCombo->currentData().toInt())
            : Settings::CustomKeypadActionInsertText;
    }

    return cells;
}
