// The MAP tab's node page and PICK list (apps/ritual_machine/docs/UI.md section 15.3, levels L1 and L2). A push on a module
// of the map (scr_map.c) opens its page; ui_screen.c's screen_shown() shows this screen while ui->map_at names a module, the PICK list while
// ui->map_pick is set too. Both are declarative screens placed by data: every element has a `box` (ui_screen.h), no layout() code.
//
// The node page: the title (the family's colour), then two tabs, VALUES and PORTS: a module's parameters and its cables are split so the page
// fits a 128 x 128 screen.
//   VALUES   the module's pages (2026-11-27: what the main view's EDIT pages had, which this page replaces): a row that picks the page
//            (left / right: "OSC", "OSC TUNE", "OSC DEST" while it modulates; SET, the hidden settings and Reset, is behind the cog at the
//            title's left: up from the tabs, a push; Back comes back to it. The user, 2026-12-05), the page's picture,
//            then its rows, as on the old pages: push latches a value (the joystick or encoder B changes it), flips a two-state row (a motion
//            sequencer step's On, a lane's Mode / Pol), asks for Reset; the EG's point and the motion sequencer's lane and step are rows.
//            A value a modulator drives shows "~" (amber in colour).
//            R1..R3 drive the page's values that have a bar, from the top (2026-12-04, page_knobs): each shows its "R1".."R3" and that
//            knob's colour. Past the third, the cursor on a value gives it its knob. A page with none: the map tile's values, as elsewhere.
//            Mod + Select puts the value on the module's wide tile of the map (zoom 1), or takes it off (synth_ui_node_show_toggle).
//   PORTS    one row per cable: audio in, audio out, each modulation coming in ("Cut <- LF1 +1.00"), a modulator's own ("-> FL1 Cut"). A push
//            follows the cable: the page of the module at its other end. Left / right on a modulation row change its depth. The last row,
//            "+ modulation", opens the PICK list.
// The voice's page (2026-11-27: the synth's own page that was the main view's): VALUES only. FM's voice (ADR-058): FM SYNTH (Patch, Algo, Vol,
// Bright, Time, Fb: the operator tree) and OPERATORS, the six in a list (a screen of its own, scr_ops_screen: a row each with its level, its
// ratio and its envelope; left / right its level, R1..R3 as on the map, a push its page). An operator's page (scr_op_screen): "< OP2 >" the
// operator (left / right the next), its envelope (left / right a point, R1 / R2 its level and time; a push latches the level, a second the
// time, a third lets go), then Lvl, Ratio, Fine, Vel, Key, Fix. Strings': STRINGS, MULTI, STR TONE, VOICE LP, STR FILTER,
// AMP ENV. MULTI has no list of values: its table is the page (Vox above it; the cells: the MULTI section below).
// Its wide tile's values are fixed (synth_ui_node_r_target: Mod + Select does nothing there).
// Back: the map, the cursor on this node.
//
// The PICK list: the modulators of the rack (and the oscillators: FM), each with where it goes now; "To" picks which parameter of this module
// the cable goes to. A push connects: the modulator now drives that parameter (a modulator has one target: it leaves the one it had, which the
// list said). Applied when the menu closes, as every edit of the rack's structure (rack_dirty). Back: the node page.
#include "core/ui_screen.h"
#include "core/ui_widgets.h"
#include "core/nav_graph.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define VALUES  6                        // value rows: a page's (page_t.params)
#define PORTS   10                       // port rows
#define SOURCES 24                       // PICK rows (RACK_MAX)
#define LINES   4                        // the MULTI table's lines: the key's own voice, its copies 2..4
#define CELLS   9                        // ... its cells: copies 2..4 x Pit, Det, LP

enum { E_TITLE, E_TABS, E_PAGE, E_PIC, E_V0, E_P0 = E_V0 + VALUES,
       E_MVOX = E_P0 + PORTS, E_MHEAD, E_MLINE, E_MC0 = E_MLINE + LINES, E_COG = E_MC0 + CELLS, E_COUNT };
enum { K_TITLE, K_TO, K_INFO, K_S0, K_COUNT = K_S0 + SOURCES };
_Static_assert(SOURCES == RACK_MAX, "one row per module");

static int node_of(const ui_ctx_t *c) { return c->ui->map_at - 1; }                       // also the module's slot (nav_graph.h)
static bool is_own(const ui_ctx_t *c) { return node_of(c) >= RACK_MAX; }                   // the voice (else a module: screen_shown checks)
static bool is_fm(const ui_ctx_t *c) { return synth_type_is_fm(c->rack->cfg.type); }
static uint8_t own_key(int node) { return synth_ui_own_key(node); }                        // (its focus, its pages' key)
static int op_of(const ui_ctx_t *c) { return node_of(c) - NAV_OP0; }                       // (scr_op_screen: its operator, 0..5)
static ui_colour_t op_family(const ui_ctx_t *c, int op) {                                  // as on the map: heard, only modulating, muted
    const dx7_patch_t *p = &c->rack->cfg.fm;
    return p->mute >> op & 1 ? UC_DIM : dx7_is_carrier(p, op) ? UC_SRC : UC_SHP;
}
static rack_slot_t *slot_of(const ui_ctx_t *c) { return &c->rack->slot[node_of(c)]; }
static module_type_t type_of(const ui_ctx_t *c) { return (module_type_t)slot_of(c)->type; }
static ui_colour_t family_of(const ui_ctx_t *c) { return op_of(c) >= 0 ? op_family(c, op_of(c)) : is_own(c) ? UC_SRC : ui_family(type_of(c)); }

static const nav_graph_t *graph(const ui_ctx_t *c) {
    static nav_graph_t g;
    nav_build(&g, c->rack);
    return &g;
}

static void node_name(const ui_ctx_t *c, int node, char *out, int n) {
    if (node == NAV_OUT) snprintf(out, (size_t)n, "OUT");
    else if (node == NAV_VOICE) snprintf(out, (size_t)n, "%s", synth_type_is_fm(c->rack->cfg.type) ? "FM" : synth_type_is_input(c->rack->cfg.type) ? "IN" : "STR");
    else rack_slot_name(c->rack, node, out, n);
}

/* ---------------- the title and the tabs ---------------- */

static bool cog_enabled(const ui_ctx_t *c);
#define COG_W 13                                                                   // the cog's room at the title's left

static void title_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)focused; (void)latched;
    r.w -= ui_marks_w(g, c->ui);                                                   // (the corner: the battery, the modifier held)
    if (cog_enabled(c)) { r.x += COG_W; r.w -= COG_W; }
    if (is_own(c)) { uw_title(g, r, is_fm(c) ? "FM" : "STR", is_fm(c) ? "FM synth" : "strings", UC_SRC); return; }
    char name[8];
    rack_slot_name(c->rack, node_of(c), name, sizeof name);
    uw_title(g, r, name, rack_type_name(type_of(c)), ui_family(type_of(c)));
}

static const char *const tab_names[2] = {"VALUES", "PORTS"};
static bool tabs_adjust(const ui_ctx_t *c, int dir) {
    (void)dir;
    if (!is_own(c)) c->ui->map_page = (uint8_t)!c->ui->map_page;                      // (the voice: no cables to show, VALUES only)
    return false;
}
static void tabs_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)latched;
    uw_tabs(g, r, tab_names, is_own(c) ? 1 : 2, c->ui->map_page, focused);
}

/* ---------------- VALUES ---------------- */

static bool on_values(const ui_ctx_t *c) { return c->ui->map_page == 0; }

