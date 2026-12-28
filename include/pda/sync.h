#pragma once
#include "pda/json.h"
#include "pda/system.h"
namespace pda {
// Keeps notes, contacts, events and alarms equal to the ones the phone shares
// with the watch. The phone decides: this side lists what it has and what
// changed since the last agreement (docs/ECOSSISTEMA.md).
class SyncEngine {
public:
    void begin(System &system) { system_ = &system; }
    void connected();
    bool online() const { return online_; }
    // True when the message belonged to the synchronization.
    bool receive(const json::Value &message, std::vector<std::string> &out);
    // Sends the lists that have local changes, after they were saved.
    void tick(uint32_t now, std::vector<std::string> &out);
    void syncNow() { force_ = true; }
    bool allowed(char kind) const { return allowed_.find(kind) != std::string::npos; }
    size_t links() const { return system_ ? system_->state.sync.links.size() : 0; }
    int64_t lastDone() const { return lastDone_; }
    unsigned left() const { return left_; } // Records that did not fit here.
    static uint32_t print(const Note &x);
    static uint32_t print(const Contact &x);
    static uint32_t print(const Appointment &x);
    static uint32_t print(const Alarm &x);
private:
    System *system_ = nullptr;
    bool online_ = false, force_ = false;
    std::string allowed_, retry_;
    uint64_t checked_ = 0;
    uint32_t lastSent_[4] = {}, lastTick_ = 0;
    unsigned leftBy_[4] = {}, left_ = 0;
    int64_t lastDone_ = 0;
    SyncLink *link(char kind, uint32_t id);
    SyncLink *link(char kind, const std::string &uid);
    bool editing(uint32_t id) const;
    void leaveEditor(uint32_t id);
    void manifest(char kind, std::vector<std::string> &out);
    bool pending(char kind) const;
    void again(char kind) { if (retry_.find(kind) == std::string::npos) retry_ += kind; }
    void put(const json::Value &m); void ack(const json::Value &m); void remove(const json::Value &m);
    void record(char kind, uint32_t id, std::vector<std::string> &out);
    template<class T> void entries(const std::vector<T> &items, char kind, std::string &list);
    template<class T> void put(std::vector<T> &items, size_t limit, const json::Value &m);
    template<class T> void remove(std::vector<T> &items, const json::Value &m);
    template<class T> bool changed(const std::vector<T> &items, char kind) const;
};
}
