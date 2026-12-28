#include "bluetooth.h"
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>
#include <atomic>
#include <Preferences.h>
#include "nimble/nimble/host/include/host/ble_store.h"
#include "nimble/nimble/host/include/host/ble_gatt.h"
#include "nimble/nimble/host/include/host/ble_hs_mbuf.h"

namespace pda { namespace hal {
namespace {
NimBLEServer *server = nullptr;
NimBLEHIDDevice *hid = nullptr;
NimBLECharacteristic *keyboard = nullptr, *mouse = nullptr;
std::atomic<bool> active{false}, advertiseAgain{false}, pairing{false};
std::atomic<bool> resetDrag{false};
std::atomic<bool> storeFull{false};
portMUX_TYPE peerMux=portMUX_INITIALIZER_UNLOCKED;
uint64_t targetId=0, pendingBond=0;
constexpr size_t maxLinks=3;
struct Link {
    uint16_t handle=0xffff;
    uint32_t securityAt=0; // Pairing request held back: it may be the phone link.
    uint64_t id=0;
    bool authenticated=false, candidate=false, revoked=false;
    uint8_t subscriptions=0;
};
Link links[maxLinks];
// The phone's app writes to the UART service. It may arrive on its own
// connection or on the one of a paired keyboard host (shared).
struct PhoneLink {
    uint16_t handle=0xffff;
    uint32_t since=0;
    bool subscribed=false, accepted=false, shared=false;
};
PhoneLink phone;
// Connections that listen to the UART. A host is told apart from its app only
// here: when the app returns over the keyboard's connection, the subscription
// is still on and Android's request changes nothing, so it is not announced.
uint16_t phoneListeners[maxLinks+1]={0xffff,0xffff,0xffff,0xffff};
static_assert(maxLinks==3,"phoneListeners");
std::atomic<bool> phoneWanted{false}, phoneOverflow{false}, phonePaused{false};
std::atomic<uint32_t> phoneCount{0};
uint32_t phoneFastUntil=0;
bool phoneSlow=false;
constexpr size_t phoneCapacity=48*1024, phoneHigh=24*1024, phoneLow=8*1024;
constexpr uint32_t phoneAnswerMs=15000, securityDelayMs=1500, phoneFastMs=30000;
char *phoneBuffer=nullptr;
size_t phoneHead=0, phoneSize=0;
NimBLECharacteristic *phoneOut=nullptr;
::Preferences peerSettings;
bool settingsReady=false;
uint32_t pairingAt=0, lastAdvertise=0;
std::string targetName, advertiseError;
bool dragging = false;
struct BtTrace { uint32_t at; int value; uint16_t handle; uint8_t kind; uint64_t id; };
BtTrace traces[24]={};
uint32_t traceCount=0;
void trace(uint8_t kind,uint16_t handle,int value,uint64_t id=0) {
    const uint32_t at=millis();
    portENTER_CRITICAL(&peerMux);
    traces[traceCount++%24]={at,value,handle,kind,id};
    portEXIT_CRITICAL(&peerMux);
}
int preserveBonds(ble_store_status_event *event,void *) {
    if(event && event->event_code==BLE_STORE_EVENT_FULL) return 0;
    // NimBLE's default round-robin handler deletes an existing bond even for
    // CCCD exhaustion. Refuse the write instead; forgetting is always explicit.
    if(event && event->event_code==BLE_STORE_EVENT_OVERFLOW) {
        storeFull=true;
        trace(18,0xffff,event->overflow.obj_type);
    }
    return BLE_HS_ESTORE_CAP;
}
int traceGap(ble_gap_event *event,void *) {
    switch(event->type) {
    case BLE_GAP_EVENT_CONNECT: trace(10,event->connect.conn_handle,event->connect.status); break;
    case BLE_GAP_EVENT_DISCONNECT: trace(11,event->disconnect.conn.conn_handle,event->disconnect.reason); break;
    case BLE_GAP_EVENT_ENC_CHANGE: trace(12,event->enc_change.conn_handle,event->enc_change.status); break;
    case BLE_GAP_EVENT_REPEAT_PAIRING: trace(13,event->repeat_pairing.conn_handle,0); break;
    case BLE_GAP_EVENT_PASSKEY_ACTION: trace(14,event->passkey.conn_handle,event->passkey.params.action); break;
    }
    return 0;
}
uint64_t identity(const NimBLEAddress &address) {
    return (uint64_t(address)&0xffffffffffffULL)|(uint64_t(address.getType()&1)<<48);
}
NimBLEAddress addressOf(uint64_t id) { return NimBLEAddress(id&0xffffffffffffULL,uint8_t(id>>48)); }
uint64_t target() { portENTER_CRITICAL(&peerMux); const auto id=targetId; portEXIT_CRITICAL(&peerMux); return id; }
void setTarget(uint64_t id) { portENTER_CRITICAL(&peerMux); targetId=id; portEXIT_CRITICAL(&peerMux); }
Link linkFor(uint64_t id) {
    Link result;
    portENTER_CRITICAL(&peerMux);
    for(const auto &link:links) if(id && link.id==id) { result=link; break; }
    portEXIT_CRITICAL(&peerMux);
    return result;
}
size_t linkCount() {
    size_t count=0;
    portENTER_CRITICAL(&peerMux);
    for(const auto &link:links) if(link.handle!=0xffff) ++count;
    portEXIT_CRITICAL(&peerMux);
    return count;
}
std::string peerKey(uint64_t id) { return std::to_string(unsigned(id>>48))+":"+addressOf(id).toString(); }
std::string labelKey(uint64_t id) {
    std::string key="n"; for(char c:peerKey(id)) if(c!=':') key+=c; return key;
}
std::string peerName(uint64_t id) {
    const auto key=labelKey(id);
    if(settingsReady && peerSettings.isKey(key.c_str())) { const String name=peerSettings.getString(key.c_str(),""); if(name.length()) return name.c_str(); }
    return "Aparelho "+addressOf(id).toString().substr(12);
}
std::vector<NimBLEAddress> bondedPeers() {
    // Read one bounded snapshot; bonding can finish on the host task while the
    // UI is polling, so count+index calls would race changes to the bond list.
    ble_addr_t addresses[3]={}; int count=0;
    std::vector<NimBLEAddress> result;
    if(ble_store_util_bonded_peers(addresses,&count,3)==0)
        for(int i=0;i<count;++i) result.emplace_back(addresses[i]);
    return result;
}
uint64_t findPeer(const std::string &id) {
    if(!server) return 0;
    for(const auto &address:bondedPeers()) { const auto key=identity(address); if(peerKey(key)==id) return key; }
    return 0;
}
uint64_t firstPeer() { const auto peers=bondedPeers(); return peers.empty()?0:identity(peers[0]); }
bool remember(uint64_t id) {
    return settingsReady && peerSettings.putString("target",id?peerKey(id).c_str():"")>0;
}
// Separate report IDs: standard 8-byte keyboard and 4-byte relative mouse.
uint8_t reportMap[] = {
    0x05,0x01, 0x09,0x06, 0xA1,0x01, 0x85,0x01,
    0x05,0x07, 0x19,0xE0, 0x29,0xE7, 0x15,0x00, 0x25,0x01,
    0x75,0x01, 0x95,0x08, 0x81,0x02,
    0x75,0x08, 0x95,0x01, 0x81,0x01,
    0x05,0x08, 0x19,0x01, 0x29,0x05, 0x75,0x01, 0x95,0x05, 0x91,0x02,
    0x75,0x03, 0x95,0x01, 0x91,0x01,
    0x05,0x07, 0x19,0x00, 0x29,0x65, 0x15,0x00, 0x25,0x65,
    0x75,0x08, 0x95,0x06, 0x81,0x00, 0xC0,
    0x05,0x01, 0x09,0x02, 0xA1,0x01, 0x85,0x02, 0x09,0x01, 0xA1,0x00,
    0x05,0x09, 0x19,0x01, 0x29,0x03, 0x15,0x00, 0x25,0x01,
    0x95,0x03, 0x75,0x01, 0x81,0x02, 0x95,0x01, 0x75,0x05, 0x81,0x01,
    0x05,0x01, 0x09,0x30, 0x09,0x31, 0x09,0x38,
    0x15,0x81, 0x25,0x7F, 0x75,0x08, 0x95,0x03, 0x81,0x06, 0xC0,0xC0
};
PhoneLink phoneNow() { portENTER_CRITICAL(&peerMux); const auto copy=phone; portEXIT_CRITICAL(&peerMux); return copy; }
void phoneClosed(uint16_t handle) { // Inside peerMux.
    if(phone.handle!=handle) return;
    phone=PhoneLink(); phoneHead=phoneSize=0; ++phoneCount;
}
void phoneListens(uint16_t handle,bool on) { // Inside peerMux.
    for(auto &h:phoneListeners) if(h==handle) h=0xffff;
    if(on) for(auto &h:phoneListeners) if(h==0xffff) { h=handle; break; }
    if(phone.handle==handle) phone.subscribed=on;
}
// Ties the UART to the connection that uses it. Returns false when it may not.
// A paired host needs to write: its subscription may only be a restored one.
bool phoneClaims(uint16_t handle,bool writing) {
    bool mine=false;
    portENTER_CRITICAL(&peerMux);
    if(phone.handle==handle) mine=true;
    else if(phoneWanted && phone.handle==0xffff) {
        for(auto &link:links) if(link.handle==handle) {
            if(!writing && !link.candidate) break;
            phone.handle=handle; phone.since=millis(); mine=true; ++phoneCount;
            for(const auto h:phoneListeners) if(h==handle) phone.subscribed=true;
            if(link.candidate && !link.authenticated) link=Link(); // Not a keyboard host after all.
            else phone.shared=true;
            break;
        }
    }
    portEXIT_CRITICAL(&peerMux);
    return mine;
}
bool ready() { return active && !pairing && linkFor(target()).authenticated; }
class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer *s, ble_gap_conn_desc *desc) override {
        const NimBLEAddress address(desc->peer_id_addr);
        const auto id=identity(address);
        const bool bonded=NimBLEDevice::isBonded(address);
        trace(1,desc->conn_handle,int(bool(active))|int(bool(pairing))<<2|int(bonded)<<3,id);
        const bool phoneFree=phoneWanted && phoneNow().handle==0xffff;
        const bool canPair=active && pairing && NimBLEDevice::getNumBonds()<int(maxLinks);
        if(!bonded && !canPair && phoneFree) {
            portENTER_CRITICAL(&peerMux);
            phone=PhoneLink(); phone.handle=desc->conn_handle; phone.since=millis(); phoneHead=phoneSize=0; ++phoneCount;
            portEXIT_CRITICAL(&peerMux);
            advertiseAgain=true; return;
        }
        // Paired hosts reconnect by themselves whenever the PDA is visible;
        // refusing them would only make them try again without end.
        if (bonded ? !active && !phoneWanted : !canPair) {
            s->disconnect(desc->conn_handle); return;
        }
        bool stored=false;
        portENTER_CRITICAL(&peerMux);
        for(auto &link:links) if(link.handle==0xffff) {
            link.handle=desc->conn_handle; link.id=id; link.candidate=!bonded;
            if(!bonded && phoneFree) link.securityAt=(millis()+securityDelayMs)|1;
            stored=true; break;
        }
        portEXIT_CRITICAL(&peerMux);
        if(!stored) { s->disconnect(desc->conn_handle); return; }
        advertiseAgain=true;
        if(bonded || !phoneFree) NimBLEDevice::startSecurity(desc->conn_handle);
    }
    void onDisconnect(NimBLEServer *, ble_gap_conn_desc *desc) override {
        trace(3,desc->conn_handle,0,identity(NimBLEAddress(desc->peer_id_addr)));
        portENTER_CRITICAL(&peerMux);
        for(auto &link:links) if(link.handle==desc->conn_handle) {
            if(link.id==targetId) resetDrag=true;
            if(pendingBond==link.id) pendingBond=0;
            link=Link(); break;
        }
        phoneListens(desc->conn_handle,false); phoneClosed(desc->conn_handle);
        portEXIT_CRITICAL(&peerMux);
        advertiseAgain = true;
    }
    void onAuthenticationComplete(ble_gap_conn_desc *desc) override {
        const auto id=identity(NimBLEAddress(desc->peer_id_addr));
        bool found=false, accepted=false;
        portENTER_CRITICAL(&peerMux);
        for(auto &link:links) if(link.handle==desc->conn_handle) {
            found=true;
            accepted=!link.revoked && desc->sec_state.encrypted && desc->sec_state.bonded &&
                (!link.candidate || pairing) && (link.candidate || link.id==id);
            if(accepted) link.id=id;
            link.authenticated=accepted;
            if(accepted && link.candidate && pairing) pendingBond=id;
            break;
        }
        portEXIT_CRITICAL(&peerMux);
        trace(2,desc->conn_handle,int(accepted),id);
        if(found && !accepted) server->disconnect(desc->conn_handle);
    }
} serverCallbacks;
class ReportCallbacks : public NimBLECharacteristicCallbacks {
    void onSubscribe(NimBLECharacteristic *characteristic, ble_gap_conn_desc *desc, uint16_t value) override {
        const uint8_t mask=characteristic==keyboard?1:2;
        portENTER_CRITICAL(&peerMux);
        for(auto &link:links) if(link.handle==desc->conn_handle) {
            if(value&1) link.subscriptions|=mask;
            else link.subscriptions&=uint8_t(~mask);
            break;
        }
        portEXIT_CRITICAL(&peerMux);
    }
} reportCallbacks;
class PhoneCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic *characteristic, ble_gap_conn_desc *desc) override {
        if(!phoneClaims(desc->conn_handle,true)) return;
        const std::string data=characteristic->getValue();
        portENTER_CRITICAL(&peerMux);
        if(phone.handle==desc->conn_handle && phoneBuffer) {
            if(phoneSize+data.size()>phoneCapacity) phoneOverflow=true;
            else for(const char c:data) phoneBuffer[(phoneHead+phoneSize++)%phoneCapacity]=c;
        }
        portEXIT_CRITICAL(&peerMux);
    }
    void onSubscribe(NimBLECharacteristic *, ble_gap_conn_desc *desc, uint16_t value) override {
        if(value&1) phoneClaims(desc->conn_handle,false);
        portENTER_CRITICAL(&peerMux);
        phoneListens(desc->conn_handle,value&1);
        portEXIT_CRITICAL(&peerMux);
    }
} phoneCallbacks;
void sendReport(NimBLECharacteristic *characteristic,const uint8_t *data,size_t size) {
    if(!ready()) return;
    const auto link=linkFor(target());
    const uint8_t mask=characteristic==keyboard?1:2;
    if(!link.authenticated || !(link.subscriptions&mask)) return;
    // NimBLE 1.4 notify() broadcasts to every subscribed host. Address the
    // selected connection explicitly; never broadcast keyboard/mouse reports.
    auto *buffer=ble_hs_mbuf_from_flat(data,size);
    if(!buffer) { trace(17,link.handle,-1,link.id); return; }
    const int result=ble_gattc_notify_custom(link.handle,characteristic->getHandle(),buffer);
    if(result) trace(17,link.handle,result,link.id);
}
void mouseReport(uint8_t buttons, int x = 0, int y = 0, int wheel = 0) {
    if (!ready()) return;
    auto clamp = [](int n) { return uint8_t(int8_t(n < -127 ? -127 : n > 127 ? 127 : n)); };
    uint8_t report[] = {buttons, clamp(x), clamp(y), clamp(wheel)};
    sendReport(mouse,report,sizeof(report));
}
void releaseReports() {
    if(ready()) {
        mouseReport(0);
        uint8_t release[8]={}; sendReport(keyboard,release,sizeof(release));
        delay(10);
    }
    dragging=false;
}
void changeDestination(uint64_t id,bool newPair) {
    releaseReports(); pairing=newPair;
    portENTER_CRITICAL(&peerMux); pendingBond=0; portEXIT_CRITICAL(&peerMux);
    setTarget(id); targetName=id?peerName(id):""; pairingAt=millis(); advertiseError.clear();
    server->getAdvertising()->stop();
    advertiseAgain=true;
}
std::vector<BluetoothPeer> peers() {
    std::vector<BluetoothPeer> result;
    if(!server) return result;
    const auto selected=target();
    for(const auto &address:bondedPeers()) {
        const auto id=identity(address); BluetoothPeer p;
        p.id=peerKey(id); p.name=peerName(id); p.selected=!pairing && selected==id;
        p.connected=linkFor(id).authenticated; result.push_back(p);
    }
    return result;
}
bool selectPeer(const std::string &key) {
    const auto id=findPeer(key); if(!id || !active || !remember(id)) return false;
    if(!pairing && target()==id && ready()) return true;
    changeDestination(id,false); return true;
}
bool pairNew() {
    if(!server || !active || NimBLEDevice::getNumBonds()>=3) return false;
    storeFull=false;
    // Keep the previous target in NVS so a cancelled/expired pairing returns to it.
    changeDestination(0,true); return true;
}
bool renamePeer(const std::string &key,const std::string &name) {
    const auto id=findPeer(key);
    if(!id || !settingsReady || name.empty() || name.size()>24 || name.find('\0')!=std::string::npos) return false;
    if(!peerSettings.putString(labelKey(id).c_str(),name.c_str())) return false;
    if(target()==id) targetName=name;
    return true;
}
bool forgetPeer(const std::string &key) {
    const auto id=findPeer(key); if(!id || !active) return false;
    if(target()==id) releaseReports();
    server->getAdvertising()->stop();
    const auto link=linkFor(id);
    if(link.handle!=0xffff) {
        portENTER_CRITICAL(&peerMux);
        for(auto &live:links) if(live.handle==link.handle) { live.authenticated=false; live.revoked=true; }
        portEXIT_CRITICAL(&peerMux);
        server->disconnect(link.handle);
    }
    if(!NimBLEDevice::deleteBond(addressOf(id))) { advertiseAgain=true; return false; }
    storeFull=false;
    if(settingsReady) peerSettings.remove(labelKey(id).c_str());
    auto selected=target(); if(selected==id || !selected) selected=firstPeer();
    const bool saved=remember(selected);
    changeDestination(selected,!selected);
    return saved;
}
// The keyboard comes first: its attribute numbers stay the ones paired hosts know.
void setup() {
    if(server) return;
    NimBLEDevice::init("T-Deck PDA");
    ble_hs_cfg.store_status_cb=preserveBonds;
    NimBLEDevice::setCustomGapHandler(traceGap);
    NimBLEDevice::setSecurityAuth(true, false, true);
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
    server = NimBLEDevice::createServer(); server->setCallbacks(&serverCallbacks, false);
    server->advertiseOnDisconnect(false);
    hid = new NimBLEHIDDevice(server);
    keyboard = hid->inputReport(1); hid->outputReport(1);
    mouse = hid->inputReport(2);
    keyboard->setCallbacks(&reportCallbacks); mouse->setCallbacks(&reportCallbacks);
    hid->manufacturer()->setValue("T-Deck PDA");
    hid->pnp(0x02, 0, 0, 0x0100);
    hid->hidInfo(0, 1); hid->reportMap(reportMap, sizeof(reportMap));
    hid->startServices();
    auto *uart=server->createService("6e400001-b5a3-f393-e0a9-e50e24dcca9e");
    uart->createCharacteristic("6e400002-b5a3-f393-e0a9-e50e24dcca9e",NIMBLE_PROPERTY::WRITE|NIMBLE_PROPERTY::WRITE_NR,512)->setCallbacks(&phoneCallbacks);
    phoneOut=uart->createCharacteristic("6e400003-b5a3-f393-e0a9-e50e24dcca9e",NIMBLE_PROPERTY::NOTIFY,512);
    phoneOut->setCallbacks(&phoneCallbacks);
    uart->start();
    auto *advertising = server->getAdvertising();
    advertising->setAppearance(HID_KEYBOARD);
    advertising->addServiceUUID(hid->hidService()->getUUID());
    advertising->addServiceUUID(uart->getUUID());
    advertising->setScanResponse(true);
    settingsReady=peerSettings.begin("pda-bt",false);
}
void enable(bool on) {
    if (!on) {
        releaseReports();
        active = false; dragging = false;
        if (server) {
            server->getAdvertising()->stop();
            advertiseAgain=phoneWanted.load();
        }
        return;
    }
    active = true; dragging = false;
    setup();
    const uint64_t selected=settingsReady && peerSettings.isKey("target")?findPeer(peerSettings.getString("target","").c_str()):0;
    const auto next=selected?selected:firstPeer();
    if(next && !selected) remember(next);
    changeDestination(next,!next && NimBLEDevice::getNumBonds()==0);
}
const char *status() {
    if (!active) return "Bluetooth desligado";
    if(storeFull) return "Memória Bluetooth cheia; vínculos preservados";
    if(!advertiseError.empty()) return advertiseError.c_str();
    if(pairing) return "Parear novo: procure T-Deck PDA";
    static std::string text;
    text=(ready()?(dragging?"Arrastando: ":"Conectado: "):linkFor(target()).handle!=0xffff?"Pareando: ":"Aguardando: ")+targetName;
    return text.c_str();
}
void key(uint8_t usage, uint8_t modifier) {
    if (!ready()) return;
    uint8_t report[8] = {modifier, 0, usage, 0, 0, 0, 0, 0};
    sendReport(keyboard,report,sizeof(report));
    delay(8);
    uint8_t release[8] = {};
    sendReport(keyboard,release,sizeof(release));
}
void input(const InputEvent &event) {
    if (!ready()) return;
    if (event.action == Action::Move) { mouseReport(dragging ? 1 : 0, event.x * 3, event.y * 3); return; }
    if (event.action == Action::Activate && !event.character) {
        if (dragging) { dragging = false; mouseReport(0); }
        else { mouseReport(1); delay(8); mouseReport(0); }
        return;
    }
    uint8_t modifier, usage;
    if (!hidKey(event.character, modifier, usage)) return;
    key(usage, modifier);
}
void command(RemoteCommand cmd) {
    if (!ready()) return;
    switch (cmd) {
    case RemoteCommand::RightClick:
        mouseReport((dragging ? 1 : 0) | 2); delay(8); mouseReport(dragging ? 1 : 0); break;
    case RemoteCommand::Drag: dragging = !dragging; mouseReport(dragging ? 1 : 0); break;
    case RemoteCommand::ScrollUp: mouseReport(dragging ? 1 : 0, 0, 0, 1); break;
    case RemoteCommand::ScrollDown: mouseReport(dragging ? 1 : 0, 0, 0, -1); break;
    }
}
}
static void phonePoll() {
    // A held back pairing goes on when the connection did not use the UART.
    uint16_t secure[maxLinks]; size_t count=0;
    portENTER_CRITICAL(&peerMux);
    for(auto &link:links) if(link.handle!=0xffff && link.securityAt && int32_t(millis()-link.securityAt)>=0) { link.securityAt=0; secure[count++]=link.handle; }
    portEXIT_CRITICAL(&peerMux);
    for(size_t i=0;i<count;++i) NimBLEDevice::startSecurity(secure[i]);
    const auto now=phoneNow();
    if(now.handle==0xffff) {
        phonePaused=false; phoneOverflow=false;
        if(phoneWanted && !active && !phoneSlow && int32_t(millis()-phoneFastUntil)>=0) advertiseAgain=true;
        return;
    }
    phoneFastUntil=millis()+phoneFastMs;
    // Bangle.js flow control: XOFF and XON between the lines.
    portENTER_CRITICAL(&peerMux); const size_t waiting=phoneSize; portEXIT_CRITICAL(&peerMux);
    if(!phonePaused && waiting>=phoneHigh) phonePaused=phoneSend("\x13",1)==1;
    else if(phonePaused && waiting<=phoneLow && phoneSend("\x11",1)==1) phonePaused=false;
    if(phoneOverflow.exchange(false) || (!now.accepted && uint32_t(millis()-now.since)>=phoneAnswerMs)) phoneDrop();
}
BluetoothRemote bluetoothRemote() {
    BluetoothRemote result; result.enable = enable; result.status = status;
    result.input = input; result.command = command;
    result.key = key; result.connected = ready;
    result.peers=peers; result.selectPeer=selectPeer; result.pairNew=pairNew;
    result.renamePeer=renamePeer; result.forgetPeer=forgetPeer;
    return result;
}
void phoneLinkEnable(bool on) {
    if(on==phoneWanted) return;
    if(on) {
        if(!phoneBuffer) phoneBuffer=static_cast<char *>(malloc(phoneCapacity));
        if(!phoneBuffer) return;
        phoneWanted=true; phoneFastUntil=millis()+phoneFastMs; setup();
    } else { phoneDrop(); phoneWanted=false; }
    server->getAdvertising()->stop(); advertiseAgain=true;
}
bool phoneConnected() { const auto now=phoneNow(); return now.handle!=0xffff && now.subscribed; }
uint32_t phoneSession() { return phoneCount; }
void phoneAccept() { portENTER_CRITICAL(&peerMux); phone.accepted=true; portEXIT_CRITICAL(&peerMux); }
void phoneDrop() {
    const auto now=phoneNow(); if(now.handle==0xffff) return;
    if(!now.shared) { server->disconnect(now.handle); return; }
    // The keyboard goes on over this connection; the phone's app may greet again.
    portENTER_CRITICAL(&peerMux); phoneClosed(now.handle); portEXIT_CRITICAL(&peerMux);
}
void phoneRadio(int &rssi,int &interval) {
    rssi=interval=0; const auto now=phoneNow(); if(now.handle==0xffff) return;
    int8_t power=0; ble_gap_conn_desc desc;
    if(!ble_gap_conn_rssi(now.handle,&power)) rssi=power;
    if(!ble_gap_conn_find(now.handle,&desc)) interval=desc.conn_itvl*5/4;
}
void phoneHurry(bool on) {
    const auto now=phoneNow(); if(now.handle==0xffff) return;
    // In steps of 1.25 ms: Android uses 50 ms, which holds an update to 7 KB/s.
    ble_gap_upd_params params={}; params.itvl_min=on?12:24; params.itvl_max=on?12:40; params.latency=0; params.supervision_timeout=on?1000:500; // 10 s: a short fade does not end the update.
    ble_gap_update_params(now.handle,&params);
}
size_t phoneSend(const char *data,size_t size) {
    const auto now=phoneNow(); if(now.handle==0xffff || !now.subscribed) return 0;
    const int room=int(ble_att_mtu(now.handle))-3;
    const size_t chunk=size_t(room<20?20:room>244?244:room); size_t sent=0;
    while(sent<size) {
        const size_t part=size-sent<chunk?size-sent:chunk;
        auto *buffer=ble_hs_mbuf_from_flat(data+sent,part);
        if(!buffer || ble_gattc_notify_custom(now.handle,phoneOut->getHandle(),buffer)) break;
        sent+=part;
    }
    return sent;
}
size_t phoneReceive(char *data,size_t size) {
    size_t count=0;
    // Short sections: the radio's interrupts wait while this lock is held.
    while(count<size) {
        size_t part=0;
        portENTER_CRITICAL(&peerMux);
        while(part<256 && count+part<size && phoneSize) { data[count+part++]=phoneBuffer[phoneHead]; phoneHead=(phoneHead+1)%phoneCapacity; --phoneSize; }
        portEXIT_CRITICAL(&peerMux);
        if(!part) break;
        count+=part;
    }
    return count;
}
void bluetoothPoll() {
    if(resetDrag.exchange(false)) dragging=false;
    if(!server || (!active && !phoneWanted)) return;
    phonePoll();
    uint64_t pending=0;
    portENTER_CRITICAL(&peerMux); pending=pendingBond; portEXIT_CRITICAL(&peerMux);
    if(pairing && pending && linkFor(pending).authenticated && NimBLEDevice::isBonded(addressOf(pending))) {
        portENTER_CRITICAL(&peerMux);
        pendingBond=0;
        for(auto &link:links) if(link.id==pending) link.candidate=false;
        portEXIT_CRITICAL(&peerMux);
        setTarget(pending); targetName=peerName(pending); pairing=false; advertiseAgain=true;
        if(!remember(pending)) advertiseError="Destino salvo apenas nesta sessão";
    }
    if(active && pairing && uint32_t(millis()-pairingAt)>=120000) {
        uint16_t expired[maxLinks]; size_t count=0;
        portENTER_CRITICAL(&peerMux);
        for(auto &link:links) if(link.handle!=0xffff && link.candidate) {
            expired[count++]=link.handle; link.authenticated=false; link.revoked=true;
        }
        portEXIT_CRITICAL(&peerMux);
        for(size_t i=0;i<count;++i) server->disconnect(expired[i]);
        const auto saved=settingsReady?findPeer(peerSettings.getString("target","").c_str()):0;
        const auto next=saved?saved:firstPeer();
        if(next) changeDestination(next,false);
        else { pairingAt=millis(); } // First pairing has no previous target to restore.
    }
    if(advertiseAgain && uint32_t(millis()-lastAdvertise)>=250) {
        advertiseAgain=false; lastAdvertise=millis();
        auto *advertising=server->getAdvertising(); advertising->stop();
        const bool phoneNeeded=phoneWanted && phoneNow().handle==0xffff;
        if(linkCount()>=maxLinks ? !phoneNeeded : !active && !phoneNeeded) return;
        // Waiting only for the phone, less often after a while to save battery.
        phoneSlow=phoneNeeded && !active && int32_t(millis()-phoneFastUntil)>=0;
        advertising->setMinInterval(phoneSlow?1400:0); advertising->setMaxInterval(phoneSlow?1600:0);
        bool configured=true;
        advertising->setAdvertisementType(BLE_GAP_CONN_MODE_UND);
        if((active && pairing) || phoneNeeded) {
            advertising->setScanFilter(false,false);
        }
        else {
            ble_addr_t allowed[maxLinks]={}; size_t count=0;
            for(const auto &address:bondedPeers()) {
                allowed[count].type=address.getType();
                memcpy(allowed[count++].val,address.getNative(),6);
            }
            configured=count && ble_gap_wl_set(allowed,count)==0;
            advertising->setScanFilter(false,true);
        }
        // On failure keep the filter closed; never fall back to accepting any host.
        const bool started=configured && advertising->start();
        trace(15,0xffff,int(started),target());
        if(!started) {
            advertiseAgain=true; advertiseError="Falha Bluetooth; tentando novamente";
        } else advertiseError.clear();
    }
}
void bluetoothReport() {
    BtTrace copy[24]; uint32_t count=0;
    portENTER_CRITICAL(&peerMux);
    count=traceCount<24?traceCount:24;
    const uint32_t first=traceCount-count;
    for(uint32_t i=0;i<count;++i) copy[i]=traces[(first+i)%24];
    portEXIT_CRITICAL(&peerMux);
    const auto selected=linkFor(target());
    int cccdCount=-1;
    ble_store_util_count(BLE_STORE_OBJ_TYPE_CCCD,&cccdCount);
    Serial.printf("BT POLICY ACTIVE=%d LINK=%d AUTH=%d SWITCH=0 PAIR=%d LINKS=%u TARGET=%s\n",bool(active),selected.handle!=0xffff,selected.authenticated,bool(pairing),unsigned(linkCount()),target()?peerKey(target()).c_str():"-");
    Serial.printf("BT STORE CCCDS=%d FULL=%d\n",cccdCount,bool(storeFull));
    for(uint32_t i=0;i<count;++i) {
        const auto &event=copy[i];
        Serial.printf("BT EVENT MS=%lu KIND=%u HANDLE=%u VALUE=%d ID=%s\n",(unsigned long)event.at,unsigned(event.kind),unsigned(event.handle),event.value,event.id?peerKey(event.id).c_str():"-");
    }
    Serial.printf("BT LOG COUNT=%u\n",unsigned(count));
}
} }
