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
//            A cable out also has its level (left / right), one into a Mixer its input on a row of its own; then Para and Env trig
//            (a processor that can run once).
// The voice's page (2026-11-27: the synth's own page that was the main view's): VALUES only. FM's voice (ADR-058): FM SYNTH (Patch, Algo, Vol,
// Bright, Time, Fb: the operator tree) and OPERATORS, the six in a list (a screen of its own, scr_ops_screen: a row each with its level, its
// ratio and its envelope; left / right its level, R1..R3 as on the map, a push its page). An operator's page (scr_op_screen): "< OP2 >" the
// operator (left / right the next), its envelope (left / right a point, R1 / R2 its level and time; a push latches the level, a second the
// time, a third lets go), then Lvl, Ratio, Fine, Vel, Key, Fix. Strings (ADR-059): a page a box, the same screen: STRINGS
// (the STR box's), LOWPASS, ENVELOPE (its picture's points as an operator's: a push latches the point's value), and the four voices' VOICES, a
// table (the VOICES section below); left / right on the title goes round the four. The Input's: its one page, on the first screen.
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
#define PORTS   18                       // port rows
#define SOURCES 24                       // PICK rows (RACK_MAX)

enum { E_TITLE, E_TABS, E_PAGE, E_PIC, E_V0, E_P0 = E_V0 + VALUES, E_COG = E_P0 + PORTS, E_COUNT };
enum { K_TITLE, K_TO, K_INFO, K_S0, K_COUNT = K_S0 + SOURCES };
_Static_assert(SOURCES == RACK_MAX, "one row per module");

static int node_of(const ui_ctx_t *c) { return c->ui->map_at - 1; }                       // also the module's slot (nav_graph.h)
static bool is_own(const ui_ctx_t *c) { return node_of(c) >= RACK_MAX; }                   // the voice (else a module: screen_shown checks)
static bool is_fm(const ui_ctx_t *c) { return synth_type_is_fm(c->rack->cfg.type); }
static bool is_str(const ui_ctx_t *c) { return is_own(c) && synth_type_is_strings(c->rack->cfg.type); }
static uint8_t own_key(int node) { return synth_ui_own_key(node); }                        // (its focus, its pages' key)
static int op_of(const ui_ctx_t *c) { return node_of(c) - NAV_OP0; }                       // (scr_op_screen: its operator, 0..5)
static ui_colour_t op_family(const ui_ctx_t *c, int op) {                                  // as on the map: heard, only modulating, muted
    const dx7_patch_t *p = &c->rack->cfg.fm;
    return p->mute >> op & 1 ? UC_DIM : dx7_is_carrier(p, op) ? UC_SRC : UC_SHP;
}
static rack_slot_t *slot_of(const ui_ctx_t *c) { return &c->rack->slot[node_of(c)]; }
static module_type_t type_of(const ui_ctx_t *c) { return (module_type_t)slot_of(c)->type; }
static ui_colour_t family_of(const ui_ctx_t *c) { return is_str(c) ? scr_str_family(c->params, node_of(c)) : op_of(c) >= 0 ? op_family(c, op_of(c)) : is_own(c) ? UC_SRC : ui_family(type_of(c)); }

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
static bool node_back(const ui_ctx_t *c);
#define COG_W 13                                                                   // the cog's room at the title's left

// With the sections (HWV2) these pages wear the header the other screens wear: GUI_BAR_H high, the section's badge at its left, the page's
// name after it (and the cog), a rule in the page's colour under it. head_h: its height without the rule, 0 without sections. head_name: the
// name on its colour, what it is at the right.
static int head_h(const ui_ctx_t *c) { return c->ui->hdr_sec ? GUI_BAR_H - 1 : 0; }
static int badge_w(u8g2_t *g, const ui_ctx_t *c) { return head_h(c) ? u8g2_GetStrWidth(g, c->ui->hdr_sec) + 6 : 0; }   // (the badge and a gap)
static void head_name(u8g2_t *g, const ui_ctx_t *c, gui_rect_t r, int cog, const char *name, const char *what, ui_colour_t family) {
    const int asc = u8g2_GetAscent(g), base = r.y + (r.h + asc) / 2;
    int x = r.x + ui_section_badge(g, r.x, r.y, r.h, c->ui, false) + 2 + cog;
    const int nw = u8g2_GetStrWidth(g, name) + 6, ww = u8g2_GetStrWidth(g, what), right = r.x + r.w - 2;
    if (ui_colour(g)) {
        ui_fill(g, x, r.y + 1, nw, r.h - 2, family);
        uw_text(g, x + 3, base, name, UC_BG);
    } else {
        const uint8_t mode = g->font_decode.is_transparent;
        u8g2_DrawBox(g, x, r.y + 1, nw, r.h - 2);
        u8g2_SetDrawColor(g, 0);
        u8g2_SetFontMode(g, 1);
        u8g2_DrawStr(g, x + 3, base, name);
        u8g2_SetFontMode(g, mode);
        u8g2_SetDrawColor(g, 1);
    }
    x += nw + 4;
    ui_ink(g, family);
    if (right - ww >= x) u8g2_DrawStr(g, right - ww, base, what);                   // (no room: the name is enough)
    u8g2_DrawHLine(g, r.x, r.y + r.h, u8g2_GetDisplayWidth(g) - r.x);             // (under the corner's marks too)
    ui_ink(g, UC_TEXT);
}

void scr_node_title(u8g2_t *g, const ui_ctx_t *c, gui_rect_t r, const char *name, const char *what, ui_colour_t family) {
    r.w -= ui_marks_w(g, c->ui);
    if (head_h(c)) head_name(g, c, r, 0, name, what, family); else uw_title(g, r, name, what, family);
}

