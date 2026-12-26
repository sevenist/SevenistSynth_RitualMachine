// The Pads section's FX chains (a rack_t with fx set, core/rack.h; scr_pads.c puts it on screen): a declarative screen (see
// ui_screen.h). Three rows of module icons, the chains FXA / FXB / FXC; a push on a cell opens a small menu of what can be done there. The
// joystick / encoder events are handled by the generic screen code. (The synth's rack is the map, scr_map.c: ADR-054.)
//
//   [ A: its modules, +, OUT ]    up / down: the chain;  left / right: the cell;  push: the menu
//   [ B: the same ]
//   [ C: the same ]
//   one line describing the selection
// A chain that feeds another (the routing, the header) has no OUT icon: its link runs from there under its row and down the left edge into
// the chain it feeds (ADR-067).
// The menu (only the rows that apply to the cell): Edit (the module's values, on the pads' module page), Type, Insert (before the module,
// or at the chain's end on the + cell), Delete. Back closes it.
#include "core/ui_screen.h"
#include "core/ui_widgets.h"
#include "core/sprites.h"
#include "core/module_sprites.h"
#include "core/ui_sprites_gen.h"
#include <stdio.h>

_Static_assert(RACK_PITCH == MODULE_SPRITE_W + GUI_GRID, "RACK_PITCH (ui_internal.h) must be the module sprite width + one grid cell: regenerate the sprites or change it");

enum { E_ROW0, E_ROW1, E_ROW2, M_EDIT, M_TYPE, M_INSERT, M_DELETE, E_COUNT };
_Static_assert(RACK_ROWS == 3, "one element per chain");

// A row on the 8 px grid: 4 px for the selection frame, the 24 px icons, 4 px under them for the links. y from the row's top.
#define ROW_H       RACK_PITCH
#define ICON_TOP    4
#define LINE_Y      (ROW_H - 1)                     // where links that skip cells run (audio solid, modulation dotted)
// The connectors of a 24 x 24 icon (assets/UI_Sprites/README.md), y from its top: the input on the left edge, the output on the right.
#define PIN_MIX_IN_Y 6
#define PIN_OUT_Y    18
// The columns of the 8 px gap after a cell, from that cell's icon edge:
#define COL_OUT     (MODULE_SPRITE_W + 3)           // the left cell's output turns up or down here
#define COL_MIX_IN  (MODULE_SPRITE_W + 4)           // a mix link that skipped cells comes up to the right cell's mix in
#define MENU_ITEM_H 15
#define MENU_W      88

static char row_char(int row) { return (char)('A' + row); }
// The chains this one feeds (a bit each), 0: it goes to the output. As pads_graph_build builds it (platform/engine/rack_graph.cpp).
static int row_feeds(int route, int row) {
    if (route == RACK_ROUTE_AB_C) return row == 0 ? 1 << 1 : 0;
    if (route == RACK_ROUTE_ABC) return row < 2 ? 1 << (row + 1) : 0;
    if (route == RACK_ROUTE_AC_AB) return row == 0 ? 1 << 1 | 1 << 2 : 0;
    return 0;
}
static bool fx_type_ok(int t) { return rack_is_processor((module_type_t)t) && !rack_type_voice_only((module_type_t)t); }   // what a chain of the pads takes

// A module's icon: assets/UI_Sprites/24/mod_<code>.png when it exists (ui_sprites_gen.h), else the generated one (module_sprites.h).
static const gui_sprite_t *module_sprite(int type) {
    _Static_assert(MOD_TYPE_COUNT == 38, "one sprite and one code per module type (rack.h module_type_t)");
    static const gui_sprite_t *const t[MOD_TYPE_COUNT] = {&spr_mod_osc, &spr_mod_filter, &spr_mod_sat,
                                                          &spr_mod_lfo, &spr_mod_mseq, &spr_mod_env, &spr_mod_sampler, &spr_mod_eg, &spr_mod_comb,
                                                          &spr_mod_trem, &spr_mod_eq, &spr_mod_ring, &spr_mod_phaser, &spr_mod_flanger,
                                                          &spr_mod_comp, &spr_mod_delay, &spr_mod_reverb, &spr_mod_chorus, &spr_mod_spectral,
                                                          &spr_mod_cab, &spr_mod_ensemble, &spr_mod_vel, &spr_mod_hadamard, &spr_mod_follow,
                                                          &spr_mod_gain, &spr_mod_glitch, &spr_mod_mixer, &spr_mod_limit, &spr_mod_notefol, &spr_mod_random,
                                                          &spr_mod_slew, &spr_mod_math, &spr_mod_func, &spr_mod_range, &spr_mod_quant, &spr_mod_transient, &spr_mod_scope, &spr_mod_looper};
    static const char *const code[MOD_TYPE_COUNT] = {"osc", "filter", "sat", "lfo", "mseq", "env", "sampler", "eg", "comb",
                                                     "trem", "eq", "ring", "phaser", "flanger", "comp", "delay", "reverb", "chorus",
                                                     "spectral", "cab", "ensemble", "vel", "hadamard", "follow", "gain", "glitch", "mixer", "limit", "notefol", "random", "slew", "math", "func", "range", "quant", "transient", "scope", "looper"};
    char name[24];
    snprintf(name, sizeof name, "24/mod_%s", code[type]);
    const gui_sprite_t *art = ui_sprite(name);
    return art ? art : t[type];
}

