#pragma once

#include <QDir>
#include <QTest>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

// When the Windows runner selects a runtime, a plugin from an installed Qt
// kit or another viewer must not turn a broken deployment into a passing test.
inline void checkLoadedModule(const QString &relativePath)
{
#ifdef Q_OS_WIN
    const auto bin = qEnvironmentVariable("QV_TEST_BIN");
    if (bin.isEmpty())
        return;
    const QFileInfo expected(QDir(bin), relativePath);
    const auto module = GetModuleHandleW(expected.fileName().toStdWString().c_str());
    QVERIFY2(module, qPrintable("Module not loaded: " + relativePath));
    wchar_t path[32768];
    const auto length = GetModuleFileNameW(module, path, 32768);
    QVERIFY(length > 0 && length < 32768);
    const auto actual = QString::fromWCharArray(path, int(length));
    qInfo().noquote() << "Loaded" << QDir::fromNativeSeparators(actual);
    QVERIFY2(QFileInfo(actual) == expected, qPrintable("Expected " + expected.absoluteFilePath()));
#else
    Q_UNUSED(relativePath);
#endif
}
