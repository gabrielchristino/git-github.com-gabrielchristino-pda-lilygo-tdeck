#include "pda/workspace.h"
#include "pda/datetime.h"
#include "pda/ui_style.h"
#include "pda/ui_common.h"
#include <algorithm>
#include <cstdlib>
#include <stdio.h>

namespace pda {
std::string Workspace::itemTitle(uint32_t id) const {
    const auto &s = sys_.state;
    if (app_ == AppId::Notes) { auto *x = findById(s.notes, id); if (x) return x->title; }
    if (app_ == AppId::Contacts) { auto *x = findById(s.contacts, id); if (x) return x->name; }
    if (app_ == AppId::Agenda || app_ == AppId::Calendar) { auto *x = findById(s.appointments, id); if (x) return x->title; }
    if (app_ == AppId::Sheet) { auto *x = findById(s.sheets, id); if (x) return x->title; }
    if (app_ == AppId::Clock) { auto *x = findById(s.alarms, id); if (x) return x->label; }
    if (app_ == AppId::Draw) { auto *x = findById(s.sketches, id); if (x) return x->title; }
    return {};
}
void Workspace::list() {
    form_ = Form::None;
    auto &s = sys_.state; const int offset = s.preferences.timezoneMinutes;
    const bool calendar = app_ == AppId::Calendar;
    style::primary(button(body_, "Novo", 0, 0, 62, Command::NewItem, 0, 28));
    if (calendar) button(body_, "Mês", 68, 0, 52, Command::CalMonth, 0, 28);
    // Always-ready search: just type.
    const int left = calendar ? 126 : 68;
    auto *box = lv_obj_create(body_); lv_obj_remove_style_all(box); lv_obj_set_pos(box, left, 0); lv_obj_set_size(box, 308 - left, 28);
    lv_obj_set_style_radius(box, 14, 0); lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(box, lv_color_hex(search_.empty() ? style::card : style::surface), 0);
    lv_obj_set_style_border_width(box, search_.empty() ? 0 : 2, 0); lv_obj_set_style_border_color(box, lv_color_hex(style::accent()), 0);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_CLICKABLE);
    const auto day = fromDateKey(s.session.day);
    const std::string hint = calendar ? std::to_string(day.day) + " de " + ui::monthName(day.month) : "Digite para buscar";
    auto *typed = label(box, search_.empty() ? hint : search_ + "|", 12, search_.empty() ? 5 : 3, 284 - left);
    lv_label_set_long_mode(typed, LV_LABEL_LONG_DOT); lv_obj_set_height(typed, 18);
    if (search_.empty()) lv_obj_set_style_text_color(typed, lv_color_hex(style::muted), 0);
    auto *listObject = lv_obj_create(body_); lv_obj_remove_style_all(listObject);
    lv_obj_add_flag(listObject, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    lv_obj_set_pos(listObject, 0, 33); lv_obj_set_size(listObject, 314, 149); lv_obj_set_scroll_dir(listObject, LV_DIR_VER);
    const std::string query = lowerAscii(search_); int y = 0;
    auto add = [&](uint32_t id, const std::string &title, const std::string &detail, const std::string &extra, const std::string &badge, uint32_t color) {
        const std::string name = title.empty() ? "Sem título" : title;
        if (lowerAscii(name + " " + detail + " " + extra).find(query) == std::string::npos) return;
        row(listObject, name, detail, y, Command::OpenItem, int(id), badge, color); y += 41;
    };
    if (app_ == AppId::Notes) {
        for (const auto &x : s.notes) add(x.id, x.title, ui::firstLine(x.text), x.text, "", 0);
    } else if (app_ == AppId::Contacts) {
        std::vector<const Contact *> sorted; for (const auto &x : s.contacts) sorted.push_back(&x);
        std::stable_sort(sorted.begin(), sorted.end(), [](const Contact *a, const Contact *b) { return lowerAscii(a->name) < lowerAscii(b->name); });
        for (const auto *x : sorted) {
            size_t bytes = 1; while (bytes < x->name.size() && (uint8_t(x->name[bytes]) & 0xC0) == 0x80) ++bytes;
            std::string initial = x->name.empty() ? "?" : x->name.substr(0, bytes);
            if (initial[0] >= 'a' && initial[0] <= 'z') initial[0] = char(initial[0] - 32);
            add(x->id, x->name, x->phone.empty() ? x->email : x->phone, x->email + " " + x->detail, initial, ui::avatarColor(x->id));
        }
    } else if (app_ == AppId::Sheet) {
        for (const auto &x : s.sheets) add(x.id, x.title, std::to_string(x.cells.size()) + (x.cells.size() == 1 ? " célula" : " células"), "", "", 0);
    } else if (app_ == AppId::Draw) {
        for (const auto &x : s.sketches) add(x.id, x.title, "", "", "", 0);
    } else if (app_ == AppId::Clock) {
        std::vector<const Alarm *> sorted; for (const auto &x : s.alarms) sorted.push_back(&x);
        std::stable_sort(sorted.begin(), sorted.end(), [](const Alarm *a, const Alarm *b) { return a->hour * 60 + a->minute < b->hour * 60 + b->minute; });
        for (const auto *x : sorted) {
            char time[8]; snprintf(time, sizeof(time), "%02u:%02u", unsigned(x->hour % 24), unsigned(x->minute % 60));
            const size_t before = focusables_.size();
            add(x->id, time, alarmDays(x->days) + (x->label.empty() ? "" : "  •  " + x->label), "", "", 0);
            if (focusables_.size() != before) sliding(focusables_.back(), x->enabled);
        }
    } else {
        std::vector<const Appointment *> sorted;
        for (const auto &event : s.appointments)
            if (!calendar || dateKey(fromUtc(event.start, offset)) == s.session.day) sorted.push_back(&event);
        std::sort(sorted.begin(), sorted.end(), [](const Appointment *a, const Appointment *b) { return a->start < b->start; });
        const bool valid = sys_.clockValid(); const int64_t now = sys_.utc();
        // Upcoming first; events already finished go to the end in gray.
        std::stable_partition(sorted.begin(), sorted.end(), [&](const Appointment *x) { return !valid || std::max(x->start, x->end) >= now; });
        for (const auto *x : sorted) {
            const bool past = valid && std::max(x->start, x->end) < now;
            std::string detail = x->draft.size() == 5 ? "Rascunho: confira os dados" : ui::when(x->start, now, valid, offset);
            if (x->draft.size() != 5 && !x->detail.empty()) detail += "  •  " + ui::firstLine(x->detail);
            add(x->id, x->title, detail, formatCivil(x->start, offset), std::to_string(fromUtc(x->start, offset).day), past ? 0x8A94A8 : style::accent());
        }
    }
    if (!y) {
        auto *image = lv_img_create(listObject); lv_img_set_src(image, pda_icons_36[unsigned(app_)]); lv_obj_set_pos(image, 136, 28);
        auto *empty = label(listObject, search_.empty() ? "Nada por aqui ainda.\nEnter cria o primeiro." : "Nada encontrado.\nNovo usa esse texto como título.", 0, 72, 308);
        lv_obj_set_style_text_align(empty, LV_TEXT_ALIGN_CENTER, 0); lv_obj_set_style_text_color(empty, lv_color_hex(style::muted), 0);
    }
}
void Workspace::newItem() {
    auto &s = sys_.state;
    const bool full = (app_ == AppId::Notes && s.notes.size() >= limits::notes) ||
        (app_ == AppId::Contacts && s.contacts.size() >= limits::contacts) ||
        ((app_ == AppId::Agenda || app_ == AppId::Calendar) && s.appointments.size() >= limits::events) ||
        (app_ == AppId::Draw && s.sketches.size() >= limits::sketches) ||
        (app_ == AppId::Sheet && s.sheets.size() >= limits::sheets) ||
        (app_ == AppId::Clock && s.alarms.size() >= limits::alarms);
    if (full) { message("Limite de itens atingido. Exporte e remova um item para criar outro."); return; }
    const uint32_t id = s.allocateId(); if (!id) { message("Limite de identificadores atingido."); return; }
    if (app_ == AppId::Notes) { Note x; x.id = id; x.title = "Nova nota"; s.notes.push_back(x); }
    else if (app_ == AppId::Contacts) { Contact x; x.id = id; x.name = "Novo contato"; s.contacts.push_back(x); }
    else if (app_ == AppId::Draw) { Sketch x; x.id = id; x.title = "Desenho " + std::to_string(s.sketches.size() + 1); s.sketches.push_back(std::move(x)); }
    else if (app_ == AppId::Sheet) { Sheet x; x.id = id; x.title = "Planilha " + std::to_string(s.sheets.size() + 1); s.sheets.push_back(x); }
    else if (app_ == AppId::Clock) { Alarm x; x.id = id; s.alarms.push_back(x); }
    else {
        Appointment x; x.id = id; x.title = "Novo compromisso";
        CivilTime date = app_ == AppId::Calendar ? fromDateKey(s.session.day) :
            sys_.clockValid() ? fromUtc(sys_.utc(), s.preferences.timezoneMinutes) : fromDateKey(s.session.day);
        date.hour = 9; date.minute = date.second = 0; x.start = toUtc(date, s.preferences.timezoneMinutes);
        s.appointments.push_back(x);
    }
    // A search without results becomes the new item title.
    if (!search_.empty()) {
        if (app_ == AppId::Notes) s.notes.back().title = search_;
        else if (app_ == AppId::Contacts) s.contacts.back().name = search_;
        else if (app_ == AppId::Draw) s.sketches.back().title = search_;
        else if (app_ == AppId::Sheet) s.sheets.back().title = search_;
        else if (app_ == AppId::Clock) s.alarms.back().label = search_;
        else s.appointments.back().title = search_;
        search_.clear();
    }
    sys_.changed(true); openItem(id);
}
// Reminders and alarms made on the watch, and events that repeat or come from
// other calendars: shown whole, changed only where they were made.
void Workspace::lockedItem(uint32_t id) {
    const auto &s = sys_.state; const int offset = s.preferences.timezoneMinutes; std::string text = itemTitle(id);
    if (app_ == AppId::Clock) {
        const auto *x = findById(s.alarms, id); if (!x) return;
        char time[8]; snprintf(time, sizeof(time), "%02u:%02u", unsigned(x->hour % 24), unsigned(x->minute % 60));
        text = std::string(time) + "  •  " + alarmDays(x->days) + (x->enabled ? "" : "  •  desligado") + (text.empty() ? "" : "\n" + text);
    } else if (const auto *x = findById(s.appointments, id)) {
        text += "\n" + ui::when(x->start, sys_.utc(), sys_.clockValid(), offset); if (x->end) text += "  até  " + formatCivil(x->end, offset);
        if (!x->detail.empty()) text += "\n" + x->detail;
    }
    message(text + "\n\nSó dá para mudar no relógio ou no celular.");
}
void Workspace::openItem(uint32_t id) {
    if (sys_.locked(id)) { lockedItem(id); return; }
    auto &v = sys_.state.session; v.document = id; v.selected = 0; v.draft.clear(); v.field = 0; v.caret = 0;
    if (app_ == AppId::Notes) editor(Form::Note, false);
    else if (app_ == AppId::Contacts) editor(Form::Contact, false);
    else if (app_ == AppId::Agenda || app_ == AppId::Calendar) editor(Form::Event, false);
    else if (app_ == AppId::Clock) editor(Form::Alarm, false);
    else { v.view = app_ == AppId::Draw ? 3 : 4; v.editing = false; v.form = 0; render(); }
    sys_.changed(true);
}
template<class T> static void eraseId(std::vector<T> &items, uint32_t id) {
    items.erase(std::remove_if(items.begin(), items.end(), [id](const T &x) { return x.id == id; }), items.end());
}
void Workspace::deleteItem() {
    auto &s = sys_.state; const uint32_t id = s.session.document;
    if (app_ == AppId::Notes) eraseId(s.notes, id);
    else if (app_ == AppId::Contacts) eraseId(s.contacts, id);
    else if (app_ == AppId::Agenda || app_ == AppId::Calendar) eraseId(s.appointments, id);
    else if (app_ == AppId::Draw) eraseId(s.sketches, id);
    else if (app_ == AppId::Sheet) eraseId(s.sheets, id);
    else if (app_ == AppId::Clock) eraseId(s.alarms, id);
    s.session.document = 0; s.session.view = 0; s.session.form = 0; s.session.draft.clear(); s.session.selected = 0;
    modal_ = Modal::None; sys_.changed(true); render();
}
void Workspace::calendar() {
    auto &v = sys_.state.session; contentFocus_ = true;
    CivilTime date = fromDateKey(v.day);
    button(body_, "<", 0, 0, 30, Command::CalPrevious);
    auto *month = label(body_, std::string(ui::monthName(date.month)) + " " + std::to_string(date.year), 34, 2, 150);
    lv_obj_set_style_text_font(month, &pda_font_title, 0); lv_obj_set_style_text_align(month, LV_TEXT_ALIGN_CENTER, 0);
    button(body_, ">", 188, 0, 30, Command::CalNext);
    button(body_, "Hoje", 238, 0, 70, Command::CalToday);
    static const char *days[] = {"dom", "seg", "ter", "qua", "qui", "sex", "sáb"};
    for (int i = 0; i < 7; ++i) {
        auto *name = label(body_, days[i], i * 44, 30, 44);
        lv_obj_set_style_text_font(name, &pda_font_small, 0); lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_color(name, lv_color_hex(i ? style::muted : style::danger), 0);
    }
    CivilTime first = date; first.day = 1; const int start = weekDay(first), offset = sys_.state.preferences.timezoneMinutes;
    const uint32_t today = sys_.clockValid() ? dateKey(fromUtc(sys_.utc(), offset)) : 0;
    for (int day = 1; day <= daysInMonth(date.year, date.month); ++day) {
        const int index = start + day - 1; CivilTime candidate = date; candidate.day = day;
        const uint32_t key = dateKey(candidate); bool hasEvent = false;
        for (const auto &event : sys_.state.appointments) if (dateKey(fromUtc(event.start, offset)) == key) hasEvent = true;
        auto *cell = button(body_, std::to_string(day), index % 7 * 44 + 2, 46 + index / 7 * 23, 40, Command::CalDay, int(key), 22);
        lv_obj_set_style_border_width(cell, key == today ? 2 : 0, 0); lv_obj_set_style_border_color(cell, lv_color_hex(style::accent()), 0);
        lv_obj_set_style_bg_opa(cell, LV_OPA_TRANSP, 0); lv_obj_set_style_bg_opa(cell, LV_OPA_COVER, LV_STATE_FOCUSED);
        auto *number = lv_obj_get_child(cell, 0); lv_obj_set_y(number, -1);
        if (hasEvent) {
            lv_obj_set_style_text_font(number, &pda_font_bold, 0);
            auto *dot = lv_obj_create(cell); lv_obj_remove_style_all(dot); lv_obj_set_size(dot, 6, 6); lv_obj_align(dot, LV_ALIGN_RIGHT_MID, -2, 0);
            lv_obj_set_style_radius(dot, 3, 0); lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(dot, lv_color_hex(day == date.day ? 0xFFFFFF : style::selected), 0); lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
        }
        if (day == date.day) { v.selected = int16_t(focusables_.size() - 1); lv_group_focus_obj(cell); }
    }
}
}
