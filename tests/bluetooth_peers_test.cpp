#include "hal/bluetooth.h"
#include <NimBLEHIDDevice.h>
#include <Preferences.h>
#include "nimble/nimble/host/include/host/ble_gatt.h"
#include "nimble/nimble/host/include/host/ble_store.h"
#include <cassert>
#include <cstdio>
uint32_t bleTestMillis=1000;
FakeSerial Serial;
BleTestHostConfig ble_hs_cfg;
std::map<std::string,std::string> bleTestSettings;
bool bleTestWriteFail=false;
namespace bleTest {
std::vector<ble_addr_t> bonds,allowedPeers;
std::vector<std::string> events;
std::vector<Report> reports;
ble_addr_t allowed={};
bool whitelistFail=false,allocationFail=false;
}
NimBLEServer NimBLEDevice::server;
NimBLECharacteristic NimBLEHIDDevice::keyboard,NimBLEHIDDevice::mouse;
static ble_addr_t addr(uint64_t value,uint8_t type=0) { ble_addr_t a={}; a.type=type; std::memcpy(a.val,&value,6); return a; }
static ble_gap_conn_desc descriptor(uint16_t handle,ble_addr_t address) {
    ble_gap_conn_desc d={}; d.conn_handle=handle; d.peer_id_addr=address;
    d.sec_state.encrypted=d.sec_state.bonded=true; return d;
}
static void authenticate(ble_gap_conn_desc d) { NimBLEDevice::server.callbacks->onAuthenticationComplete(&d); }
static void connect(ble_gap_conn_desc d,bool auth=true,bool subscribe=true) {
    NimBLEDevice::server.callbacks->onConnect(&NimBLEDevice::server,&d);
    if(subscribe) {
        NimBLEHIDDevice::keyboard.callbacks->onSubscribe(&NimBLEHIDDevice::keyboard,&d,1);
        NimBLEHIDDevice::mouse.callbacks->onSubscribe(&NimBLEHIDDevice::mouse,&d,1);
    }
    if(auth) authenticate(d);
}
static void disconnect(ble_gap_conn_desc d) { NimBLEDevice::server.callbacks->onDisconnect(&NimBLEDevice::server,&d); }
static void poll() { bleTestMillis+=300; pda::hal::bluetoothPoll(); }
static void keyTo(pda::BluetoothRemote remote,uint16_t handle) {
    bleTest::reports.clear(); remote.key(4,1);
    assert(bleTest::reports.size()==2);
    assert(bleTest::reports[0].connection==handle && bleTest::reports[0].attribute==1);
    assert(bleTest::reports[0].value[0]==1 && bleTest::reports[0].value[2]==4);
    assert(bleTest::reports[1].connection==handle && bleTest::reports[1].value==std::vector<uint8_t>(8,0));
}
int main() {
    const auto pc=descriptor(10,addr(0x112233445566ULL));
    const auto phone=descriptor(20,addr(0xaabbccddeeffULL,1));
    const auto tablet=descriptor(30,addr(0x123456789abcULL,1));
    const auto stranger=descriptor(40,addr(0x987654321abcULL));
    bleTest::bonds={pc.peer_id_addr,phone.peer_id_addr};
    auto remote=pda::hal::bluetoothRemote(); remote.enable(true); poll();
    assert(ble_hs_cfg.store_status_cb);
    const auto savedBonds=bleTest::bonds;
    ble_store_status_event full={}; full.event_code=BLE_STORE_EVENT_FULL;
    assert(ble_hs_cfg.store_status_cb(&full,nullptr)==0);
    for(int type:{BLE_STORE_OBJ_TYPE_OUR_SEC,BLE_STORE_OBJ_TYPE_PEER_SEC,BLE_STORE_OBJ_TYPE_CCCD}) {
        ble_store_status_event overflow={}; overflow.event_code=BLE_STORE_EVENT_OVERFLOW;
        overflow.overflow.obj_type=type;
        assert(ble_hs_cfg.store_status_cb(&overflow,nullptr)==BLE_HS_ESTORE_CAP);
        assert(bleTest::bonds.size()==savedBonds.size());
        for(size_t i=0;i<savedBonds.size();++i) assert(sameAddress(bleTest::bonds[i],savedBonds[i]));
        assert(std::string(remote.status()).find("preservados")!=std::string::npos);
    }
    const auto pcId=remote.peers()[0].id,phoneId=remote.peers()[1].id;
    assert(bleTest::allowedPeers.size()==2 && NimBLEDevice::server.getAdvertising()->filtered);
    connect(pc); poll(); assert(remote.connected());
    connect(phone); poll(); assert(remote.connected());
    assert(remote.peers()[0].connected && remote.peers()[1].connected);
    const int disconnects=NimBLEDevice::server.disconnects;
    keyTo(remote,10);
    remote.command(pda::RemoteCommand::Drag);
    bleTest::reports.clear();
    assert(remote.selectPeer(phoneId) && remote.connected());
    assert(NimBLEDevice::server.disconnects==disconnects);
    assert(bleTest::reports.size()==2 && bleTest::reports[0].connection==10 && bleTest::reports[1].connection==10);
    assert(bleTest::reports[0].attribute==2 && bleTest::reports[0].value[0]==0);
    keyTo(remote,20);
    bleTest::reports.clear(); remote.input({pda::Action::Move,1,2,0});
    assert(bleTest::reports.size()==1 && bleTest::reports[0].connection==20 && bleTest::reports[0].attribute==2);
    assert(remote.selectPeer(pcId)); keyTo(remote,10);
    assert(NimBLEDevice::server.disconnects==disconnects);
    // An idle peer dropping must not clear the selected peer's authentication.
    disconnect(phone); assert(remote.connected()); keyTo(remote,10);
    connect(phone,false); assert(remote.selectPeer(phoneId) && !remote.connected());
    bleTest::reports.clear(); remote.key(4,0); assert(bleTest::reports.empty());
    authenticate(phone); keyTo(remote,20);
    // Notification subscriptions are per connection and per report type.
    auto d=phone;
    NimBLEHIDDevice::keyboard.callbacks->onSubscribe(&NimBLEHIDDevice::keyboard,&d,0);
    bleTest::reports.clear(); remote.key(4,0); assert(bleTest::reports.empty());
    NimBLEHIDDevice::keyboard.callbacks->onSubscribe(&NimBLEHIDDevice::keyboard,&d,1);
    bleTest::allocationFail=true; remote.key(4,0); assert(bleTest::reports.empty()); bleTest::allocationFail=false;
    keyTo(remote,20);
    // Leaving/reopening the app gates input but preserves the Windows link.
    remote.enable(false); bleTest::reports.clear(); remote.key(4,0);
    assert(bleTest::reports.empty() && NimBLEDevice::server.disconnects==disconnects);
    remote.enable(true); poll(); keyTo(remote,20);
    // Unknown hosts are rejected outside an explicit pairing window.
    connect(stranger); assert(NimBLEDevice::server.lastDisconnectHandle==40);
    disconnect(stranger); assert(remote.connected());
    // New pairing does not evict the two existing trusted connections.
    assert(remote.pairNew()); poll();
    assert(!NimBLEDevice::server.getAdvertising()->filtered);
    const int afterStranger=NimBLEDevice::server.disconnects;
    connect(tablet,false); authenticate(tablet); poll();
    assert(remote.peers().size()==2 && !remote.connected());
    bleTest::bonds.push_back(tablet.peer_id_addr); poll();
    assert(remote.peers().size()==3 && remote.peers()[2].selected && remote.connected());
    keyTo(remote,30); assert(!remote.pairNew());
    assert(NimBLEDevice::server.disconnects==afterStranger);
    assert(!NimBLEDevice::server.getAdvertising()->advertising);
    const auto tabletId=remote.peers()[2].id;
    assert(remote.forgetPeer(tabletId));
    assert(NimBLEDevice::server.lastDisconnectHandle==30);
    authenticate(tablet); // A late callback must not restore a forgotten link.
    disconnect(tablet); poll(); assert(remote.peers().size()==2);
    assert(remote.selectPeer(pcId)); keyTo(remote,10);
    assert(remote.renamePeer(pcId,"Computador") && remote.renamePeer(phoneId,"Celular"));
    bleTestWriteFail=true; assert(!remote.selectPeer(phoneId)); bleTestWriteFail=false;
    assert(remote.peers()[0].selected);
    // Timeout restores the previous destination even with other live links.
    assert(remote.pairNew()); poll(); bleTestMillis+=120001; poll();
    assert(remote.peers()[0].selected && remote.connected()); keyTo(remote,10);
    // Reconfiguration failure never advertises openly outside pairing.
    bleTest::whitelistFail=true;
    assert(remote.selectPeer(phoneId)); const int starts=NimBLEDevice::server.getAdvertising()->starts;
    poll(); assert(NimBLEDevice::server.getAdvertising()->starts==starts && NimBLEDevice::server.getAdvertising()->filtered);
    bleTest::whitelistFail=false; poll(); keyTo(remote,20);
    // Disconnect the selected peer; idle PC stays connected and immediately selectable.
    disconnect(phone); assert(!remote.connected());
    bleTest::reports.clear(); remote.key(4,0); assert(bleTest::reports.empty());
    assert(remote.selectPeer(pcId)); keyTo(remote,10);
    remote.command(pda::RemoteCommand::Drag);
    disconnect(pc); poll(); connect(pc); poll();
    bleTest::reports.clear(); remote.input({pda::Action::Move,1,0,0});
    assert(bleTest::reports.size()==1 && bleTest::reports[0].value[0]==0);
    assert(!remote.selectPeer("unknown") && !remote.forgetPeer("unknown"));
    // No use of NimBLE's broadcast notification API is allowed.
    assert(NimBLEHIDDevice::keyboard.reports.empty() && NimBLEHIDDevice::mouse.reports.empty());
    puts("BLE multi-host: preserved links, isolated HID routing/subscriptions, pairing/forget/timeout, late callbacks, allocation and filter failures OK");
}
