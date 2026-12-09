// The RACK tab of the menu: a declarative screen (see ui_screen.h). The rack's rows (ADR-041) are three rows of module icons: branch 1,
// branch 2 and row M (the chain on their sum); a push on a cell opens a small menu of what can be done there. The joystick / encoder
// events are handled by the generic screen code. FM and Strings have no branches: only row M is shown.
//
//   [header: < RACK >]                         focus: joystick up from the first row
//   [ 1: its modules, +, OUT (to the MIX) ]    up / down: the row;  left / right: the cell;  push: the menu;  Back: delete the module
//   [ 2: the same ]
//   [ M: MIX, its modules, +, OUT ]
//   one line describing the selection
// A per-voice module is drawn as a small stack (with more than one voice), a shared one flat; a branch's shared start carries the Para badge.
// The menu (only the rows that apply to the cell): Type, Insert (before the module, or at the row's end on the + cell), Tgt / Prm / Dpth
// (a modulator), Row (move the module), Para (a branch processor: from here on the branch runs once on the sum of its voices), PEnv (the
// shared start: how the shared envelopes follow the keys), Lvl1 / Pan1 / Lvl2 / Pan2 (the MIX cell: each branch's level and pan), Delete.
// Back closes it.
//
// The same page shows the Pads section's FX chains (a rack_t with fx set, core/rack.h; scr_pads.c puts it on screen): the rows are FXA /
// FXB / FXC, there is no MIX, no Para and no modulators, and the menu of a module starts with Edit (its values, on the pads' module page).
#include "core/ui_screen.h"
#include "core/sprites.h"
#include "core/module_sprites.h"
#include "core/ui_sprites_gen.h"
#include <stdio.h>

_Static_assert(RACK_PITCH == MODULE_SPRITE_W + GUI_GRID, "RACK_PITCH (ui_internal.h) must be the module sprite width + one grid cell: regenerate the sprites or change it");

enum { E_ROW0, E_ROW1, E_ROW2, M_EDIT, M_TYPE, M_INSERT, M_DELETE, E_COUNT };
_Static_assert(RACK_ROWS == 3 && ROW_M == 2, "one element per row");

// A row on the 8 px grid: 4 px for the selection frame, the 24 px icons, 4 px under them for the links. y from the row's top.
#define ROW_H       RACK_PITCH
#define ICON_TOP    4
#define LINE_Y      (ROW_H - 1)                     // where links that skip cells run (audio solid, modulation dotted)
// The connectors of a 24 x 24 icon (assets/UI_Sprites/README.md), y from its top: mix in and mod in on the left edge, one output on
// the right edge (mix out for a sound module, mod out for a modulator).
#define PIN_MIX_IN_Y 6
#define PIN_MOD_IN_Y 18
#define PIN_OUT_Y    18
// The columns of the 8 px gap after a cell, from that cell's icon edge:
#define COL_OUT     (MODULE_SPRITE_W + 3)           // the left cell's output turns up or down here
#define COL_MIX_IN  (MODULE_SPRITE_W + 4)           // a mix link that skipped cells comes up to the right cell's mix in
#define COL_MOD_IN  (MODULE_SPRITE_W + 7)           // a mod link comes up to the right cell's mod in
#define STACK       2                               // a per-voice module's stack: the card behind it, this many px up and right
#define MENU_ITEM_H 15
#define MENU_W      88

static const char row_label[RACK_ROWS] = {'1', '2', 'M'};
static char row_char(const rack_t *r, int row) { return r->fx ? (char)('A' + row) : row_label[row]; }
static bool fx_type_ok(int t) { return rack_is_processor((module_type_t)t) && !rack_type_voice_only((module_type_t)t); }   // what a chain of the pads takes

