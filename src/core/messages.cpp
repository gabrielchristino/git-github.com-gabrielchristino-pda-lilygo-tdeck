#include "pda/messages.h"
#include <algorithm>
namespace pda {
std::string phoneDigits(const std::string &number) {
    std::string digits; size_t letters = 0;
    for (const char c : number) {
        if ((c >= '0' && c <= '9') || (c == '+' && digits.empty())) digits += c;
        else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) ++letters;
    }
    const size_t count = digits.size() - (!digits.empty() && digits[0] == '+');
    return letters || count < 3 || count > 15 ? "" : digits;
}
bool samePhone(const std::string &a, const std::string &b) {
    const std::string x = phoneDigits(a), y = phoneDigits(b);
    if (x.empty() || y.empty()) return a == b;
    if (x.size() < 8 || y.size() < 8) return x == y;
    return x.compare(x.size() - 8, 8, y, y.size() - 8, 8) == 0;
}
std::string phoneName(const State &state, const std::string &number) {
    if (!phoneDigits(number).empty()) for (const auto &x : state.contacts) if (!x.name.empty() && !x.phone.empty() && samePhone(x.phone, number)) return x.name;
    return number;
}
const SmsThread *SmsBox::find(const std::string &number) const {
    for (const auto &x : threads_) if (samePhone(x.number, number)) return &x;
    return nullptr;
}
unsigned SmsBox::unread() const { unsigned n = 0; for (const auto &x : threads_) n += x.unread; return n; }
SmsThread &SmsBox::thread(const std::string &number) {
    for (auto &x : threads_) if (samePhone(x.number, number)) return x;
    threads_.emplace_back(); threads_.back().number = number; return threads_.back();
}
void SmsBox::insert(SmsThread &thread, const SmsMessage &message) {
    auto &list = thread.messages;
    auto place = list.end(); while (place != list.begin() && (place - 1)->at > message.at) --place;
    list.insert(place, message); if (list.size() > maxMessages) list.erase(list.begin());
    std::stable_sort(threads_.begin(), threads_.end(), [](const SmsThread &a, const SmsThread &b) {
        return (a.messages.empty() ? 0 : a.messages.back().at) > (b.messages.empty() ? 0 : b.messages.back().at); });
    if (threads_.size() > maxThreads) threads_.pop_back();
}
void SmsBox::add(const std::string &number, const SmsMessage &message, bool unread) {
    auto &item = thread(number);
    for (const auto &x : item.messages) if (x.id == message.id) return;
    // The phone's copy of what was sent from here takes its place.
    if (message.mine()) for (auto &x : item.messages)
        if (x.id < 0 && x.state != SmsMessage::Failed && x.text == message.text && std::max(x.at, message.at) - std::min(x.at, message.at) < 600) { x.id = message.id; x.state = message.state; return; }
    if (unread && !message.mine()) item.unread = true;
    insert(item, message);
}
void SmsBox::sending(int64_t request, const std::string &number, const std::string &text, int64_t at) {
    auto &item = thread(number); SmsMessage x; x.id = -request; x.state = SmsMessage::Sending; x.text = text;
    x.at = item.messages.empty() ? at : std::max(at, item.messages.back().at); insert(item, x);
}
void SmsBox::result(int64_t request, SmsMessage::State state) {
    for (auto &t : threads_) for (auto &x : t.messages) if (x.id == -request) { x.state = state; return; }
}
void SmsBox::read(const std::string &number) { for (auto &x : threads_) if (samePhone(x.number, number)) x.unread = false; }
}
