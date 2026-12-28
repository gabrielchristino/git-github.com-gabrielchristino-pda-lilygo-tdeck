#pragma once
#include "ble_hs_mbuf.h"
#include "NimBLEDevice.h"
struct ble_gap_upd_params { uint16_t itvl_min,itvl_max,latency,supervision_timeout,min_ce_len,max_ce_len; };
namespace bleTest {
struct Update { uint16_t connection; ble_gap_upd_params params; };
extern std::vector<Update> updates;
struct Report { uint16_t connection,attribute; std::vector<uint8_t> value; };
extern std::vector<Report> reports;
}
inline int ble_gattc_notify_custom(uint16_t connection,uint16_t attribute,os_mbuf *buffer) {
    bleTest::reports.push_back({connection,attribute,buffer->value});
    bleTest::events.push_back("release/report"); delete buffer; return 0;
}
inline int ble_att_mtu(uint16_t) { return 131; }
inline int ble_gap_update_params(uint16_t connection,const ble_gap_upd_params *params) {
    bleTest::updates.push_back({connection,*params}); return 0;
}
inline int ble_gap_conn_rssi(uint16_t,int8_t *power) { *power=-50; return 0; }
inline int ble_gap_conn_find(uint16_t,ble_gap_conn_desc *desc) { desc->conn_itvl=40; return 0; }
