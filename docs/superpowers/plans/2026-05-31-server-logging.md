# Server Logging + CRC32 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add structured file+console logging to the server and CRC32 integrity checking per transferred file, with losses reported in the log and back to the client.

**Architecture:** Two new header-only files (`crc32.hpp`, `logger.hpp`) follow existing `src/common/` conventions. CRC32 is computed in-flight during existing send/receive loops. The Logger owns the print mutex, replacing `g_print_mtx`. Protocol gains three new messages for checksum exchange after each file.

**Tech Stack:** C++17, CMake 3.15+, no new dependencies.

---

## File Map

| File | Action | Responsibility |
|---|---|---|
| `src/common/crc32.hpp` | Create | Streaming CRC32 (IEEE), three inline functions |
| `src/common/logger.hpp` | Create | Thread-safe Logger class, file+console output, session blocks |
| `src/common/protocol.hpp` | Modify | Add `MSG_CHECKSUM`, `MSG_CHECKSUM_OK`, `MSG_CHECKSUM_FAIL` |
| `src/server/main.cpp` | Modify | Use Logger, compute CRC32, CHECKSUM exchange, new CLI arg |
| `src/client/main.cpp` | Modify | Compute CRC32, send CHECKSUM, handle response, print summary |

---

## Task 1: Create `src/common/crc32.hpp`

**Files:**
- Create: `src/common/crc32.hpp`

- [ ] **Step 1: Create the file**

```cpp
#pragma once
#include <cstdint>
#include <cstddef>

namespace crc32_detail {
    inline const uint32_t* table() {
        static uint32_t t[256];
        static bool ready = false;
        if (!ready) {
            for (uint32_t i = 0; i < 256; i++) {
                uint32_t c = i;
                for (int k = 0; k < 8; k++)
                    c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
                t[i] = c;
            }
            ready = true;
        }
        return t;
    }
}

inline uint32_t crc32_init() { return 0xFFFFFFFFu; }

inline uint32_t crc32_update(uint32_t crc, const char* buf, size_t len) {
    const uint32_t* t = crc32_detail::table();
    for (size_t i = 0; i < len; i++)
        crc = t[(crc ^ (unsigned char)buf[i]) & 0xFF] ^ (crc >> 8);
    return crc;
}

inline uint32_t crc32_final(uint32_t crc) { return crc ^ 0xFFFFFFFFu; }
```

- [ ] **Step 2: Verify it compiles**

```bash
cd /home/thinklinux/Projects/LocalShare
echo '#include "src/common/crc32.hpp"
int main() {
    uint32_t c = crc32_init();
    const char* s = "hello";
    c = crc32_update(c, s, 5);
    return crc32_final(c) == 0x3610a686 ? 0 : 1;
}' > /tmp/test_crc32.cpp
g++ -std=c++17 -I. /tmp/test_crc32.cpp -o /tmp/test_crc32 && /tmp/test_crc32 && echo "CRC32 OK"
```

Expected: `CRC32 OK`

- [ ] **Step 3: Commit**

```bash
git add src/common/crc32.hpp
git commit -m "feat: add streaming CRC32 header"
```

---

## Task 2: Create `src/common/logger.hpp`

**Files:**
- Create: `src/common/logger.hpp`

- [ ] **Step 1: Create the file**

