// SPDX-FileCopyrightText: 2007-2010, 2013-2016, 2018, 2020, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef CORE_EVALUATOR_H
#define CORE_EVALUATOR_H

// Uncomment to trace scanning and parsing to the terminal and eval.log.
// #define EVALUATOR_DEBUG

#include "core/evaluator/functions.h"
#include "core/evaluator/opcode.h"
#include "core/evaluator/symbolcontext.h"
#include "core/evaluator/variable.h"
#include "core/evaluator/userfunction.h"
#include "core/evaluator/userunit.h"

#include "math/hmath.h"
#include "math/cmath.h"
#include "math/quantity.h"

#include <QDeadlineTimer>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QVector>

#include <atomic>
#include <functional>

class Token {
public:
    enum Operator {
        Invalid = 0,
        Addition, Subtraction, Multiplication,
        Division, IntegerDivision, Exponentiation,
        Super0, Super1, Super2, Super3, Super4,
        Super5, Super6, Super7, Super8, Super9,
        AssociationStart, AssociationEnd,
        ListSeparator, Factorial, Assignment, Modulo, Percent,
        ArithmeticLeftShift, ArithmeticRightShift,
        BitwiseLogicalNOT,
        BitwiseLogicalAND, BitwiseLogicalOR,
        Phasor,
        UnitConversion,
        Function // For managing shift/reduce conflicts.
    };
    enum Type {
        stxUnknown, stxNumber, stxIdentifier, stxUnitIdentifier, stxBareUnitIdentifier,
        stxVariableIdentifier, stxUnitVariableFactor,
        stxAbstract, // isOperand
        stxOperator, stxOpenPar, stxClosePar, stxSep // isOperator
    };

    static const Token null;
    static int precedence(Operator);

    Token(Type = stxUnknown, const QString& = QString(), int pos = -1,
          int size = -1);
    Token(const Token&);

    Quantity asNumber() const;
    Operator asOperator() const;
    QString description() const;
    bool isNumber() const { return m_type == stxNumber; }
    bool isOperator() const { return m_type >= stxOperator; }
    bool isIdentifier() const { return m_type == stxIdentifier; }
    bool isUnitIdentifier() const { return m_type == stxUnitIdentifier || isBareUnitIdentifier(); }
    bool isBareUnitIdentifier() const { return m_type == stxBareUnitIdentifier; }
    bool isExplicitVariable() const { return m_type == stxVariableIdentifier || isUnitVariableFactor(); }
    bool isUnitVariableFactor() const { return m_type == stxUnitVariableFactor; }
    bool isAbstract() const { return m_type == stxAbstract; }
    bool isOperand() const { return isNumber() || isIdentifier()
                                    || isUnitIdentifier() || isExplicitVariable()
                                    || isAbstract(); }
    int pos() const { return m_pos; }
    void setPos(int pos) { m_pos = pos; }
    int size() const { return m_size; }
    void setSize(int size) { m_size = size; }
    QString text() const { return m_text; }
    Type type() const { return m_type; }
    int minPrecedence() const { return m_minPrecedence; }
    void setMinPrecedence(int value) { m_minPrecedence = value; }
    bool hasExplicitUnitAttachment() const { return m_explicitUnitAttachment; }
    void setExplicitUnitAttachment(bool value) { m_explicitUnitAttachment = value; }

    Token& operator=(const Token&);

protected:
    // Start position of the text that token represents in the expression
    // (might include extra space characters).
    int m_pos;
    // Size of text that token represents in the expression
    // (might include extra space characters).
    int m_size;
    // Precedence of the operator with the lowest precedence contained
    // in this token.
    int m_minPrecedence;
    // Normalized version of that token text (only valid when the token
    // represents a single token).
    QString m_text;
    Type m_type;
    // True only for a value followed directly by a unit block. Grouping or
    // another completed operation makes its meaning as a power base explicit.
    bool m_explicitUnitAttachment;
};

class Tokens : public QVector<Token> {
public:
    Tokens()
        : QVector<Token>()
        , m_valid(true)
    { }

