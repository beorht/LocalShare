#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <cstdint>
#include <filesystem>
#include "common/socket.hpp"
#include "common/protocol.hpp"
#include "common/progress.hpp"

namespace fs = std::filesystem;

// Принимает один файл и сохраняет на диск
static void receive_file(sock_t fd, const fs::path& dest_dir,
                         const std::string& rel_path, uintmax_t file_size,
                         int idx, int total) {
    fs::path out_path = dest_dir / rel_path;
    fs::create_directories(out_path.parent_path());

    std::string prefix = "[client] [" + std::to_string(idx) + "/" + std::to_string(total) + "]";

    // Пропускаем если файл уже есть и размер совпадает — всё равно дренируем сокет
    if (fs::exists(out_path) && fs::file_size(out_path) == file_size) {
        std::cout << "[client] skip (same size): " << rel_path << "\n";
        std::vector<char> buf(protocol::BUFFER_SIZE);
        uintmax_t remaining = file_size;
        while (remaining > 0) {
            size_t to_recv = (size_t)std::min((uintmax_t)buf.size(), remaining);
            recv_all(fd, buf.data(), to_recv);
            remaining -= to_recv;
        }
        return;
    }

    std::ofstream out(out_path, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("cannot create file: " + out_path.string());

    std::vector<char> buf(protocol::BUFFER_SIZE);
    uintmax_t remaining    = file_size;
    uintmax_t received_so_far = 0;

    while (remaining > 0) {
        size_t to_recv = (size_t)std::min((uintmax_t)buf.size(), remaining);
        recv_all(fd, buf.data(), to_recv);
        out.write(buf.data(), (std::streamsize)to_recv);
        remaining      -= to_recv;
        received_so_far += to_recv;

        draw_progress(prefix, rel_path, received_so_far, file_size);
    }

    draw_progress(prefix, rel_path, file_size, file_size);
    end_progress();
}

int main(int argc, char* argv[]) {
    std::string host = "127.0.0.1";
    int port = protocol::DEFAULT_PORT;

    if (argc > 1) host = argv[1];
    if (argc > 2) port = std::stoi(argv[2]);

    fs::path dest_dir = fs::current_path();

    std::cout << "[client] connecting to " << host << ":" << port << "\n";
    std::cout << "[client] destination : " << dest_dir << "\n";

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

        std::string count_line = recv_line(sock.fd());
        int file_count = std::stoi(count_line.substr(count_line.find(' ') + 1));
        std::cout << "[client] files incoming: " << file_count << "\n";

        for (int i = 0; i < file_count; i++) {
            recv_line(sock.fd()); // FILE_START

            std::string path_line = recv_line(sock.fd()); // PATH <rel>
            std::string rel_path  = path_line.substr(path_line.find(' ') + 1);

            std::string size_line = recv_line(sock.fd()); // SIZE <n>
            uintmax_t file_size   = std::stoull(size_line.substr(size_line.find(' ') + 1));

            recv_line(sock.fd()); // DATA

            receive_file(sock.fd(), dest_dir, rel_path, file_size, i + 1, file_count);

            recv_line(sock.fd()); // FILE_END
        }

        std::string done = recv_line(sock.fd());
        if (done == protocol::MSG_DONE)
            std::cout << "[client] all done\n";

    } catch (const std::exception& e) {
        std::cerr << "[client] error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
