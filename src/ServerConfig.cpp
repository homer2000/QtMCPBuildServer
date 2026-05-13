#include "ServerConfig.h"

#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonValue>

// ═════════════════════════════════════════════════════════════════════════════
// Загрузка конфига из JSON-файла
// ═════════════════════════════════════════════════════════════════════════════

bool ServerConfig::loadFromFile(const QString &filePath, QString &outError)
{
    configFilePath = filePath;

    QFile f(filePath);

    // Если файл не существует — создаём пустой конфиг, это не ошибка
    if (!f.exists()) {
        serverVersion = QStringLiteral("1.0.0");
        kits.clear();
        return true;
    }

    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        outError = QStringLiteral("Cannot open config file: ") + filePath
                   + QStringLiteral(" — ") + f.errorString();
        return false;
    }

    QJsonParseError parseErr;
    QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &parseErr);
    f.close();

    if (parseErr.error != QJsonParseError::NoError) {
        outError = QStringLiteral("JSON parse error in config: ")
                   + parseErr.errorString();
        return false;
    }

    if (!doc.isObject()) {
        outError = QStringLiteral("Config root must be a JSON object");
        return false;
    }

    QJsonObject root = doc.object();

    serverVersion = root.value(QStringLiteral("server_version"))
                        .toString(QStringLiteral("1.0.0"));

    kits.clear();
    QJsonArray arr = root.value(QStringLiteral("kits")).toArray();

    for (int i = 0; i < arr.size(); ++i) {
        if (!arr[i].isObject()) continue;
        QJsonObject o = arr[i].toObject();

        QtKit kit;
        kit.kitId        = o.value(QStringLiteral("kit_id")).toString();
        kit.qtVersion    = o.value(QStringLiteral("qt_version")).toString();
        kit.architecture = o.value(QStringLiteral("architecture")).toString();
        kit.displayName  = o.value(QStringLiteral("display_name")).toString();
        kit.qmakePath    = o.value(QStringLiteral("qmake")).toString();
        kit.makePath     = o.value(QStringLiteral("make")).toString();
        kit.compilerPath = o.value(QStringLiteral("compiler")).toString();
        kit.compilerName = o.value(QStringLiteral("compiler_name")).toString();

        if (kit.kitId.isEmpty()) {
            outError = QString("Kit #%1 missing 'kit_id'").arg(i);
            return false;
        }
        if (kit.qmakePath.isEmpty()) {
            outError = QString("Kit '%1' missing 'qmake' path").arg(kit.kitId);
            return false;
        }

        kits.append(kit);
    }

    return true;
}

// ═════════════════════════════════════════════════════════════════════════════
// Сохранение конфига в JSON-файл
// ═════════════════════════════════════════════════════════════════════════════

QJsonObject ServerConfig::kitToJson(const QtKit &kit)
{
    QJsonObject o;
    o.insert(QStringLiteral("kit_id"),        kit.kitId);
    o.insert(QStringLiteral("qt_version"),    kit.qtVersion);
    o.insert(QStringLiteral("architecture"),  kit.architecture);
    o.insert(QStringLiteral("display_name"),  kit.displayName);
    o.insert(QStringLiteral("qmake"),         kit.qmakePath);
    o.insert(QStringLiteral("make"),          kit.makePath);
    o.insert(QStringLiteral("compiler"),      kit.compilerPath);
    o.insert(QStringLiteral("compiler_name"), kit.compilerName);
    return o;
}

bool ServerConfig::saveToFile(QString &outError) const
{
    if (configFilePath.isEmpty()) {
        outError = QStringLiteral("Config file path is not set");
        return false;
    }

    QJsonArray kitsArr;
    for (const QtKit &k : kits)
        kitsArr.append(kitToJson(k));

    QJsonObject root;
    root.insert(QStringLiteral("server_version"), serverVersion);
    root.insert(QStringLiteral("kits"),           kitsArr);

    QJsonDocument doc(root);

    // Пишем во временный файл, затем атомарно переименовываем
    const QString tmpPath = configFilePath + QStringLiteral(".tmp");
    QFile f(tmpPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        outError = QStringLiteral("Cannot write config file: ") + tmpPath
                   + QStringLiteral(" — ") + f.errorString();
        return false;
    }

    f.write(doc.toJson(QJsonDocument::Indented));
    f.close();

    // Удаляем старый файл если есть, переименовываем новый
    if (QFile::exists(configFilePath))
        QFile::remove(configFilePath);

    if (!QFile::rename(tmpPath, configFilePath)) {
        outError = QStringLiteral("Cannot rename temp config to: ") + configFilePath;
        return false;
    }

    return true;
}

