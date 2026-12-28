#pragma once
#include "pda/storage.h"
namespace pda {
class Platform {
public:
    virtual ~Platform() = default;
    virtual int64_t utc() const { return 0; }
    virtual bool setUtc(int64_t) { return false; }
    virtual void configure(const Preferences &) {}
    virtual void alert() {}
    virtual void stopAlert() {}
    virtual bool exportData(const State &, std::string &message) { message = "SD indisponivel."; return false; }
};
class System {
public:
    State state;
    Store store;
    LoadResult begin(StorageBackend *backend, Platform *platform, uint32_t now);
    void tick(uint32_t now);
    void changed(bool urgent = false);
    bool save();
    bool dirty() const { return dirty_; }
    uint32_t now() const { return now_; }
    int64_t utc() const;
    bool clockValid() const;
    bool setClock(int64_t epoch);
    void configure();
    void startTimer(uint64_t ms);
    void pauseTimer();
    uint32_t timerRevision() const { return timerRevision_; }
    void toggleStopwatch();
    bool exportData(std::string &message);
    void notify(const std::string &message);
    // Short sound without a message.
    void chime() { if (platform_ && state.preferences.sound) platform_->alert(); }
    // Like notify, repeating the sound until dismissed (five minutes at most).
    // loud ignores the sound preference: someone is looking for the device.
    void ring(const std::string &message, bool loud = false);
    // Records kept by the watch or the phone alone cannot be changed here.
    bool locked(uint32_t id) const;
    // Data replaced by the phone: open lists show it again.
    void refreshed() { ++revision_; changed(true); }
    uint32_t revision() const { return revision_; }
    const std::string &notification() const { return notification_; }
    void dismissNotification();
    bool timerAlertActive() const { return timerAlert_; }
private:
    Platform *platform_ = nullptr;
    bool dirty_ = false, urgent_ = false;
    uint32_t now_ = 0, previous_ = 0, firstDirty_ = 0, lastEdit_ = 0, lastAttempt_ = 0, lastRuntimeSave_ = 0, lastReminder_ = 0;
    std::string notification_;
    bool timerAlert_ = false, loud_ = false;
    uint32_t lastTimerAlert_ = 0, ringingSince_ = 0, revision_ = 0;
    int zone_ = 0;
    uint32_t timerRevision_ = 0;
    void timerFinished();
    void alarmsTick();
};
// First moment after now when the alarm should ring, in UTC.
int64_t nextRing(const Alarm &alarm, int64_t now, int offsetMinutes);
std::string alarmDays(uint8_t days);
}