// The node's page on show: ui->map_mpage of its list (ui_node_page_list), its first when another node's page opens; SET (the list's last)
// is not in the ring: ui->map_set shows it (the cog). *count: the ring's pages.
static int page_index(synth_ui_t *ui, const rack_t *rack, int node, int *count, int *def) {
    int defs[UI_NODE_PAGES];
    const int n = ui_node_page_list(rack, node, defs);
    const bool has_set = n > 0 && defs[n - 1] == UI_PAGE_SET;
    const int ring = n - has_set;
    const uint8_t key = node >= RACK_MAX ? own_key(node) : rack->slot[node].id;
    if (ui->map_mpage_id != key) { ui->map_mpage_id = key; ui->map_mpage = 0; ui->map_set = false; }
    if (has_set && ui->map_mpage >= ring) { ui->map_set = true; ui->map_mpage = 0; }   // (a jump slot to SET)
    if (!has_set) ui->map_set = false;
    if (ui->map_mpage >= ring) ui->map_mpage = (uint8_t)(ring > 0 ? ring - 1 : 0);
    if (count) *count = ring;
    if (def) *def = ui->map_set ? UI_PAGE_SET : ring > 0 ? defs[ui->map_mpage] : 0;
    return ui->map_mpage;
}
static void page_on_show(synth_ui_t *ui, const rack_t *rack, int node, page_t *pg) {
    int def;
    page_index(ui, rack, node, NULL, &def);
    ui_node_page(rack, node, def, pg);
}
static void page_of(const ui_ctx_t *c, page_t *pg) { page_on_show(c->ui, c->rack, node_of(c), pg); }
void ui_node_page_shown(synth_ui_t *ui, const rack_t *rack, int node, page_t *pg) { page_on_show(ui, rack, node, pg); }

// A row that is one of the module's own values (a bar, the R1..R3 marks, "~"), not a selector or a hand-drawn page's row: its index in v[].
static int row_param(const page_t *pg, int i) {
    if (pg->slot == GLOBAL_PAGE || pg->graph == GRAPH_EG || pg->graph == GRAPH_MS_STEPS || pg->graph == GRAPH_MS_LANE || i < 0 || i >= pg->count) return -1;
    const int p = pg->params[i];
    return p >= 0 && p < MOD_PARAM_MAX ? p : -1;
}

// A value R1..R3 can sweep: it has a bar (not a list, a switch, a selector; FM's volume has its own knob).
static bool row_sweeps(const synth_ui_t *ui, const rack_t *rack, const page_t *pg, int i, macro_t *t) {
    if (!ui_page_row_knobbable(rack, pg, i + 1) || !ui_page_row_target(ui, rack, pg, i + 1, t)) return false;
    switch (t->kind) {
        case MACRO_MODULE: return rack_mparam_is_continuous((module_type_t)rack->slot[pg->slot].type, t->prm);
        case MACRO_GLOBAL: return param_is_continuous((param_id_t)t->prm);
        case MACRO_FM:     return (t->id == DX7_GLOBAL_OP && t->prm != DXG_ALGO) || (t->id != DX7_GLOBAL_OP && t->prm != DXV_FIXED);
        default:           return false;
    }
}

// The rows R1..R3 drive on page `pg` (row[k]: R(k+1)'s, 0-based, -1 none): three of the values that sweep, the first ones, or the cursor's
// and the two before it when it is further down. A value keeps its knob wherever the cursor is: the 1st and 4th R1, the 2nd and 5th R2 ...
// Returns how many values sweep.
static int page_knobs(const synth_ui_t *ui, const rack_t *rack, const page_t *pg, int row[RACK_SHOWN]) {
    int sweep[VALUES], n = 0, cur = 0;
    macro_t t;
    for (int k = 0; k < RACK_SHOWN; k++) row[k] = -1;
    for (int i = 0; i < pg->count && i < VALUES; i++) {
        if (!row_sweeps(ui, rack, pg, i, &t)) continue;
        if (i <= ui->row - 1 - E_V0 && ui->row <= E_V0 + VALUES) cur = n;            // (the cursor on it, or under it)
        if (i >= 2 && ui_on_fm_env(ui)) break;                                      // (an operator's envelope: the point's two)
        sweep[n++] = i;
    }
    const int first = cur < RACK_SHOWN ? 0 : cur - (RACK_SHOWN - 1);
    for (int j = first; j < n && j < first + RACK_SHOWN; j++) row[j % RACK_SHOWN] = sweep[j];
    return n;
}

int synth_ui_node_page_r_target(synth_ui_t *ui, const rack_t *rack, int k, macro_t *t) {
    const int node = ui->map_at - 1;
    if (k < 0 || k >= RACK_SHOWN || !ui->in_rack || tab_kind(rack, ui->menu_tab) != TAB_RACK || ui->map_pick || ui->map_page != 0 ||
        !synth_ui_node_has_page(rack, node)) return -1;
    page_t pg;
    int row[RACK_SHOWN];
    page_on_show(ui, rack, node, &pg);
    if (pg.graph == GRAPH_FM_OPS) {                                                // the list: the operator's under the cursor, as on the map
        const int op = ui->row - 1 - E_V0;
        return op < 0 || op >= DX7_OPS ? -1 : synth_ui_node_r_target(rack, NAV_OP0 + op, k, t) ? 1 : 0;
    }
    if (!page_knobs(ui, rack, &pg, row)) return -1;
    return row[k] >= 0 && row_sweeps(ui, rack, &pg, row[k], t) ? 1 : 0;
}

// The knob of row i: 1..3, 0 none. *tick: where it stands until it has caught the value, else -1.
static int row_knob(const ui_ctx_t *c, const page_t *pg, int i, float *tick) {
    int row[RACK_SHOWN], k = RACK_SHOWN;
    page_knobs(c->ui, c->rack, pg, row);
    while (k > 0 && row[k - 1] != i) k--;
    const uint8_t key = is_own(c) ? own_key(node_of(c)) : slot_of(c)->id;
    if (k == 0 || c->ui->focus_id != key || synth_ui_r_knob_caught(c->ui, c->rack, k - 1, tick)) *tick = -1.0f;
    return k;
}

// The page picker: the page's name without the module's number ("FILT ENV"; the synth's own pages whole: "OP2 ENV"), which of how many.
static void page_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)latched;
    page_t pg;
    page_of(c, &pg);
    int n;
    const int i = page_index(c->ui, c->rack, node_of(c), &n, NULL);
    const char *sp = pg.slot == GLOBAL_PAGE ? NULL : strchr(pg.title, ' ');
    char title[28], at[8];
    if (c->ui->map_set) snprintf(title, sizeof title, "%s", sp ? sp + 1 : pg.title);   // (SET: behind the cog, no ring)
    else snprintf(title, sizeof title, "< %s >", sp ? sp + 1 : pg.title);
    snprintf(at, sizeof at, c->ui->map_set ? "" : "%d/%d", i + 1, n);
    uw_value_row(g, st, r, title, at, -1.0f, family_of(c), focused ? GUI_FOCUSED : GUI_PLAIN, false, 0, -1.0f);
}
static bool page_adjust(const ui_ctx_t *c, int dir) {
    int n;
    page_index(c->ui, c->rack, node_of(c), &n, NULL);
    if (n > 0 && !c->ui->map_set) c->ui->map_mpage = (uint8_t)((c->ui->map_mpage + dir + n) % n);
    c->ui->latched = false;
    return false;
}

// The cog at the title's left: a module with hidden settings (a SET page), on VALUES. A push shows SET, its Back the page it was on.
static bool cog_enabled(const ui_ctx_t *c) {
    if (is_own(c) || !on_values(c)) return false;
    int defs[UI_NODE_PAGES];
    const int n = ui_node_page_list(c->rack, node_of(c), defs);
    return n > 0 && defs[n - 1] == UI_PAGE_SET;
}
static void cog_activate(const ui_ctx_t *c) {
    page_index(c->ui, c->rack, node_of(c), NULL, NULL);                            // (settles whose pages they are first)
    c->ui->map_set = !c->ui->map_set;
    c->ui->latched = false;
    c->ui->row = c->ui->map_set ? E_V0 + 1 : E_COG + 1;
}
static void cog_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)latched;
    ui_cog_draw(g, r, focused || c->ui->map_set);
}