static void title_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)focused; (void)latched;
    r.w -= ui_marks_w(g, c->ui);                                                   // (the corner: the battery, the modifier held)
    char name[8];
    const char *what;
    ui_colour_t family = UC_SRC;
    if (is_own(c)) { snprintf(name, sizeof name, "%s", is_fm(c) ? "FM" : "IN"); what = is_fm(c) ? "FM synth" : "input"; }
    else { rack_slot_name(c->rack, node_of(c), name, sizeof name); what = rack_type_name(type_of(c)); family = ui_family(type_of(c)); }
    if (head_h(c)) { head_name(g, c, r, cog_enabled(c) ? COG_W : 0, name, what, family); return; }
    if (cog_enabled(c)) { r.x += COG_W; r.w -= COG_W; }
    uw_title(g, r, name, what, family);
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
    if (has_set && ui->map_mpage >= ring) { ui->map_set = true; ui->map_mpage = 0; }   // (a page past the ring: SET)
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
    if (pg->graph == GRAPH_STR_OSC || pg->graph == GRAPH_STR_LP || pg->graph == GRAPH_AMP_ENV) {   // Strings' pages: the box's three values, as on the
        static const int8_t fixed[3][RACK_SHOWN] = {{1, 2, 4}, {1, 2, 3}, {0, 2, 3}};              // map; the fourth (PW, Vel, Dec) takes a knob
        const int q = pg->graph == GRAPH_STR_OSC ? 0 : pg->graph == GRAPH_STR_LP ? 1 : 2;          // while the cursor is on it
        const int at = ui_on_env(ui, pg) ? ui->fm_pt & 3 : ui->row - 1 - E_V0;
        for (int k = 0; k < RACK_SHOWN; k++) row[k] = fixed[q][k];
        if (q == 0 && at == 3) row[2] = 3;
        if (q == 1 && at == 4) row[2] = 4;
        if (q == 2 && at == 1) row[0] = 1;
        return RACK_SHOWN;
    }
    for (int k = 0; k < RACK_SHOWN; k++) row[k] = -1;
    for (int i = 0; i < pg->count && i < VALUES; i++) {
        if (!row_sweeps(ui, rack, pg, i, &t)) continue;
        if (i <= ui->row - 1 - E_V0 && ui->row <= E_V0 + VALUES) cur = n;            // (the cursor on it, or under it)
        if (i >= 2 && ui_on_env(ui, pg)) break;                                      // (an operator's envelope: the point's two)
        sweep[n++] = i;
    }
    const int first = cur < RACK_SHOWN ? 0 : cur - (RACK_SHOWN - 1);
    for (int j = first; j < n && j < first + RACK_SHOWN; j++) row[j % RACK_SHOWN] = sweep[j];
    return n;
}

static int vox_r_target(const synth_ui_t *ui, int k, macro_t *t);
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
    if (pg.graph == GRAPH_STR_VOICES) return vox_r_target(ui, k, t);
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
bool ui_node_cog_toggle(const ui_ctx_t *c) {
    if (c->ui->map_set) return node_back(c);
    if (!cog_enabled(c)) return false;
    cog_activate(c);
    return true;
}
static void cog_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)latched;
    r.x += badge_w(g, c);                                                           // (after the section's badge)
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

// ... and the same for a value of the voice. FM (VP_*): its feedback, an operator's level or ratio; Strings (VS_*).
static bool voice_modulated(const ui_ctx_t *c, const macro_t *t) {
    int p = -1;
    if (t->kind == MACRO_FM) p = t->id == DX7_GLOBAL_OP ? (t->prm == DXG_FB ? VP_FB : -1) : t->prm == DXV_LEVEL ? VP_LEVEL1 + t->id : t->prm == DXV_COARSE ? VP_RATIO1 + t->id : -1;
    else if (is_str(c)) p = t->prm == P_STR_DETUNE ? VS_DETUNE : t->prm == P_STR_PW ? VS_PW : t->prm == P_STR_LEVEL ? VS_LEVEL : t->prm == P_STR_LPCUT ? VS_CUT : -1;
    rack_mod_t m[RACK_MODS_MAX];
    for (int k = rack_mods(c->rack, m, RACK_MODS_MAX) - 1; p >= 0 && k >= 0; k--) if (m[k].to == RACK_VOICE && m[k].param == p) return true;
    return false;
}

static bool is_depth(const ui_ctx_t *c, int i) { return i == rack_depth_index(type_of(c)); }

// A value of Strings that does nothing now: the pulse width of another wave, the lowpass's while it is off.
static bool idle_row(const ui_ctx_t *c, const page_t *pg, int i) {
    if (pg->graph == GRAPH_STR_OSC) return pg->params[i] == P_STR_PW && c->params->str.wave != STRW_PULSE_;
    return pg->graph == GRAPH_STR_LP && i > 0 && !c->params->str.lp_on;
}

// A row of the synth's own settings (the voice's): its text, a bar for a value read exactly (not a list: Wav, Patch), its knob.
static void global_row_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, const page_t *pg, gui_state_t state) {
    char v[24];
    const char *lab = ui_page_row_text(c->ui, c->params, c->seq, c->rack, pg, c->arg + 1, v, sizeof v);
    if (idle_row(c, pg, c->arg)) { uw_field(g, st, r, lab, v, family_of(c), state, true); return; }
    macro_t t;
    const bool has = ui_page_row_target(c->ui, c->rack, pg, c->arg + 1, &t);
    float knob;
    const int k = row_knob(c, pg, c->arg, &knob);
    const float frac = has ? synth_ui_target_peek(c->params, c->seq, c->rack, &t) : -1.0f;
    uw_value_row(g, st, r, lab, v, frac, family_of(c), state, has && voice_modulated(c, &t), k, knob);
}

