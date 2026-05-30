#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace crc32_detail {
    inline const uint32_t* table() {
        static const std::array<uint32_t, 256> t = [](){
            std::array<uint32_t, 256> arr{};
            for (uint32_t i = 0; i < 256; i++) {
                uint32_t c = i;
                for (int k = 0; k < 8; k++)
                    c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
                arr[i] = c;
            }
            return arr;
        }();
        return t.data();
    }
}

inline uint32_t crc32_init() { return 0xFFFFFFFFu; }

inline uint32_t crc32_update(uint32_t crc, const char* buf, size_t len) {
    const uint32_t* t = crc32_detail::table();
    for (size_t i = 0; i < len; i++)
        crc = t[(crc ^ (unsigned char)buf[i]) & 0xFF] ^ (crc >> 8);
    return crc;
}

inline uint32_t crc32_final(uint32_t crc) { return crc ^ 0xFFFFFFFFu; }
