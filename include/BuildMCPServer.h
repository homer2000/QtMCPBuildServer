#pragma once

#include "QMCPServer.h"
#include "ServerConfig.h"

// ─────────────────────────────────────────────────────────────────────────────
// BuildMCPServer — конкретная реализация QMCPServer
//
// Инструменты:
//   • get_server_version          — версия MCP-сервера
//   • get_supported_qt_kits       — список комплектов Qt
//   • scan_qt_kits                — сканирует каталог, добавляет новые киты
//   • build_<kit_id>              — сборка проекта
//   • deploy_<kit_id>             — экспорт exe + Qt-библиотеки в каталог
//   • clean_build_dir             — очистка каталога build/ проекта
//   • get_file_content            — чтение содержимого файла (скрипт, конфиг…)
// ─────────────────────────────────────────────────────────────────────────────
class BuildMCPServer : public QMCPServer
{
    Q_OBJECT

public:
    explicit BuildMCPServer(const ServerConfig &config,
                            QObject *parent = nullptr);

protected:
    MCPToolResult handleToolCall(const QString &name,
                                 const QJsonObject &args) override;

    bool handleToolCallAsync(const QJsonValue  &id,
                             const QString     &name,
                             const QJsonObject &args) override;

    void onInitialized() override;

private slots:
    void onBuildFinished (const QJsonValue &id, const MCPToolResult &result);
    void onDeployFinished(const QJsonValue &id, const MCPToolResult &result);

private:
    void registerAllTools();
    void registerKitTools(const QtKit &kit); // build_* + deploy_* для одного кита

    // Синхронные обработчики
    MCPToolResult handleGetServerVersion();
    MCPToolResult handleGetSupportedKits();
    MCPToolResult handleScanQtKits(const QJsonObject &args);
    MCPToolResult handleCleanBuildDir(const QJsonObject &args);
    MCPToolResult handleGetFileContent(const QJsonObject &args);

    // Асинхронные диспетчеры
    bool dispatchBuild (const QJsonValue &id, const QString &kitId,
                        const QJsonObject &args);
    bool dispatchDeploy(const QJsonValue &id, const QString &kitId,
                        const QJsonObject &args);

    ServerConfig m_config;

    static QString buildToolPrefix()  { return QStringLiteral("build_");  }
    static QString deployToolPrefix() { return QStringLiteral("deploy_"); }
};
