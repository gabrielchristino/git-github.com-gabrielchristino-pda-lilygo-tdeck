#pragma once
#include "pda/catalog.h"
#include "pda/companion.h"
#include "pda/language.h"
#include "pda/system.h"

namespace pda {
// Explicit read-only queries; independent of neural acceptance thresholds.
int assistantTelemetryIntent(const std::string &text);
// Requests that were not understood, kept only on this device for the owner to
// look at, and what the morning summary needs to appear once a day.
class RequestLog {
public:
    static constexpr size_t capacity = 40, itemBytes = 160;
    const std::vector<std::string> &items() const { return items_; } // Oldest first.
    void add(const std::string &text); // A repeated request moves to the end.
    void clear();
    bool morning() const { return morning_; }
    void setMorning(bool on);
    int greeted() const { return greeted_; } // dateKey of the last morning summary.
    void setGreeted(int day);
    bool ready() const { return ready_; } // After decode(): the saved list was read.
    std::string encode() const;
    void decode(const std::string &text); // An unreadable text gives an empty list.
    bool takeChanged() { const bool was = changed_; changed_ = false; return was; }
private:
    std::vector<std::string> items_;
    bool morning_ = true, ready_ = false, changed_ = false;
    int greeted_ = 0;
};
// What the assistant may use outside the saved records.
class AssistantHost {
public:
    virtual ~AssistantHost() = default;
    virtual int battery() const = 0; // Percent; -1 while unknown.
    virtual bool open(AppId app) = 0;
    virtual Companion *companion() = 0;
    virtual RequestLog *requests() { return nullptr; }
};
// Typed entry points shared by the assistant and future local integrations.
// They never open apps; mutations invalidate only the affected saved editor.
class PdaServices {
public:
    explicit PdaServices(System &system) : sys_(system) {}
    std::string addNote(const std::string &text, const std::string &title = "");
    std::string addContact(const std::string &name, const std::string &phone);
    std::string addEvent(const std::string &title, int64_t utc, bool reminder);
    std::string startTimer(uint64_t milliseconds);
    std::vector<uint32_t> findNotes(const std::string &query) const;
    std::vector<uint32_t> findEvents(const std::string &query) const;
    std::string readNote(uint32_t id, size_t offset = 0, size_t position = 0) const;
    std::string readEvent(uint32_t id, size_t offset = 0, size_t position = 0) const;
    std::string editNote(const Note &expected, const std::string &value, bool rename);
    std::string deleteNote(const Note &expected);
    std::string editEvent(const Appointment &expected, const Appointment &replacement);
    std::string deleteEvent(const Appointment &expected);
    std::string changeTimer(uint64_t milliseconds, uint32_t expectedRevision);
    std::string cancelTimer(uint32_t expectedRevision);
    std::string contact(const std::string &name) const;
    std::string agenda(int dayOffset, bool next, bool remindersOnly) const;
    std::vector<uint32_t> agendaItems(int dayOffset, bool next, bool remindersOnly) const;
    std::string timer() const;
    // Compared again when confirmed: a changed alarm is never overwritten.
    std::string addAlarm(const Alarm &alarm);
    std::string editAlarm(const Alarm &expected, const Alarm &replacement);
    std::string deleteAlarm(const Alarm &expected);
    std::string alarmText(const Alarm &alarm) const;
    std::vector<uint32_t> eventsBetween(int64_t from, int64_t to, bool remindersOnly) const;
    std::vector<uint32_t> searchNotes(const std::string &words) const; // Title and text.
private:
    System &sys_;
    std::string persist(const std::string &success);
};

extern const char refused[]; // The answer to a request with a restriction.
class Assistant {
public:
    // Empty result means the caller may handle telemetry or give a fallback.
    std::string respond(System &system, const std::string &text);
    void attach(AssistantHost *host) { host_ = host; }
    void clear();
    // Events left, next alarm, weather and unread notices of a day.
    std::string daySummary(System &system, const CivilTime &day);
private:
    enum class Pending { None, Note, Contact, EventTime, RescheduleTime, Event, Timer, EditNote, RenameNote, DeleteNote, EditEvent, DeleteEvent, ChangeTimer, CancelTimer, EventWhen, AlarmTime, NewAlarm, EditAlarm, DeleteAlarm, MessageText, Message };
    Pending pending_ = Pending::None;
    std::string first_, second_;
    int64_t date_ = 0;
    uint64_t duration_ = 0;
    bool reminder_ = false;
    Note noteBefore_;
    Appointment eventBefore_, eventAfter_;
    uint32_t timerRevision_ = 0;
    Alarm alarmBefore_, alarmAfter_;
    AssistantHost *host_ = nullptr;
    enum class Cursor { None, Note, Event, Notes, Events, Help, Missed };
    Cursor cursor_ = Cursor::None;
    size_t offset_ = 0;
    std::string query_;
    uint32_t contextId_ = 0, readStamp_ = 0;
    bool contextNote_ = false;
    struct Positions { bool known=false;std::vector<uint32_t> ids,order; };
    Positions notePositions_,eventPositions_;
    bool listed_ = false, listedNotes_ = false; // The positions the user saw last.
    // What the last request was about, for "e sábado?" or "vezes 2".
    enum class Topic { None, Agenda, Summary, Contact, Math };
    Topic topic_ = Topic::None, previous_ = Topic::None;
    std::string asked_, lastValue_;
    struct Message { bool sms = false; int64_t notice = 0; std::string name, to; };
    Message message_;
    void rememberPositions(System &system,bool note,std::vector<uint32_t> ids);
    bool positionsValid(const System &system,bool note) const;
    size_t displayPosition(const System &system,bool note,uint32_t id) const;
    void resetDialogue();
    std::string records(System &system, const std::string &raw, const std::string &normalized);
    std::string readPage(System &system);
    // Everyday phrasing, in core/assistant_talk.cpp. Each returns an empty text
    // when the whole request is not understood; nothing is half applied.
    std::string answer(System &system, const std::string &text);
    std::string understand(System &system, const std::string &text);
    std::string talk(System &system, const std::string &raw);
    // core/assistant_follow.cpp
    std::string messageTalk(System &system, const std::string &raw);
    std::string previewMessage(const std::string &text);
    std::string sendMessage(const Message &message, const std::string &text);
    std::string missedTalk(const std::string &raw);
    std::string missedPage();
    std::string summaryTalk(System &system, const std::string &raw);
    std::string followUp(System &system, const std::string &raw);
    std::string smallTalk(System &system, const std::vector<Token> &tokens);
    std::string deviceTalk(System &system, const std::vector<Token> &tokens);
    std::string phoneTalk(System &system, const std::vector<Token> &tokens, bool question);
    std::string openTalk(const std::vector<Token> &tokens);
    std::string noteTalk(System &system, const std::string &raw, std::vector<Token> tokens);
    std::string previewAppend(System &system, uint32_t note, const std::string &item);
    std::string appendTalk(System &system, const std::string &raw);
    std::string contactTalk(System &system, const std::string &raw, std::vector<Token> tokens);
    std::string alarmTalk(System &system, const std::string &raw);
    std::string timerTalk(System &system, std::vector<Token> tokens);
    std::string dateTalk(System &system, const std::string &raw);
    std::string agendaTalk(System &system, const std::string &raw);
    std::string changeByName(System &system, const std::string &raw);
    std::string createEvent(System &system, const std::string &raw);
    std::string previewEvent(System &system);
    std::string previewAlarm(System &system);
    std::string adjust(System &system, const std::string &raw);
    std::string listEvents(System &system, const std::vector<uint32_t> &ids, const std::string &heading);
};
}
