#include "pda/shell.h"
#include "pda/ui_style.h"
#include "pda/ui_common.h"
#include "pda/expression.h"
#include <algorithm>
#include <cstring>
#include <stdio.h>

namespace pda {
namespace {
constexpr int homeTopY = 24, searchLimit = 80;
// Diagnostics opens from the settings and the search: the other apps fill the grid.
bool onHome(const AppInfo &app) { return app.id != AppId::InputTest; }
lv_obj_t *text(lv_obj_t *parent, const std::string &value, const lv_font_t *font, int x, int y, int width, uint32_t color) {
    auto *label = lv_label_create(parent); lv_obj_set_pos(label, x, y); lv_obj_set_size(label, width, font->line_height);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(label, font, 0); lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_text(label, value.c_str()); return label;
}
}
// Header, content and footer geometry for the home, normal apps and fullscreen apps.
void Shell::layout(bool full) {
    immersive_ = full;
    const bool home = !current_;
    auto *bar = lv_obj_get_parent(title_), *screen = lv_scr_act();
    if (full) lv_obj_add_flag(bar, LV_OBJ_FLAG_HIDDEN); else lv_obj_clear_flag(bar, LV_OBJ_FLAG_HIDDEN);
    const auto game = system_->state.session.document;
    const bool footer = !home && (!full || (current_->id == AppId::Games && game != 1 && game != 2 && game != 3 && game != 9 && game != 10));
    if (footer) lv_obj_clear_flag(footer_, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(footer_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(screen, lv_color_hex(home ? style::homeTop : style::paper), 0);
    lv_obj_set_style_bg_grad_color(screen, lv_color_hex(style::homeBottom), 0);
    lv_obj_set_style_bg_grad_dir(screen, home ? LV_GRAD_DIR_VER : LV_GRAD_DIR_NONE, 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(style::accent()), 0);
    lv_obj_set_style_bg_opa(bar, home ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
    if (home) { lv_obj_add_flag(back_, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(time_, LV_OBJ_FLAG_HIDDEN); }
    else { lv_obj_clear_flag(back_, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(time_, LV_OBJ_FLAG_HIDDEN); }
    lv_obj_set_pos(title_, home ? 10 : 36, home ? 4 : 5); lv_obj_set_width(title_, home ? 212 : 160);
    lv_obj_add_flag(homePhone_, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_text_font(title_, home ? &pda_font : &pda_font_bold, 0);
    lv_obj_set_pos(battery_, home ? 238 : 200, home ? 6 : 7);
    lv_obj_set_pos(body_, 0, full ? 0 : home ? homeTopY : style::bodyTop);
    lv_obj_set_size(body_, 320, full ? 240 : home ? 240 - homeTopY : style::bodyHeight);
    lv_obj_set_style_pad_all(body_, full || home ? 0 : 6, 0);
    lv_obj_update_layout(body_);
}
void Shell::showHome() {
#ifdef PDA_CHAT
    leaveChat();
#endif
    leavePhone();
    if (remote_.enable) remote_.enable(false);
    remoteStatus_ = nullptr;
    remotePanel_ = nullptr; remoteMask_ = 0; remoteRebuild_ = false;
    if (workspace_) workspace_->leave();
    current_ = nullptr; diagnostic_ = nullptr; keyNavigation_ = false; search_.clear();
    style::accent() = style::selected;
    layout(false);
    if (!system_->state.session.home) { system_->state.session.home = true; system_->changed(true); }
    buildHome();
}
void Shell::addHomeItem(HomeItem::Kind kind, lv_obj_t *object, const AppInfo *app, uint32_t id) {
    HomeItem item; item.kind = kind; item.object = object; item.app = app; item.id = id;
    homeItems_.push_back(item);
    lv_obj_add_event_cb(object, homeItemClicked, LV_EVENT_CLICKED, this);
    lv_group_add_obj(focus_, object);
}
void Shell::buildHome() {
    lv_group_remove_all_objs(focus_); lv_obj_clean(body_); lv_obj_scroll_to_y(body_, 0, LV_ANIM_OFF);
    homeItems_.clear(); homeClock_ = homeTitle_ = homeWhen_ = homeBadge_ = homeNotices_ = nullptr;
    if (!search_.empty()) { buildResults(); return; }
    lv_obj_clear_flag(body_, LV_OBJ_FLAG_SCROLLABLE);
    homeClock_ = lv_label_create(body_); lv_obj_set_pos(homeClock_, 9, 1); lv_obj_set_width(homeClock_, 140);
    lv_label_set_long_mode(homeClock_, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_font(homeClock_, &pda_font_clock, 0); lv_obj_set_style_text_color(homeClock_, lv_color_white(), 0);
    lv_label_set_text(homeClock_, "");
    auto *info = lv_btn_create(body_); lv_obj_remove_style_all(info);
    lv_obj_set_pos(info, 152, 2); lv_obj_set_size(info, 162, 40); lv_obj_set_style_radius(info, 9, 0);
    lv_obj_set_style_bg_color(info, lv_color_white(), 0); lv_obj_set_style_bg_opa(info, 36, 0);
    lv_obj_set_style_bg_opa(info, 110, LV_STATE_FOCUSED); lv_obj_set_style_bg_opa(info, 130, LV_STATE_PRESSED);
    homeTitle_ = text(info, "", &pda_font_bold, 9, 3, 146, 0xFFFFFF);
    homeWhen_ = text(info, "", &pda_font_small, 9, 22, 146, 0xD5DCF5);
    // Every app fits on one screen: five columns by three rows.
    size_t place = 0;
    for (size_t i = 0; i < appCount; ++i) {
        if (!onHome(apps[i])) continue;
        auto *tile = lv_btn_create(body_); lv_obj_remove_style_all(tile);
        lv_obj_set_pos(tile, int(place % 5) * 64, 46 + int(place / 5) * 56); lv_obj_set_size(tile, 64, 55);
        lv_obj_set_style_radius(tile, 10, 0); lv_obj_set_style_bg_color(tile, lv_color_white(), 0);
        lv_obj_set_style_bg_opa(tile, 64, LV_STATE_FOCUSED); lv_obj_set_style_bg_opa(tile, 110, LV_STATE_PRESSED);
        lv_obj_set_style_border_color(tile, lv_color_white(), 0);
        lv_obj_set_style_border_width(tile, 1, LV_STATE_FOCUSED); lv_obj_set_style_border_opa(tile, 170, LV_STATE_FOCUSED);
        auto *name = lv_label_create(tile); lv_label_set_text(name, apps[i].name);
        lv_obj_set_style_text_font(name, &pda_font_small, 0); lv_obj_set_style_text_color(name, lv_color_white(), 0);
        lv_obj_align(name, LV_ALIGN_BOTTOM_MID, 0, 0);
        auto *icon = lv_img_create(tile); lv_img_set_src(icon, pda_icons_36[unsigned(apps[i].id)]);
        lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 3);
        if (apps[i].id == AppId::Agenda || apps[i].id == AppId::Phone) {
            auto *&badge = apps[i].id == AppId::Agenda ? homeBadge_ : homeNotices_;
            badge = lv_label_create(tile); lv_obj_set_size(badge, 17, 15);
            lv_obj_set_style_radius(badge, 8, 0); lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(badge, lv_color_hex(style::danger), 0);
            lv_obj_set_style_text_font(badge, &pda_font_small, 0); lv_obj_set_style_text_color(badge, lv_color_white(), 0);
            lv_obj_set_style_text_align(badge, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_align(badge, LV_ALIGN_TOP_MID, 17, 0); lv_obj_add_flag(badge, LV_OBJ_FLAG_HIDDEN);
        }
        addHomeItem(HomeItem::App, tile, &apps[i], 0); ++place;
    }
    addHomeItem(HomeItem::Info, info, nullptr, 0);
    lv_obj_update_layout(body_);
    if (homeSelected_ >= place) homeSelected_ = 0;
    selectHome(homeSelected_); refreshHome();
}
void Shell::refreshHome() {
    if (current_ || !homeClock_) return;
    auto &s = system_->state;
    const bool valid = system_->clockValid(); const int offset = s.preferences.timezoneMinutes;
    const int64_t now = system_->utc(); const auto today = fromUtc(now, offset);
    char clock[8] = "--:--"; if (valid) snprintf(clock, sizeof(clock), "%02d:%02d", today.hour, today.minute);
    ui::setText(homeClock_, clock);
    const bool online = companion_ && companion_->online();
    std::string heading, detail, weather;
    if (online && companion_->weather().valid) weather = std::to_string(companion_->weather().temp) + "°";
    ui::setText(title_, (valid ? ui::longDate(today) : "Início") + (weather.empty() ? "" : "  •  " + weather));
    if (online) lv_obj_clear_flag(homePhone_, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(homePhone_, LV_OBJ_FLAG_HIDDEN);
    const unsigned unread = companion_ ? companion_->unread() : 0;
    if (unread) { ui::setText(homeNotices_, unread > 9 ? "9+" : std::to_string(unread)); lv_obj_clear_flag(homeNotices_, LV_OBJ_FLAG_HIDDEN); }
    else lv_obj_add_flag(homeNotices_, LV_OBJ_FLAG_HIDDEN);
    const Appointment *next = nullptr; unsigned count = 0;
    if (valid) for (const auto &event : s.appointments) {
        if (dateKey(fromUtc(event.start, offset)) == dateKey(today)) ++count;
        if (std::max(event.start, event.end) >= now && (!next || event.start < next->start)) next = &event;
    }
    homeTarget_ = AppId::Agenda; homeTargetId_ = 0;
    if (!system_->store.ready() || !system_->store.error().empty()) {
        heading = system_->store.ready() ? "Erro ao salvar" : "Sem salvar"; detail = "Abra Ajustes"; homeTarget_ = AppId::Settings;
    } else if (s.timerRunning) {
        const auto seconds = unsigned(s.timerMs / 1000); char left[24];
        snprintf(left, sizeof(left), "%u:%02u:%02u", seconds / 3600, seconds / 60 % 60, seconds % 60);
        heading = "Temporizador"; detail = left; homeTarget_ = AppId::Clock;
    } else if (!valid) { heading = "Acertar a hora"; detail = "Ou espere o GPS"; homeTarget_ = AppId::Clock; }
    else if (next) { heading = next->title.empty() ? "Sem título" : next->title; detail = ui::when(next->start, now, valid, offset); homeTargetId_ = next->id; }
    else { heading = "Agenda livre"; detail = weather.empty() ? "Digite para buscar" : weather + " " + companion_->weather().text; }
    ui::setText(homeTitle_, heading); ui::setText(homeWhen_, detail);
    if (count) { ui::setText(homeBadge_, count > 9 ? "9+" : std::to_string(count)); lv_obj_clear_flag(homeBadge_, LV_OBJ_FLAG_HIDDEN); }
    else lv_obj_add_flag(homeBadge_, LV_OBJ_FLAG_HIDDEN);
}
// Universal search: apps first, then personal data, then what can be done with the text.
void Shell::buildResults() {
    lv_obj_add_flag(body_, LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_scrollbar_mode(body_, LV_SCROLLBAR_MODE_AUTO);
    auto &s = system_->state; const std::string query = lowerAscii(search_);
    ui::setText(title_, keyNavigation_ ? "Buscar (WASD move)" : "Buscar");
    auto *box = lv_obj_create(body_); lv_obj_remove_style_all(box);
    lv_obj_set_pos(box, 8, 2); lv_obj_set_size(box, 304, 30); lv_obj_set_style_radius(box, 15, 0);
    lv_obj_set_style_bg_color(box, lv_color_white(), 0); lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    auto *typed = text(box, search_ + "|", &pda_font, 14, 6, 276, style::ink);
    if (search_.size() > 36) { lv_label_set_long_mode(typed, LV_LABEL_LONG_CLIP); ui::setText(typed, "…" + search_.substr(search_.size() - 34) + "|"); }
    int y = 38;
    auto add = [&](HomeItem::Kind kind, const std::string &name, const std::string &detail, AppId icon, const AppInfo *app, uint32_t id) {
        auto *row = lv_btn_create(body_); lv_obj_remove_style_all(row);
        lv_obj_set_pos(row, 8, y); lv_obj_set_size(row, 304, 33); lv_obj_set_style_radius(row, 9, 0);
        lv_obj_set_style_bg_color(row, lv_color_white(), 0); lv_obj_set_style_bg_opa(row, 24, 0);
        lv_obj_set_style_bg_opa(row, 90, LV_STATE_FOCUSED); lv_obj_set_style_bg_opa(row, 130, LV_STATE_PRESSED);
        text(row, name, &pda_font_bold, 38, 7, detail.empty() ? 256 : 158, 0xFFFFFF);
        if (!detail.empty()) lv_obj_set_style_text_align(text(row, detail, &pda_font_small, 200, 9, 96, 0xD5DCF5), LV_TEXT_ALIGN_RIGHT, 0);
        auto *image = lv_img_create(row); lv_img_set_src(image, pda_icons_24[unsigned(icon)]); lv_obj_set_pos(image, 6, 4);
        addHomeItem(kind, row, app, id); y += 36;
    };
    const bool looksLikeMath = search_.find_first_of("0123456789") != std::string::npos && search_.find_first_of("+-*/(") != std::string::npos;
    if (looksLikeMath) {
        const Value value = Evaluator().expression(search_);
        if (value.kind == ValueKind::Number) add(HomeItem::Calculate, "= " + value.display(), "Calculadora", AppId::Calculator, nullptr, 0);
    }
    for (int pass = 0; pass < 2; ++pass) for (size_t i = 0; i < appCount; ++i) {
        const auto found = lowerAscii(apps[i].name).find(query);
        if (found != std::string::npos && (found == 0) == (pass == 0)) add(HomeItem::App, apps[i].name, "", apps[i].id, &apps[i], 0);
    }
    auto matches = [&](const std::string &value) { return lowerAscii(value).find(query) != std::string::npos; };
    unsigned shown = 0;
    for (const auto &x : s.contacts) if (shown < 5 && (matches(x.name) || matches(x.phone) || matches(x.email))) { ++shown; add(HomeItem::Contact, x.name, x.phone, AppId::Contacts, nullptr, x.id); }
    shown = 0;
    for (const auto &x : s.appointments) if (shown < 5 && (matches(x.title) || matches(x.detail))) {
        ++shown; add(HomeItem::Event, x.title, ui::when(x.start, system_->utc(), system_->clockValid(), s.preferences.timezoneMinutes), AppId::Agenda, nullptr, x.id);
    }
    shown = 0;
    for (const auto &x : s.notes) if (shown < 5 && (matches(x.title) || matches(x.text))) { ++shown; add(HomeItem::Note, x.title.empty() ? "Sem título" : x.title, "", AppId::Notes, nullptr, x.id); }
    add(HomeItem::NewNote, "Anotar: " + search_, "", AppId::Notes, nullptr, 0);
#ifdef PDA_CHAT
    add(HomeItem::Ask, "Perguntar: " + search_, "", AppId::Chat, nullptr, 0);
#endif
    lv_obj_update_layout(body_); homeSelected_ = 0; selectHome(0);
}
void Shell::selectHome(size_t index) {
    if (homeItems_.empty()) return;
    homeSelected_ = std::min(index, homeItems_.size() - 1);
    lv_group_focus_obj(homeItems_[homeSelected_].object);
    if (!search_.empty()) lv_obj_scroll_to_view(homeItems_[homeSelected_].object, LV_ANIM_OFF);
}
void Shell::homeItemClicked(lv_event_t *event) {
    auto *self = static_cast<Shell *>(lv_event_get_user_data(event));
    for (size_t i = 0; i < self->homeItems_.size(); ++i)
        if (self->homeItems_[i].object == lv_event_get_target(event)) { self->homeSelected_ = i; self->pendingItem_ = int(i); }
}
void Shell::openHomeItem(size_t index) {
    if (index >= homeItems_.size()) return;
    const HomeItem item = homeItems_[index]; const std::string typed = search_;
    auto open = [&](AppId id) { for (size_t i = 0; i < appCount; ++i) if (apps[i].id == id) { showApp(apps[i]); return; } };
    search_.clear();
    switch (item.kind) {
    case HomeItem::App: homeSelected_ = onHome(*item.app) ? size_t(std::count_if(apps, item.app, onHome)) : 0; showApp(*item.app); break;
    case HomeItem::Info: open(homeTarget_); if (homeTargetId_) workspace_->openDocument(homeTargetId_); break;
    case HomeItem::Note: open(AppId::Notes); workspace_->openDocument(item.id); break;
    case HomeItem::Contact: open(AppId::Contacts); workspace_->openDocument(item.id); break;
    case HomeItem::Event: open(AppId::Agenda); workspace_->openDocument(item.id); break;
    case HomeItem::Calculate:
        system_->state.calculator = typed; system_->state.session.app = -1; system_->changed(true); open(AppId::Calculator); break;
    case HomeItem::NewNote: open(AppId::Notes); workspace_->quickNote(typed); break;
    case HomeItem::Ask:
#ifdef PDA_CHAT
        chatDraft_ = typed; open(AppId::Chat); chatSendPending_ = true;
#endif
        break;
    }
    if (item.kind != HomeItem::App) homeSelected_ = 0;
}
void Shell::handleHome(const InputEvent &input) {
    InputEvent event = input;
    if (event.action == Action::ToggleNavigation) { keyNavigation_ = !keyNavigation_; if (!search_.empty()) ui::setText(title_, keyNavigation_ ? "Buscar (WASD move)" : "Buscar"); return; }
    if (keyNavigation_) wasdMovement(event);
    switch (event.action) {
    case Action::Move: {
        int dx, dy; ui::direction(event, dx, dy);
        std::vector<lv_obj_t *> objects; for (const auto &item : homeItems_) objects.push_back(item.object);
        auto *next = homeSelected_ < objects.size() ? ui::neighbor(objects, objects[homeSelected_], dx, dy) : nullptr;
        if (next) selectHome(size_t(std::find(objects.begin(), objects.end(), next) - objects.begin()));
        break;
    }
    case Action::Next: selectHome((homeSelected_ + 1) % std::max<size_t>(1, homeItems_.size())); break;
    case Action::Activate: pendingItem_ = int(homeSelected_); break;
    case Action::Home: if (!search_.empty()) { search_.clear(); homeSelected_ = 0; buildHome(); } break;
    case Action::Backspace: if (!search_.empty()) { search_.pop_back(); homeSelected_ = 0; buildHome(); } break;
    case Action::Text:
        if (event.character >= 32 && event.character < 127 && search_.size() < searchLimit && !(search_.empty() && event.character == ' ')) {
            search_ += char(event.character); buildHome();
        }
        break;
    default: break;
    }
}
}
