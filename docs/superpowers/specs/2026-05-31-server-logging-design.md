# Server Logging Design

**Date:** 2026-05-31  
**Status:** Approved

## Overview

Add structured file+console logging to the server and CRC32 integrity checking for every transferred file. Losses (connection drops and checksum mismatches) are recorded in the log and reported back to the client.

---

## New Components

### `src/common/crc32.hpp`

Streaming CRC32 (IEEE polynomial), no external dependencies.

```cpp
uint32_t crc32_init();
uint32_t crc32_update(uint32_t crc, const char* buf, size_t len);
uint32_t crc32_final(uint32_t crc);
```

Called inside existing read/write loops — no extra file passes. Both client and server compute CRC32 during data transfer.

---

### `src/common/logger.hpp`

Thread-safe logger that writes simultaneously to a file and stdout. Replaces `g_print_mtx` + raw `std::cout`/`std::cerr` in `server/main.cpp`.

**API:**
```cpp
Logger::open(path);   // called once in main(); throws on failure
Logger::print(msg);   // general output (replaces std::cout in server)
Logger::session_begin(ip, session_name);
Logger::log_file(name, size, status, crc_sent, crc_got);
Logger::session_end(ok, fail, lost);
```

File statuses: `OK`, `FAIL` (CRC mismatch), `LOST` (connection dropped), `ERROR` (file I/O).

**Log format:**
```
================================================================================
SESSION 2026-05-31 14:30:00  |  192.168.1.100  |  vacation2026
--------------------------------------------------------------------------------
  [OK]   photos/img001.jpg     2.0MB   crc32: a1b2c3d4
  [OK]   photos/img002.jpg     1.5MB   crc32: e5f6a7b8
  [FAIL] data/report.csv        12KB   crc32 mismatch (sent: 1234abcd  got: deadbeef)
  [LOST] video/clip.mp4           —    connection dropped
--------------------------------------------------------------------------------
SUMMARY: 4 files  |  2 OK  |  1 crc fail  |  1 lost
================================================================================
```

---

## Protocol Changes

### New constants in `common/protocol.hpp`

```cpp
MSG_CHECKSUM      = "CHECKSUM"
MSG_CHECKSUM_OK   = "CHECKSUM_OK"
MSG_CHECKSUM_FAIL = "CHECKSUM_FAIL"
```

### Updated per-file exchange

```
Client → Server: FILE_START
Client → Server: PATH <rel>
Client → Server: SIZE <bytes>
Client → Server: DATA
Client → Server: <binary data>
Client → Server: FILE_END
Client → Server: CHECKSUM <crc32_hex>         ← new
Server → Client: CHECKSUM_OK                  ← new
             or: CHECKSUM_FAIL <sent> <got>   ← new
```

---

## Client Changes (`src/client/main.cpp`)

- Compute CRC32 during `send_file()` loop.
- Send `CHECKSUM <hex>` after `FILE_END`.
- Read server response; on `CHECKSUM_FAIL` print:
  ```
  [client] WARNING: crc mismatch on data/report.csv (sent: 1234abcd  server got: deadbeef)
  ```
- On `send_all` exception: print which file was interrupted.
- After all files (or on abort): print transfer summary:
  ```
  [client] transfer summary: 4 files  |  2 OK  |  1 crc fail  |  1 lost
  ```

---

## Server Changes (`src/server/main.cpp`)

- Accept optional third CLI argument `log_path` (default: `server.log` next to binary).
- Call `Logger::open(log_path)` in `main()` before starting the accept loop.
- Replace `g_print_mtx` + `std::cout` calls with `Logger::print()`.
- In `handle_client()`: call `session_begin`, `log_file` per file, `session_end`.
- Compute CRC32 during `receive_file()` loop.
- After `FILE_END`: read `CHECKSUM`, compare, respond `CHECKSUM_OK` or `CHECKSUM_FAIL <sent> <got>`.

**Updated CLI:**
```
server [port] [receive_dir] [log_path]

  log_path  — path to log file (default: ./server.log)
```

---

## Error Handling

| Situation | Server behaviour | Client notification |
|---|---|---|
| Connection drops mid-file | Log `[LOST]`, call `session_end` with partial summary | Exception caught, prints interrupted file + summary |
| CRC mismatch | Log `[FAIL]`, send `CHECKSUM_FAIL`, keep file on disk | Prints per-file warning |
| File I/O error on server | Log `[ERROR]` with reason, session continues | No explicit notification (connection stays open) |
| Log file cannot be opened | Throw in `Logger::open()`, server exits with error | — |

---

## Files Changed

| File | Change |
|---|---|
| `src/common/crc32.hpp` | New |
| `src/common/logger.hpp` | New |
| `src/common/protocol.hpp` | Add 3 constants |
| `src/server/main.cpp` | Logger integration, CRC32, new CLI arg |
| `src/client/main.cpp` | CRC32, CHECKSUM exchange, summary output |
