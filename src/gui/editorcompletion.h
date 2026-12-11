// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef GUI_EDITORCOMPLETION_H
#define GUI_EDITORCOMPLETION_H

#include <QColor>
#include <QObject>
#include <QStringList>
#include <QStringView>

class Editor;
class QKeyEvent;
class QTreeWidget;
class QWheelEvent;

namespace CompletionMatching {

enum class Match { Exact, Prefix, PrefixIgnoringCase, Substring, SubstringIgnoringCase, Description, None };
Match rank(QStringView name, QStringView fragment, bool unitContext = false);

}

class EditorCompletion : public QObject {
    Q_OBJECT

public:
    EditorCompletion(Editor*);
    ~EditorCompletion() override;

    bool eventFilter(QObject*, QEvent*) override;
    bool isVisible() const;
    bool handleEditorKeyPress(QKeyEvent* event);
    void hideCompletion();
    bool handleEditorWheelEvent(QWheelEvent* event);
    void setThemeColors(const QColor& background,
                        const QColor& foreground,
                        const QColor& scrollbarThumb,
                        const QColor& scrollbarThumbForeground,
                        const QColor& selectedRow,
                        const QColor& selectedRowForeground,
                        const QColor& outline,
                        int cornerRadius);
    void showCompletion(const QStringList& choices, const QString& fragment = QString(),
                        const QStringList& units = {});

signals:
    void selectedCompletion(const QString&, bool unit);

public slots:
    void doneCompletion();
    void selectItem(const QString&);

private:
    Q_DISABLE_COPY(EditorCompletion)

    Editor* m_editor;
    QTreeWidget* m_popup;
    bool m_popupInteracted = false;
    QColor m_backgroundColor;
    QColor m_foregroundColor;
    QColor m_scrollbarThumbColor;
    QColor m_scrollbarThumbForegroundColor;
    QColor m_selectedRowColor;
    QColor m_selectedRowForegroundColor;
    QColor m_outlineColor;
    int m_cornerRadius = 0;

    bool handleCompletionKey(QKeyEvent* event);
    void applyThemeColors();
    void restoreEditorFocus();
};

#endif
