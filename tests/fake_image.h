#pragma once
// The start of a firmware image, as tools/version.py leaves it.
#include <cstring>
#include <string>
inline std::string fakeImage(size_t size, const std::string &version, const std::string &project = "pda-os", uint8_t assets = 1, uint8_t chip = 9) {
    std::string out(size, '\0'); for (size_t i = 0; i < size; ++i) out[i] = char(i * 31 + i / 256);
    memset(&out[0], 0, 32 + 256); out[0] = char(0xE9); out[12] = char(chip);
    out[32] = 0x32; out[33] = 0x54; out[34] = char(0xCD); out[35] = char(0xAB);
    out.replace(48, version.size(), version); out.replace(80, project.size(), project); out[32 + 176] = char(assets); return out;
}
