#include <iostream>
#include <fstream>
#include <thread>
#include <mutex>
#include <string>
#include <vector>
#include <filesystem>
#include "common/socket.hpp"
#include "common/protocol.hpp"
#include "common/utils.hpp"
#include "common/progress.hpp"

namespace fs = std::filesystem;

static std::mutex g_print_mtx;

static void receive_file(sock_t fd, const fs::path& session_dir,
                         const std::string& rel_path, uintmax_t file_size,
                         int idx, int total) {
    fs::path out_path = session_dir / rel_path;
    fs::create_directories(out_path.parent_path());

    std::string prefix = "[server] [" + std::to_string(idx) + "/" + std::to_string(total) + "]";

    std::ofstream out(out_path, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("cannot create file: " + out_path.string());

    std::vector<char> buf(protocol::BUFFER_SIZE);
    uintmax_t remaining      = file_size;
    uintmax_t received_so_far = 0;

    while (remaining > 0) {
        size_t to_recv = (size_t)std::min((uintmax_t)buf.size(), remaining);
        recv_all(fd, buf.data(), to_recv);
        out.write(buf.data(), (std::streamsize)to_recv);
        remaining       -= to_recv;
        received_so_far += to_recv;

        std::lock_guard<std::mutex> lk(g_print_mtx);
        draw_progress(prefix, rel_path, received_so_far, file_size);
    }

    std::lock_guard<std::mutex> lk(g_print_mtx);
    draw_progress(prefix, rel_path, file_size, file_size);
    end_progress();
}

static void handle_client(sock_t fd, const std::string& ip, const fs::path& receive_dir) {
    {
        std::lock_guard<std::mutex> lk(g_print_mtx);
        std::cout << "[server] client connected: " << ip << "\n";
    }
    try {
        // Handshake
        std::string hello = recv_line(fd);
        if (hello != protocol::MSG_HELLO) {
            std::lock_guard<std::mutex> lk(g_print_mtx);
            std::cerr << "[server] bad handshake from " << ip << "\n";
            sock_close(fd);
            return;
        }
        send_line(fd, protocol::MSG_HELLO_ACK);

        // Имя сессии
        std::string sess_line = recv_line(fd); // SESSION <name>
        std::string sess_name = sess_line.substr(sess_line.find(' ') + 1);
        send_line(fd, protocol::MSG_SESSION_ACK);

        // Создаём папку для этой сессии
        fs::path session_dir = make_session_dir(receive_dir, sess_name);
        {
            std::lock_guard<std::mutex> lk(g_print_mtx);
            std::cout << "[server] session   : " << session_dir.filename().string() << "\n";
        }

        // Количество файлов
        std::string count_line = recv_line(fd);
        int file_count = std::stoi(count_line.substr(count_line.find(' ') + 1));
        {
            std::lock_guard<std::mutex> lk(g_print_mtx);
            std::cout << "[server] files incoming: " << file_count << "\n";
        }

        for (int i = 0; i < file_count; i++) {
            recv_line(fd); // FILE_START

            std::string path_line = recv_line(fd); // PATH <rel>
            std::string rel_path  = path_line.substr(path_line.find(' ') + 1);

            std::string size_line = recv_line(fd); // SIZE <n>
            uintmax_t file_size   = std::stoull(size_line.substr(size_line.find(' ') + 1));

            recv_line(fd); // DATA

            receive_file(fd, session_dir, rel_path, file_size, i + 1, file_count);

            recv_line(fd); // FILE_END
        }

        std::string done = recv_line(fd);
        if (done == protocol::MSG_DONE) {
            send_line(fd, protocol::MSG_DONE_ACK);
            std::lock_guard<std::mutex> lk(g_print_mtx);
            std::cout << "[server] transfer complete: " << session_dir.filename().string()
                      << " from " << ip << "\n";
        }

    } catch (const std::exception& e) {
        std::lock_guard<std::mutex> lk(g_print_mtx);
        std::cerr << "[server] error with " << ip << ": " << e.what() << "\n";
    }
    sock_close(fd);
    {
        std::lock_guard<std::mutex> lk(g_print_mtx);
        std::cout << "[server] client disconnected: " << ip << "\n";
    }
}

int main(int argc, char* argv[]) {
    int port = protocol::DEFAULT_PORT;
    if (argc > 1) port = std::stoi(argv[1]);

    fs::path receive_dir = fs::current_path() / "receive";
    if (argc > 2) receive_dir = argv[2];

    fs::create_directories(receive_dir);

    std::cout << "[server] receive dir : " << receive_dir << "\n";
    std::cout << "[server] starting on port " << port << "\n";

    try {
        ServerSocket server(port);
        std::cout << "[server] listening...\n";

        while (true) {
            std::string ip;
            sock_t client = server.accept_client(ip);
            std::thread(handle_client, client, ip, receive_dir).detach();
        }
    } catch (const std::exception& e) {
        std::cerr << "[server] fatal: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
