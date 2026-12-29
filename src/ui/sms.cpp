#include "pda/shell.h"
#include "pda/language.h"
#include "pda/ui_style.h"
#include "pda/ui_common.h"
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>

// Messages: SMS, WhatsApp and every other notice of the phone in one list.
namespace pda {
namespace {
constexpr uint32_t smsLimit = 300; // Characters: up to 480 bytes go in one request.
constexpr size_t smsBytes = 480, pickRows = 30;
}
std::string Shell::smsOf(const PhoneNotice &notice) const {
    if (notice.local() || notice.text.empty()) return "";
    for (const auto &x : companion_->smsBox().threads()) {
        const bool named = notice.title == phoneName(system_->state, x.number) || (!phoneDigits(notice.title).empty() && samePhone(notice.title, x.number));
        for (size_t i = x.messages.size(), seen = 0; i-- > 0 && seen < 5; ++seen) {
            const auto &m = x.messages[i]; const int64_t apart = m.at > notice.at ? m.at - notice.at : notice.at - m.at;
            const bool text = m.text == notice.text || (notice.text.size() >= 40 && m.text.compare(0, notice.text.size(), notice.text) == 0);
            if (!m.mine() && text && (named || apart < 180)) return x.number;
        }
    }
    return "";
}
std::vector<Shell::Talk> Shell::talks() const {
    std::vector<Talk> out; if (!companion_) return out;
    for (const auto &x : companion_->smsBox().threads()) {
        if (x.messages.empty()) continue;
        const auto &last = x.messages.back();
        out.push_back({x.number, phoneName(system_->state, x.number), (last.mine() ? "Você: " : "") + ui::firstLine(last.text), "SMS", last.at, x.unread, 1, style::appColor(AppId::Sms)});
    }
    for (const auto &x : companion_->notices()) {
        if (x.local() && x.title == "SMS enviado") continue;
        const std::string number = smsOf(x);
        if (!number.empty()) { for (auto &talk : out) if (talk.key == number) talk.unread = talk.unread || x.unread; continue; }
        const auto group = phoneGroup(x); if (group[0] != &x) continue; // Shown with its newest.
        bool unread = false; for (const auto *one : group) unread = unread || one->unread;
        out.push_back({"@" + std::to_string((long long)x.id), x.title.empty() ? x.app : x.title, ui::firstLine(x.text), x.app, x.at, unread, unsigned(group.size()), ui::nameColor(x.app)});
    }
    std::stable_sort(out.begin(), out.end(), [](const Talk &a, const Talk &b) { return a.at > b.at; });
    return out;
}
void Shell::openTalk(const std::string &key) {
    if (!smsOpen()) for (size_t i = 0; i < appCount; ++i) if (apps[i].id == AppId::Sms) { showApp(apps[i]); break; }
    if (key.empty()) return;
    if (key[0] != '@') { openSmsThread(key); return; }
    const auto *notice = companion_->notice(atoll(key.c_str() + 1)); if (!notice) return;
    keepSmsDraft(); smsView_ = SmsView::Notice; phoneNotice_ = notice->id; phoneReply_.clear();
    std::vector<int64_t> ids; for (const auto *x : phoneGroup(*notice)) ids.push_back(x->id);
    for (const auto id : ids) companion_->read(id);
    buildSms();
}
void Shell::openPhoneApp() { for (size_t i = 0; i < appCount; ++i) if (apps[i].id == AppId::Phone) { showApp(apps[i]); return; } }
void Shell::enterSms() {
    phoneNotice_ = 0; phoneInput_ = nullptr; phoneReply_.clear();
    if (companion_) { std::vector<int64_t> ids; for (const auto &x : companion_->notices()) if (x.unread && x.local() && x.title == "SMS enviado") ids.push_back(x.id); for (const auto id : ids) companion_->read(id); }
    smsView_ = SmsView::List; smsNumber_.clear(); smsSearch_.clear(); if (companion_) companion_->openSms(); buildSms();
}
void Shell::leaveSms() {
    if (!smsOpen()) return;
    keepSmsDraft(); phoneItems_.clear(); smsInput_ = smsLog_ = phoneInput_ = nullptr; phoneAct_ = PhoneAct::None;
}
void Shell::keepSmsDraft() {
    if (!smsInput_) return;
    const std::string text = lv_textarea_get_text(smsInput_);
    if (text.empty()) smsDrafts_.erase(smsNumber_); else smsDrafts_[smsNumber_] = text;
}
bool Shell::smsBack() {
    if (smsView_ == SmsView::List) return false;
    if (phoneInput_) { phoneInput_ = nullptr; phoneReply_.clear(); buildSms(); return true; }
    phoneNotice_ = 0;
    keepSmsDraft(); smsView_ = SmsView::List; smsSearch_.clear(); buildSms(); return true;
}
void Shell::openSmsThread(const std::string &number) {
    keepSmsDraft(); smsNumber_ = number; smsView_ = SmsView::Thread; smsSearch_.clear(); if (companion_) {
        std::vector<int64_t> ids; for (const auto &x : companion_->notices()) if (x.unread && smsOf(x) == number) ids.push_back(x.id);
        for (const auto id : ids) companion_->read(id);
        companion_->readSms(number);
    }
    buildSms();
}
void Shell::buildSms() {
    const auto *notice = smsView_ == SmsView::Notice && companion_ ? companion_->notice(phoneNotice_) : nullptr;
    if (smsView_ == SmsView::Notice && !notice) { smsView_ = SmsView::List; phoneNotice_ = 0; }
    auto *focused = lv_group_get_focused(focus_);
    size_t index = size_t(std::find(phoneItems_.begin(), phoneItems_.end(), focused) - phoneItems_.begin());
    const bool same = smsShown_ == smsView_ && focused && index < phoneItems_.size(); const int scroll = lv_obj_get_scroll_y(body_);
    // New data moves the rows: the focus follows the conversation, not the place.
    const bool wasEmpty = smsRows_.empty(); const std::string chosen = same && index && index <= smsRows_.size() ? smsRows_[index - 1] : "";
    smsShown_ = smsView_; phoneRevision_ = companion_ ? companion_->revision() : 0; phoneBuilt_ = system_->now();
    lv_group_remove_all_objs(focus_); lv_obj_clean(body_); phoneItems_.clear(); smsRows_.clear(); smsInput_ = smsLog_ = phoneInput_ = nullptr;
    lv_obj_scroll_to_y(body_, 0, LV_ANIM_OFF); lv_obj_set_scrollbar_mode(body_, LV_SCROLLBAR_MODE_AUTO);
    ui::setText(title_, smsView_ == SmsView::Thread ? phoneName(system_->state, smsNumber_) : smsView_ == SmsView::Pick ? "Nova mensagem" : "Mensagens");
    if (smsView_ == SmsView::Thread) { buildSmsThread(); return; }
    lv_obj_add_flag(body_, LV_OBJ_FLAG_SCROLLABLE); int y = 0; size_t first = 0;
    auto note = [&](const std::string &text) { lv_obj_set_style_text_align(phoneText(text, &pda_font, 6, y + 26, 296, style::muted), LV_TEXT_ALIGN_CENTER, 0); };
    if (notice) {
        buildPhoneNotice(*notice); lv_obj_update_layout(body_); lv_group_focus_obj(phoneItems_[same ? std::min(index, phoneItems_.size() - 1) : 0]);
        if (same) lv_obj_scroll_to_y(body_, scroll, LV_ANIM_OFF); else lv_obj_scroll_to_view(phoneItems_[0], LV_ANIM_OFF);
        ui::setText(footer_, !phoneMessage_.empty() ? phoneMessage_ : notice->reply ? "Digite: responder  •  Segure a bola: voltar" : "Enter: escolher  •  Segure a bola: voltar"); phoneMessage_.clear(); return;
    }
    if (smsView_ == SmsView::Pick) {
        auto *box = phoneText(smsSearch_.empty() ? "Digite o nome ou o número" : smsSearch_ + "|", &pda_font, 0, 0, 308, smsSearch_.empty() ? style::muted : style::ink);
        lv_label_set_long_mode(box, LV_LABEL_LONG_CLIP); lv_obj_set_style_bg_color(box, lv_color_hex(style::surface), 0); lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
        lv_obj_set_style_pad_hor(box, 12, 0); lv_obj_set_style_pad_ver(box, 6, 0); lv_obj_set_style_radius(box, 15, 0); y = 36;
        const std::string wanted = foldText(smsSearch_), digits = phoneDigits(smsSearch_);
        std::vector<const Contact *> found; size_t total = 0;
        for (const auto &x : system_->state.contacts) {
            const std::string number = phoneDigits(x.phone); if (number.empty()) continue;
            if (!wanted.empty() && foldText(x.name).find(wanted) == std::string::npos && (digits.empty() || number.find(digits) == std::string::npos)) continue;
            ++total; found.push_back(&x);
        }
        std::sort(found.begin(), found.end(), [](const Contact *a, const Contact *b) { return foldText(a->name) < foldText(b->name); });
        if (!digits.empty()) { smsRows_.push_back(digits); phoneRow("Escrever para " + digits, "Número digitado", y, PhoneAct::SmsTo, 0, "", "#", style::accent()); y += 42; }
        for (size_t i = 0; i < found.size() && i < pickRows; ++i) {
            smsRows_.push_back(phoneDigits(found[i]->phone)); phoneRow(found[i]->name.empty() ? found[i]->phone : found[i]->name, found[i]->phone, y, PhoneAct::SmsTo, int(smsRows_.size() - 1), "", ui::initial(found[i]->name), ui::avatarColor(found[i]->id)); y += 42;
        }
        if (total > pickRows) phoneText("Mais " + std::to_string(total - pickRows) + ". Digite para achar.", &pda_font_small, 6, y + 2, 296, style::muted);
        if (smsRows_.empty()) note(!smsSearch_.empty() ? "Ninguém com esse nome. Um número também serve." : "Nenhum contato com telefone. Digite um número.");
        ui::setText(footer_, "Digite: buscar  •  Enter: escolher");
    } else {
        style::primary(phoneButton("Nova mensagem", 0, 0, 308, PhoneAct::SmsNew, 0, 32)); y = 38;
        const auto access = companion_ ? companion_->smsAccess() : Companion::SmsAccess::None; const bool online = companion_ && companion_->online();
        bool notices = false;
        for (const auto &x : talks()) {
            smsRows_.push_back(x.key); notices = notices || x.key[0] == '@';
            auto *row = phoneRow(x.name, x.app + (x.count > 1 ? " (" + std::to_string(x.count) + ")" : "") + (x.text.empty() ? "" : "  •  " + x.text), y, PhoneAct::SmsTo, int(smsRows_.size() - 1), phoneMoment(x.at), ui::initial(x.name), x.color); y += 42;
            if (!x.unread) { lv_obj_set_style_text_font(lv_obj_get_child(row, 0), &pda_font, 0); continue; }
            auto *dot = lv_obj_create(row); lv_obj_remove_style_all(dot); lv_obj_set_size(dot, 9, 9); lv_obj_set_pos(dot, 288, 23); lv_obj_set_style_radius(dot, 5, 0); lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(dot, lv_color_hex(style::accentText()), 0);
        }
        if (notices) { phoneButton("Limpar avisos", 0, y + 2, 308, PhoneAct::DismissAll, 0, 30); y += 38; }
        const bool denied = online && access == Companion::SmsAccess::Denied;
        if (denied) phoneText("Para ver as conversas de SMS: no app dele, abra o T-Deck e toque em Permitir. Enviar já funciona.", &pda_font_small, 6, y + 4, 296, style::muted);
        else if (smsRows_.empty() && phoneState() == PhoneState::Off) { note("WhatsApp, SMS e os avisos do celular aparecem aqui."); phoneButton("Conectar celular", 54, y + 78, 200, PhoneAct::OpenPhone, 0, 32); }
        else if (smsRows_.empty()) note(!online ? "O celular não está por perto." : access == Companion::SmsAccess::Loading ? "Buscando as conversas no celular…" : "Nenhuma mensagem.");
        first = smsRows_.empty() ? 0 : 1; ui::setText(footer_, !phoneMessage_.empty() ? phoneMessage_ : online ? "N: nova mensagem  •  Enter: abrir" : "Celular desconectado  •  Segure a bola: início"); phoneMessage_.clear();
    }
    lv_obj_update_layout(body_);
    if (phoneItems_.empty()) return;
    if (same && smsView_ == SmsView::List) {
        if (wasEmpty) index = first;
        for (size_t i = 0; i < smsRows_.size(); ++i) if (!chosen.empty() && (smsRows_[i] == chosen || (chosen[0] != '@' && smsRows_[i][0] != '@' && samePhone(smsRows_[i], chosen)))) index = i + 1;
    }
    index = std::min(same ? index : first, phoneItems_.size() - 1); lv_group_focus_obj(phoneItems_[index]);
    if (same) lv_obj_scroll_to_y(body_, scroll, LV_ANIM_OFF);
    lv_obj_scroll_to_view(phoneItems_[index], LV_ANIM_OFF);
}
void Shell::buildSmsThread() {
    lv_obj_clear_flag(body_, LV_OBJ_FLAG_SCROLLABLE);
    smsLog_ = lv_obj_create(body_); lv_obj_remove_style_all(smsLog_); lv_obj_set_pos(smsLog_, 0, 0); lv_obj_set_size(smsLog_, 308, 146);
    lv_obj_set_style_pad_all(smsLog_, 3, 0); lv_obj_set_scroll_dir(smsLog_, LV_DIR_VER); lv_obj_set_scrollbar_mode(smsLog_, LV_SCROLLBAR_MODE_AUTO);
    if (!phoneDigits(smsNumber_).empty()) {
        smsInput_ = ui::messageField(body_, 0, 150, 200, smsLimit, "Mensagem");
        const auto draft = smsDrafts_.find(smsNumber_); if (draft != smsDrafts_.end()) lv_textarea_set_text(smsInput_, draft->second.c_str());
        phoneButton("😀", 204, 150, 34, PhoneAct::Emoji, 0, 32); style::primary(phoneButton("Enviar", 242, 150, 66, PhoneAct::SmsSend, 0, 32));
        lv_group_remove_all_objs(focus_); lv_group_add_obj(focus_, smsInput_); lv_group_focus_obj(smsInput_); lv_obj_add_state(smsInput_, LV_STATE_EDITED);
        ui::setText(footer_, "Enter: enviar  •  ::  emojis  •  Segure a bola: voltar");
    } else { phoneText("Este remetente não recebe resposta.", &pda_font_small, 6, 158, 296, style::muted); ui::setText(footer_, "Bola: rolar  •  Segure a bola: voltar"); }
    renderSmsLog();
}
void Shell::renderSmsLog() {
    lv_obj_clean(smsLog_); int y = 0; phoneRevision_ = companion_ ? companion_->revision() : 0; phoneBuilt_ = system_->now();
    const auto *thread = companion_ ? companion_->smsBox().find(smsNumber_) : nullptr;
    if (thread) for (const auto &x : thread->messages) {
        const std::string state = x.state == SmsMessage::Sending ? "Enviando…" : x.state == SmsMessage::Failed ? "Não enviado" : x.state == SmsMessage::Unknown ? "Sem confirmação" : phoneMoment(x.at);
        y = ui::bubble(smsLog_, x.text, x.mine(), y, state, x.state == SmsMessage::Failed || x.state == SmsMessage::Unknown);
    }
    if (!thread || thread->messages.empty()) {
        auto *label = lv_label_create(smsLog_); lv_obj_set_pos(label, 0, 50); lv_obj_set_width(label, 300); lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(label, &pda_font, 0); lv_obj_set_style_text_color(label, lv_color_hex(style::muted), 0); lv_label_set_text(label, ("Nova conversa com " + phoneName(system_->state, smsNumber_)).c_str());
    }
    ui::showLast(smsLog_);
}
void Shell::sendSmsDraft() {
    if (!smsInput_) return;
    const std::string typed = lv_textarea_get_text(smsInput_); const auto start = typed.find_first_not_of(" \n");
    if (start == std::string::npos) { ui::setText(footer_, "Escreva a mensagem primeiro."); return; }
    const std::string text = typed.substr(start, typed.find_last_not_of(" \n") - start + 1);
    if (text.size() > smsBytes) { ui::setText(footer_, "Mensagem longa: encurte um pouco."); return; }
    if (!companion_ || !companion_->online()) { ui::setText(footer_, "Celular desconectado. O texto continua aqui."); return; }
    if (!companion_->sendSms(phoneName(system_->state, smsNumber_), smsNumber_, text)) { ui::setText(footer_, "Espere as mensagens anteriores saírem."); return; }
    lv_textarea_set_text(smsInput_, ""); smsDrafts_.erase(smsNumber_); ui::setText(footer_, "Passei ao celular."); renderSmsLog();
}
void Shell::smsExecute(PhoneAct act, int argument) {
    if (act == PhoneAct::SmsNew) { smsView_ = SmsView::Pick; smsSearch_.clear(); buildSms(); }
    else if (act == PhoneAct::SmsTo && size_t(argument) < smsRows_.size()) { const std::string key = smsRows_[size_t(argument)]; openTalk(key); }
    else if (act == PhoneAct::OpenPhone) openPhoneApp();
    else if (act == PhoneAct::SmsSend) sendSmsDraft();
}
void Shell::handleSms(const InputEvent &event) {
    if (smsView_ == SmsView::Notice) {
        if (handleNotice(event)) return;
        if (event.action == Action::Backspace) smsBack(); else moveItems(event);
        return;
    }
    const bool letter = event.action == Action::Text && event.character >= 32 && event.character < 127;
    if (smsView_ == SmsView::Thread) {
        if (event.action == Action::Move && (event.y || !smsInput_)) { int dx, dy; ui::direction(event, dx, dy); if (dy) { lv_obj_scroll_by_bounded(smsLog_, 0, -dy * 28, LV_ANIM_OFF); return; } }
        if (!smsInput_) { if (event.action == Action::Backspace) smsBack(); return; }
        if (letter) lv_textarea_add_char(smsInput_, event.character);
        else if (event.action == Action::Backspace) { if (*lv_textarea_get_text(smsInput_)) lv_textarea_del_char(smsInput_); else smsBack(); }
        else if (event.action == Action::Activate) phoneAct_ = PhoneAct::SmsSend;
        else if (event.action == Action::Move) { if (event.x < 0) lv_textarea_cursor_left(smsInput_); else if (event.x > 0) lv_textarea_cursor_right(smsInput_); }
        return;
    }
    if (smsView_ == SmsView::Pick) {
        if (letter && smsSearch_.size() < 40 && !(smsSearch_.empty() && event.character == ' ')) { smsSearch_ += char(event.character); smsShown_ = SmsView::Thread; buildSms(); return; }
        if (event.action == Action::Backspace) { if (smsSearch_.empty()) smsBack(); else { smsSearch_.pop_back(); smsShown_ = SmsView::Thread; buildSms(); } return; }
    } else if (letter && (event.character == 'n' || event.character == 'N')) { smsExecute(PhoneAct::SmsNew, 0); return; }
    else if (event.action == Action::Backspace) { pendingHome_ = true; return; }
    InputEvent moved = event; if (smsView_ == SmsView::List) wasdMovement(moved);
    moveItems(moved);
}
void Shell::tickSms() {
    if (phoneAct_ == PhoneAct::SmsNew || phoneAct_ == PhoneAct::SmsTo || phoneAct_ == PhoneAct::SmsSend || phoneAct_ == PhoneAct::OpenPhone) { const auto act = phoneAct_; phoneAct_ = PhoneAct::None; smsExecute(act, phoneArgument_); return; }
    if (phoneAct_ == PhoneAct::Back || phoneAct_ == PhoneAct::Dismiss || phoneAct_ == PhoneAct::DismissAll || phoneAct_ == PhoneAct::Reply || phoneAct_ == PhoneAct::Send) { const auto act = phoneAct_; phoneAct_ = PhoneAct::None; phoneExecute(act, phoneArgument_); return; }
    if (phoneInput_) return; // Typing goes on even when the link drops.
    if (!companion_ || phoneRevision_ == companion_->revision() || uint32_t(system_->now() - phoneBuilt_) < 300) return;
    if (smsView_ == SmsView::Thread) { companion_->readSms(smsNumber_); renderSmsLog(); } // The field and its text stay.
    else buildSms();
}
}
