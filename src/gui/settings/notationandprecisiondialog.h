// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef GUI_RESULTSLOTSDIALOG_H
#define GUI_RESULTSLOTSDIALOG_H

#include "core/session/sessionhistory.h"

#include <QDialog>
#include <QWidget>
#include <array>

class QCheckBox;
class QComboBox;
class QGridLayout;
class QLabel;
class QSpinBox;

// The notation and precision of one result line.
struct ResultSlot {
    char notation = '\0';
    int precision = -1;
    char complexForm = ComplexForm::Default;
    bool enabled = true;

    bool operator==(const ResultSlot& other) const
    {
        return notation == other.notation && precision == other.precision
            && complexForm == other.complexForm && enabled == other.enabled;
    }
    bool operator!=(const ResultSlot& other) const { return !(*this == other); }
};

// The main line, which is always enabled, and four extra lines.
using ResultSlots = std::array<ResultSlot, 5>;

// A table with a row for each result line.
class ResultSlotsEditor : public QWidget {
    Q_OBJECT

public:
    explicit ResultSlotsEditor(QWidget* parent = nullptr);

    ResultSlots resultSlots() const;
    void setResultSlots(const ResultSlots& resultSlots);
    // Adds a mark, such as a footnote's, after the main line's name.
    void markMainLine(const QString& mark);
    // The controls of the main line's row.
    QList<QWidget*> mainLineControls() const;
    // The texts of the table, for a search.
    QString searchText() const;

    static ResultSlots fromSettings();
    static void applyToSettings(const ResultSlots& resultSlots);
    static ResultSlots fromEvaluationContext(const EvaluationContext& context);
    static EvaluationContext evaluationContext(const EvaluationContext& baseContext,
                                               const ResultSlots& resultSlots);

signals:
    void changed();

private:
    struct RowWidgets {
        QCheckBox* enabled = nullptr;
        QComboBox* notation = nullptr;
        QCheckBox* autoPrecision = nullptr;
        QSpinBox* precision = nullptr;
    };

    void setRowControlsEnabled(int row, bool enabled);

    QGridLayout* m_grid;
    QLabel* m_mainLineLabel = nullptr;
    // Holds the complex forms, which the table does not show.
    ResultSlots m_slots;
    std::array<RowWidgets, 5> m_rows;
    bool m_loading = false;
};

// Changes the notation and precision of one calculation in the history.
class ResultSlotsDialog : public QDialog {
    Q_OBJECT

public:
    ResultSlotsDialog(const QString& title, const EvaluationContext& context, QWidget* parent = nullptr);
    EvaluationContext evaluationContext(const EvaluationContext& baseContext) const;

private:
    ResultSlotsEditor* m_editor;
};

#endif // GUI_RESULTSLOTSDIALOG_H