// The cursor on an envelope's picture: the row that shows what its push latches. FM: the point's level or its time; Strings: the point's value.
static int env_row(const synth_ui_t *ui, const page_t *pg) { return pg->graph == GRAPH_AMP_ENV ? ui->fm_pt & 3 : ui->latched && ui->fm_lat; }

static void value_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    page_t pg;
    page_of(c, &pg);
    const int prm = row_param(&pg, c->arg);
    const bool env_latched = ui_on_env(c->ui, &pg) && c->ui->latched && c->arg == env_row(c->ui, &pg);   // (the envelope's push)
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
        if (pg.slot != GLOBAL_PAGE && pg.params[c->arg] == PRM_EDIT) {               // the app opens the EDIT page on the file
            c->ui->latched = false;
            c->ui->smp_edit_req = (uint8_t)(slot_of(c)->id + 1);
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

/* ---------------- VOICES (Strings): the elements ---------------- */

// The four voices of a key on one page (the VOICES section below draws it): the title, a line a voice (static: its number, its pan), the
// line's five cells, and for a voice the key does not play its place ("+ voice 3"). (The title is where scr_op_screen's is.)
enum { W_NONE, W_TITLE, W_LINE, W_C0 = W_LINE + STR_VOX, W_CELLS = STR_VOX * STV_COUNT, W_ADD = W_C0 + W_CELLS, W_COUNT = W_ADD + STR_VOX };
static int vox_el(int k) { return W_C0 + k * STV_COUNT; }
// The voice the cursor is on, -1: the title.
static int vox_line(const synth_ui_t *ui) {
    const int e = ui->row - 1;
    return e >= W_C0 && e < W_ADD ? (e - W_C0) / STV_COUNT : e >= W_ADD && e < W_COUNT ? e - W_ADD : -1;
}

int scr_node_first_row(synth_ui_t *ui, const rack_t *rack, int node) {
    if (node == NAV_OUT) return scr_out_first_row;
    page_t pg;
    page_on_show(ui, rack, node, &pg);
    return (pg.graph == GRAPH_STR_VOICES ? vox_el(node - NAV_OP0) : E_V0) + 1;
}

bool synth_ui_node_target(const synth_ui_t *ui, const rack_t *rack, macro_t *out) {
    const int node = ui->map_at - 1;
    if (!ui->in_rack || ui->map_pick || ui->map_page != 0 || !synth_ui_node_has_page(rack, node)) return false;
    page_t pg;
    page_on_show((synth_ui_t *)ui, rack, node, &pg);             // (only settles which page is on show)
    if (pg.graph == GRAPH_STR_VOICES) {                          // VOICES: a cell
        const int cell = ui->row - 1 - W_C0;
        if (cell < 0 || cell >= W_CELLS) return false;
        *out = (macro_t){MACRO_GLOBAL, 0, (uint16_t)str_voice_param(cell / STV_COUNT, (str_vox_t)(cell % STV_COUNT))};
        return true;
    }
    const int i = ui_on_env(ui, &pg) ? env_row(ui, &pg) : ui->row - 1 - E_V0;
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

static int target_node(const rack_t *r, int to, int param) { const int b = to >= 0 ? 0 : rack_voice_box(r, param); return to >= 0 ? to : b < 0 ? NAV_VOICE : NAV_OP0 + b; }
typedef enum { PORT_IN, PORT_OUT, PORT_MOD_IN, PORT_MOD_OUT, PORT_ADD, PORT_OUT_IN, PORT_PARA, PORT_PENV } port_kind_t;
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
        // a cable out: its level (left / right); into a Mixer, a row under it says which input (the map's menu had these, ADR-071)
        uint64_t used = 0;
        for (int e = 0; e < gr->n_edges && n < PORTS - 1; e++) {
            if (gr->edge[e].kind != EDGE_AUDIO || gr->edge[e].from != node) continue;
            const int to = gr->edge[e].to;
            int cb = -1;
            for (int k = 0; k < r->n_cables && k < 64 && cb < 0; k++) {
                if (used >> k & 1u || r->cable[k].kind != CABLE_AUDIO || r->cable[k].from != r->slot[node].id) continue;
                const int end = rack_find_end(r, r->cable[k].to);
                if ((end == RACK_OUT ? NAV_OUT : end) == to) cb = k;
            }
            node_name(c, to, who, sizeof who);
            p[n] = (port_t){PORT_OUT, to, cb < 0 ? -1 : node, "out", "", UC_TEXT, cb + 1};
            if (cb < 0) snprintf(p[n].right, sizeof p[n].right, "-> %s", who);
            else {
                used |= (uint64_t)1 << cb;
                rack_cable_format(r, cb, depth, sizeof depth);
                snprintf(p[n].right, sizeof p[n].right, "-> %s %s", who, depth);
            }
            n++;
            if (cb >= 0 && to < r->count && rack_audio_inputs((module_type_t)r->slot[to].type) > 1 && n < PORTS - 1) {
                p[n] = (port_t){PORT_OUT_IN, to, node, "  input", "", UC_TEXT, cb + 1};
                char pn[8];
                snprintf(p[n].right, sizeof p[n].right, "%s", rack_audio_input_name((module_type_t)r->slot[to].type, r->cable[cb].param, pn, sizeof pn));
                n++;
            }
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
            p[n] = (port_t){PORT_MOD_OUT, target_node(r, ti, pat->lane[l].tgt_param), -1, "mod out", "", UC_MOD, 0};
            snprintf(p[n].right, sizeof p[n].right, "-> %s %s L%d", who, rack_target_param(r, ti, pat->lane[l].tgt_param), l + 1);
            n++;
        }
    } else if (rack_can_target(t) && s->tgt_id && n < PORTS - 1) {
        const int ti = rack_target(r, s->tgt_id);
        if (ti != RACK_NONE) {
            rack_target_name(r, ti, s->tgt_param, who, sizeof who);
            depth[0] = 0;
            if (rack_depth_index(t) >= 0) rack_depth_format(r, node, depth, sizeof depth);
            p[n] = (port_t){PORT_MOD_OUT, target_node(r, ti, s->tgt_param), node, "mod out", "", UC_MOD, 0};
            snprintf(p[n].right, sizeof p[n].right, "-> %s %s %s", who, rack_target_param(r, ti, s->tgt_param), depth);
            n++;
        }
    }
    for (int k = 0; k < r->n_cables && n < PORTS - 1; k++) {
        const int ti = r->cable[k].kind == CABLE_MOD && r->cable[k].from == id ? rack_target(r, r->cable[k].to) : RACK_NONE;
        if (ti == RACK_NONE) continue;
        rack_target_name(r, ti, r->cable[k].param, who, sizeof who);
        rack_cable_format(r, k, depth, sizeof depth);
        p[n] = (port_t){PORT_MOD_OUT, target_node(r, ti, r->cable[k].param), node, "mod out", "", UC_MOD, k + 1};
        snprintf(p[n].right, sizeof p[n].right, "-> %s %s %s", who, rack_target_param(r, ti, r->cable[k].param), depth);
        n++;
    }
    if (rack_can_para(r, node) && n < PORTS - 2) {                                 // how it runs: once on the voices' sum, or in each
        p[n] = (port_t){PORT_PARA, -1, node, "para", "", UC_TEXT, 0};
        snprintf(p[n].right, sizeof p[n].right, "%s", r->slot[node].para ? "On" : "Off");
        n++;
        if (r->slot[node].para) {
            p[n] = (port_t){PORT_PENV, -1, node, "env trig", "", UC_TEXT, 0};
            snprintf(p[n].right, sizeof p[n].right, "%s", rack_penv_name(r->slot[node].penv));
            n++;
        }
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

static void para_toggle(const ui_ctx_t *c, int slot) {                             // refused, the popup says why
    if (rack_set_para(c->rack, slot, !c->rack->slot[slot].para)) c->ui->rack_dirty = true;
    else snprintf(c->ui->rack_msg, sizeof c->ui->rack_msg, "Para: a module after it runs per voice");
}

static void port_activate(const ui_ctx_t *c) {
    port_t p[PORTS];
    if (c->arg >= ports(c, p)) return;
    const port_t *q = &p[c->arg];
    if (q->kind == PORT_PARA) { para_toggle(c, node_of(c)); return; }
    if (q->kind == PORT_PENV || q->kind == PORT_OUT_IN) return;                    // (values: left / right)
    if (q->kind == PORT_ADD) {                                                     // the PICK list
        const int first = next_param(type_of(c), 0, 1);
        c->ui->pick_param = (uint8_t)(first < 0 ? 0 : first);
        c->ui->map_pick = true;
        c->ui->row = K_S0 + 1;
        c->ui->latched = false;
        return;
    }
    if (q->other == NAV_VOICE || q->other >= NAV_OP0) {                            // the voice, one of its boxes: its page (no ports there)
        synth_ui_open_node(c->ui, c->rack, q->other, -1);
        return;
    }
    if (q->other == NAV_OUT && synth_ui_out_page(c->ui, c->rack)) {                // the OUT: the backtrack's page (no ports there)
        c->ui->map_at = NAV_OUT + 1;
        c->ui->row = scr_out_first_row;
        c->ui->latched = false;
        return;
    }
    if (q->other < 0 || q->other >= c->rack->count) return;
    c->ui->map_at = (uint8_t)(q->other + 1);                                       // follow the cable: the other end's ports
    c->ui->row = E_P0 + 1;
    c->ui->latched = false;
}

static bool port_adjust(const ui_ctx_t *c, int dir) {
    port_t p[PORTS];
    if (c->arg >= ports(c, p) || p[c->arg].mod_slot < 0) return false;
    if (p[c->arg].kind == PORT_PARA) { para_toggle(c, node_of(c)); return false; }
    if (p[c->arg].kind == PORT_PENV) {
        const int v = c->rack->slot[node_of(c)].penv + dir;
        if (v >= 0 && v < PARA_ENV_COUNT) { c->rack->slot[node_of(c)].penv = (uint8_t)v; c->ui->rack_dirty = true; }
        return false;
    }
    if (p[c->arg].kind == PORT_OUT_IN) {                                           // the next input it can take
        if (rack_cable_cycle_port(c->rack, p[c->arg].cable1 - 1, dir)) c->ui->rack_dirty = true;
        else snprintf(c->ui->rack_msg, sizeof c->ui->rack_msg, "No other input free");
        return false;
    }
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

static const el_def_t node_el[E_COUNT] = {
    [E_TITLE] = {"", EL_VALUE, 0, 0, 1, NULL, NULL, NULL, title_draw, NULL, NULL, 0, EF_STATIC | EF_HEAD, TITLE_BOX},
    [E_TABS]  = {"", EL_DIRECT, 1, 0, 1, NULL, tabs_adjust, NULL, tabs_draw, NULL, NULL, 0, 0, TABS_BOX},
    [E_PAGE]  = {"", EL_DIRECT, 2, 0, 1, NULL, page_adjust, NULL, page_draw, on_values, NULL, 0, EF_HIDE_WHEN_DISABLED, PAGE_BOX},
    [E_PIC]   = {"", EL_VALUE, 0, 0, 1, NULL, NULL, NULL, pic_draw, on_values, NULL, 0, EF_STATIC | EF_HIDE_WHEN_DISABLED, PIC_BOX},
    VAL(0, ROW_FIRST), VAL(1, ROW_NEXT), VAL(2, ROW_NEXT), VAL(3, ROW_NEXT), VAL(4, ROW_NEXT), VAL(5, ROW_NEXT),
    PRT(0, PORT_FIRST), PRT(1, ROW_NEXT), PRT(2, ROW_NEXT), PRT(3, ROW_NEXT), PRT(4, ROW_NEXT),
    PRT(5, ROW_NEXT), PRT(6, ROW_NEXT), PRT(7, ROW_NEXT), PRT(8, ROW_NEXT), PRT(9, ROW_NEXT),
    PRT(10, ROW_NEXT), PRT(11, ROW_NEXT), PRT(12, ROW_NEXT), PRT(13, ROW_NEXT), PRT(14, ROW_NEXT), PRT(15, ROW_NEXT), PRT(16, ROW_NEXT), PRT(17, ROW_NEXT),
    [E_COG]   = {"", EL_BUTTON, 0, 0, 1, NULL, NULL, cog_activate, cog_draw, cog_enabled, NULL, 0, EF_HIDE_WHEN_DISABLED, COG_BOX},
};
_Static_assert(VALUES == 6 && PORTS == 18, "the tables below list them");

const screen_def_t scr_node_screen = {node_el, E_COUNT, true, true, NULL, node_back, NULL, NULL, NULL, true};

/* ---------------- a page of one of the voice's boxes: an FM operator's, Strings' (ADR-058, 059); the list of the six ---------------- */

_Static_assert(E_PIC + 1 == NODE_ENV_ROW && VALUES == DX7_OPS, "the envelope is the picture's element, a row per operator");

// Strings' four pages, in the order the title goes through them: the STR box's, the voices', the lowpass's, the envelope's; what is written
// at the right of each.
static const uint8_t str_pages[4] = {NAV_VOICE, NAV_OP0, NAV_OP0 + STR_BOX_LP, NAV_OP0 + STR_BOX_ENV};
static int str_page(int node) { return node == NAV_VOICE ? 0 : node < NAV_OP0 + STR_BOX_LP ? 1 : node - (NAV_OP0 + STR_BOX_LP) + 2; }
static void str_title(const ui_ctx_t *c, char *name, int n, char *right, int rn) {
    const str_params_t *s = &c->params->str;
    const int pg_i = str_page(node_of(c)), keys = synth_config_voices(&c->rack->cfg) / str_voices(s);
    page_t pg;
    page_of(c, &pg);
    snprintf(name, (size_t)n, "< %s >", pg.title);
    if (pg_i == 0) param_format(c->params, P_STR_WAVE, right, (size_t)rn);
    else if (pg_i == 1) snprintf(right, (size_t)rn, "%d key%s", keys, keys == 1 ? "" : "s");
    else if (pg_i == 3) snprintf(right, (size_t)rn, s->lp_on ? "level, LP" : "level");
    else if (s->lp_on) param_format(c->params, P_STR_LPCUT, right, (size_t)rn);
    else snprintf(right, (size_t)rn, "off");
}

// "< OP2 >" and where it goes: heard, or the operators it modulates. Strings: str_title.
static void op_title_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)latched;
    const dx7_patch_t *p = &c->rack->cfg.fm;
    const int op = op_of(c);
    const bool str = is_str(c);
    char name[20], to[20] = "heard";
    if (str) str_title(c, name, sizeof name, to, sizeof to);
    else snprintf(name, sizeof name, "< OP%d >", op + 1);
    if (str) {}
    else if (p->mute >> op & 1) snprintf(to, sizeof to, "muted");
    else if (!dx7_is_carrier(p, op)) {
        int n = snprintf(to, sizeof to, ">");
        for (int k = 0; k < op; k++) if (dx7_modulates(p, op, k)) n += snprintf(to + n, sizeof to - (size_t)n, " OP%d", k + 1);
    }
    r.w -= ui_marks_w(g, c->ui);
    const ui_colour_t family = !str ? op_family(c, op) : str_page(node_of(c)) == 1 ? UC_SRC : family_of(c);
    if (head_h(c)) {                                                               // (the frame: round the name's side, not the badge)
        head_name(g, c, r, 0, name, to, family);
        r.x += badge_w(g, c);
        r.w -= badge_w(g, c);
    } else uw_title(g, r, name, to, family);
    if (!focused) return;
    if (ui_colour(g)) ui_ink(g, UC_CURSOR); else u8g2_SetDrawColor(g, 0);
    u8g2_DrawFrame(g, r.x + (ui_colour(g) ? 0 : 1), r.y + (ui_colour(g) ? 0 : 1), r.w - (ui_colour(g) ? 0 : 2), r.h - (ui_colour(g) ? 0 : 2));
    u8g2_SetDrawColor(g, 1);
    ui_ink(g, UC_TEXT);
}
static bool op_title_adjust(const ui_ctx_t *c, int dir) {
    if (is_str(c)) { c->ui->map_at = (uint8_t)(str_pages[(str_page(node_of(c)) + dir + 4) % 4] + 1); return false; }   // (the title's the same element in each)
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
static bool env_enabled(const ui_ctx_t *c) { return !is_str(c) || node_of(c) == NAV_OP0 + STR_BOX_ENV; }   // (STRINGS', LOWPASS's picture only shows)
// Left / right, encoder B: the point; latched, its level or its time. The push (dir 0): the level, then the time, then neither. Strings: a
// point has one value.
static bool env_adjust(const ui_ctx_t *c, int dir) {
    synth_ui_t *ui = c->ui;
    if (dir == 0) {
        if (is_str(c)) ui->latched = !ui->latched;
        else if (!ui->latched) { ui->latched = true; ui->fm_lat = 0; }
        else if (!ui->fm_lat) ui->fm_lat = 1;
        else ui->latched = false;
        return false;
    }
    if (ui->latched && is_str(c)) return param_adjust(c->params, (param_id_t)(P_AMP_A + (ui->fm_pt & 3)), dir) != 0;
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
#define OPS_PAGE_BOX {PL_BELOW, UI_REF(E_TITLE), {0, UN_PX, 0}, {1, UN_PX, 0}, {0, UN_SAME, 0}, {1, UN_ROW, 2}}
#define OPS_FIRST {PL_BELOW, UI_REF(E_PAGE), {0, UN_PX, 0}, {2, UN_PX, 0}, {0, UN_SAME, 0}, {13, UN_PCT, 0}}
#define OPR(i, box) [E_V0 + i] = {"", EL_DIRECT, (uint8_t)(3 + i), 0, 1, NULL, oprow_adjust, oprow_activate, oprow_draw, NULL, NULL, i, LIST, box}

// The picture: what the page's rows leave (an operator's six, 80 px with them), under the title.
static void op_layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    page_t pg;
    page_of(c, &pg);
    const int row_h = gui_row_h(g, st), top = head_h(c) ? GUI_BAR_H + 1 : row_h + 4, h = area.h - top - 80 + (VALUES - pg.count) * (row_h + 4);
    memset(rect, 0, E_P0 * sizeof *rect);
    rect[E_PIC] = gui_rect(area.x, area.y + top, area.w, h < 0 ? 0 : h);
}

// (the same elements at the same places as node_el's, so what reads a page's row reads theirs: the title, the envelope, the rows)
static const el_def_t op_el[E_P0] = {
    NO_EL(E_TITLE), NO_EL(E_PAGE),
    [E_TABS] = {"", EL_DIRECT, 1, 0, 1, NULL, op_title_adjust, NULL, op_title_draw, NULL, NULL, 0, EF_HEAD, TITLE_BOX},
    [E_PIC]  = {"", EL_DIRECT, 2, 0, 1, NULL, env_adjust, NULL, env_draw, env_enabled, NULL, 0, EF_PUSH, {0}},
    VAL(0, ROW_FIRST), VAL(1, ROW_NEXT), VAL(2, ROW_NEXT), VAL(3, ROW_NEXT), VAL(4, ROW_NEXT), VAL(5, ROW_NEXT),
};
const screen_def_t scr_op_screen = {op_el, E_P0, true, true, op_layout, node_back, NULL, NULL, NULL, true};

static const el_def_t ops_el[E_P0] = {
    [E_TITLE] = {"", EL_VALUE, 0, 0, 1, NULL, NULL, NULL, title_draw, NULL, NULL, 0, EF_STATIC | EF_HEAD, TITLE_BOX},
    NO_EL(E_TABS), NO_EL(E_PIC),
    [E_PAGE]  = {"", EL_DIRECT, 2, 0, 1, NULL, page_adjust, NULL, page_draw, NULL, NULL, 0, 0, OPS_PAGE_BOX},
    OPR(0, OPS_FIRST), OPR(1, ROW_NEXT), OPR(2, ROW_NEXT), OPR(3, ROW_NEXT), OPR(4, ROW_NEXT), OPR(5, ROW_NEXT),
};
const screen_def_t scr_ops_screen = {ops_el, E_P0, true, true, NULL, node_back, NULL, NULL, NULL, true};

/* ---------------- VOICES (Strings): the four voices of a key, a line each (ADR-059) ---------------- */

// A line: the voice's number in its colour (grey: muted), its five values (Pit semitones, Det cents, LP octaves, Lvl %, Pan), and between L
// and R a dot where it is, the bigger the louder. The joystick goes from cell to cell (left / right wrap in the line: they never edit), a
// push latches a cell (the joystick then changes it, up / down by four), encoder B changes the focused one. R1..R3: the line's Pit, Det and
// Lvl, as on the map; on LP or Pan, R3 is that one's. A voice the key does not play: its place, a push adds the next one. The LP column is
// grey while the lowpass is off. The node on show follows the cursor (scr_node_follow): Back leaves the map on that voice.
static int vox_knob(const synth_ui_t *ui, int j) {                                 // the knob of column j on the cursor's line, 0..2, -1 none
    const int at = (ui->row - 1 - W_C0) % STV_COUNT, third = at == STV_LP || at == STV_PAN ? at : STV_LVL;
    return j == STV_PIT ? 0 : j == STV_DET ? 1 : j == third ? 2 : -1;
}
static int vox_r_target(const synth_ui_t *ui, int k, macro_t *t) {
    const int v = vox_line(ui);
    if (v < 0) return -1;                                                          // (the title: the box's, as on the map)
    if (ui->row - 1 >= W_ADD) return 0;
    for (int j = 0; j < STV_COUNT; j++) if (vox_knob(ui, j) == k) *t = (macro_t){MACRO_GLOBAL, 0, (uint16_t)str_voice_param(v, (str_vox_t)j)};
    return 1;
}
void scr_node_follow(synth_ui_t *ui, const rack_t *rack) {
    const int node = ui->map_at - 1;
    if (!ui->in_rack || !synth_type_is_strings(rack->cfg.type) || rack->fx || node < NAV_OP0 || node >= NAV_OP0 + STR_VOX || vox_line(ui) < 0) return;
    ui->map_at = (uint8_t)(NAV_OP0 + vox_line(ui) + 1);
}

static bool vox_played(const ui_ctx_t *c) { return c->arg / STV_COUNT < str_voices(&c->params->str); }
static bool vox_is_free(const ui_ctx_t *c) { return c->arg >= str_voices(&c->params->str); }

static void vox_line_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)focused; (void)latched;
    if (vox_is_free(c)) return;
    const int k = c->arg, asc = u8g2_GetAscent(g), x0 = r.x + 18, w = r.x + r.w - 5 - x0, y = r.y + r.h - 5;
    const ui_colour_t fam = scr_str_family(c->params, NAV_OP0 + k);
    const str_params_t *s = &c->params->str;
    char t[4];
    snprintf(t, sizeof t, "%d", k + 1);
    if (ui_colour(g)) {
        ui_fill(g, r.x, r.y, r.w, r.h, UC_TILE);
        ui_fill(g, r.x, r.y, 13, r.h, fam);
    } else { u8g2_DrawFrame(g, r.x, r.y, r.w, r.h); u8g2_DrawVLine(g, r.x + 13, r.y, r.h); }
    uw_text(g, r.x + 4, r.y + (r.h + asc) / 2, t, ui_colour(g) ? UC_BG : UC_TEXT);
    ui_ink(g, UC_DIM);
    u8g2_DrawHLine(g, x0, y, w);
    u8g2_DrawVLine(g, x0 + w / 2, y - 2, 5);
    const int h = 1 + (int)(s->cp_lvl[k] / 45.0f), x = x0 + (int)((s->cp_pan[k] + 100.0f) / 200.0f * (float)(w - 1) + 0.5f);
    ui_ink(g, fam);
    u8g2_DrawBox(g, x - h, y - h, 2 * h + 1, 2 * h + 1);
    if (!ui_colour(g) && s->mute >> k & 1) { u8g2_SetDrawColor(g, 0); u8g2_DrawBox(g, x - h + 1, y - h + 1, 2 * h - 1, 2 * h - 1); u8g2_SetDrawColor(g, 1); }   // (muted: hollow)
    ui_ink(g, UC_TEXT);
}