static void pic_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)focused; (void)latched;
    if (r.h < 12) return;
    page_t pg;
    page_of(c, &pg);
    if (ui_colour(g)) ui_fill(g, r.x, r.y, r.w, r.h, UC_PANEL); else u8g2_DrawFrame(g, r.x, r.y, r.w, r.h);
    ui_ink(g, family_of(c));
    u8g2_SetClipWindow(g, r.x, r.y, r.x + r.w, r.y + r.h);
    ui_page_picture(g, st, r, c->ui, c->params, c->seq, c->rack, &pg);
    u8g2_SetMaxClipWindow(g);
    ui_ink(g, UC_TEXT);
}

static bool value_enabled(const ui_ctx_t *c) {
    if (!on_values(c)) return false;
    page_t pg;
    page_of(c, &pg);
    return c->arg < pg.count;
}

// A modulator drives this value: a first target, a motion sequencer's lane or a modulation cable lands on this module, on the parameter
// that has the value's name (the rack names a target's parameters with the same short names as the module's own values).
static bool modulated(const ui_ctx_t *c, int i) {
    const rack_t *r = c->rack;
    const module_type_t t = type_of(c);
    const char *label = rack_mparam_label(t, i);
    const uint8_t id = slot_of(c)->id;
    if (!label) return false;
    for (int k = 0; k < r->count; k++) {
        const rack_slot_t *m = &r->slot[k];
        if (k == node_of(c)) continue;
        if (m->type == MOD_MSEQ) {
            const ms_pattern_t *pat = rack_ms_const(r, k);
            for (int l = 0; pat && l < MS_LANES; l++) if (pat->lane[l].tgt_id == id && !strcmp(rack_param_name(t, pat->lane[l].tgt_param), label)) return true;
        } else if (rack_can_target((module_type_t)m->type) && m->tgt_id == id && !strcmp(rack_param_name(t, m->tgt_param), label)) return true;
    }
    for (int k = 0; k < r->n_cables; k++)
        if (r->cable[k].kind == CABLE_MOD && r->cable[k].to == id && rack_find(r, r->cable[k].from) != RACK_NONE &&
            !strcmp(rack_param_name(t, r->cable[k].param), label)) return true;
    return false;
}

// ... and the same for a value of FM's voice (VP_*): its feedback, an operator's level or ratio.
static bool fm_modulated(const ui_ctx_t *c, const macro_t *t) {
    if (t->kind != MACRO_FM) return false;
    const int p = t->id == DX7_GLOBAL_OP ? (t->prm == DXG_FB ? VP_FB : -1) : t->prm == DXV_LEVEL ? VP_LEVEL1 + t->id : t->prm == DXV_COARSE ? VP_RATIO1 + t->id : -1;
    rack_mod_t m[RACK_MODS_MAX];
    for (int k = rack_mods(c->rack, m, RACK_MODS_MAX) - 1; p >= 0 && k >= 0; k--) if (m[k].to == RACK_VOICE && m[k].param == p) return true;
    return false;
}

static bool is_depth(const ui_ctx_t *c, int i) { return i == rack_depth_index(type_of(c)); }

// A row of the synth's own settings (the voice's): its text, a bar for a value read exactly (not a list: Wav, Patch), its knob.
static void global_row_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, const page_t *pg, gui_state_t state) {
    char v[24];
    const char *lab = ui_page_row_text(c->ui, c->params, c->seq, c->rack, pg, c->arg + 1, v, sizeof v);
    macro_t t;
    const bool has = ui_page_row_target(c->ui, c->rack, pg, c->arg + 1, &t);
    float knob;
    const int k = row_knob(c, pg, c->arg, &knob);
    const float frac = has ? synth_ui_target_peek(c->params, c->seq, c->rack, &t) : -1.0f;
    uw_value_row(g, st, r, lab, v, frac, family_of(c), state, has && fm_modulated(c, &t), k, knob);
}

static void value_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    page_t pg;
    page_of(c, &pg);
    const int prm = row_param(&pg, c->arg);
    const bool env_latched = ui_on_fm_env(c->ui) && c->ui->latched && c->arg == c->ui->fm_lat;   // (the envelope's push)
    const gui_state_t state = latched || env_latched ? GUI_LATCHED : focused ? GUI_FOCUSED : GUI_PLAIN;
    if (pg.slot == GLOBAL_PAGE) { global_row_draw(g, st, c, r, &pg, state); return; }
    const rack_slot_t *s = slot_of(c);
    float knob;                                                                      // ("R1".."R3" and that knob's colour)
    const int k = row_knob(c, &pg, c->arg, &knob);
    if (prm < 0) {                                                                   // a selector, Reset, a hand-drawn page's row: its text
        char v[24];
        macro_t t;                                                                   // (the EG's point: values, with their bar)
        const float f = k && ui_page_row_target(c->ui, c->rack, &pg, c->arg + 1, &t) ? rack_mparam_norm(s, t.prm) : -1.0f;
        const char *lab = ui_page_row_text(c->ui, c->params, c->seq, c->rack, &pg, c->arg + 1, v, sizeof v);
        uw_value_row(g, st, r, lab, v, f, ui_family(type_of(c)), state, false, k, knob);
        return;
    }
    char val[16];
    rack_mparam_format(s, prm, val, sizeof val);
    float frac = rack_mparam_is_continuous(type_of(c), prm) ? rack_mparam_norm(s, prm) : -1.0f;
    if (is_depth(c, prm)) { rack_depth_format(c->rack, node_of(c), val, sizeof val); frac = rack_depth_norm(c->rack, node_of(c)); }   // as on its own page
    if (s->type == MOD_SAMPLER && prm == MP_SM_FILE) ui_page_row_text(c->ui, c->params, c->seq, c->rack, &pg, c->arg + 1, val, sizeof val);
    const char *name = rack_slot_mparam_label(s, prm);
    uw_value_row(g, st, r, name, val, frac, ui_family(type_of(c)), state, modulated(c, prm), k, knob);
}

// Left / right (dir +1 / -1): one step, as on the old pages (the depth in its target's unit, the sampler's File and Slice kept to what
// exists, a target cycled). The push (dir 0): Reset asks first (the app: ui->reset_id), a two-state row flips, the sampler's File opens
// the sample browser (the user, 2026-12-05: left / right only go through the samples already in use), any other row latches.
static bool value_adjust(const ui_ctx_t *c, int dir) {
    page_t pg;
    page_of(c, &pg);
    if (c->arg >= pg.count) return false;
    if (dir == 0) {
        if (pg.slot != GLOBAL_PAGE && pg.params[c->arg] == PRM_RESET) {              // (the SET page's last row)
            c->ui->latched = false;
            c->ui->reset_id = slot_of(c)->id;
            return false;
        }
        if (pg.slot != GLOBAL_PAGE && slot_of(c)->type == MOD_SAMPLER && pg.params[c->arg] == MP_SM_FILE) {   // the app opens the browser
            c->ui->latched = false;
            c->ui->br_req = BROWSE_SAMPLER;
            c->ui->br_mod = slot_of(c)->id;
            return false;
        }
        if (ui_page_row_flips(&pg, c->arg + 1)) { c->ui->latched = false; return ui_page_row_step(c->ui, c->params, c->seq, c->rack, &pg, c->arg + 1, 1); }
        c->ui->latched = !c->ui->latched;
        return false;
    }
    return ui_page_row_step(c->ui, c->params, c->seq, c->rack, &pg, c->arg + 1, dir);
}

/* ---------------- MULTI (Strings): the table is the page ---------------- */

// The Strings voice's MULTI page (the user, 2026-11-29: "the table should be the way to edit, do not make a list of parameters"): Vox,
// then the table of a key's voices. Line 1 is the voice as its own pages set it (its Det, its LP cutoff: shown, edited on those pages),
// lines 2..4 its copies, a cell per offset (Pit st, Det cents, LP octaves). The joystick goes from cell to cell (left / right wrap in the
// line: they never edit), push latches a cell (the joystick then changes it, up / down by four), encoder B changes the focused one. A copy
// the key does not play (past Vox) is dim; the LP column is dim while the voice LP is off (its offsets do nothing then).
static bool on_multi(const ui_ctx_t *c) {
    if (!on_values(c) || !is_own(c) || !c->params) return false;
    page_t pg;
    page_of(c, &pg);
    return pg.graph == GRAPH_STR_MULTI;
}
static bool pic_enabled(const ui_ctx_t *c) { return on_values(c) && !on_multi(c); }

