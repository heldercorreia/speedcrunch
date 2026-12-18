// SPDX-FileCopyrightText: 2007-2010, 2012-2019, 2021, 2024, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#include "gui/editor/editorcompletion.h"

#include "core/evaluator/evaluator.h"
#include "core/evaluator/functions.h"
#include "base/mathdsl.h"
#include "core/format/numberformatter.h"
#include "core/settings/settings.h"
#include "math/units/unitdisplayformat.h"
#include "math/units/units.h"
#include "gui/editor/editor.h"
#include "gui/editor/editorcompletionpopup.h"
#include "gui/editor/editorutils.h"
#include "gui/theme/uiconfig.h"

#include <QApplication>
#include <QCollator>
#include <QHeaderView>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPointer>
#include <QScrollBar>
#include <QSet>
#include <QTextBoundaryFinder>
#include <QTimer>
#include <QTreeWidget>
#include <QWheelEvent>

#include <algorithm>
#include <utility>

using EditorUtils::isInsideUnmatchedSquareBracketContext;
using EditorUtils::isUnitIdentifierCharInEditor;
using EditorUtils::normalizeTypedTextForSquareBracketContext;
using CompletionMatch = CompletionMatching::Match;
using CompletionMatching::rank;

class EditorCompletionPopup : public CompletionPopup<QTreeWidget>
{
public:
    explicit EditorCompletionPopup(QWidget* parent = nullptr)
        : CompletionPopup<QTreeWidget>(parent)
    {
        viewport()->installEventFilter(this);
    }

protected:
    bool event(QEvent* event) override
    {
        if (event->type() == QEvent::Wheel) {
            scrollByWheelEvent(static_cast<QWheelEvent*>(event));
            return true;
        }
        return QTreeWidget::event(event);
    }

    bool eventFilter(QObject* object, QEvent* event) override
    {
        if (object == viewport() && event->type() == QEvent::Wheel) {
            scrollByWheelEvent(static_cast<QWheelEvent*>(event));
            return true;
        }
        return QTreeWidget::eventFilter(object, event);
    }

    void wheelEvent(QWheelEvent* event) override
    {
        scrollByWheelEvent(event);
    }

    bool viewportEvent(QEvent* event) override
    {
        if (event->type() == QEvent::Wheel) {
            scrollByWheelEvent(static_cast<QWheelEvent*>(event));
            return true;
        }
        return QTreeWidget::viewportEvent(event);
    }

private:
    void scrollByWheelEvent(QWheelEvent* event)
    {
        const int delta = event->angleDelta().y() != 0
            ? event->angleDelta().y()
            : event->pixelDelta().y();
        if (delta == 0) {
            event->ignore();
            return;
        }

        QScrollBar* scrollBar = verticalScrollBar();
        scrollBar->setValue(scrollBar->value() - delta / 8);
        event->accept();
    }
};

static Tokens scanForCompletionContext(Evaluator* evaluator,
                                       const QString& text,
                                       bool squareBracketContext)
{
    const auto normalizeSuperscriptPowers = [&](QString source) {
        for (int i = 0; i < source.size(); ++i) {
            if (!MathDsl::isSuperscriptPowerChar(source.at(i)))
                continue;

            int j = i;
            while (j < source.size() && MathDsl::isSuperscriptPowerChar(source.at(j)))
                ++j;

            QString power;
            power.reserve(j - i + 3);
            bool negative = false;
            for (int k = i; k < j; ++k) {
                const QChar ch = source.at(k);
                if (MathDsl::isSuperscriptDigit(ch)) {
                    const QChar asciiDigit = MathDsl::superscriptDigitToAscii(ch);
                    if (!asciiDigit.isNull())
                        power += asciiDigit;
                    continue;
                }
                if (ch == MathDsl::PowNeg) {
                    if (power.isEmpty()) {
                        negative = true;
                        continue;
                    }
                    power += MathDsl::SubOpAl1;
                    continue;
                }
                if (ch == MathDsl::PowPos) {
                    if (power.isEmpty())
                        continue;
                    power += MathDsl::AddOp;
                }
            }

            if (power.isEmpty())
                continue;
            if (negative)
                power = QString(MathDsl::PowOp) + MathDsl::GroupStart + MathDsl::SubOpAl1 + power + MathDsl::GroupEnd;
            else
                power.prepend(MathDsl::PowOp);

            source.replace(i, j - i, power);
            i += power.size() - 1;
        }
        return source;
    };

    Tokens tokens = evaluator->scan(text);
    if (tokens.valid())
        return tokens;

    const QString normalized = normalizeSuperscriptPowers(text);
    if (normalized != text)
        tokens = evaluator->scan(normalized);
    if (tokens.valid())
        return tokens;

    if (squareBracketContext) {
        tokens = evaluator->scan(text + MathDsl::UnitEnd);
        if (!tokens.valid() && normalized != text)
            tokens = evaluator->scan(normalized + MathDsl::UnitEnd);
    }
    return tokens;
}

