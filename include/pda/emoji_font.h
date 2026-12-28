#pragma once
#include <lvgl.h>
// Color emoji from data/ui/emoji.bin (tools/generate_emoji.py). The interface
// fonts fall back to these, and these to Montserrat, which has the symbols.
#ifdef __cplusplus
extern "C" {
#endif
extern const lv_font_t pda_emoji_12, pda_emoji_14, pda_emoji_16;
// data stays in use. Without it, emoji are simply not drawn.
bool pda_emoji_begin(const uint8_t *data, size_t size);
// The panel for choosing one: pages of up to 50.
unsigned pda_emoji_pages(void);
unsigned pda_emoji_page_size(unsigned page);
uint32_t pda_emoji_code(unsigned page, unsigned index);
// Valid until eight more images are asked for: draw it at once. NULL if there is none.
const lv_img_dsc_t *pda_emoji_image(uint32_t code);
#ifdef __cplusplus
}
#endif
