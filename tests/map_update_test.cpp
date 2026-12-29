// A map from the phone: where it waits, what is refused, and the power failing
// at every step of the installation.
#include "pda/assets.h"
#include "pda/crc32.h"
#include "fake_flash.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
using namespace pda;
static int checks = 0;
#define check(x) do { ++checks; if (!(x)) { printf("line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
using Bytes = std::vector<uint8_t>;
static void put(Bytes &b, size_t at, uint32_t v) { for (int i = 0; i < 4; ++i) b[at + size_t(i)] = uint8_t(v >> (8 * i)); }
static Bytes file(size_t size, unsigned seed) {
    Bytes b(size); uint32_t x = seed * 2654435761u + 1; for (auto &c : b) { x = x * 1664525 + 1013904223; c = uint8_t(x >> 24); }
    memcpy(b.data(), "PDAA", 4); put(b, 4, assetsFormat); put(b, 8, uint32_t(size)); put(b, 16, 1);
    memcpy(&b[24], "all\0\0\0\0\0", 8); put(b, 32, 48); put(b, 36, uint32_t(size - 48));
    put(b, 12, crc32(&b[40], size - 40)); Bytes head(b.begin(), b.begin() + 20); head.insert(head.end(), b.begin() + 24, b.begin() + 40);
    put(b, 20, crc32(head.data(), head.size())); return b;
}
static uint32_t idOf(const Bytes &b) { Assets a; check(a.open(b.data(), b.size()) && a.verify()); return a.id(); }
static bool holds(const FakeFlash &flash, const Bytes &b) { return std::equal(b.begin(), b.end(), flash.data.begin()); }
static bool send(MapUpdate &map, const Bytes &b, size_t block = 1531) {
    if (!map.begin(b.size())) return false;
    for (size_t at = 0; at < b.size(); at += block) if (!map.write(&b[at], std::min(block, b.size() - at))) return false;
    return map.finish();
}
int main() {
    check(crc32(reinterpret_cast<const uint8_t *>("6789"), 4, crc32(reinterpret_cast<const uint8_t *>("12345"), 5)) == 0xCBF43926u);
    // A small device: 640 KiB of assets and 256 KiB of spare.
    const size_t A = 640 * 1024, S = 256 * 1024; const Bytes old = file(400001, 1), fresh = file(430007, 2), little = file(30000, 3);
    auto device = [&](FakeFlash &assets) { std::copy(old.begin(), old.end(), assets.data.begin()); };
    {
        FakeFlash assets(A), spare(S); device(assets); MapUpdate map(assets, spare); map.setUsed(old.size());
        check(map.capacity() == 448 * 1024); map.setUsed(600 * 1024); check(map.capacity() == 296 * 1024); map.setUsed(old.size());
        check(!map.begin(map.capacity() + 1));
        check(send(map, fresh) && map.id() == idOf(fresh) && holds(assets, old)); // The map in use is whole until the restart.
        MapUpdate again(assets, spare); check(!again.waiting(fresh.size(), 5) && !again.waiting(fresh.size() - 1, idOf(fresh)) && !again.waiting(0, 0) && !again.waiting(size_t(-1), 1));
        check(again.install(fresh.size(), idOf(fresh), nullptr) && holds(assets, fresh) && !assets.rough && !spare.rough);
        // Over a used flash, a smaller one, then the largest.
        map.setUsed(fresh.size()); check(send(map, little, 4096) && holds(assets, fresh) && map.install(little.size(), idOf(little), nullptr) && holds(assets, little));
        map.setUsed(little.size()); const Bytes most = file(map.capacity(), 4);
        check(send(map, most) && holds(assets, little) && map.install(most.size(), idOf(most), nullptr) && holds(assets, most) && !assets.rough && !spare.rough);
    }
    { // Damage on the way or while it waits: refused, and the map in use stays.
        FakeFlash assets(A), spare(S); device(assets); MapUpdate map(assets, spare); map.setUsed(old.size());
        for (size_t at : {size_t(0), size_t(5), size_t(21), size_t(30), size_t(5000), S + 100, fresh.size() - 1}) { auto bad = fresh; bad[at] ^= 1; check(!send(map, bad) && holds(assets, old)); }
        check(map.begin(fresh.size()) && map.write(fresh.data(), 9000) && !map.finish() && !map.write(fresh.data(), fresh.size()));
        check(send(map, fresh)); spare.data[70000] ^= 4; check(!map.install(fresh.size(), idOf(fresh), nullptr) && holds(assets, old));
    }
    // The power fails at every operation of the installation, and once more in the next one.
    FakeFlash ready(A), waiting(S); device(ready); { MapUpdate map(ready, waiting); map.setUsed(old.size()); check(send(map, fresh)); }
    long steps = 0;
    for (;; ++steps) {
        FakeFlash assets = ready, spare = waiting; bool failed = false;
        for (long first : {steps, steps / 2 + 1}) {
            long left = first; assets.left = &left; MapUpdate map(assets, spare);
            try { check(map.install(fresh.size(), idOf(fresh), nullptr)); } catch (const PowerCut &) { failed = true; }
        }
        assets.left = nullptr; MapUpdate map(assets, spare); check(map.install(fresh.size(), idOf(fresh), nullptr) && holds(assets, fresh) && !assets.rough);
        if (!failed) break;
    }
    check(steps > 100);
    // The real one, over the file that also had the emoji.
    std::ifstream in("build/assets.bin", std::ios::binary); const Bytes real((std::istreambuf_iterator<char>(in)), {}); check(!real.empty());
    FakeFlash assets(0x680000), spare(0x300000); MapUpdate map(assets, spare); map.setUsed(5555051); check(map.capacity() == 4403200 && real.size() <= map.capacity());
    check(send(map, real, 1536) && map.install(real.size(), idOf(real), nullptr) && holds(assets, real) && !assets.rough && !spare.rough);
    map.setUsed(real.size()); check(map.capacity() == 0x4C0000);
    printf("map update: %d checks OK, power cut at %ld steps\n", checks, steps);
}
