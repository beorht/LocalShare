#include <iostream>
#include <fstream>
#include <thread>
#include <string>
#include <vector>
#include <filesystem>
#include "common/socket.hpp"
#include "common/protocol.hpp"
#include "common/utils.hpp"

namespace fs = std::filesystem;

// Отправляет один файл клиенту
static void send_file(sock_t fd, const fs::path& root, const FileEntry& entry) {
    fs::path full_path = root / entry.rel_path;

    std::ifstream file(full_path, std::ios::binary);
    if (!file) {
        std::cerr << "[server] cannot open: " << full_path << "\n";
        return;
    }

    send_line(fd, protocol::MSG_FILE_START);
    send_line(fd, std::string(protocol::MSG_PATH) + " " + entry.rel_path);
    send_line(fd, std::string(protocol::MSG_SIZE) + " " + std::to_string(entry.size));
    send_line(fd, protocol::MSG_DATA);

    // Отправляем содержимое чанками
    std::vector<char> buf(protocol::BUFFER_SIZE);
    uintmax_t remaining = entry.size;
    while (remaining > 0) {
        size_t to_read = (size_t)std::min((uintmax_t)buf.size(), remaining);
        file.read(buf.data(), (std::streamsize)to_read);
        std::streamsize got = file.gcount();
        if (got <= 0) break;
        send_all(fd, buf.data(), (size_t)got);
        remaining -= (uintmax_t)got;
    }

    send_line(fd, protocol::MSG_FILE_END);
    std::cout << "[server] sent: " << entry.rel_path
              << " (" << entry.size << " bytes)\n";
}

// Обрабатывает одного клиента
static void handle_client(sock_t fd, const std::string& ip, const fs::path& share_dir) {
    std::cout << "[server] client connected: " << ip << "\n";
    try {
        // Handshake
        std::string hello = recv_line(fd);
        if (hello != protocol::MSG_HELLO) {
            std::cerr << "[server] bad handshake from " << ip << "\n";
            sock_close(fd);
            return;
        }
        send_line(fd, protocol::MSG_HELLO_ACK);

        // Собираем список файлов
        auto files = collect_files(share_dir);
        std::cout << "[server] files to send: " << files.size() << "\n";

        send_line(fd, std::string(protocol::MSG_FILE_COUNT) + " " +
                      std::to_string(files.size()));

        // Отправляем каждый файл
        for (const auto& f : files) {
            send_file(fd, share_dir, f);
        }

        send_line(fd, protocol::MSG_DONE);
        std::cout << "[server] transfer complete for " << ip << "\n";

    } catch (const std::exception& e) {
        std::cerr << "[server] error with " << ip << ": " << e.what() << "\n";
    }
    sock_close(fd);
    std::cout << "[server] client disconnected: " << ip << "\n";
}

int main(int argc, char* argv[]) {
    int port = protocol::DEFAULT_PORT;
    if (argc > 1) port = std::stoi(argv[1]);

    // share/ ищем рядом с бинарником
    fs::path share_dir = fs::current_path() / "share";
    if (argc > 2) share_dir = argv[2];

    if (!fs::exists(share_dir)) {
        std::cerr << "[server] share dir not found: " << share_dir << "\n";
        return 1;
    }

    std::cout << "[server] share dir : " << share_dir << "\n";
    std::cout << "[server] starting on port " << port << "\n";

    try {
        ServerSocket server(port);
        std::cout << "[server] listening...\n";

        while (true) {
            std::string ip;
            sock_t client = server.accept_client(ip);
            std::thread(handle_client, client, ip, share_dir).detach();
        }
    } catch (const std::exception& e) {
        std::cerr << "[server] fatal: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
