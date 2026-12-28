#pragma once
#include <stddef.h>
#include <stdint.h>
namespace pda {
inline uint32_t crc32(const uint8_t *data, size_t length) {
    uint32_t value = 0xFFFFFFFF;
    for (size_t i = 0; i < length; ++i) {
        value ^= data[i];
        for (int bit = 0; bit < 8; ++bit) value = (value >> 1) ^ (0xEDB88320u & (0u - (value & 1u)));
    }
    return ~value;
}
}
