# QtMCPBuildServer

MCP-сервер на C++/Qt для сборки Qt/C++ проектов.
Реализован на базе класса `QMCPServer` (JSON-RPC 2.0 через stdin/stdout).

**Документация:** [docs/](docs/README.md) (на русском языке)

---

## Возможности

- Собрка Qt/C++ проектов с помощью qmake/make
- Развертывание исполняемых файлов с зависимостями Qt
- Управление процессами сборки в отдельных потоках
- Интеграция с Claude Code через MCP протокол

---

## Структура проекта

```
QtMCPBuildServer/
├── QtMCPBuildServer.pro        # qmake project file
├── include/
│   ├── QMCPServer.h            # базовый класс (не изменять)
│   ├── ServerConfig.h          # структуры конфигурации
│   ├── BuildMCPServer.h        # основной класс сервера
│   └── BuildToolHandler.h      # воркер сборки (QThread)
├── src/
│   ├── main.cpp
│   ├── QMCPServer.cpp          # базовый класс (не изменять)
│   ├── ServerConfig.cpp        # загрузка JSON-конфига
│   ├── BuildMCPServer.cpp      # реализация инструментов
│   └── BuildToolHandler.cpp    # сборка в отдельном потоке
└── config/
    └── QtMCPBuildServer.json   # файл настроек (пример)
```

---

## Сборка сервера

```bash
qmake QtMCPBuildServer.pro
make
```

---

## Конфигурационный файл

Файл `QtMCPBuildServer.json` должен лежать рядом с бинарём.
Путь можно переопределить флагом `--config`.

### Формат

```json
{
  "server_version": "1.0.0",
  "kits": [
    {
      "kit_id":        "qt6_gcc_linux_x64",
      "qt_version":    "6.6.3",
      "architecture":  "x86_64",
      "display_name":  "Qt 6.6.3 (GCC Linux x86_64)",
      "qmake":         "/opt/Qt/6.6.3/gcc_64/bin/qmake",
      "make":          "/usr/bin/make",
      "compiler":      "/usr/bin/g++",
      "compiler_name": "GCC"
    }
  ]
}
```

| Поле            | Обязательно | Описание                                 |
|-----------------|-------------|------------------------------------------|
| `kit_id`        | ✅           | Уникальный ID (используется в имени инструмента) |
| `qt_version`    | —           | Версия Qt, напр. `"5.15.2"`             |
| `architecture`  | —           | Архитектура: `x86_64`, `i686`, `arm64`  |
| `display_name`  | —           | Читаемое название для инструмента       |
| `qmake`         | ✅           | Полный путь к `qmake`/`qmake.exe`       |
| `make`          | ✅           | Полный путь к `make`/`mingw32-make.exe` |
| `compiler`      | —           | Полный путь к компилятору (`g++`, `clang++`) |
| `compiler_name` | —           | Короткое имя: `GCC`, `MinGW`, `Clang`  |

---

## MCP-инструменты

### 1. `get_server_version`
Возвращает версию MCP-сервера из поля `server_version` в конфиге.

**Параметры:** нет

**Ответ:**
```
Qt Build MCP Server version: 1.0.0
```

---

### 2. `get_supported_qt_kits`
Возвращает JSON со списком всех комплектов из конфига.

**Параметры:** нет

**Ответ (JSON):**
```json
{
  "kits_count": 2,
  "kits": [
    {
      "kit_id":        "qt6_gcc_linux_x64",
      "qt_version":    "6.6.3",
      "architecture":  "x86_64",
      "display_name":  "Qt 6.6.3 (GCC Linux x86_64)",
      "compiler_name": "GCC",
      "qmake":         "/opt/Qt/6.6.3/gcc_64/bin/qmake",
      "make":          "/usr/bin/make",
      "compiler":      "/usr/bin/g++",
      "build_tool":    "build_qt6_gcc_linux_x64"
    }
  ]
}
```

---

### 3. `build_<kit_id>`
Генерируется автоматически для каждого комплекта.
Например, при `kit_id = "qt6_gcc_linux_x64"` инструмент называется `build_qt6_gcc_linux_x64`.

**Параметры:**

| Параметр      | Тип       | Обязательный | Описание                                                   |
|---------------|-----------|--------------|------------------------------------------------------------|
| `project_dir` | `string`  | ✅            | Абсолютный путь к каталогу с `.pro`-файлом                |
| `clean_build` | `boolean` | —            | Если `true` — очистить `build/` перед сборкой (default: `false`) |

**Алгоритм сборки:**
1. Проверка существования `project_dir`
2. Создание `<project_dir>/build/` если не существует
3. Если `clean_build=true` — рекурсивная очистка `build/`
4. `qmake <project_dir>` в каталоге `build/`
5. `make` в каталоге `build/`

**Ответ при успехе:**
```
Build succeeded.

Executable: /home/user/myproject/build/myapp

Warnings (2):
  /home/user/myproject/main.cpp:42: warning: unused variable 'x'
  /home/user/myproject/widget.cpp:18: warning: implicit conversion
```

**Ответ при ошибке:**
```
=== qmake OK ===

=== make FAILED (exit code 2) ===

g++ -c -pipe -O2 ... main.cpp
main.cpp:10:10: fatal error: missingheader.h: No such file or directory
...
make: *** [Makefile:123: main.o] Error 1
```

---

## Запуск

```bash
# Конфиг рядом с бинарём (по умолчанию)
./QtMCPBuildServer

# Явно указать конфиг
./QtMCPBuildServer --config /etc/qt-build-server/config.json

# С отладочным выводом в stderr
./QtMCPBuildServer --debug
```

---

## Подключение к Claude Desktop

В файл `claude_desktop_config.json`:

```json
{
  "mcpServers": {
    "qt-build": {
      "command": "/path/to/QtMCPBuildServer",
      "args": ["--config", "/path/to/QtMCPBuildServer.json"]
    }
  }
}
```

---

## Логирование трафика

При `kEnableMCPTrafficLog = true` (в `QMCPServer.h`) весь JSON-RPC трафик
пишется в `<папка бинаря>/mcp_traffic.log`.

---

## Потокобезопасность

Сборка выполняется в `BuildJob` → `QThread` + `BuildWorker`.
Каждый вызов `build_*` запускает отдельный поток.
Параллельные сборки разными комплектами поддерживаются одновременно.
Ответ отправляется через `sendToolResult()`, защищённый мьютексом.