// ═════════════════════════════════════════════════════════════════════════════
// Сканирование каталога Qt и добавление новых китов
//
// Ожидаемая структура каталога (стандартная установка Qt Maintenance Tool):
//
//   <rootPath>/
//     5.15.2/
//       gcc_64/          ← Linux x86_64
//         bin/qmake
//       mingw81_32/      ← Windows MinGW 32-bit
//         bin/qmake.exe
//       mingw81_64/      ← Windows MinGW 64-bit
//         bin/qmake.exe
//       msvc2019_64/     ← Windows MSVC 64-bit
//         bin/qmake.exe
//       clang_64/        ← macOS
//         bin/qmake
//     6.7.2/
//       gcc_64/
//         bin/qmake
//       ...
//     Tools/
//       mingw810_32/     ← компилятор MinGW (ищем рядом)
//       ...
// ═════════════════════════════════════════════════════════════════════════════

ScanResult ServerConfig::scanAndAdd(const QString &rootPath, QString &outError)
{
    ScanResult result;

    QDir root(rootPath);
    if (!root.exists()) {
        outError = QStringLiteral("Qt root directory does not exist: ") + rootPath;
        return result;
    }

    // Перебираем подкаталоги первого уровня — ищем версии Qt (напр. "5.15.2", "6.7.2")
    // Признак версии: имя соответствует N.N или N.N.N
    static const QRegularExpression reVersion(
        QStringLiteral("^\\d+\\.\\d+(\\.\\d+)*$"));

    const QFileInfoList topEntries = root.entryInfoList(
        QDir::Dirs | QDir::NoDotAndDotDot);

    for (const QFileInfo &versionEntry : topEntries) {
        if (!reVersion.match(versionEntry.fileName()).hasMatch())
            continue; // не версионный каталог (Tools, Docs, Examples, ...)

        const QString qtVersion   = versionEntry.fileName();
        const QString versionPath = versionEntry.absoluteFilePath();
        QDir versionDir(versionPath);

        // Перебираем подкаталоги версии — тулчейны (gcc_64, mingw81_32, ...)
        const QFileInfoList toolchainEntries = versionDir.entryInfoList(
            QDir::Dirs | QDir::NoDotAndDotDot);

        for (const QFileInfo &tcEntry : toolchainEntries) {
            const QString tcPath = tcEntry.absoluteFilePath();

            QtKit kit;
            QString kitError;

            if (!tryBuildKit(versionPath, tcPath, kit, kitError)) {
                // qmake не найден — не Qt-тулчейн или неполная установка
                if (!kitError.isEmpty())
                    result.errors << kitError;
                continue;
            }

            // Генерируем kit_id из точной версии Qt (полученной через qmake -query)
            // а не из имени каталога — они могут отличаться
            kit.kitId = makeKitId(kit.qtVersion, tcEntry.fileName());

            if (findKit(kit.kitId)) {
                result.skipped.append(kit);
                continue;
            }

            // Новый кит — добавляем
            kits.append(kit);
            result.added.append(kit);
        }
    }

    // Сохраняем если что-то добавили
    if (!result.added.isEmpty()) {
        QString saveErr;
        if (!saveToFile(saveErr))
            result.errors << QStringLiteral("Failed to save config: ") + saveErr;
    }

    return result;
}

// ─────────────────────────────────────────────────────────────────────────────
// tryBuildKit — попытка построить QtKit из каталога тулчейна
// ─────────────────────────────────────────────────────────────────────────────

