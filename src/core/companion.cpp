#include "pda/companion.h"
#include "pda/assets.h"
#include "pda/emoji.h"
#include <algorithm>
#include <cstdio>
namespace pda {
namespace { constexpr uint32_t weatherEveryMs = 30 * 60000, weatherWaitMs = 60000; }
std::string printable(const std::string &text) {
    std::string out; bool space = false, joined = false;
    for (size_t i = 0; i < text.size();) {
        const uint8_t c = uint8_t(text[i]); size_t n = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
        n = std::min(n, text.size() - i);
        uint32_t code = c < 0x80 ? c : c & (n == 2 ? 31 : n == 3 ? 15 : 7);
        for (size_t j = 1; j < n; ++j) code = code << 6 | (uint8_t(text[i + j]) & 63);
        if (c >= 0x80 && n == 1) code = 0;
        const char *swap = nullptr;
        switch (code) {
        case 0x2010: case 0x2011: case 0x2012: case 0x2212: swap = "-"; break;
        case 0x2015: swap = "\xE2\x80\x94"; break;
        case 0x2032: swap = "'"; break;
        case 0x2033: swap = "\""; break;
        case 0x20AC: swap = "EUR"; break;
        case 0x2192: swap = "->"; break;
        case 0x202F: case 0x2009: case 0x2007: case 0x2003: case 0x2002: case '\t': swap = " "; break;
        }
        // One drawing per emoji: no skin tone, variation or gender sign.
        const bool gender = joined && (code == 0x2640 || code == 0x2642); joined = code == 0x200D || (joined && emoji::mark(code));
        if (emoji::mark(code) || gender) { i += n; continue; }
        if (swap) out += swap;
        else if (code == '\n' || (code >= 32 && code < 127) || (code >= 160 && code < 256 && code != 0xAD) || code == 0x2013 || code == 0x2014 ||
            code == 0x2018 || code == 0x2019 || code == 0x201C || code == 0x201D || code == 0x2022 || code == 0x2026 || emoji::picture(code)) out.append(text, i, n);
        else space = true;
        i += n;
    }
    if (space) { // Dropped characters leave no double or outer spaces behind.
        std::string tidy; for (const char c : out) if (c != ' ' || (!tidy.empty() && tidy.back() != ' ' && tidy.back() != '\n')) tidy += c;
        while (!tidy.empty() && (tidy.back() == ' ' || tidy.back() == '\n')) tidy.pop_back();
        out.swap(tidy);
    }
    return out;
}
void Companion::send(const std::string &message) { if (online_ && out_.size() < 600) out_.push_back(message); }
bool Companion::next(std::string &message) {
    if (out_.empty()) return false;
    message.swap(out_.front()); out_.pop_front(); return true;
}
void Companion::connected(uint32_t now, int batteryPercent) {
    weatherSince_ = now - weatherEveryMs; // Asked at the first tick.
    out_.clear(); online_ = true; ++revision_; battery_ = batteryPercent; sentBattery_ = -2; finding_ = false; settingsSent_ = false;
    call_ = PhoneCall(); music_ = PhoneMusic(); sync_.connected();
    // The updates of the app need the version, the assets it reads and what is already waiting for a restart.
    json::Object version; version.put("t", "ver").put("fw", updater_ ? updater_->version() : "PDA-OS").put("hw", "T-Deck");
    if (updater_) {
        version.put("v", updater_->version()).put("assets", assetsFormat);
        if (updater_->takesMap()) { char id[9]; snprintf(id, sizeof(id), "%08x", unsigned(updater_->mapId())); version.put("map", id); }
        if (!updater_->failed().empty()) version.put("bad", updater_->failed());
        if (updater_->state() == Updater::State::Ready) version.put("next", updater_->incoming());
    }
    send(version.str());
    setBattery(batteryPercent);
    if (smsAccess_ != SmsAccess::None) openSms();
}
void Companion::checkUpdate() { if (online_ && updater_) answer(updater_->ask(now_)); }
void Companion::disconnected() {
    if (!online_) return;
    if (updater_) updater_->disconnected();
    for (const auto &x : sms_) { box_.result(x.id, SmsMessage::Unknown); post("SMS", "SMS sem confirmação", "Para " + x.name + ". A conexão caiu: confira no celular antes de repetir."); }
    weatherAsked_ = false; sms_.clear(); online_ = false; finding_ = false; out_.clear(); call_ = PhoneCall(); music_ = PhoneMusic(); sync_.connected(); ++revision_;
}
void Companion::setBattery(int percent) {
    battery_ = percent;
    // The estimate comes from the voltage and moves by itself: small steps wait.
    if (!online_ || percent < 0 || (sentBattery_ >= 0 && std::abs(sentBattery_ - percent) < 3)) return;
    sentBattery_ = percent; send(json::Object().put("t", "status").put("bat", percent).str());
}
const PhoneNotice *Companion::notice(int64_t id) const { for (const auto &x : notices_) if (x.id == id) return &x; return nullptr; }
unsigned Companion::unread() const { unsigned n = 0; for (const auto &x : notices_) n += x.unread; return n; }
bool Companion::takeBanner(PhoneNotice &notice) {
    if (!banner_) return false;
    banner_ = false; notice = newest_; return true;
}
void Companion::notify(const json::Value &m) {
    PhoneNotice x; x.id = m.integer("id"); x.at = system_->clockValid() ? system_->utc() : 0;
    x.app = printable(m.text("src")); x.title = printable(m.text("title")); x.text = printable(m.text("body")); x.reply = m.flag("reply");
    const std::string sender = printable(m.text("sender")), subject = printable(m.text("subject"));
    if (x.title.empty()) x.title = sender.empty() ? subject : sender;
    if (x.text.empty() && subject != x.title) x.text = subject;
    if (x.app.empty()) x.app = "Aviso";
    if (x.title.empty()) x.title = x.app;
    bool repeated = false;
    for (size_t i = 0; i < notices_.size(); ++i) if (notices_[i].id == x.id) {
        repeated = notices_[i].title == x.title && notices_[i].text == x.text; if (repeated) x.unread = notices_[i].unread;
        notices_.erase(notices_.begin() + i); break;
    }
    if (!repeated) { insert(x); return; }
    notices_.insert(notices_.begin(), x); ++revision_;
}
void Companion::insert(const PhoneNotice &x) {
    notices_.insert(notices_.begin(), x); if (notices_.size() > maxNotices) notices_.pop_back();
    ++revision_; newest_ = x; banner_ = true;
}
void Companion::post(const std::string &app, const std::string &title, const std::string &text) {
    PhoneNotice x; x.id = nextLocal_--; x.at = system_->clockValid() ? system_->utc() : 0; x.app = app; x.title = title; x.text = text; insert(x);
}
bool Companion::sendSms(const std::string &name, const std::string &number, const std::string &text) {
    const std::string digits = phoneDigits(number);
    if (!online_ || digits.empty() || text.empty() || text.size() > 480 || sms_.size() >= 8) return false;
    sms_.push_back({nextSms_, name, now_}); box_.sending(nextSms_, digits, printable(text), system_->clockValid() ? system_->utc() : 0); ++revision_;
    send(json::Object().put("t", "sms").put("n", nextSms_++).put("tel", digits).put("msg", text).str()); return true;
}
void Companion::smsResult(const json::Value &m) {
    for (size_t i = 0; i < sms_.size(); ++i) if (sms_[i].id == m.integer("n")) {
        const std::string name = sms_[i].name, why = m.text("why"); sms_.erase(sms_.begin() + i);
        box_.result(m.integer("n"), m.flag("ok") ? SmsMessage::Sent : why == "unknown" ? SmsMessage::Unknown : SmsMessage::Failed);
        if (m.flag("ok")) post("SMS", "SMS enviado", "Para " + name + ".");
        else post("SMS", "SMS não enviado", "Para " + name + ". " + (why == "permission" ? "Falta permitir o envio de SMS: no app do celular, abra o T-Deck e toque em Permitir." :
            why == "number" ? "O celular não aceitou o número." : why == "unknown" ? "O celular não informou se saiu. Confira antes de repetir." : "Confira o sinal e o chip do celular."));
        return;
    }
}
void Companion::openSms() {
    if (!online_ && smsAccess_ != SmsAccess::None) return;
    smsAccess_ = SmsAccess::Loading; ++revision_; send(json::Object().put("t", "sms-get").str());
}
void Companion::setTime(const json::Value &m) {
    const int64_t utc = m.integer("utc"), zone = m.integer("tz", 10000);
    if (utc < 1700000000 || utc > 4102444799LL) return;
    const int64_t difference = system_->utc() - utc;
    if (!system_->clockValid() || difference <= -2 || difference >= 2) system_->setClock(utc);
    if (zone >= -720 && zone <= 840 && zone != system_->state.preferences.timezoneMinutes) {
        system_->state.preferences.timezoneMinutes = int16_t(zone); system_->configure(); system_->changed(true);
    }
}
// Brightness, screen time and sound, which the phone shows and can change.
void Companion::shareSettings() {
    const auto &p = system_->state.preferences;
    if (settingsSent_ && settings_.brightness == p.brightness && settings_.offSeconds == p.offSeconds && settings_.sound == p.sound) return;
    settings_ = p; settingsSent_ = true;
    send(json::Object().put("t", "cfg").put("light", int(p.brightness)).put("off", int(p.offSeconds)).put("sound", p.sound).str());
}
void Companion::setSettings(const json::Value &m) {
    auto &p = system_->state.preferences; const Preferences before = p;
    const int64_t light = m.integer("light", p.brightness), off = m.integer("off", p.offSeconds);
    if (light >= 1 && light <= 16) p.brightness = uint8_t(light);
    if (off >= 0 && off <= 7200) p.offSeconds = uint16_t(off);
    if (m.has("sound")) p.sound = m.flag("sound");
    if (p.offSeconds && p.dimSeconds > p.offSeconds) p.dimSeconds = p.offSeconds;
    settingsSent_ = false; // The answer is what stayed, also when nothing changed.
    if (before.brightness == p.brightness && before.offSeconds == p.offSeconds && before.sound == p.sound) return;
    system_->configure(); system_->refreshed();
}
void Companion::receive(const std::string &message) {
    if (online_ && updater_ && !message.empty() && message[0] == 1) { answer(updater_->block(message, now_)); return; } // Raw bytes, for speed.
    json::Value m; if (!online_ || !json::parse(message, m)) return;
    const std::string type = m.text("t"); std::vector<std::string> answers;
    if (sync_.receive(m, answers)) { for (const auto &x : answers) send(x); ++revision_; return; }
    if (type == "notify") notify(m);
    else if (type == "sms") smsResult(m);
    else if (type == "sms-msg") {
        SmsMessage x; x.id = m.integer("id"); x.at = m.integer("at"); x.state = m.flag("me") ? SmsMessage::Sent : SmsMessage::Received; x.text = printable(m.text("msg"));
        const std::string number = m.text("tel"); if (x.id > 0 && !number.empty() && number.size() <= 64) { box_.add(number, x, m.flag("new")); ++revision_; }
    } else if (type == "sms-end") { smsAccess_ = m.flag("ok") ? SmsAccess::Ready : SmsAccess::Denied; ++revision_; }
    else if (type == "notify-") {
        const int64_t id = m.integer("id");
        notices_.erase(std::remove_if(notices_.begin(), notices_.end(), [&](const PhoneNotice &x) { return x.id == id; }), notices_.end());
        if (newest_.id == id) banner_ = false;
        ++revision_;
    } else if (type == "musicinfo") { music_.track = printable(m.text("track")); music_.artist = printable(m.text("artist")); ++revision_; }
    else if (type == "musicstate") { music_.playing = m.text("state") == "play"; ++revision_; }
    else if (type == "call") {
        const std::string command = m.text("cmd");
        if (command == "incoming" || command == "start" || command == "outgoing" || command == "accept") {
            call_.ringing = command == "incoming"; call_.active = !call_.ringing;
            if (m.has("name")) call_.name = printable(m.text("name"));
            if (m.has("number")) call_.number = printable(m.text("number"));
        } else call_ = PhoneCall();
        ++revision_;
    } else if (type == "weather" && m.has("temp")) {
        weather_.valid = true; weather_.temp = int(m.integer("temp")) - 273; weather_.high = int(m.integer("hi")) - 273; weather_.low = int(m.integer("lo")) - 273;
        weather_.code = int(m.integer("code")); weather_.text = printable(m.text("txt")); weather_.place = printable(m.text("loc")); ++revision_;
    } else if (type == "forecast") {
        const std::string before = forecast_.encode(); weatherAsked_ = false; weatherBlocked_ = m.text("why") == "location";
        if (forecast_.read(m) && forecast_.encode() != before) forecastChanged_ = true;
        ++revision_;
    } else if (type == "time") setTime(m);
    else if (type == "phone") { phoneBattery_ = int(m.integer("bat", -1)); ++revision_; }
    else if (type == "cfg") setSettings(m);
    else if (type == "ota") { if (updater_) answer(updater_->receive(m, now_)); }
    else if (type == "find") {
        if (m.flag("n")) system_->ring("O celular está procurando o T-Deck.", true); else if (system_->timerAlertActive()) system_->dismissNotification();
    }
}
void Companion::restoreForecast(const std::string &text) { json::Value m; if (json::parse(text, m)) forecast_.read(m); }
void Companion::refreshWeather() {
    if (!online_ || weatherAsked_) return;
    weatherAsked_ = true; weatherSince_ = now_; ++revision_; send("{\"t\":\"weather\",\"now\":true}");
}
void Companion::tick(uint32_t now) {
    now_ = now; if (!online_) return;
    // The phone looks the weather up only when its reading is old.
    if (weatherAsked_ && uint32_t(now - weatherSince_) >= weatherWaitMs) { weatherAsked_ = false; ++revision_; }
    if (uint32_t(now - weatherSince_) >= weatherEveryMs) { weatherSince_ = now; send("{\"t\":\"weather\"}"); }
    if (updater_) answer(updater_->tick(now));
    shareSettings();
    for (size_t i = 0; i < sms_.size(); ++i) if (uint32_t(now - sms_[i].since) >= 120000) {
        box_.result(sms_[i].id, SmsMessage::Unknown);
        post("SMS", "SMS sem confirmação", "Para " + sms_[i].name + ". O celular não respondeu: confira antes de repetir."); sms_.erase(sms_.begin() + i--);
    }
    std::vector<std::string> lists; sync_.tick(now, lists); for (const auto &x : lists) send(x);
    if (finding_ && !findingSince_) findingSince_ = now | 1;
    if (finding_ && uint32_t(now - findingSince_) >= 30000) findPhone(false);
}
void Companion::read(int64_t id) { for (auto &x : notices_) if (x.id == id && x.unread) { x.unread = false; ++revision_; } }
void Companion::readAll() { for (auto &x : notices_) if (x.unread) { x.unread = false; ++revision_; } }
void Companion::dismiss(int64_t id) {
    if (id > PhoneNotice::localNotice) send(json::Object().put("t", "notify").put("n", "dismiss").put("id", id).str());
    notices_.erase(std::remove_if(notices_.begin(), notices_.end(), [&](const PhoneNotice &x) { return x.id == id; }), notices_.end()); ++revision_;
}
void Companion::dismissAll() { while (!notices_.empty()) dismiss(notices_.front().id); }
bool Companion::reply(int64_t id, const std::string &text) {
    const auto *x = notice(id); if (!online_ || !x || !x->reply || text.empty()) return false;
    send(json::Object().put("t", "notify").put("n", "reply").put("id", id).put("msg", text).str()); read(id); return true;
}
void Companion::musicCommand(const char *name) { send(json::Object().put("t", "music").put("n", name).str()); }
void Companion::findPhone(bool on) { if (!online_) return; finding_ = on; findingSince_ = 0; ++revision_; send(json::Object().put("t", "findPhone").put("n", on).str()); }
void Companion::callCommand(const char *name) { send(json::Object().put("t", "call").put("n", name).str()); }
}
