# LocalShare

Программа для передачи файлов с сервера на клиент по сети.  
Сервер раздаёт содержимое папки `share/`, клиент сохраняет файлы в директорию своего запуска, сохраняя структуру папок.

---

## Содержание

- [Структура проекта](#структура-проекта)
- [Требования](#требования)
- [Сборка на Linux](#сборка-на-linux)
- [Сборка для Windows (с Linux)](#сборка-для-windows-с-linux)
- [Запуск](#запуск)
- [Использование](#использование)
- [Протокол передачи](#протокол-передачи)

---

## Структура проекта

```
project/
├── CMakeLists.txt            # Сборочный файл
├── toolchain-mingw.cmake     # Кросс-компиляция под Windows
├── README.md
├── share/                    # Папка сервера — кладёте сюда файлы для раздачи
├── src/
│   ├── common/
│   │   ├── socket.hpp        # Абстракция сокетов (POSIX / Winsock2)
│   │   ├── protocol.hpp      # Константы протокола
│   │   └── utils.hpp         # Обход файловой системы
│   ├── server/
│   │   └── main.cpp
│   └── client/
│       └── main.cpp
├── build/                    # Linux бинарники (после сборки)
└── build-win/                # Windows .exe (после кросс-компиляции)
```

---

## Требования

### Linux
- GCC 10+ или Clang 12+ с поддержкой C++17
- CMake 3.15+

```bash
# Arch Linux
sudo pacman -S gcc cmake

# Ubuntu / Debian
sudo apt install g++ cmake
```

### Кросс-компиляция под Windows (опционально)
```bash
# Arch Linux
sudo pacman -S mingw-w64-gcc

# Ubuntu / Debian
sudo apt install mingw-w64
```

---

## Сборка на Linux

```bash
# Настройка
cmake -B build -DCMAKE_BUILD_TYPE=Release

# Компиляция
cmake --build build
```

После сборки появятся:
```
build/server
build/client
```

---

## Сборка для Windows (с Linux)

```bash
# Настройка с тулчейном MinGW
cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=toolchain-mingw.cmake -DCMAKE_BUILD_TYPE=Release

# Компиляция
cmake --build build-win
```

После сборки появятся:
```
build-win/server.exe
build-win/client.exe
```

> Бинарники полностью автономны — никакие сторонние DLL не нужны.  
> Требуют Windows 10 x64 или новее.

---

## Запуск

### Сервер

Сервер должен запускаться из директории где находится папка `share/`,  
либо путь до `share/` передаётся вторым аргументом.

**Linux:**
```bash
cd /path/to/project
./build/server
```

**Windows:**
```cmd
cd C:\path\to\project
server.exe
```

**Параметры:**
```
server [port] [path_to_share]

  port           — порт для прослушивания (по умолчанию: 8080)
  path_to_share  — путь до папки share (по умолчанию: ./share)
```

Примеры:
```bash
./build/server 9090                        # другой порт
./build/server 8080 /home/user/myfiles     # своя папка
```

---

### Клиент

Клиент сохраняет файлы в директорию откуда он запущен.

**Linux:**
```bash
cd /path/where/to/save/files
/path/to/build/client 192.168.1.100 8080
```

**Windows:**
```cmd
cd C:\path\where\to\save\files
client.exe 192.168.1.100 8080
```

**Параметры:**
```
client [host] [port]

  host  — IP адрес или hostname сервера (по умолчанию: 127.0.0.1)
  port  — порт сервера (по умолчанию: 8080)
```

Примеры:
```bash
./build/client                             # локально, порт 8080
./build/client 192.168.1.100              # другой хост, порт 8080
./build/client 192.168.1.100 9090         # другой хост и порт
./build/client myserver.local 8080        # по hostname
```

---

## Использование

### Типичный сценарий

**1. Подготовьте файлы на сервере**

Положите файлы и папки в директорию `share/`:
```
share/
├── document.pdf
├── images/
│   ├── photo1.jpg
│   └── photo2.jpg
└── data/
    └── report/
        └── result.csv
```

**2. Узнайте IP сервера**

```bash
# Linux
ip a | grep "inet " | grep -v 127.0.0.1

# Windows
ipconfig
```

**3. Запустите сервер**

```bash
./build/server
# [server] share dir : /path/to/project/share
# [server] starting on port 8080
# [server] listening...
```

**4. Запустите клиент на другом ПК**

```bash
cd ~/Downloads
./client 192.168.1.100 8080

# [client] connecting to 192.168.1.100:8080
# [client] connected
# [client] handshake OK
# [client] files incoming: 4
# [client] saved: document.pdf (204800 bytes)
# [client] saved: images/photo1.jpg (512000 bytes)
# [client] saved: images/photo2.jpg (487000 bytes)
# [client] saved: data/report/result.csv (1024 bytes)
# [client] all done
```

**5. Результат на клиенте**

```
~/Downloads/
├── document.pdf
├── images/
│   ├── photo1.jpg
│   └── photo2.jpg
└── data/
    └── report/
        └── result.csv
```

Структура папок полностью сохранена.

---

### Повторная загрузка

Если файл уже существует и его размер совпадает — он пропускается:
```
[client] skip (same size): document.pdf
[client] skip (same size): images/photo1.jpg
```

---

### Несколько клиентов

Сервер обслуживает несколько клиентов одновременно.  
Останавливать сервер между подключениями не нужно.

---

## Протокол передачи

```
Клиент → Сервер:   HELLO
Сервер → Клиент:   HELLO_ACK
Сервер → Клиент:   FILE_COUNT <n>

Для каждого файла:
  Сервер → Клиент: FILE_START
  Сервер → Клиент: PATH <относительный/путь/к/файлу>
  Сервер → Клиент: SIZE <размер в байтах>
  Сервер → Клиент: DATA
  Сервер → Клиент: <бинарные данные>
  Сервер → Клиент: FILE_END

Сервер → Клиент:   DONE
```

---

## Возможные ошибки

| Ошибка | Причина | Решение |
|---|---|---|
| `connect() failed` | Сервер не запущен или неверный IP/порт | Проверьте что сервер работает и IP правильный |
| `bind() failed on port 8080` | Порт занят другим процессом | Укажите другой порт: `./server 9090` |
| `share dir not found` | Папка `share/` не найдена рядом с сервером | Запускайте сервер из папки проекта или укажите путь явно |
| `cannot create file` | Нет прав на запись в директорию клиента | Проверьте права на директорию куда сохраняете |
