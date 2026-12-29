#pragma once
#include "pda/update.h"
#include <stddef.h>
#include <stdint.h>

namespace pda {
// A partition, erased in sectors.
class FlashArea {
public:
    virtual ~FlashArea() = default;
    virtual size_t size() const = 0;
    virtual bool read(size_t offset, uint8_t *data, size_t size) = 0;
    virtual bool write(size_t offset, const uint8_t *data, size_t size) = 0;
    virtual bool erase(size_t offset, size_t size) = 0;
};
/* A new assets.bin from the phone. There is one assets partition, in use, so the
 * file waits elsewhere until all of it is checked: first in the copy of the system
 * that is not running, then at the end of the assets partition, after the map in
 * use. install() copies it at the next start and only reads from there: cut by a
 * power failure, it simply runs again. (docs/OTA.md) */
class MapUpdate : public UpdateTarget {
public:
    enum : size_t { sector = 4096, stride = 65536 }; // Whole 64 KiB blocks erase faster.
    MapUpdate(FlashArea &assets, FlashArea &spare) : assets_(assets), spare_(spare) {}
    void setUsed(size_t bytes) { used_ = bytes; } // The map in use, from the start of the partition.
    size_t capacity() override;
    bool begin(size_t size) override;
    bool write(const uint8_t *data, size_t size) override;
    bool finish() override;
    void cancel() override {}
    uint32_t id() const { return id_; } // Of the last file checked: Assets::id().
    bool waiting(size_t size, uint32_t id); // Is this file still whole where it waits?
    bool install(size_t size, uint32_t id, void (*progress)(int percent));
private:
    FlashArea &assets_, &spare_;
    size_t used_ = 0, size_ = 0, done_ = 0; uint32_t id_ = 0;
    size_t tail() const; // Where the part that does not fit in spare_ starts.
    FlashArea &place(size_t &offset);
    bool check(bool installed);
};
}
