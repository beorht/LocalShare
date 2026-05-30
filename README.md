# LocalShare

Программа для передачи файлов с клиента на сервер по сети.  
Клиент отправляет содержимое указанной папки, сервер сохраняет файлы в `receive/<timestamp>_<session>/`, сохраняя структуру папок.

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
├── receive/                  # Папка сервера — сюда приходят файлы
│   └── 20260101_120000_mysession/
├── src/
│   ├── common/
│   │   ├── socket.hpp        # Абстракция сокетов (POSIX / Winsock2)
│   │   ├── protocol.hpp      # Константы протокола
│   │   ├── utils.hpp         # Обход файловой системы, управление сессиями
│   │   ├── progress.hpp      # Прогресс-бар в терминале
│   │   ├── crc32.hpp         # Потоковый CRC32
│   │   └── logger.hpp        # Логгер (файл + консоль)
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

### Шаг 1 — запустите сервер (на принимающем ПК)

```bash
./build/server
```

```
[server] receive dir : /путь/к/проекту/receive
[server] log file    : /путь/к/проекту/server.log
[server] starting on port 8080
[server] listening...
```

Сервер готов. Файлы будут сохраняться в `./receive/`.

> Изменить порт или папку:
> ```bash
> ./build/server 9090
> ./build/server 8080 /mnt/storage/incoming
> ```

---

### Шаг 2 — узнайте IP сервера

```bash
# Linux
ip a | grep "inet " | grep -v 127.0.0.1

# Windows
ipconfig
```

---

### Шаг 3 — отправьте файлы (на отправляющем ПК)

```bash
./build/client <ip-сервера> <порт> <папка-для-отправки> <имя-сессии>
```

Пример:
```bash
./build/client 192.168.1.100 8080 ./photos vacation2026
```

```
[client] connecting to 192.168.1.100:8080
[client] source      : ./photos
[client] session     : vacation2026
[client] files to send: 3
[client] connected
[client] handshake OK
[client] [1/3] img001.jpg   [========================>] 100%  2MB/2MB
[client] [2/3] img002.jpg   [========================>] 100%  1MB/1MB
[client] [3/3] notes.txt    [========================>] 100%  1KB/1KB
[client] transfer summary: 3 files  |  3 OK  |  0 crc fail  |  0 lost
[client] all done
```

---

### Результат на сервере

```
receive/
└── 20260531_143000_vacation2026/
    ├── img001.jpg
    ├── img002.jpg
    └── notes.txt
```

Каждое подключение создаёт отдельную папку `receive/<timestamp>_<session>/`.

---

### Справка по параметрам

**Сервер:**
```
server [port] [receive_dir] [log_path]

  port         — порт (по умолчанию: 8080)
  receive_dir  — куда сохранять (по умолчанию: ./receive)
  log_path     — путь к лог-файлу (по умолчанию: ./server.log)
```

**Клиент:**
```
client <host> <port> <path> <session_name>

  host          — IP или hostname сервера
  port          — порт сервера
  path          — локальная папка для отправки
  session_name  — имя сессии (часть имени папки на сервере)
```

---

## Использование

### Типичный сценарий

**1. Запустите сервер**

```bash
./build/server
# [server] receive dir : /path/to/project/receive
# [server] log file    : /path/to/project/server.log
# [server] starting on port 8080
# [server] listening...
```

**2. Узнайте IP сервера**

```bash
# Linux
ip a | grep "inet " | grep -v 127.0.0.1

# Windows
ipconfig
```

**3. Запустите клиент на другом ПК**

```bash
./build/client 192.168.1.100 8080 ./myfiles mysession

# [client] connecting to 192.168.1.100:8080
# [client] source      : ./myfiles
# [client] session     : mysession
# [client] files to send: 4
# [client] connected
# [client] handshake OK
# [client] [1/4] document.pdf       [========================>] 100%  200KB/200KB
# [client] [2/4] images/photo1.jpg  [========================>] 100%  500KB/500KB
# [client] [3/4] images/photo2.jpg  [========================>] 100%  476KB/476KB
# [client] [4/4] data/report.csv    [========================>] 100%  1KB/1KB
# [client] transfer summary: 4 files  |  4 OK  |  0 crc fail  |  0 lost
# [client] all done
```

**4. Результат на сервере**

```
receive/
└── 20260101_120000_mysession/
    ├── document.pdf
    ├── images/
    │   ├── photo1.jpg
    │   └── photo2.jpg
    └── data/
        └── report.csv
```

Структура папок полностью сохранена. Каждое подключение создаёт отдельную папку с меткой времени.

---

### Несколько клиентов

Сервер обслуживает несколько клиентов одновременно.  
Каждый получает свою папку: `receive/<timestamp>_<session_name>/`.

---

## Протокол передачи

```
Клиент → Сервер:   HELLO
Сервер → Клиент:   HELLO_ACK
Клиент → Сервер:   SESSION <имя_сессии>
Сервер → Клиент:   SESSION_ACK
Клиент → Сервер:   FILE_COUNT <n>

Для каждого файла:
  Клиент → Сервер: FILE_START
  Клиент → Сервер: PATH <относительный/путь/к/файлу>
  Клиент → Сервер: SIZE <размер в байтах>
  Клиент → Сервер: DATA
  Клиент → Сервер: <бинарные данные>
  Клиент → Сервер: FILE_END
  Клиент → Сервер: CHECKSUM <crc32_hex>
  Сервер → Клиент: CHECKSUM_OK
               или CHECKSUM_FAIL <sent_hex> <got_hex>

Клиент → Сервер:   DONE
Сервер → Клиент:   DONE_ACK
```

---

## Возможные ошибки

| Ошибка | Причина | Решение |
|---|---|---|
| `connect() failed` | Сервер не запущен или неверный IP/порт | Проверьте что сервер работает и IP правильный |
| `bind() failed on port 8080` | Порт занят другим процессом | Укажите другой порт: `./server 9090` |
| `cannot create file` | Нет прав на запись в директорию сервера | Проверьте права на `receive_dir` |
| `path not found` | Указанная папка для отправки не существует | Проверьте путь, переданный клиенту |
| `no files in` | Папка для отправки пуста | Убедитесь что в папке есть файлы |
