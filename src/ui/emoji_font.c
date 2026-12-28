#include "pda/emoji_font.h"
#include <string.h>

/* emoji.bin, little endian: "EMJ1", u16 drawings, u16 panel drawings, u8 text
 * pixels, u8 panel pixels, u8 pages, u8 zero, u32 codes[drawings] in order, u32
 * panel codes[], u8 page sizes[] padded to 4, then the pictures (swapped RGB565
 * + alpha): the outline of an unknown emoji, the text ones, the panel ones. */
#if LV_COLOR_DEPTH != 16 || LV_COLOR_16_SWAP != 1
#error "Emoji are stored as swapped RGB565 + alpha"
#endif
#if !LV_USE_IMGFONT
#error "Emoji need LV_USE_IMGFONT"
#endif
static const uint8_t *codes, *panel, *pages, *small, *large;
static unsigned count, panel_count, page_count, text_size, panel_size;

static uint32_t u32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

bool pda_emoji_begin(const uint8_t *data, size_t size) {
    count = panel_count = page_count = 0;
    if (!data || size < 12 || memcmp(data, "EMJ1", 4)) return false;
    const unsigned n = data[4] | data[5] << 8, m = data[6] | data[7] << 8, t = data[8], b = data[9], p = data[10];
    const size_t head = 12 + 4 * (size_t)(n + m) + ((p + 3u) & ~3u);
    if (size != head + 3 * ((size_t)(n + 1) * t * t + (size_t)m * b * b)) return false;
    codes = data + 12; panel = codes + 4 * n; pages = panel + 4 * m; small = data + head; large = small + 3 * (size_t)(n + 1) * t * t;
    count = n; panel_count = m; page_count = p; text_size = t; panel_size = b;
    return true;
}

static const lv_img_dsc_t *image(const uint8_t *data, unsigned side) {
    static lv_img_dsc_t ring[8]; static unsigned next;
    lv_img_dsc_t *out = &ring[next++ % 8];
    out->header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA; out->header.always_zero = 0; out->header.reserved = 0;
    out->header.w = side; out->header.h = side; out->data_size = 3 * side * side; out->data = data;
    return out;
}

static bool zero_width(uint32_t c) {
    return c == 0xFE0F || c == 0xFE0E || c == 0x200D || c == 0x20E3 || (c >= 0x1F3FB && c <= 0x1F3FF) || (c >= 0xE0020 && c <= 0xE007F);
}

/* Position among the pictures: 0 is the outline, -1 is not an emoji. */
static int find(uint32_t code) {
    unsigned low = 0, high = count;
    if (code < 0x2000 || !count) return -1;
    while (low < high) {
        const unsigned middle = (low + high) / 2; const uint32_t value = u32(codes + 4 * middle);
        if (value == code) return (int)middle + 1;
        if (value < code) low = middle + 1; else high = middle;
    }
    return (code >= 0x1F000 && code <= 0x1FAFF) || (code >= 0x2600 && code <= 0x27BF) ? 0 : -1;
}

static bool describe(const lv_font_t *font, lv_font_glyph_dsc_t *out, uint32_t code, uint32_t next) {
    LV_UNUSED(font); LV_UNUSED(next);
    if (zero_width(code)) { out->adv_w = out->box_w = out->box_h = 0; out->ofs_x = out->ofs_y = 0; out->bpp = 1; return true; }
    if (find(code) < 0) return false;
    out->adv_w = text_size + 1; out->box_w = out->box_h = text_size; out->ofs_x = 0; out->ofs_y = -3;
    out->bpp = LV_IMGFONT_BPP; /* The renderer draws the result of get_bitmap as a picture. */
    return true;
}

static const uint8_t *get_bitmap(const lv_font_t *font, uint32_t code) {
    const int i = find(code); LV_UNUSED(font);
    return i < 0 ? NULL : (const uint8_t *)image(small + 3 * (size_t)i * text_size * text_size, text_size);
}

const lv_font_t pda_emoji_12 = {.get_glyph_dsc = describe, .get_glyph_bitmap = get_bitmap, .line_height = 15, .base_line = 3, .fallback = &lv_font_montserrat_12};
const lv_font_t pda_emoji_14 = {.get_glyph_dsc = describe, .get_glyph_bitmap = get_bitmap, .line_height = 18, .base_line = 4, .fallback = &lv_font_montserrat_14};
const lv_font_t pda_emoji_16 = {.get_glyph_dsc = describe, .get_glyph_bitmap = get_bitmap, .line_height = 24, .base_line = 5, .fallback = &lv_font_montserrat_16};

unsigned pda_emoji_pages(void) { return page_count; }
unsigned pda_emoji_page_size(unsigned page) { return page < page_count ? pages[page] : 0; }
uint32_t pda_emoji_code(unsigned page, unsigned index) {
    unsigned at = index;
    if (index >= pda_emoji_page_size(page)) return 0;
    while (page) at += pages[--page];
    return u32(panel + 4 * at);
}
const lv_img_dsc_t *pda_emoji_image(uint32_t code) {
    for (unsigned i = 0; i < panel_count; ++i) if (u32(panel + 4 * i) == code) return image(large + 3 * (size_t)i * panel_size * panel_size, panel_size);
    return NULL;
}