/* ---------------- the cells of a row ---------------- */

// A chain's cells: its modules in slot order, the + cell (while the rack has room), the OUT.
typedef enum { CELL_MODULE, CELL_PLUS, CELL_OUT } cell_kind_t;
typedef struct { cell_kind_t kind; int slot; } cell_t;            // slot: the module (CELL_MODULE), else RACK_NONE

static int row_modules(const rack_t *r, int row, int *out) {
    int n = 0;
    for (int i = 0; i < r->count; i++) if (r->slot[i].row == row) out[n++] = i;
    return n;
}
static int row_cells(const rack_t *r, int row) { int s[RACK_MAX]; return row_modules(r, row, s) + (r->count < RACK_MAX ? 1 : 0) + 1; }
static cell_t cell_at(const rack_t *r, int row, int col) {
    int s[RACK_MAX];
    const int n = row_modules(r, row, s);
    if (col < n) return (cell_t){CELL_MODULE, s[col]};
    if (col == n && r->count < RACK_MAX) return (cell_t){CELL_PLUS, RACK_NONE};
    return (cell_t){CELL_OUT, RACK_NONE};
}
static int col_of_slot(const rack_t *r, int slot) {
    const int row = r->slot[slot].row;
    int col = 0;
    for (int i = 0; i < slot; i++) col += r->slot[i].row == row;
    return col;
}
static int out_col(const rack_t *r, int row) { return row_cells(r, row) - 1; }

/* ---------------- state helpers ---------------- */

// The selected chain: the focused row, or (menu open, focus in the menu) the one the menu was opened on.
static int sel_row(const ui_ctx_t *c) {
    const int row = c->ui->row;
    const int r = (!c->ui->rack_menu && row >= 1 && row <= RACK_ROWS) ? row - 1 : c->ui->rack_row;
    return r >= 0 && r < RACK_ROWS ? r : 0;
}
static cell_t sel_cell(const ui_ctx_t *c) { const int l = sel_row(c); return cell_at(c->rack, l, c->ui->rack_col[l]); }
static const rack_slot_t *sel_slot(const ui_ctx_t *c) { const cell_t k = sel_cell(c); return k.kind == CELL_MODULE ? &c->rack->slot[k.slot] : NULL; }
// Where Insert puts a module: before the selected one, or after the row's last module on the + cell (the end of the rack for an empty row).
static int insert_pos(const ui_ctx_t *c) {
    const cell_t k = sel_cell(c);
    if (k.kind == CELL_MODULE) return k.slot;
    int s[RACK_MAX];
    const int n = row_modules(c->rack, sel_row(c), s);
    return n ? s[n - 1] + 1 : c->rack->count;
}

// Keep every row's column valid, and the selected cell inside the visible window (one horizontal scroll for all rows, so columns line up).
static void keep_visible(const ui_ctx_t *c) {
    synth_ui_t *ui = c->ui;
    if (ui->rack_row < 0 || ui->rack_row >= RACK_ROWS) ui->rack_row = 0;
    for (int l = 0; l < RACK_ROWS; l++) {
        const int n = row_cells(c->rack, l);
        if (ui->rack_col[l] >= n) ui->rack_col[l] = n - 1;
        if (ui->rack_col[l] < 0) ui->rack_col[l] = 0;
    }
    const int col = ui->rack_col[sel_row(c)];
    if (col < ui->rack_scroll) ui->rack_scroll = col;
    if (col >= ui->rack_scroll + RACK_VIS) ui->rack_scroll = col - RACK_VIS + 1;
    if (ui->rack_scroll < 0) ui->rack_scroll = 0;
}

