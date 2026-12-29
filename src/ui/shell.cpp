#include "pda/shell.h"
#include "pda/ui_style.h"
#include "pda/ui_common.h"
#include "pda/datetime.h"
#include <algorithm>
#include <stdio.h>
#include <string.h>
namespace pda {
void Shell::begin(bool touchReady, System &system) {
    system_ = &system; touchReady_ = touchReady;
    if (!lookLoaded_) setLook("");
    focus_ = lv_group_create(); lv_group_set_wrap(focus_, false);
    lv_obj_t *screen = lv_scr_act();
    lv_obj_set_style_bg_color(screen, lv_color_hex(style::paper), 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(style::ink), 0);
    lv_obj_set_style_text_font(screen, &pda_font, 0);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    auto *bar = lv_obj_create(screen); lv_obj_remove_style_all(bar);
    lv_obj_set_pos(bar, 0, 0); lv_obj_set_size(bar, 320, style::headerHeight);
    lv_obj_set_style_text_color(bar, lv_color_white(), 0);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
    back_ = lv_btn_create(bar); lv_obj_remove_style_all(back_);
    lv_obj_set_pos(back_, 0, 0); lv_obj_set_size(back_, 36, style::headerHeight); lv_obj_set_ext_click_area(back_, 6);
    lv_obj_set_style_bg_color(back_, lv_color_black(), LV_STATE_PRESSED); lv_obj_set_style_bg_opa(back_, 60, LV_STATE_PRESSED);
    lv_obj_add_event_cb(back_, backClicked, LV_EVENT_CLICKED, this);
    auto *arrow = lv_label_create(back_); lv_label_set_text(arrow, LV_SYMBOL_LEFT); lv_obj_center(arrow);
    title_ = lv_label_create(bar); lv_label_set_long_mode(title_, LV_LABEL_LONG_DOT); lv_obj_set_height(title_, 18);
    time_ = lv_label_create(bar); lv_obj_set_pos(time_, 268, 7); lv_obj_set_width(time_, 44);
    lv_obj_set_style_text_font(time_, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_align(time_, LV_TEXT_ALIGN_RIGHT, 0); lv_label_set_text(time_, "--:--");
    battery_ = lv_label_create(bar); lv_obj_set_width(battery_, 72);
    lv_obj_set_style_text_font(battery_, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_align(battery_, LV_TEXT_ALIGN_RIGHT, 0); lv_label_set_text(battery_, "--%");
    homePhone_ = lv_label_create(bar); lv_obj_set_pos(homePhone_, 226, 6); lv_obj_set_style_text_font(homePhone_, &lv_font_montserrat_12, 0);
    lv_label_set_text(homePhone_, LV_SYMBOL_BLUETOOTH); lv_obj_add_flag(homePhone_, LV_OBJ_FLAG_HIDDEN);
    body_ = lv_obj_create(screen); lv_obj_set_style_radius(body_, 0, 0);
    lv_obj_set_style_bg_opa(body_, LV_OPA_TRANSP, 0); lv_obj_set_style_text_color(body_, lv_color_hex(style::ink), 0);
    lv_obj_set_style_text_font(body_, &pda_font, 0); lv_obj_set_style_border_width(body_, 0, 0);
    lv_obj_set_scroll_dir(body_, LV_DIR_VER);
    footer_ = lv_label_create(screen); lv_obj_set_pos(footer_, 0, style::footerTop); lv_obj_set_size(footer_, 320, 240 - style::footerTop);
    lv_label_set_long_mode(footer_, LV_LABEL_LONG_CLIP); lv_obj_set_style_text_font(footer_, &pda_font_small, 0);
    lv_obj_set_style_pad_hor(footer_, 8, 0); lv_obj_set_style_pad_top(footer_, 1, 0);
    lv_obj_set_style_text_color(footer_, lv_color_hex(style::muted), 0);
    lv_obj_set_style_bg_color(footer_, lv_color_hex(style::card), 0); lv_obj_set_style_bg_opa(footer_, LV_OPA_COVER, 0);
    lv_label_set_text(footer_, "");
    workspace_.reset(new Workspace(system, body_, footer_, focus_));
    if (updater_) workspace_->setVersion(updater_->version());
    const auto saved = system.state.session;
    if (!saved.home && saved.app >= 0 && size_t(saved.app) < appCount) showApp(apps[saved.app]);
    else showHome();
}
// Colors set once at the start; each screen sets its own when it is built.
void Shell::applyTheme() {
    int hour = 12; if (system_->clockValid()) hour = fromUtc(system_->utc(), system_->state.preferences.timezoneMinutes).hour;
    style::applyTheme(hour >= 18 || hour < 6);
    lv_obj_set_style_text_color(lv_scr_act(), lv_color_hex(style::ink), 0); lv_obj_set_style_text_color(body_, lv_color_hex(style::ink), 0);
    lv_obj_set_style_text_color(footer_, lv_color_hex(style::muted), 0); lv_obj_set_style_bg_color(footer_, lv_color_hex(style::card), 0);
}
void Shell::showApp(const AppInfo &app) {
    emojiColons_ = false; closeEmoji();
#ifdef PDA_CHAT
    leaveChat();
#endif
    leavePhone(); leaveSms(); leaveWeather();
    if (remote_.enable && current_ && current_->id == AppId::Bluetooth) remote_.enable(false);
    remoteStatus_ = nullptr;
    current_ = &app; diagnostic_ = nullptr; lv_label_set_text(title_, app.name);
    clearHome();
    style::accent() = style::appColor(app.id); applyTheme();
    lv_obj_add_flag(body_,LV_OBJ_FLAG_SCROLLABLE);
    layout(app.id==AppId::Map || (app.id==AppId::Games && system_->state.session.app==int8_t(app.id) && system_->state.session.document>=1 && system_->state.session.document<=games::count));
    auto &session = system_->state.session;
#ifdef PDA_CHAT
    if (app.id == AppId::Chat) {
        workspace_->leave(); lv_group_remove_all_objs(focus_); lv_obj_clean(body_);
        // Chat is transient. Never persist app=13 or chat text into legacy saves.
        if (!session.home) { session.home = true; system_->changed(true); }
        buildChat();
    }
    else
#endif
    if (app.id == AppId::Phone || app.id == AppId::Sms || app.id == AppId::Weather) {
        workspace_->leave(); lv_group_remove_all_objs(focus_); lv_obj_clean(body_);
        // Like the chat, never the app of a saved session.
        if (!session.home) { session.home = true; system_->changed(true); }
        if (app.id == AppId::Sms) enterSms(); else if (app.id == AppId::Weather) enterWeather(); else enterPhone();
    }
    else if (app.id == AppId::Bluetooth) {
        workspace_->leave(); lv_group_remove_all_objs(focus_); lv_obj_clean(body_);
        lv_obj_scroll_to_y(body_, 0, LV_ANIM_OFF);
        session.app = int8_t(app.id); session.home = false; session.view = 0; system_->changed(true);
        remoteTab_ = remoteMask_ = remoteSymbols_ = 0; remoteRebuild_ = false;
        remoteManaging_ = remoteForgetConfirm_ = false; remoteEditId_.clear(); remotePeerMessage_.clear();
        remotePeerAction_ = PeerAction::None;
        buildRemotePanel();
        if (remote_.enable) remote_.enable(true);
        refreshRemote();
    }
    else if (app.id != AppId::InputTest) workspace_->open(app.id, session.app == int8_t(app.id));
    else {
        workspace_->leave(); lv_group_remove_all_objs(focus_); lv_obj_clean(body_); lv_obj_scroll_to_y(body_, 0, LV_ANIM_OFF);
        session.app = int8_t(app.id); session.home = false; session.view = 0; system_->changed(true);
        diagnostic_ = lv_label_create(body_); lv_obj_set_width(diagnostic_, 296);
        lv_obj_set_pos(diagnostic_, 0, 34);
        lv_obj_set_style_text_font(diagnostic_, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_line_space(diagnostic_, 0, 0);
        const char *tabs[] = {"Bateria", "GPS", "Entradas"};
        for (unsigned i = 0; i < 3; ++i) {
            auto *tab = diagnosticTabs_[i] = lv_btn_create(body_); style::button(tab);
            lv_obj_set_pos(tab, i * 100, 0); lv_obj_set_size(tab, 96, 27);
            auto *name = lv_label_create(tab); lv_label_set_text(name, tabs[i]); lv_obj_center(name);
            lv_obj_add_event_cb(tab, diagnosticClicked, LV_EVENT_CLICKED, this);
        }
        batteryBar_ = lv_bar_create(body_); lv_obj_set_pos(batteryBar_, 0, 34); lv_obj_set_size(batteryBar_, 296, 8);
        lv_obj_set_style_bg_color(batteryBar_, lv_color_hex(style::line), LV_PART_MAIN);
        lv_obj_set_style_bg_color(batteryBar_, lv_color_hex(style::accent()), LV_PART_INDICATOR);
        selectDiagnostic(diagnosticTab_);
        lv_label_set_text(footer_, "1-3: abas  •  Segure a bola: voltar");
    }
}
void Shell::backClicked(lv_event_t *event) { static_cast<Shell *>(lv_event_get_user_data(event))->pendingBack_ = true; }
// One consistent gesture: close a dialog, leave a document, then reach the home.
void Shell::goBack() {
    if (emoji_) { closeEmoji(); return; }
    if (!current_) { handleHome({Action::Home, 0, 0, 0}); return; }
#ifdef PDA_CHAT
    if (current_->id == AppId::Chat) { pendingHome_ = true; return; }
#endif
    if (phoneOpen()) { if (!phoneBack()) pendingHome_ = true; return; }
    if (smsOpen()) { if (!smsBack()) pendingHome_ = true; return; }
    if (weatherOpen()) { pendingHome_ = true; return; }
    if (current_->id == AppId::Bluetooth) {
        if (remoteManaging_) handleRemotePeers({Action::Home, 0, 0, 0}); else pendingHome_ = true;
        return;
    }
    if (diagnostic_ || !workspace_->back()) pendingHome_ = true;
}
void Shell::alertClicked(lv_event_t *event) {
    auto *self = static_cast<Shell *>(lv_event_get_user_data(event)); self->system_->dismissNotification();
}
void Shell::handle(const InputEvent &input) {
    InputEvent event = input;
    ++events_; lastInput_ = system_->now();
#ifdef PDA_CHAT
    used_ = true;
#endif
    // Notifications consume input before an app can forward it to a remote host.
    if (alert_) { if (event.action == Action::Activate || event.action == Action::Home || event.action == Action::Backspace) system_->dismissNotification(); return; }
    if (call_) { handleCall(event); return; }
    if (update_) { handleUpdate(event); return; }
    if (emoji_) { handleEmoji(event); return; }
    if (emojiShortcut(event)) return;
#ifdef PDA_CHAT
    if (current_ && current_->id == AppId::Chat) {
        if (event.action == Action::Home) pendingHome_ = true;
        else handleChat(event);
        return;
    }
#endif
    if (current_ && current_->id == AppId::Bluetooth) {
        if (event.action == Action::Home && !event.character) pendingHome_ = true;
        else if (remoteManaging_) handleRemotePeers(event);
        else {
            // Factory keyboard's Shift+$ is byte 0x04; expose the missing '='.
            if (event.action == Action::ToggleNavigation) { event.action = Action::Text; event.character = '='; }
            if (event.character && remote_.key) sendRemoteCharacter(event.character);
            else if (remote_.input) remote_.input(event);
        }
        return;
    }
    if (event.action == Action::Home) { goBack(); return; }
    if (phoneOpen()) { handlePhone(event); return; }
    if (smsOpen()) { handleSms(event); return; }
    if (weatherOpen()) { handleWeather(event); return; }
    if (current_) {
        if (diagnostic_) {
            if (event.character >= '1' && event.character <= '3') selectDiagnostic(event.character - '1');
            else if (event.character == 'g' || event.character == 'G') selectDiagnostic(diagnosticTab_ == 1 ? 2 : 1);
            else if (event.character == 'b' || event.character == 'B') selectDiagnostic(0);
            else if (event.action == Action::Backspace) pendingHome_ = true;
            else if (event.action == Action::Next || event.action == Action::Activate) selectDiagnostic((diagnosticTab_ + 1) % 3);
            if (event.action == Action::Move) { lastX_ = event.x; lastY_ = event.y; }
            else if (event.character) lastKey_ = event.character;
            refreshDiagnostic();
        }
        else workspace_->handle(event);
        return;
    }
    handleHome(event);
}
void Shell::setTrackballStats(const TrackballStats &stats) { ball_ = stats; refreshDiagnostic(); }
void Shell::setGpsDiagnostic(const char *text) {
    snprintf(gpsText_, sizeof(gpsText_), "%s", text); refreshDiagnostic();
}
void Shell::diagnosticClicked(lv_event_t *event) {
    auto *self = static_cast<Shell *>(lv_event_get_user_data(event));
    for (unsigned i = 0; i < 3; ++i)
        if (self->diagnosticTabs_[i] == lv_event_get_target(event)) self->selectDiagnostic(i);
}
void Shell::selectDiagnostic(unsigned tab) {
    diagnosticTab_ = tab % 3;
    for (unsigned i = 0; i < 3; ++i) {
        style::chosen(diagnosticTabs_[i], i == diagnosticTab_);
    }
    lv_obj_set_pos(diagnostic_, 0, diagnosticTab_ == 0 ? 49 : 34);
    lv_obj_set_style_text_font(diagnostic_, diagnosticTab_ == 1 ? &lv_font_montserrat_12 : &pda_font, 0);
    refreshDiagnostic();
}
void Shell::setBatteryStats(const BatteryStats &stats) {
    batteryStats_ = stats;
    setBatteryPercent(stats.valid() ? stats.percent : -1);
    refreshDiagnostic();
}
void Shell::refreshDiagnostic() {
    if (!diagnostic_) return;
    if (diagnosticTab_ == 0 && batteryStats_.valid()) lv_obj_clear_flag(batteryBar_, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(batteryBar_, LV_OBJ_FLAG_HIDDEN);
    if (diagnosticTab_ == 0) {
        char text[512];
        const auto &b = batteryStats_;
        if (b.valid()) {
            lv_bar_set_value(batteryBar_, b.percent, LV_ANIM_OFF);
            snprintf(text, sizeof(text),
                "Carga estimada: %d%%\nTensão: %d.%03d V (%d mV)\nMín./máx.: %d.%03d / %d.%03d V\n%lu leituras desde boot | 10 s\nNível: %s (estimado por tensão)\nSaúde/ciclos/USB: não medidos",
                b.percent, b.millivolts / 1000, b.millivolts % 1000, b.millivolts,
                b.minimum / 1000, b.minimum % 1000, b.maximum / 1000, b.maximum % 1000,
                static_cast<unsigned long>(b.samples), b.percent <= 10 ? "crítico" : b.percent <= 20 ? "baixo" : "normal");
        } else snprintf(text, sizeof(text), "Bateria: leitura indisponível\nTensão e porcentagem: --\nNova leitura a cada 10 s.\n\nSaúde / desgaste: não medidos\nCiclos e carga USB: indisponíveis");
        if (strcmp(lv_label_get_text(diagnostic_), text)) lv_label_set_text(diagnostic_, text);
        return;
    }
    if (diagnosticTab_ == 1) {
        if (strcmp(lv_label_get_text(diagnostic_), gpsText_)) lv_label_set_text(diagnostic_, gpsText_);
        return;
    }
    char text[320];
    snprintf(text, sizeof(text),
        "Pulsos reais da bola\nEsq: %lu   Dir: %lu\nCima: %lu   Baixo: %lu\nGPIO1 (esq): %u\nEsq por polling: %lu\nÚltimo X: %d  Y: %d\nTecla: 0x%02X   Touch: %s",
        static_cast<unsigned long>(ball_.left), static_cast<unsigned long>(ball_.right),
        static_cast<unsigned long>(ball_.up), static_cast<unsigned long>(ball_.down), unsigned(ball_.levels & 1),
        static_cast<unsigned long>(ball_.polledLeft), lastX_, lastY_, lastKey_, touchReady_ ? "OK" : "ausente");
    if (strcmp(lv_label_get_text(diagnostic_), text)) lv_label_set_text(diagnostic_, text);
}
void Shell::setBatteryPercent(int percent) {
    char text[16] = "--%";
    if (percent >= 0) snprintf(text, sizeof(text), "%d%% %s", std::min(percent, 100),
        percent > 85 ? LV_SYMBOL_BATTERY_FULL : percent > 60 ? LV_SYMBOL_BATTERY_3 : percent > 35 ? LV_SYMBOL_BATTERY_2 : percent > 12 ? LV_SYMBOL_BATTERY_1 : LV_SYMBOL_BATTERY_EMPTY);
    if (battery_ && strcmp(lv_label_get_text(battery_), text)) lv_label_set_text(battery_, text);
}
void Shell::tick() {
    char clock[8] = "--:--";
    if (system_->clockValid()) {
        const auto local = fromUtc(system_->utc(), system_->state.preferences.timezoneMinutes);
        snprintf(clock, sizeof(clock), "%02d:%02d", local.hour, local.minute);
    }
    if (strcmp(lv_label_get_text(time_), clock)) lv_label_set_text(time_, clock);
    if (pendingBack_) { pendingBack_ = false; if (!alert_ && !call_ && !update_) goBack(); }
    if (pendingHome_) { pendingHome_ = false; pendingItem_ = -1; if (current_) { showHome(); system_->save(); } }
    else if (pendingFavorite_ >= 0) { const int item = pendingFavorite_; pendingFavorite_ = -1; if (!current_) toggleFavorite(size_t(item)); }
    else if (pendingItem_ >= 0) { const int item = pendingItem_; pendingItem_ = -1; if (!current_) openHomeItem(size_t(item)); }
    tickOverlays(); tickEmoji(); tickUpdate();
#ifdef PDA_CHAT
    morningSummary();
    if (current_ && current_->id == AppId::Chat) tickChat();
    else
#endif
    if (phoneOpen()) tickPhone();
    else if (smsOpen()) tickSms();
    else if (weatherOpen()) tickWeather();
    else
    if (current_ && current_->id == AppId::Bluetooth) {
        tickRemotePeers();
        if (remoteRebuild_) { if (remoteManaging_) buildRemotePeers(); else buildRemotePanel(); }
        else refreshRemote();
    }
    else if (current_ && !diagnostic_) {
        workspace_->tick();
        const bool full=current_ && (current_->id==AppId::Map || (current_->id==AppId::Games && system_->state.session.document>=1 && system_->state.session.document<=games::count));
        if(full!=immersive_) layout(full);
        if (workspace_->takeEmojiRequest()) openEmoji();
        if (workspace_->takeThemeRequest()) { applyTheme(); layout(immersive_); workspace_->redraw(); lookChanged_ = true; }
        if (workspace_->takeUpdateRequest()) openUpdate();
        const std::string number = workspace_->takeSmsRequest();
        if (!number.empty()) for (size_t i = 0; i < appCount; ++i) if (apps[i].id == AppId::Sms) { showApp(apps[i]); openSmsThread(phoneDigits(number)); return; }
        if (workspace_->takeDiagnosticRequest()) for (size_t i = 0; i < appCount; ++i) if (apps[i].id == AppId::InputTest) { showApp(apps[i]); return; }
        if(workspace_->takeHomeRequest()) { showHome(); system_->save(); }
    } else if (!current_) refreshHome();
    if (system_->notification().empty() && alert_) { lv_obj_del(alert_); alert_ = nullptr; }
    else if (alert_) {
        auto *text = lv_obj_get_child(alert_, 0);
        if (strcmp(lv_label_get_text(text), system_->notification().c_str())) lv_label_set_text(text, system_->notification().c_str());
    }
    else if (!system_->notification().empty() && !alert_) {
        alert_ = lv_obj_create(lv_layer_top()); lv_obj_remove_style_all(alert_); lv_obj_set_size(alert_, 284, 160); lv_obj_center(alert_);
        lv_obj_set_style_bg_color(alert_, lv_color_hex(style::surface), 0); lv_obj_set_style_bg_opa(alert_, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(alert_, 14, 0); lv_obj_set_style_pad_all(alert_, 14, 0);
        lv_obj_set_style_border_width(alert_, 3, 0); lv_obj_set_style_border_color(alert_, lv_color_hex(style::accent()), 0);
        lv_obj_set_style_text_font(alert_, &pda_font, 0); lv_obj_set_style_text_color(alert_, lv_color_hex(style::ink), 0);
        lv_obj_clear_flag(alert_, LV_OBJ_FLAG_SCROLLABLE);
        auto *text = lv_label_create(alert_); lv_obj_set_pos(text, 0, 28); lv_obj_set_width(text, 250); lv_label_set_text(text, system_->notification().c_str());
        auto *bell = lv_label_create(alert_); lv_label_set_text(bell, LV_SYMBOL_BELL "  Aviso"); lv_obj_set_style_text_font(bell, &pda_font_title, 0);
        lv_obj_set_style_text_color(bell, lv_color_hex(style::accentText()), 0);
        auto *ok = lv_btn_create(alert_); style::button(ok); style::primary(ok); lv_obj_set_size(ok, 120, 32); lv_obj_align(ok, LV_ALIGN_BOTTOM_MID, 0, 0);
        auto *textOk = lv_label_create(ok); lv_label_set_text(textOk, "OK"); lv_obj_center(textOk);
        lv_obj_add_event_cb(ok, alertClicked, LV_EVENT_CLICKED, this);
    }
}
}
