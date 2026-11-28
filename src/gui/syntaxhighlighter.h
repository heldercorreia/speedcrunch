// SPDX-FileCopyrightText: 2009-2010, 2013-2016, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef GUI_SYNTAXHIGHLIGHTER_H
#define GUI_SYNTAXHIGHLIGHTER_H

#include "core/colorscheme.h"
#include <QPair>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QTextBlockUserData>
#include <QVector>

class QPlainTextEdit;
class Evaluator;

class SyntaxHighlightBlockData : public QTextBlockUserData {
public:
    // One part of a row that shows a whole calculation. Each part is
    // highlighted as the result display line it stands for.
    struct Segment {
        enum Kind { Expression, Result, SimplifiedResult, Comment };
        int start = 0;
        int length = 0;
        Kind kind = Expression;
        bool operator==(const Segment& other) const
        {
            return start == other.start && length == other.length && kind == other.kind;
        }
    };

    bool highlightResultExpressionSyntax = false;
    QVector<Segment> segments;
};

class SyntaxHighlighter : public QSyntaxHighlighter {
    Q_OBJECT
public:
    // Layout metadata read by Editor's paint code. These properties describe
    // visible separators without inserting or replacing document characters.
    static constexpr int InputDigitSeparator = QTextFormat::UserProperty;
    static constexpr int InputRadixReplacement = QTextFormat::UserProperty + 1;
    explicit SyntaxHighlighter(QPlainTextEdit*, bool inputEditor = false);

    void setColorScheme(ColorScheme&&);
    void setEvaluator(const Evaluator* evaluator);
    QColor colorForRole(ColorScheme::Role role) const { return m_colorScheme.colorForRole(role); }

    void update();
    // Load colors without changing the widget palette or document formatting.
    void updateColorScheme();
    // While paused, blocks get no formats. Call rehighlight() after resuming.
    void setPaused(bool paused) { m_paused = paused; }
    virtual void highlightBlock(const QString&);
    void asHtml(QString& html);

protected:
    // Positions are relative to the part of the block being highlighted.
    QTextCharFormat format(int position) const;
    void setFormat(int start, int count, const QTextCharFormat& format);
    void setFormat(int start, int count, const QColor& color);

private:
    Q_DISABLE_COPY(SyntaxHighlighter)
    SyntaxHighlighter();
    SyntaxHighlighter(QObject*);
    SyntaxHighlighter(QTextDocument*);
    void groupDigits(const QString& text, int pos, int length);
    void highlightSyntaxBlock(const QString& text, bool highlightResultExpressionSyntax);
    void groupInputDigits(const QString& text);
    void formatDigitsGroup(const QString& text, int start, int end, bool invert, int size);
    const Evaluator* evaluator() const;

    ColorScheme m_colorScheme;
    QVector<QPair<QColor, QTextCharFormat>> m_colorFormats;
    const Evaluator* m_evaluator;
    const bool m_inputEditor;
    // The part of the block being highlighted, from offset to end.
    int m_formatOffset = 0;
    int m_formatEnd = -1;
    bool m_paused = false;
};

#endif
