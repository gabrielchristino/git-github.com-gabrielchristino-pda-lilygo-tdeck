#pragma once
#include "pda/datetime.h"
#include <vector>
namespace pda {
// Portuguese text helpers shared by the assistant's parsers.
std::string trimText(const std::string &text);
std::string foldText(const std::string &text); // Lower case, no accents, trimmed.
// "1h30", "vinte minutos", "uma hora e meia" (already folded), in milliseconds.
bool parseDuration(std::string text, uint64_t &milliseconds);
struct Token {
    std::string text;           // Folded, without surrounding punctuation.
    size_t begin = 0, end = 0;  // Bytes in the original text.
    bool colon = false, used = false;
};
std::vector<Token> tokenize(const std::string &text);
// One word of a space-separated list.
bool listed(const std::string &word, const char *list);
// Original text of the tokens not used yet, in [first, last).
std::string unusedText(const std::string &raw, const std::vector<Token> &tokens, size_t first, size_t last);
struct When {
    enum Mode { Query, Create, Alarm };
    bool hasDate = false, hasTime = false, hasRange = false, repeat = false;
    CivilTime date;             // Day, and the hour when hasTime.
    CivilTime first, last;      // Inclusive days, for queries.
    uint8_t days = 0;           // Weekdays named; bit 0 = Monday.
    int period = 0;             // 1 morning, 2 afternoon, 3 night.
    std::string label;          // How a range should be called.
    bool any() const { return hasDate || hasTime || hasRange || days || period; }
};
// Finds dates and times anywhere in the tokens and marks the ones it used.
// now is the local time. Never guesses a missing date or time.
When parseWhen(std::vector<Token> &tokens, const CivilTime &now, When::Mode mode);
const char *weekdayName(const CivilTime &date);
std::string dayText(const CivilTime &date); // sexta, 06/11/2026
}
