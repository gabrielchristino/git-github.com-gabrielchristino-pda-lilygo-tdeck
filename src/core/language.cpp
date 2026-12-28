#include "pda/language.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace pda {
std::string trimText(const std::string &s) {
    const auto a = s.find_first_not_of(" \r\n\t");
    return a == std::string::npos ? "" : s.substr(a, s.find_last_not_of(" \r\n\t") - a + 1);
}
std::string foldText(const std::string &s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = s[i];
        if (c == 0xc3 && i + 1 < s.size()) {
            const unsigned char d = s[++i];
            if ((d >= 0x80 && d <= 0x85) || (d >= 0xa0 && d <= 0xa5)) out += 'a';
            else if (d == 0x87 || d == 0xa7) out += 'c';
            else if ((d >= 0x88 && d <= 0x8b) || (d >= 0xa8 && d <= 0xab)) out += 'e';
            else if ((d >= 0x8c && d <= 0x8f) || (d >= 0xac && d <= 0xaf)) out += 'i';
            else if ((d >= 0x92 && d <= 0x96) || (d >= 0xb2 && d <= 0xb6)) out += 'o';
            else if ((d >= 0x99 && d <= 0x9c) || (d >= 0xb9 && d <= 0xbc)) out += 'u';
            else out += '?';
        } else out += c >= 'A' && c <= 'Z' ? char(c + 32) : char(c);
    }
    return trimText(out);
}
namespace {
struct NumberWord { const char *word; int value; };
const NumberWord numberWords[] = {
    {"um", 1}, {"uma", 1}, {"dois", 2}, {"duas", 2}, {"tres", 3}, {"quatro", 4}, {"cinco", 5}, {"seis", 6}, {"sete", 7}, {"oito", 8},
    {"nove", 9}, {"dez", 10}, {"onze", 11}, {"doze", 12}, {"treze", 13}, {"quatorze", 14}, {"catorze", 14}, {"quinze", 15},
    {"dezesseis", 16}, {"dezessete", 17}, {"dezoito", 18}, {"dezenove", 19}, {"vinte", 20}, {"trinta", 30}, {"quarenta", 40},
    {"cinquenta", 50}, {"sessenta", 60}, {"setenta", 70}, {"oitenta", 80}, {"noventa", 90}};
int numberWord(const std::string &s) { for (const auto &n : numberWords) if (s == n.word) return n.value; return -1; }
bool starts(const std::string &s, const char *p) { return s.compare(0, strlen(p), p) == 0; }
}
bool parseDuration(std::string s, uint64_t &ms) {
    s = trimText(s);
    if (s == "meio minuto") { ms = 30000; return true; }
    if (s == "meia hora") { ms = 1800000; return true; }
    uint64_t sum = 0, previous = 0; bool any = false;
    while (!s.empty()) {
        if (any && starts(s, "e ")) s = trimText(s.substr(2));
        if (s.empty()) return false;
        double n = 0; size_t consumed = 0;
        if (s[0] >= '0' && s[0] <= '9') {
            // Decimal comma is accepted just as in the calculator.
            std::replace(s.begin(), s.end(), ',', '.');
            char *end = nullptr; n = strtod(s.c_str(), &end); consumed = size_t(end - s.c_str());
        } else {
            const auto token = s.substr(0, s.find(' ')); const int value = numberWord(token);
            if (value > 0) { n = value; consumed = token.size(); }
            if (n >= 20 && n <= 90 && starts(s.substr(consumed), " e ")) {
                const auto rest = s.substr(consumed + 3); const auto unit = rest.substr(0, rest.find(' ')); const int low = numberWord(unit);
                if (low > 0 && low < 10) { n += low; consumed += 3 + unit.size(); }
            }
        }
        if (!std::isfinite(n) || n <= 0 || n > 31536000) return false;
        s = trimText(s.substr(consumed));
        // "1 hora e 20", "1h30": the unit below the previous one.
        if (s.empty() && previous > 1000 && n < 60 && n == std::floor(n)) { sum += uint64_t(n) * previous / 60; break; }
        size_t count = 0; while (count < s.size() && s[count] >= 'a' && s[count] <= 'z') ++count;
        const auto unit = s.substr(0, count); uint64_t scale = 0;
        if (listed(unit, "s seg segs segundo segundos")) scale = 1000;
        if (listed(unit, "m min mins minuto minutos minutinhos")) scale = 60000;
        if (listed(unit, "h hora horas")) scale = 3600000;
        if (!scale) return false;
        const double part = n * double(scale);
        if (part < 1 || part > 31536000000.0 || part != std::floor(part)) return false;
        sum += uint64_t(part); any = true; previous = scale; s = trimText(s.substr(count));
        if (s == "e meio" || s == "e meia") { sum += scale / 2; s.clear(); }
        if (sum > 31536000000ULL) return false;
    }
    if (sum > 31536000000ULL) return false;
    ms = sum; return any;
}
std::vector<Token> tokenize(const std::string &raw) {
    std::vector<Token> out; size_t i = 0;
    while (i < raw.size()) {
        const auto a = raw.find_first_not_of(" \t\r\n", i); if (a == std::string::npos) break;
        auto b = raw.find_first_of(" \t\r\n", a); if (b == std::string::npos) b = raw.size();
        Token t; t.begin = a; t.end = b; t.text = foldText(raw.substr(a, b - a));
        while (!t.text.empty() && strchr(",.;!?:)\"'", t.text.back())) { t.colon |= t.text.back() == ':'; t.text.pop_back(); }
        while (!t.text.empty() && strchr("(\"'", t.text[0])) t.text.erase(0, 1);
        if (!t.text.empty()) out.push_back(t); else if (!out.empty()) out.back().end = b;
        i = b;
    }
    return out;
}
bool listed(const std::string &word, const char *list) {
    if (word.empty()) return false;
    for (const char *p = list; (p = strstr(p, word.c_str())); p += word.size())
        if ((p == list || p[-1] == ' ') && (!p[word.size()] || p[word.size()] == ' ')) return true;
    return false;
}
std::string unusedText(const std::string &raw, const std::vector<Token> &t, size_t first, size_t last) {
    std::string out;
    for (size_t i = first; i < last && i < t.size(); ++i) if (!t[i].used) {
        if (!out.empty()) out += ' ';
        out += raw.substr(t[i].begin, t[i].end - t[i].begin);
    }
    return out;
}
const char *weekdayName(const CivilTime &d) {
    static const char *names[] = {"domingo", "segunda", "terça", "quarta", "quinta", "sexta", "sábado"};
    return names[weekDay(d)];
}
std::string dayText(const CivilTime &d) { return std::string(weekdayName(d)) + ", " + formatCivil(toUtc(d, 0), 0, false); }
namespace {
bool integer(const std::string &s, int &value) {
    if (s.empty() || s.size() > 4 || s.find_first_not_of("0123456789") != std::string::npos) { value = numberWord(s); return value > 0 && value < 60; }
    value = atoi(s.c_str()); return true;
}
int monthOf(const std::string &s) {
    static const char *names[] = {"janeiro", "fevereiro", "marco", "abril", "maio", "junho", "julho", "agosto", "setembro", "outubro", "novembro", "dezembro"};
    for (int i = 0; i < 12; ++i) if (s == names[i]) return i + 1;
    return 0;
}
int dayOfWeek(const std::string &s) { // 0 = Monday
    static const char *names[] = {"segunda segunda-feira seg", "terca terca-feira", "quarta quarta-feira qua", "quinta quinta-feira qui", "sexta sexta-feira sex", "sabado sabados sab", "domingo domingos dom"};
    for (int i = 0; i < 7; ++i) if (listed(s, names[i])) return i;
    return -1;
}
const char before[] = "no na nos nas em as a de da do das para pra pro pras pros o ate toda todo todas todos aos neste nesta nessa nesse essa esta esse este pelas umas la cada";
const char afterTime[] = "da de do e h hs horas pra pro para com em no na nos nas hoje amanha tenho todo toda todos todas que segunda terca quarta quinta sexta sabado domingo dia eu me por ate";
class Finder {
public:
    Finder(std::vector<Token> &t, const CivilTime &now, When::Mode mode) : t_(t), mode_(mode) { today_ = now; today_.hour = today_.minute = today_.second = 0; now_ = now; }
    When run() {
        for (size_t i = 0; i < t_.size();) {
            const size_t n = t_[i].used ? 0 : match(i);
            if (!n) { ++i; continue; }
            for (size_t k = i; k < i + n && k < t_.size(); ++k) t_[k].used = true;
            for (size_t back = i, left = 3; back && left && !t_[back - 1].used && listed(t_[back - 1].text, before); --left) t_[--back].used = true;
            i += n;
        }
        finish(); return w_;
    }
private:
    std::vector<Token> &t_; CivilTime today_, now_; When::Mode mode_; When w_;
    int hour_ = -1, minute_ = 0, weekday_ = -1; bool nextWeek_ = false, exact_ = false, plain_ = false;
    const std::string &at(size_t i) const { static const std::string none; return i < t_.size() && !t_[i].used ? t_[i].text : none; }
    std::string previous(size_t i) const { return i && i <= t_.size() ? t_[i - 1].text : ""; }
    void day(const CivilTime &d) { w_.date.year = d.year; w_.date.month = d.month; w_.date.day = d.day; w_.hasDate = true; }
    void range(const CivilTime &a, const CivilTime &b, const char *label) { w_.first = a; w_.last = b; w_.hasRange = true; w_.label = label; }
    int todayIndex() const { return (weekDay(today_) + 6) % 7; }
    size_t match(size_t i) {
        const std::string &a = at(i), &b = at(i + 1), &c = at(i + 2);
        const bool free = !w_.hasDate && weekday_ < 0 && !w_.hasRange;
        if (free) {
            if (a == "depois" && b == "de" && c == "amanha") { day(addDays(today_, 2)); return 3; }
            if (a == "hoje" || a == "hj") { day(today_); return 1; }
            if (a == "amanha") { day(addDays(today_, 1)); return 1; }
            if (a == "ontem" && mode_ == When::Query) { day(addDays(today_, -1)); return 1; }
        }
        if (mode_ == When::Alarm) {
            if (a == "todo" && b == "dia") return days(127, 2);
            if (a == "todos" && b == "os" && c == "dias") return days(127, at(i + 3) == "uteis" ? 0 : 3);
            if (a == "diariamente") return days(127, 1);
            if ((a == "dias" || a == "dia") && b == "de" && c == "semana") return days(31, 3);
            if (listed(a, "dias dia") && listed(b, "uteis util")) return days(31, 2);
            if (listed(a, "fim fins final") && b == "de" && c == "semana") return days(96, 3);
        } else if (mode_ == When::Query && free) if (const size_t n = ranges(i)) return n;
        if (hour_ < 0 && !exact_) if (const size_t n = relative(i, free)) return n;
        if (free) if (const size_t n = calendarDay(i)) return n;
        if (const size_t n = weekdays(i)) return n;
        if (hour_ < 0 && !exact_) if (const size_t n = clock(i)) return n;
        if (listed(a, "manha tarde noite madrugada") && listed(previous(i), "de da a na pela essa esta") && !w_.period) { w_.period = a == "tarde" ? 2 : a == "noite" ? 3 : 1; return 1; }
        return 0;
    }
    size_t days(uint8_t bits, size_t n) { if (!n) { bits = 31; n = 4; } w_.days |= bits; w_.repeat = true; return n; }
    size_t ranges(size_t i) {
        const std::string &a = at(i), &b = at(i + 1), &c = at(i + 2);
        const auto monday = addDays(today_, -todayIndex());
        if ((a == "semana" && b == "que" && c == "vem") || (a == "proxima" && b == "semana")) {
            range(addDays(monday, 7), addDays(monday, 13), "semana que vem"); return a == "semana" ? 3 : 2;
        }
        if ((listed(a, "fim final") && b == "de" && c == "semana") || a == "fds") { range(addDays(monday, 5), addDays(monday, 6), "fim de semana"); return a == "fds" ? 1 : 3; }
        if (a == "semana" && !(previous(i) == "da" && i > 1 && t_[i - 2].text == "dia"))  { range(today_, addDays(monday, 6), "esta semana"); return 1; }
        const bool nextMonth = (a == "mes" && b == "que" && c == "vem") || (listed(a, "proximo") && b == "mes");
        const int named = listed(previous(i), "em de") ? monthOf(a) : 0;
        if (nextMonth || named || (a == "mes" && listed(previous(i), "esse este neste nesse do no"))) {
            CivilTime d = today_; d.day = 1;
            if (nextMonth && ++d.month > 12) { d.month = 1; ++d.year; }
            if (named) { if (named < d.month) ++d.year; d.month = named; }
            CivilTime end = d; end.day = daysInMonth(d.year, d.month);
            range(d.month == today_.month && d.year == today_.year ? today_ : d, end, named ? "esse período" : nextMonth ? "mês que vem" : "este mês");
            return nextMonth ? (a == "mes" ? 3 : 2) : 1;
        }
        return 0;
    }
    size_t relative(size_t i, bool free) {
        size_t k = i;
        if (at(k) == "daqui") { ++k; if (listed(at(k), "a uns umas")) ++k; }
        else if (at(k) == "dentro" && at(k + 1) == "de") k += 2;
        else if (at(k) == "em") ++k;
        else return 0;
        for (size_t n = 7; n > 0; --n) {
            std::string joined; bool whole = true;
            for (size_t j = k; j < k + n; ++j) { if (at(j).empty()) { whole = false; break; } joined += (joined.empty() ? "" : " ") + at(j); }
            uint64_t ms = 0;
            if (!whole || !parseDuration(joined, ms) || ms < 60000 || !free) continue;
            const auto when = fromUtc(toUtc(now_, 0) - now_.second + int64_t(ms / 60000) * 60, 0);
            day(when); hour_ = when.hour; minute_ = when.minute; exact_ = true; return k + n - i;
        }
        int n = 0; if (!free || !integer(at(k), n) || n < 1) return 0;
        const std::string &unit = at(k + 1);
        if (listed(unit, "dia dias")) { if (listed(at(k + 2), "uteis util")) return 0; day(addDays(today_, n)); }
        else if (listed(unit, "semana semanas")) day(addDays(today_, n * 7));
        else if (listed(unit, "mes meses")) {
            CivilTime d = today_; const int m = d.month - 1 + n; d.year += m / 12; d.month = m % 12 + 1; d.day = std::min(d.day, daysInMonth(d.year, d.month)); day(d);
        } else return 0;
        return k + 2 - i;
    }
    bool dated(int d, int m, int y) { // Without a year or month: the next one.
        CivilTime x = today_; x.day = d;
        if (d < 1 || d > 31 || m > 12) return false;
        if (y) { x.year = y < 100 ? 2000 + y : y; x.month = m; if (!validCivil(x)) return false; day(x); return true; }
        x.month = m ? m : today_.month;
        for (int tries = 0; tries < 60 && x.year <= 2099; ++tries) {
            if (validCivil(x) && dateKey(x) >= dateKey(today_)) { day(x); return true; }
            if (m) ++x.year; else if (++x.month > 12) { x.month = 1; ++x.year; }
        }
        return false;
    }
    size_t calendarDay(size_t i) {
        const size_t k = at(i) == "dia" ? i + 1 : i; const std::string &a = at(k);
        const auto slash = a.find('/');
        if (slash != std::string::npos) {
            const auto second = a.find('/', slash + 1); const auto &next = at(k + 1);
            // "1/2 kg" is an amount, not a day.
            if (second == std::string::npos && k == i && !next.empty() && !listed(next, afterTime) && !listed(next, "as a meio") && !(next[0] >= '0' && next[0] <= '9')) return 0;
            int d = 0, m = 0, y = 0;
            const auto digits = [](const std::string &s, int &v) { if (s.empty() || s.size() > 4 || s.find_first_not_of("0123456789") != std::string::npos) return false; v = atoi(s.c_str()); return true; };
            if (!digits(a.substr(0, slash), d) || !digits(a.substr(slash + 1, second == std::string::npos ? second : second - slash - 1), m) || !m ||
                (second != std::string::npos && !digits(a.substr(second + 1), y)) || !dated(d, m, y)) return 0;
            return k + 1 - i;
        }
        int d = 0;
        if (a == "primeiro" || a == "1o") d = 1; else if (!integer(a, d)) return 0;
        size_t n = k + 1; int m = 0, y = 0;
        if (at(n) == "de" && monthOf(at(n + 1))) { m = monthOf(at(n + 1)); n += 2; } else if (monthOf(at(n))) m = monthOf(at(n++));
        if (m && at(n) == "de" && at(n + 1).size() == 4 && integer(at(n + 1), y) && y >= 2000) n += 2;
        else if (m && at(n).size() == 4 && integer(at(n), y) && y >= 2000) ++n; else y = 0;
        if ((k == i && !m) || !dated(d, m, y)) return 0;
        return n - i;
    }
    size_t weekdays(size_t i) {
        const int d = dayOfWeek(at(i)); if (d < 0) return 0;
        const std::string prev = previous(i); size_t n = 1;
        if (at(i + 1) == "feira") ++n;
        const std::string &next = at(i + n);
        // "segunda via", "sexta série": ordinals before a noun are not days.
        if (d < 5 && at(i).find('-') == std::string::npos && n == 1 && !listed(prev, "na nas no pra para toda todas essa nessa esta nesta da de proxima ate e ou a") && i + 1 < t_.size() &&
            !next.empty() && !listed(next, "as a de da pra para que e ate agora meio meia no na com hoje tenho") && !(next[0] >= '0' && next[0] <= '9')) return 0;
        if (mode_ != When::Create && listed(next, "a ate") && dayOfWeek(at(i + n + 1)) >= 0) {
            const int last = dayOfWeek(at(i + n + 1)); n += 2; if (at(i + n) == "feira") ++n;
            for (int k = d;; k = (k + 1) % 7) { w_.days |= uint8_t(1 << k); if (k == last) break; }
            w_.repeat = true; return n;
        }
        if (mode_ == When::Alarm) {
            if (listed(prev, "toda todas todo todos aos cada nas nos")) w_.repeat = true;
            if (weekday_ >= 0 || w_.days) w_.repeat = true;
            w_.days |= uint8_t(1 << d); if (weekday_ < 0) weekday_ = d;
        } else { if (weekday_ >= 0 || w_.hasDate || w_.hasRange) return 0; weekday_ = d; }
        if (at(i + n) == "que" && at(i + n + 1) == "vem") { nextWeek_ = true; n += 2; }
        if (listed(prev, "proxima proximo")) { nextWeek_ = true; t_[i - 1].used = true; }
        return n;
    }
    size_t period(size_t i, bool set = true) {
        if (!listed(at(i), "da de a na") || !listed(at(i + 1), "manha tarde noite madrugada")) return 0;
        if (set) w_.period = at(i + 1) == "tarde" ? 2 : at(i + 1) == "noite" ? 3 : 1;
        return 2;
    }
    size_t clock(size_t i) {
        const std::string a = at(i), prev = previous(i); int h = 0, m = 0; size_t n = 1; if (a.empty()) return 0;
        const bool asked = listed(prev, "as pras das pelas umas") || (prev == "a" && a == "uma") || (mode_ == When::Alarm && listed(prev, "pra para de alarme despertador acorda acordar"));
        if ((a == "meio" && at(i + 1) == "dia") || a == "meio-dia") { h = 12; n = a == "meio" ? 2 : 1; if (at(i + n) == "e" && at(i + n + 1) == "meia") { m = 30; n += 2; } }
        else if ((a == "meia" && at(i + 1) == "noite") || a == "meia-noite") { h = 0; n = a == "meia" ? 2 : 1; }
        else {
            const auto mark = a.find_first_of(":h");
            if (a[0] >= '0' && a[0] <= '9' && mark != std::string::npos) { // 9h, 9h30, 9:30
                std::string rest = a.substr(mark + 1); if (rest.size() > 2 && rest.compare(2, std::string::npos, "min") == 0) rest.resize(2);
                if (rest == "s" || rest == "rs") rest.clear();
                if (!integer(a.substr(0, mark), h) || (a[mark] == ':' && rest.size() != 2) || (!rest.empty() && (rest.size() != 2 || rest.find_first_not_of("0123456789") != std::string::npos))) return 0;
                m = rest.empty() ? 0 : atoi(rest.c_str()); plain_ = a[mark] == 'h' && a[0] != '0';
                if (rest.empty()) n += minutes(i + n, m);
            } else {
                if (!integer(a, h)) return 0;
                size_t k = i + 1; if (h == 20 && a == "vinte" && at(k) == "e") { const int low = numberWord(at(k + 1)); if (low > 0 && low < 4) { h += low; k += 2; } }
                bool unit = false; if (listed(at(k), "h hs horas hora")) { unit = true; ++k; }
                k += minutes(k, m); if (!unit && listed(at(k), "h hs horas")) ++k;
                const bool part = period(k, false) != 0;
                if (!asked && !part) return 0;
                if (!unit && !part && !m && k < t_.size() && !at(k).empty() && !listed(at(k), afterTime) && at(k).find('/') == std::string::npos) return 0;
                n = k - i; plain_ = true;
            }
        }
        const size_t part = period(i + n); n += part;
        if (h > 23 || m > 59) return 0;
        if (w_.period && h <= 12) { plain_ = false; if (w_.period == 1) h %= 12; else if (h < 12) h += 12; else if (w_.period == 3) h = 0; }
        hour_ = h; minute_ = m; return n;
    }
    size_t minutes(size_t k, int &m) const {
        if (at(k) != "e") return 0;
        if (at(k + 1) == "meia") { m = 30; return 2; }
        int v = 0; if (!integer(at(k + 1), v) || v < 1 || v > 59) return 0;
        if (v >= 20 && v % 10 == 0 && at(k + 2) == "e") { const int low = numberWord(at(k + 3)); if (low > 0 && low < 10) { m = v + low; return 4; } }
        m = v; return 2;
    }
    void finish() {
        // The period may come before the hour: "amanhã de tarde às 3".
        if (hour_ >= 0 && !exact_) {
            if (plain_ && w_.period > 1 && hour_ < 12) hour_ += 12;
            else if (plain_ && !w_.period && mode_ == When::Create && hour_ >= 1 && hour_ < 12) {
                const bool today = (w_.hasDate && dateKey(w_.date) == dateKey(today_)) || (!w_.hasDate && weekday_ < 0);
                const int moment = hour_ * 60 + minute_, now = now_.hour * 60 + now_.minute;
                if (hour_ <= 5 || (today && moment <= now && moment + 720 > now)) hour_ += 12;
            }
        }
        if (weekday_ >= 0 && !w_.hasDate && (mode_ != When::Alarm || !w_.repeat)) {
            int ahead = (weekday_ - todayIndex() + 7) % 7;
            if (!ahead && (nextWeek_ || (hour_ >= 0 && hour_ * 60 + minute_ <= now_.hour * 60 + now_.minute))) ahead = 7;
            day(addDays(today_, ahead));
        }
        if (hour_ >= 0) { w_.hasTime = true; w_.date.hour = hour_; w_.date.minute = minute_; }
    }
};
}
When parseWhen(std::vector<Token> &tokens, const CivilTime &now, When::Mode mode) { return Finder(tokens, now, mode).run(); }
}