// The menu closes: the focus back on the cell.
static void menu_close(const ui_ctx_t *c) {
    synth_ui_t *ui = c->ui;
    ui->row = ui->rack_row + 1;
    ui->rack_menu = false;
    ui->latched = false;
}

/* ---------------- elements: the rows ---------------- */

static bool row_enabled(const ui_ctx_t *c) { return !c->ui->rack_menu; }
static bool row_adjust(const ui_ctx_t *c, int dir) {
    const int n = row_cells(c->rack, c->arg);
    c->ui->rack_col[c->arg] = (c->ui->rack_col[c->arg] + dir + n) % n;
    c->ui->rack_row = c->arg;
    return false;
}
static int first_menu_row(const ui_ctx_t *c);
static void row_activate(const ui_ctx_t *c) {
    c->ui->rack_row = c->arg;
    c->ui->rack_menu = true;
    const int first = first_menu_row(c);
    if (first <= RACK_ROWS) { c->ui->rack_menu = false; return; }      // nothing to do on this cell (an OUT)
    c->ui->row = first;
    c->ui->latched = false;
}

/* ---------------- elements: the menu ---------------- */

static bool menu_open(const ui_ctx_t *c) { return c->ui->rack_menu; }
static bool on_module_or_plus(const ui_ctx_t *c) { const cell_kind_t k = sel_cell(c).kind; return k == CELL_MODULE || k == CELL_PLUS; }

static bool type_enabled(const ui_ctx_t *c) { return menu_open(c) && on_module_or_plus(c); }
static void type_value(const ui_ctx_t *c, char *out, int n) { snprintf(out, (size_t)n, "%s", rack_type_name((module_type_t)c->ui->rack_type)); }   // (its full name: it slides when too long)
static bool type_adjust(const ui_ctx_t *c, int dir) {
    do c->ui->rack_type = (c->ui->rack_type + dir + MOD_TYPE_COUNT) % MOD_TYPE_COUNT;
    while (!fx_type_ok(c->ui->rack_type));                              // the effects only
    return false;
}

// Edit: the module's values. scr_pads.c shows that page when fx_edit_id is set.
static bool edit_enabled(const ui_ctx_t *c) { return menu_open(c) && sel_slot(c) != NULL; }
static void edit_activate(const ui_ctx_t *c) { c->ui->fx_edit_id = sel_slot(c)->id; menu_close(c); }

static bool insert_enabled(const ui_ctx_t *c) {
    return type_enabled(c) && rack_can_insert(c->rack, insert_pos(c), sel_row(c), (module_type_t)c->ui->rack_type);
}
static void insert_activate(const ui_ctx_t *c) {                   // the new module takes the cell, in its chain
    if (rack_insert_row(c->rack, insert_pos(c), sel_row(c), (module_type_t)c->ui->rack_type)) c->ui->rack_dirty = true;
    menu_close(c);
}

static bool delete_enabled(const ui_ctx_t *c) { return menu_open(c) && sel_slot(c) != NULL; }
static void delete_activate(const ui_ctx_t *c) {
    if (rack_delete(c->rack, sel_cell(c).slot)) c->ui->rack_dirty = true;
    menu_close(c);
}

// Back closes the cell's menu; it never deletes (ADR-046 rule R10: the menu's Delete does). False: nothing to close here (the menu goes up).
static bool back(const ui_ctx_t *c) {
    if (!c->ui->rack_menu) return false;
    menu_close(c);
    return true;
}

/* ---------------- drawing ---------------- */

// Cell `col` is visible while it is inside the window; its icon's left edge is cell_x(), its top the row's top + ICON_TOP.
#define CELL_GAP ((RACK_PITCH - MODULE_SPRITE_W) / 2)           // 4: from a cell's edge to its icon
static bool cell_vis(int sc, int col) { return col >= sc && col < sc + RACK_VIS; }
static int cell_x(gui_rect_t r, int sc, int col) { return r.x + (r.w - RACK_VIS * RACK_PITCH) / 2 + (col - sc) * RACK_PITCH + CELL_GAP; }

// The cells without a module: assets/UI_Sprites/24/slot_<empty|out>.png, or the generated ones.
static const gui_sprite_t *slot_sprite(cell_kind_t k) {
    const char *name = k == CELL_OUT ? "24/slot_out" : "24/slot_empty";
    const gui_sprite_t *art = ui_sprite(name);
    return art ? art : k == CELL_OUT ? &spr_slot_out : &spr_slot_empty;
}