```cpp
#pragma once
#include <fstream>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <sstream>
#include <stdexcept>
#include <string>
#include "progress.hpp"

class Logger {
public:
    void open(const std::string& path) {
        file_.open(path, std::ios::app);
        if (!file_) throw std::runtime_error("cannot open log: " + path);
    }

    // General output — goes to console and file
    void print(const std::string& msg) {
        std::lock_guard<std::mutex> lk(mtx_);
        emit(msg);
    }

    // Progress bar — console only (uses \r, not suitable for file)
    void draw(const std::string& prefix, const std::string& name,
              uintmax_t done, uintmax_t total_bytes) {
        std::lock_guard<std::mutex> lk(mtx_);
        draw_progress(prefix, name, done, total_bytes);
    }

    void end_draw() {
        std::lock_guard<std::mutex> lk(mtx_);
        end_progress();
    }

    void session_begin(const std::string& ip, const std::string& session) {
        std::lock_guard<std::mutex> lk(mtx_);
        emit(line('='));
        emit("SESSION " + now() + "  |  " + ip + "  |  " + session);
        emit(line('-'));
    }

    // tag: "OK", "FAIL", "LOST", "ERROR"
    void log_file(const std::string& name, uintmax_t size, const std::string& tag,
                  uint32_t crc_sent = 0, uint32_t crc_got = 0) {
        std::lock_guard<std::mutex> lk(mtx_);
        std::string n = name;
        if (n.size() > 38) n = "..." + n.substr(n.size() - 35);
        std::ostringstream oss;
        oss << "  [" << std::left << std::setw(5) << tag << "] "
            << std::setw(40) << n << " " << fmtb(size);
        if (tag == "OK")
            oss << "  crc32: " << h32(crc_got);
        else if (tag == "FAIL")
            oss << "  crc32 mismatch (sent: " << h32(crc_sent) << "  got: " << h32(crc_got) << ")";
        else if (tag == "LOST")
            oss << "  connection dropped";
        emit(oss.str());
    }

    void session_end(int ok, int fail, int lost) {
        std::lock_guard<std::mutex> lk(mtx_);
        emit(line('-'));
        emit("SUMMARY: " + std::to_string(ok + fail + lost) +
             " files  |  " + std::to_string(ok) +
             " OK  |  " + std::to_string(fail) +
             " crc fail  |  " + std::to_string(lost) + " lost");
        emit(line('='));
        emit("");
    }

private:
    std::mutex    mtx_;
    std::ofstream file_;

    void emit(const std::string& s) {
        std::cout << s << '\n';
        if (file_) { file_ << s << '\n'; file_.flush(); }
    }

    static std::string line(char c) { return std::string(80, c); }

    static std::string now() {
        auto t = std::time(nullptr);
        std::tm tm{};
#ifdef _WIN32
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        char buf[20];
        std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm);
        return buf;
    }

    static std::string fmtb(uintmax_t b) {
        if (b >= 1024ULL*1024*1024) return std::to_string(b >> 30) + "GB";
        if (b >= 1024ULL*1024)      return std::to_string(b >> 20) + "MB";
        if (b >= 1024)              return std::to_string(b >> 10) + "KB";
        return std::to_string(b) + "B";
    }

    static std::string h32(uint32_t v) {
        char buf[9];
        std::snprintf(buf, sizeof(buf), "%08x", v);
        return buf;
    }
};

inline Logger g_log;
```

- [ ] **Step 2: Verify it compiles**

```bash
echo '#include "src/common/logger.hpp"
int main() {
    g_log.print("[test] logger OK");
    return 0;
}' > /tmp/test_logger.cpp
g++ -std=c++17 -I. /tmp/test_logger.cpp -o /tmp/test_logger && /tmp/test_logger
```

Expected: prints `[test] logger OK`

- [ ] **Step 3: Commit**

```bash
git add src/common/logger.hpp
git commit -m "feat: add thread-safe Logger header (file + console)"
```

---

## Task 3: Update `src/common/protocol.hpp`

**Files:**
- Modify: `src/common/protocol.hpp`

- [ ] **Step 1: Add three constants**

In `src/common/protocol.hpp`, after `MSG_DONE_ACK`, add:

```cpp
    constexpr const char* MSG_CHECKSUM      = "CHECKSUM";
    constexpr const char* MSG_CHECKSUM_OK   = "CHECKSUM_OK";
    constexpr const char* MSG_CHECKSUM_FAIL = "CHECKSUM_FAIL";
```

- [ ] **Step 2: Commit**

```bash
git add src/common/protocol.hpp
git commit -m "feat: add CHECKSUM protocol messages"
```

---

## Task 4: Update `src/client/main.cpp`

**Files:**
- Modify: `src/client/main.cpp`

- [ ] **Step 1: Replace the file with the updated version**

