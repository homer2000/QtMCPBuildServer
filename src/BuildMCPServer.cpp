#include "BuildMCPServer.h"
#include "BuildToolHandler.h"
#include "DeployToolHandler.h"

#include <QJsonArray>
#include <QJsonObject>

// ─────────────────────────────────────────────────────────────────────────────
// Constructor
// ─────────────────────────────────────────────────────────────────────────────

BuildMCPServer::BuildMCPServer(const ServerConfig &config, QObject *parent)
    : QMCPServer(QStringLiteral("QtBuildServer"),
                 config.serverVersion,
                 parent)
    , m_config(config)
{
    registerAllTools();

    setInstructions(
        "Qt/C++ build and deploy server.\n"
        "• Use 'get_supported_qt_kits' to list available Qt toolchains.\n"
        "• Use 'build_<kit_id>' to build a project (pass project_dir).\n"
        "• Use 'deploy_<kit_id>' to export the executable with all Qt "
        "  libraries into a target directory (pass executable_path and target_dir).\n"
        "• Use 'scan_qt_kits' to auto-discover Qt installations."
    );
}

// ─────────────────────────────────────────────────────────────────────────────
// registerAllTools
// ─────────────────────────────────────────────────────────────────────────────

void BuildMCPServer::registerAllTools()
{
    // ── 1. get_server_version ─────────────────────────────────────────────────
    {
        MCPToolDefinition def;
        def.name        = QStringLiteral("get_server_version");
        def.description = QStringLiteral(
            "Returns the current version of the Qt Build MCP server.");
        registerTool(def);
    }

    // ── 2. get_supported_qt_kits ──────────────────────────────────────────────
    {
        MCPToolDefinition def;
        def.name        = QStringLiteral("get_supported_qt_kits");
        def.description = QStringLiteral(
            "Returns the list of supported Qt toolchain kits. "
            "Each entry includes kit_id, Qt version, architecture, "
            "compiler, and the names of associated build/deploy tools.");
        registerTool(def);
    }

    // ── 3. scan_qt_kits ───────────────────────────────────────────────────────
    {
        MCPToolDefinition def;
        def.name        = QStringLiteral("scan_qt_kits");
        def.description = QStringLiteral(
            "Scan a directory for Qt Desktop installations and add newly "
            "found kits to the server configuration file.\n\n"
            "Expected layout (Qt Maintenance Tool):\n"
            "  <qt_root>/5.15.2/gcc_64/bin/qmake\n"
            "  <qt_root>/6.7.2/mingw_64/bin/qmake.exe\n\n"
            "Non-desktop targets (Android, WASM, iOS, QNX…) are skipped.\n"
            "Already known kits (by kit_id) are skipped.\n"
            "Config is saved automatically.");

        MCPToolParam p;
        p.name        = QStringLiteral("qt_root");
        p.type        = QStringLiteral("string");
        p.description = QStringLiteral(
            "Absolute path to the Qt root directory "
            "(the one containing version subdirectories like 5.15.2, 6.7.2).");
        p.required    = true;
        def.params.append(p);

        registerTool(def);
    }

    // ── 4. clean_build_dir ───────────────────────────────────────────────────
    {
        MCPToolDefinition def;
        def.name        = QStringLiteral("clean_build_dir");
        def.description = QStringLiteral(
            "Remove all contents of the build/ subdirectory inside the given "
            "project directory. The build/ directory itself is preserved.");

        MCPToolParam p;
        p.name        = QStringLiteral("project_dir");
        p.type        = QStringLiteral("string");
        p.description = QStringLiteral(
            "Absolute path to the project directory that contains build/.");
        p.required = true;
        def.params.append(p);

        registerTool(def);
    }

    // ── 5. build_* + deploy_* для каждого кита ────────────────────────────────
    for (const QtKit &kit : m_config.kits)
        registerKitTools(kit);
}

// ─────────────────────────────────────────────────────────────────────────────
// registerKitTools — build_<id> + deploy_<id> для одного кита
// ─────────────────────────────────────────────────────────────────────────────

