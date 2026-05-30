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
