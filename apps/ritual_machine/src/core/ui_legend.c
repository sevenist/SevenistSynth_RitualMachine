// The knob legend (apps/ritual_machine/docs/DESIGN.md ADR-046, rules R14 / R15): a zone at the bottom of a tall screen that names what each column knob
// drives, laid out like the knobs themselves (from the places in the board's control table: 2 x 2 around the joystick on HWV1, 1 x 4 on
// the panel). Each cell: the knob's number, what it drives, and a bar of that value; while the knob has not caught the value a tick shows
// where the knob stands, so the way to turn is the way from the tick to the end of the bar.
//
//   HWV1 (cells 64 x 9, one line)          the panel (cells 32 x 12, two lines)
//   [1]Wav    ====------  [2]Timb ==|---   [1]Wav [2]Timb [3]Mrph [4]Lvl
//   [3]Mrph   =======---  [4]Lvl  ====--   ====-- ==|--   =====-  ==---
//
// The screens leave the zone free (ui_legend_h); the app fills the cells and draws it over the frame (app_draw_frame).
#include "core/synth_ui.h"
#include "core/controls.h"
#include "core/modifiers.h"
#include "core/ui_sprites_gen.h"
#include "core/ui_internal.h"
#include "core/ui_theme.h"
#include "ui/gui.h"
#include <stdio.h>
#include <string.h>

#define LEGEND_MIN_SCREEN_H 100      // a shorter screen has no zone (128 x 64: every row counts)
#define LEGEND_LINE_H       9        // one line of text: the 7 px font and a pixel above and below
#define LEGEND_BAR_H        3        // the bar under the label in a two-line cell
#define LEGEND_ONE_LINE_W   56       // a cell at least this wide holds its label and its bar on one line
#define LEGEND_BAR_W        22       // the bar's width in a one-line cell

typedef struct { int cols, rows; int8_t col[SYNTH_UI_COL_KNOBS], row[SYNTH_UI_COL_KNOBS]; bool any; } legend_grid_t;

// The knobs' grid from their places on the panel: distinct columns and rows, in order. A knob the board does not have keeps a cell (it drives
// nothing, and the layout stays the one of the full board).
static legend_grid_t legend_grid(void) {
    legend_grid_t lg = {0};
    int px[SYNTH_UI_COL_KNOBS], py[SYNTH_UI_COL_KNOBS];
    for (int k = 0; k < SYNTH_UI_COL_KNOBS; k++) {
        if (controls_place((control_id_t)(CTL_COL_KNOB_0 + k), &px[k], &py[k])) lg.any = true;
        else { px[k] = 200 + k; py[k] = 0; }                                // (no place: after the others, on the first row)
    }
    for (int k = 0; k < SYNTH_UI_COL_KNOBS; k++) {
        int col = 0, row = 0;
        for (int j = 0; j < SYNTH_UI_COL_KNOBS; j++) {
            bool first_x = true, first_y = true;                           // count each distinct place once
            for (int i = 0; i < j; i++) { if (px[i] == px[j]) first_x = false; if (py[i] == py[j]) first_y = false; }
            if (first_x && px[j] < px[k]) col++;
            if (first_y && py[j] < py[k]) row++;
        }
        lg.col[k] = (int8_t)col; lg.row[k] = (int8_t)row;
        if (col + 1 > lg.cols) lg.cols = col + 1;
        if (row + 1 > lg.rows) lg.rows = row + 1;
    }
    return lg;
}

static int cell_h(int cell_w) { return cell_w >= LEGEND_ONE_LINE_W ? LEGEND_LINE_H : LEGEND_LINE_H + LEGEND_BAR_H; }

int ui_legend_h(u8g2_t *g) {
    if (u8g2_GetDisplayHeight(g) < LEGEND_MIN_SCREEN_H) return 0;
    const legend_grid_t lg = legend_grid();
    if (!lg.any) return 0;
    const int ch = cell_h(u8g2_GetDisplayWidth(g) / lg.cols);
    return 2 + lg.rows * ch + (lg.rows - 1);                             // the rule and a pixel under it, the rows a pixel apart
}

bool ui_legend_shown(const synth_ui_t *ui, const rack_t *rack, bool pads) {
    if (pads) return ui->pad_fx != 1;
    return !ui->in_rack || synth_ui_on_curves_tab(ui, rack);
}

void ui_legend_cell_none(legend_cell_t *c) { memset(c, 0, sizeof *c); c->value = -1.0f; c->knob = -1.0f; c->state = -1; }

