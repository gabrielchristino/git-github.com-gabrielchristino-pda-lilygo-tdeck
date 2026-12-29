#include "pda/companion.h"
#include "pda/datetime.h"
#include "host_crypto.h"
#include <cstdio>
#include <cstdlib>
using namespace pda;
static int checks;
static void check(bool ok, const char *what) { ++checks; if (!ok) { printf("FALHOU: %s\n", what); exit(1); } }
class Memory : public StorageBackend {
public:
    std::vector<uint8_t> slots[2]; bool online = true, fail = false;
    bool ready() const override { return online; }
    bool exists(int i) const override { return !slots[i].empty(); }
    bool read(int i, std::vector<uint8_t> &data) override { data = slots[i]; return !data.empty(); }
    bool write(int i, const std::vector<uint8_t> &data) override { if (fail) return false; slots[i] = data; return true; }
    bool initialize() override { return true; }
    const char *description() const override { return "memory"; }
};
class Clock : public Platform {
public:
    int64_t epoch = 1798459200; int alerts = 0; // 2026-12-28 12:00 UTC, a Monday
    int64_t utc() const override { return epoch; }
    bool setUtc(int64_t v) override { epoch = v; return true; }
    void alert() override { ++alerts; }
    void stopAlert() override {}
};
static std::string hex(const uint8_t *p, size_t n) { std::string s; char b[3]; for (size_t i = 0; i < n; ++i) { snprintf(b, 3, "%02x", p[i]); s += b; } return s; }
static void jsonTests() {
    json::Value v;
    check(json::parse(" {\"a\":[1,-2.5,true,null],\"b\":\"\\u00e7\\ud83d\\ude00\\n\",\"c\":{\"d\":9007199254740991}} ", v), "json");
    check(v["a"].size() == 4 && v["a"].at(1).number == -2.5 && v["a"].at(2).boolean && v["b"].string == "ç\xF0\x9F\x98\x80\n" && v["c"]["d"].integer() == 9007199254740991LL, "json values");
    check(v["x"]["y"].text("z").empty() && v["a"].at(9).integer(7) == 7, "missing members");
    for (const char *bad : {"", "{", "{\"a\"}", "[1,]", "\"a", "{\"a\":1}x", "01x", "nul", "\"\\q\"", "[[[[[[[[[[1]]]]]]]]]]", "{\"a\":1e999}"}) check(!json::parse(bad, v), bad);
    const std::string text = "a\"b\\c\nd\x01 ç/";
    check(json::parse(json::Object().put("t", text).str(), v) && v.text("t") == text, "json round trip");
    std::string raw; check(json::parse("\"a\\u0000b\"", v) && v.string == "ab", "no NUL"); 
    check(base64(reinterpret_cast<const uint8_t *>("abcd"), 4) == "YWJjZA==" && unbase64("YWJjZA==", raw) && raw == "abcd" && unbase64("YWJj", raw) && raw == "abc" && !unbase64("YW=j", raw) && !unbase64("YWJ", raw), "base64");
}
static std::string phoneSeal(HostCrypto &crypto, const uint8_t session[32], uint64_t counter, const std::string &text) {
    uint8_t iv[12] = {1}; for (int i = 0; i < 8; ++i) iv[4 + i] = uint8_t(counter >> (56 - i * 8));
    std::vector<uint8_t> data(text.size() + 16); crypto.seal(session, iv, reinterpret_cast<const uint8_t *>(text.data()), text.size(), data.data());
    return "\x10GB(" + json::Object().put("t", "x").put("c", int64_t(counter)).put("d", base64(data.data(), data.size())).str() + ")";
}
static void secureTests() {
    HostCrypto crypto; uint8_t key[32];
    check(cleanLinkCode(" abcd-efgh jklm") == "ABCDEFGHJKLM" && cleanLinkCode("ABCD-EFGH-JKL1").empty() && cleanLinkCode("ABC").empty(), "code");
    check(deriveLinkKey(crypto, "ABCD-EFGH-JKLM", key), "key");
    const std::string code = makeLinkCode(crypto); check(code.size() == 14 && cleanLinkCode(code).size() == 12 && code != makeLinkCode(crypto), "new code");
    // The same values are checked by SecureLinkTest.java in the app.
    uint8_t mac[32]; crypto.hmac(key, 32, reinterpret_cast<const uint8_t *>("pda1"), 4, mac);
    uint8_t iv[12] = {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 7}, sealed[18]; crypto.seal(key, iv, reinterpret_cast<const uint8_t *>("oi"), 2, sealed);
    printf("key %s\nhmac %s\ngcm %s\n", hex(key, 32).c_str(), hex(mac, 32).c_str(), hex(sealed, 18).c_str());
    SecureLink link; std::string out; link.begin(crypto, key);
    check(link.line("GB({\"t\":\"notify\"})", out) == SecureLink::Result::Ignored && link.seal("{}").empty(), "clear lines ignored");
    uint8_t nP[16] = {5, 6, 7};
    check(link.line("\x10GB(" + json::Object().put("t", "pda").put("v", 1).put("n", base64(nP, 16)).str() + ")", out) == SecureLink::Result::Reply, "greeting");
    json::Value hi; std::string nT; check(json::parse(out, hi) && hi.text("t") == "pda-hi" && unbase64(hi.text("n"), nT) && nT.size() == 16, "answer");
    uint8_t mix[36], session[32]; memcpy(mix, "pda1", 4); memcpy(mix + 4, nT.data(), 16); memcpy(mix + 20, nP, 16); crypto.hmac(key, 32, mix, 36, session);
    const std::string first = phoneSeal(crypto, session, 1, "{\"t\":\"olá\"}");
    check(!link.authenticated() && link.line(first, out) == SecureLink::Result::Message && out == "{\"t\":\"olá\"}" && link.authenticated(), "message");
    check(link.line(first, out) == SecureLink::Result::Rejected, "no replay");
    check(link.line(phoneSeal(crypto, session, 4, "4"), out) == SecureLink::Result::Message && link.line(phoneSeal(crypto, session, 3, "3"), out) == SecureLink::Result::Message, "swapped lines");
    check(link.line(phoneSeal(crypto, session, 3, "3"), out) == SecureLink::Result::Rejected && link.line(phoneSeal(crypto, session, 200, "9"), out) == SecureLink::Result::Message && link.line(phoneSeal(crypto, session, 2, "2"), out) == SecureLink::Result::Rejected, "window");
    std::string broken = phoneSeal(crypto, session, 201, "abcdef"); broken[broken.size() - 8] ^= 1; check(link.line(broken, out) == SecureLink::Result::Rejected, "tampered");
    uint8_t other[32] = {}; check(link.line(phoneSeal(crypto, other, 202, "a"), out) == SecureLink::Result::Rejected, "wrong key");
    json::Value x; std::string data; check(json::parse(link.seal("{\"t\":\"status\"}"), x) && x.integer("c") == 1 && unbase64(x.text("d"), data), "sealed");
    uint8_t back[12] = {2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}; std::string plain(data.size() - 16, 0);
    check(crypto.open(session, back, reinterpret_cast<const uint8_t *>(data.data()), data.size(), reinterpret_cast<uint8_t *>(&plain[0])) && plain == "{\"t\":\"status\"}", "phone reads");
    link.reset(); check(link.line(phoneSeal(crypto, session, 300, "a"), out) == SecureLink::Result::Ignored, "new connection needs a greeting");
}
struct Rig {
    Memory memory; Clock clock; System sys; Companion phone; uint32_t now = 0;
    Rig() { sys.begin(&memory, &clock, 0); phone.begin(sys); }
    void step(uint32_t ms) { for (; ms >= 500; ms -= 500) { now += 500; if (now % 1000 == 0) ++clock.epoch; sys.tick(now); phone.tick(now); } }
    void say(const std::string &m) { phone.receive(m); }
    std::vector<json::Value> heard() { std::vector<json::Value> all; std::string m; while (phone.next(m)) { json::Value v; check(json::parse(m, v), "valid message"); all.push_back(v); } return all; }
    json::Value last(const char *type) { json::Value found; for (const auto &x : heard()) if (x.text("t") == type) found = x; return found; }
    void start() { phone.connected(now, 80); say("{\"t\":\"sync-ask\",\"lib\":\"L1\",\"k\":\"ncea\",\"all\":\"ncea\"}"); }
};
static void syncTests() {
    Rig r; Note n; n.id = r.sys.state.allocateId(); n.title = "Compras"; n.text = "leite"; r.sys.state.notes.push_back(n); r.sys.save();
    r.start(); auto first = r.heard();
    check(first.size() == 6 && first[0].text("t") == "ver" && first[1].integer("bat") == 80 && first[2].text("k") == "n" && first[2].integer("room") == 31, "manifests");
    check(first[2]["s"].size() == 1 && first[2]["s"].at(0).at(0).integer() == n.id && first[2]["s"].at(0).at(3).integer() == 1, "new note listed");
    r.say(json::Object().put("t", "get").put("k", "n").raw("i", "[" + std::to_string(n.id) + "]").str()); const auto rec = r.last("rec");
    check(rec["r"].text("title") == "Compras" && rec["r"].text("text") == "leite" && uint32_t(rec.integer("p")) == SyncEngine::print(n), "record");
    r.say(json::Object().put("t", "ack").put("k", "n").put("i", n.id).put("u", "n1").put("h", "t1").put("p", rec.integer("p")).str());
    r.say("{\"t\":\"sync-done\",\"k\":\"n\",\"left\":2}"); check(r.phone.sync().left() == 2 && r.sys.state.sync.links.size() == 1, "agreed");
    r.step(12000); check(r.last("manifest").text("k").empty(), "quiet when equal");
    r.sys.state.notes[0].text = "leite e pão"; r.sys.changed(); r.step(12000); auto m = r.last("manifest");
    check(m.text("k") == "n" && m["s"].at(0).at(1).string == "n1" && m["s"].at(0).at(2).string == "t1" && m["s"].at(0).at(3).integer() == 1, "local change reported once saved");
    // The phone may not overwrite what changed here after the list.
    r.say("{\"t\":\"put\",\"k\":\"n\",\"u\":\"n1\",\"h\":\"t2\",\"r\":{\"title\":\"X\",\"text\":\"Y\"}}"); check(r.sys.state.notes[0].text == "leite e pão", "local change kept");
    r.step(10000); check(r.last("manifest").text("k") == "n", "and listed again");
    r.say("{\"t\":\"put\",\"k\":\"n\",\"u\":\"n1\",\"h\":\"t2\",\"force\":1,\"r\":{\"title\":\"X\",\"text\":\"Y\"}}"); check(r.sys.state.notes[0].text == "Y" && r.sys.state.sync.links[0].token == "t2", "forced");
    // A note open in the editor waits.
    auto &v = r.sys.state.session; v.home = false; v.app = 1; v.view = 1; v.document = n.id;
    r.say("{\"t\":\"put\",\"k\":\"n\",\"u\":\"n1\",\"h\":\"t3\",\"r\":{\"title\":\"X\",\"text\":\"Z\"}}"); check(r.sys.state.notes[0].text == "Y", "open note kept");
    r.step(12000); r.heard(); v.home = true; r.step(9000); m = r.last("manifest"); check(m.text("k") == "n" && m["s"].at(0).at(3).integer() == 0, "asked again after closing");
    r.say("{\"t\":\"put\",\"k\":\"n\",\"u\":\"n1\",\"h\":\"t3\",\"r\":{\"title\":\"X\",\"text\":\"Z\"}}"); check(r.sys.state.notes[0].text == "Z" && v.view == 0, "closed note replaced");
    r.say("{\"t\":\"put\",\"k\":\"e\",\"u\":\"c9@1\",\"h\":\"q\",\"lock\":1,\"r\":{\"title\":\"Reunião\",\"detail\":\"\",\"start\":1798462800,\"end\":0,\"rem\":10}}");
    check(r.sys.state.appointments.size() == 1 && r.sys.locked(r.sys.state.appointments[0].id) && !r.sys.state.appointments[0].alerted, "locked event");
    r.say("{\"t\":\"put\",\"k\":\"e\",\"u\":\"c10\",\"h\":\"q\",\"r\":{\"title\":\"Passou\",\"start\":1798455600,\"end\":1798459300,\"rem\":10}}");
    check(r.sys.state.appointments[1].alerted, "old reminder stays quiet");
    r.say("{\"t\":\"del\",\"k\":\"e\",\"u\":\"c10\"}"); check(r.sys.state.appointments.size() == 1 && r.sys.state.sync.links.size() == 2, "removed");
    r.sys.state.appointments.clear(); r.sys.changed(); r.step(12000); bool gone = false; for (const auto &x : r.heard()) if (x.text("k") == "e" && x["s"].size() == 1 && x["s"].at(0).at(3).integer() == 2) gone = true;
    check(gone, "deletion reported");
    r.sys.save(); System again; check(again.begin(&r.memory, &r.clock, 0) == LoadResult::Loaded && again.state.sync.links.size() == 2 && again.state.sync.library == "L1" && again.state.sync.links[0].token == "t3", "links saved");
    r.say("{\"t\":\"sync-ask\",\"lib\":\"L2\",\"k\":\"n\"}"); check(r.sys.state.sync.links.empty() && r.sys.state.notes.size() == 1, "another library keeps the records");
    for (const char *bad : {"{\"t\":\"put\"}", "{\"t\":\"put\",\"k\":\"n\"}", "{\"t\":\"put\",\"k\":\"zz\",\"u\":\"a\"}", "{\"t\":\"ack\",\"k\":\"n\",\"i\":99999,\"u\":\"a\"}", "{\"t\":\"del\",\"k\":\"n\"}", "{\"t\":\"get\",\"k\":\"n\"}",
        "{\"t\":\"put\",\"k\":\"e\",\"u\":\"z\",\"r\":{\"start\":-99999999999999}}", "{\"t\":\"sync-ask\"}", "[]", "x"}) r.say(bad);
    { std::vector<uint8_t> b; check(encodeSnapshot(r.sys.state, 1, b), "still valid"); }
    check( r.sys.state.notes.size() == 1 && r.sys.state.appointments.empty(), "bad messages change nothing");
    for (int i = 0; i < 40; ++i) r.say(json::Object().put("t", "put").put("k", "n").put("u", "m" + std::to_string(i)).put("h", "1").raw("r", "{\"title\":\"a\",\"text\":\"b\"}").str());
    check(r.sys.state.notes.size() == limits::notes && r.sys.save(), "limit respected");
    Rig d; d.start(); d.heard(); d.memory.fail = true; Contact c; c.id = d.sys.state.allocateId(); c.name = "Isabel"; d.sys.state.contacts.push_back(c); d.sys.changed(true); d.step(12000);
    check(d.last("manifest").text("k").empty(), "unsaved data stays here"); d.memory.fail = false; d.step(12000); check(d.last("manifest").text("k") == "c", "sent once saved");
}
static void alarmTests() {
    Alarm a; a.hour = 7; a.minute = 30; const int64_t now = 1798459200; // Monday 09:00 in UTC-3
    check(nextRing(a, now, -180) == now + 22 * 3600 + 1800, "once, tomorrow");
    a.days = 1; check(nextRing(a, now, -180) == now + 7 * 86400 - 5400, "next monday"); a.days = 2; check(nextRing(a, now, -180) == now + 81000, "tuesday");
    a.hour = 9; a.minute = 1; a.days = 1; check(nextRing(a, now, -180) == now + 60, "today"); a.days = 64; check(nextRing(a, now, -180) == now + 6 * 86400 + 60, "sunday");
    Rig r; r.sys.state.preferences.timezoneMinutes = -180; r.sys.configure();
    a.id = r.sys.state.allocateId(); a.days = 0; a.label = "Remédio"; r.sys.state.alarms.push_back(a);
    Alarm b = a; b.id = r.sys.state.allocateId(); b.days = 127; b.minute = 2; r.sys.state.alarms.push_back(b);
    r.step(59000); check(!r.clock.alerts, "not yet"); r.step(2500);
    check(r.clock.alerts && r.sys.notification() == "Alarme 09:01\nRemédio" && !r.sys.state.alarms[0].enabled && r.sys.timerAlertActive(), "rings once"); r.sys.dismissNotification();
    r.step(60000); check(r.sys.timerAlertActive() && r.sys.state.alarms[1].enabled && r.sys.state.alarms[1].at > r.clock.epoch + 86000, "daily keeps on");
    const int before = r.clock.alerts; r.step(300000); check(!r.sys.timerAlertActive() && r.clock.alerts > before, "stops by itself"); r.sys.dismissNotification();
    r.clock.epoch = r.sys.state.alarms[1].at + 3600; r.step(2000); check(r.sys.notification().empty() && r.sys.state.alarms[1].at > r.clock.epoch, "missed while off");
    r.sys.save(); System again; check(again.begin(&r.memory, &r.clock, 0) == LoadResult::Loaded && again.state.alarms.size() == 2 && again.state.alarms[1].at == r.sys.state.alarms[1].at, "alarms saved");
    check(alarmDays(0) == "Uma vez" && alarmDays(31) == "Segunda a sexta" && alarmDays(5) == "seg qua", "days");
}
static void settingsTests() {
    Rig r; r.start(); r.step(1000); auto &p = r.sys.state.preferences;
    auto m = r.last("cfg"); check(m.integer("light") == p.brightness && m.integer("off") == p.offSeconds && m.flag("sound") == p.sound, "settings told on connection");
    r.step(2000); check(r.last("cfg").text("t").empty(), "told once");
    r.say("{\"t\":\"cfg\",\"light\":5}"); r.step(1000); m = r.last("cfg"); check(p.brightness == 5 && p.offSeconds == 120 && p.sound && m.integer("light") == 5, "only the brightness");
    r.say("{\"t\":\"cfg\",\"off\":20,\"sound\":false}"); r.step(1000); check(p.offSeconds == 20 && p.dimSeconds == 20 && !p.sound, "screen time and sound");
    r.say("{\"t\":\"cfg\",\"light\":0,\"off\":99999}"); r.step(1000); m = r.last("cfg"); check(p.brightness == 5 && p.offSeconds == 20 && m.integer("light") == 5 && m.integer("off") == 20, "outside the limits: answers with what stayed");
    r.say("{\"t\":\"cfg\",\"off\":0}"); check(p.offSeconds == 0, "screen always on"); std::vector<uint8_t> b; check(encodeSnapshot(r.sys.state, 1, b), "still valid");
    r.step(1000); r.heard(); p.sound = true; r.step(1000); check(r.last("cfg").flag("sound"), "change made on the PDA");
}
static void phoneTests() {
    Rig r; r.start(); r.heard(); PhoneNotice banner;
    r.say("{\"t\":\"notify\",\"id\":5,\"src\":\"WhatsApp\",\"title\":\"Isabel \xF0\x9F\x98\x80\",\"body\":\"Oi — tudo \xE2\x82\xAC""5\xF0\x9F\x91\x8D?\",\"reply\":true}");
    check(r.phone.unread() == 1 && r.phone.takeBanner(banner) && banner.title == "Isabel 😀" && banner.text == "Oi — tudo EUR5👍?" && !r.phone.takeBanner(banner), "notice");
    r.say("{\"t\":\"notify\",\"id\":5,\"src\":\"WhatsApp\",\"title\":\"Isabel 😀\",\"body\":\"Oi — tudo EUR5👍?\",\"reply\":true}"); check(r.phone.notices().size() == 1 && !r.phone.takeBanner(banner), "repeated notice is quiet");
    check(r.phone.reply(5, "ok") && r.phone.unread() == 0, "reply"); auto m = r.last("notify"); check(m.text("n") == "reply" && m.text("msg") == "ok" && m.integer("id") == 5, "reply sent");
    r.phone.dismiss(5); check(r.last("notify").text("n") == "dismiss" && r.phone.notices().empty() && !r.phone.reply(5, "x"), "dismiss");
    for (int i = 0; i < 60; ++i) r.say(json::Object().put("t", "notify").put("id", 100 + i).put("title", "t").str());
    check(r.phone.notices().size() == Companion::maxNotices && r.phone.notices()[0].id == 159, "bounded");
    r.say("{\"t\":\"notify-\",\"id\":159}"); check(!r.phone.notice(159), "removed by the phone");
    r.say("{\"t\":\"call\",\"cmd\":\"incoming\",\"name\":\"Isabel\",\"number\":\"11\"}"); check(r.phone.call().ringing && r.phone.call().name == "Isabel", "call"); r.say("{\"t\":\"call\",\"cmd\":\"end\"}"); check(!r.phone.call().ringing, "call ended");
    r.say("{\"t\":\"musicinfo\",\"artist\":\"A\",\"track\":\"B\"}"); r.say("{\"t\":\"musicstate\",\"state\":\"play\"}"); check(r.phone.music().playing && r.phone.music().track == "B", "music");
    r.say("{\"t\":\"weather\",\"temp\":298,\"hi\":303,\"lo\":291,\"txt\":\"Sol\",\"code\":800}"); check(r.phone.weather().valid && r.phone.weather().temp == 25, "weather");
    // The forecast: asked for, kept for the next start and read again.
    auto &w = r.phone; r.heard(); w.refreshWeather(); check(w.weatherAsked() && r.last("weather").flag("now"), "a new reading is asked");
    r.step(500); r.step(30 * 60000); check(!w.weatherAsked() && r.last("weather").text("t") == "weather", "given up, then asked again after half an hour");
    r.say("{\"t\":\"forecast\",\"at\":1798459200,\"loc\":\"Lugar\",\"temp\":24,\"feels\":26,\"code\":801,\"hum\":70,\"wind\":12,\"dir\":135,\"hours\":[[1798459200,24,801,5],[1798462800,26,500,60],[1798466400,27,800,30]],"
        "\"days\":[[1798470000,28,19,801,60,1798446000,1798495200,9],[1798556400,30,-2,211,80,0,0,3]]}");
    check(!w.weatherAsked() && w.takeForecastChanged() && !w.takeForecastChanged(), "forecast arrived"); const Forecast &f = w.forecast(); Forecast::Now now;
    check(f.valid && f.hours.size() == 3 && f.days.size() == 2 && f.days[1].low == -2 && f.feels == 26, "forecast read");
    check(f.now(1798459300, now) && now.temp == 24 && now.measured, "fresh reading"); check(f.now(1798466500, now) && now.temp == 27 && !now.measured, "an old one gives way to the hours");
    check(!f.now(1798480000, now), "nothing after the last hour"); check(f.rainAhead(1798459200, -180) == 60 && f.rainAhead(1798466500, -180) == 30, "rain left today");
    check(!f.night(1798459200, -180) && f.night(1798440000, -180) && f.night(1798500000, -180), "night by the sun");
    check(f.day(20261229, -180) == &f.days[1] && !f.day(20261231, -180), "days by date"); check(!strcmp(windName(135), "SE") && !strcmp(windName(350), "N"), "wind");
    const std::string kept = f.encode(); Companion other; other.restoreForecast(kept); check(other.forecast().encode() == kept && !other.takeForecastChanged(), "kept forecast");
    other.restoreForecast("lixo"); other.restoreForecast("{\"t\":\"forecast\",\"at\":1,\"temp\":1,\"days\":[]}"); check(other.forecast().encode() == kept, "a broken one changes nothing");
    r.say(kept); check(!w.takeForecastChanged(), "the same forecast is not written again");
    r.say("{\"t\":\"forecast\",\"why\":\"location\"}"); check(w.weatherBlocked() && f.valid, "no location: the last one stays"); r.say(kept); check(!w.weatherBlocked(), "location allowed again");
    r.say("{\"t\":\"time\",\"utc\":1798500000,\"tz\":-180}"); check(r.clock.epoch == 1798500000 && r.sys.state.preferences.timezoneMinutes == -180, "time");
    r.say("{\"t\":\"find\",\"n\":true}"); check(r.sys.timerAlertActive(), "find me"); r.say("{\"t\":\"find\",\"n\":false}"); check(!r.sys.timerAlertActive(), "found");
    { Rig s; s.start(); auto &p = s.sys.state.preferences; p.sound = false; int &rung = s.clock.alerts;
      s.sys.notify("x"); s.sys.ring("Alarme"); s.step(4000); check(!rung, "muted alarm stays quiet"); s.sys.dismissNotification();
      s.say("{\"t\":\"find\",\"n\":true}"); check(rung == 1, "find rings while muted"); s.step(3000); check(rung == 3 && !p.sound, "keeps ringing, still muted");
      s.sys.ring("Alarme"); s.step(3000); check(rung > 4, "an alarm does not hush it"); s.say("{\"t\":\"find\",\"n\":false}");
      int before = rung; s.step(4000); s.sys.notify("x"); s.sys.ring("Alarme"); s.step(4000); check(rung == before, "muted again once found"); s.sys.dismissNotification();
      s.say("{\"t\":\"find\",\"n\":true}"); s.step(302000); before = rung; s.sys.notify("x"); s.step(3000); check(rung == before, "muted again after five minutes"); }
    r.phone.findPhone(true); r.step(31000); check(!r.phone.finding() && !r.last("findPhone").flag("n"), "find stops");
    r.phone.setBattery(79); check(r.last("status").text("t").empty(), "small battery change"); r.phone.setBattery(70); check(r.last("status").integer("bat") == 70, "battery");
    // SMS: the phone's answer, a refusal, no answer and a lost link each end in one notice.
    const size_t others = r.phone.notices().size();
    check(!r.phone.sendSms("Isabel", "", "oi") && !r.phone.sendSms("Isabel", "123", ""), "sms needs number and text");
    check(r.phone.sendSms("Isabel", "+55 (11) 98888-1111", "já \"vou\""), "sms"); auto sms = r.last("sms");
    check(sms.text("tel") == "+5511988881111" && sms.text("msg") == "já \"vou\"" && sms.integer("n") == 1, "sms sent to the phone");
    r.say("{\"t\":\"sms\",\"n\":9,\"ok\":true}"); check(r.phone.notices().size() == others, "unknown result ignored");
    r.say("{\"t\":\"sms\",\"n\":1,\"ok\":true}"); r.say("{\"t\":\"sms\",\"n\":1,\"ok\":true}");
    check(r.phone.notices().size() == others + 1 && r.phone.notices()[0].title == "SMS enviado" && r.phone.notices()[0].local() && r.phone.takeBanner(banner), "sms result, once");
    r.heard(); r.phone.dismiss(r.phone.notices()[0].id); check(r.heard().empty() && r.phone.notices().size() == others, "own notices stay here");
    r.phone.sendSms("Isabel", "123456", "a"); r.say("{\"t\":\"sms\",\"n\":2,\"ok\":false,\"why\":\"permission\"}"); check(r.phone.notices()[0].title == "SMS não enviado" && r.phone.notices()[0].text.find("Permitir") != std::string::npos, "sms refused");
    r.phone.sendSms("Isabel", "123456", "a"); r.step(125000); check(r.phone.notices()[0].title == "SMS sem confirmação", "sms without answer");
    r.phone.sendSms("Isabel", "123456", "a"); r.phone.disconnected(); check(r.phone.notices()[0].text.find("Isabel") != std::string::npos && !r.phone.sendSms("Isabel", "123456", "a"), "sms and a lost link");
    // Conversations: the phone's list, new ones, and what was sent from here.
    {
        Rig s; s.phone.openSms(); check(s.phone.smsAccess() == Companion::SmsAccess::Loading, "loading");
        s.start(); check(s.last("sms-get").text("t") == "sms-get", "asked for when the phone arrives");
        s.say("{\"t\":\"sms-msg\",\"id\":9,\"tel\":\"+5511988881111\",\"me\":false,\"at\":1798459200,\"msg\":\"Oi \\ud83d\\ude00\",\"new\":true}");
        s.say("{\"t\":\"sms-msg\",\"id\":7,\"tel\":\"11988881111\",\"me\":true,\"at\":1798459000,\"msg\":\"Tudo?\"}");
        s.say("{\"t\":\"sms-msg\",\"id\":8,\"tel\":\"Banco\",\"me\":false,\"at\":1798459100,\"msg\":\"Aviso\",\"new\":false}"); s.say("{\"t\":\"sms-end\",\"ok\":true}");
        const auto &box = s.phone.smsBox(); check(s.phone.smsAccess() == Companion::SmsAccess::Ready && box.threads().size() == 2 && box.unread() == 1, "conversations");
        const auto *isabel = box.find("11 98888-1111"); check(isabel && isabel->messages.size() == 2 && isabel->messages[0].mine() && isabel->messages[1].text == "Oi 😀" && box.threads()[0].number == isabel->number, "same phone, oldest first, newest thread first");
        s.phone.readSms("11988881111"); check(!box.unread(), "read");
        check(s.phone.sendSms("Isabel", "11988881111", "já vou 👍"), "sms from the conversation"); check(box.find("11988881111")->messages.back().state == SmsMessage::Sending, "leaving");
        const auto at = std::to_string(box.find("11988881111")->messages.back().at);
        s.say("{\"t\":\"sms-msg\",\"id\":10,\"tel\":\"+5511988881111\",\"me\":true,\"at\":" + at + ",\"msg\":\"já vou 👍\"}"); s.say("{\"t\":\"sms\",\"n\":1,\"ok\":true}");
        check(box.find("11988881111")->messages.size() == 3 && box.find("11988881111")->messages.back().state == SmsMessage::Sent && box.find("11988881111")->messages.back().id == 10, "the phone's copy does not repeat it");
        s.phone.sendSms("Isabel", "11988881111", "x"); s.say("{\"t\":\"sms\",\"n\":2,\"ok\":false,\"why\":\"radio\"}"); check(box.find("11988881111")->messages.back().state == SmsMessage::Failed, "failed");
        s.phone.sendSms("Isabel", "11988881111", "y"); s.phone.disconnected(); check(box.find("11988881111")->messages.back().state == SmsMessage::Unknown, "lost link");
        for (int i = 0; i < 60; ++i) s.phone.connected(0, 50), s.say("{\"t\":\"sms-msg\",\"id\":" + std::to_string(100 + i) + ",\"tel\":\"" + std::to_string(30000 + i % 45) + "\",\"at\":" + std::to_string(1798460000 + i) + ",\"msg\":\"m\"}");
        check(box.threads().size() == SmsBox::maxThreads, "bounded");
        s.say("{\"t\":\"sms-end\",\"ok\":false}"); check(s.phone.smsAccess() == Companion::SmsAccess::Denied, "no permission");
    }
    check(phoneDigits("+55 (11) 9888-1") == "+551198881" && phoneDigits("Banco 24").empty() && phoneDigits("12").empty() && !samePhone("28101", "128101") && samePhone("Banco", "Banco"), "numbers");
    check(printable("oi \xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD \xE2\x9D\xA4\xEF\xB8\x8F \xF0\x9F\xA4\xB7\xE2\x80\x8D\xE2\x99\x82\xEF\xB8\x8F") == "oi 👍 ❤ 🤷", "one drawing per emoji");
    r.phone.disconnected(); r.phone.dismiss(120); std::string x; check(!r.phone.next(x) && !r.phone.online(), "offline");
}
int main() { jsonTests(); secureTests(); alarmTests(); settingsTests(); phoneTests(); syncTests(); printf("companion: %d verificacoes OK\n", checks); }