static void vox_text(const str_params_t *s, int k, int j, char *t, int n) {
    switch (j) {
        case STV_PIT: if (k == 0 && s->cp_pit[0] == 0) snprintf(t, (size_t)n, "key"); else snprintf(t, (size_t)n, s->cp_pit[k] ? "%+.0f" : "%.0f", (double)s->cp_pit[k]); break;
        case STV_DET: snprintf(t, (size_t)n, s->cp_det[k] ? "%+.0f" : "%.0f", (double)s->cp_det[k]); break;
        case STV_LP: {                                                              // octaves in quarters: as few decimals as it needs
            const float v = s->cp_lp[k];
            snprintf(t, (size_t)n, v == 0 ? "%.0f" : v == floorf(v) ? "%+.0f" : v * 2 == floorf(v * 2) ? "%+.1f" : "%+.2f", (double)v);
        } break;
        case STV_LVL: snprintf(t, (size_t)n, "%.0f", (double)s->cp_lvl[k]); break;
        default: snprintf(t, (size_t)n, s->cp_pan[k] == 0 ? "C" : "%c%.0f", s->cp_pan[k] < 0 ? 'L' : 'R', (double)fabsf(s->cp_pan[k])); break;
    }
}

// A cell: its name (on the cursor's line in its knob's colour), its value, under a value with a knob its bar (a tick: the knob, not caught yet).
static void vox_cell_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    static const char *const name[STV_COUNT] = {"Pit", "Det", "LP", "Lvl", "Pan"};
    static const ui_colour_t col[3] = {UC_R1, UC_R2, UC_R3};
    const str_params_t *s = &c->params->str;
    const int k = c->arg / STV_COUNT, j = c->arg % STV_COUNT, kn = vox_line(c->ui) == k ? vox_knob(c->ui, j) : -1;
    const bool idle = s->mute >> k & 1 || (j == STV_LP && !s->lp_on);
    char t[12];
    vox_text(s, k, j, t, sizeof t);
    if (latched && ui_colour(g)) ui_fill(g, r.x, r.y, r.w, r.h, UC_HILITE);
    u8g2_SetFont(g, u8g2_font_4x6_tr);
    uw_text(g, r.x + 2, r.y + 2 + u8g2_GetAscent(g), name[j], kn >= 0 ? col[kn] : UC_DIM);
    u8g2_SetFont(g, st->font);
    if (u8g2_GetStrWidth(g, t) > r.w - 3) u8g2_SetFont(g, u8g2_font_4x6_tr);        // ("+1.25", "L100")
    uw_text(g, r.x + 2, r.y + r.h - 4, t, idle ? UC_DIM : latched && kn >= 0 ? col[kn] : UC_TEXT);
    u8g2_SetFont(g, st->font);
    if (kn >= 0) {
        float knob = -1;
        if (c->ui->focus_id != own_key(node_of(c)) || synth_ui_r_knob_caught(c->ui, c->rack, kn, &knob)) knob = -1;
        const int bw = r.w - 4, y = r.y + r.h - 3, w = (int)(param_norm(c->params, str_voice_param(k, (str_vox_t)j)) * (float)bw + 0.5f);
        if (ui_colour(g)) {
            ui_fill(g, r.x + 2, y, bw, 1, knob >= 0 ? UC_PANEL : ui_dim(col[kn]));
            ui_fill(g, r.x + 2, y, w > 0 ? w : 1, 1, knob >= 0 ? ui_dim(col[kn]) : col[kn]);
            if (knob >= 0) ui_fill(g, r.x + 2 + (int)((knob > 1 ? 1 : knob) * (float)(bw - 1) + 0.5f), y - 1, 1, 3, UC_TEXT);
        } else if (w > 0) u8g2_DrawHLine(g, r.x + 2, y, w);
    }
    if (!focused) return;
    ui_ink(g, latched && kn >= 0 ? col[kn] : UC_CURSOR);
    u8g2_DrawFrame(g, r.x, r.y, r.w, r.h);
    if (latched && !ui_colour(g)) { u8g2_SetDrawColor(g, 2); u8g2_DrawBox(g, r.x + 1, r.y + 1, r.w - 2, r.h - 2); u8g2_SetDrawColor(g, 1); }
    ui_ink(g, UC_TEXT);
}
static bool vox_adjust(const ui_ctx_t *c, int dir) {
    if (dir == 0) { c->ui->latched = !c->ui->latched; return false; }
    return param_adjust(c->params, str_voice_param(c->arg / STV_COUNT, (str_vox_t)(c->arg % STV_COUNT)), dir) != 0;
}

