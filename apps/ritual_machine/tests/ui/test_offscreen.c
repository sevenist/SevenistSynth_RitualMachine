// The map's widgets drawn partly or wholly off the screen (the map floats and scrolls: a node can sit across any border). u8g2's
// coordinates are unsigned (U8G2_16BIT: a uint16_t): a negative position or size wraps to a huge one, and a line u8g2 then clips can run
// right across the screen (the stripes the Studio's cables had: the user, 2026-12-06). Every widget, at every position across each border,
// in colour and in one colour, must only paint inside its own box (and the cursor's 2 px outline round it).
#include "ui_test.h"
#include "core/ui_widgets.h"
#include "core/ui_theme.h"
#include <string.h>

enum { W_NODE, W_NODE_SMALL, W_TILE, W_TILE_WIDE, W_COG, W_COG_SMALL, W_KINDS };
static const int kw[W_KINDS] = {34, 24, 40, 84, 13, 11}, kh[W_KINDS] = {14, 12, 16, 30, 13, 9};

static void draw(u8g2_t *g, int kind, int x, int y, bool focused) {
    static const uw_bar_t bar[3] = {{"Cut", 0.7f, UC_R1, -1}, {"Res", 0.0f, UC_R2, 0.4f}, {"Env", 1.0f, UC_R3, -1}};
    const gui_rect_t r = gui_rect(x, y, kw[kind], kh[kind]);
    switch (kind) {
        case W_NODE:       uw_node(g, r, "12OC", UC_SRC, focused, false, bar, 3); break;
        case W_NODE_SMALL: uw_node(g, r, "3LF", UC_MOD, focused, true, NULL, 0); break;
        case W_TILE:       uw_tile(g, r, "2 FL", UC_SHP, 0.5f, focused, true); break;
        case W_TILE_WIDE:  uw_tile_wide(g, r, "1 OC", "Saw", UC_SRC, bar, 3, focused, true); break;
        default:           ui_cog_draw(g, r, focused); break;
    }
}

// The first pixel painted outside the box grown by `pad` (true: found, at *ox, *oy).
static bool stray_mono(u8g2_t *g, int x0, int y0, int x1, int y1, int *ox, int *oy) {
    const uint8_t *b = u8g2_GetBufferPtr(g);
    const int w = 8 * u8g2_GetBufferTileWidth(g), h = 8 * u8g2_GetBufferTileHeight(g);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if ((x < x0 || x >= x1 || y < y0 || y >= y1) && (b[(y / 8) * w + x] >> (y & 7) & 1)) { *ox = x; *oy = y; return true; }
    return false;
}
static bool stray_colour(const canvas_t *cv, int x0, int y0, int x1, int y1, int *ox, int *oy) {
    for (int y = 0; y < cv->h; y++)
        for (int x = 0; x < cv->w; x++)
            if ((x < x0 || x >= x1 || y < y0 || y >= y1) && canvas_get(cv, x, y) != ui_rgb(UC_BG)) { *ox = x; *oy = y; return true; }
    return false;
}

// The positions to try: every one across a border (the widget from wholly outside to wholly inside), a few in between.
static int positions(int size, int screen, int *out) {
    int n = 0;
    for (int p = -size - 3; p <= 3; p++) out[n++] = p;
    for (int p = screen - size - 3; p <= screen + 3; p++) out[n++] = p;
    for (int p = 8; p < screen - size - 3; p += 17) out[n++] = p;
    return n;
}

static void sweep(u8g2_t *g, canvas_t *cv) {
    const int W = u8g2_GetDisplayWidth(g), H = u8g2_GetDisplayHeight(g);
    int failures = 0;
    for (int kind = 0; kind < W_KINDS; kind++)
        for (int f = 0; f < 2; f++) {
            int xs[400], ys[400];
            const int nx = positions(kw[kind], W, xs), ny = positions(kh[kind], H, ys);
            for (int i = 0; i < nx; i++)
                for (int j = 0; j < ny; j++) {
                    const int x = xs[i], y = ys[j];
                    if (x > 3 && x < W - kw[kind] - 3 && y > 3 && y < H - kh[kind] - 3 && (i + j) % 3) continue;   // (inside: a third of them)
                    if (cv) canvas_clear(cv, ui_rgb(UC_BG)); else u8g2_ClearBuffer(g);
                    draw(g, kind, x, y, f);
                    int ox, oy;
                    const int x0 = x - 2, y0 = y - 2, x1 = x + kw[kind] + 2, y1 = y + kh[kind] + 2;
                    if (cv ? stray_colour(cv, x0, y0, x1, y1, &ox, &oy) : stray_mono(g, x0, y0, x1, y1, &ox, &oy)) {
                        if (failures++ < 8) printf("    widget %d (%s, %s) at %d,%d painted %d,%d\n", kind, cv ? "colour" : "one colour", f ? "focused" : "plain", x, y, ox, oy);
                    }
                }
        }
    CHECK_EQ(failures, 0);
}

