# Примеры использования QtMCPBuildServer

## Базовое использование через Claude Code

### Сборка проекта

```
# В вашем Claude Code запросе:
build_project для проекта "MyWidget.pro" с использованием kit_id "qt6_gcc"
```

Сервер выполнит:
1. `qmake MyWidget.pro`
2. `make -j4`
3. Вернет путь к исполняемому файлу

### Развертывание приложения

```
deploy_project для исполняемого файла "./build/myapp" в каталог "./dist"
```

Сервер скопирует приложение и все необходимые библиотеки Qt.

## Примеры JSON-RPC запросов

### Сборка с очисткой

```bash
echo '{
  "jsonrpc": "2.0",
  "id": 1,
  "method": "build_project",
  "params": {
    "projectFile": "MyProject.pro",
    "buildDir": "build",
    "kitId": "qt6_gcc",
    "clean": true
  }
}' | ./QtMCPBuildServer
```

### Получение списка доступных kit'ов

```bash
echo '{
  "jsonrpc": "2.0",
  "id": 1,
  "method": "list_builds",
  "params": {}
}' | ./QtMCPBuildServer
```

## Интеграция с Claude Code

### Настройка в Claude Code

1. Откройте настройки Claude Code
2. Перейдите в раздел "Developer" → "MCP Servers"
3. Добавьте сервер:

```json
{
  "name": "qt-build",
  "command": "/opt/qt-mcp/QtMCPBuildServer",
  "args": [],
  "env": {
    "QT_QPA_PLATFORM": "offscreen",
    "QT_LOGGING_RULES": "*.debug=false"
  },
  "enabled": true
}
```

### Пример диалога

**Пользователь:** Собери проект WidgetApp.pro

**Claude:** ✓ Собираю проект WidgetApp.pro с помощью Qt 6.7.2 (GCC)...

```json
{
  "success": true,
  "executable": "./build/WidgetApp",
  "duration_seconds": 23.5
}
```

**Пользователь:** Теперь разверни приложение

**Claude:** ✓ Разворачиваю приложение в каталог `./dist`...

```json
{
  "success": true,
  "files_deployed": 42
}
```

## Примеры для CI/CD

### GitHub Actions

```yaml
name: Qt Build
on: [push]
jobs:
  build:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v3
      - name: Setup Qt
        uses: jurplel/install-qt-action@v3
        with:
          version: '6.6.3'
      - name: Build with MCP
        run: |
          qmake MyProject.pro
          make -j$(nproc)
```

### GitLab CI

```yaml
build:
  image: qt:6.6-gcc
  script:
    - qmake MyProject.pro
    - make -j$(nproc)
  artifacts:
    paths:
      - build/
```

## Работа с конфигурациями

### Создание конфигурации под конкретный проект

```json
{
  "server_version": "1.0.0",
  "kits": [
    {
      "kit_id": "myproject-qt6",
      "display_name": "MyProject Qt6",
      "qt_version": "6.7.2",
      "qmake": "/opt/Qt/6.7.2/gcc_64/bin/qmake",
      "make": "make",
      "compiler": "g++",
      "compiler_name": "GCC"
    }
  ]
}
```

### Переключение между версиями Qt

```bash
# Использование Qt 5.15
echo '{"method":"build_project","params":{"kitId":"qt515_gcc"}}' | ./QtMCPBuildServer

# Использование Qt 6.7
echo '{"method":"build_project","params":{"kitId":"qt6_gcc"}}' | ./QtMCPBuildServer
```

## Автоматическая сборка

### Скрипт для массовой сборки

```bash
#!/bin/bash
# build-all.sh

PROJECTS=("WidgetApp" "CoreLib" "GuiModule")
KIT="qt6_gcc"

for project in "${PROJECTS[@]}"; do
    echo "Building $project..."
    echo "{\"method\":\"build_project\",\"params\":{\"projectFile\":\"$project/$project.pro\",\"kitId\":\"$KIT\"}}" \
      | ./QtMCPBuildServer
done
```

## Устранение неполадок

### Проверка доступности kit'а

```bash
# Получить список доступных kit'ов
echo '{"method":"list_builds"}' | ./QtMCPBuildServer | grep kit_id
```

### Включение debug-режима

```bash
# Запуск с debug-выводом
./QtMCPBuildServer --debug
```

### Проверка конфигурации

```bash
# Валидация JSON конфигурации
python3 -c "import json; json.load(open('QtMCPBuildServer.json'))"
```

## Параметры командной строки

```bash
# Справка
./QtMCPBuildServer --help

# Версия
./QtMCPBuildServer --version

# Debug режим
./QtMCPBuildServer --debug

# Указание конфигурационного файла
./QtMCPBuildServer --config /path/to/config.json
```