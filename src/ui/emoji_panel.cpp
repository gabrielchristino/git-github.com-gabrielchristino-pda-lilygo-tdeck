#include "pda/shell.h"
#include "pda/emoji_font.h"
#include "pda/ui_style.h"
#include "pda/ui_common.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

// The emoji panel, over any text field. One object draws the tabs and the grid.
namespace pda {
namespace {
constexpr int panelTop = style::headerHeight, tabHeight = 32, cell = 32, columns = 10, rows = 5, side = 24;
constexpr size_t recentLimit = 20;
const char *const hint = "Enter: escolher  •  Espaço: pôr e seguir  •  1-7: abas";
const uint32_t clockTab = 0x23F0;
const uint32_t firstOnes[] = {0x1F602, 0x2764, 0x1F44D, 0x1F64F, 0x1F60A, 0x1F60D, 0x1F62D, 0x1F389, 0x1F970, 0x1F605};
std::string utf8(uint32_t c) {
    std::string out;
    if (c < 0x10000) { out += char(0xE0 | c >> 12); out += char(0x80 | (c >> 6 & 63)); }
    else { out += char(0xF0 | c >> 18); out += char(0x80 | (c >> 12 & 63)); out += char(0x80 | (c >> 6 & 63)); }
    return out += char(0x80 | (c & 63));
}
// The character before the cursor, when it is ASCII.
char beforeCursor(lv_obj_t *area) {
    const char *text = lv_textarea_get_text(area); const uint32_t cursor = lv_textarea_get_cursor_pos(area);
    if (!cursor) return 0;
    uint32_t at = _lv_txt_encoded_get_byte_id(text, cursor); return uint8_t(text[at - 1]) < 0x80 ? text[at - 1] : 0;
}
}
void Shell::setEmojiRecent(const std::string &hex) {
    emojiRecent_.clear();
    for (const char *p = hex.c_str(); *p && emojiRecent_.size() < recentLimit;) {
        char *end = nullptr; const auto code = uint32_t(strtoul(p, &end, 16)); if (end == p) break;
        if (pda_emoji_image(code)) emojiRecent_.push_back(code);
        p = end;
    }
}
std::string Shell::emojiRecent() const {
    std::string out; char part[12]; for (const auto code : emojiRecent_) { snprintf(part, sizeof(part), "%X ", unsigned(code)); out += part; } return out;
}
lv_obj_t *Shell::textTarget() const {
    if (!current_ || alert_ || call_) return nullptr;
#ifdef PDA_CHAT
    if (chatInput_) return chatInput_;
#endif
    if (phoneInput_) return phoneInput_;
    if (smsInput_) return smsInput_;
    return current_->id == AppId::Bluetooth || diagnostic_ || phoneOpen() || smsOpen() ? nullptr : workspace_->emojiField();
}
// Two colons open the panel from the keyboard.
bool Shell::emojiShortcut(const InputEvent &event) {
    if (event.action != Action::Text || event.character != ':') return false;
    auto *area = textTarget(); if (!area || beforeCursor(area) != ':') return false;
    lv_textarea_del_char(area); openEmoji(); emojiColons_ = emoji_ != nullptr;
    if (!emojiColons_) lv_textarea_add_char(area, ':');
    return emojiColons_;
}
uint32_t Shell::emojiAt(unsigned index) const {
    if (emojiPage_) return pda_emoji_code(emojiPage_ - 1, index);
    if (index < emojiRecent_.size()) return emojiRecent_[index];
    // Common ones fill the page until there are recent ones.
    index -= unsigned(emojiRecent_.size());
    for (const auto code : firstOnes) if (std::find(emojiRecent_.begin(), emojiRecent_.end(), code) == emojiRecent_.end() && !index--) return code;
    return 0;
}
void Shell::openEmoji() {
    closeEmoji(); if (!textTarget() || !pda_emoji_pages()) return;
    hideBanner(); emojiPage_ = 0; emojiCell_ = 0; emojiColons_ = false; emojiPick_ = -1;
    emoji_ = lv_obj_create(lv_layer_top()); lv_obj_remove_style_all(emoji_); lv_obj_set_pos(emoji_, 0, panelTop); lv_obj_set_size(emoji_, 320, 240 - panelTop);
    lv_obj_set_style_bg_color(emoji_, lv_color_hex(style::surface), 0); lv_obj_set_style_bg_opa(emoji_, LV_OPA_COVER, 0);
    lv_obj_clear_flag(emoji_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(emoji_, emojiDraw, LV_EVENT_DRAW_MAIN_END, this); lv_obj_add_event_cb(emoji_, emojiTouch, LV_EVENT_CLICKED, this);
    auto *label = lv_label_create(emoji_); lv_obj_set_pos(label, 0, tabHeight + rows * cell + 3); lv_obj_set_width(label, 320);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0); lv_obj_set_style_text_font(label, &pda_font_small, 0); lv_obj_set_style_text_color(label, lv_color_hex(style::muted), 0);
    lv_label_set_text(label, hint); lv_obj_update_layout(emoji_);
}
void Shell::closeEmoji() {
    if (!emoji_) return;
    lv_obj_del(emoji_); emoji_ = nullptr; emojiPick_ = -1;
    if (emojiColons_) { emojiColons_ = false; if (auto *area = textTarget()) lv_textarea_add_text(area, "::"); }
}
void Shell::chooseEmoji(unsigned index, bool stay) {
    const uint32_t code = emojiAt(index); auto *area = textTarget(); if (!code || !area) return;
    emojiColons_ = false;
    if (area == phoneInput_ || area == smsInput_) lv_textarea_add_text(area, utf8(code).c_str());
#ifdef PDA_CHAT
    else if (area == chatInput_) lv_textarea_add_text(area, utf8(code).c_str());
#endif
    else workspace_->insertText(utf8(code));
    if (phoneInput_) phoneReply_ = lv_textarea_get_text(phoneInput_);
    // The recent page keeps its order while it is open.
    if (emojiPage_ || !stay) {
        emojiRecent_.erase(std::remove(emojiRecent_.begin(), emojiRecent_.end(), code), emojiRecent_.end());
        emojiRecent_.insert(emojiRecent_.begin(), code); if (emojiRecent_.size() > recentLimit) emojiRecent_.pop_back();
        emojiChanged_ = true;
    }
    if (!stay) closeEmoji();
}
void Shell::handleEmoji(const InputEvent &event) {
    const int pages = int(pda_emoji_pages()) + 1; int count = 0; while (count < columns * rows && emojiAt(unsigned(count))) ++count;
    auto page = [&](int to) { emojiPage_ = unsigned((to + pages) % pages); emojiCell_ = std::min(emojiCell_, 0); };
    InputEvent moved = event; wasdMovement(moved);
    if (moved.action == Action::Move) {
        int dx, dy; ui::direction(moved, dx, dy);
        if (emojiCell_ < 0) { if (dx) page(int(emojiPage_) + dx); else if (dy > 0) emojiCell_ = 0; }
        else {
            const int to = emojiCell_ + dx + dy * columns;
            if (dy < 0 && to < 0) emojiCell_ = -1; else if (to >= 0 && to < count) emojiCell_ = to; else if (dy > 0 && to / columns <= (count - 1) / columns) emojiCell_ = count - 1;
        }
    } else if (event.action == Action::Text && event.character >= '1' && event.character < '1' + pages) { emojiCell_ = 0; page(event.character - '1'); }
    else if (event.action == Action::Next) page(int(emojiPage_) + 1);
    else if (event.action == Action::Text && event.character == ' ') { if (emojiCell_ >= 0) chooseEmoji(unsigned(emojiCell_), true); }
    else if (event.action == Action::Activate) { if (emojiCell_ < 0) emojiCell_ = 0; else { chooseEmoji(unsigned(emojiCell_), false); return; } }
    else if (event.action == Action::Home || event.action == Action::Backspace) { closeEmoji(); return; }
    if (emoji_) lv_obj_invalidate(emoji_);
}
void Shell::emojiTouch(lv_event_t *event) {
    auto *self = static_cast<Shell *>(lv_event_get_user_data(event)); auto *indev = lv_indev_get_act(); if (!indev) return;
    lv_point_t point; lv_indev_get_point(indev, &point); const int y = point.y - panelTop;
    if (y < tabHeight) self->emojiPick_ = 1000 + point.x * int(pda_emoji_pages() + 1) / 320;
    else if (y < tabHeight + rows * cell) self->emojiPick_ = (y - tabHeight) / cell * columns + point.x / cell;
}
void Shell::tickEmoji() {
    if (!emoji_) return;
    if (!textTarget() && !alert_ && !call_) { emojiColons_ = false; closeEmoji(); return; }
    if (emojiPick_ < 0) return;
    const int pick = emojiPick_; emojiPick_ = -1;
    if (pick >= 1000) { emojiPage_ = unsigned(pick - 1000); emojiCell_ = 0; lv_obj_invalidate(emoji_); }
    else chooseEmoji(unsigned(pick), false);
}
void Shell::emojiDraw(lv_event_t *event) {
    auto *self = static_cast<Shell *>(lv_event_get_user_data(event)); auto *context = lv_event_get_draw_ctx(event);
    auto box = [&](int x, int y, int width, int height, uint32_t color, int radius) {
        lv_draw_rect_dsc_t style; lv_draw_rect_dsc_init(&style); style.bg_color = lv_color_hex(color); style.radius = lv_coord_t(radius);
        lv_area_t area = {lv_coord_t(x), lv_coord_t(y), lv_coord_t(x + width - 1), lv_coord_t(y + height - 1)}; lv_draw_rect(context, &style, &area);
    };
    auto picture = [&](uint32_t code, int x, int y) {
        const auto *image = pda_emoji_image(code); if (!image) return;
        lv_draw_img_dsc_t style; lv_draw_img_dsc_init(&style);
        lv_area_t area = {lv_coord_t(x), lv_coord_t(y), lv_coord_t(x + side - 1), lv_coord_t(y + side - 1)}; lv_draw_img(context, &style, &area, image);
    };
    const int tabs = int(pda_emoji_pages()) + 1; box(0, panelTop, 320, tabHeight, style::card, 0);
    for (int i = 0; i < tabs; ++i) {
        const int left = i * 320 / tabs, width = (i + 1) * 320 / tabs - left;
        if (unsigned(i) == self->emojiPage_) {
            if (self->emojiCell_ < 0) { box(left, panelTop, width, tabHeight, style::ink, 10); box(left + 3, panelTop + 3, width - 6, tabHeight - 6, style::surface, 7); }
            else box(left + 2, panelTop + 2, width - 4, tabHeight - 4, style::surface, 8);
        }
        picture(i ? pda_emoji_code(unsigned(i - 1), 0) : clockTab, left + (width - side) / 2, panelTop + (tabHeight - side) / 2);
    }
    for (int i = 0; i < columns * rows; ++i) {
        const auto code = self->emojiAt(unsigned(i)); if (!code) break;
        const int x = i % columns * cell, y = panelTop + tabHeight + i / columns * cell;
        if (i == self->emojiCell_) { box(x, y, cell, cell, style::ink, 9); box(x + 3, y + 3, cell - 6, cell - 6, style::surface, 6); }
        picture(code, x + (cell - side) / 2, y + (cell - side) / 2);
    }
}
}