static void vox_free_draw(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched) {
    (void)st; (void)latched;
    char t[12];
    snprintf(t, sizeof t, "+ voice %d", c->arg + 1);
    uw_node_free(g, gui_inset(r, 2), t, focused);
}
// The push: the next voice joins, the cursor on it.
static bool vox_add(const ui_ctx_t *c, int dir) {
    if (dir) return false;
    const int k = str_voices(&c->params->str);
    c->params->str.voices = (float)(k + 1);
    c->ui->row = vox_el(k) + 1;
    return true;
}
static void vox_add_push(const ui_ctx_t *c) { if (vox_add(c, 0)) c->ui->rack_dirty = true; }   // (encoder B's push)

// The joystick: left / right in a line wrap around it (at its ends they would edit, as on a row with no neighbour); the rest the grid's.
static int vox_move(const ui_ctx_t *c, int cur, char dir) {
    if (cur >= W_C0 && cur < W_ADD && (dir == 'l' || dir == 'r')) {
        const int i = cur - W_C0;
        return W_C0 + i - i % STV_COUNT + (i % STV_COUNT + (dir == 'r' ? 1 : STV_COUNT - 1)) % STV_COUNT;
    }
    return screen_grid_move(&scr_voices_screen, c, cur, dir);
}

static void vox_layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    const int top = head_h(c) ? GUI_BAR_H + 2 : gui_row_h(g, st) + 5, gap = 2, h = (area.h - top - (STR_VOX - 1) * gap) / STR_VOX;
    rect[W_NONE] = gui_rect(0, 0, 0, 0);
    for (int k = 0; k < STR_VOX; k++) {
        const gui_rect_t r = gui_rect(area.x, area.y + top + k * (h + gap), area.w, h);
        rect[W_LINE + k] = rect[W_ADD + k] = r;
        for (int j = 0; j < STV_COUNT; j++) {
            const int x0 = 14 + (r.w - 14) * j / STV_COUNT, x1 = 14 + (r.w - 14) * (j + 1) / STV_COUNT;
            rect[vox_el(k) + j] = gui_rect(r.x + x0, r.y, x1 - x0, h - 8);
        }
    }
}

