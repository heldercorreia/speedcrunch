// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/settings/resultslotspage.h"

#include <QLabel>
#include <QStyle>
#include <QVBoxLayout>

#include <utility>

ResultSlotsPage::ResultSlotsPage(QWidget* parent)
    : SettingsPageWidget(parent)
    , m_editor(new ResultSlotsEditor(this))
{
    setObjectName(QStringLiteral("ResultSlotsPage"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    // Line the table up like the form below it, which is centered on macOS.
    const auto formAlignment = Qt::Alignment(style()->styleHint(QStyle::SH_FormLayoutFormAlignment));
    layout->addWidget(m_editor, 0, formAlignment & Qt::AlignHorizontal_Mask);
    // The main line belongs to the window. A note under the table says so.
    const QString explanation = SettingsDialog::currentWindowExplanation();
    for (QWidget* control : m_editor->mainLineControls())
        control->setAccessibleDescription(explanation);
    m_editor->markMainLine(QStringLiteral("*"));
    QLabel* footnote = SettingsDialog::createFootnote(QStringLiteral("* ") + explanation, this);
    footnote->setAlignment(formAlignment & Qt::AlignHorizontal_Mask);
    layout->addWidget(footnote);
    connect(m_editor, &ResultSlotsEditor::changed, this, &SettingsPageWidget::pendingChangesChanged);
}

void ResultSlotsPage::setBindings(std::function<ResultSlots()> load, std::function<void(const ResultSlots&)> apply)
{
    const bool first = !m_load;
    m_load = std::move(load);
    m_apply = std::move(apply);
    if (first)
        show(m_load());
}

bool ResultSlotsPage::hasPendingChanges() const
{
    return m_load && m_editor->resultSlots() != m_loaded;
}

bool ResultSlotsPage::hasPendingCurrentWindowChanges() const
{
    return m_load && !sameMainLine(m_editor->resultSlots(), m_loaded);
}

bool ResultSlotsPage::applyChanges()
{
    if (!m_apply)
        return true;
    m_apply(m_editor->resultSlots());
    show(m_load());
    emit pendingChangesChanged();
    return true;
}

void ResultSlotsPage::discardChanges()
{
    if (!m_load)
        return;
    show(m_load());
    emit pendingChangesChanged();
}

void ResultSlotsPage::refresh()
{
    // Follow changes from the status bar and the menus.
    if (!m_load)
        return;
    const ResultSlots current = m_load();
    if (!hasPendingChanges()) {
        show(current);
    } else if (!hasPendingCurrentWindowChanges()) {
        replaceMainLine(current);
    }
}

void ResultSlotsPage::targetChanged()
{
    // The extra lines keep their pending changes. The main line shows
    // the other window's.
    if (m_load)
        replaceMainLine(m_load());
}

bool ResultSlotsPage::search(const QStringList& words, const QString& context)
{
    return matchesSearch(m_editor->searchText(), words, context);
}

bool ResultSlotsPage::sameMainLine(const ResultSlots& first, const ResultSlots& second)
{
    return first[0].notation == second[0].notation && first[0].precision == second[0].precision;
}

void ResultSlotsPage::show(const ResultSlots& loaded)
{
    m_editor->setResultSlots(loaded);
    m_loaded = m_editor->resultSlots();
}

void ResultSlotsPage::replaceMainLine(const ResultSlots& current)
{
    ResultSlots edited = m_editor->resultSlots();
    edited[0] = current[0];
    m_editor->setResultSlots(edited);
    m_loaded[0] = m_editor->resultSlots()[0];
    emit pendingChangesChanged();
}
