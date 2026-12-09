#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace door {
constexpr unsigned maxAttempts = 3;
constexpr unsigned releasePolls = 7;

class CardPresence {
    unsigned misses = releasePolls;

public:
    bool observe(bool found) {
        if (!found) {
            if (misses < releasePolls) ++misses;
            return false;
        }
        const bool newTap = misses == releasePolls;
        misses = 0;
        return newTap;
    }
};

inline void encodeHex(const uint8_t* bytes, std::size_t count, char* out) {
    constexpr char hex[] = "0123456789ABCDEF";
    for (std::size_t i = 0; i < count; ++i) {
        *out++ = hex[bytes[i] >> 4];
        *out++ = hex[bytes[i] & 15];
    }
    *out = 0;
}

inline void formatUuid(uint8_t (&bytes)[16], char (&uuid)[37]) {
    bytes[6] = (bytes[6] & 0x0F) | 0x40;
    bytes[8] = (bytes[8] & 0x3F) | 0x80;
    char hex[33];
    encodeHex(bytes, sizeof(bytes), hex);
    std::snprintf(uuid, sizeof(uuid), "%.8s-%.4s-%.4s-%.4s-%.12s",
                  hex, hex + 8, hex + 12, hex + 16, hex + 20);
}

inline bool retry(int status, unsigned attempts) {
    return attempts < maxAttempts && (status <= 0 || status == 429 ||
                                      (status >= 500 && status < 600));
}
}
