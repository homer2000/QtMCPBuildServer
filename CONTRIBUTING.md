# Contributing / Внесение изменений

## Development Setup / Настройка разработки

```bash
# Сборка проекта
qmake QtMCPBuildServer.pro
make -j$(nproc)
```

## Code Style / Стиль кода

- C++17
- Qt conventions
- Использование общего фреймворка QMCPServer

## Pull Request / Запрос на слияние

1. Fork and clone / Сделайте fork и клонируйте репозиторий
2. Create branch / Создайте ветку
3. Submit PR / Отправьте запрос на слияние

## Документация

Документация написана на русском языке. При добавлении новых функций также обновляйте файлы в каталоге `docs/`.