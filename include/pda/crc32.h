#pragma once
#include <stddef.h>
#include <stdint.h>
namespace pda {
// before: the CRC of the bytes that come before these.
inline uint32_t crc32(const uint8_t *data, size_t length, uint32_t before = 0) {
    uint32_t value = ~before;
    for (size_t i = 0; i < length; ++i) {
        value ^= data[i];
        for (int bit = 0; bit < 8; ++bit) value = (value >> 1) ^ (0xEDB88320u & (0u - (value & 1u)));
    }
    return ~value;
}
}
