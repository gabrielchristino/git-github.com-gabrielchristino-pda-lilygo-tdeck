#pragma once
#include "NimBLEDevice.h"
constexpr int BLE_STORE_EVENT_OVERFLOW=1,BLE_STORE_EVENT_FULL=2;
constexpr int BLE_STORE_OBJ_TYPE_OUR_SEC=1,BLE_STORE_OBJ_TYPE_PEER_SEC=2,BLE_STORE_OBJ_TYPE_CCCD=3;
constexpr int BLE_HS_ESTORE_CAP=27;
struct ble_store_status_event { int event_code; struct { int obj_type; } overflow; };
struct BleTestHostConfig { int (*store_status_cb)(ble_store_status_event *,void *)=nullptr; };
extern BleTestHostConfig ble_hs_cfg;
inline int ble_store_util_count(int,int *count) { *count=0; return 0; }
inline int ble_store_util_bonded_peers(ble_addr_t *addresses,int *count,int maximum) {
    if(int(bleTest::bonds.size())>maximum) return -1;
    *count=int(bleTest::bonds.size());
    std::copy(bleTest::bonds.begin(),bleTest::bonds.end(),addresses); return 0;
}
