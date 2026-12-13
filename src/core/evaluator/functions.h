// SPDX-FileCopyrightText: 2007-2009, 2013-2016, 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later


#ifndef CORE_FUNCTION_H
#define CORE_FUNCTION_H

#include "base/errors.h"
#include "math/quantity.h"

#include <functional>

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVector>

class Function;
enum class FunctionDomain {
    Arithmetic,
    Chemistry,
    Complex,
    Combinatorics,
    Probability,
    Statistics,
    Aggregation,
    Random,
    BaseConversion,
    NumberFormatting,
    IntegerArithmetic,
    SpecialFunctions,
    ExponentialLogarithmic,
    AngleConversion,
    Trigonometry,
    Bitwise,
    FloatingPoint,
    DateTime,
    LinearAlgebra,
    Geometry,
    Calculus,
    Algebra,
    UserDefinitions
};

class Function : public QObject {
    Q_OBJECT
public:
    typedef QVector<Quantity> ArgumentList;
    typedef Quantity (*FunctionImpl)(Function*, const ArgumentList&);

    Function(const QString& identifier, FunctionImpl ptr, FunctionDomain domainType,
             QObject* parent = nullptr, int argumentCount = -1)
        : QObject(parent)
        , m_identifier(identifier)
        , m_ptr(ptr)
        , m_domainType(domainType)
        , m_argumentCount(argumentCount)
    { }

    const QString& identifier() const { return m_identifier; }
    const QString& name() const { return m_name; }
    const QString& usage() const { return m_usage; }
    const QString& description() const { return m_description; }
    int minimumArguments() const { return m_argumentCount; }
    int maximumArguments() const { return m_argumentCount; }
    FunctionDomain domainType() const { return m_domainType; }
    QString domain() const;
    Error error() const { return m_error; }
    // True when a list or matrix as first argument makes the function run on
    // each element. The other arguments stay the same for every element.
    bool mapsOverCollections() const { return m_mapsOverCollections; }
    Quantity exec(const ArgumentList&);

    void setName(const QString& name) { m_name = name; }
    void setUsage(const QString& usage) { m_usage = usage; }
    void setDescription(const QString& description) { m_description = description; }
    void setError(Error error) { m_error = error; }
    void setMapsOverCollections(bool maps) { m_mapsOverCollections = maps; }

private:
    Q_DISABLE_COPY(Function)
    Function();

    Quantity execOnElements(const ArgumentList&);

    QString m_identifier;
    QString m_name;
    QString m_usage;
    QString m_description;
    Error m_error;
    FunctionImpl m_ptr;
    FunctionDomain m_domainType;
    int m_argumentCount;
    bool m_mapsOverCollections = false;
};

class FunctionRepo : public QObject {
    Q_OBJECT
public:
    static FunctionRepo* instance();
    static void withPreservedRandomState(const std::function<void()>& operation);

    void insert(Function*);
    QStringList getIdentifiers() const;
    QStringList getListedIdentifiers() const;
    QStringList getCompletionIdentifiers() const;
    Function* find(const QString& identifier) const;
    bool isIdentifierAliasOf(const QString& identifier, const QString& canonicalIdentifier) const;
    QString displayIdentifier(const QString& identifier) const;
    const QStringList& domains() const;

public slots:
    void retranslateText();

private:
    Q_DISABLE_COPY(FunctionRepo)
    FunctionRepo();

    void createFunctions();
    void setFunctionNames();
    void setNonTranslatableFunctionUsages();
    void setTranslatableFunctionUsages();

    QHash<QString, Function*> m_functions;
    mutable QStringList m_identifiers;
};

// cos(angle) + i*sin(angle), as cis() computes it: the angle follows the
// active angle mode unless it has an explicit angle unit. Returns false for
// a complex angle outside radians mode.
bool cisOfAngle(const Quantity& angle, Quantity* result);

#endif // CORE_FUNCTION_H
