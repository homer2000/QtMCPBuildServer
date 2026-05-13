#pragma once

#include <QObject>
#include <QThread>
#include <QJsonValue>
#include <QDir>

#include "QMCPServer.h"
#include "ServerConfig.h"
#include "ProcessRunner.h"

// ─────────────────────────────────────────────────────────────────────────────
// BuildThread
//
// Наследует QThread и переопределяет run() напрямую.
// Для запуска процессов использует ProcessRunner (обёртка над QProcess)
// с синхронным чтением вывода через waitForReadyRead.
//
// Схема работы:
//   BuildThread::run() [рабочий поток]
//     → создаёт/чистит build/
//     → posixRun(qmake ...) — блокирующий вызов через fork/pipe
//     → posixRun(make)      — блокирующий вызов через fork/pipe
//     → emit finished(id, result)  [→ главный поток через QueuedConnection]
// ─────────────────────────────────────────────────────────────────────────────
class BuildThread : public QThread
{
    Q_OBJECT

public:
    explicit BuildThread(QObject *parent = nullptr) : QThread(parent) {}

    // Параметры задания — заполняются до start()
    QJsonValue  requestId;
    QtKit       kit;
    QString     projectDir;
    bool        cleanBuild = false;

signals:
    void finished(const QJsonValue &id, const MCPToolResult &result);

protected:
    // Переопределяем run() — НЕ вызываем exec(), работаем синхронно
    void run() override;

private:
    static bool      cleanDirectory(const QString &path, QString &err);
    static QString   findExecutable(const QString &buildDir);
    static QStringList extractWarnings(const QString &output);
};

// ─────────────────────────────────────────────────────────────────────────────
// BuildJob — создаёт BuildThread, управляет временем жизни, не удаляет себя
// ─────────────────────────────────────────────────────────────────────────────
class BuildJob : public QObject
{
    Q_OBJECT
public:
    explicit BuildJob(QObject *parent = nullptr) : QObject(parent) {}
    ~BuildJob() override;

    void start(const QJsonValue &id,
               const QtKit     &kit,
               const QString   &projectDir,
               bool             cleanBuild,
               QObject         *resultReceiver,
               const char      *finishedSlot);

private:
    BuildThread *m_thread = nullptr;
};