// The bar: the value filled, a thin track for the rest; the knob's place as a tick across it while it has not caught the value.
static void draw_bar(u8g2_t *g, gui_rect_t b, const legend_cell_t *c) {
    if (c->value < 0.0f || b.w < 4) return;
    const int mid = b.y + b.h / 2;
    const float v = c->value > 1.0f ? 1.0f : c->value;
    const int fill = (int)(v * (float)(b.w - 1) + 0.5f);
    u8g2_DrawHLine(g, b.x, mid, b.w);
    if (fill > 0) u8g2_DrawBox(g, b.x, b.y, fill + 1, b.h);
    else u8g2_DrawVLine(g, b.x, b.y, b.h);                                // (empty: a mark at the start so the bar reads as a bar)
    if (c->state == 0 && c->knob >= 0.0f) {
        const float k = c->knob > 1.0f ? 1.0f : c->knob;
        const int x = b.x + (int)(k * (float)(b.w - 1) + 0.5f);
        u8g2_SetDrawColor(g, 2);                                          // XOR: seen over the fill and over the track
        u8g2_DrawVLine(g, x, b.y - 2, b.h + 4);
        u8g2_SetDrawColor(g, 1);
    }
}

static void draw_cell(u8g2_t *g, gui_rect_t r, int k, const legend_cell_t *c) {
    const bool none = c->state < 0;
    const gui_rect_t line = gui_rect(r.x, r.y, r.w, LEGEND_LINE_H);
    char num[4];
    snprintf(num, sizeof num, "%d", k + 1);
    const int bw = u8g2_GetStrWidth(g, num) + 3, base = line.y + LEGEND_LINE_H - 2;
    if (none) u8g2_DrawFrame(g, line.x, line.y, bw, LEGEND_LINE_H);       // the number: filled when the knob drives something here
    else { u8g2_DrawBox(g, line.x, line.y, bw, LEGEND_LINE_H); u8g2_SetDrawColor(g, 0); }
    u8g2_DrawStr(g, line.x + 2, base, num);
    u8g2_SetDrawColor(g, 1);
    const bool one_line = r.w >= LEGEND_ONE_LINE_W;
    const int lx = line.x + bw + 2;
    const int lw = (one_line ? r.w - LEGEND_BAR_W - 2 : r.w) - (lx - r.x);
    u8g2_SetClipWindow(g, lx, line.y, lx + lw, line.y + LEGEND_LINE_H);
    u8g2_DrawStr(g, lx, base, none ? "-" : c->label);
    u8g2_SetMaxClipWindow(g);
    if (none) return;
    if (one_line) draw_bar(g, gui_rect(r.x + r.w - LEGEND_BAR_W, line.y + 3, LEGEND_BAR_W, LEGEND_BAR_H), c);
    else          draw_bar(g, gui_rect(r.x, line.y + LEGEND_LINE_H, r.w, LEGEND_BAR_H - 1), c);
}

void ui_legend_draw(u8g2_t *g, const legend_cell_t cell[SYNTH_UI_COL_KNOBS]) {
    const int h = ui_legend_h(g);
    if (!h) return;
    const int W = u8g2_GetDisplayWidth(g), top = u8g2_GetDisplayHeight(g) - h;
    const legend_grid_t lg = legend_grid();
    const int cw = W / lg.cols, ch = cell_h(cw);
    u8g2_SetDrawColor(g, 0);                                              // the zone is the legend's, whatever was drawn there
    u8g2_DrawBox(g, 0, top, W, h);
    u8g2_SetDrawColor(g, 1);
    u8g2_DrawHLine(g, 0, top, W);
    for (int k = 0; k < SYNTH_UI_COL_KNOBS; k++) {
        const gui_rect_t r = gui_rect(lg.col[k] * cw, top + 2 + lg.row[k] * (ch + 1), cw - 3, ch);
        draw_cell(g, r, k, &cell[k]);
    }
}

/* ---------------- the header's marks ---------------- */

#define BATT_W 12                    // the battery: a 10 x 7 body and its 2 px nub
#define BATT_H 7

