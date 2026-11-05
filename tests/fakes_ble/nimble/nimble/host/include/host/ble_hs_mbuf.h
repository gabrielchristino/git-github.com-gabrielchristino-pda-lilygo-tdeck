#pragma once
#include <stdint.h>
#include <vector>
struct os_mbuf { std::vector<uint8_t> value; };
namespace bleTest { extern bool allocationFail; }
inline os_mbuf *ble_hs_mbuf_from_flat(const void *data,size_t length) {
    if(bleTest::allocationFail) return nullptr;
    auto *buffer=new os_mbuf;
    const auto *bytes=static_cast<const uint8_t *>(data);
    buffer->value.assign(bytes,bytes+length); return buffer;
}