```cpp
#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include "common/socket.hpp"
#include "common/protocol.hpp"
#include "common/utils.hpp"
#include "common/progress.hpp"
#include "common/crc32.hpp"

namespace fs = std::filesystem;

enum class SendResult { OK, FAIL, LOST };

static SendResult send_file(sock_t fd, const fs::path& root, const FileEntry& entry,
                            int idx, int total) {
    fs::path full_path = root / entry.rel_path;

    std::ifstream file(full_path, std::ios::binary);
    if (!file) {
        std::cerr << "[client] cannot open: " << full_path << "\n";
        return SendResult::LOST;
    }

    std::string prefix = "[client] [" + std::to_string(idx) + "/" + std::to_string(total) + "]";

    send_line(fd, protocol::MSG_FILE_START);
    send_line(fd, std::string(protocol::MSG_PATH) + " " + entry.rel_path);
    send_line(fd, std::string(protocol::MSG_SIZE) + " " + std::to_string(entry.size));
    send_line(fd, protocol::MSG_DATA);

    std::vector<char> buf(protocol::BUFFER_SIZE);
    uintmax_t remaining   = entry.size;
    uintmax_t sent_so_far = 0;
    uint32_t  crc         = crc32_init();

    while (remaining > 0) {
        size_t to_read = (size_t)std::min((uintmax_t)buf.size(), remaining);
        file.read(buf.data(), (std::streamsize)to_read);
        std::streamsize got = file.gcount();
        if (got <= 0) break;

        send_all(fd, buf.data(), (size_t)got);
        crc        = crc32_update(crc, buf.data(), (size_t)got);
        remaining   -= (uintmax_t)got;
        sent_so_far += (uintmax_t)got;

        draw_progress(prefix, entry.rel_path, sent_so_far, entry.size);
    }

    draw_progress(prefix, entry.rel_path, entry.size, entry.size);
    end_progress();

    send_line(fd, protocol::MSG_FILE_END);

    // Send checksum
    uint32_t crc_val = crc32_final(crc);
    char hex[9];
    std::snprintf(hex, sizeof(hex), "%08x", crc_val);
    send_line(fd, std::string(protocol::MSG_CHECKSUM) + " " + hex);

    // Read server response
    std::string resp = recv_line(fd);
    if (resp == protocol::MSG_CHECKSUM_OK) {
        return SendResult::OK;
    } else {
        // CHECKSUM_FAIL <sent> <got>
        std::cerr << "[client] WARNING: crc mismatch on " << entry.rel_path << "\n";
        return SendResult::FAIL;
    }
}

int main(int argc, char* argv[]) {
    if (argc < 5) {
        std::cerr << "usage: client <host> <port> <path> <session_name>\n";
        return 1;
    }

    std::string host      = argv[1];
    int         port      = std::stoi(argv[2]);
    fs::path    send_dir  = argv[3];
    std::string sess_name = argv[4];

    if (!fs::exists(send_dir) || !fs::is_directory(send_dir)) {
        std::cerr << "[client] path not found: " << send_dir << "\n";
        return 1;
    }

    auto files = collect_files(send_dir);
    if (files.empty()) {
        std::cerr << "[client] no files in: " << send_dir << "\n";
        return 1;
    }

    int total = (int)files.size();
    std::cout << "[client] connecting to " << host << ":" << port << "\n";
    std::cout << "[client] source      : " << send_dir << "\n";
    std::cout << "[client] session     : " << sess_name << "\n";
    std::cout << "[client] files to send: " << total << "\n";

    try {
        ClientSocket sock(host, port);
        std::cout << "[client] connected\n";

        // Handshake
        send_line(sock.fd(), protocol::MSG_HELLO);
        if (recv_line(sock.fd()) != protocol::MSG_HELLO_ACK) {
            std::cerr << "[client] bad handshake\n";
            return 1;
        }
        std::cout << "[client] handshake OK\n";

        // Session
        send_line(sock.fd(), std::string(protocol::MSG_SESSION) + " " + sess_name);
        if (recv_line(sock.fd()) != protocol::MSG_SESSION_ACK) {
            std::cerr << "[client] bad session ack\n";
            return 1;
        }

        // File count
        send_line(sock.fd(), std::string(protocol::MSG_FILE_COUNT) + " " +
                             std::to_string(total));

        int ok_count = 0, fail_count = 0, lost_count = 0;
        std::string lost_file;

        try {
            for (int i = 0; i < total; i++) {
                lost_file = files[i].rel_path;
                SendResult r = send_file(sock.fd(), send_dir, files[i], i + 1, total);
                lost_file.clear();
                if      (r == SendResult::OK)   ok_count++;
                else if (r == SendResult::FAIL) fail_count++;
                else                            lost_count++;
            }
        } catch (const std::exception& e) {
            std::cerr << "[client] error: " << e.what() << "\n";
            if (!lost_file.empty()) {
                std::cerr << "[client] lost: " << lost_file << "\n";
                lost_count++;
            }
        }

        std::cout << "[client] transfer summary: " << total << " files  |  "
                  << ok_count    << " OK  |  "
                  << fail_count  << " crc fail  |  "
                  << lost_count  << " lost\n";

        if (lost_count == 0) {
            send_line(sock.fd(), protocol::MSG_DONE);
            if (recv_line(sock.fd()) == protocol::MSG_DONE_ACK)
                std::cout << "[client] all done\n";
        }

    } catch (const std::exception& e) {
        std::cerr << "[client] error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
```

