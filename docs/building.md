# Сборка QtMCPBuildServer

## Требования перед сборкой

1. Установленный Qt (5.15.2 или 6.x)
2. GCC/Clang с поддержкой C++17
3. qmake из состава Qt
4. make или ninja

## Пошаговая сборка

### 1. Клонирование репозитория

```bash
git clone <url-репозитория>
cd QtMCPBuildServer
```

### 2. Проверка Qt установки

```bash
# Проверьте наличие qmake
qmake -v

# Должно показать версию Qt, например:
# QMake version 3.1
# Using Qt version 6.6.3 in /opt/Qt/6.6.3/gcc_64/lib
```

### 3. Сборка проекта

```bash
# Создание Makefile через qmake
qmake QtMCPBuildServer.pro

# Компиляция (используйте множественные потоки для ускорения)
make -j$(nproc)
```

### 4. Проверка сборки

После успешной сборки должен появиться исполняемый файл:

```bash
./QtMCPBuildServer
```

## Альтернативная сборка через Docker

```bash
# Сборка в контейнере
docker build -t qt-mcp-build-server .

# Запуск с монтированием исходников
docker run -v $(pwd):/src qt-mcp-build-server
```

## Очистка сборки

```bash
# Очистка артефактов сборки
make clean

# Полная пересборка
make clean && qmake QtMCPBuildServer.pro && make
```

## Возможные ошибки

### "qmake: command not found"
Решение: добавьте путь к qmake в PATH или укажите полный путь:
```bash
/opt/Qt/6.6.3/gcc_64/bin/qmake QtMCPBuildServer.pro
```

### "Qt5Core: No such file or directory"
Решение: установите разработческие пакеты Qt:
```bash
sudo apt install qtbase5-dev
```

## CI/CD интеграция

Пример GitHub Actions workflow (.github/workflows/build.yml):

```yaml
name: Build
on: [push, pull_request]
jobs:
  build:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v3
      - uses: actions/setup-qt@v3
        with:
          qt-version: '6.6.3'
      - run: qmake QtMCPBuildServer.pro && make -j$(nproc)
```