// The value of MULTI element `el` (Vox, a cell: also its `arg`), -1 for the others.
static int multi_param(int el) {
    if (el == E_MVOX) return P_STR_VOX;
    return el >= E_MC0 && el < E_MC0 + CELLS ? P_STR_C2_PIT + (el - E_MC0) : -1;
}

static int vox_of(const ui_ctx_t *c) { const int v = (int)lroundf(c->params->str.voices); return v < 1 ? 1 : v > LINES ? LINES : v; }

// The table's columns in a line: the line's number (col -1, 16 %), then Pit, Det, LP (28 % each; as CELL_BOX places the cells).
static gui_rect_t col_rect(gui_rect_t r, int col) {
    if (col < 0) return gui_rect(r.x, r.y, r.w * 16 / 100 - 1, r.h);
    return gui_rect(r.x + r.w * (16 + 28 * col) / 100, r.y, r.w * 28 / 100 - 1, r.h);
}

static void mvox_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    const int voices = synth_config_voices(&c->rack->cfg), keys = voices / vox_of(c);
    char label[20], v[8];
    snprintf(label, sizeof label, "Vox (%d key%s)", keys, keys == 1 ? "" : "s");           // the keys that sound together
    param_format(c->params, P_STR_VOX, v, sizeof v);
    uw_value_row(g, st, r, label, v, param_norm(c->params, P_STR_VOX), UC_SRC, latched ? GUI_LATCHED : focused ? GUI_FOCUSED : GUI_PLAIN,
                 false, 0, -1.0f);
}

static void mhead_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)focused; (void)latched;
    (void)c;
    static const char *const name[3] = {"Pit", "Det", "LP"};
    for (int j = 0; j < 3; j++) uw_cell(g, col_rect(r, j), name[j], UC_SRC, GUI_PLAIN, true, false);
}

// A line's number; line 1 also its values (the voice's own: not edited here, so not on tiles).
static void mline_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)focused; (void)latched;
    const str_params_t *s = &c->params->str;
    char t[8];
    snprintf(t, sizeof t, "%d", (c->arg & 3) + 1);
    uw_cell(g, col_rect(r, -1), t, UC_SRC, GUI_PLAIN, c->arg >= vox_of(c), false);
    if (c->arg > 0) return;                                                         // (a copy's cells are elements of their own)
    uw_cell(g, col_rect(r, 0), "key", UC_SRC, GUI_PLAIN, false, false);
    snprintf(t, sizeof t, "%.0fc", (double)s->detune);
    uw_cell(g, col_rect(r, 1), t, UC_SRC, GUI_PLAIN, false, false);
    if (!s->lp_on) snprintf(t, sizeof t, "off");
    else if (s->lp_cut >= 1000) snprintf(t, sizeof t, "%.1fk", (double)s->lp_cut / 1000.0);
    else snprintf(t, sizeof t, "%.0f", (double)s->lp_cut);
    uw_cell(g, col_rect(r, 2), t, UC_SRC, GUI_PLAIN, !s->lp_on, false);
}

static void mcell_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st;
    const str_params_t *s = &c->params->str;
    const int i = c->arg - P_STR_C2_PIT, k = i / 3, j = i % 3;                     // copy k + 2, column j
    char t[12];
    if (j == 0) snprintf(t, sizeof t, "%+.0f", (double)s->cp_pit[k]);
    else if (j == 1) snprintf(t, sizeof t, "%+.0fc", (double)s->cp_det[k]);
    else {
        const float v = s->cp_lp[k];                                                // octaves in quarters: as few decimals as it needs
        snprintf(t, sizeof t, v == floorf(v) ? "%+.0f" : v * 2 == floorf(v * 2) ? "%+.1f" : "%+.2f", (double)v);
    }
    const bool dim = k + 1 >= vox_of(c) || (j == 2 && !s->lp_on);
    uw_cell(g, r, t, UC_SRC, latched ? GUI_LATCHED : focused ? GUI_FOCUSED : GUI_PLAIN, dim, true);
}

// Vox and the cells: the push latches (dir 0), a step changes the value (its `arg`).
static bool multi_adjust(const ui_ctx_t *c, int dir) {
    if (dir == 0) { c->ui->latched = !c->ui->latched; return false; }
    return param_adjust(c->params, (param_id_t)c->arg, dir) != 0;
}

// The joystick: left / right in a line of the table wrap around it (at its ends they would edit, as on a row with no neighbour); the
// rest the grid's.
static int node_move(const ui_ctx_t *c, int cur, char dir) {
    if (cur >= E_MC0 && cur < E_MC0 + CELLS && (dir == 'l' || dir == 'r')) {
        const int i = cur - E_MC0;
        return E_MC0 + i - i % 3 + (i % 3 + (dir == 'r' ? 1 : 2)) % 3;
    }
    return screen_grid_move(&scr_node_screen, c, cur, dir);
}

int scr_node_first_row(synth_ui_t *ui, const rack_t *rack, int node) {
    page_t pg;
    page_on_show(ui, rack, node, &pg);
    return (pg.graph == GRAPH_STR_MULTI ? E_MVOX : E_V0) + 1;
}

bool synth_ui_node_target(const synth_ui_t *ui, const rack_t *rack, macro_t *out) {
    const int node = ui->map_at - 1, i = ui_on_fm_env(ui) ? ui->latched && ui->fm_lat : ui->row - 1 - E_V0;   // (the envelope: the point's level, or its time)
    if (!ui->in_rack || ui->map_pick || ui->map_page != 0 || !synth_ui_node_has_page(rack, node)) return false;
    page_t pg;
    page_on_show((synth_ui_t *)ui, rack, node, &pg);             // (only settles which page is on show)
    if (pg.graph == GRAPH_STR_MULTI) {                           // the MULTI table: Vox, a cell
        const int prm = multi_param(ui->row - 1);
        if (prm < 0) return false;
        *out = (macro_t){MACRO_GLOBAL, 0, (uint8_t)prm};
        return true;
    }
    if (i < 0 || i >= VALUES) return false;
    return ui_page_row_knobbable(rack, &pg, i + 1) && ui_page_row_target(ui, rack, &pg, i + 1, out);
}

bool synth_ui_node_show_toggle(synth_ui_t *ui, rack_t *rack, char *msg, int n) {
    const int slot = ui->map_at - 1, i = ui->row - 1 - E_V0;
    if (!ui->in_rack || slot < 0 || slot >= rack->count || ui->map_pick || ui->map_page != 0 || i < 0 || i >= VALUES) return false;
    rack_slot_t *s = &rack->slot[slot];
    const module_type_t t = (module_type_t)s->type;
    page_t pg;
    page_on_show(ui, rack, slot, &pg);
    const int p = row_param(&pg, i);
    if (p < 0) return false;
    const char *label = rack_mparam_label(t, p);
    if (!rack_mparam_is_continuous(t, p)) { snprintf(msg, (size_t)n, "%s: not a bar", label); return true; }
    for (int k = 0; k < RACK_SHOWN; k++)
        if (s->shown[k] == p + 1) { s->shown[k] = 0; snprintf(msg, (size_t)n, "%s off the map", label); return true; }
    int k = 0;
    while (k < RACK_SHOWN - 1 && s->shown[k]) k++;                                 // the first free place, else the last
    s->shown[k] = (uint8_t)(p + 1);
    snprintf(msg, (size_t)n, "R%d %s", k + 1, label);
    return true;
}

/* ---------------- PORTS ---------------- */

