// SPDX-FileCopyrightText: 2026 SpeedCrunch developers
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef SPEEDCRUNCH_TESTGROUPS_H
#define SPEEDCRUNCH_TESTGROUPS_H

#include <QMetaMethod>
#include <QTest>

// Only moc needs the tag. A function's data rows always run together.
#ifdef Q_MOC_RUN
#define SC_TEST_GROUP(name) name
#else
#define SC_TEST_GROUP(name)
#endif

namespace TestGroups {

inline QList<QMetaMethod> testMethods(const QObject& test)
{
    QList<QMetaMethod> methods;
    const QMetaObject* meta = test.metaObject();
    for (int i = meta->methodOffset(); i < meta->methodCount(); ++i) {
        const QMetaMethod method = meta->method(i);
        if (method.methodType() != QMetaMethod::Slot || method.access() != QMetaMethod::Private
            || method.parameterCount() != 0 || method.returnType() != QMetaType::Void)
            continue;
        const QByteArray name = method.name();
        if (name.endsWith("_data") || name == "init" || name == "cleanup"
            || name == "initTestCase" || name == "cleanupTestCase")
            continue;
        methods.append(method);
    }
    return methods;
}

inline int run(QObject& test, const QStringList& arguments)
{
    if (arguments.value(1) != QLatin1String("--test-group"))
        return QTest::qExec(&test, arguments);

    // CTest passes the requested group followed by all registered groups,
    // with the default first. A misspelled tag must never drop a test.
    const QString requested = arguments.value(2);
    const QStringList groups = arguments.mid(3);
    QStringList selected{arguments.first()};
    for (const QMetaMethod& method : testMethods(test)) {
        const QString tag = QString::fromLatin1(method.tag());
        const QString group = tag.isEmpty() ? groups.value(0) : tag;
        if (!groups.contains(group)) {
            qCritical() << "Unknown test group" << group << "for" << method.name();
            return 1;
        }
        if (group == requested)
            selected.append(QString::fromLatin1(method.name()));
    }
    if (selected.size() == 1) {
        qCritical() << "No test functions in group" << requested;
        return 1;
    }
    return QTest::qExec(&test, selected);
}

} // namespace TestGroups

#endif
