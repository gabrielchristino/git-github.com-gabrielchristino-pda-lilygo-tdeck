#include "pda/companion.h"
#include "fake_image.h"
#include <cstdio>
#include <cstdlib>
using namespace pda;
static int checks = 0;
#define check(x) do { ++checks; if (!(x)) { printf("line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
struct Slot : UpdateTarget {
    std::string data; size_t size = 0; int cancelled = 0; bool open = false, selected = false, good = true, writes = true;
    size_t capacity() override { return 0x300000; }
    bool begin(size_t n) override { check(!open); open = true; selected = false; size = n; data.clear(); return true; }
    bool write(const uint8_t *p, size_t n) override { check(open); if (!writes) return false; data.append(reinterpret_cast<const char *>(p), n); return true; }
    bool finish() override { check(open); open = false; return selected = good && data.size() == size; }
    void cancel() override { check(open); open = false; ++cancelled; }
};
static Slot slot, mapSlot; static Updater updater; static Companion phone; static System sys;
static std::string answer() { std::string m, last; while (phone.next(m)) if (m.find("\"ota\"") != std::string::npos || m.find("\"ver\"") != std::string::npos) last = m; return last; }
static std::string tell(const std::string &m) { phone.receive(m); return answer(); }
static std::string block(size_t at, const std::string &bytes) {
    std::string f(1, '\1'); for (int i = 0; i < 4; ++i) f += char(at >> (8 * i)); return tell(f + bytes);
}
static std::string sendAll(const std::string &image, size_t from = 0, size_t to = size_t(-1)) {
    std::string last; to = std::min(to, image.size());
    for (size_t at = from; at < to; at += 1536) last = block(at, image.substr(at, 1536));
    return last;
}
static std::string start(size_t n) { return tell("{\"t\":\"ota\",\"n\":" + std::to_string(n) + "}"); }
static bool has(const std::string &text, const char *part) { return text.find(part) != std::string::npos; }
int main() {
    using State = Updater::State; const std::string image = fakeImage(100000, "v1.3.0");
    phone.begin(sys); updater.begin(slot, "v1.2.0"); phone.setUpdater(updater);
    phone.checkUpdate(); check(updater.state() == State::Idle); // Offline: nothing to ask.
    phone.connected(0, 50); auto hello = answer();
    check(has(hello, "\"v\":\"v1.2.0\"") && has(hello, "\"assets\":1") && !has(hello, "next") && !has(hello, "bad"));
    // The whole transfer.
    check(start(image.size()) == "{\"t\":\"ota\",\"ack\":0}" && updater.state() == State::Receiving && !updater.asked());
    check(sendAll(image, 0, 49152) == "{\"t\":\"ota\",\"ack\":49152}" && updater.percent() == 49 && updater.incoming() == "v1.3.0");
    check(sendAll(image, 49152) == "{\"t\":\"ota\",\"ack\":100000}" && updater.percent() == 100 && !slot.selected);
    check(tell("{\"t\":\"ota\",\"end\":1}") == "{\"t\":\"ota\",\"ok\":1}" && slot.selected && slot.data == image && updater.state() == State::Ready);
    // Waiting for the restart: the phone hears it on the next connection, and a lost link changes nothing.
    phone.disconnected(); check(updater.state() == State::Ready); phone.connected(0, 50); check(has(answer(), "\"next\":\"v1.3.0\""));
    phone.checkUpdate(); check(answer().empty() && updater.state() == State::Ready);
    // Every refusal stops before anything is selected, and the next try works.
    auto refused = [&](const std::string &reply, const char *code) {
        check(has(reply, (std::string("\"err\":\"") + code).c_str())); check(!slot.open && !slot.selected && updater.state() == State::Result && !updater.text().empty());
        check(block(0, image.substr(0, 1536)).empty()); // Blocks still on the way.
    };
    slot.selected = false; refused(start(0x300001), "size"); refused(start(10), "size");
    for (int kind = 0; kind < 3; ++kind) {
        const auto other = kind == 0 ? fakeImage(5000, "v1", "chronvs") : kind == 1 ? fakeImage(5000, "v1", "pda-os", 1, 5) : fakeImage(5000, "v1", "pda-os", 2);
        start(other.size()); refused(sendAll(other, 0, 1), kind == 2 ? "cable" : "image"); check(slot.data.empty());
    }
    start(image.size()); refused(block(0, "x"), "image");
    start(image.size()); sendAll(image, 0, 3072); refused(block(1536, image.substr(1536, 1536)), "order");
    start(image.size()); refused(block(0, image.substr(0, 5000)), "order");
    start(2000); sendAll(image, 0, 1536); refused(block(1536, image.substr(1536, 1536)), "order");
    start(image.size()); sendAll(image, 0, 3072); refused(tell("{\"t\":\"ota\",\"end\":1}"), "incomplete");
    start(image.size()); slot.writes = false; refused(block(0, image.substr(0, 1536)), "write"); slot.writes = true;
    start(image.size()); sendAll(image); slot.good = false; refused(tell("{\"t\":\"ota\",\"end\":1}"), "verify"); slot.good = true;
    start(image.size()); sendAll(image, 0, 3072); check(tell("{\"t\":\"ota\",\"abort\":1}").empty() && !slot.open && updater.state() == State::Result);
    check(has(tell("{\"t\":\"ota\",\"end\":1}"), "idle"));
    // The link drops, or the phone goes quiet.
    start(image.size()); sendAll(image, 0, 3072); phone.disconnected(); check(!slot.open && updater.state() == State::Result); phone.connected(0, 50); answer();
    phone.tick(1000); start(image.size()); phone.tick(30999); check(updater.state() == State::Receiving); phone.tick(31000); check(has(answer(), "timeout") && !slot.open);
    // A new start in the middle replaces the old one.
    start(image.size()); sendAll(image, 0, 3072); check(has(start(image.size()), "\"ack\":0")); sendAll(image); check(has(tell("{\"t\":\"ota\",\"end\":1}"), "ok") && slot.data == image);
    // A map: its own place, its own checks, and the system copy is not touched.
    check(has(tell("{\"t\":\"ota\",\"n\":9000,\"kind\":\"map\"}"), "\"err\":\"kind\"") && !slot.open);
    updater.clear(); updater.setMap(mapSlot, 0x12ab); phone.disconnected(); phone.connected(31000, 50); check(has(answer(), "\"map\":\"000012ab\"")); slot.selected = false;
    std::string file(9000, 'm'); file.replace(0, 12, std::string("PDAA\1\0\0\0\x28\x23\0\0", 12));
    auto startMap = [&] { return tell("{\"t\":\"ota\",\"n\":9000,\"kind\":\"map\"}"); };
    check(has(tell("{\"t\":\"ota\",\"n\":9000,\"kind\":\"song\"}"), "\"err\":\"kind\""));
    check(has(startMap(), "\"ack\":0") && updater.isMap()); sendAll(file); check(updater.incoming() == "Mapa novo" && has(tell("{\"t\":\"ota\",\"end\":1}"), "ok"));
    check(updater.state() == State::Ready && mapSlot.selected && mapSlot.data == file && !slot.selected && !slot.open);
    phone.disconnected(); phone.connected(31000, 50); check(has(answer(), "\"next\":\"Mapa novo\""));
    startMap(); check(has(block(0, image.substr(0, 1536)), "\"err\":\"image\"") && !mapSlot.open);
    { auto other = file; other[4] = 2; startMap(); check(has(block(0, other.substr(0, 1536)), "\"err\":\"format\"")); }
    start(image.size()); check(has(block(0, file.substr(0, 1536)), "\"err\":\"image\"") && !updater.isMap() && !slot.open);
    startMap(); sendAll(file, 0, 3072); check(has(start(image.size()), "\"ack\":0") && !mapSlot.open && slot.open); phone.receive("{\"t\":\"ota\",\"abort\":1}");
    // Asked on the device.
    phone.disconnected(); updater = Updater(); updater.begin(slot, "v1.3.0", "v1.4.0"); phone.connected(31000, 50); check(has(answer(), "\"bad\":\"v1.4.0\""));
    for (const char *code : {"latest", "rolled", "offline", "failed", "cable"}) {
        phone.checkUpdate(); check(answer() == "{\"t\":\"ota\",\"check\":1}" && updater.state() == State::Asking && updater.asked());
        tell("{\"t\":\"ota\",\"state\":\"checking\"}"); check(updater.state() == State::Asking);
        tell(std::string("{\"t\":\"ota\",\"state\":\"") + code + "\"}"); check(updater.state() == State::Result && !updater.text().empty());
        updater.clear(); check(updater.state() == State::Idle && !updater.asked());
    }
    phone.checkUpdate(); answer(); phone.tick(31000 + 59999); check(updater.state() == State::Asking); phone.tick(31000 + 60000); check(updater.state() == State::Result);
    updater.clear(); phone.checkUpdate(); tell("{\"t\":\"ota\",\"state\":\"sending\"}"); start(image.size()); check(updater.asked() && updater.state() == State::Receiving);
    phone.disconnected();
    Companion plain; plain.begin(sys); plain.connected(0, 50); plain.receive("{\"t\":\"ota\",\"n\":5000}"); plain.receive("\1abcdef"); plain.checkUpdate();
    printf("update: %d checks OK\n", checks);
}
