#include "pda/sync.h"
#include "pda/datetime.h"
#include <algorithm>
#include <cstring>
namespace pda {
namespace {
const char kinds[] = "ncea";
int kindIndex(char kind) { const char *p = kind ? strchr(kinds, kind) : nullptr; return p ? int(p - kinds) : -1; }
struct Hash {
    uint32_t value = 2166136261u;
    Hash &add(const std::string &text) { for (const char c : text) step(uint8_t(c)); step(0); return *this; }
    Hash &add(int64_t number) { for (int i = 0; i < 8; ++i) step(uint8_t(uint64_t(number) >> (i * 8))); return *this; }
    void step(uint8_t byte) { value = (value ^ byte) * 16777619u; }
};
// Whole UTF-8 characters up to the storage limit.
std::string clip(const std::string &text, size_t bytes) {
    if (text.size() <= bytes) return text;
    while (bytes && (uint8_t(text[bytes]) & 0xC0) == 0x80) --bytes;
    return text.substr(0, bytes);
}
void read(const json::Value &r, Note &x) { x.title = clip(r.text("title"), 256); x.text = clip(r.text("text"), limits::noteBytes); }
void read(const json::Value &r, Contact &x) {
    x.name = clip(r.text("name"), 256); x.phone = clip(r.text("phone"), 256); x.email = clip(r.text("email"), 256); x.detail = clip(r.text("detail"), 1024);
}
void read(const json::Value &r, Appointment &x) {
    x.title = clip(r.text("title"), 256); x.detail = clip(r.text("detail"), 2048);
    x.start = r.integer("start"); x.end = r.integer("end"); x.reminderMinutes = int16_t(std::max<int64_t>(-1, std::min<int64_t>(10080, r.integer("rem", -1))));
    if (x.end < x.start) x.end = 0;
    x.draft.clear();
}
void read(const json::Value &r, Alarm &x) {
    x.label = clip(r.text("label"), 256); x.hour = uint8_t(std::min<int64_t>(23, std::max<int64_t>(0, r.integer("h"))));
    x.minute = uint8_t(std::min<int64_t>(59, std::max<int64_t>(0, r.integer("m")))); x.days = uint8_t(r.integer("days") & 127); x.enabled = r.flag("on");
}
std::string write(const Note &x) { return json::Object().put("title", x.title).put("text", x.text).str(); }
std::string write(const Contact &x) { return json::Object().put("name", x.name).put("phone", x.phone).put("email", x.email).put("detail", x.detail).str(); }
std::string write(const Appointment &x) {
    return json::Object().put("title", x.title).put("detail", x.detail).put("start", x.start).put("end", x.end).put("rem", int(x.reminderMinutes)).str();
}
std::string write(const Alarm &x) { return json::Object().put("label", x.label).put("h", int(x.hour)).put("m", int(x.minute)).put("days", int(x.days)).put("on", int(x.enabled)).str(); }
bool drafting(const Appointment &x) { return !x.draft.empty(); }
template<class T> bool drafting(const T &) { return false; }
void renewed(System &s, Appointment &x, const Appointment &before) {
    x.alerted = before.alerted && before.start == x.start && before.reminderMinutes == x.reminderMinutes;
    // The phone already warned about reminders that were due before this copy.
    if (x.reminderMinutes >= 0 && s.clockValid() && s.utc() > x.start - x.reminderMinutes * 60 + 60) x.alerted = true;
}
void renewed(System &, Alarm &x, const Alarm &before) {
    if (before.hour != x.hour || before.minute != x.minute || before.days != x.days || before.enabled != x.enabled) x.at = 0;
}
template<class T> void renewed(System &, T &, const T &) {}
// Fields that are not shared stay as they were here.
void keep(const Alarm &before, Alarm &x) { x.at = before.at; }
template<class T> void keep(const T &, T &) {}
bool usable(const Appointment &x) { return validCivil(fromUtc(x.start, 0)) && (!x.end || validCivil(fromUtc(x.end, 0))); }
template<class T> bool usable(const T &) { return true; }
}
uint32_t SyncEngine::print(const Note &x) { return Hash().add(x.title).add(x.text).value; }
uint32_t SyncEngine::print(const Contact &x) { return Hash().add(x.name).add(x.phone).add(x.email).add(x.detail).value; }
uint32_t SyncEngine::print(const Appointment &x) { return Hash().add(x.title).add(x.detail).add(x.start).add(x.end).add(int64_t(x.reminderMinutes)).value; }
uint32_t SyncEngine::print(const Alarm &x) { return Hash().add(x.label).add(int64_t(x.hour) << 24 | int64_t(x.minute) << 16 | int64_t(x.days) << 8 | int64_t(x.enabled)).value; }

SyncLink *SyncEngine::link(char kind, uint32_t id) {
    for (auto &x : system_->state.sync.links) if (x.kind == kind && x.id == id) return &x;
    return nullptr;
}
SyncLink *SyncEngine::link(char kind, const std::string &uid) {
    for (auto &x : system_->state.sync.links) if (x.kind == kind && x.uid == uid) return &x;
    return nullptr;
}
// Text being typed is neither sent nor replaced.
bool SyncEngine::editing(uint32_t id) const {
    const auto &v = system_->state.session; return !v.home && v.view == 1 && v.document == id;
}
// A closed app keeps the draft of its last form: it would bring old text back.
void SyncEngine::leaveEditor(uint32_t id) {
    auto &v = system_->state.session;
    if (v.view == 1 && v.document == id) { v.view = 0; v.form = 0; v.editing = false; v.selected = 0; v.draft.clear(); }
}
void SyncEngine::connected() {
    online_ = false; force_ = false; allowed_.clear(); retry_.clear(); left_ = 0;
    for (unsigned i = 0; i < 4; ++i) { leftBy_[i] = 0; lastSent_[i] = 0; }
}
template<class T> bool SyncEngine::changed(const std::vector<T> &items, char kind) const {
    size_t linked = 0, links = 0;
    for (const auto &x : system_->state.sync.links) if (x.kind == kind) {
        ++links;
        const T *item = findById(items, x.id); if (!item) return true;
        if (!drafting(*item) && print(*item) != x.print) return true;
    }
    for (const auto &item : items) {
        bool found = false; for (const auto &x : system_->state.sync.links) if (x.kind == kind && x.id == item.id) { found = true; break; }
        if (found) ++linked; else if (!drafting(item)) return true;
    }
    return linked != links;
}
bool SyncEngine::pending(char kind) const {
    const auto &s = system_->state;
    return kind == 'n' ? changed(s.notes, kind) : kind == 'c' ? changed(s.contacts, kind) : kind == 'e' ? changed(s.appointments, kind) : changed(s.alarms, kind);
}
template<class T> void SyncEngine::entries(const std::vector<T> &items, char kind, std::string &list) {
    auto add = [&](uint32_t id, const std::string &uid, const std::string &token, int state) {
        if (list.size() > 1) list += ',';
        list += "[" + std::to_string(id) + "," + json::quote(uid) + "," + json::quote(token) + "," + std::to_string(state) + "]";
    };
    for (const auto &item : items) {
        const auto *known = link(kind, item.id); const bool busy = editing(item.id), draft = drafting(item);
        if (busy) again(kind);
        if (known) add(item.id, known->uid, known->token, !busy && !draft && print(item) != known->print);
        else if (!busy && !draft) add(item.id, "", "", 1);
    }
    for (const auto &x : system_->state.sync.links) if (x.kind == kind && !findById(items, x.id)) add(x.id, x.uid, x.token, 2);
}
void SyncEngine::manifest(char kind, std::vector<std::string> &out) {
    const int index = kindIndex(kind); if (index < 0) return;
    const auto &s = system_->state; std::string list = "["; size_t room = 0;
    if (kind == 'n') { entries(s.notes, kind, list); room = limits::notes - s.notes.size(); }
    else if (kind == 'c') { entries(s.contacts, kind, list); room = limits::contacts - s.contacts.size(); }
    else if (kind == 'e') { entries(s.appointments, kind, list); room = limits::events - s.appointments.size(); }
    else { entries(s.alarms, kind, list); room = limits::alarms - s.alarms.size(); }
    lastSent_[index] = system_->now() | 1;
    out.push_back(json::Object().put("t", "manifest").put("k", std::string(1, kind)).put("lib", s.sync.library)
        .put("room", uint32_t(room)).raw("s", list + "]").str());
}
void SyncEngine::record(char kind, uint32_t id, std::vector<std::string> &out) {
    const auto &s = system_->state; std::string body; uint32_t mark = 0;
    auto take = [&](const std::string &text, uint32_t value) { body = text; mark = value; };
    if (kind == 'n') { if (auto *x = findById(s.notes, id)) take(write(*x), print(*x)); }
    else if (kind == 'c') { if (auto *x = findById(s.contacts, id)) take(write(*x), print(*x)); }
    else if (kind == 'e') { if (auto *x = findById(s.appointments, id)) take(write(*x), print(*x)); }
    else if (auto *x = findById(s.alarms, id)) take(write(*x), print(*x));
    json::Object message; message.put("t", "rec").put("k", std::string(1, kind)).put("i", id);
    const auto *known = link(kind, id);
    message.put("u", known ? known->uid : std::string()).put("h", known ? known->token : std::string());
    if (body.empty()) message.put("gone", 1); else message.put("p", mark).raw("r", body);
    out.push_back(message.str());
}
template<class T> void SyncEngine::put(std::vector<T> &items, size_t limit, const json::Value &m) {
    auto &sync = system_->state.sync; const char kind = m.text("k")[0]; const std::string uid = m.text("u");
    T fresh; read(m["r"], fresh); if (uid.empty() || uid.size() > 64 || !usable(fresh)) return;
    SyncLink *known = link(kind, uid); T *item = known ? findById(items, known->id) : nullptr;
    if (item) {
        if (editing(item->id) || (!m.flag("force") && (drafting(*item) || print(*item) != known->print))) { again(kind); return; }
        const T before = *item; fresh.id = item->id; keep(before, fresh);
        *item = fresh; renewed(*system_, *item, before); leaveEditor(item->id);
    } else {
        if (items.size() >= limit) return;
        if (!known) {
            if (sync.links.size() >= limits::links) return;
            sync.links.emplace_back(); known = &sync.links.back(); known->kind = kind; known->uid = uid;
        }
        fresh.id = known->id = system_->state.allocateId();
        if (!fresh.id) { sync.links.erase(sync.links.begin() + (known - sync.links.data())); return; }
        renewed(*system_, fresh, T()); items.push_back(fresh); item = &items.back();
    }
    known->print = print(*item); known->token = clip(m.text("h"), 64); known->locked = m.flag("lock");
    system_->refreshed();
}
void SyncEngine::put(const json::Value &m) {
    auto &s = system_->state;
    switch (m.text("k")[0]) {
    case 'n': put(s.notes, limits::notes, m); break;
    case 'c': put(s.contacts, limits::contacts, m); break;
    case 'e': put(s.appointments, limits::events, m); break;
    case 'a': put(s.alarms, limits::alarms, m); break;
    }
}
void SyncEngine::ack(const json::Value &m) {
    auto &links = system_->state.sync.links; const char kind = m.text("k")[0];
    const uint32_t id = uint32_t(m.integer("i")); const std::string uid = m.text("u");
    if (!id || id >= system_->state.nextId || uid.empty() || uid.size() > 64) return;
    links.erase(std::remove_if(links.begin(), links.end(), [&](const SyncLink &x) { return x.kind == kind && x.uid == uid && x.id != id; }), links.end());
    SyncLink *known = link(kind, id);
    if (!known) { if (links.size() >= limits::links) return; links.emplace_back(); known = &links.back(); known->kind = kind; known->id = id; }
    known->uid = uid; known->token = clip(m.text("h"), 64); known->print = uint32_t(m.integer("p")); known->locked = m.flag("lock");
    system_->changed(true);
}
template<class T> void SyncEngine::remove(std::vector<T> &items, const json::Value &m) {
    auto &links = system_->state.sync.links; const char kind = m.text("k")[0];
    SyncLink *known = link(kind, m.text("u")); if (!known) return;
    const uint32_t id = known->id; const T *item = findById(items, id);
    if (item) {
        // Changed here after the list was sent: the phone gets it back instead.
        if (editing(id) || (!m.flag("force") && (drafting(*item) || print(*item) != known->print))) { again(kind); return; }
        leaveEditor(id); items.erase(items.begin() + (item - items.data()));
    }
    links.erase(links.begin() + (known - links.data())); system_->refreshed();
}
void SyncEngine::remove(const json::Value &m) {
    auto &s = system_->state;
    switch (m.text("k")[0]) {
    case 'n': remove(s.notes, m); break;
    case 'c': remove(s.contacts, m); break;
    case 'e': remove(s.appointments, m); break;
    case 'a': remove(s.alarms, m); break;
    }
}
bool SyncEngine::receive(const json::Value &m, std::vector<std::string> &out) {
    const std::string type = m.text("t"), kind = m.text("k");
    if (type == "sync-ask") {
        auto &sync = system_->state.sync; const std::string library = m.text("lib");
        if (library.empty() || library.size() > 64) return true;
        // Another library (new phone, app data erased): forget the old ties. The
        // records stay and are matched again by their content.
        if (library != sync.library) { sync.links.clear(); sync.library = library; system_->changed(true); }
        online_ = true;
        if (m.has("all")) allowed_ = m.text("all");
        for (const char k : kind) manifest(k, out);
        return true;
    }
    if (type != "put" && type != "ack" && type != "del" && type != "get" && type != "sync-done") return false;
    const int index = kind.size() == 1 ? kindIndex(kind[0]) : -1;
    if (index < 0 || !online_) return true;
    if (type == "put") put(m);
    else if (type == "ack") ack(m);
    else if (type == "del") remove(m);
    else if (type == "get") { for (const auto &id : m["i"].items) record(kind[0], uint32_t(id.integer()), out); }
    else {
        leftBy_[index] = unsigned(m.integer("left")); left_ = leftBy_[0] + leftBy_[1] + leftBy_[2] + leftBy_[3];
        lastDone_ = system_->utc();
    }
    return true;
}
void SyncEngine::tick(uint32_t now, std::vector<std::string> &out) {
    if (!online_ || uint32_t(now - lastTick_) < 1000) return;
    lastTick_ = now;
    if (force_) { force_ = false; for (const char k : allowed_) manifest(k, out); return; }
    const auto &v = system_->state.session;
    const bool open = !v.home && v.view == 1;
    // Without storage nothing is ever saved: the changes stay here.
    const bool saved = !system_->dirty() && checked_ != system_->store.generation();
    if (!saved && (retry_.empty() || open)) return;
    bool waiting = false;
    for (const char k : allowed_) {
        const int index = kindIndex(k); if (index < 0) continue;
        const bool again = !open && retry_.find(k) != std::string::npos;
        if (!again && !pending(k)) continue;
        // One round at a time: answers of the last list may still be coming.
        if (lastSent_[index] && uint32_t(now - lastSent_[index]) < 8000) { waiting = true; continue; }
        if (again) retry_.erase(std::remove(retry_.begin(), retry_.end(), k), retry_.end());
        manifest(k, out);
    }
    if (!waiting) checked_ = system_->store.generation();
}
}
