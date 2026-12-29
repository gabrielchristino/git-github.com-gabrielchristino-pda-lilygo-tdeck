#include "pda/map_update.h"
#include "pda/assets.h"
#include "pda/crc32.h"
#include <algorithm>
#include <cstring>
#include <vector>

namespace pda {
namespace {
size_t up(size_t n) { return (n + MapUpdate::sector - 1) / MapUpdate::sector * MapUpdate::sector; }
size_t down(size_t n) { return n / MapUpdate::sector * MapUpdate::sector; }
}
size_t MapUpdate::capacity() {
    const size_t total = assets_.size() + spare_.size();
    // What waits in the assets partition must not touch the map in use nor the place of the new one.
    return std::min({assets_.size(), down(total - up(used_)), down(total / 2)});
}
size_t MapUpdate::tail() const { return assets_.size() - (size_ > spare_.size() ? up(size_ - spare_.size()) : 0); }
FlashArea &MapUpdate::place(size_t &offset) {
    if (offset < spare_.size()) return spare_;
    offset = tail() + offset - spare_.size(); return assets_;
}
bool MapUpdate::begin(size_t size) { if (size > capacity()) return false; size_ = size; done_ = 0; id_ = 0; return true; }
bool MapUpdate::write(const uint8_t *data, size_t size) {
    if (size > size_ - done_) return false;
    while (size) {
        // Erased on the way: all at once would stop the device for seconds.
        size_t at = done_; auto &area = place(at); const size_t n = std::min(size, size_t(sector - done_ % sector));
        if (done_ % sector == 0 && !area.erase(at, sector)) return false;
        if (!area.write(at, data, n)) return false;
        done_ += n; data += n; size -= n;
    }
    return true;
}
bool MapUpdate::check(bool installed) {
    std::vector<uint8_t> buffer(sector); Assets file; uint32_t crc = 0, expected = 0; id_ = 0;
    for (size_t offset = 0; offset < size_; offset += sector) {
        size_t at = offset, skip = 0; auto &area = installed ? assets_ : place(at); const size_t n = std::min(size_t(sector), size_ - offset);
        if (!area.read(at, buffer.data(), n)) return false;
        if (!offset) {
            // open() reads the header and the list of parts only, which fit in one sector.
            if (!file.open(buffer.data(), size_) || file.size() != size_) return false;
            skip = file.bodyStart(); expected = file.bodyCrc(); if (skip > n) return false;
        }
        crc = crc32(buffer.data() + skip, n - skip, crc);
        if (!offset) id_ = file.id();
    }
    if (size_ && crc == expected) return true;
    id_ = 0; return false;
}
bool MapUpdate::finish() { return done_ == size_ && check(false); }
bool MapUpdate::waiting(size_t size, uint32_t id) {
    if (!size || size > assets_.size() || size > (assets_.size() + spare_.size()) / 2) return false;
    size_ = done_ = size; return check(false) && id_ == id;
}
bool MapUpdate::install(size_t size, uint32_t id, void (*progress)(int)) {
    if (!waiting(size, id)) return false;
    std::vector<uint8_t> fresh(sector), old(sector);
    for (size_t block = 0; block < size_; block += stride) {
        if (progress) progress(int(uint64_t(block) * 100 / size_));
        const size_t end = std::min(size_, block + stride); bool same = true;
        for (size_t offset = block; same && offset < end; offset += sector) {
            size_t at = offset; auto &area = place(at); const size_t n = std::min(size_t(sector), end - offset);
            if (!area.read(at, fresh.data(), n) || !assets_.read(offset, old.data(), n)) return false;
            same = !memcmp(fresh.data(), old.data(), n);
        }
        if (same) continue; // Already there: an installation cut short goes on from here.
        if (!assets_.erase(block, up(end) - block)) return false;
        for (size_t offset = block; offset < end; offset += sector) {
            size_t at = offset; auto &area = place(at); const size_t n = std::min(size_t(sector), end - offset);
            if (!area.read(at, fresh.data(), n) || !assets_.write(offset, fresh.data(), n)) return false;
        }
    }
    return check(true) && id_ == id;
}
}
