#pragma once
#include <iostream>
#include <string>
#include <cstdint>

inline std::string fmt_bytes(uintmax_t b) {
    if (b >= 1024ULL*1024*1024) return std::to_string(b >> 30) + "GB";
    if (b >= 1024ULL*1024)      return std::to_string(b >> 20) + "MB";
    if (b >= 1024)              return std::to_string(b >> 10) + "KB";
    return std::to_string(b) + "B";
}

// Перерисовывает текущую строку прогресс-баром
// prefix  — e.g. "[client] [2/4]"
// name    — имя файла (обрезается если длинное)
inline void draw_progress(const std::string& prefix, const std::string& name,
                          uintmax_t done, uintmax_t total, int width = 25) {
    double frac = total > 0 ? (double)done / (double)total : 1.0;
    int filled = (int)(frac * width);

    std::string n = name;
    if ((int)n.size() > 22) n = "..." + n.substr(n.size() - 19);
    // Выравниваем до фиксированной ширины
    while ((int)n.size() < 22) n += ' ';

    std::cout << '\r' << prefix << ' ' << n << " [";
    for (int i = 0; i < width; i++) {
        if      (i < filled)                   std::cout << '=';
        else if (i == filled && filled < width) std::cout << '>';
        else                                   std::cout << ' ';
    }
    int pct = (int)(frac * 100);
    if (pct < 10)       std::cout << "  ";
    else if (pct < 100) std::cout << ' ';
    std::cout << "] " << pct << "%  "
              << fmt_bytes(done) << '/' << fmt_bytes(total) << "    "
              << std::flush;
}

inline void end_progress() { std::cout << '\n'; }
