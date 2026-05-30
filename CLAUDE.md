# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build Commands

```bash
# Linux build
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
# Produces: build/server, build/client

# Windows cross-compile (requires mingw-w64)
cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=toolchain-mingw.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-win
# Produces: build-win/server.exe, build-win/client.exe
```

## Running

**Server** (receives files, default port 8080):
```bash
./build/server [port] [receive_dir]
# Creates receive/<timestamp>_<session_name>/ per connection
```

**Client** (sends files, requires all 4 args):
```bash
./build/client <host> <port> <path_to_send> <session_name>
```

## Architecture

The project is a two-binary C++17 TCP file transfer tool. **Client sends, server receives** (roles are inverted from the README, which describes v1).

### Role inversion note
The README describes v1 (server serves `share/`, client saves locally). The current code (v2) has the opposite flow: the client pushes files to the server, which saves them into `receive/<timestamp>_<session_name>/`.

### Common headers (`src/common/`)
All shared logic lives in header-only files:
- **`socket.hpp`** — platform abstraction (`sock_t`, `ServerSocket`, `ClientSocket`, `send_line`/`recv_line`/`send_all`/`recv_all`). On Windows uses Winsock2; on Linux uses POSIX sockets. Include this for all socket operations.
- **`protocol.hpp`** — message string constants (`HELLO`, `HELLO_ACK`, `SESSION`, `FILE_COUNT`, `FILE_START`, `PATH`, `SIZE`, `DATA`, `FILE_END`, `DONE`, `DONE_ACK`) and `BUFFER_SIZE = 65536`.
- **`utils.hpp`** — `FileEntry` struct, `collect_files()` (recursive directory scan), `make_session_dir()` (creates timestamped receive folder), `make_timestamp()`.
- **`progress.hpp`** — terminal progress bar (`draw_progress()`, `end_progress()`, `fmt_bytes()`).

### Protocol sequence
```
Client → Server: HELLO
Server → Client: HELLO_ACK
Client → Server: SESSION <name>
Server → Client: SESSION_ACK
Client → Server: FILE_COUNT <n>

Per file:
  Client → Server: FILE_START
  Client → Server: PATH <rel>
  Client → Server: SIZE <bytes>
  Client → Server: DATA
  Client → Server: <binary data>
  Client → Server: FILE_END

Client → Server: DONE
Server → Client: DONE_ACK
```

### Server concurrency
Each accepted client is handled in a detached `std::thread`. A global `g_print_mtx` mutex serializes all console output across threads.

### Windows static linking
The Windows toolchain uses `-static-libgcc -static-libstdc++ -static -lwinpthread -dynamic` to produce self-contained `.exe` files with no DLL dependencies.