- [ ] **Step 2: Build client to verify it compiles**

```bash
cmake --build build --target client 2>&1
```

Expected: build succeeds with no errors.

- [ ] **Step 3: Commit**

```bash
git add src/client/main.cpp
git commit -m "feat: add CRC32 checksum sending and transfer summary to client"
```

---

## Task 5: Update `src/server/main.cpp`

**Files:**
- Modify: `src/server/main.cpp`

- [ ] **Step 1: Replace the file with the updated version**

```cpp
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>
#include <filesystem>
#include "common/socket.hpp"
#include "common/protocol.hpp"
#include "common/utils.hpp"
#include "common/crc32.hpp"
#include "common/logger.hpp"

namespace fs = std::filesystem;

static uint32_t receive_file(sock_t fd, const fs::path& session_dir,
                             const std::string& rel_path, uintmax_t file_size,
                             int idx, int total) {
    fs::path out_path = session_dir / rel_path;
    fs::create_directories(out_path.parent_path());

    std::string prefix = "[server] [" + std::to_string(idx) + "/" + std::to_string(total) + "]";

    std::ofstream out(out_path, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("cannot create file: " + out_path.string());

    std::vector<char> buf(protocol::BUFFER_SIZE);
    uintmax_t remaining       = file_size;
    uintmax_t received_so_far = 0;
    uint32_t  crc             = crc32_init();

    while (remaining > 0) {
        size_t to_recv = (size_t)std::min((uintmax_t)buf.size(), remaining);
        recv_all(fd, buf.data(), to_recv);
        out.write(buf.data(), (std::streamsize)to_recv);
        crc             = crc32_update(crc, buf.data(), to_recv);
        remaining       -= to_recv;
        received_so_far += to_recv;
        g_log.draw(prefix, rel_path, received_so_far, file_size);
    }

    g_log.draw(prefix, rel_path, file_size, file_size);
    g_log.end_draw();

    return crc32_final(crc);
}

static void handle_client(sock_t fd, const std::string& ip,
                           const fs::path& receive_dir) {
    g_log.print("[server] client connected: " + ip);

    int  ok = 0, fail = 0, lost = 0;
    bool session_open = false;
    std::string current_file;
    uintmax_t   current_size = 0;

    try {
        // Handshake
        if (recv_line(fd) != protocol::MSG_HELLO) {
            g_log.print("[server] bad handshake from " + ip);
            sock_close(fd);
            return;
        }
        send_line(fd, protocol::MSG_HELLO_ACK);

        // Session name
        std::string sess_line = recv_line(fd);
        std::string sess_name = sess_line.substr(sess_line.find(' ') + 1);
        send_line(fd, protocol::MSG_SESSION_ACK);

        // Create session dir and open log block
        fs::path session_dir = make_session_dir(receive_dir, sess_name);
        g_log.session_begin(ip, sess_name);
        session_open = true;

        // File count
        std::string count_line = recv_line(fd);
        int file_count = std::stoi(count_line.substr(count_line.find(' ') + 1));
        g_log.print("[server] files incoming: " + std::to_string(file_count));

        for (int i = 0; i < file_count; i++) {
            recv_line(fd); // FILE_START

            std::string path_line = recv_line(fd);
            std::string rel_path  = path_line.substr(path_line.find(' ') + 1);

            std::string size_line = recv_line(fd);
            uintmax_t file_size   = std::stoull(size_line.substr(size_line.find(' ') + 1));

            recv_line(fd); // DATA

            current_file = rel_path;
            current_size = file_size;

            uint32_t crc_got = receive_file(fd, session_dir, rel_path, file_size,
                                            i + 1, file_count);
            recv_line(fd); // FILE_END

            // Checksum exchange
            std::string ck_line  = recv_line(fd); // CHECKSUM <hex>
            uint32_t    crc_sent = (uint32_t)std::stoul(
                ck_line.substr(ck_line.find(' ') + 1), nullptr, 16);

            if (crc_sent == crc_got) {
                send_line(fd, protocol::MSG_CHECKSUM_OK);
                g_log.log_file(rel_path, file_size, "OK", crc_sent, crc_got);
                ok++;
            } else {
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%08x %08x", crc_sent, crc_got);
                send_line(fd, std::string(protocol::MSG_CHECKSUM_FAIL) + " " + buf);
                g_log.log_file(rel_path, file_size, "FAIL", crc_sent, crc_got);
                fail++;
            }
            current_file.clear();
        }

        if (recv_line(fd) == protocol::MSG_DONE) {
            send_line(fd, protocol::MSG_DONE_ACK);
            g_log.print("[server] transfer complete from " + ip);
        }

    } catch (const std::exception& e) {
        g_log.print("[server] error with " + ip + ": " + e.what());
        if (!current_file.empty()) {
            g_log.log_file(current_file, current_size, "LOST");
            lost++;
        }
    }

    if (session_open)
        g_log.session_end(ok, fail, lost);

    sock_close(fd);
    g_log.print("[server] client disconnected: " + ip);
}

int main(int argc, char* argv[]) {
    int port = protocol::DEFAULT_PORT;
    if (argc > 1) port = std::stoi(argv[1]);

    fs::path receive_dir = fs::current_path() / "receive";
    if (argc > 2) receive_dir = argv[2];

    std::string log_path = (fs::current_path() / "server.log").string();
    if (argc > 3) log_path = argv[3];

    fs::create_directories(receive_dir);

    try {
        g_log.open(log_path);
    } catch (const std::exception& e) {
        std::cerr << "[server] fatal: " << e.what() << "\n";
        return 1;
    }

    g_log.print("[server] receive dir : " + receive_dir.string());
    g_log.print("[server] log file    : " + log_path);
    g_log.print("[server] starting on port " + std::to_string(port));

    try {
        ServerSocket server(port);
        g_log.print("[server] listening...");

        while (true) {
            std::string ip;
            sock_t client = server.accept_client(ip);
            std::thread(handle_client, client, ip, receive_dir).detach();
        }
    } catch (const std::exception& e) {
        g_log.print("[server] fatal: " + std::string(e.what()));
        return 1;
    }
    return 0;
}
```

