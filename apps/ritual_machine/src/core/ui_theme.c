#include "core/ui_theme.h"
#include "hal/hal_display.h"
#include "ui/gui.h"

static canvas_t *g_canvas;

// a over b, 35 %: a family's dim colour over a tile (computed by the compiler)
#define CH(v, s) (((v) >> (s)) & 0xFF)
#define DIM(a, b) CANVAS_RGB((CH(a, 16) * 35 + CH(b, 16) * 65) / 100, (CH(a, 8) * 35 + CH(b, 8) * 65) / 100, (CH(a, 0) * 35 + CH(b, 0) * 65) / 100)
#define TILE 0x161C28
#define SRC 0x3DDC84
#define SHP 0xA87BFF
#define MOD 0xFFB020
#define FX  0x35C2E8
#define UTL 0x8A93A3
#define OUT 0xFF5A5F
#define R1 0xFFC800                     // the LED palette's Yellow, Pink and Sky (led_roles.c: led_map_knob_shade), so a screen bar and
#define R2 0xFF008C                     // the LED of the knob that drives it are the same colour
#define R3 0x3C78FF

static uint16_t palette[UI_PALETTE_N] = {       // (the second half is made by ui_palette)
    [UC_BG] = CANVAS_HEX(0x000000), [UC_PANEL] = CANVAS_HEX(0x141A24), [UC_TILE] = CANVAS_HEX(TILE),
    [UC_TEXT] = CANVAS_HEX(0xE8ECF2), [UC_DIM] = CANVAS_HEX(0x5A6272), [UC_CURSOR] = CANVAS_HEX(0xFFFFFF), [UC_HILITE] = CANVAS_HEX(0x2A2410),
    [UC_SRC] = CANVAS_HEX(SRC), [UC_SHP] = CANVAS_HEX(SHP), [UC_MOD] = CANVAS_HEX(MOD), [UC_FX] = CANVAS_HEX(FX),
    [UC_UTL] = CANVAS_HEX(UTL), [UC_OUT] = CANVAS_HEX(OUT), [UC_GATE] = CANVAS_HEX(0xFF4FD8),
    [UC_SRC_DIM] = DIM(SRC, TILE), [UC_SHP_DIM] = DIM(SHP, TILE), [UC_MOD_DIM] = DIM(MOD, TILE), [UC_FX_DIM] = DIM(FX, TILE),
    [UC_UTL_DIM] = DIM(UTL, TILE), [UC_OUT_DIM] = DIM(OUT, TILE),
    [UC_R1] = CANVAS_HEX(R1), [UC_R2] = CANVAS_HEX(R2), [UC_R3] = CANVAS_HEX(R3),
    [UC_R1_DIM] = DIM(R1, TILE), [UC_R2_DIM] = DIM(R2, TILE), [UC_R3_DIM] = DIM(R3, TILE),
};

#define SHADE 50                       // what is left of a colour behind a pie, of 256

const uint16_t *ui_palette(void) {
    for (int i = 0; i < UC_COUNT; i++) {
        const uint16_t v = palette[i];
        palette[UC_COUNT + i] = (uint16_t)(((((v >> 11) * SHADE) >> 8) << 11) | (((((v >> 5) & 0x3F) * SHADE) >> 8) << 5) | (((v & 0x1F) * SHADE) >> 8));
    }
    return palette;
}

// What the canvas is given for a theme colour: its palette index on an indexed canvas, the colour itself on an RGB565 one.
static uint16_t value(ui_colour_t c) { return g_canvas->idx ? (uint16_t)c : palette[c]; }

void ui_colour_attach(canvas_t *c) {
    g_canvas = c;
    if (c) canvas_color(c, value(UC_TEXT), value(UC_BG));
}

bool ui_colour(const u8g2_t *g) { return g_canvas && g == canvas_u8g2(g_canvas); }

uint16_t ui_rgb(ui_colour_t c) { return palette[c]; }

ui_colour_t ui_dim(ui_colour_t family) {
    switch (family) {
        case UC_SRC: return UC_SRC_DIM;
        case UC_SHP: return UC_SHP_DIM;
        case UC_MOD: return UC_MOD_DIM;
        case UC_FX:  return UC_FX_DIM;
        case UC_UTL: return UC_UTL_DIM;
        case UC_OUT: return UC_OUT_DIM;
        case UC_R1:  return UC_R1_DIM;
        case UC_R2:  return UC_R2_DIM;
        case UC_R3:  return UC_R3_DIM;
        default:     return UC_TILE;
    }
}