// Drawn from `right` to the left, or (draw false) only measured: the room they take.
static int marks(u8g2_t *g, int right, int y, int h, const synth_ui_t *ui, bool draw) {
    const uint8_t color = g->draw_color, mode = g->font_decode.is_transparent;   // XOR: seen on a plain header and on a focused (filled) one
    int x = right;
    if (draw) { u8g2_SetDrawColor(g, 2); u8g2_SetFontMode(g, 1); }                 // (transparent: a letter XORs its own pixels, not its cell)
    if (ui->batt_pct >= 0) {                                              // the battery: filled as it is charged, hollow and cut when nearly empty
        x -= BATT_W;
        const int by = y + (h - BATT_H) / 2;
        const int fill = (ui->batt_pct * (BATT_W - 6) + 50) / 100;
        if (draw) {
            u8g2_DrawFrame(g, x, by, BATT_W - 2, BATT_H);
            u8g2_DrawBox(g, x + BATT_W - 2, by + 2, 2, BATT_H - 4);
            if (fill > 0) u8g2_DrawBox(g, x + 2, by + 2, fill, BATT_H - 4);
            else u8g2_DrawLine(g, x + 2, by + BATT_H - 3, x + BATT_W - 5, by + 2);   // empty: a stroke across
        }
        x -= 2;
    }
    const int my = y + (h - LEGEND_LINE_H) / 2;
    if (ui->rec_mark != REC_MARK_NONE) {                                   // recording: armed (framed) or running (inverted)
        const char *m = ui->rec_mark == REC_MARK_ERASE ? "ERS" : "REC";
        const int w = u8g2_GetStrWidth(g, m) + 3;
        x -= w;
        if (draw) {
            if (ui->rec_mark == REC_MARK_ARMED) u8g2_DrawFrame(g, x, my, w, LEGEND_LINE_H);
            else u8g2_DrawBox(g, x, my, w, LEGEND_LINE_H);
            u8g2_DrawStr(g, x + 2, my + LEGEND_LINE_H - 2, m);
        }
        x -= 2;
    }
    if (ui->hdr_keys != LAY_PLAY) {                                       // the 16 keys are steps (ADR-066), notes of a pad (ADR-072), punch keys (067)
        const char *m = ui->hdr_keys == LAY_PUNCH ? "PU" : ui->hdr_keys == LAY_CHROMA ? "CH" : "ST";
        const int w = u8g2_GetStrWidth(g, m) + 3;
        x -= w;
        if (draw) {
            u8g2_DrawFrame(g, x, my, w, LEGEND_LINE_H);
            u8g2_DrawStr(g, x + 2, my + LEGEND_LINE_H - 2, m);
        }
        x -= 2;
    }
    if (ui->layer_held >= 0) {                                            // a modifier held: "S", "M" or "SM" inverted (the legend shows its layer)
        const char *m = modifiers_layer_mark(ui->layer_held);
        const int w = u8g2_GetStrWidth(g, m) + 3;
        x -= w;
        if (draw) {
            u8g2_DrawBox(g, x, my, w, LEGEND_LINE_H);
            u8g2_DrawStr(g, x + 2, my + LEGEND_LINE_H - 2, m);
        }
        x -= 2;
    }
    if (draw) u8g2_SetDrawColor(g, color);
    if (ui->joy_xy) {                                                     // joystick XY mode is on: 8/ui_xy.png (text when there is no image)
        const gui_sprite_t *xy = ui_sprite("8/ui_xy");
        x -= xy ? xy->w : u8g2_GetStrWidth(g, "XY");
        if (draw && xy) gui_draw_sprite(g, xy, x, y + (h - xy->h) / 2);
        else if (draw) u8g2_DrawStr(g, x, my + LEGEND_LINE_H - 2, "XY");
        x -= 2;
    }
    if (draw) u8g2_SetFontMode(g, mode);
    return right - x;
}

int ui_header_marks(u8g2_t *g, int right, int y, int h, const synth_ui_t *ui) { return marks(g, right, y, h, ui, true); }

int ui_marks_w(u8g2_t *g, const synth_ui_t *ui) { return marks(g, 0, 0, UI_MARKS_H, ui, false); }

void ui_marks_draw(u8g2_t *g, const synth_ui_t *ui, int dy) {
    const int w = ui_marks_w(g, ui), W = u8g2_GetDisplayWidth(g), y = ui_tabs_h(ui) + dy;
    if (!w) return;
    u8g2_SetDrawColor(g, 0);
    u8g2_DrawBox(g, W - w, y, w, UI_MARKS_H);
    u8g2_SetDrawColor(g, 1);
    marks(g, W - 1, y, UI_MARKS_H, ui, true);
}

/* ---------------- the sections' tabs and badge (HWV2, ADR-064) ---------------- */

static ui_colour_t sec_colour(int s) {
    static const ui_colour_t c[] = {UC_SRC, UC_MOD, UC_FX, UC_OUT};          // SYNTH, SYNTH 2, PADS, PADS 2 (sec_t order)
    return c[s % 4];
}
ui_colour_t ui_section_colour(const synth_ui_t *ui) { return sec_colour(ui->hdr_colour); }

