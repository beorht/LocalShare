#pragma once

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    using sock_t = SOCKET;
    constexpr sock_t INVALID_SOCK = INVALID_SOCKET;
    inline void sock_close(sock_t s) { closesocket(s); }
    inline bool sock_valid(sock_t s) { return s != INVALID_SOCKET; }
    inline void sock_init()    { WSADATA w; WSAStartup(MAKEWORD(2,2), &w); }
    inline void sock_cleanup() { WSACleanup(); }
#else
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <unistd.h>
    #include <netdb.h>
    using sock_t = int;
    constexpr sock_t INVALID_SOCK = -1;
    inline void sock_close(sock_t s) { close(s); }
    inline bool sock_valid(sock_t s) { return s >= 0; }
    inline void sock_init()    {}
    inline void sock_cleanup() {}
#endif

#include <string>
#include <stdexcept>

// ---------- примитивы отправки/приёма ----------

inline void send_line(sock_t s, const std::string& line) {
    std::string msg = line + "\n";
    if (send(s, msg.c_str(), (int)msg.size(), 0) <= 0)
        throw std::runtime_error("send_line failed");
}

inline std::string recv_line(sock_t s) {
    std::string result;
    char c = 0;
    while (true) {
        int n = recv(s, &c, 1, 0);
        if (n <= 0) break;
        if (c == '\n') break;
        if (c != '\r') result += c;
    }
    return result;
}

inline void send_all(sock_t s, const char* buf, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        int n = send(s, buf + sent, (int)(len - sent), 0);
        if (n <= 0) throw std::runtime_error("send_all failed");
        sent += n;
    }
}

inline void recv_all(sock_t s, char* buf, size_t len) {
    size_t got = 0;
    while (got < len) {
        int n = recv(s, buf + got, (int)(len - got), 0);
        if (n <= 0) throw std::runtime_error("recv_all failed");
        got += n;
    }
}

// ---------- серверный сокет ----------

class ServerSocket {
public:
    explicit ServerSocket(int port) {
        sock_init();
        fd_ = socket(AF_INET, SOCK_STREAM, 0);
        if (!sock_valid(fd_)) throw std::runtime_error("socket() failed");

        int opt = 1;
        setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, (const char*)&opt, sizeof(opt));

        sockaddr_in addr{};
        addr.sin_family      = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port        = htons((unsigned short)port);

        if (bind(fd_, (sockaddr*)&addr, sizeof(addr)) < 0)
            throw std::runtime_error("bind() failed on port " + std::to_string(port));

        if (listen(fd_, 10) < 0)
            throw std::runtime_error("listen() failed");
    }

    ~ServerSocket() {
        sock_close(fd_);
        sock_cleanup();
    }

    // Блокирует до нового подключения, возвращает дескриптор клиента
    sock_t accept_client(std::string& client_ip) {
        sockaddr_in addr{};
        socklen_t len = sizeof(addr);
        sock_t client = accept(fd_, (sockaddr*)&addr, &len);
        if (!sock_valid(client)) throw std::runtime_error("accept() failed");
        client_ip = inet_ntoa(addr.sin_addr);
        return client;
    }

private:
    sock_t fd_;
};

// ---------- клиентский сокет ----------

class ClientSocket {
public:
    ClientSocket(const std::string& host, int port) {
        sock_init();
        fd_ = socket(AF_INET, SOCK_STREAM, 0);
        if (!sock_valid(fd_)) throw std::runtime_error("socket() failed");

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port   = htons((unsigned short)port);

        // Поддержка как IP-адреса, так и hostname
        struct hostent* he = gethostbyname(host.c_str());
        if (!he) throw std::runtime_error("host not found: " + host);
        addr.sin_addr = *(struct in_addr*)he->h_addr;

        if (connect(fd_, (sockaddr*)&addr, sizeof(addr)) < 0)
            throw std::runtime_error("connect() failed to " + host + ":" + std::to_string(port));
    }

    ~ClientSocket() {
        sock_close(fd_);
        sock_cleanup();
    }

    sock_t fd() const { return fd_; }

private:
    sock_t fd_;
};