static Token completionToken(const Tokens& tokens, int end)
{
    for (auto it = tokens.crbegin(); it != tokens.crend(); ++it) {
        if (it->size() > 0 && it->pos() + it->size() == end
            && (it->isIdentifier() || it->isUnitIdentifier() || it->isExplicitVariable())) {
            return *it;
        }
    }
    return Token::null;
}

static int tokenSpellingStart(const Token& token)
{
    return token.pos() + token.size() - token.text().size();
}

namespace {

bool matchesCompletionPrefix(QStringView name, QStringView fragment, bool unitContext,
                             Qt::CaseSensitivity sensitivity)
{
    if (name.startsWith(fragment, sensitivity))
        return true;

    // Let users type 'u' for a leading micro sign in units.
    return unitContext && name.startsWith(UnicodeChars::MicroSign)
        && fragment.startsWith(QLatin1String("u"), sensitivity)
        && name.sliced(1).startsWith(fragment.sliced(1), sensitivity);
}

}

CompletionMatch CompletionMatching::rank(QStringView name, QStringView fragment, bool unitContext)
{
    if (name == fragment)
        return CompletionMatch::Exact;
    if (matchesCompletionPrefix(name, fragment, unitContext, Qt::CaseSensitive))
        return CompletionMatch::Prefix;
    if (matchesCompletionPrefix(name, fragment, unitContext, Qt::CaseInsensitive))
        return CompletionMatch::PrefixIgnoringCase;
    if (fragment.size() < 2)
        return CompletionMatch::None;
    if (name.contains(fragment, Qt::CaseSensitive))
        return CompletionMatch::Substring;
    if (name.contains(fragment, Qt::CaseInsensitive))
        return CompletionMatch::SubstringIgnoringCase;
    return CompletionMatch::None;
}

namespace {

bool matchesDescriptionWordStart(const QString& description, QStringView fragment)
{
    if (fragment.size() < 2)
        return false;

    qsizetype start = description.indexOf(fragment, 0, Qt::CaseInsensitive);
    if (start < 0)
        return false;

    QTextBoundaryFinder words(QTextBoundaryFinder::Word, description);
    for (; start >= 0; start = description.indexOf(fragment, start + 1, Qt::CaseInsensitive)) {
        words.setPosition(start);
        if (words.boundaryReasons().testFlag(QTextBoundaryFinder::StartOfItem))
            return true;
    }
    return false;
}

CompletionMatch unitCompletionMatch(const QString& name, QStringView fragment, const Evaluator& evaluator)
{
    CompletionMatch match = rank(name, fragment, true);
    if (match <= CompletionMatch::Prefix || evaluator.hasUserUnit(name))
        return match;

    for (const QString& alias : Units::pluralUnitAliases(name)) {
        // Keep exact matches for the names displayed in the popup.
        const auto aliasMatch = std::max(CompletionMatch::Prefix, rank(alias, fragment, true));
        match = std::min(match, aliasMatch);
    }
    return match;
}

}

QStringList Editor::matchFragment(const QString& id, bool unitContext) const
{
    auto choices = matchFragment(id, unitContext, FragmentMatchMode::Autocomplete);
    if (!unitContext)
        choices += matchFragment(id, true, FragmentMatchMode::Autocomplete);
    return choices;
}

