// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/settings/notationandprecisiondialog.h"

#include "core/settings/settings.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFont>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QScopedValueRollback>
#include <QSpinBox>
#include <QVBoxLayout>

namespace {
char notationFromComboData(const QVariant& data)
{
    const QString value = data.toString();
    return value.isEmpty() ? '\0' : value.at(0).toLatin1();
}

QLabel* createHeaderLabel(const QString& text, QWidget* parent)
{
    QLabel* label = new QLabel(text, parent);
    QFont font = label->font();
    font.setBold(true);
    label->setFont(font);
    return label;
}

QComboBox* createNotationCombo(QWidget* parent)
{
    QComboBox* combo = new QComboBox(parent);
    combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    combo->addItem(QObject::tr("Automatic decimal"), QStringLiteral("g"));
    combo->addItem(QObject::tr("Fixed-point decimal"), QStringLiteral("f"));
    combo->addItem(QObject::tr("Engineering decimal"), QStringLiteral("n"));
    combo->addItem(QObject::tr("Scientific decimal"), QStringLiteral("e"));
    combo->insertSeparator(combo->count());
    combo->addItem(QObject::tr("Rational"), QStringLiteral("r"));
    combo->addItem(QObject::tr("Binary"), QStringLiteral("b"));
    combo->addItem(QObject::tr("Octal"), QStringLiteral("o"));
    combo->addItem(QObject::tr("Hexadecimal"), QStringLiteral("h"));
    combo->addItem(QObject::tr("Sexagesimal"), QStringLiteral("s"));
    return combo;
}

}

ResultSlotsEditor::ResultSlotsEditor(QWidget* parent)
    : QWidget(parent)
    , m_grid(new QGridLayout(this))
{
    setObjectName(QStringLiteral("ResultSlotsEditor"));
    m_grid->setContentsMargins(0, 0, 0, 0);
    m_grid->setHorizontalSpacing(12);
    m_grid->setVerticalSpacing(6);

    const QString lineTip = tr("Each result shows the main line and then every enabled extra line.");
    const QString enabledTip = tr("Show this line under each result. The main line is always shown.");
    const QString notationTip = tr("The notation of this line, such as fixed-point decimal or hexadecimal.");
    const QString precisionTip = tr("The number of decimal places of this line.");
    const QString autoTip = tr("Show as many decimal places as the result needs.");
    const QList<QPair<QString, QString>> headers = {
        {tr("Result Line"), lineTip}, {tr("Enabled"), enabledTip},
        {tr("Notation"), notationTip}, {tr("Decimal Places"), precisionTip}
    };
    for (int column = 0; column < headers.size(); ++column) {
        QLabel* header = createHeaderLabel(headers.at(column).first, this);
        header->setToolTip(headers.at(column).second);
        m_grid->addWidget(header, 0, column);
    }

    const QStringList rowNames = {
        tr("Main Line"),
        tr("Extra Line #1"),
        tr("Extra Line #2"),
        tr("Extra Line #3"),
        tr("Extra Line #4")
    };

    for (int row = 0; row < 5; ++row) {
        const int gridRow = row + 1;
        QLabel* rowLabel = new QLabel(rowNames.at(row), this);
        rowLabel->setToolTip(row == 0
            ? tr("The first line of each result. Each window has its own main line.")
            : tr("An optional line under each result. All windows share the extra lines."));
        m_grid->addWidget(rowLabel, gridRow, 0);
        if (row == 0)
            m_mainLineLabel = rowLabel;

        RowWidgets widgets;
        widgets.enabled = new QCheckBox(this);
        widgets.enabled->setChecked(row == 0);
        widgets.enabled->setEnabled(row != 0);
        widgets.enabled->setAccessibleName(tr("Enable %1").arg(rowNames.at(row)));
        widgets.enabled->setToolTip(enabledTip);
        m_grid->addWidget(widgets.enabled, gridRow, 1, Qt::AlignCenter);

        widgets.notation = createNotationCombo(this);
        widgets.notation->setAccessibleName(tr("Notation of %1").arg(rowNames.at(row)));
        widgets.notation->setToolTip(notationTip);
        m_grid->addWidget(widgets.notation, gridRow, 2);

        QWidget* precisionWidget = new QWidget(this);
        QHBoxLayout* precisionLayout = new QHBoxLayout(precisionWidget);
        precisionLayout->setContentsMargins(0, 0, 0, 0);
        widgets.autoPrecision = new QCheckBox(tr("Auto"), precisionWidget);
        widgets.precision = new QSpinBox(precisionWidget);
        widgets.precision->setRange(0, 50);
        widgets.precision->setAccessibleName(tr("Decimal places of %1").arg(rowNames.at(row)));
        widgets.precision->setToolTip(precisionTip);
        widgets.autoPrecision->setToolTip(autoTip);
        precisionLayout->addWidget(widgets.autoPrecision);
        precisionLayout->addWidget(widgets.precision);
        m_grid->addWidget(precisionWidget, gridRow, 3);

        m_rows[row] = widgets;

        connect(widgets.enabled, &QCheckBox::toggled, this, [this, row](bool enabled) {
            setRowControlsEnabled(row, enabled);
            if (!m_loading)
                emit changed();
        });
        connect(widgets.notation, &QComboBox::currentIndexChanged, this, [this]() {
            if (!m_loading)
                emit changed();
        });
        connect(widgets.autoPrecision, &QCheckBox::toggled, this, [this, row](bool automatic) {
            m_rows[row].precision->setEnabled(m_rows[row].enabled->isChecked() && !automatic);
            if (!m_loading)
                emit changed();
        });
        connect(widgets.precision, &QSpinBox::valueChanged, this, [this]() {
            if (!m_loading)
                emit changed();
        });
    }
    setResultSlots(ResultSlots());
}

