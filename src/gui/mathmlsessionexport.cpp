// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gui/resultdisplay.h"

#include "core/evaluator.h"
#include "core/mathdsl.h"
#include "core/mathexport.h"
#include "core/mathpreviewexpression.h"
#include "core/regexpatterns.h"
#include "core/session.h"
#include "gui/syntaxhighlighter.h"

#include <QLocale>
#include <QXmlStreamWriter>

namespace {

QString xmlText(QString text)
{
    text.replace(RegExpPatterns::invalidXmlCharacter(), QString(QChar::ReplacementCharacter));
    return text;
}

QString stylesheet(const SyntaxHighlighter* theme)
{
    QString css = QStringLiteral(R"CSS(
body {
    box-sizing: border-box;
    max-width: 65rem;
    margin: 0 auto;
    padding: 1.5rem clamp(1rem, 4vw, 3rem);
    background: var(--background, white);
    color: var(--result, #181818);
    font: 1rem/1.5 system-ui, sans-serif;
}
h1 { margin: 0 0 1.25rem; font-size: 1.4rem; overflow-wrap: anywhere; }
article {
    padding: .75rem 0;
    border-block-start: 1px solid currentColor;
    border-color: color-mix(in srgb, currentColor 25%, transparent);
}
math { margin: 0; font-size: 1.3em; }
.math-line { overflow: auto hidden; padding-block: .35rem; }
.comment { margin: .35rem 0; white-space: pre-wrap; overflow-wrap: anywhere; }
@media print {
    body { max-width: none; padding: 0; }
    article { break-inside: avoid; }
    .math-line { overflow: visible; }
}
)CSS");
    if (!theme)
        return css;

    css += QStringLiteral(":root {\n");
    for (const auto& role : ColorScheme::roleNames())
        css += QStringLiteral("    --") + role.first + QStringLiteral(": ")
            + theme->colorForRole(role.second).name() + QStringLiteral(";\n");
    css += QStringLiteral(R"CSS(}
.expression mn { color: var(--number); }
.expression mi { color: var(--variable); }
.expression mo { color: var(--operator); }
.expression .delimiter { color: var(--parens); }
.expression .function { color: var(--function); }
.expression .unit { color: var(--unit); }
.comment { color: var(--comment); }
)CSS");
    return css;
}

QString commentText(const QString& line)
{
    const qsizetype start = line.indexOf(MathDsl::CommentSep);
    return start < 0 ? QString() : line.mid(start);
}

} // namespace

QString ResultDisplay::exportMathMl(bool useCurrentTheme) const
{
    if (!m_session)
        return {};

    QString html;
    QXmlStreamWriter writer(&html);
    writer.setAutoFormatting(true);
    writer.writeDTD(QStringLiteral("<!DOCTYPE html>"));
    writer.writeStartElement(QStringLiteral("html"));
    writer.writeAttribute(QStringLiteral("lang"), QLocale().bcp47Name());
    writer.writeStartElement(QStringLiteral("head"));
    writer.writeEmptyElement(QStringLiteral("meta"));
    writer.writeAttribute(QStringLiteral("charset"), QStringLiteral("utf-8"));
    writer.writeEmptyElement(QStringLiteral("meta"));
    writer.writeAttribute(QStringLiteral("name"), QStringLiteral("viewport"));
    writer.writeAttribute(QStringLiteral("content"), QStringLiteral("width=device-width, initial-scale=1"));
    const QString title = xmlText(m_session->name());
    writer.writeTextElement(QStringLiteral("title"), title);
    writer.writeTextElement(QStringLiteral("style"), stylesheet(useCurrentTheme ? m_highlighter : nullptr));
    writer.writeEndElement();
    writer.writeStartElement(QStringLiteral("body"));
    writer.writeStartElement(QStringLiteral("main"));
    writer.writeTextElement(QStringLiteral("h1"), title);

    const Evaluator& evaluator = *m_session->evaluator();
    const int count = m_session->historySize();
    for (int index = 0; index < count; ++index) {
        const HistoryEntry& entry = m_session->historyEntryAtRef(index);
        const QString source = entry.expr();
        const QStringList lines = Evaluator::isCommentOnlyExpression(source)
            ? QStringList{source} : historyLinesForExport(entry);
        bool startedArticle = false;
        for (qsizetype lineIndex = 0; lineIndex < lines.size(); ++lineIndex) {
            const QString& line = lines[lineIndex];
            const QString formula = MathPreview::withoutComment(line);
            QString comment = lineIndex == 0 ? commentText(source) : QString();
            if (comment.isEmpty())
                comment = commentText(line);
            if (formula.isEmpty() && comment.isEmpty())
                continue;
            if (!startedArticle) {
                writer.writeStartElement(QStringLiteral("article"));
                startedArticle = true;
            }
            if (!formula.isEmpty()) {
                writer.writeStartElement(QStringLiteral("div"));
                writer.writeAttribute(QStringLiteral("class"), QStringLiteral("math-line"));
                MathExport::writeStyledMathMl(writer, formula, lineIndex > 0, evaluator);
                writer.writeEndElement();
            }
            if (!comment.isEmpty()) {
                writer.writeStartElement(QStringLiteral("p"));
                writer.writeAttribute(QStringLiteral("class"), QStringLiteral("comment"));
                writer.writeCharacters(xmlText(comment));
                writer.writeEndElement();
            }
        }
        if (startedArticle)
            writer.writeEndElement();
    }
    writer.writeEndDocument();
    return html;
}