QStringList Editor::matchFragment(const QString& id, bool unitContext, FragmentMatchMode mode) const
{
    const Settings* settings = Settings::instance();
    const auto nameMatches = [&](const QString& name) {
        if (mode == FragmentMatchMode::ManualKeyword)
            return matchesCompletionPrefix(name, id, unitContext, Qt::CaseSensitive);
        return rank(name, id, unitContext) != CompletionMatch::None;
    };

    QStringList choices;

    if (!unitContext && settings->autoCompletionBuiltInFunctions) {
        const auto* functions = FunctionRepo::instance();
        const bool searchDescriptions = mode == FragmentMatchMode::Autocomplete && id.size() >= 2;
        const auto identifiers = functions->getCompletionIdentifiers();
        for (const QString& identifier : identifiers) {
            const bool nameMatch = nameMatches(identifier);
            if (!nameMatch && !searchDescriptions)
                continue;

            const Function* function = functions->find(identifier);
            // Aliases share the same description, so a description match uses the main name.
            if (function && (nameMatch || (identifier == function->identifier()
                                          && matchesDescriptionWordStart(function->name(), id)))) {
                choices.append(identifier + QLatin1Char(':') + function->name());
            }
        }
        choices.sort();
    }

    const bool includeBuiltInUnits = mode == FragmentMatchMode::ManualKeyword || settings->autoCompletionBuiltInUnits;
    const bool includeUserUnits = mode == FragmentMatchMode::ManualKeyword || settings->autoCompletionUserUnits;
    if (unitContext && (includeBuiltInUnits || includeUserUnits)) {
        QStringList unitChoices;
        QSet<QString> seenUnitNames;
        const QStringList units = includeBuiltInUnits ? m_evaluator->unitCompletionIdentifiers()
                                                      : m_evaluator->userUnitIdentifiers();
        for (const QString& unitName : units) {
            const bool matches = mode == FragmentMatchMode::ManualKeyword
                ? nameMatches(unitName)
                : unitCompletionMatch(unitName, id, *m_evaluator) != CompletionMatch::None;
            if (!matches)
                continue;
            // Keep parsing support for ASCII microarcsecond alias, but avoid
            // showing it in completion where the preferred symbol is "µas".
            if (unitName == QStringLiteral("uas"))
                continue;
            if (seenUnitNames.contains(unitName))
                continue;
            seenUnitNames.insert(unitName);
            const UserUnit* userUnit = m_evaluator->getUserUnit(unitName);
            if (userUnit && !includeUserUnits)
                continue;
            QString unitDescription = tr("Unit");
            if (userUnit) {
                const QString userDescription = userUnit->description().trimmed();
                unitDescription = userDescription.isEmpty()
                    ? tr("User unit")
                    : userDescription;
            } else {
                const QString localizedName = unitLocalizedIdentifierName(unitName);
                if (!localizedName.isEmpty()) {
                    unitDescription = isUnitLocalizedNameTranslatable(localizedName)
                        ? tr(localizedName.toUtf8().constData())
                        : localizedName;
                }
            }
            unitChoices.append(unitName + QStringLiteral(":") + unitDescription);
        }
        unitChoices.sort();
        choices += unitChoices;
    }

    // Find matches in variable names.
    QStringList variableChoices;
    QSet<QString> seenVariableCompletionIds;
    QList<Variable> variables = m_evaluator->getVariables();
    for (int i = 0; i < variables.count(); ++i) {
        const Variable variable = variables.at(i);
        const bool isBuiltIn = variable.type() == Variable::BuiltIn;
        const bool includeVariable = !unitContext
            && ((isBuiltIn && settings->autoCompletionBuiltInVariables)
                || (!isBuiltIn && settings->autoCompletionUserVariables));
        if (!includeVariable)
            continue;

        if (nameMatches(variable.identifier())) {
            const QString completionIdentifier = variable.identifier();
            if (seenVariableCompletionIds.contains(completionIdentifier))
                continue;
            seenVariableCompletionIds.insert(completionIdentifier);
            QString variableDescription;
            if (m_evaluator->isGlobalUserVariable(completionIdentifier))
                variableDescription = NumberFormatter::format(variable.value());
            else
                variableDescription = variable.description().trimmed().isEmpty()
                    ? NumberFormatter::format(variable.value())
                    : variable.description().trimmed();
            variableChoices.append(QString("%1:%2").arg(
                completionIdentifier,
                variableDescription));
        }
    }
    variableChoices.sort();
    choices += variableChoices;

    if (!unitContext && settings->autoCompletionUserFunctions) {
        QStringList ufchoices;
        auto userFunctions = m_evaluator->getUserFunctions();
        for (int i = 0; i < userFunctions.count(); ++i) {
            if (nameMatches(userFunctions.at(i).name())) {
                const QString description = userFunctions.at(i).description().trimmed().isEmpty()
                    ? tr("User function")
                    : userFunctions.at(i).description().trimmed();
                ufchoices.append(QString("%1:%2").arg(
                    userFunctions.at(i).name(), description));
            }
        }
        ufchoices.sort();
        choices += ufchoices;
    }

    return choices;
}

QString Editor::getKeyword() const
{
    // Tokenize the expression.
    const int currentPosition = textCursor().position();
    const bool unitContextAtCursor = isInsideUnmatchedSquareBracketContext(text(), currentPosition);
    const Tokens tokens = scanForCompletionContext(
        m_evaluator,
        text(),
        unitContextAtCursor);

    // Find the token at the cursor.
    for (int i = tokens.size() - 1; i >= 0; --i) {
        const auto& token = tokens[i];
        if (token.pos() > currentPosition)
            continue;
        if (token.isIdentifier() || token.isUnitIdentifier()) {
            const QString tokenText = token.text();
            const auto matches = matchFragment(tokenText, unitContextAtCursor,
                                               FragmentMatchMode::ManualKeyword);

            // Prefer an exact identifier match under cursor; prefix matches
            // are only a fallback for partial identifiers.
            for (const auto& match : matches) {
                const QString identifier = match.split(":").first();
                if (identifier.compare(tokenText, Qt::CaseSensitive) == 0)
                    return identifier;
            }
            if (!matches.empty())
                return matches.first().split(":").first();
        }

        // Try further to the left.
        continue;
    }
    return "";
}

