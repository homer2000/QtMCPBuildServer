#include "BuildToolHandler.h"
#include "ProcessRunner.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

// ─────────────────────────────────────────────────────────────────────────────
// BuildThread::run()   [выполняется в рабочем потоке, event loop НЕ запускается]
// ─────────────────────────────────────────────────────────────────────────────

void BuildThread::run()
{
    // ── 1. Проверка каталога проекта ──────────────────────────────────────────
    QDir projDir(projectDir);
    if (!projDir.exists()) {
        emit finished(requestId,
            MCPToolResult::error(
                QString("Project directory does not exist: %1").arg(projectDir)));
        return;
    }

    // ── 2. Создать build/ ─────────────────────────────────────────────────────
    const QString buildPath = projDir.filePath(QStringLiteral("build"));
    if (!QDir(buildPath).exists()) {
        if (!projDir.mkdir(QStringLiteral("build"))) {
            emit finished(requestId,
                MCPToolResult::error(
                    QString("Cannot create build directory: %1").arg(buildPath)));
            return;
        }
    }

    // ── 3. Очистка build/ если запрошено ─────────────────────────────────────
    if (cleanBuild) {
        QString cleanErr;
        if (!cleanDirectory(buildPath, cleanErr)) {
            emit finished(requestId,
                MCPToolResult::error(
                    QString("Failed to clean build directory: %1").arg(cleanErr)));
            return;
        }
    }

    // ── 4. PATH с каталогом компилятора ──────────────────────────────────────
    QStringList extraEnv;
    if (!kit.compilerPath.isEmpty()) {
        const QString compilerDir = QFileInfo(kit.compilerPath).absolutePath();
        const QString currentPath = qEnvironmentVariable("PATH");
        extraEnv << QStringLiteral("PATH=%1:%2").arg(compilerDir, currentPath);
    }

    // ── 5. qmake ──────────────────────────────────────────────────────────────
    const ProcessRunner::Result qmakeResult = ProcessRunner::run(
        kit.qmakePath,
        QStringList() << projDir.absolutePath(),
        buildPath,
        extraEnv
    );

    if (!qmakeResult.ok()) {
        emit finished(requestId, MCPToolResult::error(
            QString("=== qmake FAILED (exit code %1) ===\n\n%2")
                .arg(qmakeResult.exitCode)
                .arg(qmakeResult.output)));
        return;
    }

    // ── 6. make ───────────────────────────────────────────────────────────────
    const ProcessRunner::Result makeResult = ProcessRunner::run(
        kit.makePath,
        QStringList(),
        buildPath,
        extraEnv
    );

    if (!makeResult.ok()) {
        emit finished(requestId, MCPToolResult::error(
            QString("=== qmake OK ===\n\n=== make FAILED (exit code %1) ===\n\n%2")
                .arg(makeResult.exitCode)
                .arg(makeResult.output)));
        return;
    }

    // ── 7. Успех ──────────────────────────────────────────────────────────────
    const QStringList warnings = extractWarnings(makeResult.output);
    const QString     exePath  = findExecutable(buildPath);

    QString msg = QStringLiteral("Build succeeded.\n\n");
    msg += exePath.isEmpty()
           ? QStringLiteral("Executable: (not found in build directory)\n")
           : QString("Executable: %1\n").arg(exePath);

    if (!warnings.isEmpty()) {
        msg += QString("\nWarnings (%1):\n").arg(warnings.size());
        for (const QString &w : warnings)
            msg += QStringLiteral("  ") + w + QStringLiteral("\n");
    }

    emit finished(requestId, MCPToolResult::ok(msg));
}

// ─────────────────────────────────────────────────────────────────────────────
// Рекурсивная очистка каталога
// ─────────────────────────────────────────────────────────────────────────────

bool BuildThread::cleanDirectory(const QString &path, QString &err)
{
    QDir dir(path);
    if (!dir.exists()) return true;

    const QFileInfoList entries = dir.entryInfoList(
        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);

    for (const QFileInfo &fi : entries) {
        if (fi.isDir()) {
            QDir sub(fi.absoluteFilePath());
            if (!sub.removeRecursively()) {
                err = QStringLiteral("Cannot remove directory: ") + fi.absoluteFilePath();
                return false;
            }
        } else {
            if (!QFile::remove(fi.absoluteFilePath())) {
                err = QStringLiteral("Cannot remove file: ") + fi.absoluteFilePath();
                return false;
            }
        }
    }
    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// Поиск исполняемого файла в каталоге сборки
// ─────────────────────────────────────────────────────────────────────────────

QString BuildThread::findExecutable(const QString &buildDir)
{
    QDir dir(buildDir);
    const QStringList subdirs = {
        buildDir,
        dir.filePath(QStringLiteral("release")),
        dir.filePath(QStringLiteral("debug"))
    };

    for (const QString &sd : subdirs) {
        QDir d(sd);
        if (!d.exists()) continue;
        const QFileInfoList list = d.entryInfoList(
            QDir::Files | QDir::Executable | QDir::NoDotAndDotDot);
        for (const QFileInfo &fi : list) {
            const QString suffix = fi.suffix().toLower();
            if (suffix.isEmpty() || suffix == QStringLiteral("out"))
                return fi.absoluteFilePath();
        }
    }
    return QString();
}

// ─────────────────────────────────────────────────────────────────────────────
// Извлечение предупреждений компилятора
// ─────────────────────────────────────────────────────────────────────────────

QStringList BuildThread::extractWarnings(const QString &output)
{
    QStringList result;
    static const QRegularExpression re(
        QStringLiteral("^.*warning:.*$"),
        QRegularExpression::MultilineOption
        | QRegularExpression::CaseInsensitiveOption);

    QRegularExpressionMatchIterator it = re.globalMatch(output);
    while (it.hasNext()) {
        const QString line = it.next().captured(0).trimmed();
        if (!line.isEmpty())
            result << line;
    }
    return result;
}

// ─────────────────────────────────────────────────────────────────────────────
// BuildJob::~BuildJob
// ─────────────────────────────────────────────────────────────────────────────

BuildJob::~BuildJob()
{
    if (m_thread && m_thread->isRunning()) {
        // Ждём завершения рабочего потока
        m_thread->wait(60000);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// BuildJob::start
// ─────────────────────────────────────────────────────────────────────────────

void BuildJob::start(const QJsonValue &id,
                     const QtKit     &kit,
                     const QString   &projectDir,
                     bool             cleanBuild,
                     QObject         *resultReceiver,
                     const char      *finishedSlot)
{
    m_thread = new BuildThread(this); // parent=this, живёт пока BuildJob жив

    m_thread->requestId  = id;
    m_thread->kit        = kit;
    m_thread->projectDir = projectDir;
    m_thread->cleanBuild = cleanBuild;

    // [1] Результат → получателю (BuildMCPServer::onBuildFinished)
    //     Qt::DirectConnection: слот выполняется прямо в рабочем потоке — допустимо, т.к. sendToolResult() защищён мьютексом
    connect(m_thread, SIGNAL(finished(QJsonValue,MCPToolResult)),
            resultReceiver, finishedSlot,
            Qt::DirectConnection);

    // [2] После доставки результата — останавливаем поток
    //     (BuildThread::run() уже завершился, QThread сам выйдет после run())
    // Примечание: QThread завершается автоматически когда run() возвращается,
    // поэтому дополнительный quit() не нужен.

    // [3] Очистка после завершения потока
    connect(m_thread, &QThread::finished,
            m_thread, &QObject::deleteLater);

    m_thread->start();
}
