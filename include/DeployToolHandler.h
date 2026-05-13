#pragma once

#include <QObject>
#include <QThread>
#include <QJsonValue>
#include <QSet>

#include "QMCPServer.h"
#include "ServerConfig.h"

// ─────────────────────────────────────────────────────────────────────────────
// DeployThread
//
// Алгоритм:
//   1. Проверяем исполняемый файл (executablePath).
//   2. Создаём targetDir, если не существует.
//   3. Копируем исполняемый файл в targetDir.
//   4. Через ldd находим все .so зависимости исполняемого файла.
//   5. Из полного списка зависимостей отбираем только Qt-библиотеки —
//      те, чей путь начинается с каталога <kit>/lib/.
//   6. Рекурсивно добавляем зависимости Qt-библиотек от других Qt-библиотек
//      (ldd на каждую найденную Qt .so).
//   7. Копируем все найденные Qt .so в targetDir.
//   8. Дополнительно копируем Qt plugins, нужные обнаруженным модулям:
//      platforms/, xcbglintegrations/, imageformats/ и т.д.
//   9. Возвращает список скопированных файлов.
// ─────────────────────────────────────────────────────────────────────────────
class DeployThread : public QThread
{
    Q_OBJECT

public:
    explicit DeployThread(QObject *parent = nullptr) : QThread(parent) {}

    // Параметры — заполняются до start()
    QJsonValue  requestId;
    QtKit       kit;
    QString     executablePath;   // полный путь к исполняемому файлу
    QString     targetDir;        // каталог назначения

signals:
    void finished(const QJsonValue &id, const MCPToolResult &result);

protected:
    void run() override;

private:
    // Путь к каталогу Qt lib для данного кита
    QString qtLibDir() const;

    // Путь к каталогу Qt plugins для данного кита
    QString qtPluginsDir() const;

    // Собрать все .so зависимости через ldd (рекурсивно для Qt-библиотек)
    QSet<QString> collectQtLibs(const QString &binaryPath,
                                const QString &libDir,
                                QStringList   &log) const;

    // Вспомогательный: разобрать вывод ldd, вернуть полные пути к .so
    QStringList parseLdd(const QString &lddOutput) const;

    // Определить имена Qt-модулей из списка .so файлов (напр. "Qt5Core", "Qt6Gui")
    // Нужны для подбора plugins
    QStringList qtModuleNames(const QSet<QString> &libs) const;

    // Скопировать нужные плагины для найденных Qt-модулей
    // Возвращает список скопированных файлов
    QStringList deployPlugins(const QStringList &moduleNames,
                              const QString     &pluginsDir,
                              const QString     &targetDir,
                              QStringList       &log) const;

    // Скопировать файл, не перезаписывая если уже существует с тем же размером
    static bool copyFile(const QString &src,
                         const QString &dst,
                         QString       &err);
};

// ─────────────────────────────────────────────────────────────────────────────
// DeployJob — управляет временем жизни DeployThread
// ─────────────────────────────────────────────────────────────────────────────
class DeployJob : public QObject
{
    Q_OBJECT
public:
    explicit DeployJob(QObject *parent = nullptr) : QObject(parent) {}
    ~DeployJob() override;

    void start(const QJsonValue &id,
               const QtKit     &kit,
               const QString   &executablePath,
               const QString   &targetDir,
               QObject         *resultReceiver,
               const char      *finishedSlot);

private:
    DeployThread *m_thread = nullptr;
};
