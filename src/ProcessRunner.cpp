#include "ProcessRunner.h"

#include <QProcess>
#include <QProcessEnvironment>

namespace ProcessRunner {

Result run(const QString     &program,
           const QStringList &args,
           const QString     &workDir,
           const QStringList &extraEnv)
{
    Result res;

    QProcess proc;
    proc.setWorkingDirectory(workDir);

    // stdout + stderr объединяем в один поток — удобно для вывода сборки
    proc.setProcessChannelMode(QProcess::MergedChannels);

    // Применяем переменные окружения если переданы
    if (!extraEnv.isEmpty()) {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        for (const QString &kv : extraEnv) {
            const int eq = kv.indexOf(QLatin1Char('='));
            if (eq > 0)
                env.insert(kv.left(eq), kv.mid(eq + 1));
        }
        proc.setProcessEnvironment(env);
    }

    proc.start(program, args);

    if (!proc.waitForStarted(10000)) {
        res.exitCode = -1;
        res.output   = QString("Failed to start: %1\n%2")
                           .arg(program, proc.errorString());
        return res;
    }

    // Читаем вывод в цикле пока процесс работает.
    // Это предотвращает deadlock: если не читать, pipe-буфер (~64KB) переполняется
    // и процесс зависает на write(). waitForReadyRead разблокирует чтение
    // без event loop — QProcess поддерживает это в синхронном режиме.
    QByteArray output;
    while (proc.state() != QProcess::NotRunning) {
        if (proc.waitForReadyRead(500))
            output += proc.readAllStandardOutput();
    }
    // Дочитываем остаток из буфера после завершения
    output += proc.readAllStandardOutput();

    res.exitCode = proc.exitCode();
    res.output   = QString::fromLocal8Bit(output);
    return res;
}

} // namespace ProcessRunner
