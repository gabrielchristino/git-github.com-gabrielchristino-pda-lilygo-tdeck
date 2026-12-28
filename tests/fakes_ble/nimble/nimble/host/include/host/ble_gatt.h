#pragma once
#include "ble_hs_mbuf.h"
#include "NimBLEDevice.h"
namespace bleTest {
struct Report { uint16_t connection,attribute; std::vector<uint8_t> value; };
extern std::vector<Report> reports;
}
inline int ble_gattc_notify_custom(uint16_t connection,uint16_t attribute,os_mbuf *buffer) {
    bleTest::reports.push_back({connection,attribute,buffer->value});
    bleTest::events.push_back("release/report"); delete buffer; return 0;
}
inline int ble_att_mtu(uint16_t) { return 131; }
