#include "pda/ui_common.h"
#include <algorithm>
#include <cstdlib>
#include <stdio.h>
#include <string.h>

namespace pda { namespace ui {
void direction(const InputEvent &event, int &dx, int &dy) {
    const bool horizontal = std::abs(int(event.x)) > std::abs(int(event.y));
    dx = horizontal ? (event.x > 0 ? 1 : -1) : 0;
    dy = horizontal || !event.y ? 0 : (event.y > 0 ? 1 : -1);
}
lv_obj_t *neighbor(const std::vector<lv_obj_t *> &items, lv_obj_t *from, int dx, int dy) {
    if (!from || (!dx && !dy)) return nullptr;
    lv_area_t a; lv_obj_get_coords(from, &a);
    lv_obj_t *best = nullptr; int bestScore = 0;
    for (auto *item : items) {
        if (item == from || lv_obj_has_flag(item, LV_OBJ_FLAG_HIDDEN)) continue;
        lv_area_t b; lv_obj_get_coords(item, &b);
        const int gap = dx > 0 ? b.x1 - a.x2 : dx < 0 ? a.x1 - b.x2 : dy > 0 ? b.y1 - a.y2 : a.y1 - b.y2;
        if (gap < 0) continue;
        // Distance across the movement: zero while both ranges overlap.
        const int across = dx ? std::max(0, std::max(int(b.y1 - a.y2), int(a.y1 - b.y2)))
                              : std::max(0, std::max(int(b.x1 - a.x2), int(a.x1 - b.x2)));
        if (dx && across) continue;
        const int center = dx ? std::abs(a.y1 + a.y2 - b.y1 - b.y2) / 2 : std::abs(a.x1 + a.x2 - b.x1 - b.x2) / 2;
        const int score = gap * 32 + across * 64 + center;
        if (!best || score < bestScore) { best = item; bestScore = score; }
    }
    return best;
}
void setText(lv_obj_t *label, const std::string &text) {
    if (label && strcmp(lv_label_get_text(label), text.c_str())) lv_label_set_text(label, text.c_str());
}
const char *monthName(int month) {
    static const char *names[] = {"janeiro", "fevereiro", "março", "abril", "maio", "junho", "julho", "agosto", "setembro", "outubro", "novembro", "dezembro"};
    return names[(month - 1) % 12];
}
const char *weekDayName(int day) {
    static const char *names[] = {"domingo", "segunda", "terça", "quarta", "quinta", "sexta", "sábado"};
    return names[day % 7];
}
std::string longDate(const CivilTime &date) {
    return std::string(weekDayName(weekDay(date))) + ", " + std::to_string(date.day) + " de " + monthName(date.month);
}
std::string when(int64_t start, int64_t now, bool clockValid, int offset) {
    static const char *days[] = {"dom", "seg", "ter", "qua", "qui", "sex", "sáb"};
    const auto date = fromUtc(start, offset);
    char hour[8]; snprintf(hour, sizeof(hour), "%02d:%02d", date.hour, date.minute);
    if (clockValid) {
        const auto today = fromUtc(now, offset);
        if (dateKey(date) == dateKey(today)) return std::string("hoje ") + hour;
        if (dateKey(date) == dateKey(addDays(today, 1))) return std::string("amanhã ") + hour;
    }
    char text[32]; snprintf(text, sizeof(text), "%s, %02d/%02d %s", days[weekDay(date)], date.day, date.month, hour);
    return text;
}
std::string firstLine(const std::string &text, size_t bytes) {
    std::string line = text.substr(0, text.find('\n'));
    if (line.size() > bytes) {
        while (bytes && (uint8_t(line[bytes]) & 0xC0) == 0x80) --bytes;
        line.resize(bytes);
    }
    return line;
}
uint32_t avatarColor(uint32_t id) {
    static const uint32_t colors[] = {0x2F6FED, 0xBF3380, 0x0B7A70, 0xBA4A08, 0x7E3FC0, 0x1A7A4B, 0xC9303C, 0x07728F};
    return colors[id % 8];
}
} }
