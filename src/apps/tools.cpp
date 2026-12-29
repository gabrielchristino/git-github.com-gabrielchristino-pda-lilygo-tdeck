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
    button(body_, "•••", 274, 0, 34, Command::More, 0, 24);
    // Formula bar.
    auto *address = label(body_, std::string(1, char('A' + v.column)) + std::to_string(v.row + 1), 0, 4, 42);
    lv_obj_set_style_text_font(address, &pda_font_bold, 0); lv_obj_set_style_text_align(address, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(address, lv_color_hex(style::accentText()), 0);
    auto *source = label(body_, sheet->get(v.row, v.column), 44, 2, 224);
    lv_label_set_long_mode(source, LV_LABEL_LONG_DOT); lv_obj_set_height(source, 20); lv_obj_set_style_pad_hor(source, 6, 0);
    lv_obj_set_style_bg_opa(source, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(source, lv_color_hex(style::surface), 0); lv_obj_set_style_radius(source, 5, 0);
    const int firstRow = v.row / 6 * 6, firstColumn = v.column / 4 * 4;
    auto header = [&](const std::string &text, int x, int y, int width, int height, bool active) {
        auto *object = label(body_, text, x, y, width); lv_obj_set_height(object, height);
        lv_obj_set_style_text_font(object, &pda_font_small, 0); lv_obj_set_style_text_align(object, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_pad_top(object, (height - 15) / 2, 0); lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(object, lv_color_hex(active ? style::accent() : style::card), 0);
        if (active) lv_obj_set_style_text_color(object, lv_color_white(), 0);
    };
    for (int column = firstColumn; column < firstColumn + 4 && column < limits::columns; ++column)
        header(std::string(1, char('A' + column)), 28 + (column - firstColumn) * 70, 28, 69, 18, column == v.column);
    Evaluator evaluator(sheet);
    for (int row = firstRow; row < firstRow + 6 && row < limits::rows; ++row) {
        const int y = 47 + (row - firstRow) * 22; header(std::to_string(row + 1), 0, y, 27, 21, row == v.row);
        for (int column = firstColumn; column < firstColumn + 4 && column < limits::columns; ++column) {
            const Value value = evaluator.cell(row, column);
            const std::string text = value.kind == ValueKind::Text ? sheet->get(row, column) : value.display();
            auto *cell = button(body_, text, 28 + (column - firstColumn) * 70, y, 69, Command::GridCell, row * 26 + column, 21);
            lv_obj_set_style_radius(cell, 0, 0); lv_obj_set_style_border_width(cell, 0, 0);
            lv_obj_set_style_text_align(lv_obj_get_child(cell, 0), value.kind == ValueKind::Number ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_LEFT, 0);
            lv_obj_set_width(lv_obj_get_child(cell, 0), 59);
            if (row == v.row && column == v.column) { v.selected = int16_t(focusables_.size() - 1); lv_group_focus_obj(cell); }
        }
    }
}
void Workspace::canvas() {
    auto &v = sys_.state.session; contentFocus_ = true;
    button(body_, "Caneta", 0, 0, 90, Command::Pen, 0, 30);
    button(body_, "Borracha", 96, 0, 90, Command::Eraser, 0, 30);
    button(body_, "•••", 274, 0, 34, Command::More, 0, 30);
    canvasPixels_.resize(limits::sketchWidth * limits::sketchHeight);
    canvas_ = lv_canvas_create(body_); lv_obj_set_pos(canvas_, 10, 43);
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
            canvasPixels_[y * limits::sketchWidth + x] = drawing->pixel(x, y) ? lv_color_hex(style::boardInk) : lv_color_hex(0xFFFFFF);
    // Toolbar order: pen, eraser, menu.
    if (focusables_.size() >= 3) { style::chosen(focusables_[0], v.pen); style::chosen(focusables_[1], v.eraser); }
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
    const auto &s = sys_.state; static const char *tabs[] = {"Relógio", "Alarmes", "Cronômetro", "Timer"}; static const int widths[] = {70, 70, 96, 60}; int left = 0;
    for (int i = 0; i < 4; ++i) {
        auto *tab = button(body_, tabs[i], left, 0, widths[i], i == 1 ? Command::Alarms : Command::ClockTab, i > 1 ? i - 1 : 0, 28); left += widths[i] + 4;
        style::chosen(tab, i == (clockTab_ ? int(clockTab_) + 1 : 0));
    }
    auto big = [&](lv_obj_t *parent, int x, int y, int width) {
        auto *value = label(parent, "", x, y, width); lv_obj_set_style_text_font(value, &pda_font_clock, 0); lv_obj_set_style_text_color(value, lv_color_white(), 0); return value;
    };
    if (!clockTab_) {
        auto *panel = ui::hero(body_, 0, 34, 308, 148, style::accent()); clockLabel_ = big(panel, 12, 12, 170);
        dateLabel_ = ui::line(panel, "", &pda_font_bold, 14, 60, 280, 0xFFFFFF);
        const Alarm *next = nullptr; for (const auto &x : s.alarms) if (x.enabled && x.at && (!next || x.at < next->at)) next = &x;
        auto *strip = lv_obj_create(panel); lv_obj_remove_style_all(strip); lv_obj_set_pos(strip, 8, 88); lv_obj_set_size(strip, 292, 52); lv_obj_set_style_radius(strip, 9, 0);
        lv_obj_set_style_bg_opa(strip, 50, 0); lv_obj_set_style_bg_color(strip, lv_color_black(), 0); lv_obj_clear_flag(strip, LV_OBJ_FLAG_CLICKABLE);
        ui::badge(strip, LV_SYMBOL_BELL, next ? 0xC27A00 : 0x6A74A0, 9, 11, 30);
        std::string text = "Nenhum alarme ligado", detail = "Crie na aba Alarmes";
        if (next) {
            text = sys_.clockValid() ? ui::when(next->at, sys_.utc(), true, s.preferences.timezoneMinutes) : "Alarme ligado"; text[0] = char(text[0] >= 'a' && text[0] <= 'z' ? text[0] - 32 : text[0]);
            detail = next->label.empty() ? "Próximo alarme" : next->label;
        }
        ui::line(strip, text, &pda_font_bold, 48, 7, 236, 0xFFFFFF); ui::line(strip, detail, &pda_font_small, 48, 28, 236, 0xDDE0FF);
        button(body_, "Ajustar", 226, 46, 72, Command::SetClock, 0, 28);
    } else if (clockTab_ == 1) {
        auto *panel = ui::hero(body_, 0, 34, 308, 92, style::accent()); stopwatchLabel_ = big(panel, 0, 26, 308); lv_obj_set_style_text_align(stopwatchLabel_, LV_TEXT_ALIGN_CENTER, 0);
        style::primary(button(body_, s.stopwatchRunning ? "Pausa" : s.stopwatchMs ? "Continuar" : "Iniciar", 0, 134, 200, Command::Stopwatch, 0, 40)); button(body_, "Zerar", 206, 134, 102, Command::ResetStopwatch, 0, 40);
    } else {
        auto *panel = ui::hero(body_, 0, 34, 308, 66, style::accent()); timerLabel_ = big(panel, 0, 13, 308); lv_obj_set_style_text_align(timerLabel_, LV_TEXT_ALIGN_CENTER, 0);
        style::primary(button(body_, s.timerRunning ? "Pausa" : "Iniciar", 0, 106, 200, Command::ToggleTimer, 0, 34)); button(body_, "Zerar", 206, 106, 102, Command::ResetTimer, 0, 34);
        static const int minutes[] = {1, 5, 10, 15, 30};
        for (int i = 0; i < 5; ++i) button(body_, std::to_string(minutes[i]) + "m", i * 48, 148, 45, Command::TimerPreset, minutes[i], 32);
        button(body_, "Outro", 240, 148, 68, Command::SetTimer, 0, 32);
    }
    refreshClock();
}
static std::string duration(uint64_t milliseconds) {
    const uint64_t seconds = milliseconds / 1000; char text[32];
    snprintf(text, sizeof(text), "%02lu:%02lu:%02lu", static_cast<unsigned long>(seconds / 3600), static_cast<unsigned long>(seconds / 60 % 60), static_cast<unsigned long>(seconds % 60));
    return text;
}
void Workspace::refreshClock() {
    if (clockLabel_ && sys_.clockValid()) {
        const auto date = fromUtc(sys_.utc(), sys_.state.preferences.timezoneMinutes); char text[8]; snprintf(text, sizeof(text), "%02d:%02d", date.hour, date.minute);
        ui::setText(clockLabel_, text); std::string day = ui::longDate(date); ui::setText(dateLabel_, day);
    } else if (clockLabel_) { ui::setText(clockLabel_, "--:--"); ui::setText(dateLabel_, "Hora não ajustada: ajuste ou use o GPS"); }
    if (stopwatchLabel_) ui::setText(stopwatchLabel_, duration(sys_.state.stopwatchMs));
    if (timerLabel_) ui::setText(timerLabel_, duration(sys_.state.timerMs));
}
void Workspace::calculator() {
    form_ = Form::Calculator; auto &v = sys_.state.session;
    if (v.draft.size() != 1) { v.draft = {sys_.state.calculator}; v.field = 0; v.editing = true; v.caret = uint32_t(sys_.state.calculator.size()); }
    v.form = uint8_t(Form::Calculator); v.view = 6;
    auto *panel = ui::hero(body_, 0, 0, 308, 45, style::accent());
    formFields({"Conta"}, v.draft, {false}); lv_textarea_set_placeholder_text(fields_[0], "Digite a conta");
    lv_textarea_set_cursor_pos(fields_[0], int32_t(v.caret));
    style::primary(button(body_, "Calcular", 0, 88, 99, Command::SaveForm)); button(body_, "Símbolos", 104, 88, 99, Command::Symbols); button(body_, "Limpar", 208, 88, 100, Command::CalcClear);
    int y = 121;
    for (size_t i = 0; i < calculations_.size(); ++i) {
        auto *item = button(body_, calculations_[i].first + "  =  " + calculations_[i].second, 0, y, 308, Command::CalcUse, int(i), 28); y += 31;
        auto *text = lv_obj_get_child(item, 0); lv_obj_set_width(text, 288); lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_RIGHT, 0);
    }
    if (calculations_.empty()) lv_obj_set_style_text_align(ui::line(body_, "As contas feitas ficam aqui.", &pda_font_small, 0, 140, 308, style::muted), LV_TEXT_ALIGN_CENTER, 0);
    if (v.editing) { fieldFocus(0, true); lv_obj_scroll_to_y(body_, 0, LV_ANIM_OFF); }
    answer_ = label(panel, "", 12, 0, 284); refreshAnswer();
}
static std::string mathProblem(const std::string &error) {
    static const char *const known[][2] = {{"#SYNTAX!", "Conta incompleta"}, {"#DIV/0!", "Não dá para dividir por zero"}, {"#NAME?", "Não conheço essa função"}, {"#NUM!", "Número grande demais"}, {"#LIMIT!", "Conta longa demais"}, {"#REF!", "Células só na Planilha"}};
    for (const auto &x : known) if (error == x[0]) return x[1];
    return "Confira a conta";
}
void Workspace::refreshAnswer() {
    if (!answer_) return;
    const auto &text = sys_.state.calculator; const auto value = Evaluator().expression(text); const bool number = !text.empty() && value.kind == ValueKind::Number;
    const std::string result = text.empty() ? "+   -   *   /   ( )" : number ? "= " + value.display() : mathProblem(value.error);
    const lv_font_t *font = !number ? &pda_font : result.size() <= 16 ? &lv_font_montserrat_28 : &pda_font_title;
    lv_obj_set_style_text_align(answer_, LV_TEXT_ALIGN_RIGHT, 0); lv_obj_set_style_text_color(answer_, lv_color_white(), 0); lv_obj_set_style_text_font(answer_, font, 0);
    lv_obj_set_y(answer_, (45 - font->line_height) / 2); ui::setText(answer_, result);
}
void Workspace::settings() {
    const auto &p = sys_.state.preferences; int y = 0;
    auto group = [&](const char *name) { ui::line(body_, name, &pda_font_bold, 4, y, 300, style::muted); y += 21; };
    group("Tela, som e teclado");
    row(body_, "Tela, economia e fuso", "Brilho " + std::to_string(p.brightness) + " de 16", y, Command::EditSettings, 0, LV_SYMBOL_SETTINGS, 0x2F6FED); y += 41;
    toggle("Som", p.sound, y, Command::Sound, LV_SYMBOL_VOLUME_MAX, 0xBF3380); y += 39;
    row(body_, "Testar som", "", y, Command::TestSound, 0, LV_SYMBOL_BELL, 0xC27A00, 36); y += 39;
    row(body_, "Tema", style::themeName(), y, Command::Theme, 0, LV_SYMBOL_EYE_OPEN, 0x7E3FC0); y += 41;
    toggle("Trocar _- por = ao digitar", p.composeSymbols, y, Command::Composition, "=", 0x6246C9); y += 45;
    group("Seus dados");
    row(body_, "Salvar agora", "", y, Command::SaveNow, 0, LV_SYMBOL_SAVE, 0x1A7A4B, 36); y += 39;
    row(body_, "Exportar cópia para o SD", "", y, Command::Export, 0, LV_SYMBOL_SD_CARD, 0x0B7A70, 36); y += 45;
    group("Sistema");
    row(body_, "Atualizar o sistema", "Versão " + version_, y, Command::Update, 0, LV_SYMBOL_DOWNLOAD, 0x0B62C4); y += 41;
    row(body_, "Diagnóstico", "Bateria, GPS e teclas", y, Command::Diagnostic, 0, LV_SYMBOL_CHARGE, 0x07728F); y += 44;
    if (!sys_.store.ready()) { row(body_, "Preparar memória", "Pede confirmação", y, Command::Initialize, 0, LV_SYMBOL_WARNING, style::danger); y += 42; }
    std::string status = sys_.store.description();
    if (!sys_.store.error().empty()) status += "\n" + sys_.store.error();
    status += "\nVersão salva: " + std::to_string(sys_.store.generation());
    if (sys_.store.ready()) status += "\nAtualizar o sistema preserva os dados.";
    auto *about = label(body_, status, 4, y, 300);
    lv_obj_set_style_text_font(about, &pda_font_small, 0); lv_obj_set_style_text_color(about, lv_color_hex(style::muted), 0);
}
}