// Lines between two points in any order, solid or dotted (a dotted line has a pixel every second step).
static void line_h(u8g2_t *g, int x0, int x1, int y, bool solid) {
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    for (int x = x0; x <= x1; x += solid ? 1 : 2) u8g2_DrawPixel(g, x, y);
}
static void line_v(u8g2_t *g, int x, int y0, int y1, bool solid) {
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    for (int y = y0; y <= y1; y += solid ? 1 : 2) u8g2_DrawPixel(g, x, y);
}

static void row_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)latched;
    const rack_t *rk = c->rack;
    const int row = c->arg, y = r.y + ICON_TOP, sc = c->ui->rack_scroll, n = row_cells(rk, row);
    for (int col = sc; col < sc + RACK_VIS && col < n; col++) {
        const cell_t k = cell_at(rk, row, col);
        const int x = cell_x(r, sc, col);
        if (k.kind == CELL_OUT && row_feeds(rk->fx_route, row)) continue;          // (its link goes on: draw_extra)
        if (k.kind != CELL_MODULE) {
            ui_ink(g, k.kind == CELL_OUT ? UC_OUT : UC_UTL);
            gui_draw_sprite(g, slot_sprite(k.kind), x, y);
        } else {
            ui_ink(g, ui_family((module_type_t)rk->slot[k.slot].type));   // (in colour: each module in its family's colour, as on the map)
            gui_draw_sprite(g, module_sprite(rk->slot[k.slot].type), x, y);
        }
        ui_ink(g, UC_TEXT);
    }
    if (row != sel_row(c)) return;
    const int col = c->ui->rack_col[row];                           // the selected cell: a frame, doubled while the row (or its menu) has the focus
    if (cell_vis(sc, col)) {
        const int sx = cell_x(r, sc, col);
        ui_ink(g, UC_CURSOR);
        u8g2_DrawFrame(g, (u8g2_uint_t)(sx - 2), (u8g2_uint_t)(y - 2), MODULE_SPRITE_W + 4, MODULE_SPRITE_H + 4);
        if (focused || c->ui->rack_menu) u8g2_DrawFrame(g, (u8g2_uint_t)(sx - 3), (u8g2_uint_t)(y - 3), MODULE_SPRITE_W + 6, MODULE_SPRITE_H + 6);
    }
    const int my = y + MODULE_SPRITE_H / 2;                         // scroll arrows when cells of this row are hidden
    if (sc > 0) gui_draw_arrow(g, r.x, my, 'l', 3);
    if (sc + RACK_VIS < n) gui_draw_arrow(g, r.x + r.w - 1, my, 'r', 3);
    ui_ink(g, UC_TEXT);
}

// A menu row: its box cleared with a margin so the menu reads as one popup over the rows; the popup's border around the rows.
static void menu_item_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched);

/* ---------------- links between the fixed connectors (assets/UI_Sprites/README.md) ---------------- */

// Where a link meets the cell at `col`: its icon's left edge while visible, else the window border on its side.
static int link_x(gui_rect_t r, int sc, int col, bool *vis) {
    *vis = cell_vis(sc, col);
    return *vis ? cell_x(r, sc, col) : col < sc ? r.x : r.x + r.w - 1;
}

// Mix link inside one row, from column a's output to column b's mix in (a < b). Neighbours: out of a, up the gap, into b. Otherwise down
// the gap after a, along the row's link line, up the gap before b.
static void audio_link(u8g2_t *g, gui_rect_t r, int sc, int a, int b, bool solid) {
    bool va, vb;
    const int xa = link_x(r, sc, a, &va), xb = link_x(r, sc, b, &vb), top = r.y + ICON_TOP;
    const int yo = top + PIN_OUT_Y, yi = top + PIN_MIX_IN_Y, yl = r.y + LINE_Y;
    if (!va && !vb && (a < sc) == (b < sc)) return;
    int x0 = xa, x1 = xb;
    if (b == a + 1) {
        if (va) { x0 = xa + COL_OUT; line_h(g, xa + MODULE_SPRITE_W - 1, x0, yo, solid); line_v(g, x0, yo, yi, solid); }
        line_h(g, x0, xb, yi, solid);
        return;
    }
    if (va) { x0 = xa + COL_OUT; line_h(g, xa + MODULE_SPRITE_W - 1, x0, yo, solid); line_v(g, x0, yo, yl, solid); }
    if (vb) { x1 = xb - RACK_PITCH + COL_MIX_IN; line_h(g, x1, xb, yi, solid); line_v(g, x1, yi, yl, solid); }
    line_h(g, x0, x1, yl, solid);
}