    bool valid() const { return m_valid; }
    void setValid(bool v) { m_valid = v; }

#ifdef EVALUATOR_DEBUG
    void append(const Token&);
#endif  /* EVALUATOR_DEBUG */

protected:
    bool m_valid;
};

class Evaluator : public QObject {
    Q_OBJECT
    using ForceBuiltinVariableErasure = bool;

public:
    struct UnitAmbiguity {
        int start;
        int length;
        QString name;

        QString message() const;
    };

    static Evaluator* instance();
    // An empty list allows all functions. Otherwise, list canonical built-in names.
    enum class UserCalls { Default, CheckBody };
    explicit Evaluator(const QStringList& allowedFunctions = {}, UserCalls userCalls = UserCalls::Default);
    void reset();

    static bool isSeparatorChar(const QChar&);
    static bool isRadixChar(const QChar&);
    // Whether a character can start a name, or continue one, as the scanner
    // reads names.
    static bool isIdentifierStartChar(const QChar&);
    static bool isIdentifierContinueChar(const QChar&);
    // Whether an error names a function, variable or unit that does not
    // exist, which no value of the variables can fix.
    static bool isNameError(const QString& error);
    static bool isUnavailableFunctionError(const QString& error);
    static bool isCommentOnlyExpression(const QString&);
    static QString simplifyInterpretedExpression(const QString&);
    static QString formatInterpretedExpressionForDisplay(const QString&);
    static QString formatInterpretedExpressionForDisplay(const QString&, const Evaluator*);
    static QString formatIntegerPowersForDisplay(const QString&);
    // Whether the division at divisionIndex is a whole numeric fraction
    // exponent, as in "^(1/2)" or "^(-2/3)", which displays without spaces.
    static bool isNumericFractionExponentDivision(const Tokens&, int divisionIndex);
    static QString formatInterpretedExpressionSimplifiedForDisplay(const QString&);
    static QString formatInterpretedExpressionSimplifiedForDisplay(const QString&, const Evaluator*);
    static bool expressionUsesRandomFunction(const QString&, const Evaluator* = nullptr);
    static QString fixNumberRadix(const QString&, QChar requiredRadix = {});
    static QString expandSuperscriptPowers(const QString&);
    static QString expandListBraces(const QString&);
    static QString fixSexagesimal(const QString&, QString& unit, QChar requiredRadix = {});
    static QStringList builtInUnitIdentifiers();
    // The unit name a conversion to targetText gives, in the superscript or
    // slash style for negative exponents. Nested conversions and affine
    // units are named differently and are not covered.
    static QString conversionTargetUnitName(const QString& targetText, bool superscriptStyle);

    enum class ImplicitFunctionArgument { UseAns, Disabled };
    QString autoFix(const QString&, ImplicitFunctionArgument = ImplicitFunctionArgument::UseAns);
    QString dump();
    QString error() const;
    QString interpretedExpression() const;
    QString interpretedExpressionWithInfinityBounds() const;
    Quantity eval();
    // Local bindings apply to bare references in this expression. Explicit
    // @ references still use the evaluator's symbol context.
    Quantity evalNoAssign(const QHash<QString, Quantity>* localBindings = nullptr);
    // Read the instructions used by the last evaluation without parsing again.
    // The references last until this evaluator compiles another expression.
    struct CompiledExpression {
        const QVector<Opcode>& instructions;
        const QVector<Quantity>& constants;
        const QStringList& identifiers;
    };
    std::optional<CompiledExpression> compiledExpression() const;
    Quantity evalUpdateAns();
    QString expression() const;
    bool hasImplicitMultiplication() const;
    bool isValid();
    Tokens scan(const QString&, QString* normalizedSource = nullptr, QChar requiredRadix = {}) const;
    // Apply unit rules to scanned tokens, adding unit brackets where needed.
    Tokens resolveUnitSyntax(const Tokens&, QStringView source,
                             bool* validConversionTargets = nullptr) const;
    QList<UnitAmbiguity> bareUnitAmbiguities(const QString& source) const;
    bool hasBareUnitAmbiguity() const { return !m_unresolvedBareUnits.isEmpty(); }
    // Apply the user's input preference to new calculator input. Stored and
    // generated expressions keep the flexible parser.
    enum class ExpressionInput { Flexible, CalculatorEditor };
    void setExpression(const QString&, ExpressionInput = ExpressionInput::Flexible);
    Tokens tokens() const;
    bool isUserFunctionAssign() const;
    bool isUserUnitAssign() const;
    bool isUserVariableAssign() const;
    // True for a del(...) statement, which deletes user definitions.
    bool isUserDefinitionDelete() const;

