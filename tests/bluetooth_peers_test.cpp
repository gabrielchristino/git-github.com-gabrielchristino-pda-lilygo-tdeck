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
std::vector<Update> updates;
ble_addr_t allowed={};
bool whitelistFail=false,allocationFail=false;
}
NimBLEServer NimBLEDevice::server;
NimBLECharacteristic NimBLEHIDDevice::keyboard,NimBLEHIDDevice::mouse;
NimBLECharacteristic NimBLEService::uart[2]; int NimBLEService::made=0;
NimBLEService *NimBLEServer::createService(const char *) { static NimBLEService service; return &service; }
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
static void uartWrite(ble_gap_conn_desc d,const std::string &text) {
    auto &rx=NimBLEService::uart[0]; rx.value.assign(text.begin(),text.end()); rx.callbacks->onWrite(&rx,&d);
}
static void uartSubscribe(ble_gap_conn_desc d) { auto &tx=NimBLEService::uart[1]; tx.callbacks->onSubscribe(&tx,&d,1); }
static std::string received() { char data[70000]; return std::string(data,pda::hal::phoneReceive(data,sizeof(data))); }
static void wait(unsigned ms) { for(unsigned i=0;i<ms;i+=300) poll(); }
static void phoneTests(pda::BluetoothRemote remote) {
    using namespace pda::hal;
    auto &server=NimBLEDevice::server; auto &adv=*server.getAdvertising();
    const auto pc=descriptor(10,addr(0x112233445566ULL));
    auto app=descriptor(60,addr(0x5a5a5a5a5a5aULL,1)),other=descriptor(61,addr(0x5b5b5b5b5b5bULL,1));
    app.sec_state.encrypted=app.sec_state.bonded=other.sec_state.encrypted=other.sec_state.bonded=false;
    disconnect(pc); remote.enable(false); wait(600); assert(!adv.advertising);
    // Off: nobody gets in and the UART is silent.
    connect(app,false,false); assert(server.lastDisconnectHandle==60); uartWrite(app,"x"); assert(received().empty()); disconnect(app);
    phoneLinkEnable(true); poll(); assert(adv.advertising && !adv.filtered && adv.minInterval==0);
    wait(31000); assert(adv.advertising && adv.minInterval==1400);
    // The phone connects: no pairing is requested, and the bytes arrive in order.
    bleTest::events.clear(); int drops=server.disconnects; uint32_t session=phoneSession();
    connect(app,false,false); assert(phoneSession()!=session && server.disconnects==drops);
    assert(std::find(bleTest::events.begin(),bleTest::events.end(),"security")==bleTest::events.end());
    poll(); assert(!adv.advertising && !phoneConnected()); uartSubscribe(app); assert(phoneConnected());
    uartWrite(app,"abc"); uartWrite(app,"def\n"); assert(received()=="abcdef\n");
    connect(other,false,false); assert(server.lastDisconnectHandle==61); disconnect(other); assert(phoneConnected());
    bleTest::reports.clear(); const std::string text(300,'z'); assert(phoneSend(text.data(),text.size())==300);
    assert(bleTest::reports.size()==3 && bleTest::reports[0].connection==60 && bleTest::reports[0].attribute==51 && bleTest::reports[0].value.size()==128);
    int rssi=0,interval=0; phoneRadio(rssi,interval); assert(rssi==-50 && interval==50);
    bleTest::updates.clear(); phoneHurry(true); phoneHurry(false); assert(bleTest::updates.size()==2 && bleTest::updates[0].connection==60 && bleTest::updates[0].params.itvl_max==12 && bleTest::updates[1].params.itvl_max==40);
    bleTest::allocationFail=true; assert(phoneSend("a",1)==0); bleTest::allocationFail=false;
    // Dropped when it does not prove itself; kept when it does.
    drops=server.disconnects; wait(15000); assert(server.disconnects>drops && server.lastDisconnectHandle==60); disconnect(app); assert(!phoneConnected());
    poll(); assert(adv.advertising && adv.minInterval==0);
    connect(app,false,false); uartSubscribe(app); phoneAccept(); drops=server.disconnects; wait(20000); assert(server.disconnects==drops && phoneConnected());
    // Flow control and overflow.
    bleTest::reports.clear(); const std::string block(500,'q'); for(int i=0;i<60;++i) uartWrite(app,block);
    poll(); assert(bleTest::reports.size()==1 && bleTest::reports[0].value[0]==0x13); poll(); assert(bleTest::reports.size()==1);
    assert(received().size()==30000); poll(); assert(bleTest::reports.size()==2 && bleTest::reports[1].value[0]==0x11);
    for(int i=0;i<110;++i) uartWrite(app,block);
    drops=server.disconnects; poll(); assert(server.disconnects==drops+1); disconnect(app); assert(received().empty());
    // A paired computer returning while the PDA waits stays connected, without receiving keys.
    connect(pc); poll(); assert(!remote.connected()); bleTest::reports.clear(); remote.key(4,0); assert(bleTest::reports.empty() && adv.advertising);
    remote.enable(true); poll(); assert(remote.connected()); keyTo(remote,10); assert(adv.advertising && !adv.filtered);
    // The keyboard and the phone link at the same time.
    connect(app,false,false); uartSubscribe(app); phoneAccept(); poll(); keyTo(remote,10); assert(adv.filtered);
    uartWrite(pc,"no"); assert(received().empty()); disconnect(app);
    // During a pairing, the app is recognized by its use of the UART.
    assert(remote.pairNew()); poll(); bleTest::events.clear(); connect(app,false,false); uartSubscribe(app); wait(3000);
    assert(phoneConnected() && std::find(bleTest::events.begin(),bleTest::events.end(),"security")==bleTest::events.end()); disconnect(app); poll();
    // And a keyboard host still is asked to pair.
    connect(other,false,false); assert(std::find(bleTest::events.begin(),bleTest::events.end(),"security")==bleTest::events.end()); wait(2100);
    assert(std::find(bleTest::events.begin(),bleTest::events.end(),"security")!=bleTest::events.end()); disconnect(other); poll();
    // The app on a phone that is also a paired keyboard host shares its connection.
    uartSubscribe(pc); uartWrite(pc,"oi"); assert(phoneConnected() && received()=="oi");
    drops=server.disconnects; wait(16000); assert(server.disconnects==drops && !phoneConnected());
    // It greets again later: Android left the subscription on, so there is no new notice of it.
    uartWrite(pc,"volta"); assert(phoneConnected() && received()=="volta"); bleTest::reports.clear(); assert(phoneSend("r",1)==1 && bleTest::reports.size()==1 && bleTest::reports[0].connection==10);
    phoneDrop(); assert(!phoneConnected()); uartSubscribe(pc); assert(!phoneConnected()); // Restored with the pairing: no app yet.
    disconnect(pc); connect(pc); uartWrite(pc,"novo"); assert(received()=="novo" && !phoneConnected()); uartSubscribe(pc); assert(phoneConnected());
    phoneLinkEnable(false); assert(server.disconnects==drops && !phoneConnected());
    uartWrite(pc,"x"); assert(received().empty());
    puts("BLE phone link: visibility, isolation, proof timeout, flow control, overflow, pairing and shared connection OK");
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
    phoneTests(remote);
}