// The routing's link out of a chain (row ra), from its last module at column `last` (-1: it has none, from the + cell) into the chain it
// feeds (row rb): under its row, down the left edge, into that row's first cell.
static void route_link(u8g2_t *g, int sc, int last, gui_rect_t ra, gui_rect_t rb) {
    bool vis;
    const int xa = link_x(ra, sc, last < 0 ? 0 : last, &vis), from = ra.y + ICON_TOP + (last < 0 ? PIN_MIX_IN_Y : PIN_OUT_Y);
    const int yl = ra.y + LINE_Y, yb = rb.y + ICON_TOP + PIN_MIX_IN_Y, xd = vis ? xa + COL_OUT : xa;
    if (vis) line_h(g, xa + MODULE_SPRITE_W - 1, xd, from, true);
    line_v(g, xd, from, yl, true);
    line_h(g, ra.x, xd, yl, true);
    line_v(g, ra.x, yl, yb, true);
    line_h(g, ra.x, sc == 0 ? cell_x(rb, sc, 0) : ra.x + 2, yb, true);
}

/* ---------------- layout and what is drawn behind the elements ---------------- */

static bool info_fits(gui_rect_t area) { return RACK_ROWS * ROW_H + GUI_GRID <= area.h; }
static const el_def_t elements[E_COUNT];

static void layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    (void)g; (void)st;
    keep_visible(c);
    const gui_rect_t away = gui_rect(area.x, area.y + area.h + 8, area.w, ROW_H);
    const bool all = RACK_ROWS * ROW_H <= area.h;                  // a short screen shows only the selected chain
    for (int l = 0; l < RACK_ROWS; l++)
        rect[E_ROW0 + l] = all ? gui_rect(area.x, area.y + l * ROW_H, area.w, ROW_H) : l == sel_row(c) ? gui_rect(area.x, area.y, area.w, ROW_H) : away;
    // the menu: its enabled rows stacked in a box over the rows; the others out of the way (not drawn: EF_HIDE_WHEN_DISABLED)
    int y = area.y + 2;
    for (int i = M_EDIT; i < E_COUNT; i++) {
        const ui_ctx_t x = {c->ui, c->rack, elements[i].arg};
        if (elements[i].enabled(&x)) { rect[i] = gui_rect(area.x + (area.w - MENU_W) / 2, y, MENU_W, MENU_ITEM_H - 1); y += MENU_ITEM_H; }
        else rect[i] = gui_rect(0, area.y + area.h + 8, MENU_W, MENU_ITEM_H - 1);
    }
}

// One line describing the selected cell: "<row> <what>".
static void describe(const ui_ctx_t *c, char *buf, int n) {
    const rack_t *r = c->rack;
    const cell_t k = sel_cell(c);
    const int row = sel_row(c);
    char what[28];
    if (k.kind == CELL_MODULE) {
        rack_describe(r, k.slot, what, sizeof what);
        snprintf(buf, (size_t)n, "%c %s", row_char(row), what);
        return;
    }
    if (k.kind == CELL_PLUS) snprintf(what, sizeof what, "+ %s", rack_type_name((module_type_t)c->ui->rack_type));
    else {
        const int to = row_feeds(r->fx_route, row);
        snprintf(what, sizeof what, "%s", !to ? "to the output" : to == 6 ? "into chains B and C" : to == 2 ? "into chain B" : "into chain C");
    }
    snprintf(buf, (size_t)n, "%c %s", row_char(row), what);
}

static void draw_extra(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, const gui_rect_t *rect) {
    (void)st;
    const rack_t *r = c->rack;
    const int sc = c->ui->rack_scroll;
    // each chain's links, ending at its OUT cell
    ui_ink(g, UC_UTL);
    for (int l = 0; l < RACK_ROWS; l++) {
        const gui_rect_t row = rect[E_ROW0 + l];
        if (row.y > area.y + area.h) continue;
        int prev_col = -1;                                          // the cell the next link starts from (-1: none yet)
        for (int i = 0; i < r->count; i++) {
            if (r->slot[i].row != l || !rack_slot_is_audio(r, i)) continue;
            if (prev_col >= 0) audio_link(g, row, sc, prev_col, col_of_slot(r, i), true);
            prev_col = col_of_slot(r, i);
        }
        const int feeds = row_feeds(r->fx_route, l);
        if (prev_col >= 0 && !feeds) audio_link(g, row, sc, prev_col, out_col(r, l), true);
        for (int to = 0; to < RACK_ROWS; to++)
            if (feeds >> to & 1 && rect[E_ROW0 + to].y <= area.y + area.h) route_link(g, sc, prev_col, row, rect[E_ROW0 + to]);
    }
    ui_ink(g, UC_TEXT);
    // one line describing the selection, under the rows
    if (info_fits(area)) {
        char buf[32];
        describe(c, buf, sizeof buf);
        gui_draw_text_centered(g, gui_rect(area.x, area.y + RACK_ROWS * ROW_H, area.w, GUI_GRID), buf);
    }
}