#define VLINE(k) [W_LINE + k] = {"", EL_VALUE, 0, 0, 1, NULL, NULL, NULL, vox_line_draw, NULL, NULL, k, EF_STATIC, {0}}
#define VCELL(k, j) [W_C0 + STV_COUNT * (k) + (j)] = {"", EL_VALUE, (uint8_t)(2 + (k)), j, 1, NULL, vox_adjust, NULL, vox_cell_draw, vox_played, NULL, \
                                                      STV_COUNT * (k) + (j), EF_PUSH | EF_HIDE_WHEN_DISABLED, {0}}
#define VCELLS(k) VCELL(k, 0), VCELL(k, 1), VCELL(k, 2), VCELL(k, 3), VCELL(k, 4)
#define VADD(k) [W_ADD + k] = {"", EL_DIRECT, (uint8_t)(2 + (k)), 0, STV_COUNT, NULL, vox_add, vox_add_push, vox_free_draw, vox_is_free, NULL, k, \
                               EF_PUSH | EF_HIDE_WHEN_DISABLED, {0}}
static const el_def_t vox_table[W_COUNT] = {
    NO_EL(W_NONE),
    [W_TITLE] = {"", EL_DIRECT, 1, 0, STV_COUNT, NULL, op_title_adjust, NULL, op_title_draw, NULL, NULL, 0, EF_HEAD, TITLE_BOX},
    VLINE(0), VLINE(1), VLINE(2), VLINE(3),
    VCELLS(0), VCELLS(1), VCELLS(2), VCELLS(3),
    VADD(0), VADD(1), VADD(2), VADD(3),
};
_Static_assert(STR_VOX == 4 && STV_COUNT == 5 && (int)W_TITLE == (int)E_TABS, "the table lists them; the title's element is the other pages'");
const screen_def_t scr_voices_screen = {vox_table, W_COUNT, true, true, vox_layout, node_back, NULL, NULL, vox_move, true};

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
    if (head_h(c)) head_name(g, c, r, 0, t, "<- source", UC_MOD);
    else uw_title(g, r, t, "<- source", UC_MOD);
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
    [K_TITLE] = {"", EL_VALUE, 0, 0, 1, NULL, NULL, NULL, pick_title_draw, NULL, NULL, 0, EF_STATIC | EF_HEAD, TITLE_BOX},
    [K_TO]    = {"", EL_VALUE, 1, 0, 1, to_value, to_adjust, NULL, to_draw, NULL, NULL, 0, 0, TO_BOX},
    [K_INFO]  = {"", EL_VALUE, 0, 0, 1, NULL, NULL, NULL, info_draw, NULL, NULL, 0, EF_STATIC, INFO_BOX},
    SRC(0, SRC_FIRST), SRC(1, ROW_NEXT), SRC(2, ROW_NEXT), SRC(3, ROW_NEXT), SRC4(4), SRC4(8), SRC4(12),
};

const screen_def_t scr_pick_screen = {pick_el, K_COUNT, true, true, NULL, pick_back, NULL, NULL, NULL, true};
