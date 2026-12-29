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
        noteCards(listObject, query, y);
    } else if (app_ == AppId::Contacts) {
        std::vector<const Contact *> sorted; for (const auto &x : s.contacts) sorted.push_back(&x);
        std::stable_sort(sorted.begin(), sorted.end(), [](const Contact *a, const Contact *b) { return lowerAscii(a->name) < lowerAscii(b->name); });
        for (const auto *x : sorted) {
            add(x->id, x->name, x->phone.empty() ? x->email : x->phone, x->email + " " + x->detail, ui::initial(x->name), ui::avatarColor(x->id));
        }
    } else if (app_ == AppId::Sheet) {
        for (const auto &x : s.sheets) add(x.id, x.title, std::to_string(x.cells.size()) + (x.cells.size() == 1 ? " célula" : " células"), "", ui::initial(x.title), style::accent());
    } else if (app_ == AppId::Draw) {
        sketchCards(listObject, query, y);
    } else if (app_ == AppId::Clock) {
        std::vector<const Alarm *> sorted; for (const auto &x : s.alarms) sorted.push_back(&x);
        std::stable_sort(sorted.begin(), sorted.end(), [](const Alarm *a, const Alarm *b) { return a->hour * 60 + a->minute < b->hour * 60 + b->minute; });
        for (const auto *x : sorted) {
            char time[8]; snprintf(time, sizeof(time), "%02u:%02u", unsigned(x->hour % 24), unsigned(x->minute % 60));
            const size_t before = focusables_.size();
            const std::string days = alarmDays(x->days);
            add(x->id, x->label.empty() ? days : x->label, x->label.empty() ? "" : days, time, time, x->enabled ? style::accent() : 0x8A94A8);
            if (focusables_.size() == before) continue;
            sliding(focusables_.back(), x->enabled); if (!x->enabled) lv_obj_set_style_text_opa(focusables_.back(), 150, 0);
        }
    } else agendaList(listObject, query, y);
    if (!y) {
        auto *image = lv_img_create(listObject); lv_img_set_src(image, pda_icons_36[unsigned(app_)]); lv_obj_set_pos(image, 136, 28);
        auto *empty = label(listObject, search_.empty() ? "Nada por aqui ainda.\nEnter cria o primeiro." : "Nada encontrado.\nNovo usa esse texto como título.", 0, 72, 308);
        lv_obj_set_style_text_align(empty, LV_TEXT_ALIGN_CENTER, 0); lv_obj_set_style_text_color(empty, lv_color_hex(style::muted), 0);
    }
}
// Colored cards, two on each line, the newest first.
void Workspace::noteCards(lv_obj_t *list, const std::string &query, int &y) {
    static const uint32_t papers[] = {0xFFE9A8, 0xFFD3C2, 0xCDEFD2, 0xCFE3FF, 0xE6D7FB, 0xFFD5E6}, night[] = {0x5C4A10, 0x643422, 0x20532F, 0x20467A, 0x4A3473, 0x662C4B};
    const auto &notes = sys_.state.notes; int shown = 0;
    for (size_t i = notes.size(); i-- > 0;) {
        const auto &x = notes[i]; const std::string title = x.title.empty() ? "Sem título" : x.title;
        if (lowerAscii(title + " " + x.text).find(query) == std::string::npos) continue;
        const uint32_t paper = style::dark ? night[x.id % 6] : papers[x.id % 6]; const int column = shown % 2; y = shown / 2 * 76; ++shown;
        auto *object = lv_btn_create(list); lv_obj_remove_style_all(object); lv_obj_set_pos(object, column * 157, y); lv_obj_set_size(object, 151, 71);
        lv_obj_set_style_radius(object, 10, 0); lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(object, lv_color_hex(paper), 0);
        lv_obj_set_style_border_width(object, 2, 0); lv_obj_set_style_border_color(object, lv_color_hex(ui::mix(paper, style::ink, 9)), 0);
        style::focusFrame(object);
        ui::line(object, title, &pda_font_bold, 9, 5, 133, style::ink);
        // The title of a quick note repeats its first line: show what comes after.
        std::string body = x.text; if (body.compare(0, title.size(), title) == 0) body.erase(0, title.size());
        body.erase(0, body.find_first_not_of(" \n")); if (body.size() > 160) body = ui::firstLine(body.substr(0, body.find('\n', 60)), 160);
        auto *text = ui::line(object, body, &pda_font_small, 9, 26, 133, style::dark ? 0xC9D3E6 : 0x3D4659); lv_obj_set_height(text, pda_font_small.line_height * 2 + 2);
        wire(object, Command::OpenItem, int(x.id));
    }
    if (shown) y += 76;
}
void Workspace::sketchCards(lv_obj_t *list, const std::string &query, int &y) {
    constexpr int width = limits::sketchWidth / 2, height = limits::sketchHeight / 2; int shown = 0;
    for (const auto &x : sys_.state.sketches) {
        const std::string title = x.title.empty() ? "Sem título" : x.title; if (lowerAscii(title).find(query) == std::string::npos) continue;
        thumbnails_.emplace_back(size_t(width * height)); auto &pixels = thumbnails_.back(); thumbnailImages_.push_back(lv_img_dsc_t()); auto &image = thumbnailImages_.back();
        for (int row = 0; row < height; ++row) for (int column = 0; column < width; ++column) {
            int ink = 0; for (int i = 0; i < 4; ++i) ink += x.pixel(column * 2 + i % 2, row * 2 + i / 2);
            pixels[size_t(row * width + column)] = uint8_t(ink ? 135 + ink * 30 : 0);
        }
        image.header.cf = LV_IMG_CF_ALPHA_8BIT; image.header.always_zero = 0; image.header.w = width; image.header.h = height; image.data_size = uint32_t(pixels.size()); image.data = pixels.data();
        y = shown / 2 * 96;
        auto *object = lv_btn_create(list); style::button(object); lv_obj_set_pos(object, shown % 2 * 157, y); lv_obj_set_size(object, 151, 91); lv_obj_set_style_radius(object, 10, 0); ++shown;
        auto *name = lv_label_create(object); lv_obj_set_pos(name, 8, 68); lv_obj_set_size(name, 134, 18); lv_label_set_long_mode(name, LV_LABEL_LONG_DOT); lv_label_set_text(name, title.c_str());
        auto *paper = lv_img_create(object); lv_img_set_src(paper, &image); lv_obj_set_pos(paper, 3, 2); lv_obj_set_style_bg_opa(paper, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(paper, lv_color_white(), 0);
        lv_obj_set_style_radius(paper, 7, 0); lv_obj_set_style_img_recolor(paper, lv_color_hex(style::boardInk), 0); lv_obj_set_style_img_recolor_opa(paper, LV_OPA_COVER, 0);
        wire(object, Command::OpenItem, int(x.id));
    }
    if (shown) y += 96;
}
static bool wholeDay(const Appointment &x, int offset) {
    const auto start = fromUtc(x.start, offset); const int64_t length = x.end - x.start;
    return !start.hour && !start.minute && length > 0 && (length % 86400 == 0 || length % 86400 >= 86340);
}
// "hoje 09:30 até 10:30", "sexta, 2 de janeiro • dia todo".
std::string Workspace::eventMoment(const Appointment &x) const {
    const int offset = sys_.state.preferences.timezoneMinutes; const auto start = fromUtc(x.start, offset), end = fromUtc(x.end, offset);
    if (wholeDay(x, offset)) return ui::longDate(start) + "  •  dia todo";
    std::string out = ui::when(x.start, sys_.utc(), sys_.clockValid(), offset);
    if (x.end > x.start) {
        char time[16]; if (dateKey(start) == dateKey(end)) snprintf(time, sizeof(time), "%02d:%02d", end.hour, end.minute); else snprintf(time, sizeof(time), "%02d/%02d", end.day, end.month);
        out += std::string(" até ") + time;
    }
    return out;
}
void Workspace::refreshCountdown() {
    if (!countdown_) return;
    const int64_t now = sys_.utc();
    ui::setText(countdown_, now < countdownStart_ ? "Próximo  •  " + ui::timeLeft(countdownStart_ - now) : now < std::max(countdownEnd_, countdownStart_ + 60) ? "Agora" : "Já passou");
}
// The next one on top, then by day. The calendar shows only its day.
void Workspace::agendaList(lv_obj_t *list, const std::string &query, int &y) {
    const auto &s = sys_.state; const int offset = s.preferences.timezoneMinutes; const bool calendar = app_ == AppId::Calendar, valid = sys_.clockValid(); const int64_t now = sys_.utc();
    const auto today = fromUtc(now, offset); const uint32_t key = dateKey(today), tomorrow = dateKey(addDays(today, 1)), week = dateKey(addDays(today, 6));
    std::vector<const Appointment *> sorted;
    for (const auto &x : s.appointments) {
        if (calendar && dateKey(fromUtc(x.start, offset)) != s.session.day) continue;
        if (lowerAscii(x.title + " " + ui::when(x.start, now, valid, offset) + " " + formatCivil(x.start, offset) + " " + x.detail).find(query) != std::string::npos) sorted.push_back(&x);
    }
    std::sort(sorted.begin(), sorted.end(), [](const Appointment *a, const Appointment *b) { return a->start < b->start; });
    auto past = [&](const Appointment *x) { return valid && std::max(x->start, x->end) < now; };
    std::stable_partition(sorted.begin(), sorted.end(), [&](const Appointment *x) { return !past(x); });
    const Appointment *next = nullptr;
    if (!calendar && valid && query.empty()) for (const auto *x : sorted) if (!next && !past(x) && x->draft.size() != 5 && !wholeDay(*x, offset)) next = x;
    if (next) {
        auto *object = lv_btn_create(list); lv_obj_remove_style_all(object); lv_obj_set_pos(object, 0, 0); lv_obj_set_size(object, 308, 62); ui::paintHero(object, style::accent());
        style::focusFrame(object, 0xFFFFFF);
        ui::line(object, next->title.empty() ? "Sem título" : next->title, &pda_font_bold, 12, 22, 284, 0xFFFFFF);
        countdown_ = ui::line(object, "", &pda_font_small, 12, 5, 284, 0xDCE8FF); ui::line(object, eventMoment(*next), &pda_font_small, 12, 42, 284, 0xDCE8FF);
        countdownStart_ = next->start; countdownEnd_ = next->end; refreshCountdown(); wire(object, Command::OpenItem, int(next->id)); y = 67;
    }
    std::string group;
    for (const auto *x : sorted) {
        if (x == next) continue;
        const auto start = fromUtc(x->start, offset); const uint32_t day = dateKey(start); const bool old = past(x), draft = x->draft.size() == 5;
        const bool running = valid && x->start < now && !old; const bool near = valid && !old && (running || day <= tomorrow);
        const std::string name = old ? "Já passaram" : !valid ? "Compromissos" : running || day == key ? "Hoje" : day == tomorrow ? "Amanhã" : day <= week ? "Esta semana" : "Depois";
        if (!calendar && name != group) {
            group = name; auto *heading = ui::line(list, name, &pda_font_bold, 4, y, 300, old ? style::muted : style::ink); (void)heading; y += 20;
        }
        char time[12]; if (wholeDay(*x, offset)) snprintf(time, sizeof(time), "dia todo"); else snprintf(time, sizeof(time), "%02d:%02d", start.hour, start.minute);
        std::string detail; if (draft) detail = "Rascunho: confira os dados";
        else {
            if (!calendar && !near) { detail = std::string(ui::weekDayName(weekDay(start))) + ", " + std::to_string(start.day) + " de " + ui::monthName(start.month); }
            if (!x->detail.empty()) detail += (detail.empty() ? "" : "  •  ") + ui::firstLine(x->detail);
            if (detail.empty() && sys_.locked(x->id)) detail = "Do relógio ou do celular";
        }
        // Color: reminder of the watch, whole day, or appointment.
        const uint32_t color = old ? 0x8A94A8 : draft ? style::danger : !x->end && sys_.locked(x->id) ? 0xC27A00 : wholeDay(*x, offset) ? 0x1A7A4B : style::accent();
        auto *object = row(list, x->title.empty() ? "Sem título" : x->title, detail, y, Command::OpenItem, int(x->id), time, color); y += 41;
        if (old) lv_obj_set_style_text_opa(object, 170, 0);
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
    sys_.changed(true); editItem(id);
}
// Whole and easy to read, with what can be done. Reminders and alarms made on the
// watch, and events that repeat or come from other calendars, change only there.
void Workspace::itemCard(uint32_t id) {
    const auto &s = sys_.state; const bool locked = sys_.locked(id); std::string title = itemTitle(id), top, text; uint32_t color = style::accent();
    const auto *contact = app_ == AppId::Contacts ? findById(s.contacts, id) : nullptr; if (title.empty()) title = "Sem título";
    if (contact) { top = contact->phone.empty() ? "Sem telefone" : contact->phone; color = ui::avatarColor(id); text = contact->email + (contact->email.empty() || contact->detail.empty() ? "" : "\n") + contact->detail; }
    else if (app_ == AppId::Clock) {
        const auto *x = findById(s.alarms, id); if (!x) return;
        char time[8]; snprintf(time, sizeof(time), "%02u:%02u", unsigned(x->hour % 24), unsigned(x->minute % 60)); top = std::string(time) + "  •  " + alarmDays(x->days) + (x->enabled ? "" : "  •  desligado");
    } else if (const auto *x = findById(s.appointments, id)) {
        top = eventMoment(*x); text = x->detail;
        if (x->reminderMinutes >= 0 && !locked) text += (text.empty() ? "" : "\n") + (x->reminderMinutes ? "Lembrete " + std::to_string(x->reminderMinutes) + " min antes" : std::string("Lembrete na hora"));
    } else return;
    if (locked) text += (text.empty() ? "" : "\n\n") + std::string("Só dá para mudar no relógio ou no celular.");
    if (text.empty()) text = contact ? "Sem e-mail nem observações." : "Sem observações.";
    checkpoint(); modal_ = Modal::Card; card_ = id; rendering_ = true; clear();
    auto *panel = ui::hero(body_, 0, 0, 308, 62, color); const int left = contact ? 66 : 14;
    if (contact) { auto *face = ui::badge(panel, ui::initial(title), 0xFFFFFF, 10, 9, 44); lv_obj_set_style_text_color(face, lv_color_hex(color), 0); }
    ui::line(panel, title, &pda_font_title, left, 9, 296 - left, 0xFFFFFF); ui::line(panel, top, &pda_font, left, 34, 296 - left, 0xE6EDFA);
    auto *sheet = lv_obj_create(body_); lv_obj_remove_style_all(sheet); lv_obj_set_pos(sheet, 0, 67); lv_obj_set_width(sheet, 308); lv_obj_set_style_radius(sheet, 10, 0);
    lv_obj_set_style_bg_opa(sheet, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(sheet, lv_color_hex(style::surface), 0); lv_obj_clear_flag(sheet, LV_OBJ_FLAG_SCROLLABLE);
    auto *content = label(sheet, text, 13, 9, 282); lv_obj_update_layout(content); const int height = std::max(74, int(lv_obj_get_height(content)) + 18); lv_obj_set_height(sheet, height);
    const int y = 67 + height + 6;
    if (locked) style::primary(button(body_, "Voltar", 79, y, 150, Command::Cancel, 0, 33));
    else {
        const bool sms = contact && !contact->phone.empty(); const int width = sms ? 99 : 151, step = sms ? 104 : 157; int x = 0;
        style::primary(button(body_, "Editar", x, y, width, Command::EditItem, int(id), 33)); x += step;
        if (sms) { button(body_, "SMS", x, y, width, Command::SmsItem, int(id), 33); x += step; }
        button(body_, "Excluir", x, y, width, Command::DeleteCard, int(id), 33);
    }
    lv_group_focus_obj(focusables_[0]); rendering_ = false; refreshFooter();
}
void Workspace::openItem(uint32_t id) {
    if (sys_.locked(id) || app_ == AppId::Contacts) { itemCard(id); return; }
    const auto *event = app_ == AppId::Agenda || app_ == AppId::Calendar ? findById(sys_.state.appointments, id) : nullptr;
    if (event && event->draft.size() != 5) { itemCard(id); return; } // An unfinished one goes back to its form.
    editItem(id);
}
void Workspace::editItem(uint32_t id) {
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
// The month on the left and what the chosen day has on the right.
void Workspace::calendar() {
    auto &v = sys_.state.session; contentFocus_ = true; const CivilTime date = fromDateKey(v.day); constexpr int step = 27;
    button(body_, "<", 0, 0, 28, Command::CalPrevious);
    auto *month = ui::line(body_, std::string(ui::monthName(date.month)) + " " + std::to_string(date.year), &pda_font_bold, 30, 5, 129, style::ink); lv_obj_set_style_text_align(month, LV_TEXT_ALIGN_CENTER, 0);
    button(body_, ">", 161, 0, 28, Command::CalNext);
    button(body_, "Hoje", 197, 0, 111, Command::CalToday);
    static const char *days[] = {"D", "S", "T", "Q", "Q", "S", "S"};
    for (int i = 0; i < 7; ++i) lv_obj_set_style_text_align(ui::line(body_, days[i], &pda_font_small, i * step, 31, step, i ? style::muted : style::danger), LV_TEXT_ALIGN_CENTER, 0);
    CivilTime first = date; first.day = 1; const int start = weekDay(first), offset = sys_.state.preferences.timezoneMinutes;
    const uint32_t today = sys_.clockValid() ? dateKey(fromUtc(sys_.utc(), offset)) : 0; std::vector<const Appointment *> chosen; uint32_t busy = 0;
    for (const auto &x : sys_.state.appointments) {
        const auto at = fromUtc(x.start, offset); if (dateKey(at) == v.day) chosen.push_back(&x);
        if (at.year == date.year && at.month == date.month) busy |= 1u << at.day;
    }
    for (int day = 1; day <= daysInMonth(date.year, date.month); ++day) {
        const int index = start + day - 1; CivilTime candidate = date; candidate.day = day; const uint32_t key = dateKey(candidate);
        auto *cell = button(body_, std::to_string(day), index % 7 * step, 47 + index / 7 * 23, step - 1, Command::CalDay, int(key), 22);
        lv_obj_set_style_border_width(cell, key == today ? 2 : 0, 0); lv_obj_set_style_border_color(cell, lv_color_hex(style::accentText()), 0);
        if (day == date.day) style::chosen(cell, true); else lv_obj_set_style_bg_opa(cell, LV_OPA_TRANSP, 0); lv_obj_set_style_pad_all(cell, 0, 0);
        auto *number = lv_obj_get_child(cell, 0); lv_obj_set_width(number, step - 3); lv_obj_set_y(number, -1);
        if (busy >> day & 1) {
            lv_obj_set_style_text_font(number, &pda_font_bold, 0);
            auto *dot = lv_obj_create(cell); lv_obj_remove_style_all(dot); lv_obj_set_size(dot, 12, 3); lv_obj_align(dot, LV_ALIGN_BOTTOM_MID, 0, -1);
            lv_obj_set_style_radius(dot, 2, 0); lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(dot, lv_color_hex(day == date.day ? 0xFFFFFF : style::accentText(style::selected)), 0); lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
        }
        if (day == date.day) { v.selected = int16_t(focusables_.size() - 1); lv_group_focus_obj(cell); }
    }
    auto *panel = ui::hero(body_, 197, 32, 111, 150, style::accent());
    ui::line(panel, std::string(ui::weekDayName(weekDay(date))) + ", " + std::to_string(date.day), &pda_font_bold, 9, 6, 96, 0xFFFFFF);
    std::sort(chosen.begin(), chosen.end(), [](const Appointment *a, const Appointment *b) { return a->start < b->start; });
    const size_t shown = chosen.size() > 3 ? 2 : chosen.size();
    for (size_t i = 0; i < shown; ++i) {
        const auto &x = *chosen[i]; const auto at = fromUtc(x.start, offset); char time[8]; snprintf(time, sizeof(time), "%02d:%02d", at.hour, at.minute);
        auto *object = lv_btn_create(panel); lv_obj_remove_style_all(object); lv_obj_set_pos(object, 4, 27 + int(i) * 40); lv_obj_set_size(object, 103, 37); lv_obj_set_style_radius(object, 7, 0);
        lv_obj_set_style_bg_color(object, lv_color_white(), 0); lv_obj_set_style_bg_opa(object, 38, 0); style::focusFrame(object, 0xFFFFFF);
        ui::line(object, x.title.empty() ? "Sem título" : x.title, &pda_font_bold, 6, 16, 92, 0xFFFFFF); ui::line(object, wholeDay(x, offset) ? "dia todo" : time, &pda_font_small, 6, 2, 92, 0xFFE0E3);
        wire(object, Command::OpenItem, int(x.id));
    }
    if (chosen.empty()) { auto *none = label(panel, "Nada marcado.\n\nN cria um compromisso.", 9, 34, 94); lv_obj_set_style_text_color(none, lv_color_hex(0xFFE0E3), 0); }
    else if (shown < chosen.size()) ui::line(panel, "e mais " + std::to_string(chosen.size() - shown), &pda_font, 10, 116, 94, 0xFFFFFF);
}
}