void Editor::triggerAutoComplete()
{
    if (m_shouldBlockAutoCompletionOnce) {
        m_shouldBlockAutoCompletionOnce = false;
        return;
    }
    if (!m_isAutoCompletionEnabled || QApplication::activePopupWidget())
        return;
    QWidget* focusWidget = QApplication::focusWidget();
    if (!hasFocus()
        && !m_completion->isVisible()
        && focusWidget != nullptr
        && focusWidget != this
        && focusWidget != viewport())
        return;

    const int currentPosition = textCursor().position();
    if (m_suppressedCompletionPosition == currentPosition
        && m_suppressedCompletionText == text()) {
        return;
    }

    // Tokenize the expression (this is very fast).
    auto subtext = text().left(currentPosition);
    const bool squareBrackets = isInsideUnmatchedSquareBracketContext(text(), currentPosition);
    const auto tokens = scanForCompletionContext(m_evaluator, subtext, squareBrackets);
    if (!tokens.valid() || tokens.count() < 1)
        return;

    const Token lastToken = completionToken(tokens, currentPosition);
    if (lastToken.size() <= 0)
        return;
    const int start = tokenSpellingStart(lastToken) + (lastToken.isExplicitVariable() ? 1 : 0);
    const QString id = subtext.mid(start);
    if (id.isEmpty())
        return;

    const Tokens unitSyntax = m_evaluator->resolveUnitSyntax(tokens, subtext);
    const Token unitToken = completionToken(unitSyntax, currentPosition);
    const bool unitContext = squareBrackets || (unitToken.isUnitIdentifier() && !unitToken.isBareUnitIdentifier());
    QStringList choices = unitContext ? QStringList() : matchFragment(id, false, FragmentMatchMode::Autocomplete);
    if (lastToken.isExplicitVariable()) {
        choices.removeIf([this](const QString& choice) {
            return !m_evaluator->hasVariable(choice.section(':', 0, 0));
        });
    }
    const QStringList units = lastToken.isExplicitVariable()
        ? QStringList() : matchFragment(id, true, FragmentMatchMode::Autocomplete);

    // If we are assigning a user function, find matches in its arguments names
    // and replace variables names that collide.
    if (!unitContext && m_evaluator->isUserFunctionAssign()) {
        for (int i=2; i<tokens.size(); ++i) {
            if (tokens[i].asOperator() == Token::ListSeparator)
                continue;
            if (tokens[i].asOperator() == Token::AssociationEnd
                && tokens[i].text() == QString(MathDsl::GroupEnd))
                break;
            if (tokens[i].isIdentifier()) {
                const QString arg = tokens[i].text();
                if (rank(arg, id) == CompletionMatch::None)
                    continue;
                for (int j = 0; j < choices.size(); ++j) {
                    if (choices[j].split(":")[0] == arg) {
                        choices.removeAt(j);
                        j--;
                    }
                }
                choices.append(arg + ": " + tr("Argument"));
            }
        }
    }

    // No match, don't bother with completion.
    const int count = choices.size() + units.size();
    if (count == 0)
        return;

    // Single perfect match, no need to give choices.
    if (count == 1 && (choices.isEmpty() ? units.first() : choices.first()).section(':', 0, 0) == id)
        return;

    // Present the user with completion choices.
    m_completion->showCompletion(choices, id, units);
}

void Editor::autoComplete(const QString& item)
{
    insertCompletion(item, isInsideUnmatchedSquareBracketContext(text(), textCursor().position()));
}

void Editor::insertCompletion(const QString& item, bool unit)
{
    if (!m_isAutoCompletionEnabled || item.isEmpty())
        return;
    // Accepting a completion edits text (and often inserts "()" for functions),
    // which emits textChanged and would immediately reopen completion.
    m_shouldBlockAutoCompletionOnce = true;

    const int currentPosition = textCursor().position();
    const bool squareBrackets = isInsideUnmatchedSquareBracketContext(text(), currentPosition);
    const auto subtext = text().left(currentPosition);
    const auto tokens = scanForCompletionContext(m_evaluator, subtext, squareBrackets);
    if (!tokens.valid() || tokens.count() < 1)
        return;

    const Token lastToken = completionToken(tokens, currentPosition);
    if (lastToken.size() <= 0)
        return;

    const auto str = item.split(':');
    auto newTokenText = str.at(0);
    if (unit) {
        newTokenText = UnicodeChars::normalizeUnitSymbolAliases(newTokenText);
        const QString preferredShortUnitText = UnitDisplayFormat::shortDisplayName(newTokenText);
        if (preferredShortUnitText != newTokenText) {
            // Some short unit symbols are not accepted by unit-context typing
            // normalization. Fall back to the long identifier so completion
            // still inserts a valid unit token instead of becoming a no-op.
            const QString normalizedShortUnitText = normalizeTypedTextForSquareBracketContext(
                text(),
                currentPosition,
                preferredShortUnitText);
            if (!normalizedShortUnitText.isEmpty())
                newTokenText = preferredShortUnitText;
        } else {
            newTokenText = preferredShortUnitText;
        }
        const UnitId completedUnitId =
            unitIdForName(UnicodeChars::normalizeUnitSymbolAliases(newTokenText));
        if (completedUnitId != UnitId::Unknown) {
            const QString symbol = unitSymbol(completedUnitId);
            if (!symbol.isEmpty())
                newTokenText = symbol;
        }
    }
    if (!unit && newTokenText == QLatin1String("pi"))
        newTokenText = QString(UnicodeChars::Pi);
    const int replaceStart = tokenSpellingStart(lastToken) + (lastToken.isExplicitVariable() ? 1 : 0);
    const int replaceSize = currentPosition - replaceStart;
    if (!squareBrackets && !lastToken.isExplicitVariable()) {
        QString completed = text();
        completed.replace(replaceStart, replaceSize, newTokenText);
        const Tokens completedTokens = m_evaluator->resolveUnitSyntax(m_evaluator->scan(completed), completed);
        const auto token = std::find_if(completedTokens.cbegin(), completedTokens.cend(), [&](const Token& candidate) {
            return candidate.isUnitIdentifier() && tokenSpellingStart(candidate) == replaceStart;
        });
        const bool bareUnit = token != completedTokens.cend() && token->isBareUnitIdentifier();
        if (unit && (token == completedTokens.cend() || (bareUnit && m_evaluator->hasVariable(token->text()))))
            newTokenText = MathDsl::UnitStart + newTokenText + MathDsl::UnitEnd;
        else if (!unit && bareUnit && m_evaluator->hasVariable(newTokenText))
            newTokenText.prepend(MathDsl::VariablePrefix);
    }

    blockSignals(true);
    QTextCursor cursor = textCursor();
    cursor.setPosition(replaceStart);
    cursor.setPosition(replaceStart + replaceSize,
                       QTextCursor::KeepAnchor);
    setTextCursor(cursor);
    QPlainTextEdit::insertPlainText(newTokenText);
    blockSignals(false);

    cursor = textCursor();
    bool hasParensAlready = cursor.movePosition(QTextCursor::NextCharacter,
                                                QTextCursor::KeepAnchor);
    if (hasParensAlready) {
        auto nextChar = cursor.selectedText();
        hasParensAlready = (nextChar == QString(MathDsl::GroupStart));
    }
    bool isFunction = !unit && !lastToken.isExplicitVariable()
                      && (FunctionRepo::instance()->find(str.at(0))
                          || m_evaluator->hasUserFunction(str.at(0)));
    bool shouldAutoInsertParens = isFunction && !hasParensAlready;
    if (shouldAutoInsertParens) {
        insert(QString(MathDsl::GroupStart) + MathDsl::GroupEnd);
        cursor = textCursor();
        cursor.movePosition(QTextCursor::PreviousCharacter);
        setTextCursor(cursor);
    }

    checkAutoCalc();
}

