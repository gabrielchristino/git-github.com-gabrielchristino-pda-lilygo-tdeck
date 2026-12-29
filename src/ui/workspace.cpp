#include "pda/workspace.h"
#include "pda/ui_style.h"
#include "pda/ui_common.h"
#include "pda/datetime.h"
#include "pda/more_games.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <stdio.h>

namespace pda {
Workspace::Workspace(System &system, lv_obj_t *body, lv_obj_t *footer, lv_group_t *focus)
    : sys_(system), body_(body), footer_(footer), focus_(focus) {}
Workspace::~Workspace() = default;

lv_obj_t *Workspace::label(lv_obj_t *parent, const std::string &text, int x, int y, int width) {
    auto *object = lv_label_create(parent);
    lv_obj_set_pos(object, x, y); lv_obj_set_width(object, width);
    lv_obj_set_style_text_color(object, lv_color_hex(style::ink), 0);
    lv_obj_set_style_text_font(object, &pda_font, 0);
    lv_label_set_text(object, text.c_str());
    return object;
}
lv_obj_t *Workspace::button(lv_obj_t *parent, const std::string &text, int x, int y, int width, Command command, int argument, int height) {
    auto *object = lv_btn_create(parent);
    style::button(object);
    lv_obj_set_pos(object, x, y); lv_obj_set_size(object, width, height);
    lv_obj_set_style_pad_all(object, 2, 0);
    tags_.push_back({command, argument});
    lv_obj_set_user_data(object, &tags_.back());
    lv_obj_add_event_cb(object, clicked, LV_EVENT_CLICKED, this);
    auto *textObject = lv_label_create(object); lv_obj_set_size(textObject, width - 6, 18);
    lv_obj_set_style_text_align(textObject, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(textObject, LV_LABEL_LONG_DOT); lv_label_set_text(textObject, text.c_str()); lv_obj_center(textObject);
    lv_group_add_obj(focus_, object); focusables_.push_back(object);
    return object;
}
// List card: colored badge, bold title and one line of detail.
lv_obj_t *Workspace::row(lv_obj_t *parent, const std::string &title, const std::string &detail, int y, Command command, int argument, const std::string &badge, uint32_t color, int height) {
    auto *object = lv_btn_create(parent); style::button(object);
    const int width = lv_obj_get_style_width(parent, 0) - lv_obj_get_style_pad_left(parent, 0) * 2 - (parent == body_ ? 0 : 6);
    lv_obj_set_pos(object, 0, y); lv_obj_set_size(object, width, height); lv_obj_set_style_radius(object, 9, 0);
    tags_.push_back({command, argument}); lv_obj_set_user_data(object, &tags_.back());
    lv_obj_add_event_cb(object, clicked, LV_EVENT_CLICKED, this);
    const bool hour = badge.size() > 4; // "09:30" or "dia todo", beside a strip of its color.
    const int left = badge.empty() ? 10 : hour ? 66 : 42;
    auto line = [&](const std::string &value, const lv_font_t *font, int top) {
        auto *text = lv_label_create(object); lv_obj_set_pos(text, left, top); lv_obj_set_size(text, width - left - 10, font->line_height);
        lv_label_set_long_mode(text, LV_LABEL_LONG_DOT); lv_obj_set_style_text_font(text, font, 0);
        lv_label_set_text(text, value.c_str()); return text;
    };
    line(title, &pda_font_bold, detail.empty() ? (height - 20) / 2 : (height - 36) / 2 + 1);
    if (!detail.empty()) lv_obj_set_style_text_opa(line(detail, &pda_font_small, (height - 36) / 2 + 18), 190, 0);
    if (hour) {
        auto *strip = lv_obj_create(object); lv_obj_remove_style_all(strip); lv_obj_set_pos(strip, 6, 6); lv_obj_set_size(strip, 4, height - 14); lv_obj_set_style_radius(strip, 2, 0);
        lv_obj_set_style_bg_opa(strip, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(strip, lv_color_hex(color), 0); lv_obj_clear_flag(strip, LV_OBJ_FLAG_CLICKABLE);
        const lv_font_t *font = badge.size() > 5 ? &pda_font_small : &pda_font_bold; auto *mark = lv_label_create(object); lv_obj_set_pos(mark, 15, (height - 2 - font->line_height) / 2);
        lv_obj_set_width(mark, 46); lv_obj_set_style_text_font(mark, font, 0); lv_label_set_text(mark, badge.c_str());
    } else if (!badge.empty()) ui::badge(object, badge, color, 7, (height - 30) / 2);
    lv_group_add_obj(focus_, object); focusables_.push_back(object); return object;
}
void Workspace::wire(lv_obj_t *object, Command command, int argument) {
    tags_.push_back({command, argument}); lv_obj_set_user_data(object, &tags_.back());
    lv_obj_add_event_cb(object, clicked, LV_EVENT_CLICKED, this); lv_group_add_obj(focus_, object); focusables_.push_back(object);
}
lv_obj_t *Workspace::toggle(const std::string &title, bool on, int y, Command command, const std::string &badge, uint32_t color) {
    auto *object = row(body_, title, "", y, command, 0, badge, color, 36);
    sliding(object, on); return object;
}
void Workspace::sliding(lv_obj_t *object, bool on) {
    auto *track = lv_obj_create(object); lv_obj_remove_style_all(track);
    lv_obj_set_size(track, 38, 20); lv_obj_align(track, LV_ALIGN_RIGHT_MID, -8, 0);
    lv_obj_set_style_radius(track, 10, 0); lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(track, lv_color_hex(on ? 0x2BA35C : 0xA8B2C6), 0); lv_obj_clear_flag(track, LV_OBJ_FLAG_CLICKABLE);
    auto *thumb = lv_obj_create(track); lv_obj_remove_style_all(thumb);
    lv_obj_set_pos(thumb, on ? 20 : 2, 2); lv_obj_set_size(thumb, 16, 16); lv_obj_set_style_radius(thumb, 8, 0);
    lv_obj_set_style_bg_opa(thumb, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(thumb, lv_color_white(), 0); lv_obj_clear_flag(thumb, LV_OBJ_FLAG_CLICKABLE);
}
void Workspace::clicked(lv_event_t *event) {
    auto *self = static_cast<Workspace *>(lv_event_get_user_data(event));
    const auto *tag = static_cast<ButtonTag *>(lv_obj_get_user_data(lv_event_get_target(event)));
    if (tag) { self->pending_ = tag->command; self->argument_ = tag->argument; }
}
void Workspace::clear() {
    lv_group_remove_all_objs(focus_); lv_obj_clean(body_);
    lv_obj_scroll_to_y(body_, 0, LV_ANIM_OFF);
    lv_obj_set_style_pad_all(body_, 6, 0);
    lv_obj_set_scroll_dir(body_, LV_DIR_VER);
    thumbnailImages_.clear(); thumbnails_.clear(); countdown_ = nullptr;
    fields_.clear(); multiline_.clear(); focusables_.clear(); tags_.clear();
    canvas_ = cursor_ = clockLabel_ = stopwatchLabel_ = timerLabel_ = dateLabel_ = answer_ = nullptr;
    mapCanvas_ = nullptr;
    mapQueryLabel_ = nullptr;
    mapPanel_ = mapMenuButton_ = mapNamesButton_ = nullptr;
    editing_ = false; cursorNavigation_ = false; form_ = Form::None; touchDrawing_ = false;
}
void Workspace::markSession(bool urgent) {
    auto *focused = lv_group_get_focused(focus_);
    const auto found = std::find(focusables_.begin(), focusables_.end(), focused);
    if (found != focusables_.end() && modal_ == Modal::None) sys_.state.session.selected = int16_t(found - focusables_.begin());
    sys_.changed(urgent);
}
void Workspace::open(AppId app, bool resume) {
    app_ = app; modal_ = Modal::None; pending_ = Command::None; search_.clear(); searchEditing_ = true;
    homeRequested_=false; clockTab_ = 0;
    if(app==AppId::Map) { mapControlsVisible_=false; contentFocus_=true; mapMoving_=false; mapSearchOpen_=false; mapApproximate_=false; }
    auto &session = sys_.state.session;
    if (!resume) {
        session.document = 0; session.selected = 0; session.field = 0; session.caret = 0;
        session.editing = false; session.form = 0; session.draft.clear();
        session.view = app == AppId::Calendar ? 2 : app == AppId::Clock ? 5 : app == AppId::Calculator ? 6 : app == AppId::Settings ? 7 : app == AppId::Games ? 8 : 0;
        if (app == AppId::Calendar && sys_.clockValid()) session.day = dateKey(fromUtc(sys_.utc(), sys_.state.preferences.timezoneMinutes));
    }
    // Restore persisted coordinates only on entry, preserving live GPS follow
    // and position when dialogs or search rebuild the map screen.
    if (app == AppId::Map) mapRestore();
    session.app = int8_t(app); session.home = false; pauseSnake(); lastGameStep_=sys_.now(); sys_.changed(true); render();
}
void Workspace::render() {
    rendering_ = true; clear(); revision_ = sys_.revision();
    auto &v = sys_.state.session;
    if (v.view == 1 && v.form > 0 && v.form <= uint8_t(Form::Alarm)) editor(Form(v.form), true);
    else if (app_ == AppId::Calendar && v.view == 2) calendar();
    else if (app_ == AppId::Clock && v.view) clock();
    else if (app_ == AppId::Calculator) calculator();
    else if (app_ == AppId::Settings) settings();
    else if (app_ == AppId::Games) gameScreen();
    else if (app_ == AppId::Map) mapScreen();
    else if (app_ == AppId::Draw && v.view == 3 && findById(sys_.state.sketches, v.document)) canvas();
    else if (app_ == AppId::Sheet && v.view == 4 && findById(sys_.state.sheets, v.document)) grid();
    else { v.view = 0; list(); }
    lv_obj_update_layout(body_);
    if (app_!=AppId::Map && !editing_ && !focusables_.empty()) {
        const int selected = std::min<int>(std::max<int>(0, v.selected), int(focusables_.size()) - 1);
        lv_group_focus_obj(focusables_[selected]); lv_obj_scroll_to_view(focusables_[selected], LV_ANIM_OFF);
        // Boards take the keys directly, so no toolbar button should look active.
        if (app_ == AppId::Games && v.document) lv_obj_clear_state(focusables_[selected], LV_STATE_FOCUSED);
    }
    rendering_ = false; refreshFooter();
}
void Workspace::checkpoint() {
    if (!fields_.empty() && modal_ == Modal::None) syncFields();
    if (editing_ && field_ < fields_.size()) {
        sys_.state.session.caret = lv_textarea_get_cursor_pos(fields_[field_]);
        sys_.state.session.field = uint8_t(field_);
    }
}
void Workspace::leave() {
    pauseSnake();
    checkpoint(); fields_.clear(); focusables_.clear(); multiline_.clear();
    canvas_ = cursor_ = clockLabel_ = stopwatchLabel_ = timerLabel_ = dateLabel_ = answer_ = nullptr;
    mapCanvas_ = nullptr;
    mapQueryLabel_ = nullptr;
    mapPanel_ = mapMenuButton_ = mapNamesButton_ = nullptr;
    homeRequested_=false; countdown_ = nullptr;
    pending_ = Command::None; editing_ = false; modal_ = Modal::None;
}
void Workspace::moveFocus(int delta) {
    if (delta > 0) lv_group_focus_next(focus_); else lv_group_focus_prev(focus_);
    auto *focused = lv_group_get_focused(focus_);
    if (focused) lv_obj_scroll_to_view(focused, LV_ANIM_OFF);
    markSession();
}
// Ball and WASD follow the screen geometry; the edge scrolls remaining content.
void Workspace::navigate(const InputEvent &event) {
    int dx, dy; ui::direction(event, dx, dy);
    auto *next = ui::neighbor(focusables_, lv_group_get_focused(focus_), dx, dy);
    if (next) { lv_group_focus_obj(next); lv_obj_scroll_to_view_recursive(next, LV_ANIM_OFF); markSession(); }
    else if (dy) lv_obj_scroll_by_bounded(body_, 0, -dy * 30, LV_ANIM_OFF);
}
bool Workspace::back() {
    auto &v = sys_.state.session;
    if (modal_ != Modal::None) {
        if (modal_ == Modal::Notification) sys_.dismissNotification();
        modal_ = Modal::None; render(); return true;
    }
    if (app_ == AppId::Map) {
        if (mapSearchOpen_) { mapCommand(Command::MapSearchBack); return true; }
        if (mapControlsVisible_) { mapControls(false); return true; }
        return false;
    }
    if (app_ == AppId::Games) { if (!v.document) return false; execute(Command::GameMenu, 0); return true; }
    checkpoint();
    if (v.view == 1 && app_ != AppId::Calculator) {
        // A valid appointment is kept; an incomplete one stays as a visible draft.
        if ((form_ == Form::Event || form_ == Form::Alarm) && saveForm(true)) return true;
        const Form form = form_;
        v.form = 0; v.editing = false; v.selected = 0; v.draft.clear();
        v.view = form == Form::Clock || form == Form::Timer ? 5 : form == Form::Settings ? 7 :
            form == Form::Cell ? 4 : form == Form::Rename ? (app_ == AppId::Draw ? 3 : 4) : 0;
    } else if (v.view == 3 || v.view == 4) { v.view = 0; v.selected = 0; }
    else if (v.view == 0 && !search_.empty()) { search_.clear(); v.selected = 0; render(); return true; }
    else if (v.view == 0 && app_ == AppId::Calendar) { v.view = 2; v.selected = 0; }
    else if (v.view == 0 && app_ == AppId::Clock) { v.view = 5; v.selected = 0; }
    else return false;
    sys_.changed(true); render(); return true;
}
void Workspace::openDocument(uint32_t id) { modal_ = Modal::None; openItem(id); }
void Workspace::quickNote(const std::string &text) {
    auto &s = sys_.state;
    if (s.notes.size() >= limits::notes) { message("Limite de itens atingido. Exporte e remova um item para criar outro."); return; }
    const uint32_t id = s.allocateId(); if (!id) { message("Limite de identificadores atingido."); return; }
    Note note; note.id = id; note.title = ui::firstLine(text, 40); note.text = text; s.notes.push_back(note);
    openItem(id);
}
void Workspace::handle(const InputEvent &input) {
    InputEvent event = input;
    if (event.action == Action::Home) return;
    if (modal_ != Modal::None) {
        wasdMovement(event);
        if (event.action == Action::Move) {
            navigate(event);
        }
        else if (event.action == Action::Next) moveFocus(1);
        else if (event.action == Action::Activate) {
            auto *focused = lv_group_get_focused(focus_); if (focused) lv_event_send(focused, LV_EVENT_CLICKED, nullptr);
        } else if (event.action == Action::Backspace || (modal_ == Modal::Menu && event.action == Action::Text && event.character == 'm')) { pending_ = Command::Cancel; }
        return;
    }
    auto &v = sys_.state.session;
    if(app_==AppId::Map) { mapHandle(event); return; }
    if (app_ == AppId::Games && v.view == 8) {
        if (v.document) { gameHandle(event); return; }
        if (event.action == Action::Text && event.character >= '0' && event.character <= '9') {
            pending_ = Command::GameSelect; argument_ = event.character=='0'?9:event.character-'1'; return;
        }
    }
    if (event.action == Action::ToggleNavigation) {
        if (editing_) cursorNavigation_ = !cursorNavigation_;
        else if (v.view == 0) searchEditing_ = !searchEditing_;
        refreshFooter(); return;
    }
    if ((canvas_ || v.view == 4) && event.action == Action::Text && event.character == 'm') { pending_ = Command::More; return; }
    if (canvas_ && event.action == Action::Text && event.character == 'b') { pending_ = Command::Eraser; return; }
    if (v.view == 5 && event.action == Action::Text && event.character >= '1' && event.character <= '4') {
        if (event.character == '2') pending_ = Command::Alarms; else { pending_ = Command::ClockTab; argument_ = event.character == '1' ? 0 : event.character - '2'; }
        return;
    }
    if (v.view == 2 && event.action == Action::Text && event.character == 'm') {
        contentFocus_ = !contentFocus_;
        if (!contentFocus_ && !focusables_.empty()) lv_group_focus_obj(focusables_[0]);
        else render();
        refreshFooter(); return;
    }
    // Calendar shortcuts, BlackBerry style: N creates an event, H returns to today.
    if (v.view == 2 && event.action == Action::Text && (event.character == 'n' || event.character == 'h')) {
        pending_ = event.character == 'n' ? Command::NewItem : Command::CalToday; return;
    }
    if ((editing_ && cursorNavigation_) || (!editing_ && !(v.view == 0 && searchEditing_))) wasdMovement(event);
    if (app_ == AppId::Sheet && v.view == 4 && contentFocus_ && event.action == Action::Text && event.character >= 32 && event.character < 127) {
        editor(Form::Cell, false);
        if (!fields_.empty()) { lv_textarea_set_text(fields_[0], ""); insert(std::string(1, char(event.character))); }
        return;
    }
    if (canvas_ && contentFocus_ && event.action == Action::Move) {
        const int x = std::max(0, std::min(limits::sketchWidth - 1, int(v.x) + std::max(-12, std::min(12, int(event.x))) * 2));
        const int y = std::max(0, std::min(limits::sketchHeight - 1, int(v.y) + std::max(-12, std::min(12, int(event.y))) * 2));
        drawLine(x, y); return;
    }
    if (canvas_ && event.action == Action::Activate && lv_group_get_focused(focus_) == canvas_) {
        pending_ = Command::Pen; return;
    }
    if (app_ == AppId::Calendar && v.view == 2 && contentFocus_ && event.action == Action::Move) {
        int dx, dy; ui::direction(event, dx, dy); const int delta = dy * 7 + dx;
        v.day = dateKey(addDays(fromDateKey(v.day), delta)); v.selected = 0; markSession(); render(); return;
    }
    if (app_ == AppId::Sheet && v.view == 4 && contentFocus_ && event.action == Action::Move) {
        int dx, dy; ui::direction(event, dx, dy);
        v.row = int16_t(std::max(0, std::min(limits::rows - 1, int(v.row) + dy)));
        v.column = int16_t(std::max(0, std::min(limits::columns - 1, int(v.column) + dx)));
        v.selected = 0; markSession(); render(); return;
    }
    if (editing_ && field_ < fields_.size()) {
        auto *field = fields_[field_];
        if (event.action == Action::Text && !cursorNavigation_ && event.character >= 32 && event.character < 127) insert(std::string(1, char(event.character)));
        else if (event.action == Action::Backspace) lv_textarea_del_char(field);
        else if (event.action == Action::Move) {
            if (event.x < 0) lv_textarea_cursor_left(field); else if (event.x > 0) lv_textarea_cursor_right(field);
            if (event.y < 0) lv_textarea_cursor_up(field); else if (event.y > 0) lv_textarea_cursor_down(field);
        } else if (event.action == Action::Activate) {
            if (event.character && multiline_[field_] && !cursorNavigation_) lv_textarea_add_text(field, "\n");
            else {
                editing_ = false; cursorNavigation_ = false; v.editing = false; lv_obj_clear_state(field, LV_STATE_EDITED);
                if (form_ == Form::Calculator) pending_ = Command::SaveForm;
                else if (form_ == Form::Cell && event.character) pending_ = Command::SaveForm;
                else moveFocus(1);
            }
        } else if (event.action == Action::Next) {
            editing_ = false; cursorNavigation_ = false; v.editing = false; lv_obj_clear_state(field, LV_STATE_EDITED); moveFocus(1);
        }
        checkpoint(); markSession(); refreshFooter(); return;
    }
    if (event.action == Action::Move) navigate(event);
    else if (event.action == Action::Next) moveFocus(1);
    else if (event.action == Action::Activate) {
        auto *focused = lv_group_get_focused(focus_); if (focused) lv_event_send(focused, LV_EVENT_CLICKED, nullptr);
    } else if (event.action == Action::Text && event.character >= 32 && event.character < 127) {
        auto *focused = lv_group_get_focused(focus_);
        const auto found = std::find(fields_.begin(), fields_.end(), focused);
        if (found != fields_.end()) { fieldFocus(size_t(found - fields_.begin()), true); insert(std::string(1, char(event.character))); }
        else if (v.view == 0) { searchEditing_ = true; search_ += char(event.character); v.selected = app_ == AppId::Calendar ? 2 : 1; render(); }
    } else if (event.action == Action::Backspace) {
        const auto found = std::find(fields_.begin(), fields_.end(), lv_group_get_focused(focus_));
        if (found != fields_.end()) { fieldFocus(size_t(found - fields_.begin()), true); lv_textarea_del_char(fields_[field_]); checkpoint(); }
        else if (v.view == 0 && !search_.empty()) { search_.pop_back(); v.selected = search_.empty() ? 0 : app_ == AppId::Calendar ? 2 : 1; render(); }
        else if (!back()) homeRequested_ = true;
    }
}
void Workspace::tick() {
    if (pending_ != Command::None) {
        const Command command = pending_; const int argument = argument_; pending_ = Command::None;
        checkpoint(); execute(command, argument);
    }
    // The phone changed the data behind this list.
    if (revision_ != sys_.revision() && modal_ == Modal::None && (sys_.state.session.view == 0 || sys_.state.session.view == 2 || sys_.state.session.view == 7) && app_ != AppId::Map && app_ != AppId::Games) render();
    if (countdown_ && uint32_t(sys_.now() - lastClock_) >= 1000) { lastClock_ = sys_.now(); refreshCountdown(); }
    if ((clockLabel_ || stopwatchLabel_ || timerLabel_) && uint32_t(sys_.now() - lastClock_) >= 200) { lastClock_ = sys_.now(); refreshClock(); }
    if(mapCanvas_ && mapGpsRevision_!=maps::gps().revision) {
        mapGpsRevision_=maps::gps().revision;
        if(mapView_.follow) mapView_.followGps();
        lv_obj_invalidate(mapCanvas_);
    }
    if(mapCanvas_ && mapMoving_ && uint32_t(sys_.now()-mapLastMotion_)>=350) {
        mapMoving_=false; lv_obj_invalidate(mapCanvas_);
    }
    if(app_==AppId::Games&&sys_.state.session.document==7&&modal_==Modal::None) {
        auto &g=sys_.state.games.slots[6];
        if(!sys_.notification().empty()&&!g.undoStatus) { pauseSnake(); render(); }
        const uint32_t interval=std::max(120,350-int(std::min(28u,g.score))*8);
        if(uint32_t(sys_.now()-lastGameStep_)>=interval) {
            lastGameStep_=sys_.now();
            if(games::snakeStep(g)) { sys_.changed(); render(); }
        }
    }
    refreshFooter();
}
void Workspace::refreshFooter() {
    std::string text;
    const auto &v = sys_.state.session;
    if (modal_ != Modal::None) text = "Enter: escolher  •  Segure a bola: voltar";
    else if(app_==AppId::Map) text = contentFocus_ ? "WASD: mover  •  I/O: zoom  •  F: GPS" : "M: mapa  •  Enter: escolher";
    else if (!sys_.store.ready()) text = "SEM SALVAR: abra Ajustes";
    else if (!sys_.store.error().empty()) text = "ERRO ao salvar: abra Ajustes";
    else if (app_ == AppId::Games) {
        if (!v.document) text = "1-9, 0: jogar direto";
        else if (v.document == 5) text = "A-Z: tentar  •  Enter: jogos";
        else if (v.document == 4) text = "1-9: número  •  H: dica  •  M: jogos";
        else text = "WASD: mover  •  Enter: ação  •  M: jogos";
    }
    else if (editing_) text = cursorNavigation_ ? "WASD move o cursor  •  Shift+$: escrever" : form_ == Form::Calculator ? "Enter: calcular  •  Shift+$: cursor" : multiline_[field_] ? "Clique na bola: concluir  •  Shift+$: cursor" : "Enter: próximo  •  Shift+$: cursor";
    else if (v.view == 2) text = contentFocus_ ? "Enter: dia  •  N: novo  •  H: hoje  •  M: menu" : "M: voltar aos dias";
    else if (canvas_ || v.view == 4) text = contentFocus_ ? (canvas_ ? "Clique: caneta  •  B: borracha  •  M: menu" : "Digite: preencher  •  M: menu") : "M: voltar ao conteúdo";
    else if (v.view == 0) text = searchEditing_ ? "Digite: buscar  •  Segure a bola: voltar" : "WASD: mover  •  Shift+$: buscar";
    else if (v.view == 5) text = "1-4: abas  •  Segure a bola: voltar";
    else text = "Enter: abrir  •  Segure a bola: voltar";
    if (app_!=AppId::Map && modal_ == Modal::None && sys_.store.ready() && sys_.store.error().empty() && sys_.dirty()) text += "  •  salvando…";
    ui::setText(footer_, text);
}
void Workspace::message(const std::string &text, Modal modal) {
    pauseSnake();
    checkpoint(); modal_ = modal; message_ = text;
    rendering_ = true; clear();
    const bool confirm = modal == Modal::ConfirmDelete || modal == Modal::ConfirmClear || modal == Modal::ConfirmInitialize || modal == Modal::ConfirmGameReset || modal == Modal::ConfirmWarehouseLevel;
    const int width = lv_obj_get_width(body_) - lv_obj_get_style_pad_left(body_, 0) * 2;
    auto *cardObject = lv_obj_create(body_); lv_obj_remove_style_all(cardObject);
    lv_obj_set_pos(cardObject, 0, 0); lv_obj_set_width(cardObject, width);
    lv_obj_set_style_radius(cardObject, 12, 0); lv_obj_set_style_bg_opa(cardObject, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(cardObject, lv_color_hex(style::surface), 0);
    lv_obj_set_style_border_width(cardObject, 1, 0); lv_obj_set_style_border_color(cardObject, lv_color_hex(style::line), 0);
    lv_obj_clear_flag(cardObject, LV_OBJ_FLAG_SCROLLABLE);
    auto *content = label(body_, text, 14, 12, width - 28); lv_obj_update_layout(content);
    const int height = std::max(118, int(lv_obj_get_height(content)) + 24); lv_obj_set_height(cardObject, height);
    auto *ok = button(body_, confirm ? "Confirmar" : "Voltar", confirm ? 0 : (width - 150) / 2, height + 10, 150, confirm ? Command::ConfirmYes : Command::Cancel, 0, 34);
    style::primary(ok);
    if (confirm) {
        if (modal != Modal::ConfirmGameReset && modal != Modal::ConfirmWarehouseLevel) {
            lv_obj_set_style_bg_color(ok, lv_color_hex(style::danger), 0); lv_obj_set_style_border_color(ok, lv_color_hex(style::danger), 0);
            lv_obj_set_style_bg_color(ok, lv_color_hex(style::danger), LV_STATE_FOCUSED);
            lv_obj_set_style_border_width(ok, 3, LV_STATE_FOCUSED);
        }
        auto *cancel = button(body_, "Cancelar", width - 150, height + 10, 150, Command::Cancel, 0, 34); lv_group_focus_obj(cancel);
    } else lv_group_focus_obj(ok);
    rendering_ = false; refreshFooter();
}
// What the "•••" button opens: the actions used less often.
void Workspace::showMenu() {
    struct Entry { const char *icon, *title, *detail; Command command; }; std::vector<Entry> entries;
    const Entry erase = {LV_SYMBOL_TRASH, "Excluir", "Pede confirmação", Command::DeleteItem};
    if (canvas_) entries = {{LV_SYMBOL_EDIT, "Nome", "Trocar o nome do desenho", Command::Rename}, {LV_SYMBOL_REFRESH, "Limpar", "Apagar todos os traços", Command::ClearCanvas},
        erase, {LV_SYMBOL_LIST, "Lista", "Todos os desenhos", Command::BackList}};
    else if (sys_.state.session.view == 4) entries = {{LV_SYMBOL_EDIT, "Nome", "Trocar o nome da planilha", Command::Rename}, erase,
        {LV_SYMBOL_LIST, "Lista", "Todas as planilhas", Command::BackList}, {"?", "Ajuda", "Teclas e fórmulas", Command::Help}};
    else if (form_ == Form::Note) entries = {{"ç", "Símbolos", "Acentos, números e sinais", Command::Symbols}, erase, {LV_SYMBOL_LIST, "Lista", "Todas as notas", Command::BackList}};
    else entries = {erase};
    checkpoint(); modal_ = Modal::Menu; rendering_ = true; clear(); int y = 0;
    for (const auto &x : entries) { row(body_, x.title, x.detail, y, x.command, 0, x.icon, x.command == Command::DeleteItem ? style::danger : style::accent()); y += 42; }
    lv_group_focus_obj(focusables_[0]); rendering_ = false; refreshFooter();
}
void Workspace::execute(Command command, int argument) {
    auto &s = sys_.state; auto &v = s.session;
    // The actions of the menu run over the screen that opened it.
    if (modal_ == Modal::Menu && command != Command::Cancel) { modal_ = Modal::None; render(); }
    switch (command) {
    case Command::MapZoomIn: case Command::MapZoomOut: case Command::MapGps: case Command::MapReset:
    case Command::MapMenu: case Command::MapLabels: case Command::MapHelp: case Command::MapHome:
        mapCommand(command); break;
    case Command::MapSearch: case Command::MapFind: case Command::MapSearchBack:
        mapCommand(command); break;
    case Command::MapResult:
        if(argument>=0 && size_t(argument)<mapResults_.size()) {
            const auto point=mapResults_[size_t(argument)].point;
            mapView_.restore(point.x,point.y,2); mapSearchOpen_=false;
            mapControlsVisible_=false; contentFocus_=true; mapMoving_=false; mapApproximate_=false;
            mapCheckpoint(); render();
        }
        break;
    case Command::MapAddressResult:
        if(argument>=0 && size_t(argument)<mapAddressResults_.size()) {
            mapApproximatePoint_=mapAddressResults_[size_t(argument)].point; mapApproximate_=true;
            mapView_.restore(mapApproximatePoint_.x,mapApproximatePoint_.y,3); mapSearchOpen_=false;
            mapControlsVisible_=false; contentFocus_=true; mapMoving_=false;
            mapCheckpoint(); render();
        }
        break;
    case Command::More: showMenu(); break;
    case Command::EditItem: modal_ = Modal::None; editItem(uint32_t(argument)); break;
    case Command::DeleteCard: v.document = uint32_t(argument); message("Excluir este item? Esta ação será salva.", Modal::ConfirmDelete); break;
    case Command::SmsItem: if (const auto *x = findById(s.contacts, uint32_t(argument))) smsRequest_ = x->phone; break;
    case Command::ClockTab: clockTab_ = unsigned(argument); v.selected = int16_t(argument ? argument + 1 : 0); sys_.changed(); render(); break;
    case Command::TimerPreset: sys_.startTimer(uint64_t(argument) * 60000); render(); break;
    case Command::CalcUse: case Command::CalcClear:
        s.calculator = command == Command::CalcUse && size_t(argument) < calculations_.size() ? calculations_[size_t(argument)].first : "";
        v.draft.clear(); v.selected = 0; sys_.changed(); render(); break;
    case Command::NewItem: newItem(); break;
    case Command::OpenItem: openItem(uint32_t(argument)); break;
    case Command::BackList:
        v.view = 0; v.form = 0; v.editing = false; v.draft.clear(); v.selected = 0; search_.clear(); searchEditing_ = true; sys_.changed(true); render(); break;
    case Command::Field: fieldFocus(size_t(argument), true); break;
    case Command::SaveForm: case Command::SaveCell: case Command::SaveSettings: saveForm(); break;
    case Command::DeleteItem: message("Excluir este item? Esta ação será salva.", Modal::ConfirmDelete); break;
    case Command::ClearCanvas: message("Apagar todos os traços deste desenho?", Modal::ConfirmClear); break;
    case Command::Initialize: message("Preparar a memória do PDA? Cópias anteriores do PDA nesta área serão substituídas pelos dados atuais da RAM.", Modal::ConfirmInitialize); break;
    case Command::ConfirmYes:
        if (modal_ == Modal::ConfirmDelete) deleteItem();
        else if (modal_ == Modal::ConfirmClear) {
            auto *drawing = findById(s.sketches, v.document); if (drawing) drawing->pixels.assign(limits::sketchBytes, 0);
            modal_ = Modal::None; sys_.changed(true); render();
        } else if (modal_ == Modal::ConfirmInitialize) {
            const bool ok = sys_.store.initialize(s); if (ok) sys_.changed(true);
            message(ok ? "Memória pronta. Os dados serão salvos automaticamente." : sys_.store.error());
        } else if (modal_ == Modal::ConfirmWarehouseLevel) {
            auto &game=s.games.slots[unsigned(games::Kind::Warehouse)];
            games::reset(games::Kind::Warehouse,game,game.seed*1664525u+1013904223u+sys_.now(),warehouseChoice_);
            modal_=Modal::None; sys_.changed(true); render();
        } else if (modal_ == Modal::ConfirmGameReset) {
            modal_ = Modal::None; gameReset(app_ == AppId::Games && v.document == 4); render();
        }
        break;
    case Command::Cancel:
        if (modal_ == Modal::Notification) sys_.dismissNotification();
        modal_ = Modal::None; render(); break;
    case Command::Symbols: symbols(); break;
    case Command::Symbol: {
        // Stable UTF-8 palette shared by all text editors.
        static const char *values[] = {"0","1","2","3","4","5","6","7","8","9","=","+","-","*","/","(",")",":",";",".",",","%","[","]","_","\\","<",">","á","é","í","ó","ú","â","ê","ô","ã","õ","ç","à","Á","É","Í","Ó","Ú","Â","Ê","Ô","Ã","Õ","Ç","À","@","#","&","!"};
        if (argument >= 0 && size_t(argument) < sizeof(values) / sizeof(values[0])) {
            modal_ = Modal::None; render(); fieldFocus(v.field, true); insert(values[argument]);
        }
        break;
    }
    case Command::CalPrevious: case Command::CalNext: {
        auto date = fromDateKey(v.day); date.month += command == Command::CalNext ? 1 : -1;
        if (date.month == 0) { date.month = 12; --date.year; } if (date.month == 13) { date.month = 1; ++date.year; }
        date.day = std::min(date.day, daysInMonth(date.year, date.month));
        if (validCivil(date)) v.day = dateKey(date);
        sys_.changed(); render(); break;
    }
    case Command::CalToday:
        if (sys_.clockValid()) { v.day = dateKey(fromUtc(sys_.utc(), s.preferences.timezoneMinutes)); sys_.changed(); render(); }
        else message("Ajuste a data e hora no app Relógio para usar Hoje e os lembretes."); break;
    case Command::CalDay:
        v.day = uint32_t(argument); v.view = 0; v.selected = 0; sys_.changed(true); render(); break;
    case Command::CalMonth: v.view = 2; v.form = 0; sys_.changed(true); render(); break;
    case Command::Alarms: v.view = 0; v.selected = 0; v.document = 0; search_.clear(); searchEditing_ = true; sys_.changed(true); render(); break;
    case Command::AlarmDay: case Command::AlarmOn: {
        if (form_ != Form::Alarm || v.draft.size() != 4) break;
        if (command == Command::AlarmOn) v.draft[3] = v.draft[3] == "1" ? "0" : "1";
        else v.draft[2] = std::to_string(atoi(v.draft[2].c_str()) ^ 1 << argument);
        v.editing = false; v.selected = int16_t(command == Command::AlarmOn ? 2 : 5 + argument); sys_.changed(true); render(); break;
    }
    case Command::Emoji: fieldFocus(v.field, true); emojiRequested_ = true; break;
    case Command::Diagnostic: diagnosticRequested_ = true; break;
    case Command::Theme: style::setTheme(style::Theme((int(style::theme()) + 1) % 3)); themeRequested_ = true; break;
    case Command::Update: updateRequested_ = true; break;
    case Command::SetClock: editor(Form::Clock, false); break;
    case Command::EditSettings: editor(Form::Settings, false); break;
    case Command::Stopwatch: sys_.toggleStopwatch(); render(); break;
    case Command::ResetStopwatch: s.stopwatchMs = 0; s.stopwatchRunning = false; sys_.changed(true); render(); break;
    case Command::SetTimer: editor(Form::Timer, false); break;
    case Command::ToggleTimer:
        if (s.timerRunning) sys_.pauseTimer();
        else sys_.startTimer(s.timerMs);
        render(); break;
    case Command::ResetTimer: sys_.startTimer(0); render(); break;
    case Command::Rename: editor(Form::Rename, false); break;
    case Command::Pen: v.pen = !v.pen; sys_.changed(); refreshCanvas(); break;
    case Command::Eraser: v.eraser = !v.eraser; sys_.changed(); refreshCanvas(); break;
    case Command::GridCell:
        v.row = int16_t(argument / 26); v.column = int16_t(argument % 26); editor(Form::Cell, false); break;
    case Command::Export: {
        std::string result; sys_.save(); sys_.exportData(result); message(result.empty() ? "Exportação indisponível." : result); break;
    }
    case Command::Sound: s.preferences.sound = !s.preferences.sound; sys_.configure(); sys_.changed(true); render(); break;
    case Command::TestSound:
        if(s.preferences.sound) sys_.notify("Teste de som.");
        else message("Som desligado. Ative Som e repita o teste.");
        break;
    case Command::Composition: s.preferences.composeSymbols = !s.preferences.composeSymbols; sys_.changed(true); render(); break;
    case Command::SaveNow: message(sys_.save() ? "Dados salvos e verificados na flash." : sys_.store.error()); break;
    case Command::Help: message("Bola ou WASD: mover. Digite para preencher. Fórmulas: =A1+B1, =SUM(A1:A5), AVG, MIN, MAX, COUNT. Separador ; e decimal com ponto. Use Símbolos para = e acentos."); break;
    case Command::GameSelect:
        if (argument >= 0 && argument < int(games::count)) {
            s.games.selected = uint8_t(argument); v.document = uint32_t(argument + 1); v.view = 8; v.selected = 0;
            if (!s.games.slots[argument].started) gameReset();
            sys_.changed(true); render();
        }
        break;
    case Command::GameMenu: pauseSnake(); v.document = 0; v.selected = s.games.selected; sys_.changed(true); render(); break;
    case Command::GameNew: message("Começar de novo? A partida atual deste jogo será substituída.", Modal::ConfirmGameReset); break;
    case Command::GameHelp: gameHelp(); break;
    case Command::GameHelpTab: gameHelp(unsigned(argument)); break;
    case Command::GameWarehouseLevel:
        if(app_==AppId::Games&&v.document==2&&argument>=0&&unsigned(argument)<games::levelCount(games::Kind::Warehouse)) {
            warehouseChoice_=unsigned(argument);
            message("Começar a fase "+std::to_string(argument+1)+"? A partida atual do Sokoban será substituída.",Modal::ConfirmWarehouseLevel);
        }
        break;
    case Command::GameSpecial:
        if (v.document >= 1 && v.document <= games::count && games::special(games::Kind(v.document - 1), s.games.slots[v.document - 1])) { sys_.changed(); render(); }
        break;
    case Command::GameCell:
        if (v.document == 3 || v.document == 4 || v.document == 6 || v.document == 9) {
            const int cells=v.document==6?64:int(s.games.slots[v.document-1].board.size());
            if (argument >= 0 && argument < cells) {
                auto &game = s.games.slots[v.document - 1]; game.cursor = uint8_t(argument);
                if (v.document == 3) games::activate(games::Kind::Mines, game);
                if(v.document==6||v.document==9) games::activate(games::Kind(v.document-1),game);
                sys_.changed(); render();
            }
        }
        break;
    default: break;
    }
}
lv_obj_t *Workspace::emojiField() const {
    const bool text = form_ == Form::Note || form_ == Form::Contact || form_ == Form::Event || form_ == Form::Rename || form_ == Form::Alarm;
    return text && editing_ && modal_ == Modal::None && field_ < fields_.size() ? fields_[field_] : nullptr;
}
void Workspace::symbols() {
    if (fields_.empty()) { message("Abra um campo de texto primeiro."); return; }
    checkpoint(); modal_ = Modal::Symbols; rendering_ = true; clear();
    static const char *values[] = {"0","1","2","3","4","5","6","7","8","9","=","+","-","*","/","(",")",":",";",".",",","%","[","]","_","\\","<",">","á","é","í","ó","ú","â","ê","ô","ã","õ","ç","à","Á","É","Í","Ó","Ú","Â","Ê","Ô","Ã","Õ","Ç","À","@","#","&","!"};
    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i)
        button(body_, values[i], int(i % 8) * 39, int(i / 8) * 26, 35, Command::Symbol, int(i), 23);
    lv_group_focus_obj(focusables_[0]); rendering_ = false; refreshFooter();
}
}
