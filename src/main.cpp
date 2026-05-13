#include <QCoreApplication>
#include <QCommandLineParser>
#include <QFileInfo>
#include <QDir>
#include <cstdio>

#include "BuildMCPServer.h"
#include "ServerConfig.h"

// ─────────────────────────────────────────────────────────────────────────────
// Путь к конфигурационному файлу по умолчанию:
//   <папка бинаря>/QtMCPBuildServer.json
// ─────────────────────────────────────────────────────────────────────────────
static QString defaultConfigPath()
{
    const QString binDir = QFileInfo(QCoreApplication::applicationFilePath())
                               .absolutePath();
    return binDir + QDir::separator() + QStringLiteral("QtMCPBuildServer.json");
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("QtMCPBuildServer"));
    app.setApplicationVersion(QStringLiteral("1.0.0"));

    // ── Разбор аргументов командной строки ───────────────────────────────────
    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("Qt/C++ Build MCP Server\n"
                       "Exposes Qt project build operations via the MCP protocol."));
    parser.addHelpOption();
    parser.addVersionOption();

    QCommandLineOption configOption(
        QStringList() << QStringLiteral("c") << QStringLiteral("config"),
        QStringLiteral("Path to JSON configuration file "
                       "(default: <binary_dir>/QtMCPBuildServer.json)"),
        QStringLiteral("config_file"));
    parser.addOption(configOption);

    QCommandLineOption debugOption(
        QStringList() << QStringLiteral("d") << QStringLiteral("debug"),
        QStringLiteral("Enable debug output to stderr"));
    parser.addOption(debugOption);

    parser.process(app);

    const QString configPath = parser.isSet(configOption)
                               ? parser.value(configOption)
                               : defaultConfigPath();
    const bool debugMode = parser.isSet(debugOption);

    // ── Загрузка конфигурации ────────────────────────────────────────────────
    ServerConfig config;
    QString configError;
    if (!config.loadFromFile(configPath, configError)) {
        fprintf(stderr, "[QtMCPBuildServer] ERROR: %s\n",
                qPrintable(configError));
        fprintf(stderr, "Usage: %s --config <path>\n",
                qPrintable(QCoreApplication::applicationFilePath()));
        return 1;
    }

    // Если файла не было — создаём пустой чтобы при следующем запуске он уже был
    if (!QFileInfo::exists(configPath)) {
        QString saveErr;
        if (!config.saveToFile(saveErr)) {
            fprintf(stderr, "[QtMCPBuildServer] WARNING: cannot create config file: %s\n",
                    qPrintable(saveErr));
            // Не критично — продолжаем работу, scan_qt_kits создаст файл позже
        } else {
            fprintf(stderr, "[QtMCPBuildServer] Created empty config: %s\n",
                    qPrintable(configPath));
        }
    }

    fprintf(stderr,
            "[QtMCPBuildServer] Config: %s\n"
            "[QtMCPBuildServer] Server version: %s\n"
            "[QtMCPBuildServer] Qt kits available: %d\n",
            qPrintable(configPath),
            qPrintable(config.serverVersion),
            config.kits.size());

    for (const QtKit &k : config.kits) {
        fprintf(stderr, "  • %-20s  Qt %-8s  %-8s  %s\n",
                qPrintable(k.kitId),
                qPrintable(k.qtVersion),
                qPrintable(k.architecture),
                qPrintable(k.displayName));
    }

    // ── Создание и запуск MCP-сервера ────────────────────────────────────────
    BuildMCPServer server(config);
    server.setDebug(debugMode);
    server.start();

    return app.exec();
}