int ui_tabs_h(const synth_ui_t *ui) { return ui->hdr_sec ? UI_TABS_H : 0; }

void ui_tabs_draw(u8g2_t *g, const synth_ui_t *ui) {
    if (!ui->hdr_sec) return;
    const int W = u8g2_GetDisplayWidth(g), w = W / 4;
    const uint8_t color = g->draw_color, mode = g->font_decode.is_transparent;
    u8g2_SetMaxClipWindow(g);
    u8g2_SetFont(g, gui_default_style.font);
    u8g2_SetFontMode(g, 1);                                                  // (letters over a filled tab: their own pixels only)
    u8g2_SetDrawColor(g, 0);
    u8g2_DrawBox(g, 0, 0, W, UI_TABS_H);
    for (int k = 0; k < 4; k++) {
        const gui_rect_t r = gui_rect(k * w, 0, w - 1, UI_TABS_H - 1);
        // Shift held: each tab is a section in its own colour (the one you are in filled); else the screen's tabs in the section's
        const ui_colour_t own = ui->hdr_shift ? (ui->hdr_tab_sec[k] < 4 ? sec_colour(ui->hdr_tab_sec[k]) : UC_DIM) : ui_section_colour(ui);
        u8g2_SetDrawColor(g, 1);
        if (k == ui->hdr_tab_on) {                                           // the screen on show: filled
            ui_ink(g, own);
            u8g2_DrawBox(g, r.x, r.y, r.w, r.h);
            u8g2_SetDrawColor(g, 0);
        } else {
            ui_fill(g, r.x, r.y, r.w, r.h, UC_PANEL);
            ui_ink(g, ui->hdr_shift ? own : UC_DIM);
        }
        gui_draw_text_centered(g, r, ui->hdr_tab[k]);
        if (k == ui->hdr_tab_on && ui->hdr_pages > 1) {                      // its pages (the same key again turns them): a mark each in the gap under the tab, the one on show lit
            const int n = ui->hdr_pages < 8 ? ui->hdr_pages : 8, wid = n * 4 - 1, x0 = r.x + (r.w - wid) / 2;
            u8g2_SetDrawColor(g, 1);
            for (int i = 0; i < n; i++) {
                ui_ink(g, i == ui->hdr_page ? ui_section_colour(ui) : UC_DIM);
                u8g2_DrawBox(g, x0 + i * 4, UI_TABS_H - 1, 3, 1);
            }
        }
        ui_ink(g, UC_TEXT);
    }
    u8g2_SetFontMode(g, mode);
    u8g2_SetDrawColor(g, color);
}

int ui_section_badge(u8g2_t *g, int x, int y, int h, const synth_ui_t *ui, bool inverted) {
    const gui_rect_t r = gui_rect(x, y, u8g2_GetStrWidth(g, ui->hdr_sec) + 4, h);
    const uint8_t color = g->draw_color, mode = g->font_decode.is_transparent;
    u8g2_SetFontMode(g, 1);
    if (!inverted) ui_ink(g, ui_section_colour(ui));
    u8g2_SetDrawColor(g, inverted ? 0 : 1);
    u8g2_DrawBox(g, r.x, r.y, r.w, r.h);
    if (inverted) ui_ink(g, ui_section_colour(ui));
    u8g2_SetDrawColor(g, inverted ? 1 : 0);
    gui_draw_text_centered(g, r, ui->hdr_sec);
    ui_ink(g, UC_TEXT);
    u8g2_SetFontMode(g, mode);
    u8g2_SetDrawColor(g, color);
    return r.w;
}

/* ---------------- the header's view badge and title (ADR-046 phase 3) ---------------- */