static int target_node(int to, int param) { return to >= 0 ? to : rack_vp_op(param) < 0 ? NAV_VOICE : NAV_OP0 + rack_vp_op(param); }
typedef enum { PORT_IN, PORT_OUT, PORT_MOD_IN, PORT_MOD_OUT, PORT_ADD } port_kind_t;
typedef struct { port_kind_t kind; int other, mod_slot; char left[16], right[40]; ui_colour_t col; int cable1; } port_t;   // cable1: rack.cable index + 1 (0: a first target)

static int ports(const ui_ctx_t *c, port_t *p) {
    const nav_graph_t *gr = graph(c);
    const rack_t *r = c->rack;
    const int node = node_of(c);
    const module_type_t t = type_of(c);
    int n = 0;
    char who[8], depth[16];
    if (rack_slot_is_audio(r, node)) {
        bool fed = false;
        for (int e = 0; e < gr->n_edges && n < PORTS - 1; e++) {
            if (gr->edge[e].kind != EDGE_AUDIO || gr->edge[e].to != node) continue;
            node_name(c, gr->edge[e].from, who, sizeof who);
            p[n] = (port_t){PORT_IN, gr->edge[e].from, -1, "in  audio", "", UC_TEXT};
            snprintf(p[n].right, sizeof p[n].right, "<- %s", who);
            n++; fed = true;
        }
        if (!fed) { p[n] = (port_t){PORT_IN, -1, -1, "in  audio", "--", UC_DIM}; n++; }
        for (int e = 0; e < gr->n_edges && n < PORTS - 1; e++) {
            if (gr->edge[e].kind != EDGE_AUDIO || gr->edge[e].from != node) continue;
            node_name(c, gr->edge[e].to, who, sizeof who);
            p[n] = (port_t){PORT_OUT, gr->edge[e].to, -1, "out", "", UC_TEXT};
            snprintf(p[n].right, sizeof p[n].right, "-> %s", who);
            n++;
        }
    }
    // the modulations, read from the rack (each its own parameter and depth): coming in (first targets, a sequencer's lanes, the cables),
    // then this module's own (its first target or its lanes, its cables)
    const uint8_t id = r->slot[node].id;
    for (int j = 0; j < r->count && n < PORTS - 1; j++) {
        const rack_slot_t *m = &r->slot[j];
        if (j == node) continue;
        node_name(c, j, who, sizeof who);
        if (m->type == MOD_MSEQ) {
            const ms_pattern_t *pat = rack_ms_const(r, j);
            for (int l = 0; pat && l < MS_LANES && n < PORTS - 1; l++) {
                if (pat->lane[l].tgt_id != id) continue;
                p[n] = (port_t){PORT_MOD_IN, j, -1, "", "", UC_MOD, 0};
                snprintf(p[n].left, sizeof p[n].left, "mod %s", rack_param_name(t, pat->lane[l].tgt_param));
                snprintf(p[n].right, sizeof p[n].right, "<- %s L%d", who, l + 1);
                n++;
            }
        } else if (rack_can_target((module_type_t)m->type) && m->tgt_id == id) {
            depth[0] = 0;
            if (rack_depth_index((module_type_t)m->type) >= 0) rack_depth_format(r, j, depth, sizeof depth);
            p[n] = (port_t){PORT_MOD_IN, j, j, "", "", UC_MOD, 0};
            snprintf(p[n].left, sizeof p[n].left, "mod %s", rack_param_name(t, m->tgt_param));
            snprintf(p[n].right, sizeof p[n].right, "<- %s %s", who, depth);
            n++;
        }
    }
    for (int k = 0; k < r->n_cables && n < PORTS - 1; k++) {
        const int a = r->cable[k].kind == CABLE_MOD && r->cable[k].to == id ? rack_find(r, r->cable[k].from) : RACK_NONE;
        if (a == RACK_NONE) continue;
        node_name(c, a, who, sizeof who);
        rack_cable_format(r, k, depth, sizeof depth);
        p[n] = (port_t){PORT_MOD_IN, a, a, "", "", UC_MOD, k + 1};
        snprintf(p[n].left, sizeof p[n].left, "mod %s", rack_param_name(t, r->cable[k].param));
        snprintf(p[n].right, sizeof p[n].right, "<- %s %s", who, depth);
        n++;
    }
    const rack_slot_t *s = &r->slot[node];
    if (s->type == MOD_MSEQ) {
        const ms_pattern_t *pat = rack_ms_const(r, node);
        for (int l = 0; pat && l < MS_LANES && n < PORTS - 1; l++) {
            const int ti = pat->lane[l].tgt_id ? rack_target(r, pat->lane[l].tgt_id) : RACK_NONE;
            if (ti == RACK_NONE) continue;
            rack_target_name(r, ti, pat->lane[l].tgt_param, who, sizeof who);
            p[n] = (port_t){PORT_MOD_OUT, target_node(ti, pat->lane[l].tgt_param), -1, "mod out", "", UC_MOD, 0};
            snprintf(p[n].right, sizeof p[n].right, "-> %s %s L%d", who, rack_target_param(r, ti, pat->lane[l].tgt_param), l + 1);
            n++;
        }
    } else if (rack_can_target(t) && s->tgt_id && n < PORTS - 1) {
        const int ti = rack_target(r, s->tgt_id);
        if (ti != RACK_NONE) {
            rack_target_name(r, ti, s->tgt_param, who, sizeof who);
            depth[0] = 0;
            if (rack_depth_index(t) >= 0) rack_depth_format(r, node, depth, sizeof depth);
            p[n] = (port_t){PORT_MOD_OUT, target_node(ti, s->tgt_param), node, "mod out", "", UC_MOD, 0};
            snprintf(p[n].right, sizeof p[n].right, "-> %s %s %s", who, rack_target_param(r, ti, s->tgt_param), depth);
            n++;
        }
    }
    for (int k = 0; k < r->n_cables && n < PORTS - 1; k++) {
        const int ti = r->cable[k].kind == CABLE_MOD && r->cable[k].from == id ? rack_target(r, r->cable[k].to) : RACK_NONE;
        if (ti == RACK_NONE) continue;
        rack_target_name(r, ti, r->cable[k].param, who, sizeof who);
        rack_cable_format(r, k, depth, sizeof depth);
        p[n] = (port_t){PORT_MOD_OUT, target_node(ti, r->cable[k].param), node, "mod out", "", UC_MOD, k + 1};
        snprintf(p[n].right, sizeof p[n].right, "-> %s %s %s", who, rack_target_param(r, ti, r->cable[k].param), depth);
        n++;
    }
    bool any_source = false;                                                       // the PICK list has something to offer
    for (int k = 0; k < r->count; k++) any_source |= k != node && rack_can_target((module_type_t)r->slot[k].type);
    if (rack_param_count(t) > 0 && any_source) { p[n] = (port_t){PORT_ADD, -1, -1, "+ modulation", "pick", UC_DIM}; n++; }
    return n;
}

static bool port_enabled(const ui_ctx_t *c) { port_t p[PORTS]; return !on_values(c) && c->arg < ports(c, p); }

static void port_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)latched;
    port_t p[PORTS];
    if (c->arg >= ports(c, p)) return;
    uw_port_row(g, st, r, p[c->arg].left, p[c->arg].right, p[c->arg].col, focused);
}

// The first parameter of type t a modulator can drive, from `from` on, stepping by dir (wraps); -1: none.
static int next_param(module_type_t t, int from, int dir) {
    const int n = rack_param_count(t);
    for (int k = 0; k < n; k++) {
        const int p = ((from + dir * k) % n + n) % n;
        if (rack_depth_unit(t, p)) return p;
    }
    return -1;
}

