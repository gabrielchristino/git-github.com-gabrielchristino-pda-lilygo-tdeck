#pragma once
// Flash as it is: erased in sectors, written only where it was erased. "left"
// operations from now the power fails, in the middle of one.
#include "pda/map_update.h"
#include <algorithm>
#include <vector>
struct PowerCut {};
struct FakeFlash : pda::FlashArea {
    std::vector<uint8_t> data; long *left = nullptr; bool rough = false;
    explicit FakeFlash(size_t n) : data(n, 0xFF) {}
    size_t size() const override { return data.size(); }
    bool cut() { return left && (*left)-- == 0; }
    bool inside(size_t at, size_t n) { if (at + n <= data.size()) return true; rough = true; return false; }
    bool read(size_t at, uint8_t *out, size_t n) override { if (!inside(at, n)) return false; std::copy(data.begin() + long(at), data.begin() + long(at + n), out); return true; }
    bool write(size_t at, const uint8_t *in, size_t n) override {
        if (!inside(at, n)) return false;
        const bool fails = cut(); if (fails) n /= 2;
        for (size_t i = 0; i < n; ++i) { if (data[at + i] != 0xFF) rough = true; data[at + i] &= in[i]; }
        if (fails) throw PowerCut();
        return true;
    }
    bool erase(size_t at, size_t n) override {
        if (!inside(at, n) || at % 4096 || n % 4096) { rough = true; return false; }
        const bool fails = cut(); std::fill_n(data.begin() + long(at), fails ? n / 2 : n, uint8_t(0xFF));
        if (fails) throw PowerCut();
        return true;
    }
};
