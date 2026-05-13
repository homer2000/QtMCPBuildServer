#include "DeployToolHandler.h"
#include "ProcessRunner.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QDirIterator>

// ─────────────────────────────────────────────────────────────────────────────
// DeployThread::run()
// ─────────────────────────────────────────────────────────────────────────────

void DeployThread::run()
{
    QStringList log;  // подробный лог для отладки (войдёт в ответ)

    // ── 1. Проверяем исполняемый файл ─────────────────────────────────────────
    QFileInfo exeInfo(executablePath);
    if (!exeInfo.exists() || !exeInfo.isFile()) {
        emit finished(requestId,
            MCPToolResult::error(
                QString("Executable not found: %1").arg(executablePath)));
        return;
    }

    // ── 2. Создаём targetDir ──────────────────────────────────────────────────
    QDir target(targetDir);
    if (!target.exists()) {
        if (!target.mkpath(QStringLiteral("."))) {
            emit finished(requestId,
                MCPToolResult::error(
                    QString("Cannot create target directory: %1").arg(targetDir)));
            return;
        }
    }

    // ── 3. Копируем исполняемый файл ──────────────────────────────────────────
    const QString exeDst = target.filePath(exeInfo.fileName());
    QString copyErr;
    if (!copyFile(executablePath, exeDst, copyErr)) {
        emit finished(requestId,
            MCPToolResult::error(
                QString("Cannot copy executable: %1").arg(copyErr)));
        return;
    }
    log << QString("Copied executable: %1").arg(exeDst);

    // ── 4. Определяем Qt lib dir ──────────────────────────────────────────────
    const QString libDir = qtLibDir();
    if (libDir.isEmpty() || !QDir(libDir).exists()) {
        emit finished(requestId,
            MCPToolResult::error(
                QString("Qt lib directory not found for kit '%1'. "
                        "Expected near qmake at: %2")
                    .arg(kit.kitId, kit.qmakePath)));
        return;
    }
    log << QString("Qt lib dir: %1").arg(libDir);

    // ── 5-6. Собираем все Qt .so зависимости (рекурсивно) ────────────────────
    const QSet<QString> qtLibs = collectQtLibs(executablePath, libDir, log);

    if (qtLibs.isEmpty())
        log << QStringLiteral("No Qt shared libraries found via ldd.");

    // ── 7. Копируем Qt .so в targetDir ───────────────────────────────────────
    QStringList copiedLibs;
    for (const QString &libPath : qtLibs) {
        QFileInfo li(libPath);
        const QString dst = target.filePath(li.fileName());
        if (!copyFile(libPath, dst, copyErr)) {
            log << QString("WARNING: cannot copy %1: %2").arg(libPath, copyErr);
            continue;
        }
        copiedLibs << li.fileName();
        log << QString("Copied lib: %1").arg(li.fileName());
    }

    // ── 8. Копируем плагины ───────────────────────────────────────────────────
    const QStringList moduleNames = qtModuleNames(qtLibs);
    log << QString("Detected Qt modules: %1").arg(moduleNames.join(QStringLiteral(", ")));

    const QString pluginsDir = qtPluginsDir();
    QStringList copiedPlugins;
    if (!pluginsDir.isEmpty() && QDir(pluginsDir).exists()) {
        copiedPlugins = deployPlugins(moduleNames, pluginsDir, targetDir, log);
    } else {
        log << QStringLiteral("Qt plugins directory not found, skipping plugins.");
    }

    // ── 9. Формируем ответ ────────────────────────────────────────────────────
    QStringList summary;
    summary << QString("Deploy succeeded.");
    summary << QString("Executable: %1").arg(exeDst);
    summary << QString("Qt libraries copied: %1").arg(copiedLibs.size());
    if (!copiedLibs.isEmpty())
        for (const QString &l : copiedLibs)
            summary << QStringLiteral("  ") + l;
    summary << QString("Qt plugins copied: %1").arg(copiedPlugins.size());
    if (!copiedPlugins.isEmpty())
        for (const QString &p : copiedPlugins)
            summary << QStringLiteral("  ") + p;
    summary << QString("\n--- Deploy log ---");
    summary << log;

    emit finished(requestId, MCPToolResult::ok(summary.join(QStringLiteral("\n"))));
}

