#include "pda/assets.h"
#include "pda/crc32.h"
#include <cstring>
#include <vector>

namespace pda {
namespace {
constexpr size_t fixed = 24, entry = 16;
uint32_t u32(const uint8_t *p) { return p[0] | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
}
bool Assets::open(const uint8_t *data, size_t capacity) {
    data_ = nullptr; size_ = 0; parts_ = 0;
    if (!data || capacity < fixed || memcmp(data, "PDAA", 4) || u32(data + 4) != assetsFormat) return false;
    const size_t size = u32(data + 8); const uint32_t parts = u32(data + 16);
    if (size > capacity || !parts || parts > 64 || fixed + parts * entry > size) return false;
    std::vector<uint8_t> header(data, data + fixed - 4); header.insert(header.end(), data + fixed, data + fixed + parts * entry);
    if (crc32(header.data(), header.size()) != u32(data + 20)) return false;
    for (uint32_t i = 0; i < parts; ++i) {
        const auto *p = data + fixed + i * entry; const uint32_t offset = u32(p + 8), bytes = u32(p + 12);
        if (offset % 16 || offset < fixed + parts * entry || offset > size || bytes > size - offset) return false;
    }
    data_ = data; size_ = size; parts_ = parts; return true;
}
bool Assets::verify() const {
    if (!data_) return false;
    const size_t start = fixed + parts_ * entry;
    return crc32(data_ + start, size_ - start) == u32(data_ + 12);
}
const uint8_t *Assets::part(const char *name, size_t &size) const {
    size = 0;
    for (unsigned i = 0; i < parts_; ++i) {
        const auto *p = data_ + fixed + i * entry;
        if (strncmp(reinterpret_cast<const char *>(p), name, 8)) continue;
        size = u32(p + 12); return data_ + u32(p + 8);
    }
    return nullptr;
}
}
