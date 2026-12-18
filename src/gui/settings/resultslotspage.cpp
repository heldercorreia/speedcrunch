// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/settings/resultslotspage.h"

#include "core/settings/settings.h"

#include <QCheckBox>
#include <QSignalBlocker>
#include <QStyle>
#include <QVBoxLayout>

#include <utility>

ResultSlotsPage::ResultSlotsPage(QWidget* parent)
    : SettingsPageWidget(parent)
    , m_editor(new ResultSlotsEditor(this))
    , m_keepLargeFixed(new QCheckBox(tr("Keep large results in fixed-point"), this))
{
    setObjectName(QStringLiteral("ResultSlotsPage"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    // Line the table up like the form below it, which is centered on macOS.
    const auto formAlignment = Qt::Alignment(style()->styleHint(QStyle::SH_FormLayoutFormAlignment));
    layout->addWidget(m_editor, 0, formAlignment & Qt::AlignHorizontal_Mask);
    m_editor->setMainLineScope(tr("Changes to this row apply only to the current window."));
    m_keepLargeFixed->setToolTip(tr("Applies to result lines that use Automatic decimal."));
    m_keepLargeFixed->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    layout->addWidget(m_keepLargeFixed, 0, formAlignment & Qt::AlignHorizontal_Mask);
    connect(m_editor, &ResultSlotsEditor::changed, this, &SettingsPageWidget::pendingChangesChanged);
    connect(m_keepLargeFixed, &QCheckBox::toggled, this, &SettingsPageWidget::pendingChangesChanged);
}

void ResultSlotsPage::setBindings(std::function<ResultSlots()> load, std::function<void(const ResultSlots&)> apply,
                                  std::function<void(bool)> applyKeepLargeFixed)
{
    const bool first = !m_load;
    m_load = std::move(load);
    m_apply = std::move(apply);
    m_applyKeepLargeFixed = std::move(applyKeepLargeFixed);
    if (first) {
        show(m_load());
        loadKeepLargeFixed();
    }
}

bool ResultSlotsPage::hasPendingChanges() const
{
    return m_load && (m_editor->resultSlots() != m_loaded
                      || m_keepLargeFixed->isChecked() != m_loadedKeepLargeFixed);
}

bool ResultSlotsPage::hasPendingCurrentWindowChanges() const
{
    return m_load && !sameMainLine(m_editor->resultSlots(), m_loaded);
}

bool ResultSlotsPage::applyChanges()
{
    if (!m_apply)
        return true;
    const ResultSlots edited = m_editor->resultSlots();
    if (edited != m_loaded)
        m_apply(edited);
    if (m_keepLargeFixed->isChecked() != m_loadedKeepLargeFixed)
        m_applyKeepLargeFixed(m_keepLargeFixed->isChecked());
    show(m_load());
    loadKeepLargeFixed();
    emit pendingChangesChanged();
    return true;
}

void ResultSlotsPage::discardChanges()
{
    if (!m_load)
        return;
    show(m_load());
    loadKeepLargeFixed();
    emit pendingChangesChanged();
}

void ResultSlotsPage::refresh()
{
    // Follow changes from the status bar and the menus.
    if (!m_load)
        return;
    const ResultSlots current = m_load();
    if (m_editor->resultSlots() == m_loaded) {
        show(current);
    } else if (!hasPendingCurrentWindowChanges()) {
        replaceMainLine(current);
    }
    if (m_keepLargeFixed->isChecked() == m_loadedKeepLargeFixed)
        loadKeepLargeFixed();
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
    return matchesSearch(m_editor->searchText(), words, context)
        || matchesSearch(m_keepLargeFixed->text() + QLatin1Char(' ') + m_keepLargeFixed->toolTip(),
                         words, context);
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

void ResultSlotsPage::loadKeepLargeFixed()
{
    const QSignalBlocker blocker(m_keepLargeFixed);
    m_loadedKeepLargeFixed = Settings::instance()->keepLargeResultsInFixedPoint;
    m_keepLargeFixed->setChecked(m_loadedKeepLargeFixed);
}

void ResultSlotsPage::replaceMainLine(const ResultSlots& current)
{
    ResultSlots edited = m_editor->resultSlots();
    edited[0] = current[0];
    m_editor->setResultSlots(edited);
    m_loaded[0] = m_editor->resultSlots()[0];
    emit pendingChangesChanged();
}
