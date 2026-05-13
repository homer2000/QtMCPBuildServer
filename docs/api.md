# API справочник QtMCPBuildServer

## Общие принципы

Все запросы и ответы следуют формату JSON-RPC 2.0. Сервер читает запросы из stdin и выдает ответы в stdout.

### Формат запроса

```json
{
  "jsonrpc": "2.0",
  "id": 1,
  "method": "name_method",
  "params": { ... }
}
```

### Формат ответа

```json
{
  "jsonrpc": "2.0",
  "id": 1,
  "result": { ... }
}
```

## Доступные инструменты

### build_project

Собирает Qt/C++ проект с помощью qmake/make.

**Параметры:**

| Поле | Тип | Обязательно | Описание |
|------|-----|-------------|----------|
| `projectFile` | string | ✅ | Путь к .pro файлу |
| `buildDir` | string | ✅ | Каталог для сборки |
| `kitId` | string | ✅ | ID Qt-kit'а из конфигурации |
| `clean` | boolean | — | Очистка перед сборкой |

**Пример запроса:**

```json
{
  "jsonrpc": "2.0",
  "id": 1,
  "method": "build_project",
  "params": {
    "projectFile": "/home/user/myapp/myapp.pro",
    "buildDir": "/home/user/myapp/build",
    "kitId": "qt6_gcc",
    "clean": true
  }
}
```

**Пример ответа:**

```json
{
  "jsonrpc": "2.0",
  "id": 1,
  "result": {
    "success": true,
    "executable": "/home/user/myapp/build/myapp",
    "warnings": [],
    "duration_seconds": 15.3
  }
}
```

---

### deploy_project

Разворачивает исполняемый файл со всеми необходимыми библиотеками Qt.

**Параметры:**

| Поле | Тип | Обязательно | Описание |
|------|-----|-------------|----------|
| `executable` | string | ✅ | Путь к исполняемому файлу |
| `targetDir` | string | ✅ | Целевой каталог |

**Пример запроса:**

```json
{
  "jsonrpc": "2.0",
  "id": 2,
  "method": "deploy_project",
  "params": {
    "executable": "/home/user/myapp/build/myapp",
    "targetDir": "/home/user/myapp-dist"
  }
}
```

**Пример ответа:**

```json
{
  "jsonrpc": "2.0",
  "id": 2,
  "result": {
    "success": true,
    "files_copied": [
      "myapp",
      "libQt6Core.so.6",
      "libQt6Gui.so.6",
      "platforms/libqcocoa.dylib"
    ]
  }
}
```

---

### list_builds

Возвращает список доступных конфигураций сборки (Qt-kit'ов).

**Параметры:** Пустой объект

**Пример запроса:**

```json
{
  "jsonrpc": "2.0",
  "id": 3,
  "method": "list_builds",
  "params": {}
}
```

**Пример ответа:**

```json
{
  "jsonrpc": "2.0",
  "id": 3,
  "result": {
    "kits": [
      {
        "kit_id": "qt6_gcc",
        "display_name": "Qt 6.7.2 GCC",
        "qt_version": "6.7.2",
        "available": true
      },
      {
        "kit_id": "qt515_gcc",
        "display_name": "Qt 5.15.2 GCC",
        "qt_version": "5.15.2",
        "available": false
      }
    ]
  }
}
```

---

### get_build_info

Возвращает информацию о конкретной сборке.

**Параметры:**

| Поле | Тип | Обязательно | Описание |
|------|-----|-------------|----------|
| `buildId` | string | ✅ | ID сборки (kit_id) |

**Пример запроса:**

```json
{
  "jsonrpc": "2.0",
  "id": 4,
  "method": "get_build_info",
  "params": {
    "buildId": "qt6_gcc"
  }
}
```

---

### list_tools

Возвращает список доступных инструментов сервера.

**Параметры:** Пустой объект

**Пример запроса:**

```json
{
  "jsonrpc": "2.0",
  "id": 5,
  "method": "list_tools",
  "params": {}
}
```

**Пример ответа:**

```json
{
  "jsonrpc": "2.0",
  "id": 5,
  "result": {
    "tools": [
      {
        "name": "build_project",
        "description": "Build a Qt/C++ project"
      },
      {
        "name": "deploy_project",
        "description": "Deploy an executable with Qt libraries"
      }
    ]
  }
}
```

---

### scan_qt_kits

Сканирует каталог Qt и добавляет обнаруженные kit'и в конфигурацию.

**Параметры:**

| Поле | Тип | Обязательно | Описание |
|------|-----|-------------|----------|
| `path` | string | — | Путь для сканирования (по умолчанию QT_PATH) |

**Пример запроса:**

```json
{
  "jsonrpc": "2.0",
  "id": 1,
  "method": "scan_qt_kits",
  "params": {
    "path": "/opt/Qt"
  }
}
```

**Пример ответа:**

```json
{
  "jsonrpc": "2.0",
  "id": 1,
  "result": {
    "success": true,
    "kits_found": 2,
    "kits": [
      {"kit_id": "qt6_gcc", "qmake": "/opt/Qt/6.7.2/gcc_64/bin/qmake"}
    ]
  }
}
```

---

### clean_build_dir

Очищает каталог сборки проекта.

**Параметры:**

| Поле | Тип | Обязательно | Описание |
|------|-----|-------------|----------|
| `buildDir` | string | ✅ | Путь к каталогу сборки |

**Пример запроса:**

```json
{
  "jsonrpc": "2.0",
  "id": 1,
  "method": "clean_build_dir",
  "params": {
    "buildDir": "/home/user/myapp/build"
  }
}
```

**Пример ответа:**

```json
{
  "jsonrpc": "2.0",
  "id": 1,
  "result": {
    "success": true,
    "cleaned": true
  }
}
```

---

### get_file_content

Читает содержимое файла (используется для конфигов, скриптов и т.д.).

**Параметры:**

| Поле | Тип | Обязательно | Описание |
|------|-----|-------------|----------|
| `path` | string | ✅ | Путь к файлу |

**Пример запроса:**

```json
{
  "jsonrpc": "2.0",
  "id": 1,
  "method": "get_file_content",
  "params": {
    "path": "/home/user/myapp/myapp.pro"
  }
}
```

**Пример ответа:**

```json
{
  "jsonrpc": "2.0",
  "id": 1,
  "result": {
    "success": true,
    "content": "QT += core\nTARGET = myapp\n...",
    "size": 1024
  }
}
```

---

## Обработка ошибок

Формат ошибки:

```json
{
  "jsonrpc": "2.0",
  "id": 1,
  "error": {
    "code": -32000,
    "message": "Build failed: compilation error"
  }
}
```

### Коды ошибок

| Код | Описание |
|-----|----------|
| -32000 | Ошибка выполнения (build failed, file not found и т.д.) |
| -32001 | Конфигурация не найдена |
| -32002 | Неверные параметры |
| -32601 | Метод не найден |