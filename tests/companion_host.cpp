// The PDA side of the phone link as a program, driven through stdin by the
// app's tests (TDeckLinkTest). One command per line; every answer ends with ".".
//   line TEXT   a line received over the UART service
//   step MS     lets time pass, saving as the device does
//   edit SEED   one random change made on the PDA
//   clock UTC | code CODE | reset (new connection) | restart (power cycle)
//   dump        the records, one JSON per line
//   update      state, size and CRC of the received system version
//   map SIZE    installs the received map: state, is a map, id, installed, CRC
#include "pda/companion.h"
#include "host_crypto.h"
#include "pda/crc32.h"
#include "pda/map_update.h"
#include "fake_flash.h"
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <random>
using namespace pda;
class Memory : public StorageBackend {
public:
    std::vector<uint8_t> slots[2];
    bool ready() const override { return true; }
    bool exists(int i) const override { return !slots[i].empty(); }
    bool read(int i, std::vector<uint8_t> &data) override { data = slots[i]; return !data.empty(); }
    bool write(int i, const std::vector<uint8_t> &data) override { slots[i] = data; return true; }
    bool initialize() override { return true; }
    const char *description() const override { return "memory"; }
};
class Clock : public Platform {
public:
    int64_t epoch = 1798459200;
    int64_t utc() const override { return epoch; }
    bool setUtc(int64_t v) override { epoch = v; return true; }
    void alert() override {}
    void stopAlert() override {}
};
class Slot : public UpdateTarget {
public:
    std::vector<uint8_t> data; bool selected = false;
    size_t capacity() override { return 0x300000; }
    bool begin(size_t) override { data.clear(); selected = false; return true; }
    bool write(const uint8_t *p, size_t n) override { data.insert(data.end(), p, p + n); return true; }
    bool finish() override { return selected = true; }
    void cancel() override { data.clear(); }
};
struct Device {
    Slot slot; Updater updater; FakeFlash assets{0x680000}, spare{0x300000}; MapUpdate map{assets, spare};
    Memory memory; Clock clock; std::unique_ptr<System> sys; std::unique_ptr<Companion> phone;
    HostCrypto crypto; SecureLink link; uint32_t now = 0; bool authenticated = false;
    Device() { boot(); }
    void boot() { sys.reset(new System); phone.reset(new Companion); now = 0; sys->begin(&memory, &clock, 0); phone->begin(*sys); updater = Updater(); updater.begin(slot, "v0.3.0"); updater.setMap(map, 0); phone->setUpdater(updater); link.reset(); authenticated = false; }
    void send(const std::string &text) { std::cout << "> " << text << "\n"; }
    void flush() { std::string m; while (phone->next(m)) send(link.seal(m)); }
    void line(const std::string &text) {
        std::string out;
        switch (link.line(text, out)) {
        case SecureLink::Result::Reply: phone->disconnected(); authenticated = false; send(out); send(link.seal("{\"t\":\"pda-ok\"}")); break;
        case SecureLink::Result::Message: if (!authenticated) { authenticated = true; phone->connected(now, 80); } phone->receive(out); flush(); break;
        case SecureLink::Result::Rejected: std::cout << "! rejected\n"; break;
        case SecureLink::Result::Ignored: std::cout << "! ignored\n"; break;
        }
    }
    void step(uint32_t ms) { for (; ms >= 500; ms -= 500) { now += 500; if (now % 1000 == 0) ++clock.epoch; sys->tick(now); phone->tick(now); flush(); } }
    void edit(unsigned seed) {
        std::mt19937 rng(seed); auto pick = [&](unsigned n) { return unsigned(rng() % n); };
        static const char *words[] = {"leite", "pão", "reunião às 9", "linha 1\nlinha 2", "ção", "", "\"aspas\" \\ barra", "remédio", "Isabel", "x"};
        auto word = [&] { return std::string(words[pick(10)]); };
        auto &s = sys->state; const unsigned kind = pick(4), what = pick(5);
        auto free = [&](size_t count) { size_t at = pick(unsigned(count)); return at; };
        if (kind == 0) {
            if (s.notes.empty() || what == 0) { if (s.notes.size() < limits::notes) { Note x; x.id = s.allocateId(); x.title = word(); x.text = word(); s.notes.push_back(x); } }
            else { const size_t i = free(s.notes.size()); if (!sys->locked(s.notes[i].id)) { if (what == 1) s.notes.erase(s.notes.begin() + i); else s.notes[i].text += word() + "!"; } }
        } else if (kind == 1) {
            if (s.contacts.empty() || what == 0) { Contact x; x.id = s.allocateId(); x.name = word() + "."; x.phone = std::to_string(pick(999)); s.contacts.push_back(x); }
            else { const size_t i = free(s.contacts.size()); if (!sys->locked(s.contacts[i].id)) { if (what == 1) s.contacts.erase(s.contacts.begin() + i); else s.contacts[i].detail = word() + std::to_string(pick(99)); } }
        } else if (kind == 2) {
            if (s.appointments.empty() || what == 0) { Appointment x; x.id = s.allocateId(); x.title = word() + "."; x.start = (clock.epoch / 60 + 60 + pick(9000)) * 60; x.end = pick(2) ? x.start + 1800 : 0; x.reminderMinutes = pick(2) ? 10 : -1; s.appointments.push_back(x); }
            else { const size_t i = free(s.appointments.size()); if (!sys->locked(s.appointments[i].id)) { if (what == 1) s.appointments.erase(s.appointments.begin() + i); else { s.appointments[i].start += 600; if (s.appointments[i].end) s.appointments[i].end += 600; } } }
        } else {
            if (s.alarms.empty() || what == 0) { if (s.alarms.size() < limits::alarms) { Alarm x; x.id = s.allocateId(); x.label = word(); x.hour = uint8_t(pick(24)); x.minute = uint8_t(pick(60)); x.days = uint8_t(1 + pick(127)); s.alarms.push_back(x); } }
            else { const size_t i = free(s.alarms.size()); if (!sys->locked(s.alarms[i].id)) { if (what == 1) s.alarms.erase(s.alarms.begin() + i); else { s.alarms[i].enabled = pick(2) != 0; s.alarms[i].minute = uint8_t(pick(60)); s.alarms[i].at = 0; } } }
        }
        sys->changed(true);
    }
    void dump() {
        auto print = [&](char kind, uint32_t id, json::Object o) {
            std::string uid; for (const auto &x : sys->state.sync.links) if (x.kind == kind && x.id == id) uid = x.uid;
            std::cout << o.put("k", std::string(1, kind)).put("u", uid).put("lock", int(sys->locked(id))).str() << "\n";
        };
        for (const auto &x : sys->state.notes) print('n', x.id, json::Object().put("title", x.title).put("text", x.text));
        for (const auto &x : sys->state.contacts) print('c', x.id, json::Object().put("name", x.name).put("phone", x.phone).put("email", x.email).put("detail", x.detail));
        for (const auto &x : sys->state.appointments) print('e', x.id, json::Object().put("title", x.title).put("detail", x.detail).put("start", x.start).put("end", x.end).put("rem", int(x.reminderMinutes)));
        for (const auto &x : sys->state.alarms) print('a', x.id, json::Object().put("label", x.label).put("h", int(x.hour)).put("m", int(x.minute)).put("days", int(x.days)).put("on", int(x.enabled)));
    }
};
int main() {
    Device d; std::string text;
    while (std::getline(std::cin, text)) {
        if (!text.empty() && text.back() == '\r') text.pop_back();
        const size_t space = text.find(' '); const std::string name = text.substr(0, space), rest = space == std::string::npos ? "" : text.substr(space + 1);
        if (name == "line") d.line(rest);
        else if (name == "step") d.step(uint32_t(atol(rest.c_str())));
        else if (name == "edit") d.edit(unsigned(atol(rest.c_str())));
        else if (name == "clock") d.clock.epoch = atoll(rest.c_str());
        else if (name == "code") { uint8_t key[32]; if (deriveLinkKey(d.crypto, rest, key)) d.link.begin(d.crypto, key); }
        else if (name == "reset") { d.phone->disconnected(); d.link.reset(); d.authenticated = false; }
        else if (name == "restart") d.boot();
        else if (name == "dump") d.dump();
        else if (name == "update") std::cout << int(d.updater.state()) << " " << d.updater.incoming() << " " << d.slot.selected << " " << d.slot.data.size() << " " << crc32(d.slot.data.data(), d.slot.data.size()) << "\n";
        else if (name == "map") std::cout << int(d.updater.state()) << " " << d.updater.isMap() << " " << d.map.id() << " " << d.map.install(size_t(atol(rest.c_str())), d.map.id(), nullptr) << " " << crc32(d.assets.data.data(), size_t(atol(rest.c_str()))) << "\n";
        std::cout << "." << std::endl;
    }
}
