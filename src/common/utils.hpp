#pragma once
#include <filesystem>
#include <vector>
#include <string>
#include <chrono>
#include <ctime>

namespace fs = std::filesystem;

struct FileEntry {
    std::string rel_path;   // относительный путь от share/
    uintmax_t   size;
};

inline std::string make_timestamp() {
    auto t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[16];
    std::strftime(buf, sizeof(buf), "%Y%m%d_%H%M%S", &tm);
    return buf;
}

// Создаёт папку receive_dir/<timestamp>_<name>/ и возвращает её путь
inline fs::path make_session_dir(const fs::path& receive_dir, const std::string& name) {
    fs::path session = receive_dir / (make_timestamp() + "_" + name);
    fs::create_directories(session);
    return session;
}

// Рекурсивно собирает все файлы из директории, пути относительные
inline std::vector<FileEntry> collect_files(const fs::path& root) {
    std::vector<FileEntry> result;
    if (!fs::exists(root) || !fs::is_directory(root)) return result;

    for (auto& entry : fs::recursive_directory_iterator(root)) {
        if (!entry.is_regular_file()) continue;

        fs::path rel = fs::relative(entry.path(), root);
        // Нормализуем разделитель на '/' для кросс-платформенности
        std::string rel_str = rel.generic_string();

        result.push_back({ rel_str, entry.file_size() });
    }
    return result;
}
