#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <cstdint>
#include <filesystem>
#include "common/socket.hpp"
#include "common/protocol.hpp"
#include "common/utils.hpp"
#include "common/progress.hpp"

namespace fs = std::filesystem;

static void send_file(sock_t fd, const fs::path& root, const FileEntry& entry,
                      int idx, int total) {
    fs::path full_path = root / entry.rel_path;

    std::ifstream file(full_path, std::ios::binary);
    if (!file) {
        std::cerr << "[client] cannot open: " << full_path << "\n";
        return;
    }

    std::string prefix = "[client] [" + std::to_string(idx) + "/" + std::to_string(total) + "]";

    send_line(fd, protocol::MSG_FILE_START);
    send_line(fd, std::string(protocol::MSG_PATH) + " " + entry.rel_path);
    send_line(fd, std::string(protocol::MSG_SIZE) + " " + std::to_string(entry.size));
    send_line(fd, protocol::MSG_DATA);

    std::vector<char> buf(protocol::BUFFER_SIZE);
    uintmax_t remaining   = entry.size;
    uintmax_t sent_so_far = 0;

    while (remaining > 0) {
        size_t to_read = (size_t)std::min((uintmax_t)buf.size(), remaining);
        file.read(buf.data(), (std::streamsize)to_read);
        std::streamsize got = file.gcount();

        if (got <= 0) break;

        send_all(fd, buf.data(), (size_t)got);
        remaining   -= (uintmax_t)got;
        sent_so_far += (uintmax_t)got;

        draw_progress(prefix, entry.rel_path, sent_so_far, entry.size);
    }

    draw_progress(prefix, entry.rel_path, entry.size, entry.size);
    end_progress();

    send_line(fd, protocol::MSG_FILE_END);
}

int main(int argc, char* argv[]) {
    if (argc < 5) {
        std::cerr << "usage: client <host> <port> <path> <session_name>\n";
        return 1;
    }

    std::string host       = argv[1];
    int         port       = std::stoi(argv[2]);
    fs::path    send_dir   = argv[3];
    std::string sess_name  = argv[4];

    if (!fs::exists(send_dir) || !fs::is_directory(send_dir)) {
        std::cerr << "[client] path not found: " << send_dir << "\n";
        return 1;
    }

    auto files = collect_files(send_dir);
    if (files.empty()) {
        std::cerr << "[client] no files in: " << send_dir << "\n";
        return 1;
    }

    std::cout << "[client] connecting to " << host << ":" << port << "\n";
    std::cout << "[client] source      : " << send_dir << "\n";
    std::cout << "[client] session     : " << sess_name << "\n";
    std::cout << "[client] files to send: " << files.size() << "\n";

    try {
        ClientSocket sock(host, port);
        std::cout << "[client] connected\n";

        // Handshake
        send_line(sock.fd(), protocol::MSG_HELLO);
        std::string ack = recv_line(sock.fd());
        if (ack != protocol::MSG_HELLO_ACK) {
            std::cerr << "[client] bad ack: " << ack << "\n";
            return 1;
        }
        std::cout << "[client] handshake OK\n";

        // Сессия
        send_line(sock.fd(), std::string(protocol::MSG_SESSION) + " " + sess_name);
        std::string sess_ack = recv_line(sock.fd());
        if (sess_ack != protocol::MSG_SESSION_ACK) {
            std::cerr << "[client] bad session ack: " << sess_ack << "\n";
            return 1;
        }

        // Количество файлов
        send_line(sock.fd(), std::string(protocol::MSG_FILE_COUNT) + " " +
                             std::to_string(files.size()));

        int total = (int)files.size();
        for (int i = 0; i < total; i++) {
            send_file(sock.fd(), send_dir, files[i], i + 1, total);
        }

        send_line(sock.fd(), protocol::MSG_DONE);
        std::string done_ack = recv_line(sock.fd());
        if (done_ack == protocol::MSG_DONE_ACK)
            std::cout << "[client] all done\n";

    } catch (const std::exception& e) {
        std::cerr << "[client] error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