// A module's icon: assets/UI_Sprites/24/mod_<code>.png when it exists (ui_sprites_gen.h), else the generated one (module_sprites.h).
static const gui_sprite_t *module_sprite(int type) {
    _Static_assert(MOD_TYPE_COUNT == 28, "one sprite and one code per module type (rack.h module_type_t)");
    static const gui_sprite_t *const t[MOD_TYPE_COUNT] = {&spr_mod_osc, &spr_mod_filter, &spr_mod_sat,
                                                          &spr_mod_lfo, &spr_mod_mseq, &spr_mod_env, &spr_mod_sampler, &spr_mod_eg, &spr_mod_comb,
                                                          &spr_mod_trem, &spr_mod_eq, &spr_mod_ring, &spr_mod_phaser, &spr_mod_flanger,
                                                          &spr_mod_comp, &spr_mod_delay, &spr_mod_reverb, &spr_mod_chorus, &spr_mod_spectral,
                                                          &spr_mod_cab, &spr_mod_ensemble, &spr_mod_vel, &spr_mod_hadamard, &spr_mod_follow,
                                                          &spr_mod_gain, &spr_mod_glitch, &spr_mod_mixer, &spr_mod_limit};
    static const char *const code[MOD_TYPE_COUNT] = {"osc", "filter", "sat", "lfo", "mseq", "env", "sampler", "eg", "comb",
                                                     "trem", "eq", "ring", "phaser", "flanger", "comp", "delay", "reverb", "chorus",
                                                     "spectral", "cab", "ensemble", "vel", "hadamard", "follow", "gain", "glitch", "mixer", "limit"};
    char name[24];
    snprintf(name, sizeof name, "24/mod_%s", code[type]);
    const gui_sprite_t *art = ui_sprite(name);
    return art ? art : t[type];
}

/* ---------------- the cells of a row ---------------- */

// A row's cells: its modules in slot order, the + cell (while the rack has room), the OUT. (The synth: rows are only where the map
// draws a module, ADR-054; the pads: the chains.)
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
static bool row_shown(const rack_t *r, int row) { return row == ROW_M || synth_type_is_rack(r->cfg.type); }

/* ---------------- state helpers ---------------- */

// The selected row: the focused row, or (menu open, focus in the menu) the row the menu was opened on.
static int sel_row(const ui_ctx_t *c) {
    const int row = c->ui->row;
    const int r = (!c->ui->rack_menu && row >= 1 && row <= RACK_ROWS) ? row - 1 : c->ui->rack_row;
    return row_shown(c->rack, r) ? r : ROW_M;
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
    if (!row_shown(c->rack, ui->rack_row)) ui->rack_row = ROW_M;
    for (int l = 0; l < RACK_ROWS; l++) {
        const int n = row_cells(c->rack, l);
        if (ui->rack_col[l] >= n) ui->rack_col[l] = n - 1;
        if (ui->rack_col[l] < 0) ui->rack_col[l] = 0;
    }
    const int col = ui->rack_col[sel_row(c)];
    if (col < ui->rack_scroll) ui->rack_scroll = col;
    if (col >= ui->rack_scroll + RACK_VIS) ui->rack_scroll = col - RACK_VIS + 1;
    if (ui->rack_scroll < 0) ui->rack_scroll = 0;
    const cell_t k = sel_cell(c);
    ui->rack_cur = k.kind == CELL_MODULE ? k.slot : c->rack->count;  // the old cursor (jump slots, other screens): the module, else past the end
}

// The menu closes: the focus back on the cell.
static void menu_close(const ui_ctx_t *c) {
    synth_ui_t *ui = c->ui;
    ui->row = ui->rack_row + 1;
    ui->rack_menu = false;
    ui->latched = false;
}

/* ---------------- elements: the rows ---------------- */

static bool row_enabled(const ui_ctx_t *c) { return !c->ui->rack_menu && row_shown(c->rack, c->arg); }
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
    while (c->rack->fx && !fx_type_ok(c->ui->rack_type));               // the pads' chains: the effects only
    return false;
}

// Edit (the pads' FX rack): the module's values. scr_pads.c shows that page when fx_edit_id is set.
static bool edit_enabled(const ui_ctx_t *c) { return menu_open(c) && c->rack->fx && sel_slot(c) != NULL; }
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

// Back: closes the menu; on a row, deletes the selected module.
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

// The Para badge (8/ui_para.png) on the icon's top right corner; without the image, a small framed box.
static void para_badge(u8g2_t *g, int x, int y) {
    const gui_sprite_t *b = ui_sprite("8/ui_para");
    const int bx = x + MODULE_SPRITE_W - 8, by = y;
    if (b) { gui_draw_sprite(g, b, bx, by); return; }
    u8g2_SetDrawColor(g, 0); u8g2_DrawBox(g, (u8g2_uint_t)bx, (u8g2_uint_t)by, 8, 8);
    u8g2_SetDrawColor(g, 1); u8g2_DrawFrame(g, (u8g2_uint_t)bx, (u8g2_uint_t)by, 8, 8); u8g2_DrawBox(g, (u8g2_uint_t)(bx + 2), (u8g2_uint_t)(by + 2), 4, 4);
}