bool Editor::isAutoCompletionEnabled() const
{
    return m_isAutoCompletionEnabled;
}

void Editor::setAutoCompletionEnabled(bool enable)
{
    m_isAutoCompletionEnabled = enable;
}

void Editor::checkAutoComplete()
{
    // A dismissal only suppresses completion until the next text edit, even
    // when later edits restore the same text and cursor position.
    m_suppressedCompletionText.clear();
    m_suppressedCompletionPosition = -1;

    if (!m_isAutoCompletionEnabled)
        return;

    m_completionTimer->stop();
    m_completionTimer->setSingleShot(true);
    m_completionTimer->start();
}

bool Editor::reservesCompletionKey(const QKeyEvent* event) const
{
    if (!m_completion->isVisible())
        return false;
    switch (event->key()) {
    case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Tab: case Qt::Key_Backtab:
    case Qt::Key_Escape: case Qt::Key_Up: case Qt::Key_Down:
    case Qt::Key_Home: case Qt::Key_End: case Qt::Key_PageUp: case Qt::Key_PageDown:
        return true;
    default:
        return false;
    }
}

void Editor::stopAutoComplete(bool restoreFocus)
{
    m_completionTimer->stop();
    m_completion->selectItem(QString());
    if (!restoreFocus) {
        m_completion->hideCompletion();
        return;
    }
    m_completion->doneCompletion();
    setFocus();
}

EditorCompletion::EditorCompletion(Editor* editor)
    : QObject(editor)
{
    m_editor = editor;

    m_popup = new EditorCompletionPopup();
    m_popup->setObjectName(QStringLiteral("editorCompletionPopup"));
    m_popup->setFrameShape(QFrame::NoFrame);
    m_popup->setColumnCount(3);
    m_popup->setRootIsDecorated(false);
    m_popup->header()->hide();
    m_popup->header()->setStretchLastSection(false);
    m_popup->setEditTriggers(QTreeWidget::NoEditTriggers);
    m_popup->setSelectionBehavior(QTreeWidget::SelectRows);
    m_popup->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_popup->setMouseTracking(true);
    m_popup->installEventFilter(this);
    m_popup->viewport()->installEventFilter(this);

    m_popup->hide();
    // ToolTip creates a positioned, non-grabbing xdg_popup on Wayland. Tool
    // creates an xdg_toplevel whose position is controlled by the compositor.
    // Keyboard input stays with the editor; our event filter handles clicks.
    m_popup->setParent(editor, Qt::ToolTip | Qt::FramelessWindowHint);
    m_popup->setAutoFillBackground(true);
#ifdef Q_OS_MACOS
    // See-through, so the system style can draw smooth rounded corners.
    m_popup->setAttribute(Qt::WA_TranslucentBackground, true);
#else
    m_popup->setAttribute(Qt::WA_TranslucentBackground, false);
#endif
    m_popup->setAttribute(Qt::WA_ShowWithoutActivating, true);
    m_popup->setAttribute(Qt::WA_NoMouseReplay, true);
    m_popup->setFocusPolicy(Qt::NoFocus);
    m_popup->setFrameStyle(QFrame::NoFrame);
    qApp->installEventFilter(this);
}

