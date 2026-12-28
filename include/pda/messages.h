#pragma once
#include "pda/model.h"
namespace pda {
struct SmsMessage {
    enum State : uint8_t { Received, Sending, Sent, Failed, Unknown };
    int64_t id = 0, at = 0; // id: the phone's; negative while only the PDA knows it.
    State state = Received;
    std::string text;
    bool mine() const { return state != Received; }
};
struct SmsThread {
    std::string number;
    bool unread = false;
    std::vector<SmsMessage> messages; // Oldest first.
};
// The conversations, in RAM only: the phone keeps them and sends them again.
class SmsBox {
public:
    static constexpr size_t maxThreads = 30, maxMessages = 40;
    const std::vector<SmsThread> &threads() const { return threads_; } // Newest first.
    const SmsThread *find(const std::string &number) const;
    unsigned unread() const;
    void add(const std::string &number, const SmsMessage &message, bool unread); // From the phone, in any order.
    void sending(int64_t request, const std::string &number, const std::string &text, int64_t at);
    void result(int64_t request, SmsMessage::State state);
    void read(const std::string &number);
private:
    std::vector<SmsThread> threads_;
    SmsThread &thread(const std::string &number);
    void insert(SmsThread &thread, const SmsMessage &message);
};
// Digits and a leading +; empty when it is not a number to write to.
std::string phoneDigits(const std::string &number);
// With or without country and area code, the same phone.
bool samePhone(const std::string &a, const std::string &b);
// The contact's name, or the number itself.
std::string phoneName(const State &state, const std::string &number);
}