static void row_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)latched;
    const rack_t *rk = c->rack;
    const int row = c->arg, y = r.y + ICON_TOP, sc = c->ui->rack_scroll, n = row_cells(rk, row);
    const bool voices = synth_config_voices(&rk->cfg) > 1;
    for (int col = sc; col < sc + RACK_VIS && col < n; col++) {
        const cell_t k = cell_at(rk, row, col);
        const int x = cell_x(r, sc, col);
        if (k.kind != CELL_MODULE) { gui_draw_sprite(g, slot_sprite(k.kind), x, y); continue; }
        const rack_slot_t *s = &rk->slot[k.slot];
        if (voices && rack_is_audio((module_type_t)s->type) && !rack_slot_is_shared(rk, k.slot)) {   // per voice: a card behind it
            line_h(g, x + STACK, x + MODULE_SPRITE_W - 1 + STACK, y - STACK, true);
            line_v(g, x + MODULE_SPRITE_W - 1 + STACK, y - STACK, y + MODULE_SPRITE_H - 1 - STACK, true);
        }
        gui_draw_sprite(g, module_sprite(s->type), x, y);
        if (s->para && rack_can_para(rk, k.slot)) para_badge(g, x, y);
    }
    if (row != sel_row(c)) return;
    const int col = c->ui->rack_col[row];                           // the selected cell: a frame, doubled while the row (or its menu) has the focus
    if (cell_vis(sc, col)) {
        const int sx = cell_x(r, sc, col);
        u8g2_DrawFrame(g, (u8g2_uint_t)(sx - 2), (u8g2_uint_t)(y - 2), MODULE_SPRITE_W + 4, MODULE_SPRITE_H + 4);
        if (focused || c->ui->rack_menu) u8g2_DrawFrame(g, (u8g2_uint_t)(sx - 3), (u8g2_uint_t)(y - 3), MODULE_SPRITE_W + 6, MODULE_SPRITE_H + 6);
    }
    const int my = y + MODULE_SPRITE_H / 2;                         // scroll arrows when cells of this row are hidden
    if (sc > 0) gui_draw_arrow(g, r.x, my, 'l', 3);
    if (sc + RACK_VIS < n) gui_draw_arrow(g, r.x + r.w - 1, my, 'r', 3);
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

// Modulation link (dotted) from a module to its target, possibly on another row: out of the source, down (or up) the gap after it to the
// target row's link line, along it, up the gap before the target into its mod in. A neighbour on the same row is reached straight across.
static void mod_link(u8g2_t *g, gui_rect_t rs, gui_rect_t rt, int sc, int s, int t) {
    bool vs, vt;
    const int xs = link_x(rs, sc, s, &vs), xt = link_x(rt, sc, t, &vt);
    const int yo = rs.y + ICON_TOP + PIN_OUT_Y, yi = rt.y + ICON_TOP + PIN_MOD_IN_Y, yl = rt.y + LINE_Y;
    if (!vs && !vt && (s < sc) == (t < sc)) return;
    if (rs.y == rt.y && t == s + 1) { line_h(g, vs ? xs + MODULE_SPRITE_W - 1 : xs, xt, yo, false); return; }
    int x0 = xs, x1 = xt;
    if (vs) { x0 = xs + COL_OUT; line_h(g, xs + MODULE_SPRITE_W - 1, x0, yo, false); }
    line_v(g, x0, yo, yl, false);
    if (vt) { x1 = xt - RACK_PITCH + COL_MOD_IN; line_h(g, x1, xt, yi, false); line_v(g, x1, yi, yl, false); }
    line_h(g, x0, x1, yl, false);
}

/* ---------------- layout and what is drawn behind the elements ---------------- */

static int rows_shown(const rack_t *r) { return synth_type_is_rack(r->cfg.type) ? RACK_ROWS : 1; }
static bool info_fits(const rack_t *r, gui_rect_t area) { return rows_shown(r) * ROW_H + GUI_GRID <= area.h; }
static const el_def_t elements[E_COUNT];