bool ServerConfig::tryBuildKit(const QString &versionPath,
                               const QString &toolchainPath,
                               QtKit         &outKit,
                               QString       &outError)
{
    QDir tcDir(toolchainPath);
    const QString tcName = tcDir.dirName();
    const QString qtVersion = QDir(versionPath).dirName();

    // Ищем qmake
#ifdef Q_OS_WIN
    const QString qmakeName = QStringLiteral("qmake.exe");
#else
    const QString qmakeName = QStringLiteral("qmake");
#endif

    const QString qmakePath = tcDir.filePath(
        QStringLiteral("bin/") + qmakeName);

    if (!QFile::exists(qmakePath))
        return false; // не Qt-тулчейн

    // ── Фильтр: только Desktop-тулчейны ──────────────────────────────────────
    //
    // Пропускаем все не-desktop таргеты. Признаки определяются по имени
    // каталога тулчейна (нижний регистр):
    //
    //   android*          — Android NDK (arm, arm64, x86, x86_64)
    //   wasm*             — WebAssembly (Emscripten)
    //   ios*              — iOS (только macOS-хост)
    //   iphonesimulator*  — iOS Simulator
    //   tvos*             — tvOS
    //   watchos*          — watchOS
    //   qnx*              — QNX RTOS
    //   integrity*        — INTEGRITY RTOS
    //   vxworks*          — VxWorks RTOS
    //   boot2qt*          — Boot2Qt embedded
    //
    // Desktop-тулчейны: gcc_64, gcc_arm64 (macOS), mingw*,
    //                   msvc*, clang_64, clang_arm64
    const QString tc = tcName.toLower();

    static const QStringList kNonDesktopPrefixes = {
        QStringLiteral("android"),
        QStringLiteral("wasm"),
        QStringLiteral("ios"),
        QStringLiteral("iphonesimulator"),
        QStringLiteral("tvos"),
        QStringLiteral("watchos"),
        QStringLiteral("qnx"),
        QStringLiteral("integrity"),
        QStringLiteral("vxworks"),
        QStringLiteral("boot2qt"),
    };

    for (const QString &prefix : kNonDesktopPrefixes) {
        if (tc.startsWith(prefix)) {
            // Молча пропускаем — не-desktop, это нормально
            return false;
        }
    }

    // Определяем архитектуру и тип компилятора из имени тулчейна
    // Desktop-примеры: gcc_64, mingw81_32, mingw81_64, msvc2019_64, clang_64
    QString arch;
    QString compilerName;

    if (tc.contains(QStringLiteral("mingw"))) {
        compilerName = QStringLiteral("MinGW");
        arch = tc.contains(QStringLiteral("64")) ? QStringLiteral("x86_64")
                                                  : QStringLiteral("i686");
    } else if (tc.contains(QStringLiteral("msvc"))) {
        compilerName = QStringLiteral("MSVC");
        arch = tc.contains(QStringLiteral("64")) ? QStringLiteral("x86_64")
                                                  : QStringLiteral("i686");
    } else if (tc.contains(QStringLiteral("gcc"))) {
        compilerName = QStringLiteral("GCC");
        // gcc_arm64 — нативная сборка на Apple Silicon (desktop macOS)
        if      (tc.contains(QStringLiteral("arm64"))) arch = QStringLiteral("arm64");
        else if (tc.contains(QStringLiteral("64")))    arch = QStringLiteral("x86_64");
        else                                            arch = QStringLiteral("i686");
    } else if (tc.contains(QStringLiteral("clang"))) {
        compilerName = QStringLiteral("Clang");
        if      (tc.contains(QStringLiteral("arm64"))) arch = QStringLiteral("arm64");
        else if (tc.contains(QStringLiteral("64")))    arch = QStringLiteral("x86_64");
        else                                            arch = QStringLiteral("i686");
    } else {
        // Неизвестный тулчейн, но qmake есть — добавляем с пометкой
        compilerName = tcName;
        arch = QStringLiteral("unknown");
    }

    // Путь к компилятору
    const QString compilerPath = findCompiler(toolchainPath);

    // Путь к make
    const QString makePath = findMake(toolchainPath,
                                      QDir(versionPath).absolutePath()
                                      + QStringLiteral("/../")); // <rootPath>

    // Получаем точную версию Qt через qmake -query QT_VERSION
    QString exactVersion = qtVersion;
    {
        QProcess qmakeQuery;
        qmakeQuery.start(qmakePath, QStringList() << QStringLiteral("-query")
                                                   << QStringLiteral("QT_VERSION"));
        if (qmakeQuery.waitForFinished(5000)) {
            const QString v = QString::fromLocal8Bit(
                qmakeQuery.readAllStandardOutput()).trimmed();
            if (!v.isEmpty())
                exactVersion = v;
        }
    }

    outKit.qtVersion    = exactVersion;
    outKit.architecture = arch;
    outKit.compilerName = compilerName;
    outKit.compilerPath = compilerPath;
    outKit.qmakePath    = qmakePath;
    outKit.makePath     = makePath;
    outKit.displayName  = QString("Qt %1 (%2 %3)")
                              .arg(exactVersion, compilerName, arch);

    (void)outError; // нет ошибки — qmake найден
    return true;
}

// ─────────────────────────────────────────────────────────────────────────────
// findMake — поиск make/mingw32-make
// ─────────────────────────────────────────────────────────────────────────────

