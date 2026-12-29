// A new system version: what the phone is doing, the progress and the restart.
#include "pda/shell.h"
#include "pda/ui_common.h"
#include "pda/ui_style.h"
#include <algorithm>
namespace pda {
namespace { constexpr uint32_t quietMs = 30000; }
void Shell::showMapInstall(int percent) {
    static lv_obj_t *box = nullptr, *bar = nullptr;
    if (!box) {
        box = lv_obj_create(lv_layer_top()); lv_obj_remove_style_all(box); lv_obj_set_size(box, 320, 240);
        lv_obj_set_style_bg_color(box, lv_color_hex(style::surface), 0); lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
        auto line = [&](const char *text, const lv_font_t *font, int y, uint32_t color) {
            auto *label = lv_label_create(box); lv_obj_set_pos(label, 20, y); lv_obj_set_width(label, 280); lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_style_text_font(label, font, 0); lv_obj_set_style_text_color(label, lv_color_hex(color), 0); lv_label_set_text(label, text);
        };
        line("Instalando o mapa novo", &pda_font_title, 72, style::ink);
        line("Se desligar, continua ao ligar.", &pda_font, 142, style::muted);
        bar = lv_bar_create(box); lv_obj_set_pos(bar, 40, 114); lv_obj_set_size(bar, 240, 12); lv_bar_set_range(bar, 0, 100);
        lv_obj_set_style_bg_color(bar, lv_color_hex(style::card), 0); lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0); lv_obj_set_style_radius(bar, 6, 0);
        lv_obj_set_style_bg_color(bar, lv_color_hex(style::selected), LV_PART_INDICATOR); lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR); lv_obj_set_style_radius(bar, 6, LV_PART_INDICATOR);
    }
    lv_bar_set_value(bar, percent, LV_ANIM_OFF); lv_refr_now(nullptr);
    if (percent >= 100) { lv_obj_del(box); box = bar = nullptr; }
}
void Shell::updateClicked(lv_event_t *event) {
    auto *self = static_cast<Shell *>(lv_event_get_user_data(event));
    self->updateAct_ = lv_event_get_target(event) == self->updateButtons_[1] ? UpdateAct::Restart : UpdateAct::Close;
}
void Shell::openUpdate() {
    if (!updater_) return;
    if (companion_ && updater_->state() != Updater::State::Ready) companion_->checkUpdate();
    updateLater_ = false; updateChoice_ = 1; buildUpdate();
}
void Shell::closeUpdate() {
    if (update_) lv_obj_del(update_);
    update_ = updateText_ = updateBar_ = nullptr; updateButtons_[0] = updateButtons_[1] = nullptr;
}
void Shell::selectUpdate(int choice) {
    updateChoice_ = updateButtons_[1] ? std::max(0, std::min(1, choice)) : 0;
    for (int i = 0; i < 2; ++i) if (updateButtons_[i]) {
        lv_obj_set_style_border_width(updateButtons_[i], i == updateChoice_ ? 3 : 1, 0);
        lv_obj_set_style_border_color(updateButtons_[i], lv_color_hex(i == updateChoice_ ? style::ink : style::line), 0);
    }
}
void Shell::buildUpdate() {
    const int choice = updateChoice_; closeUpdate();
    const auto state = updateShown_ = updater_->state();
    update_ = lv_obj_create(lv_layer_top()); lv_obj_remove_style_all(update_); lv_obj_set_size(update_, 296, 172); lv_obj_center(update_);
    lv_obj_set_style_bg_color(update_, lv_color_hex(style::surface), 0); lv_obj_set_style_bg_opa(update_, LV_OPA_COVER, 0); lv_obj_set_style_radius(update_, 14, 0);
    lv_obj_set_style_border_width(update_, 3, 0); lv_obj_set_style_border_color(update_, lv_color_hex(style::selected), 0); lv_obj_clear_flag(update_, LV_OBJ_FLAG_SCROLLABLE);
    auto line = [&](const std::string &text, const lv_font_t *font, int y, uint32_t color) {
        auto *label = lv_label_create(update_); lv_obj_set_pos(label, 14, y); lv_obj_set_width(label, 262); lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_font(label, font, 0); lv_obj_set_style_text_color(label, lv_color_hex(color), 0); lv_label_set_text(label, text.c_str()); return label;
    };
    const bool ready = state == Updater::State::Ready, receiving = state == Updater::State::Receiving;
    const bool map = updater_->isMap() && (ready || receiving);
    line(ready ? map ? "Mapa novo pronto" : "Versão nova pronta" : map ? "Atualizar o mapa" : "Atualizar o sistema", &pda_font_title, 10, style::accentText(style::selected));
    std::string text = "Versão " + updater_->version() + "\n";
    if (ready && map) text = "Reiniciar instala o mapa, com o progresso na tela. Seus dados ficam. Também vale na próxima vez que ligar.";
    else if (ready) text = updater_->incoming() + "\nReiniciar leva alguns segundos e seus dados ficam. Também vale na próxima vez que ligar.";
    else if (receiving) text += "Você pode continuar usando.";
    else if (state == Updater::State::Asking) text += "Procurando pelo celular…";
    else if (state == Updater::State::Result) text += updater_->text();
    else text += "A versão nova chega pelo celular. Deixe-o por perto, com a conexão ligada no app Celular.";
    line(text, &pda_font, 40, style::ink);
    if (receiving) {
        updateText_ = line("", &pda_font_bold, 84, style::ink);
        updateBar_ = lv_bar_create(update_); lv_obj_set_pos(updateBar_, 14, 108); lv_obj_set_size(updateBar_, 262, 10); lv_bar_set_range(updateBar_, 0, 100);
        lv_obj_set_style_bg_color(updateBar_, lv_color_hex(style::card), 0); lv_obj_set_style_bg_color(updateBar_, lv_color_hex(style::selected), LV_PART_INDICATOR);
        lv_obj_set_style_radius(updateBar_, 5, 0); lv_obj_set_style_radius(updateBar_, 5, LV_PART_INDICATOR);
    }
    const char *names[] = {ready ? "Depois" : receiving ? "Continuar usando" : "Fechar", "Reiniciar"};
    for (int i = 0; i < (ready ? 2 : 1); ++i) {
        auto *button = updateButtons_[i] = lv_btn_create(update_); style::button(button); lv_obj_set_size(button, ready ? 126 : 180, 32);
        lv_obj_align(button, ready ? (i ? LV_ALIGN_BOTTOM_RIGHT : LV_ALIGN_BOTTOM_LEFT) : LV_ALIGN_BOTTOM_MID, ready ? (i ? -10 : 10) : 0, -9);
        if (i) { lv_obj_set_style_bg_color(button, lv_color_hex(style::selected), 0); lv_obj_set_style_text_color(button, lv_color_white(), 0); }
        auto *label = lv_label_create(button); lv_label_set_text(label, names[i]); lv_obj_center(label);
        lv_obj_add_event_cb(button, updateClicked, LV_EVENT_CLICKED, this);
    }
    selectUpdate(choice);
}
void Shell::handleUpdate(const InputEvent &event) {
    // Letters are ignored: it may open in the middle of a word.
    if (event.action == Action::Move && (event.x || event.y)) selectUpdate(event.x + event.y > 0 ? 1 : 0);
    else if (event.action == Action::Next) selectUpdate(1 - updateChoice_);
    else if (event.action == Action::Activate) updateAct_ = updateChoice_ ? UpdateAct::Restart : UpdateAct::Close;
    else if (event.action == Action::Backspace || event.action == Action::Home) updateAct_ = UpdateAct::Close;
}
void Shell::tickUpdate() {
    if (!updater_) return;
    const auto act = updateAct_; updateAct_ = UpdateAct::None;
    const bool ready = updater_->state() == Updater::State::Ready;
    if (update_ && act != UpdateAct::None) {
        if (act == UpdateAct::Restart && ready) restart_ = true;
        else if (ready) updateLater_ = true;
        closeUpdate(); updater_->clear();
    }
    if (updater_->state() == Updater::State::Result && !updater_->asked()) updater_->clear(); // Nobody was waiting for it.
    const auto state = updater_->state();
    if (update_ && state != updateShown_) { if (state == Updater::State::Ready) updateChoice_ = 1; buildUpdate(); }
    if (ready && !updateLater_ && !restart_) {
        // By itself only while nobody is using the device and nothing is running.
        const uint32_t quiet = std::min(uint32_t(system_->now() - lastInput_), lv_disp_get_inactive_time(nullptr));
        const bool busy = alert_ || call_ || system_->state.timerRunning || system_->state.stopwatchRunning || (current_ && current_->id == AppId::Bluetooth);
        if (quiet >= quietMs && !busy) restart_ = true;
        else if (!update_ && !busy && !emoji_) { updateChoice_ = 0; buildUpdate(); }
    }
    const bool receiving = state == Updater::State::Receiving; const std::string percent = std::to_string(updater_->percent()) + "%";
    if (update_ && receiving && updateBar_) {
        ui::setText(updateText_, "Recebendo " + updater_->incoming() + "  " + percent);
        if (lv_bar_get_value(updateBar_) != updater_->percent()) lv_bar_set_value(updateBar_, updater_->percent(), LV_ANIM_OFF);
    }
    // Received in the background: a small mark in the corner.
    if (receiving && !update_) {
        if (!updatePill_) {
            updatePill_ = lv_label_create(lv_layer_top()); lv_obj_set_style_text_font(updatePill_, &lv_font_montserrat_12, 0);
            lv_obj_set_style_text_color(updatePill_, lv_color_white(), 0); lv_obj_set_style_bg_color(updatePill_, lv_color_hex(style::selected), 0);
            lv_obj_set_style_bg_opa(updatePill_, LV_OPA_COVER, 0); lv_obj_set_style_radius(updatePill_, 8, 0); lv_obj_set_style_pad_hor(updatePill_, 7, 0); lv_obj_set_style_pad_ver(updatePill_, 1, 0);
        }
        ui::setText(updatePill_, LV_SYMBOL_DOWNLOAD " " + percent); lv_obj_align(updatePill_, LV_ALIGN_BOTTOM_RIGHT, -3, -2);
    } else if (updatePill_) { lv_obj_del(updatePill_); updatePill_ = nullptr; }
}
}
