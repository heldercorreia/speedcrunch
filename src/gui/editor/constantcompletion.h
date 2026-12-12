// SPDX-FileCopyrightText: 2007-2010, 2013-2017, 2019-2020, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef GUI_CONSTANTCOMPLETION_H
#define GUI_CONSTANTCOMPLETION_H

#include <QColor>
#include <QObject>
#include <QSize>

class Editor;
class QFrame;
class QLabel;
class QLineEdit;
class QTreeWidget;
template <typename Widget> class CompletionPopup;

class ConstantCompletion : public QObject {
    Q_OBJECT

public:
    ConstantCompletion(Editor*);
    ~ConstantCompletion();

    bool eventFilter(QObject*, QEvent*) override;
    void setThemeColors(const QColor& background,
                        const QColor& foreground,
                        const QColor& scrollbarThumb,
                        const QColor& scrollbarThumbForeground,
                        const QColor& selectedRow,
                        const QColor& selectedRowForeground,
                        const QColor& outline,
                        int cornerRadius,
                        const QColor& searchButtonFill = QColor(),
                        const QColor& searchButtonCross = QColor());
    void showCompletion();
    bool isVisible() const;

signals:
    void canceledCompletion();
    void selectedCompletion(const QString&);
    void visibilityChanged();

public slots:
    void doneCompletion();

private:
    Q_DISABLE_COPY(ConstantCompletion)

    Editor* m_editor;
    QLineEdit* m_search;
    QTreeWidget* m_constantWidget;
    QLabel* m_noMatchLabel;
    CompletionPopup<QFrame>* m_popup;
    QSize m_popupSize;
    bool m_finishing = false;
    QColor m_backgroundColor;
    QColor m_foregroundColor;
    QColor m_scrollbarThumbColor;
    QColor m_scrollbarThumbForegroundColor;
    QColor m_selectedRowColor;
    QColor m_selectedRowForegroundColor;
    QColor m_outlineColor;
    QColor m_searchButtonFill;
    QColor m_searchButtonCross;
    int m_cornerRadius = 0;

    void applyThemeColors();
    void updateSearchClearButton(bool focused);
    void filter();
    void restoreEditorFocus();
};

#endif