QString ServerConfig::findMake(const QString &toolchainPath,
                               const QString &qtRootDir)
{
    // 1. Для MinGW — ищем mingw32-make в <toolchain>/bin/
    const QString mingwMake = QDir(toolchainPath).filePath(
        QStringLiteral("bin/mingw32-make.exe"));
    if (QFile::exists(mingwMake))
        return mingwMake;

    // 2. Для MinGW — ищем в соседних Tools/mingw*/bin/ рядом с rootDir
    {
        QDir toolsDir(QDir(qtRootDir).filePath(QStringLiteral("Tools")));
        if (toolsDir.exists()) {
            const QFileInfoList entries = toolsDir.entryInfoList(
                QDir::Dirs | QDir::NoDotAndDotDot);
            for (const QFileInfo &fi : entries) {
                if (fi.fileName().toLower().startsWith(QStringLiteral("mingw"))) {
                    const QString candidate = fi.absoluteFilePath()
                        + QStringLiteral("/bin/mingw32-make.exe");
                    if (QFile::exists(candidate))
                        return candidate;
                }
            }
        }
    }

    // 3. Системный make (Linux/macOS)
    const QStringList systemMakePaths = {
        QStringLiteral("/usr/bin/make"),
        QStringLiteral("/usr/local/bin/make"),
        QStringLiteral("/opt/homebrew/bin/make"),
    };
    for (const QString &p : systemMakePaths) {
        if (QFile::exists(p))
            return p;
    }

    // 4. Не нашли — вернём пустую строку, пусть пользователь заполнит вручную
    return QString();
}

// ─────────────────────────────────────────────────────────────────────────────
// findCompiler — поиск g++/clang++/cl.exe
// ─────────────────────────────────────────────────────────────────────────────

QString ServerConfig::findCompiler(const QString &toolchainPath)
{
    // Ищем g++ внутри тулчейна (характерно для Qt в комплекте MinGW)
    const QStringList candidates = {
        toolchainPath + QStringLiteral("/bin/g++.exe"),
        toolchainPath + QStringLiteral("/bin/g++"),
        toolchainPath + QStringLiteral("/bin/clang++.exe"),
        toolchainPath + QStringLiteral("/bin/clang++"),
    };
    for (const QString &c : candidates) {
        if (QFile::exists(c))
            return c;
    }

    // Системные компиляторы (Linux/macOS)
    const QStringList systemCompilers = {
        QStringLiteral("/usr/bin/g++"),
        QStringLiteral("/usr/local/bin/g++"),
        QStringLiteral("/usr/bin/clang++"),
        QStringLiteral("/opt/homebrew/bin/g++"),
    };
    for (const QString &c : systemCompilers) {
        if (QFile::exists(c))
            return c;
    }

    return QString();
}

// ─────────────────────────────────────────────────────────────────────────────
// makeKitId — генерация уникального kit_id
//
// Полная версия Qt используется чтобы различать комплекты одного major:
//   "5.15.2" + "gcc_64"     → "qt5_15_2_gcc_64"
//   "6.5.1"  + "gcc_64"     → "qt6_5_1_gcc_64"
//   "6.7.2"  + "gcc_64"     → "qt6_7_2_gcc_64"
//   "6.7.2"  + "mingw81_64" → "qt6_7_2_mingw81_64"
// ─────────────────────────────────────────────────────────────────────────────

QString ServerConfig::makeKitId(const QString &qtVersion,
                                const QString &toolchainName) const
{
    // Полная версия Qt, точки → подчёркивания: "6.7.2" → "6_7_2"
    QString versionNorm = qtVersion;
    versionNorm.replace(QLatin1Char('.'), QLatin1Char('_'));

    // Нормализуем имя тулчейна: оставляем только [a-z0-9_]
    QString tcNorm = toolchainName.toLower();
    static const QRegularExpression reNonAlnum(QStringLiteral("[^a-z0-9_]"));
    tcNorm.replace(reNonAlnum, QStringLiteral("_"));

    const QString base = QStringLiteral("qt") + versionNorm
                         + QStringLiteral("_") + tcNorm;

    // Проверяем уникальность, при необходимости добавляем суффикс
    if (!findKit(base))
        return base;

    for (int i = 2; i < 100; ++i) {
        const QString candidate = base + QStringLiteral("_") + QString::number(i);
        if (!findKit(candidate))
            return candidate;
    }

    return base + QStringLiteral("_x"); // крайний случай
}

// ─────────────────────────────────────────────────────────────────────────────
// findKit
// ─────────────────────────────────────────────────────────────────────────────

const QtKit *ServerConfig::findKit(const QString &kitId) const
{
    for (const QtKit &k : kits) {
        if (k.kitId == kitId)
            return &k;
    }
    return nullptr;
}
