#include "pda/system.h"
#include "pda/datetime.h"
#include <algorithm>
#include <stdio.h>
namespace pda {
LoadResult System::begin(StorageBackend *backend, Platform *platform, uint32_t now) {
    platform_ = platform; now_ = previous_ = lastAttempt_ = lastRuntimeSave_ = lastReminder_ = now;
    const auto result = store.begin(backend, state);
    zone_ = state.preferences.timezoneMinutes;
    if (state.stopwatchRunning) { state.stopwatchRunning = false; changed(); }
    if (state.timerRunning) {
        if (clockValid() && state.timerDeadline) {
            state.timerMs = uint64_t(std::max<int64_t>(0, state.timerDeadline - utc())) * 1000;
            state.timerRunning = state.timerMs > 0;
            if (!state.timerRunning) timerFinished();
        } else { state.timerRunning = false; state.timerDeadline = 0; }
        changed();
    }
    configure();
    return result;
}
int64_t System::utc() const { return platform_ ? platform_->utc() : 0; }
bool System::clockValid() const { return utc() >= 946684800 && utc() <= 4102444799LL; }
void System::changed(bool urgent) {
    if (!dirty_) firstDirty_ = now_;
    dirty_ = true; urgent_ = urgent_ || urgent; lastEdit_ = now_;
}
bool System::save() {
    lastAttempt_ = now_;
    if (clockValid()) state.lastKnownUtc = utc();
    if (!store.save(state)) { urgent_ = false; return false; }
    dirty_ = urgent_ = false;
    return true;
}
void System::configure() {
    if (zone_ != state.preferences.timezoneMinutes) for (auto &alarm : state.alarms) alarm.at = 0;
    zone_ = state.preferences.timezoneMinutes;
    if (platform_) platform_->configure(state.preferences);
}
bool System::setClock(int64_t epoch) {
    if (!validCivil(fromUtc(epoch, 0)) || !platform_ || !platform_->setUtc(epoch)) return false;
    state.lastKnownUtc = epoch;
    if (state.timerRunning) { state.timerDeadline = epoch + int64_t((state.timerMs + 999) / 1000); ++timerRevision_; }
    changed(true);
    return true;
}
void System::startTimer(uint64_t ms) {
    ++timerRevision_;
    state.timerMs = std::min<uint64_t>(ms, 31536000000ULL); state.timerRunning = state.timerMs > 0;
    state.timerDeadline = clockValid() && state.timerRunning ? utc() + int64_t((state.timerMs + 999) / 1000) : 0;
    changed(true);
}
void System::pauseTimer() {
    ++timerRevision_;state.timerRunning=false;state.timerDeadline=0;changed(true);
}
void System::toggleStopwatch() { state.stopwatchRunning = !state.stopwatchRunning; changed(true); }
void System::notify(const std::string &message) {
    if (notification_.size() < 1024) {
        if (!notification_.empty()) notification_ += "\n";
        notification_ += message;
    }
    if (platform_ && (state.preferences.sound || loud_)) platform_->alert();
}
void System::ring(const std::string &message, bool loud) {
    loud_ = loud || (loud_ && timerAlert_); // An alarm meanwhile does not hush the search.
    timerAlert_ = true;lastTimerAlert_ = ringingSince_ = now_;
    notify(message);
}
void System::timerFinished() {
    ++timerRevision_;
    ring("Temporizador concluido.");
}
bool System::locked(uint32_t id) const {
    for (const auto &link : state.sync.links) if (link.id == id) return link.locked;
    return false;
}
int64_t nextRing(const Alarm &alarm, int64_t now, int offsetMinutes) {
    const auto today = fromUtc(now, offsetMinutes);
    for (int day = 0; day < 9; ++day) {
        auto date = addDays(today, day); date.hour = alarm.hour; date.minute = alarm.minute; date.second = 0;
        const int64_t at = toUtc(date, offsetMinutes);
        if (at > now && (!alarm.days || alarm.days >> ((weekDay(date) + 6) % 7) & 1)) return at;
    }
    return 0;
}
std::string alarmDays(uint8_t days) {
    static const char *names[] = {"seg", "ter", "qua", "qui", "sex", "sáb", "dom"};
    if (!days) return "Uma vez";
    if (days == 127) return "Todos os dias";
    if (days == 31) return "Segunda a sexta";
    if (days == 96) return "Fim de semana";
    std::string text;
    for (int i = 0; i < 7; ++i) if (days >> i & 1) { if (!text.empty()) text += ' '; text += names[i]; }
    return text;
}
void System::alarmsTick() {
    const int64_t now = utc(); const int offset = state.preferences.timezoneMinutes;
    for (auto &alarm : state.alarms) {
        if (!alarm.enabled) continue;
        // Also worked out again when the clock jumped back or the zone changed.
        if (!alarm.at || alarm.at > now + (alarm.days ? 8 : 2) * 86400) { alarm.at = nextRing(alarm, now, offset); changed(); }
        if (now < alarm.at) continue;
        const bool late = now >= alarm.at + 600; // The PDA was off at that time.
        if (alarm.days) alarm.at = nextRing(alarm, now, offset); else { alarm.enabled = false; alarm.at = 0; }
        ++revision_; changed(true);
        if (late) continue;
        char time[8]; snprintf(time, sizeof(time), "%02u:%02u", unsigned(alarm.hour % 24), unsigned(alarm.minute % 60));
        ring(std::string("Alarme ") + time + (alarm.label.empty() ? "" : "\n" + alarm.label));
    }
}
void System::dismissNotification() {
    notification_.clear();timerAlert_ = loud_ = false;
    if(platform_) platform_->stopAlert();
}
bool System::exportData(std::string &message) { return platform_ && platform_->exportData(state, message); }
void System::tick(uint32_t now) {
    now_ = now;
    const uint32_t elapsed = now - previous_; previous_ = now;
    if (state.stopwatchRunning) {
        state.stopwatchMs = std::min<uint64_t>(315360000000ULL, state.stopwatchMs + elapsed);
        if (state.stopwatchMs == 315360000000ULL) state.stopwatchRunning = false;
    }
    if (state.timerRunning) {
        if (elapsed >= state.timerMs) { state.timerMs = 0; state.timerRunning = false; state.timerDeadline = 0; timerFinished(); changed(true); }
        else state.timerMs -= elapsed;
    }
    if(timerAlert_ && uint32_t(now-ringingSince_)>=300000) timerAlert_=loud_=false;
    if(timerAlert_ && (state.preferences.sound || loud_) && platform_ && uint32_t(now-lastTimerAlert_)>=1500) {
        lastTimerAlert_=now;platform_->alert();
    }
    if ((state.stopwatchRunning || state.timerRunning) && uint32_t(now - lastRuntimeSave_) >= 5000) {
        lastRuntimeSave_ = now; changed(true);
    }
    if (clockValid() && uint32_t(now - lastReminder_) >= 1000) {
        lastReminder_ = now; alarmsTick();
        for (auto &event : state.appointments) {
            if (event.reminderMinutes >= 0 && !event.alerted && utc() >= event.start - event.reminderMinutes * 60 && utc() < event.start + 86400) {
                event.alerted = true; changed(true); notify("Agenda: " + event.title);
            }
        }
    }
    if (dirty_ && store.ready() && (urgent_ || uint32_t(now - lastEdit_) >= 750 || uint32_t(now - firstDirty_) >= 5000)) {
        // Retry a failed write at most every 5 s, while keeping the draft in RAM.
        if (store.error().empty() || uint32_t(now - lastAttempt_) >= 5000 || urgent_) save();
    }
}
}