static void port_activate(const ui_ctx_t *c) {
    port_t p[PORTS];
    if (c->arg >= ports(c, p)) return;
    const port_t *q = &p[c->arg];
    if (q->kind == PORT_ADD) {                                                     // the PICK list
        const int first = next_param(type_of(c), 0, 1);
        c->ui->pick_param = (uint8_t)(first < 0 ? 0 : first);
        c->ui->map_pick = true;
        c->ui->row = K_S0 + 1;
        c->ui->latched = false;
        return;
    }
    if (q->other == NAV_VOICE || q->other >= NAV_OP0) {                            // FM's voice, an operator: its page (no ports there)
        synth_ui_open_node(c->ui, c->rack, q->other, -1);
        return;
    }
    if (q->other < 0 || q->other >= c->rack->count) return;                        // (the OUT has no page)
    c->ui->map_at = (uint8_t)(q->other + 1);                                       // follow the cable: the other end's ports
    c->ui->row = E_P0 + 1;
    c->ui->latched = false;
}

static bool port_adjust(const ui_ctx_t *c, int dir) {
    port_t p[PORTS];
    if (c->arg >= ports(c, p) || p[c->arg].mod_slot < 0) return false;
    if (p[c->arg].cable1) return rack_cable_adjust(c->rack, p[c->arg].cable1 - 1, dir);   // a cable: its own depth
    return rack_depth_adjust(c->rack, p[c->arg].mod_slot, dir);
}

static bool node_back(const ui_ctx_t *c) {
    if (c->ui->map_set && !c->ui->map_pick) {                                       // SET: back to the page it was on, the cursor on the cog
        c->ui->map_set = false;
        c->ui->latched = false;
        c->ui->row = E_COG + 1;
        return true;
    }
    if (op_of(c) >= 0 && c->ui->fm_from_list) {                                     // an operator opened from the list: the list, on it
        const int op = op_of(c);
        synth_ui_open_node(c->ui, c->rack, NAV_VOICE, ui_def_fm_ops);
        c->ui->row = E_V0 + op + 1;
        return true;
    }
    c->ui->row = c->ui->map_at;                                                    // the map, its cursor on this node (element node + 1)
    c->ui->map_at = 0;
    c->ui->latched = false;
    return true;
}

/* ---------------- the node page's table: all placed by data ---------------- */

#define TITLE_BOX {PL_IN, 0, {0, UN_PX, 0}, {0, UN_PX, 0}, {100, UN_PCT, 0}, {1, UN_ROW, 3}}
#define COG_BOX   {PL_IN, UI_REF(E_TITLE), {0, UN_PX, 0}, {0, UN_PX, 0}, {COG_W, UN_PX, 0}, {100, UN_PCT, 0}}
#define TABS_BOX  {PL_BELOW, 0, {0, UN_PX, 0}, {1, UN_PX, 0}, {0, UN_SAME, 0}, {1, UN_ROW, 1}}
#define PAGE_BOX  {PL_BELOW, 0, {0, UN_PX, 0}, {2, UN_PX, 0}, {0, UN_SAME, 0}, {1, UN_ROW, 2}}
#define PIC_BOX   {PL_BELOW, 0, {0, UN_PX, 0}, {1, UN_PX, 0}, {0, UN_SAME, 0}, {28, UN_PCT, 0}}
#define ROW_FIRST {PL_BELOW, 0, {0, UN_PX, 0}, {2, UN_PX, 0}, {0, UN_SAME, 0}, {1, UN_ROW, 3}}          // under the picture
#define ROW_NEXT  {PL_BELOW, 0, {0, UN_PX, 0}, {1, UN_PX, 0}, {0, UN_SAME, 0}, {0, UN_SAME, 0}}
#define PORT_FIRST {PL_BELOW, UI_REF(E_TABS), {0, UN_PX, 0}, {3, UN_PX, 0}, {0, UN_SAME, 0}, {1, UN_ROW, 1}}   // under the tabs
#define LIST (EF_SCROLL | EF_HIDE_WHEN_DISABLED)

#define VAL(i, box) [E_V0 + i] = {"", EL_VALUE, (uint8_t)(3 + i), 0, 1, NULL, value_adjust, NULL, value_draw, value_enabled, NULL, i, LIST | EF_PUSH, box}
#define PRT(i, box) [E_P0 + i] = {"", EL_DIRECT, (uint8_t)(2 + i), 0, 1, NULL, port_adjust, port_activate, port_draw, port_enabled, NULL, i, LIST, box}

// MULTI: Vox under the page picker (where the picture is on the other pages), the columns' names, the 4 lines; a copy's cells inside its line
// (CELL_BOX: col_rect's columns). Navigation: Vox on grid row 3, copy k's cells on row 4 + k, columns 0..2.
#define MVOX_BOX  {PL_BELOW, UI_REF(E_PAGE), {0, UN_PX, 0}, {2, UN_PX, 0}, {0, UN_SAME, 0}, {1, UN_ROW, 2}}
#define MHEAD_BOX {PL_BELOW, 0, {0, UN_PX, 0}, {1, UN_PX, 0}, {0, UN_SAME, 0}, {1, UN_ROW, 0}}
#define MLINE_BOX {PL_BELOW, 0, {0, UN_PX, 0}, {1, UN_PX, 0}, {0, UN_SAME, 0}, {1, UN_ROW, 2}}
#define CELL_BOX(line, j) {PL_IN, UI_REF(line), {16 + 28 * (j), UN_PCT, 0}, {0, UN_PX, 0}, {28, UN_PCT, -1}, {100, UN_PCT, 0}}
#define MULTI_EL (EF_HIDE_WHEN_DISABLED)
#define MLN(k)    [E_MLINE + k] = {"", EL_VALUE, 0, 0, 1, NULL, NULL, NULL, mline_draw, on_multi, NULL, k, EF_STATIC | MULTI_EL, MLINE_BOX}
#define MCL(k, j) [E_MC0 + 3 * (k) + (j)] = {"", EL_VALUE, (uint8_t)(4 + (k)), j, 1, NULL, multi_adjust, NULL, mcell_draw, on_multi, NULL, \
                                             P_STR_C2_PIT + 3 * (k) + (j), EF_PUSH | MULTI_EL, CELL_BOX(E_MLINE + 1 + (k), j)}

static const el_def_t node_el[E_COUNT] = {
    [E_TITLE] = {"", EL_VALUE, 0, 0, 1, NULL, NULL, NULL, title_draw, NULL, NULL, 0, EF_STATIC, TITLE_BOX},
    [E_TABS]  = {"", EL_DIRECT, 1, 0, 1, NULL, tabs_adjust, NULL, tabs_draw, NULL, NULL, 0, 0, TABS_BOX},
    [E_PAGE]  = {"", EL_DIRECT, 2, 0, 1, NULL, page_adjust, NULL, page_draw, on_values, NULL, 0, EF_HIDE_WHEN_DISABLED, PAGE_BOX},
    [E_PIC]   = {"", EL_VALUE, 0, 0, 1, NULL, NULL, NULL, pic_draw, pic_enabled, NULL, 0, EF_STATIC | EF_HIDE_WHEN_DISABLED, PIC_BOX},
    VAL(0, ROW_FIRST), VAL(1, ROW_NEXT), VAL(2, ROW_NEXT), VAL(3, ROW_NEXT), VAL(4, ROW_NEXT), VAL(5, ROW_NEXT),
    PRT(0, PORT_FIRST), PRT(1, ROW_NEXT), PRT(2, ROW_NEXT), PRT(3, ROW_NEXT), PRT(4, ROW_NEXT),
    PRT(5, ROW_NEXT), PRT(6, ROW_NEXT), PRT(7, ROW_NEXT), PRT(8, ROW_NEXT), PRT(9, ROW_NEXT),
    [E_MVOX]  = {"", EL_VALUE, 3, 0, 3, NULL, multi_adjust, NULL, mvox_draw, on_multi, NULL, P_STR_VOX, EF_PUSH | MULTI_EL, MVOX_BOX},
    [E_MHEAD] = {"", EL_VALUE, 0, 0, 1, NULL, NULL, NULL, mhead_draw, on_multi, NULL, 0, EF_STATIC | MULTI_EL, MHEAD_BOX},
    MLN(0), MLN(1), MLN(2), MLN(3),
    MCL(0, 0), MCL(0, 1), MCL(0, 2), MCL(1, 0), MCL(1, 1), MCL(1, 2), MCL(2, 0), MCL(2, 1), MCL(2, 2),
    [E_COG]   = {"", EL_BUTTON, 0, 0, 1, NULL, NULL, cog_activate, cog_draw, cog_enabled, NULL, 0, EF_HIDE_WHEN_DISABLED, COG_BOX},
};
_Static_assert(VALUES == 6 && PORTS == 10 && LINES == 4 && CELLS == 9, "the tables below list them");

