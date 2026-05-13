#pragma once

#include <QString>
#include <QList>
#include <QJsonObject>
#include <QJsonArray>

// ─────────────────────────────────────────────────────────────────────────────
// Описание одного комплекта Qt (версия + инструменты сборки)
// ─────────────────────────────────────────────────────────────────────────────
struct QtKit {
    QString kitId;          // уникальный идентификатор, напр. "qt5_gcc_linux_x64"
    QString qtVersion;      // "5.15.2"
    QString architecture;   // "x86_64", "i686", "arm", "arm64" …
    QString qmakePath;      // полный путь к qmake
    QString makePath;       // полный путь к make / mingw32-make
    QString compilerPath;   // полный путь к компилятору (g++, clang++)
    QString compilerName;   // "GCC", "MinGW", "MSVC", "Clang" …
    QString displayName;    // "Qt 5.15.2 (MinGW 8.1.0 32-bit)"
};

// ─────────────────────────────────────────────────────────────────────────────
// Результат сканирования каталога Qt
// ─────────────────────────────────────────────────────────────────────────────
struct ScanResult {
    QList<QtKit> added;     // новые киты, добавленные в конфиг
    QList<QtKit> skipped;   // найдены, но уже были в конфиге (по kit_id)
    QStringList  errors;    // некритичные предупреждения при сканировании
};

// ─────────────────────────────────────────────────────────────────────────────
// Глобальные настройки сервера
// ─────────────────────────────────────────────────────────────────────────────
struct ServerConfig {
    QString        serverVersion;   // версия самого MCP-сервера
    QString        configFilePath;  // путь к файлу конфигурации (для сохранения)
    QList<QtKit>   kits;            // список комплектов Qt

    // --- загрузка / сохранение -----------------------------------------------
    bool loadFromFile(const QString &filePath, QString &outError);
    bool saveToFile(QString &outError) const;

    // --- сканирование каталога -----------------------------------------------
    // Сканирует rootPath, находит установки Qt, добавляет новые киты в kits[],
    // сохраняет конфиг. Возвращает описание того что нашлось.
    ScanResult scanAndAdd(const QString &rootPath, QString &outError);

    // --- вспомогательные -----------------------------------------------------
    const QtKit *findKit(const QString &kitId) const;

private:
    // Попытка построить QtKit из каталога <rootPath>/<version>/<toolchain>/
    static bool tryBuildKit(const QString &versionDir,
                            const QString &toolchainDir,
                            QtKit         &outKit,
                            QString       &outError);

    // Определить путь к make/mingw32-make для данного тулчейна
    static QString findMake(const QString &toolchainDir,
                            const QString &qtRootDir);

    // Определить путь к компилятору
    static QString findCompiler(const QString &toolchainDir);

    // Сгенерировать kit_id из версии и тулчейна, гарантированно уникальный
    QString makeKitId(const QString &qtVersion,
                      const QString &toolchainName) const;

    // Сериализовать один кит в JSON
    static QJsonObject kitToJson(const QtKit &kit);
};