static int first_menu_row(const ui_ctx_t *c) {
    for (int i = M_EDIT; i < E_COUNT; i++) { const ui_ctx_t x = {c->ui, c->rack, elements[i].arg}; if (elements[i].enabled(&x)) return i + 1; }
    return c->ui->rack_row + 1;
}

static void menu_item_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    // which menu row this is, and whether it is the first / last one shown
    int me = -1, first = -1, last = -1;
    for (int i = M_EDIT; i < E_COUNT; i++) {
        const ui_ctx_t x = {c->ui, c->rack, elements[i].arg};
        if (!elements[i].enabled(&x)) continue;
        if (first < 0) first = i;
        last = i;
    }
    for (int i = M_EDIT; i < E_COUNT; i++) if (elements[i].draw == menu_item_draw && elements[i].arg == c->arg) me = i;
    u8g2_SetDrawColor(g, 0);
    u8g2_DrawBox(g, (u8g2_uint_t)(r.x - 3), (u8g2_uint_t)(r.y - (me == first ? 3 : 0)), (u8g2_uint_t)(r.w + 6), (u8g2_uint_t)(r.h + 1 + (me == first ? 3 : 0) + (me == last ? 2 : 0)));
    u8g2_SetDrawColor(g, 1);
    const int top = r.y - (me == first ? 3 : 0), bot = r.y + r.h + (me == last ? 2 : 0);
    ui_ink(g, UC_FX);
    line_v(g, r.x - 3, top, bot, true);
    line_v(g, r.x + r.w + 2, top, bot, true);
    if (me == first) line_h(g, r.x - 3, r.x + r.w + 2, top, true);
    if (me == last) line_h(g, r.x - 3, r.x + r.w + 2, bot, true);
    ui_ink(g, UC_TEXT);
    const el_def_t *e = &elements[me];
    const gui_state_t state = latched ? GUI_LATCHED : focused ? GUI_FOCUSED : GUI_PLAIN;
    if (e->kind == EL_BUTTON) { uw_button(g, st, r, e->label, UC_FX, state); return; }
    char val[24] = "";
    if (e->value) e->value(c, val, sizeof val);
    uw_field(g, st, r, e->label, val, UC_FX, state, false);
}

/* ---------------- the table ---------------- */

#define ROW(l)  {"", EL_DIRECT, (l), 0, 1, NULL, row_adjust, row_activate, row_draw, row_enabled, NULL, (l), 0}
#define ITEM(label, kind, row, value, adjust, activate, enabled, arg) \
    {label, kind, (row), 0, 1, value, adjust, activate, menu_item_draw, enabled, NULL, (arg), EF_HIDE_WHEN_DISABLED}
static const el_def_t elements[E_COUNT] = {
    [E_ROW0]   = ROW(0), [E_ROW1] = ROW(1), [E_ROW2] = ROW(2),
    [M_EDIT]   = ITEM("Edit",   EL_BUTTON, M_EDIT,   NULL,         NULL,         edit_activate,   edit_enabled,   M_EDIT),
    [M_TYPE]   = ITEM("Type",   EL_VALUE,  M_TYPE,   type_value,   type_adjust,  NULL,            type_enabled,   M_TYPE),
    [M_INSERT] = ITEM("Insert", EL_BUTTON, M_INSERT, NULL,         NULL,         insert_activate, insert_enabled, M_INSERT),
    [M_DELETE] = ITEM("Delete", EL_BUTTON, M_DELETE, NULL,         NULL,         delete_activate, delete_enabled, M_DELETE),
};

// After every edit: keep the selection valid and in view.
static void after_edit(const ui_ctx_t *c) { keep_visible(c); }

const screen_def_t scr_rack_screen = {elements, E_COUNT, false, false, layout, back, after_edit, draw_extra};
