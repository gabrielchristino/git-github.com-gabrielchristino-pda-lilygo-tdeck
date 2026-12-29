// Weather app: now, the next hours and the next days, over a sky of that moment.
#include "pda/shell.h"
#include "pda/ui_style.h"
#include "pda/ui_common.h"
#include <algorithm>
#include <stdio.h>
namespace pda {
namespace {
constexpr uint32_t rainColor = 0xB5E0FF, softColor = 0xE3ECFA;
constexpr int hourWidth = 44, dayHeight = 28, width = 308;
lv_obj_t *text(lv_obj_t *parent, const std::string &value, const lv_font_t *font, int x, int y, int w, uint32_t color = 0xFFFFFF, lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
    auto *label = lv_label_create(parent); lv_obj_set_pos(label, x, y); lv_obj_set_size(label, w, font->line_height); lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(label, font, 0); lv_obj_set_style_text_color(label, lv_color_hex(color), 0); lv_obj_set_style_text_align(label, align, 0);
    lv_label_set_text(label, value.c_str()); return label;
}
lv_obj_t *card(lv_obj_t *parent, int y, int height) {
    auto *object = lv_obj_create(parent); lv_obj_remove_style_all(object); lv_obj_set_pos(object, 0, y); lv_obj_set_size(object, width, height);
    lv_obj_set_style_radius(object, 10, 0); lv_obj_set_style_bg_color(object, lv_color_black(), 0); lv_obj_set_style_bg_opa(object, 56, 0);
    lv_obj_clear_flag(object, LV_OBJ_FLAG_SCROLLABLE); return object;
}
void picture(lv_obj_t *parent, const lv_img_dsc_t *image, int x, int y) { auto *object = lv_img_create(parent); lv_img_set_src(object, image); lv_obj_set_pos(object, x, y); }
std::string grade(int value) { return std::to_string(value) + "°"; }
std::string chance(int value) { return value >= 5 ? std::to_string(value) + "%" : ""; } // Little chance: no clutter.
std::string hourText(int64_t at, int offset) { const auto t = fromUtc(at, offset); char out[8]; snprintf(out, sizeof(out), "%02d:%02d", t.hour, t.minute); return out; }
}
void Shell::enterWeather() { weatherKey_ = 0; lv_obj_scroll_to_y(body_, 0, LV_ANIM_OFF); buildWeather(); }
void Shell::leaveWeather() {
    if (!weatherOpen()) return;
    weatherHours_ = nullptr; lv_obj_set_style_bg_opa(body_, LV_OPA_TRANSP, 0);
}
// Changes with the hour: the past ones leave the screen.
uint32_t Shell::weatherMoment() const { return uint32_t(system_->utc() / 900) + (system_->clockValid() ? 1 : 0); }
void Shell::buildWeather() {
    const int down = lv_obj_get_scroll_y(body_), aside = weatherHours_ ? lv_obj_get_scroll_x(weatherHours_) : 0;
    phoneRevision_ = companion_ ? companion_->revision() : 0; phoneBuilt_ = system_->now(); weatherKey_ = weatherMoment();
    lv_group_remove_all_objs(focus_); lv_obj_clean(body_); weatherHours_ = nullptr;
    lv_obj_add_flag(body_, LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_scrollbar_mode(body_, LV_SCROLLBAR_MODE_AUTO);
    const int offset = system_->state.preferences.timezoneMinutes; const bool online = companion_ && companion_->online();
    static const Forecast none; const Forecast &f = companion_ ? companion_->forecast() : none;
    // Without a clock the forecast is as good as when it was read.
    const int64_t utc = system_->clockValid() ? system_->utc() : f.at; const auto today = fromUtc(utc, offset);
    Forecast::Now now; const bool known = f.now(utc, now); const auto *day = f.valid ? f.day(dateKey(today), offset) : nullptr;
    if (!known && day) now.code = day->code;
    const bool night = f.valid && f.night(utc, offset); const auto icon = weatherIcon(now.code, night);
    const bool grey = icon == WeatherIcon::Cloud || icon == WeatherIcon::Rain || icon == WeatherIcon::Snow || icon == WeatherIcon::Fog;
    const bool storm = icon == WeatherIcon::Storm;
    lv_obj_set_style_bg_color(body_, lv_color_hex(night ? 0x111A38 : storm ? 0x2A3350 : grey && f.valid ? 0x3A4D69 : 0x1F62A8), 0);
    lv_obj_set_style_bg_grad_color(body_, lv_color_hex(night ? 0x3A3470 : storm ? 0x4A5578 : grey && f.valid ? 0x5A7090 : 0x3A86CC), 0);
    lv_obj_set_style_bg_grad_dir(body_, LV_GRAD_DIR_VER, 0); lv_obj_set_style_bg_opa(body_, LV_OPA_COVER, 0);
    std::string foot = !f.valid ? "" : "Atualizado " + ui::when(f.at, utc, true, offset);
    if (companion_ && companion_->weatherAsked()) foot = "Atualizando pelo celular…";
    else if (!online) foot += std::string(foot.empty() ? "" : "  •  ") + "Celular desconectado";
    else foot += std::string(foot.empty() ? "" : "  •  ") + "R: atualizar";
    ui::setText(footer_, foot);
    const bool anyDay = f.valid && dateKey(fromUtc(f.days.back().noon, offset)) >= dateKey(today);
    if (!known && !anyDay) {
        picture(body_, pda_weather_60[unsigned(WeatherIcon::PartlyDay)], 124, 22);
        auto *label = lv_label_create(body_); lv_obj_set_pos(label, 14, 92); lv_obj_set_width(label, 280); lv_obj_set_style_text_font(label, &pda_font, 0);
        lv_obj_set_style_text_color(label, lv_color_white(), 0); lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_text(label, !online ? "A previsão chega pelo celular.\nAbra o app Celular para conectar." :
            companion_->weatherBlocked() ? "O celular precisa saber onde você está. No app dele, abra o Tempus e toque em Clima." : "Buscando a previsão no celular…");
        return;
    }
    // Now.
    picture(body_, pda_weather_60[unsigned(icon)], 2, 6);
    const std::string number = known ? std::to_string(now.temp) : "--"; const int digits = lv_txt_get_width(number.c_str(), number.size(), &pda_font_clock, 0, LV_TEXT_FLAG_NONE);
    auto *big = text(body_, number, &pda_font_clock, 70, 6, digits + 4); lv_label_set_long_mode(big, LV_LABEL_LONG_CLIP);
    if (known) text(body_, "°", &pda_font_title, 72 + digits, 4, 14);
    const int side = 154; std::string line = known ? weatherText(now.code) : "Sem leitura recente";
    text(body_, line, &pda_font_bold, side, 2, width - side);
    if (day) text(body_, "Máx " + grade(day->high) + "   Mín " + grade(day->low), &pda_font, side, 21, width - side);
    line.clear();
    if (known && now.measured) line = "Sensação " + grade(f.feels);
    const int rain = f.rainAhead(utc, offset); if (rain >= 0) line += (line.empty() ? "" : "  •  ") + std::string("Chuva ") + std::to_string(rain) + "%";
    text(body_, line, &pda_font_small, side, 41, width - side, softColor);
    text(body_, f.place, &pda_font_small, side, 56, width - side, softColor);
    int y = 76;
    // Hours: from the current one, moved by the ball to the sides.
    std::vector<Forecast::Hour> hours; for (const auto &h : f.hours) if (h.at + 3600 > utc) hours.push_back(h);
    if (!hours.empty()) {
        weatherHours_ = card(body_, y, 80); lv_obj_add_flag(weatherHours_, LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_scroll_dir(weatherHours_, LV_DIR_HOR); lv_obj_set_scrollbar_mode(weatherHours_, LV_SCROLLBAR_MODE_OFF);
        for (size_t i = 0; i < hours.size(); ++i) {
            const auto &h = hours[i]; const int x = int(i) * hourWidth; const auto at = fromUtc(h.at, offset); const bool first = h.at <= utc;
            text(weatherHours_, first ? "Agora" : std::to_string(at.hour) + "h", &pda_font_small, x, 4, hourWidth, softColor, LV_TEXT_ALIGN_CENTER);
            picture(weatherHours_, pda_weather_24[unsigned(weatherIcon(h.code, f.night(h.at, offset)))], x + 10, 20);
            text(weatherHours_, grade(first && known ? now.temp : h.temp), &pda_font_bold, x + 2, 45, hourWidth, 0xFFFFFF, LV_TEXT_ALIGN_CENTER);
            const auto wet = chance(h.rain); if (!wet.empty()) text(weatherHours_, wet, &pda_font_small, x, 62, hourWidth, rainColor, LV_TEXT_ALIGN_CENTER);
        }
        y += 86;
    }
    // Days, with the range of each one against the whole period.
    std::vector<const Forecast::Day *> days; int low = 99, high = -99;
    for (const auto &d : f.days) if (dateKey(fromUtc(d.noon, offset)) >= dateKey(today)) { days.push_back(&d); low = std::min(low, d.low); high = std::max(high, d.high); }
    const auto tomorrow = dateKey(addDays(today, 1)); const int span = std::max(1, high - low);
    if (!days.empty()) {
        auto *list = card(body_, y, int(days.size()) * dayHeight + 6);
        for (size_t i = 0; i < days.size(); ++i) {
            const auto &d = *days[i]; const auto date = fromUtc(d.noon, offset); const auto key = dateKey(date); const int top = 3 + int(i) * dayHeight;
            std::string name = ui::weekDayName(weekDay(date)); name[0] = char(name[0] - 32); // They start with plain letters.
            text(list, key == dateKey(today) ? "Hoje" : key == tomorrow ? "Amanhã" : name, &pda_font_bold, 10, top + 5, 66);
            picture(list, pda_weather_24[unsigned(weatherIcon(d.code, false))], 82, top + 2);
            const auto wet = chance(d.rain); if (!wet.empty()) text(list, wet, &pda_font_small, 108, top + 7, 34, rainColor, LV_TEXT_ALIGN_CENTER);
            text(list, grade(d.low), &pda_font, 140, top + 5, 34, softColor, LV_TEXT_ALIGN_RIGHT);
            auto *track = lv_obj_create(list); lv_obj_remove_style_all(track); lv_obj_set_pos(track, 182, top + 12); lv_obj_set_size(track, 78, 5);
            lv_obj_set_style_radius(track, 3, 0); lv_obj_set_style_bg_color(track, lv_color_white(), 0); lv_obj_set_style_bg_opa(track, 50, 0);
            const int from = (d.low - low) * 78 / span, to = std::max(from + 6, (d.high - low) * 78 / span);
            auto *bar = lv_obj_create(track); lv_obj_remove_style_all(bar); lv_obj_set_pos(bar, std::min(from, 72), 0); lv_obj_set_size(bar, std::min(to, 78) - std::min(from, 72), 5);
            lv_obj_set_style_radius(bar, 3, 0); lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(bar, lv_color_hex(0xFFC93C), 0);
            text(list, grade(d.high), &pda_font_bold, 264, top + 5, 38);
        }
        y += int(days.size()) * dayHeight + 12;
    }
    // Details of today.
    std::vector<std::pair<std::string, std::string>> facts;
    if (known && now.measured) { facts.push_back({"Umidade", std::to_string(f.humidity) + "%"}); facts.push_back({"Vento", std::to_string(f.wind) + " km/h " + windName(f.direction)}); }
    if (day && day->sunrise && day->sunset) { facts.push_back({"Nascer do sol", hourText(day->sunrise, offset)}); facts.push_back({"Pôr do sol", hourText(day->sunset, offset)}); }
    if (day && day->uv) facts.push_back({"UV máximo", std::to_string(day->uv) + (day->uv >= 8 ? ", muito alto" : day->uv >= 6 ? ", alto" : day->uv >= 3 ? ", moderado" : ", baixo")});
    if (!facts.empty()) {
        auto *box = card(body_, y, int(facts.size() + 1) / 2 * 38 + 6);
        for (size_t i = 0; i < facts.size(); ++i) {
            const int x = 10 + int(i % 2) * 150, top = 4 + int(i / 2) * 38;
            text(box, facts[i].first, &pda_font_small, x, top, 140, softColor); text(box, facts[i].second, &pda_font_bold, x, top + 15, 140);
        }
    }
    lv_obj_update_layout(body_); lv_obj_scroll_to_y(body_, 0, LV_ANIM_OFF); lv_obj_scroll_by_bounded(body_, 0, -down, LV_ANIM_OFF);
    if (weatherHours_) lv_obj_scroll_by_bounded(weatherHours_, -aside, 0, LV_ANIM_OFF);
}
void Shell::handleWeather(const InputEvent &event) {
    if (event.action == Action::Backspace) { pendingHome_ = true; return; }
    if (event.action == Action::Move) {
        int dx, dy; ui::direction(event, dx, dy);
        if (dy) lv_obj_scroll_by_bounded(body_, 0, -dy * 42, LV_ANIM_OFF);
        else if (dx && weatherHours_) lv_obj_scroll_by_bounded(weatherHours_, -dx * hourWidth, 0, LV_ANIM_OFF);
    } else if (event.action == Action::Activate || (event.action == Action::Text && (event.character == 'r' || event.character == 'R'))) { if (companion_) companion_->refreshWeather(); }
}
void Shell::tickWeather() {
    const bool changed = companion_ && phoneRevision_ != companion_->revision() && uint32_t(system_->now() - phoneBuilt_) >= 300;
    if (changed || weatherKey_ != weatherMoment()) buildWeather();
}
}