const screen_def_t scr_node_screen = {node_el, E_COUNT, true, true, NULL, node_back, NULL, NULL, node_move, true};

/* ---------------- an FM operator's page, the list of the six (ADR-058) ---------------- */

_Static_assert(E_PIC + 1 == NODE_ENV_ROW && VALUES == DX7_OPS, "the envelope is the picture's element, a row per operator");

// "< OP2 >" and where it goes: heard, or the operators it modulates.
static void op_title_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)latched;
    const dx7_patch_t *p = &c->rack->cfg.fm;
    const int op = op_of(c);
    char name[12], to[20] = "heard";
    snprintf(name, sizeof name, "< OP%d >", op + 1);
    if (p->mute >> op & 1) snprintf(to, sizeof to, "muted");
    else if (!dx7_is_carrier(p, op)) {
        int n = snprintf(to, sizeof to, ">");
        for (int k = 0; k < op; k++) if (dx7_modulates(p, op, k)) n += snprintf(to + n, sizeof to - (size_t)n, " OP%d", k + 1);
    }
    r.w -= ui_marks_w(g, c->ui);
    uw_title(g, r, name, to, op_family(c, op));
    if (!focused) return;
    if (ui_colour(g)) ui_ink(g, UC_CURSOR); else u8g2_SetDrawColor(g, 0);
    u8g2_DrawFrame(g, r.x + (ui_colour(g) ? 0 : 1), r.y + (ui_colour(g) ? 0 : 1), r.w - (ui_colour(g) ? 0 : 2), r.h - (ui_colour(g) ? 0 : 2));
    u8g2_SetDrawColor(g, 1);
    ui_ink(g, UC_TEXT);
}
static bool op_title_adjust(const ui_ctx_t *c, int dir) {
    c->ui->map_at = (uint8_t)(NAV_OP0 + (op_of(c) + dir + DX7_OPS) % DX7_OPS + 1);
    return false;
}

static void env_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    pic_draw(g, st, c, r, focused, latched);
    if (!focused) return;
    ui_ink(g, UC_CURSOR);
    u8g2_DrawFrame(g, r.x, r.y, r.w, r.h);
    ui_ink(g, UC_TEXT);
}
// Left / right, encoder B: the point; latched, its level or its time. The push (dir 0): the level, then the time, then neither.
static bool env_adjust(const ui_ctx_t *c, int dir) {
    synth_ui_t *ui = c->ui;
    if (dir == 0) {
        if (!ui->latched) { ui->latched = true; ui->fm_lat = 0; }
        else if (!ui->fm_lat) ui->fm_lat = 1;
        else ui->latched = false;
        return false;
    }
    if (ui->latched) return dx7_value_adjust(&c->rack->cfg.fm, op_of(c), (ui->fm_lat ? DXV_EG_T1 : DXV_EG_L1) + (ui->fm_pt & 3), dir);
    ui->fm_pt = (ui->fm_pt + dir + 4) % 4;
    return false;
}

// A row of the list: the operator's number in its colour, its level and a bar, its ratio, its envelope. R1..R3 drive the cursor's: the bar,
// the ratio and the envelope take their colours.
static void oprow_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)latched;
    const dx7_patch_t *p = &c->rack->cfg.fm;
    const int op = c->arg, asc = u8g2_GetAscent(g), base = r.y + (r.h - 4 + asc) / 2, bx = r.x + 16, bw = r.w * 46 / 100;
    const bool col = ui_colour(g), muted = p->mute >> op & 1;
    const ui_colour_t fam = op_family(c, op);
    char t[12], v[12];
    if (col) ui_fill(g, r.x, r.y, r.w, r.h, UC_TILE); else u8g2_DrawFrame(g, r.x, r.y, r.w, r.h);
    snprintf(t, sizeof t, "%d", op + 1);
    if (col) { ui_fill(g, r.x, r.y, 13, r.h, fam); uw_text(g, r.x + 5, r.y + (r.h + asc) / 2, t, UC_BG); }
    else { u8g2_DrawStr(g, r.x + 5, r.y + (r.h + asc) / 2, t); if (dx7_is_carrier(p, op)) u8g2_DrawFrame(g, r.x + 2, r.y + 2, 11, r.h - 4); }
    if (muted) snprintf(t, sizeof t, "mute"); else snprintf(t, sizeof t, "%d", p->op[op].level);
    uw_text(g, bx, base, t, muted ? UC_DIM : UC_TEXT);
    if (p->op[op].fixed_hz > 0) dx7_value_format(p, op, DXV_FIXED, v, sizeof v);
    else snprintf(v, sizeof v, "x%g", (double)(roundf(dx7_ratio(&p->op[op]) * 100) / 100));
    uw_text(g, bx + bw - u8g2_GetStrWidth(g, v), base, v, focused ? UC_R2 : UC_DIM);
    const int w = p->op[op].level * bw / 99, by = r.y + r.h - 5;
    float knob = -1;
    if (focused && synth_ui_r_knob_caught(c->ui, c->rack, 0, &knob)) knob = -1;
    if (col) {
        const ui_colour_t bc = focused ? UC_R1 : fam;
        ui_fill(g, bx, by, bw, 3, focused ? UC_R1_DIM : UC_PANEL);
        ui_fill(g, bx, by, w, 3, bc);
        if (knob >= 0) ui_fill(g, bx + (int)(knob * (float)(bw - 1)), by - 1, 1, 5, UC_TEXT);
    } else u8g2_DrawBox(g, bx, by, w, 3);
    ui_ink(g, focused ? UC_R3 : fam);
    const int ex = bx + bw + 6;
    draw_eg_line(g, gui_rect(ex, r.y + 2, r.x + r.w - 3 - ex, r.h - 5), &p->op[op]);
    ui_ink(g, UC_TEXT);
    if (focused) { ui_ink(g, UC_CURSOR); u8g2_DrawFrame(g, r.x, r.y, r.w, r.h); ui_ink(g, UC_TEXT); }
}
static bool oprow_adjust(const ui_ctx_t *c, int dir) { return dx7_value_adjust(&c->rack->cfg.fm, c->arg, DXV_LEVEL, dir); }
static void oprow_activate(const ui_ctx_t *c) {
    if (synth_ui_open_node(c->ui, c->rack, NAV_OP0 + c->arg, GP_FM_OP_BASE + c->arg)) c->ui->fm_from_list = true;
}

static bool never(const ui_ctx_t *c) { (void)c; return false; }
#define NO_EL(e) [e] = {"", EL_VALUE, 0, 0, 1, NULL, NULL, NULL, NULL, never, NULL, 0, EF_STATIC | EF_HIDE_WHEN_DISABLED, {0}}
#define OP_ENV_BOX {PL_BELOW, UI_REF(E_TABS), {0, UN_PX, 0}, {1, UN_PX, 0}, {0, UN_SAME, 0}, {80, UN_FILL, 0}}   // (what the six rows leave)
#define OPS_PAGE_BOX {PL_BELOW, UI_REF(E_TITLE), {0, UN_PX, 0}, {1, UN_PX, 0}, {0, UN_SAME, 0}, {1, UN_ROW, 2}}
#define OPS_FIRST {PL_BELOW, UI_REF(E_PAGE), {0, UN_PX, 0}, {2, UN_PX, 0}, {0, UN_SAME, 0}, {13, UN_PCT, 0}}
#define OPR(i, box) [E_V0 + i] = {"", EL_DIRECT, (uint8_t)(3 + i), 0, 1, NULL, oprow_adjust, oprow_activate, oprow_draw, NULL, NULL, i, LIST, box}

