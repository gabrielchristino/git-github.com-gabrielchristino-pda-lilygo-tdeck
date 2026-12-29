// Runs everyday requests (tests/assistant/*.txt) against a known set of records.
// assistant_requests.exe [-v] file...   Exit code 1 when any request fails.
#include "pda/assistant.h"
#include "pda/datetime.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
using namespace pda;
class Memory : public StorageBackend {
public:
    std::vector<uint8_t> slots[2];
    bool ready() const override { return true; }
    bool exists(int i) const override { return !slots[i].empty(); }
    bool read(int i, std::vector<uint8_t> &out) override { out = slots[i]; return !out.empty(); }
    bool write(int i, const std::vector<uint8_t> &data) override { slots[i] = data; return true; }
    const char *description() const override { return "test"; }
};
class Clock : public Platform { public: int64_t epoch = 0; int64_t utc() const override { return epoch; } };
static std::string plain(const std::string &s) {
    static const char *from[] = {"á","à","â","ã","é","ê","í","ó","ô","õ","ú","ç","Á","Â","Ã","É","Ê","Í","Ó","Ô","Ú","Ç"};
    static const char to[] = "aaaaeeiooouc" "aaaeeioouc";
    std::string out;
    for (size_t i = 0; i < s.size();) {
        size_t n = 0;
        for (size_t k = 0; k < 22 && !n; ++k) if (!s.compare(i, 2, from[k])) { out += to[k]; n = 2; }
        if (!n) { out += s[i] >= 'A' && s[i] <= 'Z' ? char(s[i] + 32) : s[i]; n = 1; }
        i += n;
    }
    return out;
}
class Host : public AssistantHost {
public:
    Companion phone; bool opened = false;
    int battery() const override { return 82; }
    RequestLog log;
    bool open(AppId) override { opened = true; return true; }
    RequestLog *requests() override { return &log; }
    Companion *companion() override { return &phone; }
};
struct World {
    Memory memory; Clock clock; System sys; Assistant chat;
    Host host;
    int64_t at(const char *text) { CivilTime t; parseCivil(text, t); return toUtc(t, -180); }
    World() {
        sys.begin(&memory, &clock, 0); clock.epoch = at("04/11/2026 10:00"); sys.state.preferences.timezoneMinutes = -180; sys.tick(1);
        auto event = [&](const char *title, const char *when) { Appointment a; a.id = sys.state.allocateId(); a.title = title; a.start = at(when); sys.state.appointments.push_back(a); };
        event("Reunião com João", "04/11/2026 15:00"); event("Academia", "05/11/2026 07:00"); event("Dentista", "06/11/2026 14:00"); event("Aniversário da Isabel", "12/11/2026 09:00");
        auto note = [&](const char *title, const char *text) { Note n; n.id = sys.state.allocateId(); n.title = title; n.text = text; sys.state.notes.push_back(n); };
        note("Compras", "leite, pão e café"); note("Ideias", "horta na varanda");
        auto contact = [&](const char *name, const char *phone) { Contact c; c.id = sys.state.allocateId(); c.name = name; c.phone = phone; sys.state.contacts.push_back(c); };
        contact("Tamires Souza", "11 98888-1111"); contact("Zé da Oficina", "11 3333-2222"); contact("Mãe", "11 97777-0000");
        Alarm alarm; alarm.id = sys.state.allocateId(); alarm.label = "Trabalho"; alarm.hour = 6; alarm.minute = 30; alarm.days = 31; sys.state.alarms.push_back(alarm);
        host.phone.begin(sys); host.phone.connected(0, 82); chat.attach(&host);
        host.phone.receive("{\"t\":\"phone\",\"bat\":64}");
        host.phone.receive("{\"t\":\"weather\",\"temp\":297,\"hi\":301,\"lo\":291,\"code\":801,\"txt\":\"Parcialmente nublado\",\"loc\":\"Aqui\"}");
        host.phone.receive("{\"t\":\"musicinfo\",\"track\":\"Águas de Março\",\"artist\":\"Tom Jobim\"}");
        host.phone.receive("{\"t\":\"notify\",\"id\":7,\"src\":\"WhatsApp\",\"title\":\"Tamires\",\"body\":\"vamos almoçar?\",\"reply\":true}");
        drain();
    }
    int drain() {
        int n = 0;
        std::string m; while (host.phone.next(m)) ++n;
        return n;
    }
    std::string print() const {
        const State &s = sys.state; std::string out;
        for (const auto &x : s.notes) out += x.title + x.text + ';';
        for (const auto &x : s.contacts) out += x.name + x.phone + ';';
        for (const auto &x : s.appointments) out += x.title + x.detail + std::to_string(x.start) + ';';
        for (const auto &x : s.alarms) out += x.label + std::to_string(x.hour * 60 + x.minute) + char('0' + x.enabled) + std::to_string(x.days) + ';';
        return out + std::to_string(s.timerMs) + std::to_string(s.timerRunning) + std::to_string(s.preferences.brightness) + std::to_string(s.preferences.sound);
    }
    std::string ask(const std::string &text) {
        if (text == "(previsao)") { // The phone sends the forecast: today and tomorrow.
            const auto noon = std::to_string((long long)at("04/11/2026 12:00")), next = std::to_string((long long)at("05/11/2026 12:00"));
            host.phone.receive("{\"t\":\"forecast\",\"at\":" + std::to_string((long long)at("04/11/2026 09:50")) + ",\"temp\":23,\"code\":800,\"hours\":[[" + noon + ",27,500,70]],\"days\":[["
                + noon + ",28,17,500,70,0,0,8],[" + next + ",31,20,211,85,0,0,9]]}");
            return "";
        }
        auto reply = chat.respond(sys, text);
        return reply;
    }
};
int main(int argc, char **argv) {
    bool verbose = false; int failed = 0;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "-v")) { verbose = true; continue; }
        std::ifstream file(argv[i]); std::string line; int total = 0, right = 0;
        if (!file) { printf("Arquivo ausente: %s\n", argv[i]); return 2; }
        while (std::getline(file, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const auto arrow = line.find(" => "); if (line.empty() || line[0] == '#' || arrow == std::string::npos) continue;
            const std::string request = line.substr(0, arrow); std::string expected = line.substr(arrow + 4);
            std::unique_ptr<World> w(new World); auto before = w->print(); std::string reply; ++total;
            int sent = 0; bool ok = true;
            // Turns: only the last answer counts, and only "sim" may change data.
            for (size_t at = 0; at != std::string::npos;) {
                const auto next = request.find(" ;; ", at); const auto turn = request.substr(at, next == std::string::npos ? next : next - at);
                if (turn == "sim" && next != std::string::npos) before.clear();
                reply = w->ask(turn); sent += w->drain(); if (before.empty()) before = w->print();
                ok = ok && w->print() == before; at = next == std::string::npos ? next : next + 4;
            }
            if (expected == "-") {
                w->ask("sim"); sent += w->drain(); ok = ok && !sent && w->print() == before;
                ok = ok && !w->host.opened;
            } else for (expected += '|'; !expected.empty(); expected.erase(0, expected.find('|') + 1))
                ok = ok && plain(reply).find(plain(expected.substr(0, expected.find('|')))) != std::string::npos;
            right += ok;
            if (!ok || verbose) printf("%s %s\n      %s\n", ok ? "ok   " : "FALHA", request.c_str(), reply.empty() ? "(não entendeu)" : reply.c_str());
        }
        printf("%s: %d de %d certos\n", argv[i], right, total); failed += total - right;
    }
    return failed ? 1 : 0;
}
