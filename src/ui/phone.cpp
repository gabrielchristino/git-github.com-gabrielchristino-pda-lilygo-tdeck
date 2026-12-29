#include "pda/shell.h"
#include "pda/ui_style.h"
#include "pda/ui_common.h"
#include <algorithm>
#include <cstring>
#include <stdio.h>

// The Phone app, the notification banner and the incoming call.
namespace pda {
namespace {
constexpr size_t replyBytes = 256;
constexpr uint32_t bannerMs = 6000, callSoundMs = 2500;
const char *const callNames[] = {"accept", "ignore", "reject"};
std::string moment(int64_t at, const System &system) {
    if (!at) return "";
    const int offset = system.state.preferences.timezoneMinutes;
    const auto date = fromUtc(at, offset); char text[16];
    if (dateKey(date) == dateKey(fromUtc(system.utc(), offset))) snprintf(text, sizeof(text), "%02d:%02d", date.hour, date.minute);
    else snprintf(text, sizeof(text), "%02d/%02d", date.day, date.month);
    return text;
}
}
std::string Shell::phoneMoment(int64_t at) const { return moment(at, *system_); }
lv_obj_t *Shell::phoneText(const std::string &text, const lv_font_t *font, int x, int y, int width, uint32_t color) {
    auto *label = lv_label_create(body_); lv_obj_set_pos(label, x, y); lv_obj_set_width(label, width);
    lv_obj_set_style_text_font(label, font, 0); lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_text(label, text.c_str()); return label;
}
lv_obj_t *Shell::phoneButton(const std::string &text, int x, int y, int width, PhoneAct act, int argument, int height) {
    auto *object = lv_btn_create(body_); style::button(object); lv_obj_set_pos(object, x, y); lv_obj_set_size(object, width, height);
    lv_obj_set_user_data(object, reinterpret_cast<void *>(uintptr_t(unsigned(act) << 16 | unsigned(argument))));
    lv_obj_add_event_cb(object, phoneClicked, LV_EVENT_CLICKED, this);
    auto *label = lv_label_create(object); lv_obj_set_size(label, width - 6, 18); lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0); lv_label_set_text(label, text.c_str()); lv_obj_center(label);
    lv_group_add_obj(focus_, object); phoneItems_.push_back(object); return object;
}
lv_obj_t *Shell::phoneRow(const std::string &title, const std::string &detail, int y, PhoneAct act, int argument, const std::string &side, const std::string &badge, uint32_t color) {
    auto *object = phoneButton(title, 0, y, 308, act, argument, 38); lv_obj_set_style_radius(object, 9, 0); const int left = badge.empty() ? 10 : 42;
    auto *name = lv_obj_get_child(object, 0); lv_obj_set_align(name, LV_ALIGN_TOP_LEFT); lv_obj_set_pos(name, left, detail.empty() ? 9 : 2);
    lv_obj_set_size(name, (side.empty() ? 298 : 246) - left, 20); lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_LEFT, 0); lv_obj_set_style_text_font(name, &pda_font_bold, 0);
    auto add = [&](const std::string &text, int x, int top, int width) {
        auto *label = lv_label_create(object); lv_obj_set_pos(label, x, top); lv_obj_set_size(label, width, 16); lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(label, &pda_font_small, 0); lv_obj_set_style_text_opa(label, 190, 0); lv_label_set_text(label, text.c_str()); return label;
    };
    if (!detail.empty()) add(detail, left, 20, 298 - left);
    if (!side.empty()) lv_obj_set_style_text_align(add(side, 248, 3, 50), LV_TEXT_ALIGN_RIGHT, 0);
    if (!badge.empty()) ui::badge(object, badge, color, 7, 4);
    return object;
}
std::vector<const PhoneNotice *> Shell::phoneGroup(const PhoneNotice &notice) const {
    std::vector<const PhoneNotice *> out;
    for (const auto &x : companion_->notices()) if (x.id == notice.id || (x.app == notice.app && x.title == notice.title && !x.title.empty() && x.local() == notice.local())) out.push_back(&x);
    return out;
}
void Shell::phoneClicked(lv_event_t *event) {
    auto *self = static_cast<Shell *>(lv_event_get_user_data(event));
    const auto value = unsigned(reinterpret_cast<uintptr_t>(lv_obj_get_user_data(lv_event_get_target(event))));
    self->phoneAct_ = PhoneAct(value >> 16); self->phoneArgument_ = int(value & 0xFFFF);
}
void Shell::enterPhone() {
    phoneTab_ = companion_ && companion_->call().active ? 1 : 0; phoneNotice_ = 0; phoneReply_.clear(); phoneConfirm_ = false; phoneMessage_.clear(); buildPhone();
}
void Shell::leavePhone() {
    if (phoneOpen()) { phoneItems_.clear(); phoneInput_ = nullptr; phoneAct_ = PhoneAct::None; }
}
bool Shell::phoneBack() {
    if (phoneConfirm_) phoneConfirm_ = false;
    else return false;
    buildPhone(); return true;
}
void Shell::buildPhone() {
    // Same place after new data: the focused control and the scroll position.
    auto *focused = lv_group_get_focused(focus_);
    size_t index = size_t(std::find(phoneItems_.begin(), phoneItems_.end(), focused) - phoneItems_.begin());
    const auto wanted = focused && index < phoneItems_.size() ? lv_obj_get_user_data(focused) : nullptr;
    const int scroll = lv_obj_get_scroll_y(body_); const int screen = int(phoneState()) * 100 + phoneTab_ + (phoneConfirm_ ? 25 : 0);
    const bool same = phoneShown_ == screen && focused; phoneShown_ = screen;
    phoneRevision_ = companion_ ? companion_->revision() : 0; phoneBuilt_ = system_->now();
    lv_group_remove_all_objs(focus_); lv_obj_clean(body_); phoneItems_.clear(); phoneInput_ = nullptr;
    lv_obj_scroll_to_y(body_, 0, LV_ANIM_OFF); lv_obj_set_scrollbar_mode(body_, LV_SCROLLBAR_MODE_AUTO);
    size_t first = 0; std::string hint = "Enter: escolher  •  Segure a bola: voltar";
    const auto state = phoneState();
    if (!companion_ || !phone_.enable || state == PhoneState::Off) {
        phoneText("Seu ecossistema", &pda_font_title, 4, 4, 300, style::ink);
        phoneText("Notas, contatos, agenda e alarmes iguais aqui, no celular e no relógio. As mensagens e a música do celular também aparecem aqui.", &pda_font, 4, 34, 300, style::muted);
        style::primary(phoneButton("Conectar celular", 4, 128, 300, PhoneAct::Enable, 0, 36));
    } else if (phoneConfirm_) {
        phoneText("Trocar o código?", &pda_font_title, 4, 4, 300, style::ink);
        phoneText("O celular vai parar de conectar até você digitar o código novo no app.", &pda_font, 4, 34, 300, style::muted);
        phoneButton("Cancelar", 4, 100, 146, PhoneAct::Back, 0, 34); style::primary(phoneButton("Trocar", 158, 100, 146, PhoneAct::NewCode, 1, 34));
    } else if (state != PhoneState::Connected) {
        const bool wrong = phone_.wrongCode && phone_.wrongCode(), known = !system_->state.sync.library.empty();
        phoneText(wrong ? "O celular está com outro código" : state == PhoneState::Checking ? "Conferindo o código…" : known ? "Procurando o celular…" : "Falta conectar o celular", &pda_font_bold, 4, 1, 300, wrong ? style::danger : style::ink);
        auto *code = phoneText(phone_.code ? phone_.code() : "", &pda_font_title, 0, 26, 308, style::accentText());
        lv_obj_set_style_text_align(code, LV_TEXT_ALIGN_CENTER, 0); lv_obj_set_style_bg_color(code, lv_color_hex(style::surface), 0); lv_obj_set_style_bg_opa(code, LV_OPA_COVER, 0);
        lv_obj_set_style_pad_ver(code, 8, 0); lv_obj_set_style_radius(code, 10, 0);
        phoneText(wrong ? "No app, abra as configurações do T-Deck e digite este código em Conexão." :
            known ? "Conecta sozinho quando o celular estiver perto. Pode sair desta tela." :
            "No Gadgetbridge do celular, toque em + e escolha T-Deck PDA. Depois digite este código no app.", &pda_font, 4, 74, 300, style::muted);
        phoneButton("Novo código", 0, 150, 151, PhoneAct::NewCode, 0, 30); phoneButton("Desligar", 157, 150, 151, PhoneAct::Disable, 0, 30);
    } else {
        const char *names[] = {"Música", "Conexão"};
        for (int i = 0; i < 2; ++i) style::chosen(phoneButton(names[i], i * 156, 0, 152, PhoneAct::Tab, i, 28), i == phoneTab_);
        hint = "1-2: abas  •  Segure a bola: voltar"; int y = 34; first = size_t(phoneTab_);
        if (phoneTab_ == 0) {
            const auto &music = companion_->music(); const bool any = !music.track.empty();
            ui::hero(body_, 0, 34, 308, 148, style::accent());
            auto *cover = ui::badge(body_, LV_SYMBOL_AUDIO, 0xFFFFFF, 12, 44, 48); lv_obj_set_style_text_color(cover, lv_color_hex(style::accent()), 0); lv_obj_set_style_radius(cover, 12, 0);
            ui::line(body_, any ? music.track : "Nada tocando", &pda_font_title, 70, 44, 228, 0xFFFFFF); ui::line(body_, any ? music.artist : "Dê o play no celular ou aqui.", &pda_font, 70, 71, 228, 0xE8EFD8);
            auto symbol = [&](const char *text, int x, int width, int argument, bool main) {
                auto *object = phoneButton(text, x, 102, width, PhoneAct::Music, argument, 38); lv_obj_set_style_text_font(lv_obj_get_child(object, 0), &lv_font_montserrat_16, 0);
                if (main) style::primary(object);
                lv_obj_set_style_radius(object, 19, 0); lv_obj_set_style_border_width(object, 0, 0);
                if (!main) { lv_obj_set_style_bg_color(object, lv_color_white(), 0); lv_obj_set_style_text_color(object, lv_color_hex(style::boardInk), 0); }
                else { lv_obj_set_style_bg_color(object, lv_color_hex(style::boardInk), 0); lv_obj_set_style_bg_color(object, lv_color_hex(style::boardInk), LV_STATE_FOCUSED); }
                style::focusFrame(object, main ? 0xFFFFFF : style::boardInk);
            };
            symbol(LV_SYMBOL_PREV, 12, 66, 0, false); symbol(music.playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY, 86, 136, 1, true); symbol(LV_SYMBOL_NEXT, 230, 66, 2, false);
            for (int i = 0; i < 2; ++i) phoneButton(i ? "Volume +" : "Volume -", i ? 158 : 12, 147, 138, PhoneAct::Music, 3 + i, 28);
            first = 3; hint = "Espaço: tocar  •  N/B: trocar  •  +/-: volume";
        } else {
            if (companion_->call().active) { phoneRow("Em chamada", "Enter: desligar  •  " + (companion_->call().name.empty() ? companion_->call().number : companion_->call().name), y, PhoneAct::HangUp, 0, "", LV_SYMBOL_CALL, style::danger); y += 42; first = 2; }
            const auto &sync = companion_->sync(); std::string detail = sync.lastDone() ? "Dados iguais às " + moment(sync.lastDone(), *system_) : "Comparando os dados…";
            if (sync.left()) detail = std::to_string(sync.left()) + (sync.left() == 1 ? " item não coube aqui" : " itens não couberam aqui");
            phoneRow("Sincronizar agora", detail, y, PhoneAct::Sync, 0, "", LV_SYMBOL_REFRESH, 0x2F6FED); y += 42;
            phoneRow(companion_->finding() ? "Parar de tocar o celular" : "Procurar o celular", companion_->phoneBattery() >= 0 ? "Bateria do celular: " + std::to_string(companion_->phoneBattery()) + "%" : "", y, PhoneAct::Find, 0, "", LV_SYMBOL_CALL, 0x1A7A4B); y += 42;
            phoneRow("Som dos avisos", system_->state.sync.sound ? "Ligado" : "Desligado", y, PhoneAct::Sound, 0, "", LV_SYMBOL_BELL, 0xC27A00); y += 42;
            phoneRow("Código da conexão", phone_.code ? phone_.code() : "", y, PhoneAct::NewCode, 0, "", LV_SYMBOL_KEYBOARD, 0x6246C9); y += 42;
            phoneButton("Desligar a conexão", 0, y, 308, PhoneAct::Disable, 0, 30);
        }
    }
    lv_obj_update_layout(body_);
    if (!phoneInput_ && !phoneItems_.empty()) {
        if (same) { for (size_t i = 0; i < phoneItems_.size(); ++i) if (lv_obj_get_user_data(phoneItems_[i]) == wanted) index = i; }
        else index = first;
        index = std::min(index, phoneItems_.size() - 1);
        lv_group_focus_obj(phoneItems_[index]);
        if (same) lv_obj_scroll_to_y(body_, scroll, LV_ANIM_OFF);
        lv_obj_scroll_to_view(phoneItems_[index], LV_ANIM_OFF);
    }
    ui::setText(footer_, phoneMessage_.empty() ? hint : phoneMessage_); phoneMessage_.clear();
}
void Shell::buildPhoneNotice(const PhoneNotice &notice) {
    const auto group = phoneGroup(notice); auto *top = ui::hero(body_, 0, 0, 308, 44, ui::nameColor(notice.app));
    auto *mark = ui::badge(top, ui::initial(notice.app), 0xFFFFFF, 9, 7, 30); lv_obj_set_style_text_color(mark, lv_color_hex(ui::nameColor(notice.app)), 0);
    ui::line(top, notice.title, &pda_font_bold, 48, 4, 250, 0xFFFFFF); ui::line(top, notice.app + (group[0]->at ? "  •  " + moment(group[0]->at, *system_) : ""), &pda_font_small, 48, 24, 250, 0xF0F3FA);
    int end = 50; // The oldest first, like a conversation; the last ones when there are many.
    for (size_t i = std::min<size_t>(group.size(), 10); i-- > 0;) {
        auto *text = phoneText(group[i]->text, &pda_font, 0, end, 308, style::ink); lv_obj_set_style_bg_color(text, lv_color_hex(style::surface), 0); lv_obj_set_style_bg_opa(text, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(text, 10, 0); lv_obj_set_style_pad_hor(text, 12, 0); lv_obj_set_style_pad_ver(text, 7, 0); lv_obj_update_layout(text); end += int(lv_obj_get_height(text)) + 5;
    }
    const int y = std::max(149, end + 3);
    if (notice.reply) { style::primary(phoneButton("Responder", 0, y, 151, PhoneAct::Reply)); phoneButton("Dispensar", 157, y, 151, PhoneAct::Dismiss); }
    else phoneButton("Dispensar", 0, y, 308, PhoneAct::Dismiss);
}
// Written over the notification, so that new data does not disturb the typing.
static lv_obj_t *replyBox(lv_obj_t *body, lv_group_t *, const std::string &text) {
    auto *area = lv_textarea_create(body); lv_obj_set_pos(area, 0, 44); lv_obj_set_size(area, 308, 94);
    lv_obj_set_style_radius(area, 9, 0); lv_obj_set_style_bg_color(area, lv_color_hex(style::field), 0); lv_obj_set_style_text_font(area, &pda_font, 0);
    lv_obj_set_style_text_color(area, lv_color_hex(style::ink), 0); lv_obj_set_style_border_width(area, 2, 0); lv_obj_set_style_border_color(area, lv_color_hex(style::accent()), 0);
    lv_obj_set_style_pad_all(area, 7, 0); lv_obj_set_style_border_color(area, lv_color_hex(style::accent()), LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_textarea_set_max_length(area, replyBytes); lv_textarea_set_placeholder_text(area, "Escreva a resposta"); lv_obj_set_style_text_color(area, lv_color_hex(style::muted), LV_PART_TEXTAREA_PLACEHOLDER); lv_textarea_set_text(area, text.c_str());
    lv_obj_add_state(area, LV_STATE_FOCUSED); return area;
}
void Shell::phoneExecute(PhoneAct act, int argument) {
    static const char *music[] = {"previous", "", "next", "volumedown", "volumeup"};
    switch (act) {
    case PhoneAct::Tab: phoneTab_ = argument; break;
    case PhoneAct::Back: if (smsOpen()) smsBack(); else phoneBack(); return;
    case PhoneAct::Dismiss: {
        std::vector<int64_t> ids; if (const auto *notice = companion_->notice(phoneNotice_)) for (const auto *x : phoneGroup(*notice)) ids.push_back(x->id);
        phoneNotice_ = 0; for (const auto id : ids) companion_->dismiss(id);
        break;
    }
    case PhoneAct::DismissAll: companion_->dismissAll(); break;
    case PhoneAct::Reply: {
        const auto *notice = companion_->notice(phoneNotice_); if (!notice || !notice->reply) break;
        lv_group_remove_all_objs(focus_); lv_obj_clean(body_); phoneItems_.clear(); lv_obj_scroll_to_y(body_, 0, LV_ANIM_OFF);
        auto *heading = phoneText("Para " + notice->title, &pda_font_bold, 4, 0, 300, style::ink); lv_label_set_long_mode(heading, LV_LABEL_LONG_DOT); lv_obj_set_height(heading, 20);
        auto *quoted = phoneText(ui::firstLine(notice->text), &pda_font_small, 4, 21, 300, style::muted); lv_label_set_long_mode(quoted, LV_LABEL_LONG_DOT); lv_obj_set_height(quoted, 16);
        style::primary(phoneButton("Enviar", 0, 146, 131, PhoneAct::Send)); phoneButton("😀", 137, 146, 34, PhoneAct::Emoji); phoneButton("Cancelar", 177, 146, 131, PhoneAct::Back);
        for (auto *item : phoneItems_) lv_obj_clear_state(item, LV_STATE_FOCUSED);
        phoneInput_ = replyBox(body_, focus_, phoneReply_); ui::setText(footer_, "Enter: enviar  •  ::  emojis  •  Segure a bola: cancelar"); return;
    }
    case PhoneAct::Send:
        if (phoneInput_) phoneReply_ = lv_textarea_get_text(phoneInput_);
        if (phoneReply_.find_first_not_of(' ') == std::string::npos) return;
        if (companion_->reply(phoneNotice_, phoneReply_)) { phoneMessage_ = "Resposta enviada ao celular."; phoneReply_.clear(); phoneNotice_ = 0; phoneInput_ = nullptr; }
        else { ui::setText(footer_, "O celular desconectou. O texto continua aqui."); return; }
        break;
    case PhoneAct::Enable: phone_.enable(true); break;
    case PhoneAct::Disable: phone_.enable(false); break;
    case PhoneAct::NewCode: if (argument) { phone_.newCode(); phoneConfirm_ = false; } else phoneConfirm_ = true; break;
    case PhoneAct::Music: companion_->musicCommand(argument == 1 ? companion_->music().playing ? "pause" : "play" : music[argument]); return;
    case PhoneAct::Find: companion_->findPhone(!companion_->finding()); break;
    case PhoneAct::Sync: companion_->syncNow(); phoneMessage_ = "Comparando os dados com o celular…"; break;
    case PhoneAct::Sound: system_->state.sync.sound = !system_->state.sync.sound; system_->changed(true); break;
    case PhoneAct::HangUp: companion_->callCommand("end"); return;
    default: return;
    }
    rebuildPhone();
}
void Shell::moveItems(const InputEvent &event) {
    if (event.action == Action::Move) {
        int dx, dy; ui::direction(event, dx, dy); auto *next = ui::neighbor(phoneItems_, lv_group_get_focused(focus_), dx, dy);
        if (next) { lv_group_focus_obj(next); lv_obj_scroll_to_view(next, LV_ANIM_OFF); } else if (dy) lv_obj_scroll_by_bounded(body_, 0, -dy * 30, LV_ANIM_OFF);
    } else if (event.action == Action::Next) { lv_group_focus_next(focus_); if (lv_group_get_focused(focus_)) lv_obj_scroll_to_view(lv_group_get_focused(focus_), LV_ANIM_OFF); }
    else if (event.action == Action::Activate) { if (lv_group_get_focused(focus_)) lv_event_send(lv_group_get_focused(focus_), LV_EVENT_CLICKED, nullptr); }
}
// An open notice, in Messages: typing answers it.
bool Shell::handleNotice(const InputEvent &event) {
    if (phoneInput_) {
        if (event.action == Action::Text && event.character >= 32 && event.character < 127) lv_textarea_add_char(phoneInput_, event.character);
        else if (event.action == Action::Backspace) lv_textarea_del_char(phoneInput_);
        else if (event.action == Action::Activate) phoneAct_ = PhoneAct::Send;
        else if (event.action == Action::Move) { if (event.x < 0) lv_textarea_cursor_left(phoneInput_); else if (event.x > 0) lv_textarea_cursor_right(phoneInput_); }
        phoneReply_ = lv_textarea_get_text(phoneInput_); return true;
    }
    const auto *notice = companion_ ? companion_->notice(phoneNotice_) : nullptr;
    if (event.action != Action::Text || event.character < 32 || event.character > 126 || !notice || !notice->reply || !companion_->online()) return false;
    phoneReply_.assign(1, char(event.character)); phoneExecute(PhoneAct::Reply, 0); return true;
}
void Shell::handlePhone(const InputEvent &event) {
    const bool online = phoneState() == PhoneState::Connected; const char key = event.action == Action::Text ? char(event.character) : 0;
    if (key && online && !phoneConfirm_) {
        if (key == '1' || key == '2') { phoneExecute(PhoneAct::Tab, key - '1'); return; }
        if (phoneTab_ == 0) {
            const int command = key == ' ' ? 1 : key == 'n' ? 2 : key == 'b' ? 0 : key == '+' ? 4 : key == '-' ? 3 : -1;
            if (command >= 0) { phoneExecute(PhoneAct::Music, command); return; }
        }
    }
    InputEvent moved = event; if (key) wasdMovement(moved);
    if (event.action == Action::Backspace) { if (!phoneBack()) pendingHome_ = true; } else moveItems(moved);
}
void Shell::tickPhone() {
    if (phoneAct_ != PhoneAct::None && phoneAct_ != PhoneAct::Banner && phoneAct_ != PhoneAct::Call && phoneAct_ != PhoneAct::Emoji) {
        const auto act = phoneAct_; phoneAct_ = PhoneAct::None; phoneExecute(act, phoneArgument_); return;
    }
    const bool state = phoneShown_ / 100 != int(phoneState());
    if (state || (companion_ && phoneRevision_ != companion_->revision() && uint32_t(system_->now() - phoneBuilt_) >= 300)) buildPhone();
}
void Shell::hideBanner() { if (banner_) { lv_obj_del(banner_); banner_ = nullptr; } }
void Shell::showBanner(const PhoneNotice &notice) {
    hideBanner(); bannerNotice_ = notice.id; bannerSince_ = system_->now();
    banner_ = lv_btn_create(lv_layer_top()); lv_obj_remove_style_all(banner_); lv_obj_set_pos(banner_, 6, 4); lv_obj_set_size(banner_, 308, 46);
    lv_obj_set_style_bg_color(banner_, lv_color_hex(style::boardInk), 0); lv_obj_set_style_bg_opa(banner_, LV_OPA_COVER, 0); lv_obj_set_style_radius(banner_, 11, 0);
    lv_obj_set_style_border_width(banner_, 2, 0); lv_obj_set_style_border_color(banner_, lv_color_hex(style::appColor(AppId::Sms)), 0);
    lv_obj_set_user_data(banner_, reinterpret_cast<void *>(uintptr_t(unsigned(PhoneAct::Banner) << 16))); lv_obj_add_event_cb(banner_, phoneClicked, LV_EVENT_CLICKED, this);
    auto *icon = lv_img_create(banner_); lv_img_set_src(icon, pda_icons_24[unsigned(AppId::Sms)]); lv_obj_set_pos(icon, 8, 9);
    auto line = [&](const std::string &text, const lv_font_t *font, int y, uint32_t color) {
        auto *label = lv_label_create(banner_); lv_obj_set_pos(label, 40, y); lv_obj_set_size(label, 256, font->line_height); lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(label, font, 0); lv_obj_set_style_text_color(label, lv_color_hex(color), 0); lv_label_set_text(label, text.c_str());
    };
    line(notice.title, &pda_font_bold, 1, 0xFFFFFF); line(notice.text.empty() ? notice.app : ui::firstLine(notice.text), &pda_font_small, 22, 0xD5DCF5);
    lv_obj_update_layout(banner_);
}
void Shell::selectCall(int choice) {
    callChoice_ = std::max(0, std::min(2, choice)); static const uint32_t colors[] = {0x1A7A4B, 0x55617A, style::danger};
    for (int i = 0; i < 3; ++i) {
        lv_obj_set_style_bg_color(callButtons_[i], lv_color_hex(colors[i]), 0); lv_obj_set_style_text_color(callButtons_[i], lv_color_white(), 0);
        lv_obj_set_style_border_width(callButtons_[i], i == callChoice_ ? 3 : 0, 0); lv_obj_set_style_border_color(callButtons_[i], lv_color_hex(style::ink), 0);
    }
}
void Shell::handleCall(const InputEvent &event) {
    // Letters are ignored: a call may arrive in the middle of a word.
    if (event.action == Action::Move) { int dx, dy; ui::direction(event, dx, dy); if (dx) selectCall(callChoice_ + dx); }
    else if (event.action == Action::Next) selectCall((callChoice_ + 1) % 3);
    else if (event.action == Action::Activate) { phoneAct_ = PhoneAct::Call; phoneArgument_ = callChoice_; }
    else if (event.action == Action::Home || event.action == Action::Backspace) { phoneAct_ = PhoneAct::Call; phoneArgument_ = 1; }
}
void Shell::tickCall() {
    const bool ringing = companion_->call().ringing;
    if (!ringing) callSilenced_ = false;
    if (phoneAct_ == PhoneAct::Call) {
        phoneAct_ = PhoneAct::None;
        if (ringing && call_) { companion_->callCommand(callNames[phoneArgument_]); callSilenced_ = true; }
    }
    if (call_ && (!ringing || callSilenced_)) { lv_obj_del(call_); call_ = nullptr; }
    if (!ringing || callSilenced_) return;
    if (!call_) {
        hideBanner();
        call_ = lv_obj_create(lv_layer_top()); lv_obj_remove_style_all(call_); lv_obj_set_size(call_, 296, 148); lv_obj_center(call_);
        lv_obj_set_style_bg_color(call_, lv_color_hex(style::surface), 0); lv_obj_set_style_bg_opa(call_, LV_OPA_COVER, 0); lv_obj_set_style_radius(call_, 14, 0);
        lv_obj_set_style_border_width(call_, 3, 0); lv_obj_set_style_border_color(call_, lv_color_hex(0x1A7A4B), 0); lv_obj_clear_flag(call_, LV_OBJ_FLAG_SCROLLABLE);
        const auto &call = companion_->call();
        auto line = [&](const std::string &text, const lv_font_t *font, int y, uint32_t color) {
            auto *label = lv_label_create(call_); lv_obj_set_pos(label, 12, y); lv_obj_set_size(label, 266, font->line_height); lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
            lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0); lv_obj_set_style_text_font(label, font, 0); lv_obj_set_style_text_color(label, lv_color_hex(color), 0); lv_label_set_text(label, text.c_str());
        };
        const std::string who = !call.name.empty() ? call.name : !call.number.empty() ? call.number : "Número desconhecido";
        line("Ligação no celular", &pda_font_small, 10, style::muted); line(who, &pda_font_title, 29, style::ink);
        line(call.name.empty() || call.name == call.number ? "A conversa continua no celular" : call.number, &pda_font_small, 58, style::muted);
        const char *names[] = {"Atender", "Silenciar", "Recusar"};
        for (int i = 0; i < 3; ++i) {
            auto *object = callButtons_[i] = lv_btn_create(call_); style::button(object); lv_obj_set_pos(object, 9 + i * 92, 92); lv_obj_set_size(object, 88, 38);
            lv_obj_set_user_data(object, reinterpret_cast<void *>(uintptr_t(unsigned(PhoneAct::Call) << 16 | unsigned(i)))); lv_obj_add_event_cb(object, phoneClicked, LV_EVENT_CLICKED, this);
            auto *label = lv_label_create(object); lv_label_set_text(label, names[i]); lv_obj_set_style_text_font(label, &pda_font_bold, 0); lv_obj_center(label);
        }
        lv_obj_update_layout(call_); selectCall(1); callSound_ = system_->now() - callSoundMs;
    }
    if (uint32_t(system_->now() - callSound_) >= callSoundMs) { callSound_ = system_->now(); if (system_->state.sync.sound) system_->chime(); }
}
void Shell::tickOverlays() {
    if (phoneAct_ == PhoneAct::Emoji) { phoneAct_ = PhoneAct::None; openEmoji(); }
    if (!companion_) return;
    tickCall();
    if (banner_ && phoneAct_ == PhoneAct::Banner) {
        phoneAct_ = PhoneAct::None; const auto id = bannerNotice_; hideBanner();
        if (companion_->notice(id) && !alert_ && !call_) {
            const auto *notice = companion_->notice(id); const std::string number = smsOf(*notice);
            system_->save(); openTalk(number.empty() ? "@" + std::to_string((long long)id) : number);
        }
    }
    if (banner_ && (uint32_t(system_->now() - bannerSince_) >= bannerMs || !companion_->notice(bannerNotice_))) hideBanner();
    PhoneNotice notice;
    if (!call_ && companion_->takeBanner(notice)) {
        if (system_->state.sync.sound && !notice.local()) system_->chime();
        const bool list = smsOpen() && smsView_ == SmsView::List; // Already on the screen.
        const bool result = smsOpen() && notice.local() && notice.app == "SMS"; // The conversation shows it.
        if (result) { // Why it failed, without the name that is already on the screen.
            const auto why = notice.text.find(". "); companion_->read(notice.id);
            if (smsView_ == SmsView::Thread) ui::setText(footer_, notice.title == "SMS enviado" ? "Enviado." : why == std::string::npos ? notice.title : notice.text.substr(why + 2));
        } else if (!list && !emoji_) showBanner(notice);
    }
}
}
