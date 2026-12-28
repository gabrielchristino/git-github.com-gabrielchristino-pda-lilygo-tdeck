#include "pda/ui_common.h"
#include "pda/ui_style.h"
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
lv_obj_t *messageField(lv_obj_t *parent, int x, int y, int width, uint32_t limit, const char *placeholder) {
    auto *area = lv_textarea_create(parent); lv_obj_set_pos(area, x, y); lv_obj_set_size(area, width, 32); lv_obj_set_style_radius(area, 16, 0);
    lv_textarea_set_one_line(area, true); lv_textarea_set_max_length(area, limit); lv_textarea_set_placeholder_text(area, placeholder);
    lv_obj_set_style_pad_hor(area, 12, 0); lv_obj_set_style_pad_ver(area, 5, 0); lv_obj_set_style_text_font(area, &pda_font, 0);
    for (lv_style_selector_t state : {lv_style_selector_t(0), lv_style_selector_t(LV_STATE_FOCUSED), lv_style_selector_t(LV_STATE_EDITED)}) {
        lv_obj_set_style_bg_color(area, lv_color_hex(style::surface), state); lv_obj_set_style_text_color(area, lv_color_hex(style::ink), state);
        lv_obj_set_style_border_color(area, lv_color_hex(style::accent()), state); lv_obj_set_style_outline_width(area, 0, state);
    }
    lv_obj_set_style_bg_color(area, lv_color_hex(style::accent()), LV_PART_CURSOR); lv_obj_set_scrollbar_mode(area, LV_SCROLLBAR_MODE_OFF);
    return area;
}
int bubble(lv_obj_t *log, const std::string &text, bool mine, int y, const std::string &detail, bool problem) {
    auto *box = lv_obj_create(log); lv_obj_remove_style_all(box); lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_ver(box, 6, 0); lv_obj_set_style_pad_hor(box, 10, 0); lv_obj_set_style_radius(box, 11, 0); lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(box, lv_color_hex(problem ? style::danger : mine ? style::accent() : style::surface), 0);
    // Bubbles hug short messages and align right for the user.
    lv_point_t size, small = {0, 0}; lv_txt_get_size(&size, text.c_str(), &pda_font, 0, 0, 244, LV_TEXT_FLAG_NONE);
    if (!detail.empty()) lv_txt_get_size(&small, detail.c_str(), &pda_font_small, 0, 0, 244, LV_TEXT_FLAG_NONE);
    const int width = std::max(size.x, small.x) + 2; const uint32_t ink = mine ? style::onSelected : style::ink;
    lv_obj_set_width(box, width + 20); lv_obj_set_height(box, LV_SIZE_CONTENT); lv_obj_set_pos(box, mine ? 298 - width - 20 : 0, y);
    auto line = [&](const std::string &value, const lv_font_t *font, int top) {
        auto *label = lv_label_create(box); lv_obj_set_pos(label, 0, top); lv_obj_set_width(label, width); lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_font(label, font, 0); lv_obj_set_style_text_color(label, lv_color_hex(ink), 0); lv_label_set_text(label, value.c_str()); return label;
    };
    auto *body = line(text, &pda_font, 0);
    if (!detail.empty()) {
        lv_obj_update_layout(body); auto *foot = line(detail, &pda_font_small, lv_obj_get_height(body));
        lv_obj_set_style_text_opa(foot, 200, 0); lv_obj_set_style_text_align(foot, LV_TEXT_ALIGN_RIGHT, 0);
    }
    lv_obj_update_layout(box); return y + lv_obj_get_height(box) + 6;
}
void showLast(lv_obj_t *log) {
    lv_obj_update_layout(log); auto *last = lv_obj_get_child(log, -1); if (!last) return;
    // A message taller than the screen starts at its first line.
    if (lv_obj_get_height(last) > lv_obj_get_content_height(log)) lv_obj_scroll_to_y(log, lv_obj_get_y(last), LV_ANIM_OFF);
    else lv_obj_scroll_to_view(last, LV_ANIM_OFF);
}
} }
