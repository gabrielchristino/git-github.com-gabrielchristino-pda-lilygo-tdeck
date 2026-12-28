#pragma once
// The file of the assets partition, built by tools/assets/build_assets.py.
#include "pda/assets.h"
#include <cassert>
#include <fstream>
#include <iterator>
#include <vector>
inline const pda::Assets &testAssets() {
    static std::vector<uint8_t> data; static pda::Assets assets;
    if (data.empty()) {
        std::ifstream file("build/assets.bin", std::ios::binary); data.assign(std::istreambuf_iterator<char>(file), {});
        const bool opened = assets.open(data.data(), data.size()); assert(opened); (void)opened;
    }
    return assets;
}
