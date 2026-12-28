#pragma once
#include <lvgl.h>
#include <string>
#include <vector>
#include "pda/datetime.h"
#include "pda/input.h"
namespace pda { namespace ui {
// One step along the dominant axis of a ball/key movement.
void direction(const InputEvent &event, int &dx, int &dy);
// Closest visible control in that direction, or nullptr at the edge.
lv_obj_t *neighbor(const std::vector<lv_obj_t *> &items, lv_obj_t *from, int dx, int dy);
void setText(lv_obj_t *label, const std::string &text);
const char *monthName(int month);
const char *weekDayName(int day);
std::string longDate(const CivilTime &date);
// "hoje 09:30", "amanhã 14:00" or "seg, 28/12 09:00".
std::string when(int64_t start, int64_t now, bool clockValid, int offsetMinutes);
std::string firstLine(const std::string &text, size_t bytes = 80);
uint32_t avatarColor(uint32_t id);
// One-line message field of the conversations.
lv_obj_t *messageField(lv_obj_t *parent, int x, int y, int width, uint32_t limit, const char *placeholder);
// Conversation bubble, mine on the right; returns where the next one goes.
int bubble(lv_obj_t *log, const std::string &text, bool mine, int y, const std::string &detail = "", bool problem = false);
void showLast(lv_obj_t *log);
} }