// ─────────────────────────────────────────────────────────────────────────────
// qtLibDir — определяем каталог Qt lib относительно qmake
//
// Стандартная структура Qt:
//   <prefix>/bin/qmake
//   <prefix>/lib/libQt5Core.so.5
//   <prefix>/plugins/platforms/...
//
// Спрашиваем qmake напрямую: qmake -query QT_INSTALL_LIBS
// ─────────────────────────────────────────────────────────────────────────────

QString DeployThread::qtLibDir() const
{
    auto res = ProcessRunner::run(
        kit.qmakePath,
        QStringList() << QStringLiteral("-query") << QStringLiteral("QT_INSTALL_LIBS"),
        QFileInfo(kit.qmakePath).absolutePath());

    if (res.ok()) {
        const QString path = res.output.trimmed();
        if (!path.isEmpty() && QDir(path).exists())
            return path;
    }

    // Fallback: <qmake_dir>/../lib
    const QString fallback = QFileInfo(kit.qmakePath).absolutePath()
                             + QStringLiteral("/../lib");
    return QDir::cleanPath(fallback);
}

QString DeployThread::qtPluginsDir() const
{
    auto res = ProcessRunner::run(
        kit.qmakePath,
        QStringList() << QStringLiteral("-query") << QStringLiteral("QT_INSTALL_PLUGINS"),
        QFileInfo(kit.qmakePath).absolutePath());

    if (res.ok()) {
        const QString path = res.output.trimmed();
        if (!path.isEmpty() && QDir(path).exists())
            return path;
    }

    const QString fallback = QFileInfo(kit.qmakePath).absolutePath()
                             + QStringLiteral("/../plugins");
    return QDir::cleanPath(fallback);
}

// ─────────────────────────────────────────────────────────────────────────────
// collectQtLibs — рекурсивный сбор Qt .so через ldd
//
// Алгоритм:
//   pending = {executablePath}
//   visited = {}
//   while pending не пусто:
//     взять следующий файл
//     запустить ldd на него
//     из вывода отобрать .so пути, начинающиеся с libDir
//     новые (не в visited) добавить в pending и result
// ─────────────────────────────────────────────────────────────────────────────

QSet<QString> DeployThread::collectQtLibs(const QString &binaryPath,
                                           const QString &libDir,
                                           QStringList   &log) const
{
    QSet<QString> result;
    QSet<QString> visited;

    // Нормализуем libDir для сравнения
    const QString normLibDir = QDir::cleanPath(libDir) + QStringLiteral("/");

    QStringList pending;
    pending << binaryPath;

    while (!pending.isEmpty()) {
        const QString current = pending.takeFirst();
        if (visited.contains(current))
            continue;
        visited.insert(current);

        auto lddRes = ProcessRunner::run(
            QStringLiteral("/usr/bin/ldd"),
            QStringList() << current,
            QStringLiteral("/tmp"));

        if (!lddRes.ok() && lddRes.exitCode != 0) {
            log << QString("ldd failed on %1 (exit %2)")
                       .arg(QFileInfo(current).fileName())
                       .arg(lddRes.exitCode);
            continue;
        }

        const QStringList deps = parseLdd(lddRes.output);

        for (const QString &dep : deps) {
            // Принимаем только библиотеки из Qt lib dir
            const QString normDep = QDir::cleanPath(dep);
            if (!normDep.startsWith(normLibDir))
                continue;
            if (!result.contains(normDep)) {
                result.insert(normDep);
                pending << normDep; // рекурсия: ищем зависимости зависимостей
                log << QString("Found Qt dep: %1").arg(QFileInfo(normDep).fileName());
            }
        }
    }

    return result;
}