static ui_colour_t g_accent = UC_UTL;
void        ui_accent_set(ui_colour_t c) { g_accent = c; }
ui_colour_t ui_accent(void) { return g_accent; }

void ui_ink(u8g2_t *g, ui_colour_t c) { if (ui_colour(g)) canvas_color(g_canvas, value(c), value(UC_BG)); }

// (a screen with the neutral accent keeps its popups white: grey would read as switched off)
void ui_style_ink(u8g2_t *g, int role) {
    ui_ink(g, role == GUI_INK_ACCENT && ui_accent() != UC_UTL ? ui_accent() : role == GUI_INK_DIM ? UC_DIM : UC_TEXT);
}

void ui_style_shade(u8g2_t *g) {
    if (!ui_colour(g)) {                                            // one colour: every other pixel off
        const int w = u8g2_GetDisplayWidth(g), h = u8g2_GetDisplayHeight(g);
        u8g2_SetDrawColor(g, 0);
        for (int y = 0; y < h; y++)
            for (int x = y & 1; x < w; x += 2) u8g2_DrawPixel(g, x, y);
        u8g2_SetDrawColor(g, 1);
        return;
    }
    if (!g_canvas->idx) { canvas_scale(g_canvas, SHADE); return; }
    static uint8_t map[256];                                        // a colour to its darkened twin; the twins stay
    for (int i = 0; i < 256; i++) map[i] = (uint8_t)(i < UC_COUNT ? i + UC_COUNT : i);
    canvas_remap(g_canvas, map);
}

// (inside u8g2's clip window, as its own drawing: a box and its text are cut on the same line)
void ui_fill(u8g2_t *g, int x, int y, int w, int h, ui_colour_t c) {
    if (!ui_colour(g)) return;
    int x0 = x, y0 = y, x1 = x + w, y1 = y + h;
    if (x0 < (int)g->clip_x0) x0 = (int)g->clip_x0;
    if (y0 < (int)g->clip_y0) y0 = (int)g->clip_y0;
    if (x1 > (int)g->clip_x1) x1 = (int)g->clip_x1;
    if (y1 > (int)g->clip_y1) y1 = (int)g->clip_y1;
    if (x1 > x0 && y1 > y0) canvas_fill(g_canvas, x0, y0, x1 - x0, y1 - y0, value(c));
}

void ui_clear(u8g2_t *g) {
    if (ui_colour(g)) {
        canvas_clear(g_canvas, value(UC_BG));
        canvas_color(g_canvas, value(UC_TEXT), value(UC_BG));
    }
    u8g2_ClearBuffer(g);                       // (the canvas keeps u8g2's one-bit buffer for its bookkeeping: cleared too)
}

// An indexed canvas of the screen's size is handed over without a copy (display_swap_indexed): every frame of this app starts with
// ui_clear, so the buffer given back for the next one needs no content (20 KB less copied in PSRAM a frame on HWV2).
static const uint8_t *g_sent;
const uint8_t *ui_frame_sent(int *w, int *h) {
    *w = DISPLAY_WIDTH;
    *h = DISPLAY_HEIGHT;
    return g_sent;
}

void ui_frame_send(u8g2_t *g) {
    if (!ui_colour(g)) { display_send(g); return; }
    if (g_canvas->idx && g_canvas->w == DISPLAY_WIDTH && g_canvas->h == DISPLAY_HEIGHT) {
        g_sent = g_canvas->idx;
        uint8_t *next = display_swap_indexed(g_canvas->idx, g_canvas->palette);
        if (next) g_canvas->idx = next;
        return;
    }
    canvas_send(g_canvas);
}

ui_colour_t ui_family(module_type_t t) {
    switch (t) {
        case MOD_OSC: case MOD_SAMPLER: return UC_SRC;
        case MOD_FILTER: case MOD_SAT: case MOD_COMB: case MOD_EQ: case MOD_GAIN: case MOD_MIXER: return UC_SHP;
        case MOD_LFO: case MOD_MSEQ: case MOD_ENV: case MOD_EG: case MOD_VEL: case MOD_FOLLOW: case MOD_NOTEFOL: case MOD_RANDOM: case MOD_SLEW: case MOD_MATH: case MOD_FUNC: case MOD_RANGE: case MOD_QUANT: return UC_MOD;
        default: return UC_FX;
    }
}