ResultSlots ResultSlotsEditor::resultSlots() const
{
    ResultSlots result = m_slots;
    for (int row = 0; row < 5; ++row) {
        const RowWidgets& widgets = m_rows[row];
        ResultSlot& target = result[row];
        target.enabled = row == 0 || widgets.enabled->isChecked();
        target.notation = notationFromComboData(widgets.notation->currentData());
        target.precision = widgets.autoPrecision->isChecked() ? -1 : widgets.precision->value();
    }
    return result;
}

void ResultSlotsEditor::setResultSlots(const ResultSlots& resultSlots)
{
    const QScopedValueRollback<bool> loading(m_loading, true);
    m_slots = resultSlots;
    for (int row = 0; row < 5; ++row) {
        const ResultSlot& source = m_slots[row];
        RowWidgets& widgets = m_rows[row];

        widgets.enabled->setChecked(row == 0 ? true : source.enabled);
        const int notationIndex = widgets.notation->findData(QString(QChar(source.notation)));
        widgets.notation->setCurrentIndex(notationIndex >= 0
            ? notationIndex
            : widgets.notation->findData(QStringLiteral("g")));

        widgets.autoPrecision->setChecked(source.precision < 0);
        widgets.precision->setValue(source.precision < 0 ? 8 : source.precision);

        setRowControlsEnabled(row, widgets.enabled->isChecked());
    }
    // The table shows what it can of the slots. Read it back, so an unknown
    // notation does not count as a change.
    m_slots = this->resultSlots();
}

void ResultSlotsEditor::setMainLineScope(const QString& explanation)
{
    m_mainLineLabel->setToolTip(explanation);
    m_rows[0].notation->setAccessibleDescription(explanation);
    m_rows[0].autoPrecision->setAccessibleDescription(explanation);
    m_rows[0].precision->setAccessibleDescription(explanation);
}

QString ResultSlotsEditor::searchText() const
{
    QStringList texts;
    for (const QLabel* label : findChildren<QLabel*>())
        texts.append(label->text());
    for (int index = 0; index < m_rows[0].notation->count(); ++index)
        texts.append(m_rows[0].notation->itemText(index));
    return texts.join(QLatin1Char(' '));
}

ResultSlots ResultSlotsEditor::fromSettings()
{
    const Settings* settings = Settings::instance();
    ResultSlots result;
    result[0].notation = settings->resultFormat;
    result[0].precision = settings->resultPrecision;
    result[0].complexForm = settings->resultComplexForm;
    result[0].enabled = true;

    result[1].notation = settings->alternativeResultFormat;
    result[1].precision = settings->secondaryResultPrecision;
    result[1].complexForm = settings->secondaryResultComplexForm;
    result[1].enabled = settings->secondaryResultEnabled;

    result[2].notation = settings->tertiaryResultFormat;
    result[2].precision = settings->tertiaryResultPrecision;
    result[2].complexForm = settings->tertiaryResultComplexForm;
    result[2].enabled = settings->tertiaryResultEnabled;

    result[3].notation = settings->quaternaryResultFormat;
    result[3].precision = settings->quaternaryResultPrecision;
    result[3].complexForm = settings->quaternaryResultComplexForm;
    result[3].enabled = settings->quaternaryResultEnabled;

    result[4].notation = settings->quinaryResultFormat;
    result[4].precision = settings->quinaryResultPrecision;
    result[4].complexForm = settings->quinaryResultComplexForm;
    result[4].enabled = settings->quinaryResultEnabled;
    return result;
}

