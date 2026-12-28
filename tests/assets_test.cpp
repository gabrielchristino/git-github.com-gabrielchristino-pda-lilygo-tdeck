// The tables written by tools/assets/build_assets.py against the same tables
// compiled here, and files that must be refused.
#include "pda/crc32.h"
#include "pda/map.h"
#include "pda/flash_strings.h"
#include "load_assets.h"
#include <cstdio>
#include <cstring>
namespace reference {
using namespace pda; using namespace pda::maps;
#pragma pack(push, 1)
struct AddressStreet { FlashOffset24 name,first; uint16_t count; };
struct AddressRange { FlashOffset24 first; uint8_t count; uint16_t postcode; };
#pragma pack(pop)
#include "../src/core/map_data.inc"
#include "../src/core/map_addresses.inc"
}
template<class T, size_t N> void same(const char *name, const T (&table)[N]) {
    size_t size = 0; const auto *data = testAssets().part(name, size);
    assert(data && size == sizeof(table) && uintptr_t(data) % alignof(T) == 0 && !memcmp(data, table, size));
}
int main() {
    using namespace reference;
    const auto &assets = testAssets(); assert(assets.verify());
    same("points", reference::points); same("features", reference::features); same("names", mapNamesData); same("nameblk", mapNamesBlocks);
    same("cells", reference::spatialCells); same("ids", reference::spatialIds); same("streets", addressStreets); same("anames", addressNamesData);
    same("anameblk", addressNamesBlocks); same("postcode", addressPostcodes); same("ranges", addressRanges); same("anchors", addressAnchors);
    size_t count = 0; const auto *meta = assets.table<int32_t>("meta", count);
    assert(count == 11 && meta[2] == reference::coverage.minX && meta[3] == reference::coverage.minY && meta[4] == reference::coverage.maxX &&
        meta[5] == reference::coverage.maxY && meta[6] == reference::gridMeters && meta[7] == reference::gridColumns && meta[8] == reference::gridRows &&
        size_t(meta[9]) == mapNames.count && size_t(meta[10]) == addressNames.count);
    assert(!assets.part("nothing", count) && !count);
    size_t emoji = 0; const auto *pictures = assets.part("emoji", emoji); assert(pictures && !memcmp(pictures, "EMJ1", 4));

    std::ifstream file("build/assets.bin", std::ios::binary); std::vector<uint8_t> good((std::istreambuf_iterator<char>(file)), {});
    pda::Assets other; const std::vector<uint8_t> blank(4096, 0xff);
    assert(!other.open(nullptr, 0) && !other.open(blank.data(), blank.size()) && !other.open(good.data(), good.size() - 1) && !other.verify());
    for (size_t at : {0u, 4u, 8u, 16u, 20u, 30u, 40u}) { auto bad = good; bad[at] ^= 1; assert(!other.open(bad.data(), bad.size())); }
    good[good.size() / 2] ^= 1; assert(other.open(good.data(), good.size()) && !other.verify()); // Found by the whole check only.
    puts("assets_test OK");
}