    // Live results set a time limit, so a slow calculation cannot block typing.
    // Slow code asks shouldStopForTimeLimit() and gives up when it says yes.
    void setTimeLimit(QDeadlineTimer deadline);
    QDeadlineTimer timeLimit() const { return m_timeLimit; }
    bool shouldStopForTimeLimit() const;
    bool stoppedForTimeLimit() const;

    // Runs slow algebra work, such as factor(). The task checks the flag
    // often and stops soon after it is set. The GUI can install a runner
    // that keeps the window responsive and lets the user cancel. Without a
    // runner, or with a time limit set, the task runs on this thread.
    using LongTask = std::function<void(const std::atomic<bool>& cancel)>;
    using LongTaskRunner = std::function<void(const LongTask& task)>;
    static void setLongTaskRunner(LongTaskRunner runner);
    void runLongTask(const LongTask& task) const;
    // While a runner waits for a task, its event loop can fire timers. This
    // evaluator then ignores new expressions until the task ends.
    bool isRunningLongTask() const { return m_runningLongTask; }

    Variable getVariable(const QString&) const;
    QList<Variable> getVariables() const;
    QList<Variable> getUserDefinedVariables() const;
    QList<Variable> getUserDefinedVariablesPlusAns() const;
    void setVariable(const QString&, Quantity,
                     Variable::Type = Variable::UserDefined,
                     const QString& = QString(),
                     const QString& = QString());
    void unsetVariable(const QString&, ForceBuiltinVariableErasure = false);
    void unsetAllUserDefinedVariables();
    bool isBuiltInVariable(const QString&) const;
    bool hasVariable(const QString&) const;
    void initializeBuiltInVariables();
    void initializeAngleUnits();

    QList<UserFunction> getUserFunctions() const;
    void setUserFunction(const UserFunction&);
    void unsetUserFunction(const QString&);
    void unsetAllUserFunctions();
    bool hasUserFunction(const QString&) const;

    QList<UserUnit> getUserUnits() const;
    QStringList userUnitIdentifiers() const;
    QStringList unitCompletionIdentifiers() const;
    void setUserUnit(const UserUnit&);
    void unsetUserUnit(const QString&);
    void unsetAllUserUnits();
    bool hasUserUnit(const QString&) const;
    const UserUnit* getUserUnit(const QString&) const;
    void setAllowGlobalUserDefinitionsOverride(bool allow);
    void setSkipUserFunctionDryRun(bool skip);
    void clearGlobalUserDefinitionRegistry();
    void registerGlobalUserVariable(const QString& id);
    void registerGlobalUserFunction(const QString& name);
    void registerGlobalUserUnit(const QString& name);
    bool isGlobalUserVariable(const QString& id) const;
    bool isGlobalUserFunction(const QString& name) const;
    bool isGlobalUserUnit(const QString& name) const;
    SymbolContext& symbolContext() { return m_symbols; }
    const SymbolContext& symbolContext() const { return m_symbols; }
    void copySymbolContextFrom(const Evaluator& other);
    // Copies built-in variables and global user definitions, without ans or
    // anything defined only in the session of the other evaluator.
    void copyGlobalSymbolContextFrom(const Evaluator& other);

protected:
    void compile(const Tokens&, const QString& source);

private:
    Q_DISABLE_COPY(Evaluator)