static void cog_draw(u8g2_t *g, gui_rect_t r, bool on, ui_colour_t under) {
    if (r.w <= 0) return;
    u8g2_SetDrawColor(g, 0);
    u8g2_DrawBox(g, r.x, r.y, r.w, r.h);                       // (zoomed out a node may float under it)
    if (!on && under != UC_BG) ui_fill(g, r.x, r.y, r.w, r.h, under);
    ui_ink(g, on ? UC_TEXT : UC_DIM);                          // (colour 1: the ink; 0: the background)
    u8g2_SetDrawColor(g, 1);
    if (on) { u8g2_DrawBox(g, r.x, r.y, r.w, r.h); u8g2_SetDrawColor(g, 0); }
    const int x = r.x + r.w / 2, y = r.y + r.h / 2;
    if (r.h < 11) {                                            // a 9 px one, for a row of text
        u8g2_DrawDisc(g, x, y, 2, U8G2_DRAW_ALL);
        u8g2_DrawBox(g, x - 1, y - 4, 3, 2); u8g2_DrawBox(g, x - 1, y + 3, 3, 2);
        u8g2_DrawBox(g, x - 4, y - 1, 2, 3); u8g2_DrawBox(g, x + 3, y - 1, 2, 3);
        u8g2_DrawPixel(g, x - 3, y - 3); u8g2_DrawPixel(g, x + 3, y - 3); u8g2_DrawPixel(g, x - 3, y + 3); u8g2_DrawPixel(g, x + 3, y + 3);
        u8g2_SetDrawColor(g, on ? 1 : 0);
        u8g2_DrawPixel(g, x, y);
        u8g2_SetDrawColor(g, 1);
        ui_ink(g, UC_TEXT);
        return;
    }
    // The 11 px one, as the user drew it (2026-12-06, aseprite/screens/01): eight teeth on a ring, a rim round the hole. '#' the cog,
    // 'o' the rim (PANEL, a shade off the background; on the cursor DIM, a shade off the white box; one colour: the hole's), '.' nothing.
    static const char *const cog[11] = {
        "....###....",
        ".##.###.##.",
        ".#########.",
        "..##ooo##..",
        "###o...o###",
        "###o...o###",
        "###o...o###",
        "..##ooo##..",
        ".#########.",
        ".##.###.##.",
        "....###....",
    };
    const bool colour = ui_colour(g);
    for (int pass = 0; pass < 2; pass++) {                     // the cog, then the rim in its own ink
        if (pass == 1) {
            if (!colour) break;                                // (one colour: the rim stays the hole)
            ui_ink(g, on ? UC_DIM : UC_PANEL);
            u8g2_SetDrawColor(g, 1);
        }
        const char want = pass ? 'o' : '#';
        for (int j = 0; j < 11; j++)
            for (int i = 0; i < 11; i++)
                if (cog[j][i] == want) u8g2_DrawPixel(g, x - 5 + i, y - 5 + j);
    }
    u8g2_SetDrawColor(g, 1);
    ui_ink(g, UC_TEXT);
}
void ui_cog_draw(u8g2_t *g, gui_rect_t r, bool on) { cog_draw(g, r, on, UC_BG); }

int ui_header_cog(u8g2_t *g, int x, int y, int h, bool on, ui_colour_t under) {
    const uint8_t color = g->draw_color;
    cog_draw(g, gui_rect(x, y, UI_HEAD_COG_W, h), on, under);
    u8g2_SetDrawColor(g, color);
    return UI_HEAD_COG_W;
}

#define BADGE_W 16

int ui_view_badge(u8g2_t *g, int x, int y, int h, view_t v, bool focused) {
    char name[24];
    snprintf(name, sizeof name, "16/view_%s", synth_ui_view_name(v));
    for (char *p = name; *p; p++) if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
    const uint8_t color = g->draw_color;
    if (focused) { u8g2_SetDrawColor(g, 1); u8g2_DrawBox(g, x, y, BADGE_W, h); u8g2_SetDrawColor(g, 0); }
    const gui_sprite_t *sp = ui_sprite(name);                          // a painted icon when there is one, else the tab icons' look:
    if (sp) gui_draw_sprite(g, sp, x, y);                              // two letters in a frame
    else {
        if (!focused) u8g2_DrawFrame(g, x, y, BADGE_W, h);
        gui_draw_text_centered(g, gui_rect(x, y, BADGE_W, h), synth_ui_view_abbr(v));
    }
    u8g2_SetDrawColor(g, focused ? 1 : color);
    return BADGE_W;
}

void ui_header_title(u8g2_t *g, gui_rect_t room, const char *title, bool arrows) {
    char t[32];
    snprintf(t, sizeof t, arrows ? "< %s >" : "%s", title);
    if (arrows && u8g2_GetStrWidth(g, t) > room.w) snprintf(t, sizeof t, "<%s>", title);   // tighter
    if (u8g2_GetStrWidth(g, t) > room.w) snprintf(t, sizeof t, "%s", title);
    u8g2_SetClipWindow(g, room.x, room.y, room.x + room.w, room.y + room.h);
    gui_draw_text_centered(g, room, t);
    u8g2_SetMaxClipWindow(g);
}