- [ ] **Step 2: Build both targets**

```bash
cmake --build build 2>&1
```

Expected: both `server` and `client` build with no errors.

- [ ] **Step 3: Commit**

```bash
git add src/server/main.cpp
git commit -m "feat: integrate Logger and CRC32 into server"
```

---

## Task 6: End-to-end test and README update

**Files:**
- Modify: `README.md`

- [ ] **Step 1: Run end-to-end test**

Open two terminals.

**Terminal 1 — server:**
```bash
cd /home/thinklinux/Projects/LocalShare
./build/server
```
Expected:
```
[server] receive dir : .../receive
[server] log file    : .../server.log
[server] starting on port 8080
[server] listening...
```

**Terminal 2 — client:**
```bash
cd /home/thinklinux/Projects/LocalShare
./build/client 127.0.0.1 8080 ./share testrun
```
Expected: progress bars, then:
```
[client] transfer summary: N files  |  N OK  |  0 crc fail  |  0 lost
[client] all done
```

- [ ] **Step 2: Verify `server.log` was created**

```bash
cat server.log
```

Expected: session block with `[OK]` entries and correct CRC32 values.

- [ ] **Step 3: Update server parameters in README**

In `README.md`, find the server parameters block:
```
server [port] [receive_dir]

  port         — порт (по умолчанию: 8080)
  receive_dir  — куда сохранять (по умолчанию: ./receive)
```

Replace with:
```
server [port] [receive_dir] [log_path]

  port         — порт (по умолчанию: 8080)
  receive_dir  — куда сохранять (по умолчанию: ./receive)
  log_path     — путь к лог-файлу (по умолчанию: ./server.log)
```

- [ ] **Step 4: Final commit**

```bash
git add README.md
git commit -m "docs: document log_path server argument"
```
