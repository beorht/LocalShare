#pragma once
#include <filesystem>
#include <vector>
#include <string>

namespace fs = std::filesystem;

struct FileEntry {
    std::string rel_path;   // относительный путь от share/
    uintmax_t   size;
};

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