EditorCompletion::~EditorCompletion()
{
    qApp->removeEventFilter(this);
    // The editor owns the popup through Qt parent-child deletion.
}

void EditorCompletion::setThemeColors(const QColor& background,
                                      const QColor& foreground,
                                      const QColor& scrollbarThumb,
                                      const QColor& scrollbarThumbForeground,
                                      const QColor& selectedRow,
                                      const QColor& selectedRowForeground,
                                      const QColor& outline,
                                      int cornerRadius)
{
    m_backgroundColor = background;
    m_foregroundColor = foreground;
    m_scrollbarThumbColor = scrollbarThumb;
    m_scrollbarThumbForegroundColor = scrollbarThumbForeground;
    m_selectedRowColor = selectedRow;
    m_selectedRowForegroundColor = selectedRowForeground;
    m_outlineColor = outline;
    m_cornerRadius = cornerRadius;
    applyThemeColors();
}

void EditorCompletion::applyThemeColors()
{
    // The theme draws its own outline. A square system popup needs a frame.
    // A rounded one has none, because its corners would cut the frame.
    m_popup->setFrameShape(m_backgroundColor.isValid() || m_cornerRadius > 0
                               ? QFrame::NoFrame : QFrame::StyledPanel);
    ToolTipStyleUtils::applyTreePopupTheme(
        m_popup,
        {m_backgroundColor,
         m_foregroundColor,
         m_scrollbarThumbColor,
         m_scrollbarThumbForegroundColor,
         m_selectedRowColor,
         m_selectedRowForegroundColor,
         m_outlineColor,
         m_cornerRadius});
    ToolTipStyleUtils::setSmoothPopupCorners(m_popup, m_backgroundColor.isValid() ? 0 : m_cornerRadius);
}

void EditorCompletion::restoreEditorFocus()
{
    m_editor->window()->activateWindow();
    m_editor->setFocus(Qt::OtherFocusReason);
    QTimer::singleShot(0, m_editor, [editor = m_editor]() {
        editor->window()->activateWindow();
        editor->setFocus(Qt::OtherFocusReason);
        editor->viewport()->setFocus(Qt::OtherFocusReason);
    });
}

bool EditorCompletion::eventFilter(QObject* object, QEvent* event)
{
    // The non-grabbing completion window needs its own dismissal when a menu
    // opens or the editor's window loses activation.
    if ((event->type() == QEvent::Show && qobject_cast<QMenu*>(object))
        || (event->type() == QEvent::WindowDeactivate && object == m_editor->window())) {
        m_editor->m_completionTimer->stop();
        m_popup->hide();
        return false;
    }

    if (m_popup->isVisible() && event->type() == QEvent::Wheel) {
        QWheelEvent* wheelEvent = static_cast<QWheelEvent*>(event);
        const bool wheelInsidePopup = object == m_popup
            || object == m_popup->viewport()
            || (object != nullptr && m_popup->isAncestorOf(qobject_cast<QWidget*>(object)))
            || m_popup->rect().contains(m_popup->mapFromGlobal(wheelEvent->globalPosition().toPoint()));
        if (wheelInsidePopup) {
            const int delta = wheelEvent->angleDelta().y() != 0
                ? wheelEvent->angleDelta().y()
                : wheelEvent->pixelDelta().y();
            if (delta != 0) {
                QScrollBar* scrollBar = m_popup->verticalScrollBar();
                scrollBar->setValue(scrollBar->value() - delta / 8);
                return true;
            }
        }
    }

    if (m_popup->isVisible() && event->type() == QEvent::MouseButtonPress) {
        const QPoint globalPosition =
            static_cast<QMouseEvent*>(event)->globalPosition().toPoint();
        if (!m_popup->rect().contains(m_popup->mapFromGlobal(globalPosition))) {
            m_editor->m_completionTimer->stop();
            m_editor->m_suppressedCompletionText = m_editor->text();
            m_editor->m_suppressedCompletionPosition = m_editor->textCursor().position();
            m_popup->hide();
            if (!m_editor->hasFocus())
                m_editor->hideThemedCursorAndStopBlink();
            return false;
        }
    }

    if (object != m_popup && object != m_popup->viewport())
        return false;

    if (event->type() == QEvent::ShortcutOverride
        && m_editor->reservesCompletionKey(static_cast<QKeyEvent*>(event))) {
        event->accept();
        return true;
    }

    if (object == m_popup && event->type() == QEvent::Hide) {
        m_editor->m_completionTimer->stop();
        m_editor->m_suppressedCompletionText = m_editor->text();
        m_editor->m_suppressedCompletionPosition = m_editor->textCursor().position();
        if (!m_editor->hasFocus())
            m_editor->hideThemedCursorAndStopBlink();
        return false;
    }

    if (event->type() == QEvent::KeyPress) {
        QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);
        if (handleCompletionKey(keyEvent))
            return true;
        QApplication::sendEvent(m_editor, keyEvent);
        return true;
    }

    if (event->type() == QEvent::MouseButtonRelease && object == m_popup->viewport()) {
        QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);
        if (QTreeWidgetItem* item = m_popup->itemAt(mouseEvent->position().toPoint())) {
            CompletionPopupUtils::holdMouseSelection(m_editor);
            m_popup->setCurrentItem(item);
            doneCompletion();
            return true;
        }
    }

    return false;
}

