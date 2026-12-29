#pragma once
#include "pda/messages.h"
#include "pda/sync.h"
#include "pda/update.h"
#include "pda/weather.h"
#include <deque>
namespace pda {
struct PhoneNotice {
    int64_t id = 0, at = 0;
    std::string app, title, text;
    bool reply = false, unread = true;
    bool local() const { return id <= localNotice; } // Written by the PDA itself.
    static constexpr int64_t localNotice = -(int64_t(1) << 40);
};
struct PhoneMusic { std::string track, artist; bool playing = false; };
struct PhoneWeather { bool valid = false; int temp = 0, high = 0, low = 0, code = 0; std::string text, place; };
struct PhoneCall { bool ringing = false, active = false; std::string name, number; };
// What the phone shares with the PDA, and what the PDA asks of the phone. The
// transport delivers whole decrypted messages and takes the ones to send.
class Companion {
public:
    static constexpr size_t maxNotices = 40;
    void begin(System &system) { system_ = &system; sync_.begin(system); }
    void setUpdater(Updater &updater) { updater_ = &updater; }
    bool updating() const { return updater_ && updater_->state() == Updater::State::Receiving; }
    void checkUpdate(); // The person asks; the updater tells how it goes.
    void connected(uint32_t now, int batteryPercent);
    void disconnected();
    bool online() const { return online_; }
    void receive(const std::string &message);
    void tick(uint32_t now);
    void setBattery(int percent);
    bool next(std::string &message); // Oldest message waiting to be sent.
    size_t waiting() const { return out_.size(); }
    // Phone data. revision changes with every update, for the screens.
    uint32_t revision() const { return revision_; }
    const std::vector<PhoneNotice> &notices() const { return notices_; } // Newest first.
    const PhoneNotice *notice(int64_t id) const;
    unsigned unread() const;
    const PhoneMusic &music() const { return music_; }
    const PhoneWeather &weather() const { return weather_; }
    const Forecast &forecast() const { return forecast_; }
    void restoreForecast(const std::string &text); // The one kept from the last connection.
    bool takeForecastChanged() { const bool changed = forecastChanged_; forecastChanged_ = false; return changed; }
    void refreshWeather(); // The person asks for a new reading.
    bool weatherAsked() const { return weatherAsked_; }     // Still waiting for that reading.
    bool weatherBlocked() const { return weatherBlocked_; } // The phone app may not see the location.
    const PhoneCall &call() const { return call_; }
    int phoneBattery() const { return phoneBattery_; }
    const SyncEngine &sync() const { return sync_; }
    // The newest notification not yet shown as a banner.
    bool takeBanner(PhoneNotice &notice);
    // Requests.
    void read(int64_t id);
    void readAll();
    void dismiss(int64_t id);
    void dismissAll();
    bool reply(int64_t id, const std::string &text);
    // The phone answers with the result, which becomes a notice.
    bool sendSms(const std::string &name, const std::string &number, const std::string &text);
    // The phone's SMS conversations, asked for when the app opens and then kept up to date.
    enum class SmsAccess { None, Loading, Ready, Denied };
    void openSms();
    SmsAccess smsAccess() const { return smsAccess_; }
    const SmsBox &smsBox() const { return box_; }
    void readSms(const std::string &number) { box_.read(number); }
    void post(const std::string &app, const std::string &title, const std::string &text);
    void musicCommand(const char *name); // play, pause, next, previous, volumeup, volumedown
    void findPhone(bool on);
    bool finding() const { return finding_; }
    void callCommand(const char *name); // accept, reject, end, ignore
    void syncNow() { sync_.syncNow(); }
private:
    System *system_ = nullptr;
    Updater *updater_ = nullptr;
    SyncEngine sync_;
    bool online_ = false, finding_ = false, banner_ = false, settingsSent_ = false;
    Preferences settings_; // The last ones the phone heard.
    uint32_t revision_ = 0, findingSince_ = 0;
    int battery_ = -1, sentBattery_ = -2, phoneBattery_ = -1;
    std::vector<PhoneNotice> notices_;
    PhoneNotice newest_;
    PhoneMusic music_; PhoneWeather weather_; PhoneCall call_;
    Forecast forecast_; bool forecastChanged_ = false, weatherAsked_ = false, weatherBlocked_ = false; uint32_t weatherSince_ = 0;
    std::deque<std::string> out_;
    struct Sms { int64_t id; std::string name; uint32_t since; };
    std::vector<Sms> sms_;
    SmsBox box_; SmsAccess smsAccess_ = SmsAccess::None;
    int64_t nextLocal_ = PhoneNotice::localNotice, nextSms_ = 1;
    uint32_t now_ = 0;
    void send(const std::string &message);
    void answer(const std::string &message) { if (!message.empty()) send(message); }
    void notify(const json::Value &m);
    void insert(const PhoneNotice &notice);
    void smsResult(const json::Value &m);
    void setTime(const json::Value &m);
    void shareSettings();
    void setSettings(const json::Value &m);
};
// Characters the fonts can draw, emoji included; other scripts are dropped.
std::string printable(const std::string &text);
}
