#include "pda/workspace.h"
#include "pda/ui_style.h"
#include "pda/ui_common.h"
#include "pda/expression.h"
#include "pda/datetime.h"
#include <algorithm>
#include <stdio.h>
#include <string.h>

namespace pda {
void Workspace::grid() {
    auto &v = sys_.state.session; const auto *sheet = findById(sys_.state.sheets, v.document);
    if (!sheet) return;
    contentFocus_ = true;
    button(body_, "Lista", 0, 0, 60, Command::BackList, 0, 24);
    button(body_, "Nome", 65, 0, 60, Command::Rename, 0, 24);
    button(body_, "Excluir", 130, 0, 68, Command::DeleteItem, 0, 24);
    button(body_, "Ajuda", 203, 0, 60, Command::Help, 0, 24);
    // Formula bar.
    auto *address = label(body_, std::string(1, char('A' + v.column)) + std::to_string(v.row + 1), 0, 29, 42);
    lv_obj_set_style_text_font(address, &pda_font_bold, 0); lv_obj_set_style_text_align(address, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(address, lv_color_hex(style::accent()), 0);
    auto *source = label(body_, sheet->get(v.row, v.column), 44, 28, 264);
    lv_label_set_long_mode(source, LV_LABEL_LONG_DOT); lv_obj_set_height(source, 20); lv_obj_set_style_pad_hor(source, 6, 0);
    lv_obj_set_style_bg_opa(source, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(source, lv_color_hex(style::surface), 0); lv_obj_set_style_radius(source, 5, 0);
    const int firstRow = v.row / 5 * 5, firstColumn = v.column / 4 * 4;
    auto header = [&](const std::string &text, int x, int y, int width, int height, bool active) {
        auto *object = label(body_, text, x, y, width); lv_obj_set_height(object, height);
        lv_obj_set_style_text_font(object, &pda_font_small, 0); lv_obj_set_style_text_align(object, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_pad_top(object, (height - 15) / 2, 0); lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(object, lv_color_hex(active ? style::accent() : style::card), 0);
        if (active) lv_obj_set_style_text_color(object, lv_color_white(), 0);
    };
    for (int column = firstColumn; column < firstColumn + 4 && column < limits::columns; ++column)
        header(std::string(1, char('A' + column)), 28 + (column - firstColumn) * 70, 53, 69, 16, column == v.column);
    Evaluator evaluator(sheet);
    for (int row = firstRow; row < firstRow + 5 && row < limits::rows; ++row) {
        const int y = 70 + (row - firstRow) * 22; header(std::to_string(row + 1), 0, y, 27, 21, row == v.row);
        for (int column = firstColumn; column < firstColumn + 4 && column < limits::columns; ++column) {
            const Value value = evaluator.cell(row, column);
            const std::string text = value.kind == ValueKind::Text ? sheet->get(row, column) : value.display();
            auto *cell = button(body_, text, 28 + (column - firstColumn) * 70, y, 69, Command::GridCell, row * 26 + column, 21);
            lv_obj_set_style_radius(cell, 0, 0); lv_obj_set_style_border_width(cell, 0, 0);
            lv_obj_set_style_text_align(lv_obj_get_child(cell, 0), value.kind == ValueKind::Number ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_LEFT, 0);
            if (row == v.row && column == v.column) { v.selected = int16_t(focusables_.size() - 1); lv_group_focus_obj(cell); }
        }
    }
}
void Workspace::canvas() {
    auto &v = sys_.state.session; contentFocus_ = true;
    button(body_, "Lista", 0, 0, 50, Command::BackList);
    button(body_, "Nome", 53, 0, 52, Command::Rename);
    button(body_, "Caneta", 108, 0, 60, Command::Pen);
    button(body_, "Borracha", 171, 0, 74, Command::Eraser);
    button(body_, "Limpar", 248, 0, 60, Command::ClearCanvas);
    canvasPixels_.resize(limits::sketchWidth * limits::sketchHeight);
    canvas_ = lv_canvas_create(body_); lv_obj_set_pos(canvas_, 10, 40);
    lv_canvas_set_buffer(canvas_, canvasPixels_.data(), limits::sketchWidth, limits::sketchHeight, LV_IMG_CF_TRUE_COLOR);
    lv_obj_add_flag(canvas_, LV_OBJ_FLAG_CLICKABLE); lv_obj_clear_flag(canvas_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(canvas_, canvasTouch, LV_EVENT_ALL, this);
    tags_.push_back({Command::Pen, 0}); lv_obj_set_user_data(canvas_, &tags_.back());
    lv_group_add_obj(focus_, canvas_); focusables_.push_back(canvas_); v.selected = int16_t(focusables_.size() - 1);
    cursor_ = lv_obj_create(canvas_); lv_obj_set_size(cursor_, 7, 7);
    lv_obj_set_style_radius(cursor_, LV_RADIUS_CIRCLE, 0); lv_obj_set_style_bg_opa(cursor_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(cursor_, 1, 0); lv_obj_set_style_border_color(cursor_, lv_color_hex(0xF05A25), 0);
    lv_obj_clear_flag(cursor_, LV_OBJ_FLAG_CLICKABLE); lv_obj_clear_flag(cursor_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(body_, LV_SCROLLBAR_MODE_OFF);
    refreshCanvas();
}
void Workspace::refreshCanvas() {
    if (!canvas_) return;
    const auto &v = sys_.state.session; const auto *drawing = findById(sys_.state.sketches, v.document); if (!drawing) return;
    for (int y = 0; y < limits::sketchHeight; ++y)
        for (int x = 0; x < limits::sketchWidth; ++x)
            canvasPixels_[y * limits::sketchWidth + x] = drawing->pixel(x, y) ? lv_color_hex(style::ink) : lv_color_hex(0xFFFFFF);
    // Toolbar order: list, name, pen, eraser, clear.
    if (focusables_.size() >= 5) { style::chosen(focusables_[2], v.pen); style::chosen(focusables_[3], v.eraser); }
    if (cursor_) lv_obj_set_pos(cursor_, v.x - 3, v.y - 3);
    lv_obj_invalidate(canvas_);
}
void Workspace::drawLine(int x, int y, bool touch) {
    auto &v = sys_.state.session; auto *drawing = findById(sys_.state.sketches, v.document);
    if (!drawing) return;
    if (touch || v.pen) drawing->line(touch && !touchDrawing_ ? x : v.x, touch && !touchDrawing_ ? y : v.y,
        x, y, !v.eraser, v.eraser ? 2 : 0);
    v.x = int16_t(x); v.y = int16_t(y); sys_.changed(); refreshCanvas();
}
void Workspace::canvasTouch(lv_event_t *event) {
    auto *self = static_cast<Workspace *>(lv_event_get_user_data(event));
    const auto code = lv_event_get_code(event);
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) { self->touchDrawing_ = false; return; }
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING) return;
    lv_indev_t *input = lv_indev_get_act(); if (!input || lv_indev_get_type(input) != LV_INDEV_TYPE_POINTER) return;
    lv_point_t point; lv_indev_get_point(input, &point); lv_area_t area; lv_obj_get_coords(self->canvas_, &area);
    const int x = std::max(0, std::min(limits::sketchWidth - 1, int(point.x - area.x1)));
    const int y = std::max(0, std::min(limits::sketchHeight - 1, int(point.y - area.y1)));
    self->drawLine(x, y, true); self->touchDrawing_ = true;
}
void Workspace::clock() {
    clockLabel_ = label(body_, "", 4, 2, 150);
    lv_obj_set_style_text_font(clockLabel_, &pda_font_clock, 0); lv_obj_set_style_text_color(clockLabel_, lv_color_hex(style::accent()), 0);
    dateLabel_ = label(body_, "", 160, 4, 148); lv_obj_set_style_text_align(dateLabel_, LV_TEXT_ALIGN_RIGHT, 0);
    for (int i = 0; i < 2; ++i) {
        auto *panel = lv_obj_create(body_); lv_obj_remove_style_all(panel);
        lv_obj_set_pos(panel, 0, 46 + i * 51); lv_obj_set_size(panel, 308, 47); lv_obj_set_style_radius(panel, 10, 0);
        lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(panel, lv_color_hex(style::surface), 0);
        lv_obj_set_style_border_width(panel, 1, 0); lv_obj_set_style_border_color(panel, lv_color_hex(style::line), 0);
        auto *name = label(body_, i ? "Temporizador" : "Cronômetro", 11, 49 + i * 51, 140);
        lv_obj_set_style_text_font(name, &pda_font_small, 0); lv_obj_set_style_text_color(name, lv_color_hex(style::muted), 0);
        auto *value = label(body_, "", 11, 64 + i * 51, 145); lv_obj_set_style_text_font(value, &pda_font_title, 0);
        (i ? timerLabel_ : stopwatchLabel_) = value;
    }
    style::primary(button(body_, sys_.state.stopwatchRunning ? "Pausa" : "Iniciar", 164, 55, 72, Command::Stopwatch, 0, 29));
    button(body_, "Zerar", 242, 55, 58, Command::ResetStopwatch, 0, 29);
    style::primary(button(body_, sys_.state.timerRunning ? "Pausa" : "Iniciar", 164, 106, 72, Command::ToggleTimer, 0, 29));
    button(body_, "Zerar", 242, 106, 58, Command::ResetTimer, 0, 29);
    button(body_, "Alarmes", 0, 152, 99, Command::Alarms, 0, 29);
    button(body_, "Hora", 104, 152, 99, Command::SetClock, 0, 29);
    button(body_, "Timer", 208, 152, 100, Command::SetTimer, 0, 29);
    refreshClock();
}
static std::string duration(uint64_t milliseconds, bool tenths) {
    const uint64_t seconds = milliseconds / 1000;
    char text[64];
    if (tenths) snprintf(text, sizeof(text), "%02lu:%02lu:%02lu.%u", static_cast<unsigned long>(seconds / 3600),
        static_cast<unsigned long>(seconds / 60 % 60), static_cast<unsigned long>(seconds % 60), unsigned(milliseconds / 100 % 10));
    else snprintf(text, sizeof(text), "%02lu:%02lu:%02lu", static_cast<unsigned long>(seconds / 3600),
        static_cast<unsigned long>(seconds / 60 % 60), static_cast<unsigned long>(seconds % 60));
    return text;
}
void Workspace::refreshClock() {
    if (!clockLabel_) return;
    if (sys_.clockValid()) {
        const auto date = fromUtc(sys_.utc(), sys_.state.preferences.timezoneMinutes);
        char text[8]; snprintf(text, sizeof(text), "%02d:%02d", date.hour, date.minute); ui::setText(clockLabel_, text);
        snprintf(text, sizeof(text), "%02d s", date.second);
        ui::setText(dateLabel_, std::string(ui::weekDayName(weekDay(date))) + "\n" + std::to_string(date.day) + " de " + ui::monthName(date.month) + "  " + text);
    } else { ui::setText(clockLabel_, "--:--"); ui::setText(dateLabel_, "Hora não ajustada\nAjuste ou use o GPS"); }
    ui::setText(stopwatchLabel_, duration(sys_.state.stopwatchMs, true));
    ui::setText(timerLabel_, duration(sys_.state.timerMs, false));
}
void Workspace::calculator() {
    form_ = Form::Calculator; auto &v = sys_.state.session;
    if (v.draft.size() != 1) { v.draft = {sys_.state.calculator}; v.field = 0; v.editing = true; v.caret = uint32_t(sys_.state.calculator.size()); }
    v.form = uint8_t(Form::Calculator); v.view = 6;
    style::primary(button(body_, "Calcular", 0, 0, 98, Command::SaveForm));
    button(body_, "Símbolos", 105, 0, 98, Command::Symbols);
    button(body_, "Ajuda", 210, 0, 98, Command::Help);
    formFields({"Conta com + - * / ( )"}, v.draft, {false});
    lv_textarea_set_cursor_pos(fields_[0], int32_t(v.caret));
    if (v.editing) fieldFocus(0, true);
    answer_ = label(body_, "", 0, 98, 304); refreshAnswer();
}
void Workspace::refreshAnswer() {
    if (!answer_) return;
    const auto &text = sys_.state.calculator; const bool blank = text.empty();
    const std::string result = blank ? "Digite a conta" : Evaluator().expression(text).display();
    lv_obj_set_style_text_align(answer_, blank ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_color(answer_, lv_color_hex(blank ? style::muted : style::accent()), 0);
    lv_obj_set_style_text_font(answer_, blank ? &pda_font : result.size() <= 14 ? &lv_font_montserrat_28 : &pda_font_title, 0);
    ui::setText(answer_, blank ? result : "= " + result);
}
void Workspace::settings() {
    const auto &p = sys_.state.preferences;
    row(body_, "Tela, economia e fuso", "Brilho " + std::to_string(p.brightness) + " de 16", 0, Command::EditSettings, 0, "", 0);
    toggle("Som", p.sound, 41, Command::Sound);
    row(body_, "Testar som", "", 78, Command::TestSound, 0, "", 0, 34);
    toggle("Trocar _- por = ao digitar", p.composeSymbols, 115, Command::Composition);
    row(body_, "Salvar agora", "", 152, Command::SaveNow, 0, "", 0, 34);
    row(body_, "Exportar cópia para o SD", "", 189, Command::Export, 0, "", 0, 34);
    row(body_, "Atualizar o sistema", "Versão " + version_, 226, Command::Update, 0, "", 0);
    row(body_, "Diagnóstico", "", 267, Command::Diagnostic, 0, "", 0, 34);
    int y = 306;
    if (!sys_.store.ready()) { row(body_, "Preparar memória", "Pede confirmação", y, Command::Initialize, 0, "", 0); y += 42; }
    std::string status = sys_.store.description();
    if (!sys_.store.error().empty()) status += "\n" + sys_.store.error();
    status += "\nVersão salva: " + std::to_string(sys_.store.generation());
    if (sys_.store.ready()) status += "\nAtualizar o sistema preserva os dados.";
    auto *about = label(body_, status, 4, y, 300);
    lv_obj_set_style_text_font(about, &pda_font_small, 0); lv_obj_set_style_text_color(about, lv_color_hex(style::muted), 0);
}
}