static void layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    (void)g; (void)st;
    keep_visible(c);
    const gui_rect_t away = gui_rect(area.x, area.y + area.h + 8, area.w, ROW_H);
    const bool all = rows_shown(c->rack) * ROW_H <= area.h;        // a short screen shows only the selected row
    for (int l = 0, k = 0; l < RACK_ROWS; l++) {
        if (!row_shown(c->rack, l)) { rect[E_ROW0 + l] = away; continue; }
        rect[E_ROW0 + l] = all ? gui_rect(area.x, area.y + k * ROW_H, area.w, ROW_H) : l == sel_row(c) ? gui_rect(area.x, area.y, area.w, ROW_H) : away;
        k++;
    }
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
        if (r->slot[k.slot].para && rack_can_para(r, k.slot)) snprintf(buf, (size_t)n, "%c %.20s PARA", row_char(r, row), what);
        else snprintf(buf, (size_t)n, "%c %s", row_char(r, row), what);
        return;
    }
    if (k.kind == CELL_PLUS) snprintf(what, sizeof what, "+ %s", rack_type_name((module_type_t)c->ui->rack_type));
    else snprintf(what, sizeof what, "%s", r->fx ? "to the next chain / out" : "out");
    snprintf(buf, (size_t)n, "%c %s", row_char(r, row), what);
}

static void draw_extra(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, const gui_rect_t *rect) {
    (void)st;
    const rack_t *r = c->rack;
    const int sc = c->ui->rack_scroll;
    // the pads' chains, each ending at its OUT cell (the synth's audio is its cables, ADR-054: the map draws them)
    for (int l = 0; l < RACK_ROWS && r->fx; l++) {
        const gui_rect_t row = rect[E_ROW0 + l];
        if (row.y > area.y + area.h) continue;
        int prev_col = -1;                                          // the cell the next link starts from (-1: none yet)
        for (int i = 0; i < r->count; i++) {
            if (r->slot[i].row != l || !rack_slot_is_audio(r, i)) continue;
            if (prev_col >= 0) audio_link(g, row, sc, prev_col, col_of_slot(r, i), true);
            prev_col = col_of_slot(r, i);
        }
        if (prev_col >= 0) audio_link(g, row, sc, prev_col, out_col(r, l), true);
    }
    // modulator links, across rows too
    for (int i = 0; i < r->count; i++) {
        const rack_slot_t *s = &r->slot[i];
        int tg[1 + MS_LANES], nt = 0;
        if (rack_slot_is_mod(r, i) && s->tgt_id) tg[nt++] = rack_find(r, s->tgt_id);
        if (s->type == MOD_MSEQ) {
            const ms_pattern_t *pat = rack_ms_const(r, i);
            for (int l = 0; l < MS_LANES; l++) if (pat->lane[l].tgt_id) tg[nt++] = rack_find(r, pat->lane[l].tgt_id);
        }
        for (int k = 0; k < nt; k++) {
            if (tg[k] == RACK_NONE) continue;
            if (!row_shown(r, s->row) || !row_shown(r, r->slot[tg[k]].row)) continue;
            const gui_rect_t rs = rect[E_ROW0 + s->row], rt = rect[E_ROW0 + r->slot[tg[k]].row];
            if (rs.y > area.y + area.h || rt.y > area.y + area.h) continue;
            mod_link(g, rs, rt, sc, col_of_slot(r, i), col_of_slot(r, tg[k]));
        }
    }
    // one line describing the selection, under the rows
    if (info_fits(r, area)) {
        char buf[32];
        describe(c, buf, sizeof buf);
        gui_draw_text_centered(g, gui_rect(area.x, area.y + rows_shown(r) * ROW_H, area.w, GUI_GRID), buf);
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
    line_v(g, r.x - 3, top, bot, true);
    line_v(g, r.x + r.w + 2, top, bot, true);
    if (me == first) line_h(g, r.x - 3, r.x + r.w + 2, top, true);
    if (me == last) line_h(g, r.x - 3, r.x + r.w + 2, bot, true);
    const el_def_t *e = &elements[me];
    const gui_state_t state = latched ? GUI_LATCHED : focused ? GUI_FOCUSED : GUI_PLAIN;
    if (e->kind == EL_BUTTON) { gui_draw_button(g, st, r, e->label, state); return; }
    char val[24] = "";
    if (e->value) e->value(c, val, sizeof val);
    gui_draw_field_state(g, st, r, e->label, val, state);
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