    bool m_dirty;
    QString m_error;
    QString m_expression;
    QChar m_requiredDecimalSeparator;
    QString m_interpretedExpression;
    QString m_interpretedExpressionWithInfinityBounds;
    bool m_valid;
    QString m_assignId;
    bool m_assignFunc;
    QStringList m_assignArg;
    QString m_assignVarDescription;
    QString m_assignUnitDescription;
    QString m_assignFuncExpr;
    QString m_assignUnitExpr;
    QString m_assignFuncDescription;
    bool m_assignUnit;
    struct DeleteTarget {
        enum class Kind { Function, Variable, Unit };
        QString name;
        Kind kind;
    };
    bool m_deleteStatement = false;
    QVector<DeleteTarget> m_deleteTargets;
    QVector<Opcode> m_codes;
    QVector<Quantity> m_constants;
    QStringList m_identifiers;
    QList<int> m_unresolvedBareUnits;
    QSet<int> m_implicitMultiplicationOpcodeIndices;
    SymbolContext m_symbols;
    const QStringList m_allowedFunctions;
    const UserCalls m_userCalls;
    QSet<QString> m_functionsInUse;
    bool m_hasImplicitMultiplication;
    // Temporary gate used by the User Definitions dialog import/apply path.
    // When true, global definitions may replace previously-tagged global symbols.
    // Keep false for normal editor/session evaluation so globals stay immutable.
    bool m_allowGlobalUserDefinitionsOverride;
    // One-shot gate used when restoring saved user functions: compile the
    // definition without the placeholder dry run of its body, which needs
    // every referenced unit to exist already (e.g. global units are applied
    // only after a session is restored).
    bool m_skipUserFunctionDryRun;
    QDeadlineTimer m_timeLimit{QDeadlineTimer::Forever};
    mutable bool m_runningLongTask = false;
    mutable bool m_stoppedForTimeLimit = false;
    const Quantity& checkOperatorResult(const Quantity&);
    static QString stringFromFunctionError(Function*);
    Quantity exec(const QVector<Opcode>& opcodes,
                  const QVector<Quantity>& constants,
                  const QStringList& identifiers,
                  const QHash<QString, Quantity>* parameters = nullptr,
                  const QHash<QString, Quantity>* localBindings = nullptr);
    QString buildInterpretedExpressionFromOpcodes(bool* adjustedInfinity = nullptr) const;
    // Calls to molmass() and mass(), and to a sum or product over n. The
    // expression is the text of the formula or term. Without a value, they
    // set the error.
    std::optional<Quantity> execMassFunction(const QString& fname, const QString& expression,
                                             const QVector<Quantity>& args);
    std::optional<Quantity> execIndexedFunction(const QString& fname, const QString& expression,
                                                const QVector<Quantity>& args);
    Quantity execUserFunction(const UserFunction* function,
                              QVector<Quantity>& arguments);
    const UserFunction* getUserFunction(const QString&) const;
    bool tryGetAnyUnitQuantity(const QString& identifier, Quantity* valueOut) const;
    static int functionAssignmentBody(const Tokens&, QStringList* arguments);
    static bool isDeleteStatement(const Tokens&);
    static bool containsDeleteCall(const Tokens&);
    void compileDeleteStatement(const Tokens&, const QString& trailingComment);
    void applyDeleteStatement();
    static void classifyConversionAliases(Tokens&, QStringView source);
    static bool resolveConversionTargets(Tokens&);
    Tokens expandBareUnitSuffixes(const Tokens&, QStringView source) const;
    void compileUnitSyntax(const Tokens&, const QString& source, bool validConversionTargets);
    QList<int> bareUnitCandidates(const Tokens&, const QStringList& arguments) const;
    bool chooseBareUnitSyntax(Tokens&, const QString& source);

    bool isFunction(Token token) {
        return token.isIdentifier()
                && (FunctionRepo::instance()->find(token.text())
                    || hasUserFunction(token.text()));
    }
};

#endif
