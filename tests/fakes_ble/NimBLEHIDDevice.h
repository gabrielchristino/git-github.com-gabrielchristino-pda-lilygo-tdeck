#pragma once
#include "NimBLEDevice.h"
class NimBLECharacteristic;
class NimBLECharacteristicCallbacks {
public:
    virtual ~NimBLECharacteristicCallbacks() {}
    virtual void onSubscribe(NimBLECharacteristic *,ble_gap_conn_desc *,uint16_t) {}
    virtual void onWrite(NimBLECharacteristic *,ble_gap_conn_desc *) {}
};
class NimBLECharacteristic {
public:
    uint16_t handle=0;
    NimBLECharacteristicCallbacks *callbacks=nullptr;
    std::vector<uint8_t> value;
    std::vector<std::vector<uint8_t>> reports;
    void setValue(const uint8_t *data,size_t size) { value.assign(data,data+size); }
    void setValue(const char *) {}
    std::string getValue() const { return std::string(value.begin(),value.end()); }
    void notify() { reports.push_back(value); bleTest::events.push_back("release/report"); }
    uint16_t getHandle() { return handle; }
    void setCallbacks(NimBLECharacteristicCallbacks *value) { callbacks=value; }
};
enum NIMBLE_PROPERTY { WRITE=1,WRITE_NR=2,NOTIFY=4 };
class NimBLEService {
public:
    static NimBLECharacteristic uart[2];
    static int made;
    NimBLECharacteristic *createCharacteristic(const char *,int,int) { auto *result=&uart[made%2]; result->handle=uint16_t(50+made++%2); return result; }
    void start() {}
    int getUUID() { return 2; }
};
class NimBLEHIDDevice {
    NimBLECharacteristic manufacturer_;
public:
    static NimBLECharacteristic keyboard,mouse;
    explicit NimBLEHIDDevice(NimBLEServer *) {}
    NimBLECharacteristic *inputReport(int id) { auto *result=id==1?&keyboard:&mouse; result->handle=id; return result; }
    void outputReport(int) {}
    NimBLECharacteristic *manufacturer() { return &manufacturer_; }
    void pnp(int,int,int,int) {}
    void hidInfo(int,int) {}
    void reportMap(uint8_t *,size_t) {}
    void startServices() {}
    NimBLEHIDDevice *hidService() { return this; }
    int getUUID() { return 1; }
};