void ResultSlotsEditor::applyToSettings(const ResultSlots& resultSlots)
{
    Settings* settings = Settings::instance();
    settings->multipleResultLinesEnabled = resultSlots[1].enabled || resultSlots[2].enabled
        || resultSlots[3].enabled || resultSlots[4].enabled;
    settings->complexNumbers = true;
    settings->resultFormat = resultSlots[0].notation;
    settings->resultPrecision = resultSlots[0].precision;
    settings->resultComplexForm = resultSlots[0].complexForm;

    settings->alternativeResultFormat = resultSlots[1].notation;
    settings->secondaryResultEnabled = resultSlots[1].enabled;
    settings->secondaryResultPrecision = resultSlots[1].precision;
    settings->secondaryComplexNumbers = true;
    settings->secondaryResultComplexForm = resultSlots[1].complexForm;

    settings->tertiaryResultFormat = resultSlots[2].notation;
    settings->tertiaryResultEnabled = resultSlots[2].enabled;
    settings->tertiaryResultPrecision = resultSlots[2].precision;
    settings->tertiaryComplexNumbers = true;
    settings->tertiaryResultComplexForm = resultSlots[2].complexForm;

    settings->quaternaryResultFormat = resultSlots[3].notation;
    settings->quaternaryResultEnabled = resultSlots[3].enabled;
    settings->quaternaryResultPrecision = resultSlots[3].precision;
    settings->quaternaryComplexNumbers = true;
    settings->quaternaryResultComplexForm = resultSlots[3].complexForm;

    settings->quinaryResultFormat = resultSlots[4].notation;
    settings->quinaryResultEnabled = resultSlots[4].enabled;
    settings->quinaryResultPrecision = resultSlots[4].precision;
    settings->quinaryComplexNumbers = true;
    settings->quinaryResultComplexForm = resultSlots[4].complexForm;
}

ResultSlots ResultSlotsEditor::fromEvaluationContext(const EvaluationContext& context)
{
    ResultSlots result;
    result[0].notation = context.main.fmt;
    result[0].precision = context.main.prec;
    result[0].complexForm = context.main.cplx;
    result[0].enabled = true;

    for (int i = 1; i < 5; ++i) {
        result[i] = ResultSlot();
        result[i].enabled = (i - 1) < context.extras.size();
        if (result[i].enabled) {
            const ResultLineContext& line = context.extras.at(i - 1);
            result[i].notation = line.fmt;
            result[i].precision = line.prec;
            result[i].complexForm = line.cplx;
        }
    }
    return result;
}

EvaluationContext ResultSlotsEditor::evaluationContext(const EvaluationContext& baseContext,
                                                       const ResultSlots& resultSlots)
{
    EvaluationContext context = baseContext;
    context.main.fmt = resultSlots[0].notation;
    context.main.prec = resultSlots[0].precision;
    context.main.cplx = resultSlots[0].complexForm;
    context.complexOn = true;
    context.extras.clear();

    for (int i = 1; i < 5; ++i) {
        if (!resultSlots[i].enabled)
            continue;
        ResultLineContext line;
        line.fmt = resultSlots[i].notation;
        line.prec = resultSlots[i].precision;
        line.cplx = resultSlots[i].complexForm;
        context.extras.append(line);
    }

    return context;
}

void ResultSlotsEditor::setRowControlsEnabled(int row, bool enabled)
{
    RowWidgets& widgets = m_rows[row];
    widgets.notation->setEnabled(enabled);
    widgets.autoPrecision->setEnabled(enabled);
    widgets.precision->setEnabled(enabled && !widgets.autoPrecision->isChecked());
}

ResultSlotsDialog::ResultSlotsDialog(const QString& title, const EvaluationContext& context, QWidget* parent)
    : QDialog(parent)
    , m_editor(new ResultSlotsEditor(this))
{
    setWindowTitle(title);
    m_editor->setResultSlots(ResultSlotsEditor::fromEvaluationContext(context));
    QVBoxLayout* root = new QVBoxLayout(this);
    root->addWidget(m_editor);

    QDialogButtonBox* buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    root->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    setFixedSize(sizeHint());
}

EvaluationContext ResultSlotsDialog::evaluationContext(const EvaluationContext& baseContext) const
{
    return ResultSlotsEditor::evaluationContext(baseContext, m_editor->resultSlots());
}