// ─────────────────────────────────────────────────────────────────────────────
// parseLdd — разбор вывода ldd
//
// Формат строк ldd:
//   libQt5Core.so.5 => /opt/Qt/5.15.2/gcc_64/lib/libQt5Core.so.5 (0x00007f...)
//   linux-vdso.so.1 => (0x00007ffe...)
//   /lib/x86_64-linux-gnu/libm.so.6 (0x00007f...)
//
// Нас интересует полный путь — второй токен после "=>" или первый если нет "=>"
// ─────────────────────────────────────────────────────────────────────────────

QStringList DeployThread::parseLdd(const QString &lddOutput) const
{
    QStringList result;

    static const QRegularExpression re(
        QStringLiteral("=>\\s+(/[^\\s]+\\.so[^\\s]*)"),
        QRegularExpression::MultilineOption);

    QRegularExpressionMatchIterator it = re.globalMatch(lddOutput);
    while (it.hasNext()) {
        const QString path = it.next().captured(1).trimmed();
        if (!path.isEmpty() && path != QStringLiteral("not") && QFile::exists(path))
            result << path;
    }

    return result;
}

// ─────────────────────────────────────────────────────────────────────────────
// qtModuleNames — определяем имена Qt модулей из путей .so файлов
//
// libQt5Core.so.5    → "Qt5Core"  → модуль "Core"
// libQt6Widgets.so.6 → "Qt6Widgets" → модуль "Widgets"
// ─────────────────────────────────────────────────────────────────────────────

QStringList DeployThread::qtModuleNames(const QSet<QString> &libs) const
{
    QStringList modules;

    static const QRegularExpression re(
        QStringLiteral("libQt(\\d+)(\\w+)\\.so"));

    for (const QString &libPath : libs) {
        const QString fileName = QFileInfo(libPath).fileName();
        auto m = re.match(fileName);
        if (m.hasMatch()) {
            const QString modName = m.captured(2); // "Core", "Gui", "Widgets"...
            if (!modules.contains(modName))
                modules << modName;
        }
    }

    modules.sort();
    return modules;
}

// ─────────────────────────────────────────────────────────────────────────────
// deployPlugins — копируем нужные плагины по списку модулей
//
// Правила соответствия модуль → подкаталог плагинов:
//   Gui         → platforms/, xcbglintegrations/, egldeviceintegrations/
//   Widgets     → styles/
//   Sql         → sqldrivers/
//   Network     → bearer/, tls/
//   PrintSupport → printsupport/
//   Multimedia  → mediaservice/, audio/
//   ImageFormats (всегда) → imageformats/
//   WebEngineCore → webengine/
// ─────────────────────────────────────────────────────────────────────────────

