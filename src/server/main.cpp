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