bool EditorCompletion::isVisible() const
{
    return m_popup->isVisible();
}

void EditorCompletion::hideCompletion()
{
    m_popup->hide();
}

bool EditorCompletion::handleEditorKeyPress(QKeyEvent* event)
{
    if (!isVisible())
        return false;

    const int key = event->key();
    if (key == Qt::Key_Escape
        || key == Qt::Key_Enter
        || key == Qt::Key_Return
        || key == Qt::Key_Tab
        || key == Qt::Key_Up
        || key == Qt::Key_Down
        || key == Qt::Key_Home
        || key == Qt::Key_End
        || key == Qt::Key_PageUp
        || key == Qt::Key_PageDown) {
        return handleCompletionKey(event);
    }

    m_popup->hide();
    return false;
}

bool EditorCompletion::handleEditorWheelEvent(QWheelEvent* event)
{
    if (!m_popup->isVisible())
        return false;

    const int delta = event->angleDelta().y() != 0
        ? event->angleDelta().y()
        : event->pixelDelta().y();
    if (delta == 0)
        return false;

    QScrollBar* scrollBar = m_popup->verticalScrollBar();
    scrollBar->setValue(scrollBar->value() - delta / 8);
    event->accept();
    return true;
}

bool EditorCompletion::handleCompletionKey(QKeyEvent* event)
{
    m_editor->m_completionTimer->stop();
    const int key = event->key();

    switch (key) {
    case Qt::Key_Enter:
    case Qt::Key_Return:
        if (m_popupInteracted || Settings::instance()->autoCompletionAcceptWithEnter) {
            doneCompletion();
            return true;
        }

        m_popup->hide();
        m_editor->setFocus();
        QMetaObject::invokeMethod(m_editor, "triggerEnter", Qt::DirectConnection);
        return true;

    case Qt::Key_Tab:
        doneCompletion();
        return true;

    case Qt::Key_Escape:
        m_editor->m_suppressedCompletionText = m_editor->text();
        m_editor->m_suppressedCompletionPosition = m_editor->textCursor().position();
        m_popup->hide();
        restoreEditorFocus();
        return true;

    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_Home:
    case Qt::Key_End:
    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
        m_popupInteracted = true;
        if (m_popup->topLevelItemCount() > 0) {
            const int currentRow = qMax(0, m_popup->indexOfTopLevelItem(m_popup->currentItem()));
            const int pageStep = qMax(1, m_popup->height() / qMax(1, m_popup->sizeHintForRow(0)));
            int targetRow = currentRow;
            if (key == Qt::Key_Up)
                targetRow = currentRow - 1;
            else if (key == Qt::Key_Down)
                targetRow = currentRow + 1;
            else if (key == Qt::Key_Home)
                targetRow = 0;
            else if (key == Qt::Key_End)
                targetRow = m_popup->topLevelItemCount() - 1;
            else if (key == Qt::Key_PageUp)
                targetRow = currentRow - pageStep;
            else if (key == Qt::Key_PageDown)
                targetRow = currentRow + pageStep;
            targetRow = qBound(0, targetRow, m_popup->topLevelItemCount() - 1);
            // Pixel scrolling needs a visible column.
            const int firstVisibleColumn = m_popup->isColumnHidden(0) ? 1 : 0;
            m_popup->setCurrentItem(m_popup->topLevelItem(targetRow), firstVisibleColumn);
            m_popup->scrollTo(m_popup->currentIndex());
        }
        return true;

    default:
        m_editor->m_suppressedCompletionText = m_editor->text();
        m_editor->m_suppressedCompletionPosition = m_editor->textCursor().position();
        m_popup->hide();
        m_editor->setFocus();
        return false;
    }
}

void EditorCompletion::doneCompletion()
{
    m_popup->hide();
    QTreeWidgetItem* item = m_popup->currentItem();
    emit selectedCompletion(item ? item->text(1) : QString(),
                            item && item->data(1, Qt::UserRole).toBool());
    restoreEditorFocus();
}