QStringList DeployThread::deployPlugins(const QStringList &moduleNames,
                                        const QString     &pluginsDir,
                                        const QString     &targetDir,
                                        QStringList       &log) const
{
    QStringList copied;

    // Формируем список подкаталогов плагинов для копирования
    QStringList pluginSubdirs;

    for (const QString &mod : moduleNames) {
        if (mod == QStringLiteral("Gui")) {
            pluginSubdirs << QStringLiteral("platforms")
                          << QStringLiteral("xcbglintegrations")
                          << QStringLiteral("egldeviceintegrations")
                          << QStringLiteral("platformthemes");
        }
        if (mod == QStringLiteral("Widgets")) {
            pluginSubdirs << QStringLiteral("styles");
        }
        if (mod == QStringLiteral("Sql")) {
            pluginSubdirs << QStringLiteral("sqldrivers");
        }
        if (mod == QStringLiteral("Network")) {
            pluginSubdirs << QStringLiteral("bearer")
                          << QStringLiteral("tls");
        }
        if (mod == QStringLiteral("PrintSupport")) {
            pluginSubdirs << QStringLiteral("printsupport");
        }
        if (mod == QStringLiteral("Multimedia")) {
            pluginSubdirs << QStringLiteral("mediaservice")
                          << QStringLiteral("audio");
        }
        if (mod == QStringLiteral("WebEngineCore") ||
            mod == QStringLiteral("WebEngineWidgets")) {
            pluginSubdirs << QStringLiteral("webengine");
        }
    }

    // imageformats копируем всегда если есть Gui
    if (moduleNames.contains(QStringLiteral("Gui")))
        pluginSubdirs << QStringLiteral("imageformats");

    // Удаляем дубликаты
    pluginSubdirs.removeDuplicates();

    for (const QString &subdir : pluginSubdirs) {
        const QString srcSubdir  = QDir(pluginsDir).filePath(subdir);
        const QString dstSubdir  = QDir(targetDir).filePath(subdir);

        QDir srcDir(srcSubdir);
        if (!srcDir.exists()) {
            log << QString("Plugin subdir not found, skipping: %1").arg(srcSubdir);
            continue;
        }

        QDir().mkpath(dstSubdir);

        // Копируем все .so файлы из подкаталога плагинов
        const QFileInfoList entries = srcDir.entryInfoList(
            QStringList() << QStringLiteral("*.so")
                          << QStringLiteral("*.so.*"),
            QDir::Files);

        for (const QFileInfo &fi : entries) {
            const QString dst = QDir(dstSubdir).filePath(fi.fileName());
            QString err;
            if (copyFile(fi.absoluteFilePath(), dst, err)) {
                copied << subdir + QStringLiteral("/") + fi.fileName();
                log << QString("Copied plugin: %1/%2").arg(subdir, fi.fileName());
            } else {
                log << QString("WARNING: cannot copy plugin %1/%2: %3")
                           .arg(subdir, fi.fileName(), err);
            }
        }
    }

    return copied;
}

// ─────────────────────────────────────────────────────────────────────────────
// copyFile — копирование с проверкой (не перезаписываем одинаковые файлы)
// ─────────────────────────────────────────────────────────────────────────────

bool DeployThread::copyFile(const QString &src,
                             const QString &dst,
                             QString       &err)
{
    QFileInfo srcInfo(src);
    QFileInfo dstInfo(dst);

    // Если файл уже есть и размер совпадает — пропускаем
    if (dstInfo.exists() && dstInfo.size() == srcInfo.size())
        return true;

    if (dstInfo.exists())
        QFile::remove(dst);

    if (!QFile::copy(src, dst)) {
        err = QString("QFile::copy(%1 -> %2) failed").arg(src, dst);
        return false;
    }

    // Устанавливаем права на исполнение для .so файлов
    QFile(dst).setPermissions(
        QFileDevice::ReadOwner  | QFileDevice::WriteOwner | QFileDevice::ExeOwner  |
        QFileDevice::ReadGroup  | QFileDevice::ExeGroup   |
        QFileDevice::ReadOther  | QFileDevice::ExeOther);

    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// DeployJob
// ─────────────────────────────────────────────────────────────────────────────

DeployJob::~DeployJob()
{
    if (m_thread && m_thread->isRunning())
        m_thread->wait(60000);
}

void DeployJob::start(const QJsonValue &id,
                      const QtKit     &kit,
                      const QString   &executablePath,
                      const QString   &targetDir,
                      QObject         *resultReceiver,
                      const char      *finishedSlot)
{
    m_thread = new DeployThread(this);

    m_thread->requestId       = id;
    m_thread->kit             = kit;
    m_thread->executablePath  = executablePath;
    m_thread->targetDir       = targetDir;

    connect(m_thread, SIGNAL(finished(QJsonValue,MCPToolResult)),
            resultReceiver, finishedSlot,
            Qt::DirectConnection);

    connect(m_thread, &QThread::finished,
            m_thread, &QObject::deleteLater);

    m_thread->start();
}