// (the same elements at the same places as node_el's, so what reads a page's row reads theirs: the title, the envelope, the rows)
static const el_def_t op_el[E_P0] = {
    NO_EL(E_TITLE), NO_EL(E_PAGE),
    [E_TABS] = {"", EL_DIRECT, 1, 0, 1, NULL, op_title_adjust, NULL, op_title_draw, NULL, NULL, 0, 0, TITLE_BOX},
    [E_PIC]  = {"", EL_DIRECT, 2, 0, 1, NULL, env_adjust, NULL, env_draw, NULL, NULL, 0, EF_PUSH, OP_ENV_BOX},
    VAL(0, ROW_FIRST), VAL(1, ROW_NEXT), VAL(2, ROW_NEXT), VAL(3, ROW_NEXT), VAL(4, ROW_NEXT), VAL(5, ROW_NEXT),
};
const screen_def_t scr_op_screen = {op_el, E_P0, true, true, NULL, node_back, NULL, NULL, NULL, true};

static const el_def_t ops_el[E_P0] = {
    [E_TITLE] = {"", EL_VALUE, 0, 0, 1, NULL, NULL, NULL, title_draw, NULL, NULL, 0, EF_STATIC, TITLE_BOX},
    NO_EL(E_TABS), NO_EL(E_PIC),
    [E_PAGE]  = {"", EL_DIRECT, 2, 0, 1, NULL, page_adjust, NULL, page_draw, NULL, NULL, 0, 0, OPS_PAGE_BOX},
    OPR(0, OPS_FIRST), OPR(1, ROW_NEXT), OPR(2, ROW_NEXT), OPR(3, ROW_NEXT), OPR(4, ROW_NEXT), OPR(5, ROW_NEXT),
};
const screen_def_t scr_ops_screen = {ops_el, E_P0, true, true, NULL, node_back, NULL, NULL, NULL, true};

/* ---------------- PICK ---------------- */

// The rack's modulation sources for this module (every module that can have a target, but itself), in slot order.
static int sources(const ui_ctx_t *c, int *out) {
    int n = 0;
    for (int k = 0; k < c->rack->count; k++) if (k != node_of(c) && rack_can_target((module_type_t)c->rack->slot[k].type)) out[n++] = k;
    return n;
}

static void pick_title_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)focused; (void)latched;
    r.w -= ui_marks_w(g, c->ui);
    char t[24], name[8];
    rack_slot_name(c->rack, node_of(c), name, sizeof name);
    snprintf(t, sizeof t, "PATCH %s", name);
    uw_title(g, r, t, "<- source", UC_MOD);
}

static void to_value(const ui_ctx_t *c, char *out, int n) { snprintf(out, (size_t)n, "%s", rack_param_long(type_of(c), c->ui->pick_param)); }
static bool to_adjust(const ui_ctx_t *c, int dir) {
    const int p = next_param(type_of(c), c->ui->pick_param + dir, dir);
    if (p >= 0) c->ui->pick_param = (uint8_t)p;
    return false;
}
static void to_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    char v[20];
    to_value(c, v, sizeof v);
    uw_value_row(g, st, r, "To", v, -1.0f, UC_MOD, latched ? GUI_LATCHED : focused ? GUI_FOCUSED : GUI_PLAIN, false, 0, -1.0f);
}

// Where a source goes now: "-> FL2 Res", or "free".
static void source_now(const ui_ctx_t *c, int k, char *out, int n) {
    const rack_slot_t *s = &c->rack->slot[k];
    const int ti = s->tgt_id ? rack_target(c->rack, s->tgt_id) : RACK_NONE;
    if (ti == RACK_NONE) { snprintf(out, (size_t)n, "free"); return; }
    char tn[8];
    rack_target_name(c->rack, ti, s->tgt_param, tn, sizeof tn);
    snprintf(out, (size_t)n, "-> %s %s", tn, rack_target_param(c->rack, ti, s->tgt_param));
}

static void info_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)focused; (void)latched;
    int src[SOURCES];
    const int n = sources(c, src), f = c->ui->row - 1 - K_S0;
    char line[40] = "push: connect";
    if (f >= 0 && f < n) {
        char who[8], now[24];
        rack_slot_name(c->rack, src[f], who, sizeof who);
        source_now(c, src[f], now, sizeof now);
        if (strcmp(now, "free")) snprintf(line, sizeof line, "%s leaves %s", who, now + 3);
        else snprintf(line, sizeof line, "%s is free", who);
    }
    uw_text(g, r.x + 3, r.y + r.h - 2, line, UC_DIM);
}

static bool source_enabled(const ui_ctx_t *c) { int s[SOURCES]; return c->arg < sources(c, s); }

static void source_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)latched;
    int src[SOURCES];
    if (c->arg >= sources(c, src)) return;
    const int k = src[c->arg];
    char name[24], now[24], code[8];
    rack_slot_name(c->rack, k, code, sizeof code);
    snprintf(name, sizeof name, "%s %s", code, rack_type_name((module_type_t)c->rack->slot[k].type));
    source_now(c, k, now, sizeof now);
    uw_list_row(g, st, r, name, now, ui_family((module_type_t)c->rack->slot[k].type), focused);
}

static void source_activate(const ui_ctx_t *c) {
    int src[SOURCES];
    if (c->arg >= sources(c, src)) return;
    if (rack_set_target(c->rack, src[c->arg], node_of(c), c->ui->pick_param)) c->ui->rack_dirty = true;   // applied when the menu closes
    c->ui->map_pick = false;
    c->ui->map_page = 1;                                                           // back on the ports: the new cable is there
    c->ui->row = E_P0 + 1;
    c->ui->latched = false;
}

static bool pick_back(const ui_ctx_t *c) {
    c->ui->map_pick = false;
    c->ui->row = E_P0 + 1;
    c->ui->latched = false;
    return true;
}

#define TO_BOX   {PL_BELOW, 0, {0, UN_PX, 0}, {2, UN_PX, 0}, {0, UN_SAME, 0}, {1, UN_ROW, 2}}
#define INFO_BOX {PL_BELOW, 0, {0, UN_PX, 0}, {1, UN_PX, 0}, {0, UN_SAME, 0}, {1, UN_ROW, 1}}
#define SRC_FIRST {PL_BELOW, 0, {0, UN_PX, 0}, {1, UN_PX, 0}, {0, UN_SAME, 0}, {1, UN_ROW, 3}}
#define SRC(i, box) [K_S0 + i] = {"", EL_BUTTON, (uint8_t)(3 + i), 0, 1, NULL, NULL, source_activate, source_draw, source_enabled, NULL, i, LIST, box}
#define SRC4(i) SRC(i, ROW_NEXT), SRC(i + 1, ROW_NEXT), SRC(i + 2, ROW_NEXT), SRC(i + 3, ROW_NEXT)

static const el_def_t pick_el[K_COUNT] = {
    [K_TITLE] = {"", EL_VALUE, 0, 0, 1, NULL, NULL, NULL, pick_title_draw, NULL, NULL, 0, EF_STATIC, TITLE_BOX},
    [K_TO]    = {"", EL_VALUE, 1, 0, 1, to_value, to_adjust, NULL, to_draw, NULL, NULL, 0, 0, TO_BOX},
    [K_INFO]  = {"", EL_VALUE, 0, 0, 1, NULL, NULL, NULL, info_draw, NULL, NULL, 0, EF_STATIC, INFO_BOX},
    SRC(0, SRC_FIRST), SRC(1, ROW_NEXT), SRC(2, ROW_NEXT), SRC(3, ROW_NEXT), SRC4(4), SRC4(8), SRC4(12),
};

const screen_def_t scr_pick_screen = {pick_el, K_COUNT, true, true, NULL, pick_back, NULL, NULL, NULL, true};
