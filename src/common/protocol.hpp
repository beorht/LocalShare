#pragma once
#include <string>

namespace protocol {
    constexpr int DEFAULT_PORT = 8080;
    constexpr int BUFFER_SIZE  = 65536;

    // Сообщения протокола
    constexpr const char* MSG_HELLO       = "HELLO";
    constexpr const char* MSG_HELLO_ACK   = "HELLO_ACK";
    constexpr const char* MSG_SESSION     = "SESSION";
    constexpr const char* MSG_SESSION_ACK = "SESSION_ACK";
    constexpr const char* MSG_FILE_COUNT  = "FILE_COUNT";
    constexpr const char* MSG_FILE_START  = "FILE_START";
    constexpr const char* MSG_PATH        = "PATH";
    constexpr const char* MSG_SIZE        = "SIZE";
    constexpr const char* MSG_DATA        = "DATA";
    constexpr const char* MSG_FILE_END    = "FILE_END";
    constexpr const char* MSG_DONE        = "DONE";
    constexpr const char* MSG_DONE_ACK    = "DONE_ACK";
    constexpr const char* MSG_CHECKSUM      = "CHECKSUM";
    constexpr const char* MSG_CHECKSUM_OK   = "CHECKSUM_OK";
    constexpr const char* MSG_CHECKSUM_FAIL = "CHECKSUM_FAIL";
}
