#include "pda/shell.h"
#include "pda/ui_style.h"
#include "pda/ui_common.h"
#include "pda/expression.h"
#include <algorithm>
#include <cstring>
#include <stdio.h>

namespace pda {
namespace {
constexpr int homeTopY = 24, searchLimit = 80; constexpr size_t favoriteLimit = 4;
// Diagnostics opens from the settings and the search.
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
    lv_obj_set_style_bg_color(bar, lv_color_hex(style::dark ? style::blend(style::accent(), 0x10151F, 34) : style::accent()), 0);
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
    leavePhone(); leaveSms(); leaveWeather(); homeApps_ = false;
    if (remote_.enable) remote_.enable(false);
    remoteStatus_ = nullptr;
    remotePanel_ = nullptr; remoteMask_ = 0; remoteRebuild_ = false;
    if (workspace_) workspace_->leave();
    current_ = nullptr; diagnostic_ = nullptr; keyNavigation_ = false; search_.clear();
    style::accent() = style::selected; applyTheme();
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
void Shell::clearHome() {
    homeItems_.clear(); homeClock_ = homeTitle_ = homeWhen_ = homeBadge_ = homeNotices_ = homeWeather_ = homeSky_ = homeSkyText_ = nullptr;
    homeFace_ = homeName_ = homeText_ = homeTime_ = nullptr;
}
std::string Shell::look() const {
    std::string out = std::to_string(int(style::theme()));
    for (const auto id : favorites_) out += " " + std::to_string(int(id));
    return out;
}
void Shell::setLook(const std::string &saved) {
    lookLoaded_ = true; favorites_.clear(); const char *at = saved.c_str(); char *end = nullptr; bool first = true;
    for (long value = strtol(at, &end, 10); end != at; value = strtol(at, &end, 10)) {
        at = end;
        if (first) { first = false; style::setTheme(value == 1 ? style::Theme::Light : value == 2 ? style::Theme::Dark : style::Theme::Auto); continue; }
        for (size_t i = 0; i < appCount; ++i)
            if (long(apps[i].id) == value && favorites_.size() < favoriteLimit && std::find(favorites_.begin(), favorites_.end(), apps[i].id) == favorites_.end()) favorites_.push_back(apps[i].id);
    }
    if (!first) return;
    style::setTheme(style::Theme::Auto);
#ifdef PDA_CHAT
    favorites_ = {AppId::Notes, AppId::Clock, AppId::Contacts, AppId::Chat};
#else
    favorites_ = {AppId::Notes, AppId::Clock, AppId::Contacts, AppId::Map};
#endif
}
// Icon with its name, on the home and on the list of every app.
lv_obj_t *Shell::homeTile(const AppInfo &app, int x, int y, int height) {
    auto *tile = lv_btn_create(body_); lv_obj_remove_style_all(tile); lv_obj_set_pos(tile, x, y); lv_obj_set_size(tile, 62, height);
    lv_obj_set_style_radius(tile, 11, 0); lv_obj_set_style_bg_color(tile, lv_color_white(), 0); lv_obj_set_style_bg_opa(tile, 36, LV_STATE_FOCUSED);
    lv_obj_set_style_bg_opa(tile, 110, LV_STATE_PRESSED); style::focusFrame(tile, 0xFFFFFF);
    auto *name = lv_label_create(tile); lv_label_set_text(name, app.name);
    lv_obj_set_style_text_font(name, &pda_font_small, 0); lv_obj_set_style_text_color(name, lv_color_white(), 0); lv_obj_align(name, LV_ALIGN_BOTTOM_MID, 0, height > 56 ? -4 : -3);
    auto *icon = lv_img_create(tile); lv_img_set_src(icon, pda_icons_36[unsigned(app.id)]); lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, height > 56 ? 5 : 1);
    return tile;
}
// Today: the hour, the weather, what comes next, the last message and the favorite apps.
void Shell::buildHome() {
    lv_group_remove_all_objs(focus_); lv_obj_clean(body_); lv_obj_scroll_to_y(body_, 0, LV_ANIM_OFF); clearHome();
    if (!search_.empty()) { buildResults(); return; }
    if (homeApps_) { buildApps(); return; }
    lv_obj_clear_flag(body_, LV_OBJ_FLAG_SCROLLABLE);
    homeClock_ = lv_label_create(body_); lv_obj_set_pos(homeClock_, 9, 0); lv_obj_set_width(homeClock_, 124);
    lv_label_set_long_mode(homeClock_, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_font(homeClock_, &pda_font_clock, 0); lv_obj_set_style_text_color(homeClock_, lv_color_white(), 0);
    lv_label_set_text(homeClock_, "");
    auto card = [&](int x, int y, int width, int height) {
        auto *object = lv_btn_create(body_); lv_obj_remove_style_all(object); lv_obj_set_pos(object, x, y); lv_obj_set_size(object, width, height);
        lv_obj_set_style_radius(object, 11, 0); lv_obj_set_style_bg_color(object, lv_color_white(), 0); lv_obj_set_style_bg_opa(object, 32, 0);
        lv_obj_set_style_bg_opa(object, 58, LV_STATE_FOCUSED); lv_obj_set_style_bg_opa(object, 120, LV_STATE_PRESSED); style::focusFrame(object, 0xFFFFFF); return object;
    };
    auto *sky = card(138, 2, 176, 43), *info = card(6, 50, 308, 46), *talk = card(6, 101, 308, 46);
    homeSky_ = lv_img_create(sky); lv_img_set_src(homeSky_, pda_weather_24[unsigned(WeatherIcon::PartlyDay)]); lv_obj_set_pos(homeSky_, 9, 9);
    homeWeather_ = text(sky, "Clima", &pda_font_title, 40, 9, 54, 0xFFFFFF); homeSkyText_ = text(sky, "", &pda_font_small, 84, 6, 86, 0xD5DCF5); lv_obj_set_height(homeSkyText_, 32); lv_label_set_long_mode(homeSkyText_, LV_LABEL_LONG_WRAP);
    auto *agenda = lv_img_create(info); lv_img_set_src(agenda, pda_icons_24[unsigned(AppId::Agenda)]); lv_obj_set_pos(agenda, 11, 11);
    homeTitle_ = text(info, "", &pda_font_bold, 46, 4, 250, 0xFFFFFF); homeWhen_ = text(info, "", &pda_font, 46, 23, 178, 0xD5DCF5);
    homeBadge_ = text(info, "", &pda_font_small, 226, 25, 72, 0xD5DCF5); lv_obj_set_style_text_align(homeBadge_, LV_TEXT_ALIGN_RIGHT, 0);
    homeFace_ = ui::badge(talk, "", style::appColor(AppId::Sms), 9, 9, 28);
    homeName_ = text(talk, "", &pda_font_bold, 46, 4, 196, 0xFFFFFF); homeText_ = text(talk, "", &pda_font, 46, 23, 226, 0xD5DCF5);
    homeTime_ = text(talk, "", &pda_font_small, 246, 6, 52, 0xD5DCF5); lv_obj_set_style_text_align(homeTime_, LV_TEXT_ALIGN_RIGHT, 0);
    homeNotices_ = lv_label_create(talk); lv_obj_set_size(homeNotices_, 22, 16); lv_obj_set_pos(homeNotices_, 276, 24); lv_obj_set_style_radius(homeNotices_, 8, 0);
    lv_obj_set_style_bg_opa(homeNotices_, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(homeNotices_, lv_color_hex(style::danger), 0); lv_obj_set_style_text_font(homeNotices_, &pda_font_small, 0);
    lv_obj_set_style_text_color(homeNotices_, lv_color_white(), 0); lv_obj_set_style_text_align(homeNotices_, LV_TEXT_ALIGN_CENTER, 0); lv_obj_add_flag(homeNotices_, LV_OBJ_FLAG_HIDDEN);
    addHomeItem(HomeItem::Info, info, nullptr, 0); addHomeItem(HomeItem::Talk, talk, nullptr, 0);
    int place = 0;
    for (const auto id : favorites_) for (size_t i = 0; i < appCount; ++i) if (apps[i].id == id) addHomeItem(HomeItem::App, homeTile(apps[i], 1 + place++ * 64, 152, 62), &apps[i], 0);
    AppInfo every = {AppId::Settings, "Todos", "", nullptr}; auto *all = homeTile(every, 1 + place * 64, 152, 62); lv_obj_del(lv_obj_get_child(all, 1));
    auto *dots = lv_obj_create(all); lv_obj_remove_style_all(dots); lv_obj_set_size(dots, 36, 36); lv_obj_align(dots, LV_ALIGN_TOP_MID, 0, 5); lv_obj_set_style_radius(dots, 9, 0);
    lv_obj_set_style_bg_opa(dots, 60, 0); lv_obj_set_style_bg_color(dots, lv_color_white(), 0); lv_obj_clear_flag(dots, LV_OBJ_FLAG_CLICKABLE);
    for (int i = 0; i < 9; ++i) {
        auto *dot = lv_obj_create(dots); lv_obj_remove_style_all(dot); lv_obj_set_size(dot, 5, 5); lv_obj_set_pos(dot, 7 + i % 3 * 9, 7 + i / 3 * 9); lv_obj_set_style_radius(dot, 2, 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(dot, lv_color_white(), 0); lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
    }
    addHomeItem(HomeItem::AllApps, all, nullptr, 0);
    for (size_t i = 0; i < appCount; ++i) if (apps[i].id == AppId::Weather) addHomeItem(HomeItem::App, sky, &apps[i], 0);
    lv_obj_update_layout(body_);
    if (homeSelected_ >= homeItems_.size()) homeSelected_ = 0;
    homeMinute_ = -1; selectHome(homeSelected_); refreshHome();
}
// Every app; the space bar, or a long touch, puts one among the favorites.
void Shell::buildApps() {
    lv_obj_clear_flag(body_, LV_OBJ_FLAG_SCROLLABLE); ui::setText(title_, "Todos os apps"); lv_obj_add_flag(homePhone_, LV_OBJ_FLAG_HIDDEN); int place = 0;
    for (size_t i = 0; i < appCount; ++i) {
        if (!onHome(apps[i])) continue;
        auto *tile = homeTile(apps[i], 1 + place % 5 * 64, place / 5 * 54, 53); ++place;
        if (std::find(favorites_.begin(), favorites_.end(), apps[i].id) != favorites_.end()) {
            auto *mark = lv_obj_create(tile); lv_obj_remove_style_all(mark); lv_obj_set_size(mark, 13, 13); lv_obj_align(mark, LV_ALIGN_TOP_MID, 17, 1); lv_obj_set_style_radius(mark, 7, 0); lv_obj_clear_flag(mark, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_style_bg_opa(mark, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(mark, lv_color_hex(0xFFC93C), 0); lv_obj_set_style_border_width(mark, 2, 0); lv_obj_set_style_border_color(mark, lv_color_hex(style::homeTop), 0);
        }
        addHomeItem(HomeItem::App, tile, &apps[i], 0);
        lv_obj_add_event_cb(tile, homeItemClicked, LV_EVENT_LONG_PRESSED, this); lv_obj_add_event_cb(tile, homeItemClicked, LV_EVENT_PRESSED, this);
    }
    auto *hint = text(body_, "Espaço: põe ou tira do início\nAté 4 favoritos (bolinha amarela)", &pda_font_small, 72 + (place % 5 - 1) * 64, 172, 240, 0xD5DCF5); lv_obj_set_height(hint, 32); lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
    lv_obj_update_layout(body_); if (homeSelected_ >= homeItems_.size()) homeSelected_ = 0;
    selectHome(homeSelected_);
}
void Shell::toggleFavorite(size_t index) {
    if (!homeApps_ || !search_.empty() || index >= homeItems_.size() || !homeItems_[index].app) return;
    const AppId id = homeItems_[index].app->id; const auto found = std::find(favorites_.begin(), favorites_.end(), id);
    if (found != favorites_.end()) favorites_.erase(found);
    else { if (favorites_.size() >= favoriteLimit) favorites_.erase(favorites_.begin()); favorites_.push_back(id); } // The oldest gives its place.
    lookChanged_ = true; homeSelected_ = index; buildHome();
}
void Shell::refreshTalk() {
    std::string name = "Conectar o celular", detail = "Mensagens, música e dados iguais", time, face = LV_SYMBOL_CALL; uint32_t color = style::appColor(AppId::Sms); homeTalk_.clear();
    unsigned unread = 0; const auto all = talks(); const Talk *shown = nullptr; // The newest one not read yet, or the newest.
    for (const auto &x : all) if (x.unread) { ++unread; if (!shown) shown = &x; }
    if (!shown && !all.empty()) shown = &all[0];
    if (shown) { name = shown->name; detail = shown->text.empty() ? shown->app : shown->text; time = phoneMoment(shown->at); face = ui::initial(shown->name); color = shown->color; homeTalk_ = shown->key; }
    else if (companion_ && phoneState() != PhoneState::Off) { name = "Nenhuma mensagem"; detail = companion_->online() ? "Celular conectado" : "O celular não está por perto"; face = LV_SYMBOL_ENVELOPE; }
    ui::setText(homeName_, name); ui::setText(homeText_, detail); ui::setText(homeTime_, time); ui::setText(homeFace_, face); lv_obj_set_style_bg_color(homeFace_, lv_color_hex(color), 0);
    lv_obj_set_width(homeName_, time.empty() ? 250 : 196); lv_obj_set_width(homeText_, unread ? 226 : 252);
    lv_obj_set_style_text_font(homeName_, shown && !shown->unread ? &pda_font : &pda_font_bold, 0);
    if (unread) { ui::setText(homeNotices_, unread > 9 ? "9+" : std::to_string(unread)); lv_obj_clear_flag(homeNotices_, LV_OBJ_FLAG_HIDDEN); }
    else lv_obj_add_flag(homeNotices_, LV_OBJ_FLAG_HIDDEN);
}
void Shell::refreshHome() {
    if (current_ || !homeClock_) return;
    auto &s = system_->state;
    const bool valid = system_->clockValid(); const int offset = s.preferences.timezoneMinutes;
    const int64_t now = system_->utc(); const auto today = fromUtc(now, offset);
    char clock[8] = "--:--"; if (valid) snprintf(clock, sizeof(clock), "%02d:%02d", today.hour, today.minute);
    ui::setText(homeClock_, clock);
    const bool online = companion_ && companion_->online();
    const uint32_t revision = (companion_ ? companion_->revision() : 0) * 8 + uint32_t(phoneState());
    if (homeMinute_ != today.minute || homeRevision_ != revision) { homeMinute_ = today.minute; homeRevision_ = revision; refreshTalk(); }
    std::string heading, detail, weather, range;
    Forecast::Now sky; int code = 0;
    if (valid && companion_ && companion_->forecast().now(now, sky)) {
        weather = std::to_string(sky.temp) + "°"; code = sky.code; const auto *day = companion_->forecast().day(dateKey(today), offset);
        if (day) range = std::to_string(day->high) + "° / " + std::to_string(day->low) + "°";
    } else if (online && companion_->weather().valid) { const auto &w = companion_->weather(); weather = std::to_string(w.temp) + "°"; code = w.code; range = std::to_string(w.high) + "° / " + std::to_string(w.low) + "°"; }
    ui::setText(title_, valid ? ui::longDate(today) : "Início"); ui::setText(homeWeather_, weather.empty() ? "Clima" : weather);
    ui::setText(homeSkyText_, weather.empty() ? "" : range.empty() ? weatherText(code) : range + "\n" + ui::firstLine(weatherText(code), 14));
    const auto *picture = pda_weather_24[unsigned(weather.empty() ? WeatherIcon::PartlyDay : weatherIcon(code, valid && companion_->forecast().night(now, offset)))];
    if (lv_img_get_src(homeSky_) != picture) lv_img_set_src(homeSky_, picture);
    if (online) lv_obj_clear_flag(homePhone_, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(homePhone_, LV_OBJ_FLAG_HIDDEN);
    const Appointment *next = nullptr; unsigned count = 0;
    if (valid) for (const auto &event : s.appointments) {
        if (dateKey(fromUtc(event.start, offset)) == dateKey(today) && std::max(event.start, event.end) >= now) ++count;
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
    else if (next) {
        heading = next->title.empty() ? "Sem título" : next->title; homeTargetId_ = next->id; const int64_t left = next->start - now;
        const auto start = fromUtc(next->start, offset); char hour[8]; snprintf(hour, sizeof(hour), "%02d:%02d", start.hour, start.minute);
        const bool near = left < 6 * 3600 && dateKey(start) == dateKey(today);
        detail = left <= 0 ? "Agora" : near ? hour + std::string("  •  ") + ui::timeLeft(left) : ui::when(next->start, now, valid, offset);
    } else { heading = "Agenda livre"; detail = "Digite para buscar"; }
    ui::setText(homeTitle_, heading); ui::setText(homeWhen_, detail);
    ui::setText(homeBadge_, count > 1 && homeTargetId_ ? std::to_string(count) + " hoje" : "");
}
// Universal search: apps first, then personal data, then what can be done with the text.
void Shell::buildResults() {
    lv_obj_add_flag(body_, LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_scrollbar_mode(body_, LV_SCROLLBAR_MODE_AUTO);
    auto &s = system_->state; const std::string query = lowerAscii(search_);
    ui::setText(title_, keyNavigation_ ? "Buscar (WASD move)" : "Buscar");
    auto *box = lv_obj_create(body_); lv_obj_remove_style_all(box);
    lv_obj_set_pos(box, 8, 2); lv_obj_set_size(box, 304, 30); lv_obj_set_style_radius(box, 15, 0);
    lv_obj_set_style_bg_color(box, lv_color_white(), 0); lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    auto *typed = text(box, search_ + "|", &pda_font, 14, 6, 276, style::boardInk);
    if (search_.size() > 36) { lv_label_set_long_mode(typed, LV_LABEL_LONG_CLIP); ui::setText(typed, "…" + search_.substr(search_.size() - 34) + "|"); }
    int y = 38;
    auto add = [&](HomeItem::Kind kind, const std::string &name, const std::string &detail, AppId icon, const AppInfo *app, uint32_t id) {
        auto *row = lv_btn_create(body_); lv_obj_remove_style_all(row);
        lv_obj_set_pos(row, 8, y); lv_obj_set_size(row, 304, 33); lv_obj_set_style_radius(row, 9, 0);
        lv_obj_set_style_bg_color(row, lv_color_white(), 0); lv_obj_set_style_bg_opa(row, 24, 0);
        style::focusFrame(row, 0xFFFFFF); lv_obj_set_style_bg_opa(row, 130, LV_STATE_PRESSED);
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
    if (query.size() > 1) for (size_t i = 0; i < appCount; ++i) if (apps[i].alias && lowerAscii(apps[i].name).find(query) == std::string::npos && (" " + std::string(apps[i].alias)).find(" " + query) != std::string::npos)
        add(HomeItem::App, apps[i].name, "", apps[i].id, &apps[i], 0);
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
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) { self->homeHeld_ = false; return; }
    if (code == LV_EVENT_CLICKED && self->homeHeld_) { self->homeHeld_ = false; return; } // The end of the long touch.
    for (size_t i = 0; i < self->homeItems_.size(); ++i)
        if (self->homeItems_[i].object == lv_event_get_target(event) && code == LV_EVENT_LONG_PRESSED) { self->homeHeld_ = true; self->pendingFavorite_ = int(i); }
        else if (self->homeItems_[i].object == lv_event_get_target(event)) { self->homeSelected_ = i; self->pendingItem_ = int(i); }
}
void Shell::openHomeItem(size_t index) {
    if (index >= homeItems_.size()) return;
    const HomeItem item = homeItems_[index]; const std::string typed = search_;
    auto open = [&](AppId id) { for (size_t i = 0; i < appCount; ++i) if (apps[i].id == id) { showApp(apps[i]); return; } };
    search_.clear();
    switch (item.kind) {
    case HomeItem::App: if (homeApps_ || !typed.empty()) homeSelected_ = 0; showApp(*item.app); return;
    case HomeItem::AllApps: homeApps_ = true; homeSelected_ = 0; buildHome(); return;
    case HomeItem::Talk: if (homeTalk_.empty() && phoneState() == PhoneState::Off) openPhoneApp(); else openTalk(std::string(homeTalk_)); return;
    case HomeItem::Info: open(homeTarget_); if (homeTargetId_) workspace_->openDocument(homeTargetId_); return;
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
    homeSelected_ = 0;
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
    case Action::Home: case Action::Backspace:
        if (search_.empty()) { if (homeApps_) { homeApps_ = false; homeSelected_ = 0; buildHome(); } break; }
        if (event.action == Action::Home) search_.clear(); else search_.pop_back();
        homeSelected_ = 0; buildHome(); break;
    case Action::Text:
        // The space bar opens every app, and there it chooses the favorites.
        if (event.character == ' ' && search_.empty()) { if (homeApps_) toggleFavorite(homeSelected_); else { homeApps_ = true; homeSelected_ = 0; buildHome(); } break; }
        if (event.character >= 32 && event.character < 127 && search_.size() < searchLimit && !(search_.empty() && event.character == ' ')) {
            search_ += char(event.character); buildHome();
        }
        break;
    default: break;
    }
}
}
