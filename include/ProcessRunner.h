#pragma once

#include <QString>
#include <QStringList>

// ─────────────────────────────────────────────────────────────────────────────
// ProcessRunner — тонкая обёртка вокруг QProcess для запуска из рабочих потоков.
//
// QProcess корректно работает без event loop при условии, что вывод читается
// синхронно через waitForReadyRead/readAll, а не через сигналы readyRead.
// Используем MergedChannels чтобы stdout и stderr шли в один поток.
// ─────────────────────────────────────────────────────────────────────────────

namespace ProcessRunner {

struct Result {
    int     exitCode = -1;
    QString output;
    bool    ok() const { return exitCode == 0; }
};

// Запустить программу синхронно. extraEnv — список "KEY=VALUE".
Result run(const QString     &program,
           const QStringList &args,
           const QString     &workDir,
           const QStringList &extraEnv = {});

} // namespace ProcessRunner