void EditorCompletion::showCompletion(const QStringList& choices, const QString& fragment,
                                      const QStringList& units)
{
    if (choices.isEmpty() && units.isEmpty())
        return;
    m_popupInteracted = false;
    applyThemeColors();

    m_popup->setUpdatesEnabled(false);
    m_popup->clear();
    Evaluator* evaluator = m_editor->evaluator();
    // Inside [] only units are offered, so their rows need no type marker.
    // Unit names such as Gcd can also match functions case-insensitively.
    const bool unitContextAtCursor = isInsideUnmatchedSquareBracketContext(
        m_editor->text(),
        m_editor->textCursor().position());
    m_popup->setColumnHidden(0, unitContextAtCursor);

    struct Choice {
        QString identifier;
        QString description;
        CompletionMatch match;
        bool unit;
    };
    QList<Choice> rankedChoices;
    rankedChoices.reserve(choices.size() + units.size());
    const auto appendChoices = [&](const QStringList& rows, bool unit) {
        for (const QString& row : rows) {
            const qsizetype separator = row.indexOf(QLatin1Char(':'));
            if (separator < 0)
                continue;
            const QString identifier = row.left(separator);
            const QString description = row.mid(separator + 1);
            auto match = unit ? unitCompletionMatch(identifier, fragment, *evaluator)
                              : rank(identifier, fragment);
            if (!unit && match == CompletionMatch::None && FunctionRepo::instance()->find(identifier)
                && matchesDescriptionWordStart(description, fragment)) {
                match = CompletionMatch::Description;
            }
            rankedChoices.append(Choice{identifier, description, match, unit});
        }
    };
    appendChoices(choices, unitContextAtCursor);
    appendChoices(units, true);
    // Letter case only breaks ties. The C locale would otherwise put every
    // capital letter first, so that PI showed PiB before pi.
    QCollator byLetters;
    byLetters.setCaseSensitivity(Qt::CaseInsensitive);
    const QCollator exactly;
    std::stable_sort(rankedChoices.begin(), rankedChoices.end(), [&](const Choice& a, const Choice& b) {
        if (a.match != b.match)
            return a.match < b.match;
        int byName = byLetters.compare(a.identifier, b.identifier);
        if (byName == 0)
            byName = exactly.compare(a.identifier, b.identifier);
        if (byName != 0)
            return byName < 0;
        return exactly.compare(a.description, b.description) < 0;
    });

    QFont markerFont = m_popup->font();
    markerFont.setItalic(true);
    for (const Choice& choice : std::as_const(rankedChoices)) {
        const QString& identifier = choice.identifier;
        QString typeSymbol;
        if (!unitContextAtCursor) {
            typeSymbol = QStringLiteral("x");
            if (choice.unit) {
                typeSymbol = QStringLiteral("u");
            } else if (FunctionRepo::instance()->find(identifier)
                || evaluator->hasUserFunction(identifier)) {
                typeSymbol = QStringLiteral("f");
            } else if (evaluator->hasVariable(identifier)
                       && evaluator->getVariable(identifier).type() == Variable::BuiltIn) {
                typeSymbol = QStringLiteral("k");
            }
        }

        QStringList columns;
        columns << typeSymbol << identifier << choice.description;
        QTreeWidgetItem* item = new QTreeWidgetItem(m_popup, columns);
        item->setData(1, Qt::UserRole, choice.unit);

        if (item && m_editor->layoutDirection() == Qt::RightToLeft)
            item->setTextAlignment(1, Qt::AlignRight);

        item->setTextAlignment(0, Qt::AlignCenter);
        // Plain letters in the popup's own font, styled like math variables.
        item->setFont(0, markerFont);
    }

    m_popup->setCurrentItem(m_popup->topLevelItem(0), unitContextAtCursor ? 1 : 0);

    // Size of the pop-up.
    if (!unitContextAtCursor) {
        m_popup->resizeColumnToContents(0);
        m_popup->setColumnWidth(0, m_popup->columnWidth(0) + 18);
    }
    m_popup->resizeColumnToContents(1);
    m_popup->setColumnWidth(1, m_popup->columnWidth(1) + 25);
    m_popup->resizeColumnToContents(2);
    m_popup->setColumnWidth(2, m_popup->columnWidth(2) + 25);

    const int maxVisibleItems = 8;
    const int height =
        m_popup->sizeHintForRow(0) * qMin(maxVisibleItems, rankedChoices.size()) + 3;
    const int width = (unitContextAtCursor ? 0 : m_popup->columnWidth(0))
                      + m_popup->columnWidth(1)
                      + m_popup->columnWidth(2) + 1;

    auto cursor = m_editor->textCursor();
    cursor.movePosition(QTextCursor::StartOfWord);
    static_cast<EditorCompletionPopup*>(m_popup)->preparePlacement(
        m_editor, cursor, QSize(width, height), m_cornerRadius);
    const QRect geometry = CompletionPopupUtils::geometry(m_editor, cursor, QSize(width, height));

    m_popup->setUpdatesEnabled(true);
    if (!geometry.isValid()) {
        m_popup->hide();
        return;
    }
    m_popup->setGeometry(geometry);
    ToolTipStyleUtils::applyRoundedPopupMask(m_popup, m_cornerRadius);
    m_popup->verticalScrollBar()->setValue(m_popup->verticalScrollBar()->minimum());
    m_popup->show();
    m_editor->setFocus();
}

void EditorCompletion::selectItem(const QString& item)
{
    if (item.isNull()) {
        m_popup->setCurrentItem(0);
        return;
    }

    auto targets = m_popup->findItems(item, Qt::MatchExactly, 1);
    if (targets.count() > 0)
        m_popup->setCurrentItem(targets.at(0));
}