void BuildMCPServer::registerKitTools(const QtKit &kit)
{
    const QString displayInfo = QString("%1, %2 %3")
        .arg(kit.displayName.isEmpty() ? kit.qtVersion : kit.displayName,
             kit.compilerName.isEmpty() ? QStringLiteral("compiler") : kit.compilerName,
             kit.architecture);

    // ── build_<kit_id> ────────────────────────────────────────────────────────
    {
        MCPToolDefinition def;
        def.name = buildToolPrefix() + kit.kitId;
        def.description = QString(
            "Build a Qt/C++ project using kit '%1' (%2).\n\n"
            "Steps: create build/ → optionally clean → qmake → make.\n\n"
            "On success: returns success message, path to executable, warnings.\n"
            "On failure: returns full build output with errors.")
            .arg(kit.kitId, displayInfo);

        MCPToolParam pDir;
        pDir.name        = QStringLiteral("project_dir");
        pDir.type        = QStringLiteral("string");
        pDir.description = QStringLiteral(
            "Absolute path to the directory containing the .pro file.");
        pDir.required = true;
        def.params.append(pDir);

        MCPToolParam pClean;
        pClean.name        = QStringLiteral("clean_build");
        pClean.type        = QStringLiteral("boolean");
        pClean.description = QStringLiteral(
            "If true, all contents of build/ are deleted before building "
            "(full rebuild). Defaults to false.");
        pClean.required = false;
        def.params.append(pClean);

        registerTool(def);
    }

    // ── deploy_<kit_id> ───────────────────────────────────────────────────────
    {
        MCPToolDefinition def;
        def.name = deployToolPrefix() + kit.kitId;
        def.description = QString(
            "Deploy a Qt/C++ executable built with kit '%1' (%2).\n\n"
            "Copies the executable and all required Qt shared libraries "
            "(.so / .dll) into the target directory. Also copies Qt plugins "
            "(platforms, imageformats, styles, etc.) based on detected modules.\n\n"
            "Qt library detection is done via ldd on the executable and its "
            "Qt dependencies (recursive). Only libraries from the kit's own "
            "Qt installation are copied — system libs (libc, libstdc++…) "
            "are left untouched.\n\n"
            "On success: returns list of copied files.\n"
            "On failure: returns error description.")
            .arg(kit.kitId, displayInfo);

        MCPToolParam pExe;
        pExe.name        = QStringLiteral("executable_path");
        pExe.type        = QStringLiteral("string");
        pExe.description = QStringLiteral(
            "Absolute path to the compiled executable file.");
        pExe.required = true;
        def.params.append(pExe);

        MCPToolParam pTarget;
        pTarget.name        = QStringLiteral("target_dir");
        pTarget.type        = QStringLiteral("string");
        pTarget.description = QStringLiteral(
            "Absolute path to the destination directory. "
            "Will be created if it does not exist.");
        pTarget.required = true;
        def.params.append(pTarget);

        registerTool(def);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// onInitialized
// ─────────────────────────────────────────────────────────────────────────────

void BuildMCPServer::onInitialized()
{
    sendLog(
        QString("QtBuildServer v%1 ready. %2 kit(s) — %3 build + %3 deploy tools.")
            .arg(serverVersion())
            .arg(m_config.kits.size())
            .arg(m_config.kits.size()),
        QStringLiteral("info"));
}

// ─────────────────────────────────────────────────────────────────────────────
// handleToolCall — синхронные инструменты
// ─────────────────────────────────────────────────────────────────────────────

MCPToolResult BuildMCPServer::handleToolCall(const QString &name,
                                             const QJsonObject &args)
{
    if (name == QStringLiteral("get_server_version"))
        return handleGetServerVersion();

    if (name == QStringLiteral("get_supported_qt_kits"))
        return handleGetSupportedKits();

    if (name == QStringLiteral("scan_qt_kits"))
        return handleScanQtKits(args);

    if (name == QStringLiteral("clean_build_dir"))
        return handleCleanBuildDir(args);

    return MCPToolResult::error(
        QStringLiteral("Internal error: unexpected synchronous call to '")
        + name + QStringLiteral("'"));
}

// ─────────────────────────────────────────────────────────────────────────────
// handleToolCallAsync — асинхронные инструменты (build_* и deploy_*)
// ─────────────────────────────────────────────────────────────────────────────

bool BuildMCPServer::handleToolCallAsync(const QJsonValue  &id,
                                         const QString     &name,
                                         const QJsonObject &args)
{
    if (name.startsWith(buildToolPrefix())) {
        const QString kitId = name.mid(buildToolPrefix().length());
        return dispatchBuild(id, kitId, args);
    }

    if (name.startsWith(deployToolPrefix())) {
        const QString kitId = name.mid(deployToolPrefix().length());
        return dispatchDeploy(id, kitId, args);
    }

    return false; // не наш — базовый класс вызовет handleToolCall
}

// ─────────────────────────────────────────────────────────────────────────────
// dispatchBuild
// ─────────────────────────────────────────────────────────────────────────────

bool BuildMCPServer::dispatchBuild(const QJsonValue  &id,
                                    const QString     &kitId,
                                    const QJsonObject &args)
{
    const QtKit *kit = m_config.findKit(kitId);
    if (!kit) {
        sendToolResult(id, MCPToolResult::error(
            QString("Unknown kit id: '%1'").arg(kitId)));
        return true;
    }

    const QString projectDir = args.value(
        QStringLiteral("project_dir")).toString().trimmed();
    if (projectDir.isEmpty()) {
        sendToolResult(id, MCPToolResult::error(
            QStringLiteral("Parameter 'project_dir' is required.")));
        return true;
    }

    const bool cleanBuild = args.value(
        QStringLiteral("clean_build")).toBool(false);

    sendLog(QString("Starting build: kit=%1, project=%2, clean=%3")
                .arg(kitId, projectDir, cleanBuild ? "yes" : "no"),
            QStringLiteral("info"));

    BuildJob *job = new BuildJob(this);
    job->start(id, *kit, projectDir, cleanBuild,
               this, SLOT(onBuildFinished(QJsonValue,MCPToolResult)));
    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// dispatchDeploy
// ─────────────────────────────────────────────────────────────────────────────

bool BuildMCPServer::dispatchDeploy(const QJsonValue  &id,
                                     const QString     &kitId,
                                     const QJsonObject &args)
{
    const QtKit *kit = m_config.findKit(kitId);
    if (!kit) {
        sendToolResult(id, MCPToolResult::error(
            QString("Unknown kit id: '%1'").arg(kitId)));
        return true;
    }

    const QString exePath = args.value(
        QStringLiteral("executable_path")).toString().trimmed();
    if (exePath.isEmpty()) {
        sendToolResult(id, MCPToolResult::error(
            QStringLiteral("Parameter 'executable_path' is required.")));
        return true;
    }

    const QString targetDir = args.value(
        QStringLiteral("target_dir")).toString().trimmed();
    if (targetDir.isEmpty()) {
        sendToolResult(id, MCPToolResult::error(
            QStringLiteral("Parameter 'target_dir' is required.")));
        return true;
    }

    sendLog(QString("Starting deploy: kit=%1, exe=%2, target=%3")
                .arg(kitId, exePath, targetDir),
            QStringLiteral("info"));

    DeployJob *job = new DeployJob(this);
    job->start(id, *kit, exePath, targetDir,
               this, SLOT(onDeployFinished(QJsonValue,MCPToolResult)));
    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// Слоты результатов
// ─────────────────────────────────────────────────────────────────────────────

void BuildMCPServer::onBuildFinished(const QJsonValue &id,
                                      const MCPToolResult &result)
{
    sendLog(result.isError ? QStringLiteral("Build failed.")
                           : QStringLiteral("Build succeeded."),
            result.isError ? QStringLiteral("error")
                           : QStringLiteral("info"));
    sendToolResult(id, result);
}

void BuildMCPServer::onDeployFinished(const QJsonValue &id,
                                       const MCPToolResult &result)
{
    sendLog(result.isError ? QStringLiteral("Deploy failed.")
                           : QStringLiteral("Deploy succeeded."),
            result.isError ? QStringLiteral("error")
                           : QStringLiteral("info"));
    sendToolResult(id, result);
}

// ─────────────────────────────────────────────────────────────────────────────
// Синхронные обработчики
// ─────────────────────────────────────────────────────────────────────────────

MCPToolResult BuildMCPServer::handleGetServerVersion()
{
    return MCPToolResult::ok(
        QStringLiteral("Qt Build MCP Server version: ") + serverVersion());
}

MCPToolResult BuildMCPServer::handleGetSupportedKits()
{
    QJsonArray kitsArr;
    for (const QtKit &kit : m_config.kits) {
        QJsonObject obj;
        obj.insert(QStringLiteral("kit_id"),        kit.kitId);
        obj.insert(QStringLiteral("qt_version"),    kit.qtVersion);
        obj.insert(QStringLiteral("architecture"),  kit.architecture);
        obj.insert(QStringLiteral("display_name"),  kit.displayName);
        obj.insert(QStringLiteral("compiler_name"), kit.compilerName);
        obj.insert(QStringLiteral("qmake"),         kit.qmakePath);
        obj.insert(QStringLiteral("make"),          kit.makePath);
        obj.insert(QStringLiteral("compiler"),      kit.compilerPath);
        obj.insert(QStringLiteral("build_tool"),    buildToolPrefix()  + kit.kitId);
        obj.insert(QStringLiteral("deploy_tool"),   deployToolPrefix() + kit.kitId);
        kitsArr.append(obj);
    }

    QJsonObject result;
    result.insert(QStringLiteral("kits_count"), kitsArr.size());
    result.insert(QStringLiteral("kits"),       kitsArr);
    return MCPToolResult::okJson(result);
}

MCPToolResult BuildMCPServer::handleScanQtKits(const QJsonObject &args)
{
    const QString qtRoot = args.value(
        QStringLiteral("qt_root")).toString().trimmed();
    if (qtRoot.isEmpty()) {
        return MCPToolResult::error(
            QStringLiteral("Parameter 'qt_root' is required."));
    }

    QString scanError;
    ScanResult scan = m_config.scanAndAdd(qtRoot, scanError);

    // Регистрируем инструменты для новых китов и уведомляем клиента.
    // notifyToolListChanged вызывается всегда после сканирования — даже если
    // новых китов не добавлено, клиент получает актуальный список инструментов.
    for (const QtKit &kit : scan.added)
        registerKitTools(kit);

    notifyToolListChanged();

    // Формируем ответ
    QJsonArray addedArr;
    for (const QtKit &k : scan.added) {
        QJsonObject o;
        o.insert(QStringLiteral("kit_id"),       k.kitId);
        o.insert(QStringLiteral("qt_version"),   k.qtVersion);
        o.insert(QStringLiteral("architecture"), k.architecture);
        o.insert(QStringLiteral("display_name"), k.displayName);
        o.insert(QStringLiteral("build_tool"),   buildToolPrefix()  + k.kitId);
        o.insert(QStringLiteral("deploy_tool"),  deployToolPrefix() + k.kitId);
        addedArr.append(o);
    }

    QJsonArray skippedArr;
    for (const QtKit &k : scan.skipped)
        skippedArr.append(k.kitId);

    QJsonArray warningsArr;
    for (const QString &w : scan.errors)
        warningsArr.append(w);
    if (!scanError.isEmpty())
        warningsArr.append(scanError);

    QJsonObject result;
    result.insert(QStringLiteral("qt_root"),       qtRoot);
    result.insert(QStringLiteral("added_count"),   scan.added.size());
    result.insert(QStringLiteral("skipped_count"), scan.skipped.size());
    result.insert(QStringLiteral("added"),         addedArr);
    result.insert(QStringLiteral("skipped"),       skippedArr);
    result.insert(QStringLiteral("warnings"),      warningsArr);
    result.insert(QStringLiteral("config_saved"),
                  !scan.added.isEmpty() && scanError.isEmpty());

    return MCPToolResult::okJson(result);
}

// ─────────────────────────────────────────────────────────────────────────────
// handleCleanBuildDir
// ─────────────────────────────────────────────────────────────────────────────

MCPToolResult BuildMCPServer::handleCleanBuildDir(const QJsonObject &args)
{
    const QString projectDir = args.value(
        QStringLiteral("project_dir")).toString().trimmed();
    if (projectDir.isEmpty())
        return MCPToolResult::error(
            QStringLiteral("Parameter 'project_dir' is required."));

    const QString buildPath = QDir::cleanPath(
        projectDir + QStringLiteral("/build"));
    QDir buildDir(buildPath);

    if (!buildDir.exists())
        return MCPToolResult::ok(
            QString("Build directory does not exist (nothing to clean): %1")
                .arg(buildPath));

    // Удаляем содержимое, сохраняя сам каталог build/
    const QFileInfoList entries = buildDir.entryInfoList(
        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);

    QStringList errors;
    int removed = 0;

    for (const QFileInfo &fi : entries) {
        bool ok = fi.isDir()
                  ? QDir(fi.absoluteFilePath()).removeRecursively()
                  : QFile::remove(fi.absoluteFilePath());
        if (ok)
            ++removed;
        else
            errors << QString("Cannot remove: %1").arg(fi.absoluteFilePath());
    }

    if (!errors.isEmpty())
        return MCPToolResult::error(
            QString("Cleaned %1 item(s), errors:\n%2")
                .arg(removed)
                .arg(errors.join(QStringLiteral("\n"))));

    return MCPToolResult::ok(
        QString("Build directory cleaned: %1\nRemoved %2 item(s).")
            .arg(buildPath)
            .arg(removed));
}
