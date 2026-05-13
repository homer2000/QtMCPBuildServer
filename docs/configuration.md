# Конфигурация QtMCPBuildServer

## Настройка MCP-сервера

### Подключение к Claude Code

Добавьте конфигурацию в файл настроек MCP-клиента (обычно `~/.config/claude/settings.json` или через UI Claude Code):

```json
{
  "mcpServers": {
    "qt-build": {
      "command": "/opt/qt-mcp/QtMCPBuildServer",
      "args": ["--config", "/opt/qt-mcp/QtMCPBuildServer.json"],
      "env": {
        "QT_QPA_PLATFORM": "offscreen",
        "QT_LOGGING_RULES": "*.debug=false"
      }
    }
  }
}
```

## Параметры командной строки

Сервер поддерживает следующие аргументы:

| Аргумент | Описание | По умолчанию |
|----------|----------|--------------|
| `--config`, `-c` | Путь к конфигурационному файлу | `<binary_dir>/QtMCPBuildServer.json` |
| `--debug`, `-d` | Включение debug-вывода в stderr | `false` |

## Конфигурационный файл QtMCPBuildServer.json

Файл конфигурации должен находиться рядом с исполняемым файлом или указываться через `--config`.

### Структура файла

```json
{
  "server_version": "1.0.0",
  "kits": [
    {
      "kit_id": "qt6_gcc_linux_x64",
      "qt_version": "6.6.3",
      "architecture": "x86_64",
      "display_name": "Qt 6.6.3 (GCC Linux x86_64)",
      "qmake": "/opt/Qt/6.6.3/gcc_64/bin/qmake",
      "make": "/usr/bin/make",
      "compiler": "/usr/bin/g++",
      "compiler_name": "GCC"
    },
    {
      "kit_id": "qt515_gcc_linux_x64",
      "qt_version": "5.15.2",
      "architecture": "x86_64",
      "display_name": "Qt 5.15.2 (GCC Linux x86_64)",
      "qmake": "/opt/Qt/5.15.2/gcc_64/bin/qmake",
      "make": "/usr/bin/make",
      "compiler": "/usr/bin/g++",
      "compiler_name": "GCC"
    }
  ]
}
```

### Описание полей

#### Обязательные поля

| Поле | Тип | Описание |
|------|-----|----------|
| `server_version` | string | Версия сервера |
| `kits` | array | Список доступных Qt-kit'ов |

#### Поля kit'а

| Поле | Обязательно | Описание |
|------|-------------|----------|
| `kit_id` | ✅ | Уникальный ID (используется в имени инструмента) |
| `display_name` | ✅ | Отображаемое имя |
| `qmake` | ✅ | Путь к исполняемому qmake |
| `make` | ✅ | Путь к утилите make |
| `qt_version` | — | Версия Qt (например, `"6.6.3"`) |
| `architecture` | — | Архитектура (например, `"x86_64"`) |
| `compiler` | — | Путь к компилятору |
| `compiler_name` | — | Название компилятора |

## Аргументы сборки (дополнительно)

Для расширенной конфигурации можно использовать JSON с параметрами сборки:

```json
{
  "build_defaults": {
    "buildDir": "./build",
    "parallel_jobs": 4,
    "clean_before_build": false,
    "verbose_make": false
  }
}
```

## Проверка конфигурации

```bash
# Запустите сервер с флагом --verbose и передайте тестовое сообщение
echo '{"jsonrpc":"2.0","id":1,"method":"list_tools","params":{}}' | ./QtMCPBuildServer --verbose
```

## Примеры конфигураций для разных платформ

### Linux (GCC)

```json
{
  "server_version": "1.0.0",
  "kits": [
    {
      "kit_id": "qt6_gcc",
      "qt_version": "6.7.2",
      "architecture": "x86_64",
      "display_name": "Qt 6.7.2 GCC",
      "qmake": "/opt/Qt/6.7.2/gcc_64/bin/qmake",
      "make": "/usr/bin/make",
      "compiler": "/usr/bin/g++",
      "compiler_name": "GCC"
    }
  ]
}
```

### Windows (MSVC)

```json
{
  "server_version": "1.0.0",
  "kits": [
    {
      "kit_id": "qt6_msvc2022",
      "qt_version": "6.7.2",
      "architecture": "x86_64",
      "display_name": "Qt 6.7.2 MSVC2022",
      "qmake": "C:/Qt/6.7.2/msvc2022/bin/qmake.exe",
      "make": "nmake",
      "compiler": "cl.exe",
      "compiler_name": "MSVC"
    }
  ]
}
```

### macOS (Clang)

```json
{
  "server_version": "1.0.0",
  "kits": [
    {
      "kit_id": "qt6_macos",
      "qt_version": "6.7.2",
      "architecture": "arm64",
      "display_name": "Qt 6.7.2 macOS ARM64",
      "qmake": "/opt/Qt/6.7.2/macos_arm64/bin/qmake",
      "make": "/usr/bin/make",
      "compiler": "/usr/bin/clang++",
      "compiler_name": "Clang"
    }
  ]
}
```