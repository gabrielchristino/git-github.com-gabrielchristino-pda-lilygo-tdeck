#pragma once
#include <stddef.h>
#include <stdint.h>

namespace pda {
// The map lives in its own partition, apart from the two copies of the
// firmware (docs/OTA.md). Change this number when a firmware can no longer
// read the older file.
// tools/assets/build_assets.py and tools/version.py read it from here.
constexpr uint32_t assetsFormat = 1;

/* Little endian: "PDAA", u32 format, u32 file size, u32 CRC of what follows the
 * header, u32 parts, u32 CRC of the header without this field, then for each
 * part char name[8], u32 offset, u32 size. Parts start at multiples of 16. */
class Assets {
public:
    // Keeps pointing to data. False, and no parts, when the file is not usable.
    bool open(const uint8_t *data, size_t capacity);
    bool verify() const; // Reads the whole file.
    const uint8_t *part(const char *name, size_t &size) const;
    template<class T> const T *table(const char *name, size_t &count) const {
        size_t size = 0; const auto *data = part(name, size);
        count = data && size % sizeof(T) == 0 ? size / sizeof(T) : 0;
        return count ? reinterpret_cast<const T *>(data) : nullptr;
    }
    size_t size() const { return size_; }
    // Tells one file from another: the header has the CRC of the rest. 0 without a file.
    uint32_t id() const { return data_ ? word(20) : 0; }
    uint32_t bodyCrc() const { return data_ ? word(12) : 0; }
    size_t bodyStart() const { return 24 + 16 * size_t(parts_); }
private:
    uint32_t word(size_t at) const { return data_[at] | uint32_t(data_[at + 1]) << 8 | uint32_t(data_[at + 2]) << 16 | uint32_t(data_[at + 3]) << 24; }
    const uint8_t *data_ = nullptr;
    size_t size_ = 0; unsigned parts_ = 0;
};
}