TEST(offscreen_widgets_paint_only_inside_their_box_in_one_colour) {
    ui_fresh();
    u8g2_t *g = ui_app.display;
    u8g2_SetFont(g, u8g2_font_5x7_tr);
    u8g2_SetMaxClipWindow(g);
    sweep(g, NULL);
}

TEST(offscreen_widgets_paint_only_inside_their_box_in_colour) {
    static uint16_t px[128 * 160];
    static canvas_t cv;
    CHECK(canvas_init(&cv, px, 128, 160));
    ui_colour_attach(&cv);
    u8g2_t *g = canvas_u8g2(&cv);
    u8g2_SetFont(g, u8g2_font_5x7_tr);
    sweep(g, &cv);
    ui_colour_attach(NULL);
}

// A box and its text are cut on the same line: in colour the fills (ui_fill) keep inside u8g2's clip window as the text does (the map's
// view: a tile half under its edge showed its box whole and two rows of its title: the user, 2026-12-06).
TEST(in_colour_a_fill_keeps_inside_the_clip_window) {
    static uint16_t px[128 * 160];
    static canvas_t cv;
    CHECK(canvas_init(&cv, px, 128, 160));
    ui_colour_attach(&cv);
    u8g2_t *g = canvas_u8g2(&cv);
    u8g2_SetFont(g, u8g2_font_5x7_tr);
    for (int kind = 0; kind < W_KINDS; kind++)
        for (int y = 10; y <= 110; y += 5) {
            canvas_clear(&cv, ui_rgb(UC_BG));
            u8g2_SetClipWindow(g, 10, 30, 118, 100);
            draw(g, kind, 20, y, true);
            u8g2_SetMaxClipWindow(g);
            int ox, oy;
            CHECK(!stray_colour(&cv, 10, 30, 118, 100, &ox, &oy));
        }
    ui_colour_attach(NULL);
}

// Zoom 0: a node's strip holds only its bars, no empty dark slot (the user, 2026-12-06: a module with 1 or 2 values has a narrower box):
// the box 3 px narrower a value fewer, and no 2 px column inside it left in the background.
TEST(a_node_with_fewer_values_has_no_empty_bar_slot) {
    static uint16_t px[128 * 160];
    static canvas_t cv;
    CHECK(canvas_init(&cv, px, 128, 160));
    ui_colour_attach(&cv);
    u8g2_t *g = canvas_u8g2(&cv);
    u8g2_SetFont(g, u8g2_font_5x7_tr);
    static const uw_bar_t bar[3] = {{"A", 0.0f, UC_R1, -1}, {"B", 0.5f, UC_R2, -1}, {"C", 1.0f, UC_R3, -1}};
    CHECK_EQ(uw_node_bars_w(3), UW_NODE_BARS_W);
    for (int n = 1; n <= 3; n++) {
        const int w = 34 - (UW_NODE_BARS_W - uw_node_bars_w(n));
        CHECK_EQ(w, 34 - 3 * (3 - n));
        canvas_clear(&cv, ui_rgb(UC_BG));
        uw_node(g, gui_rect(20, 20, w, 14), "4LF", UC_MOD, false, false, bar, n);
        int dark_run = 0, worst = 0;
        for (int x = 20 + w - uw_node_bars_w(n); x < 20 + w - 1; x++) {   // the strip's columns, in its rows
            bool dark = true;
            for (int y = 22; y < 32; y++) dark &= canvas_get(&cv, x, y) == ui_rgb(UC_BG);
            dark_run = dark ? dark_run + 1 : 0;
            worst = dark_run > worst ? dark_run : worst;
        }
        CHECK(worst <= 1);                                                       // (1 px apart, no slot)
    }
    ui_colour_attach(NULL);
}
