#pragma once
#include <stdint.h>
#include <lvgl.h>
#include "pda/catalog.h"
// Noto Sans with Portuguese accents, and app icons: tools/generate_ui_assets.py.
LV_FONT_DECLARE(pda_font);
LV_FONT_DECLARE(pda_font_bold);
LV_FONT_DECLARE(pda_font_small);
LV_FONT_DECLARE(pda_font_title);
LV_FONT_DECLARE(pda_font_clock);
extern "C" const lv_img_dsc_t *const pda_icons_36[];
extern "C" const lv_img_dsc_t *const pda_icons_24[];
// WeatherIcon order.
extern "C" const lv_img_dsc_t *const pda_weather_24[];
extern "C" const lv_img_dsc_t *const pda_weather_60[];
namespace pda { namespace style {
// Colors of the theme in use, light or dark: common.cpp.
extern uint32_t paper, surface, ink, muted, card, field, line;
extern bool dark;
constexpr uint32_t selected = 0x2F6FED, onSelected = 0xFFFFFF, danger = 0xC9303C;
// The same in both themes: game boards, drawings and dark panels with white text.
constexpr uint32_t boardInk = 0x1A2233, boardCard = 0xE3E9F4, boardPaper = 0xF1F4FA;
enum class Theme : uint8_t { Auto, Light, Dark };
Theme theme(); void setTheme(Theme theme); const char *themeName();
// Follows the choice, or the hour in Auto. True when the colors changed.
bool applyTheme(bool night);
uint32_t blend(uint32_t color, uint32_t other, int percent);
constexpr uint32_t homeTop = 0x15203F, homeBottom = 0x43307A;
constexpr int headerHeight = 28, bodyTop = 28, bodyHeight = 194, footerTop = 222;
// App bar and highlight color, in AppId order. All keep white text readable.
inline uint32_t appColor(AppId id) {
    static const uint32_t colors[] = {0x2F6FED, 0xC9303C, 0xA45F00, 0xBF3380, 0x4B4FD0, 0x0B7A70, 0xBA4A08,
        0x1A7A4B, 0x07728F, 0x55617A, 0x7E3FC0, 0x2B7D39, 0x0B62C4, 0x6246C9, 0x56700A, 0x00756A, 0x1F62A8};
    return colors[unsigned(id)];
}
inline uint32_t &accent() { static uint32_t color = selected; return color; }
// The app color as text over the page.
inline uint32_t accentText(uint32_t color = accent()) { return dark ? blend(color, 0xFFFFFF, 48) : color; }
// One look for "you are here" everywhere: a thick frame. A filled control is a chosen
// one or the main action, never the position.
inline void focusFrame(lv_obj_t *object, uint32_t color = ink, lv_style_selector_t state = LV_STATE_FOCUSED) {
    lv_obj_set_style_outline_width(object, 3, state); lv_obj_set_style_outline_pad(object, -2, state);
    lv_obj_set_style_outline_opa(object, LV_OPA_COVER, state); lv_obj_set_style_outline_color(object, lv_color_hex(color), state);
}
inline uint32_t focusTint() { return blend(surface, accent(), dark ? 34 : 15); }
// Raised control.
inline void button(lv_obj_t *object) {
    lv_obj_remove_style_all(object);
    lv_obj_set_style_radius(object, 7, 0);
    lv_obj_set_style_border_width(object, 1, 0);
    lv_obj_set_style_border_color(object, lv_color_hex(line), 0);
    lv_obj_set_style_bg_color(object, lv_color_hex(surface), 0);
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(object, lv_color_hex(focusTint()), LV_STATE_FOCUSED); focusFrame(object);
    lv_obj_set_style_bg_color(object, lv_color_hex(line), LV_STATE_PRESSED);
    lv_obj_set_style_text_color(object, lv_color_hex(ink), 0);
    lv_obj_set_style_text_color(object, lv_color_hex(ink), LV_STATE_PRESSED);
    lv_obj_set_style_text_font(object, &pda_font, 0);
}
// Main action of a screen, over button(): always colored.
inline void primary(lv_obj_t *object) {
    lv_obj_set_style_bg_color(object, lv_color_hex(accent()), 0);
    lv_obj_set_style_border_color(object, lv_color_hex(accent()), 0);
    lv_obj_set_style_text_color(object, lv_color_hex(onSelected), 0);
    lv_obj_set_style_text_font(object, &pda_font_bold, 0);
    lv_obj_set_style_bg_color(object, lv_color_hex(accent()), LV_STATE_FOCUSED);
}
inline void chosen(lv_obj_t *object, bool on) {
    lv_obj_set_style_bg_color(object, lv_color_hex(on ? accent() : surface), 0);
    lv_obj_set_style_bg_color(object, lv_color_hex(on ? accent() : focusTint()), LV_STATE_FOCUSED);
    lv_obj_set_style_text_color(object, lv_color_hex(on ? onSelected : ink), 0);
}
} }
