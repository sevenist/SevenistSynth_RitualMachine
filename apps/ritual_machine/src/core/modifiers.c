#include "core/modifiers.h"
#include "core/keymap.h"
#include "core/dx7.h"
#include "core/synth_config.h"
#include "core/curves.h"
#include "core/controls.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static mod_entry_t g_e[MODL_COUNT][CTL_COUNT];          // the layers as the board shows them: the page's shown (two pages: each its keys)
static unsigned    g_rev, g_edits;                      // every change of what is shown; the edits (the layout's file compares it)

/* ---------------- the controls ---------------- */

// Every control that is not a matrix key, in the order the tab lists them, with its short name (the file word is the name in lower
// case without spaces). The keys follow: "F1".."F8" for the function row, "A1".."D8" for the note rows from the top (as in the KEYS tab).
static const struct { control_id_t ctl; const char *name; } others[] = {
    {CTL_COL_KNOB_0, "K1"}, {CTL_COL_KNOB_1, "K2"}, {CTL_COL_KNOB_2, "K3"}, {CTL_COL_KNOB_3, "K4"},
    {CTL_VOLUME, "Vol"}, {CTL_ENC_A, "EncA"}, {CTL_ENC_A_SW, "EncA sw"}, {CTL_ENC_B, "EncB"}, {CTL_ENC_B_SW, "EncB sw"},
    {CTL_KNOB_R1, "R1"}, {CTL_KNOB_R2, "R2"}, {CTL_KNOB_R3, "R3"},
    {CTL_JOY_UP, "Joy U"}, {CTL_JOY_DOWN, "Joy D"}, {CTL_JOY_LEFT, "Joy L"}, {CTL_JOY_RIGHT, "Joy R"}, {CTL_JOY_SW, "Joy sw"},
    {CTL_PLAY, "Play"}, {CTL_BTN_1, "B1"}, {CTL_BTN_2, "B2"}, {CTL_BTN_3, "B3"},
};
#define N_OTHERS ((int)(sizeof others / sizeof others[0]))

static bool is_key(control_id_t c) { return c >= CTL_KEY_FIRST && c <= CTL_KEY_LAST; }

static bool present(control_id_t c) {
    if (is_key(c)) return controls_key_present((c - CTL_KEY_FIRST) / KEY_COLS, (c - CTL_KEY_FIRST) % KEY_COLS);
    return controls_present(c);
}

// All candidates, present or not (the file may name a control another board has: its entry is kept).
static int          cand_count(void) { return N_OTHERS + KEY_COUNT; }
static control_id_t cand_at(int i)   { return i < N_OTHERS ? others[i].ctl : (control_id_t)(CTL_KEY_FIRST + i - N_OTHERS); }

int modifiers_ctl_count(void) {
    int n = 0;
    for (int i = 0; i < cand_count(); i++) if (present(cand_at(i))) n++;
    return n;
}

control_id_t modifiers_ctl_at(int i) {
    for (int k = 0; k < cand_count(); k++) if (present(cand_at(k)) && i-- == 0) return cand_at(k);
    return CTL_NONE;
}

int modifiers_ctl_index(control_id_t c) {
    int n = 0;
    for (int k = 0; k < cand_count(); k++) {
        if (!present(cand_at(k))) continue;
        if (cand_at(k) == c) return n;
        n++;
    }
    return -1;
}

bool modifiers_ctl_is_knob(control_id_t c) {
    return c == CTL_VOLUME || c == CTL_ENC_A || c == CTL_ENC_B || (c >= CTL_COL_KNOB_0 && c <= CTL_COL_KNOB_3) || (c >= CTL_KNOB_R1 && c <= CTL_KNOB_R3);
}

void modifiers_ctl_name(control_id_t c, char *out, int n) {
    if (is_key(c)) {
        const int k = c - CTL_KEY_FIRST, r = k / KEY_COLS, col = k % KEY_COLS;
        if (r == 0) snprintf(out, (size_t)n, "F%d", col + 1);
        else        snprintf(out, (size_t)n, "%c%d", 'A' + r - 1, col + 1);
        return;
    }
    for (int i = 0; i < N_OTHERS; i++) if (others[i].ctl == c) { snprintf(out, (size_t)n, "%s", others[i].name); return; }
    snprintf(out, (size_t)n, "?");
}

static void ctl_token(control_id_t c, char *out, int n) {
    char name[16];
    modifiers_ctl_name(c, name, sizeof name);
    int j = 0;
    for (const char *s = name; *s && j < n - 1; s++) if (*s != ' ') out[j++] = (char)tolower((unsigned char)*s);
    out[j] = 0;
}

/* ---------------- the functions ---------------- */

// Knobs and encoders: steps. On an absolute knob a step is INPUT_VALUE_MAX / 32 of travel (the app turns positions into steps).
static const struct { uint8_t act; int8_t arg; const char *name; const char *tok; } knob_fns[] = {
    {ACT_ROW_MOVE,      1, "Rows",     "rows"},
    {ACT_PAGE_MOVE,     1, "Pages",    "pages"},
    {ACT_VALUE_ADJUST,  1, "Value",    "value"},
    {ACT_VALUE_ADJUST,  4, "Value x4", "value4"},
    {ACT_VALUE_FINE,    1, "Val fine", "valuefine"},          // 1/5 steps (core/fine_step.h)
    {ACT_OCTAVE,        1, "Octave",   "octave"},
    {ACT_VOLUME_STEP,   1, "Volume",   "volume"},
    {ACT_TEMPO,         1, "Tempo",    "tempo"},                // the machine clock's BPM, 1 per step
    // plays macro 1..16 (what it drives: learned with "Learn M1..16")
    {ACT_MACRO,         0, "Macro 1",  "macro1"},
    {ACT_MACRO,         1, "Macro 2",  "macro2"},
    {ACT_MACRO,         2, "Macro 3",  "macro3"},
    {ACT_MACRO,         3, "Macro 4",  "macro4"},
    {ACT_MACRO,         4, "Macro 5",  "macro5"},
    {ACT_MACRO,         5, "Macro 6",  "macro6"},
    {ACT_MACRO,         6, "Macro 7",  "macro7"},
    {ACT_MACRO,         7, "Macro 8",  "macro8"},
    {ACT_MACRO,         8, "Macro 9",  "macro9"},
    {ACT_MACRO,         9, "Macro 10", "macro10"},
    {ACT_MACRO,        10, "Macro 11", "macro11"},
    {ACT_MACRO,        11, "Macro 12", "macro12"},
    {ACT_MACRO,        12, "Macro 13", "macro13"},
    {ACT_MACRO,        13, "Macro 14", "macro14"},
    {ACT_MACRO,        14, "Macro 15", "macro15"},
    {ACT_MACRO,        15, "Macro 16", "macro16"},
    // adds the parameter under the cursor to macro 1..16
    {ACT_MACRO_LEARN,   0, "Learn M1",  "learnm1"},
    {ACT_MACRO_LEARN,   1, "Learn M2",  "learnm2"},
    {ACT_MACRO_LEARN,   2, "Learn M3",  "learnm3"},
    {ACT_MACRO_LEARN,   3, "Learn M4",  "learnm4"},
    {ACT_MACRO_LEARN,   4, "Learn M5",  "learnm5"},
    {ACT_MACRO_LEARN,   5, "Learn M6",  "learnm6"},
    {ACT_MACRO_LEARN,   6, "Learn M7",  "learnm7"},
    {ACT_MACRO_LEARN,   7, "Learn M8",  "learnm8"},
    {ACT_MACRO_LEARN,   8, "Learn M9",  "learnm9"},
    {ACT_MACRO_LEARN,   9, "Learn M10", "learnm10"},
    {ACT_MACRO_LEARN,  10, "Learn M11", "learnm11"},
    {ACT_MACRO_LEARN,  11, "Learn M12", "learnm12"},
    {ACT_MACRO_LEARN,  12, "Learn M13", "learnm13"},
    {ACT_MACRO_LEARN,  13, "Learn M14", "learnm14"},
    {ACT_MACRO_LEARN,  14, "Learn M15", "learnm15"},
    {ACT_MACRO_LEARN,  15, "Learn M16", "learnm16"},
    {ACT_ZOOM,          1, "Zoom",     "zoom"},                 // the RACK map's zoom, a step per detent (right: in)
};
#define N_KNOB_FNS ((int)(sizeof knob_fns / sizeof knob_fns[0]))

// The key functions a layer entry may take: all but the modifiers themselves (a modifier inside a layer would never be released).
static bool key_fn_ok(key_fn_t f) { return f.act != ACT_SHIFT && f.act != ACT_MOD; }

// Knobs can also drive these GENERAL settings straight from the list (the ones that change live; any other parameter needs learn).
static const uint8_t knob_cfgs[] = {CFGP_VOLUME, CFGP_SPEAKER, CFGP_OUTPUT, CFGP_GLIDE, CFGP_LEGATO, CFGP_PATCH, CFGP_KNOB_MODE, CFGP_LEDS};
#define N_KNOB_CFGS ((int)(sizeof knob_cfgs / sizeof knob_cfgs[0]))

int modifiers_fn_count(control_id_t c) {
    if (modifiers_ctl_is_knob(c)) return 2 + N_KNOB_CFGS + N_KNOB_FNS;
    int n = 1;                                                   // Default, then the key functions (None is the first of them)
    for (int i = 0; i < keymap_fn_count(); i++) if (key_fn_ok(keymap_fn_at(i))) n++;
    return n;
}

mod_entry_t modifiers_fn_at(control_id_t c, int i) {
    mod_entry_t e = {ME_DEFAULT, ACT_NONE, 0, {MACRO_NONE, 0, 0}};
    if (i <= 0) return e;
    e.kind = ME_ACTION;
    if (modifiers_ctl_is_knob(c)) {                              // i == 1: None, then the settings, then the steps
        const int k = i - 2;
        if (k >= 0 && k < N_KNOB_CFGS) return (mod_entry_t){ME_PARAM, ACT_NONE, 0, {MACRO_CFG, 0, knob_cfgs[k]}};
        if (k >= N_KNOB_CFGS && k - N_KNOB_CFGS < N_KNOB_FNS) { e.act = knob_fns[k - N_KNOB_CFGS].act; e.arg = knob_fns[k - N_KNOB_CFGS].arg; }
        return e;
    }
    for (int k = 0; k < keymap_fn_count(); k++) {
        const key_fn_t f = keymap_fn_at(k);
        if (key_fn_ok(f) && --i == 0) { e.act = f.act; e.arg = f.arg; return e; }
    }
    return e;
}

int modifiers_fn_index(control_id_t c, mod_entry_t e) {
    for (int i = 0; i < modifiers_fn_count(c); i++) {
        const mod_entry_t f = modifiers_fn_at(c, i);
        if (f.kind != e.kind) continue;
        if (e.kind == ME_DEFAULT) return i;
        if (e.kind == ME_ACTION && f.act == e.act && f.arg == e.arg) return i;
        if (e.kind == ME_PARAM && f.m.kind == e.m.kind && f.m.prm == e.m.prm) return i;
    }
    return e.kind == ME_PARAM ? -1 : 0;                           // a learned parameter that is not in the list
}

void modifiers_entry_name(mod_entry_t e, const rack_t *rack, char *out, int n) {
    if (e.kind == ME_DEFAULT) { snprintf(out, (size_t)n, "Default"); return; }
    if (e.kind == ME_PARAM) {
        char name[24];
        if (!synth_ui_target_describe(NULL, NULL, rack, &e.m, name, sizeof name, NULL, 0)) snprintf(name, sizeof name, "(gone)");
        snprintf(out, (size_t)n, "%s", name);
        return;
    }
    for (int i = 0; i < N_KNOB_FNS; i++) if (knob_fns[i].act == e.act && knob_fns[i].arg == e.arg) { snprintf(out, (size_t)n, "%s", knob_fns[i].name); return; }
    keymap_fn_name((key_fn_t){e.act, e.arg}, out, n);
}

/* ---------------- state ---------------- */

static void clear_all(void) {
    for (int l = 0; l < MODL_COUNT; l++)
        for (int c = 0; c < CTL_COUNT; c++) g_e[l][c] = (mod_entry_t){ME_DEFAULT, ACT_NONE, 0, {MACRO_NONE, 0, 0}};
}

static mod_entry_t g_def[MODL_COUNT][CTL_COUNT];        // the defaults: the file only lists what differs from them

static mod_entry_t act(uint8_t a, int8_t arg) { return (mod_entry_t){ME_ACTION, a, arg, {MACRO_NONE, 0, 0}}; }

// The Shift layer starts with what Shift always did (it used to be fixed in bindings.c); the Mod and Shift + Mod layers start empty. In every layer
// the column knobs start on that layer's macros: Shift 5..8, Mod 9..12, Shift + Mod 13..16 (no modifier: 1..4, bindings.c).
static void set_defaults(void) {
    clear_all();
    for (int l = 0; l < MODL_COUNT; l++)                              // the column knobs: the layer's 4 macros (2026-11-27)
        for (int k = 0; k < SYNTH_UI_COL_KNOBS; k++) g_e[l][CTL_COL_KNOB_0 + k] = act(ACT_MACRO, (int8_t)(SYNTH_UI_MACRO_LAYER(l) + k));
    g_e[MODL_SHIFT][CTL_ENC_A]      = act(ACT_PAGE_MOVE, 1);
    g_e[MODL_SHIFT][CTL_ENC_B]      = act(ACT_VALUE_ADJUST, 4);
    g_e[MODL_SHIFT][CTL_KNOB_R1]    = act(ACT_MACRO_LEARN, 0);
    g_e[MODL_SHIFT][CTL_KNOB_R2]    = act(ACT_MACRO_LEARN, 1);
    g_e[MODL_SHIFT][CTL_KNOB_R3]    = act(ACT_MACRO_LEARN, 2);
    g_e[MODL_SHIFT][CTL_JOY_UP]     = act(ACT_OCTAVE, 1);
    g_e[MODL_SHIFT][CTL_JOY_DOWN]   = act(ACT_OCTAVE, -1);
    g_e[MODL_SHIFT][CTL_JOY_LEFT]   = act(ACT_VALUE_FINE, -1);       // fine steps of the value (user, 2026-10-07; was Pages: row 0 still changes the page)
    g_e[MODL_SHIFT][CTL_JOY_RIGHT]  = act(ACT_VALUE_FINE, 1);
    g_e[MODL_SHIFT][CTL_JOY_SW]     = act(ACT_JOY_MODE, 0);           // Shift + push: joystick XY mode (user, 2026-10-07)
}

static bool same(const mod_entry_t *a, const mod_entry_t *b);
static const mod_entry_t k_default = {ME_DEFAULT, ACT_NONE, 0, {MACRO_NONE, 0, 0}, 0, 0, 0};

// The layers of the layout's 4 pages: what differs from the defaults, in no order. A page's own controls: its keys are columns 0..3.
typedef struct { uint8_t page, lc; mod_entry_t e; } mod_diff_t;        // lc = layer * CTL_COUNT + control
_Static_assert(MODL_COUNT * CTL_COUNT <= 256, "lc fits a byte");
static mod_diff_t g_d[MODS_DIFFS];
static int        g_nd;
static int        g_a, g_b = -1;                        // the pages shown: the left one, the right one (-1: one is shown)

static int diff_of(int page, int layer, control_id_t c) {
    const int lc = layer * CTL_COUNT + c;
    for (int i = 0; i < g_nd; i++) if (g_d[i].page == page && g_d[i].lc == lc) return i;
    return -1;
}
static bool put(int page, int layer, control_id_t c, mod_entry_t e) {   // false: no room
    const int i = diff_of(page, layer, c);
    if (same(&e, &g_def[layer][c])) { if (i >= 0) g_d[i] = g_d[--g_nd]; return true; }
    if (i < 0 && g_nd >= MODS_DIFFS) return false;
    g_d[i < 0 ? g_nd++ : i] = (mod_diff_t){(uint8_t)page, (uint8_t)(layer * CTL_COUNT + c), e};
    return true;
}
// The page and its own control behind a control of the board; false: a key of a column this board does not show.
static bool own_control(control_id_t c, int *page, control_id_t *own) {
    int half;
    *own = keymap_page_ctl(c, &half);
    *page = half == 1 ? g_b : half == 0 ? g_a : -1;
    return *page >= 0;
}
static void show(void) {
    for (int l = 0; l < MODL_COUNT; l++)
        for (int c = 0; c < CTL_COUNT; c++) {
            int page;
            control_id_t own;
            if (!own_control((control_id_t)c, &page, &own)) { g_e[l][c] = k_default; continue; }
            const int i = diff_of(page, l, own);
            g_e[l][c] = i >= 0 ? g_d[i].e : g_def[l][own];
        }
    g_rev++;
}

void modifiers_init(void) {
    set_defaults();
    memcpy(g_def, g_e, sizeof g_def);
    g_a = 0; g_b = -1;
    modifiers_clear();
}
void modifiers_clear(void) { g_nd = 0; g_edits++; show(); }
void modifiers_view(int a, int b) { g_a = a; g_b = b; show(); }
unsigned modifiers_edits(void) { return g_edits; }

void modifiers_reset(void) {
    if (!keymap_own()) return;
    for (int i = g_nd - 1; i >= 0; i--) if (g_d[i].page == g_a || g_d[i].page == g_b) g_d[i] = g_d[--g_nd];
    g_edits++;
    show();
}

mod_entry_t modifiers_get(int layer, control_id_t c) {
    if (layer < 0 || layer >= MODL_COUNT || c <= CTL_NONE || c >= CTL_COUNT) return (mod_entry_t){ME_DEFAULT, ACT_NONE, 0, {MACRO_NONE, 0, 0}};
    return g_e[layer][c];
}

bool modifiers_set(int layer, control_id_t c, mod_entry_t e) {
    int page;
    control_id_t own;
    if (layer < 0 || layer >= MODL_COUNT || c <= CTL_NONE || c >= CTL_COUNT || !own_control(c, &page, &own)) return false;
    if (same(&e, &g_e[layer][c])) return true;
    if (!keymap_own() || !put(page, layer, own, e)) return false;
    g_edits++;
    show();
    return true;
}

unsigned modifiers_rev(void) { return g_rev; }

const char *modifiers_layer_name(int layer) { return layer == MODL_BOTH ? "Sh+Mod" : layer == MODL_MOD ? "Mod" : "Shift"; }
const char *modifiers_layer_mark(int layer) { return layer == MODL_BOTH ? "SM" : layer == MODL_MOD ? "M" : "S"; }
static const char *layer_word(int layer) { return layer == MODL_BOTH ? "shiftmod" : layer == MODL_MOD ? "mod" : "shift"; }

/* ---------------- a layout's file ---------------- (every entry not listed keeps its default, modifiers_init)
 *   shift enca act default        Default (written when the default entry is something else)
 *   shift k1 param cfg spk        a Param: cfg <GENERAL setting>, mod <module id> <param index>, glob <param id>, seq <param id>
 *   mod a3 act page+              an Action: a key function word (keys.cfg's words), or a knob word (rows pages value value4 octave volume)
 *   shift joyu act none           None (the control does nothing with this modifier)
 *   shiftmod f2 act menu          the Shift + Mod layer                                                                                */

static void cfg_token(int id, char *out, int n) {
    snprintf(out, (size_t)n, "%s", synth_config_label((cfg_param_id_t)id));
    for (char *c = out; *c; c++) *c = (char)tolower((unsigned char)*c);
}

static bool same(const mod_entry_t *a, const mod_entry_t *b) {
    if (a->kind != b->kind) return false;
    if (a->kind == ME_ACTION) return a->act == b->act && a->arg == b->arg;
    if (a->kind == ME_PARAM) return a->m.kind == b->m.kind && a->m.id == b->m.id && a->m.prm == b->m.prm &&
                                    a->min == b->min && a->max_off == b->max_off && a->curve == b->curve;
    return true;
}

int mapping_to_text(const mapping_t *m, char *out, int n) {
    int k;
    switch (m->t.kind) {
        case MACRO_MODULE: k = snprintf(out, (size_t)n, "mod %d %d", m->t.id, m->t.prm); break;
        case MACRO_GLOBAL: k = snprintf(out, (size_t)n, "glob %d", m->t.prm); break;
        case MACRO_SEQ:    k = snprintf(out, (size_t)n, "seq %d", m->t.prm); break;
        case MACRO_FM:     k = snprintf(out, (size_t)n, "fm %d %d", m->t.id, m->t.prm); break;
        case MACRO_CFG: { char t[16]; cfg_token(m->t.prm, t, sizeof t); k = snprintf(out, (size_t)n, "cfg %s", t); break; }
        case MACRO_MACRO: if (mac_of(&m->t) < 0) { if (n > 0) out[0] = 0; return 0; }
                          k = snprintf(out, (size_t)n, "mac %d", m->t.prm + 1); break;
        default: if (n > 0) out[0] = 0; return 0;
    }
    if (k < n && (mapping_min(m) != 0 || mapping_max(m) != 100)) k += snprintf(out + k, (size_t)(n - k), " range %d %d", mapping_min(m), mapping_max(m));
    if (k < n && m->curve) { char c[16]; snprintf(c, sizeof c, "%s", curve_name(m->curve)); for (char *p = c; *p; p++) *p = (char)tolower((unsigned char)*p);
                             k += snprintf(out + k, (size_t)(n - k), " curve %s", c); }
    return k < n ? k : n - 1;
}

bool mapping_parse(const char *line, mapping_t *out) {
    char s[96], kind[8], tok[16];                   // this line only: the searches below must not run into the next lines of the file
    int a = 0, b = 0, n = 0;
    while (line[n] && line[n] != '\n' && line[n] != '\r' && n < (int)sizeof s - 1) { s[n] = line[n]; n++; }
    s[n] = 0;
    mapping_t m = ctl_map_plain(ctl_target(MACRO_NONE, 0, 0));
    if (sscanf(s, "%7s", kind) != 1) return false;
    if (!strcmp(kind, "mod") && sscanf(s, "%*s %d %d", &a, &b) == 2 && a > 0 && a < 256 && b >= 0 && b < 256) m.t = (macro_t){MACRO_MODULE, (uint8_t)a, (uint8_t)b};
    else if (!strcmp(kind, "glob") && sscanf(s, "%*s %d", &a) == 1 && a >= 0 && a < P_COUNT) m.t = (macro_t){MACRO_GLOBAL, 0, (uint8_t)a};
    else if (!strcmp(kind, "seq") && sscanf(s, "%*s %d", &a) == 1 && a >= 0 && a < SQP_COUNT) m.t = (macro_t){MACRO_SEQ, 0, (uint8_t)a};
    else if (!strcmp(kind, "fm") && sscanf(s, "%*s %d %d", &a, &b) == 2 && dx7_value_valid(a, b)) m.t = (macro_t){MACRO_FM, (uint8_t)a, (uint8_t)b};
    else if (!strcmp(kind, "cfg") && sscanf(s, "%*s %15s", tok) == 1) {
        for (int id = 0; id < CFGP_COUNT; id++) { char t[16]; cfg_token(id, t, sizeof t); if (!strcmp(t, tok)) m.t = (macro_t){MACRO_CFG, 0, (uint8_t)id}; }
        if (m.t.kind == MACRO_NONE) return false;
    } else if (!strcmp(kind, "mac") && sscanf(s, "%*s %d", &a) == 1 && a >= 1 && a <= SYNTH_UI_MACROS) m.t = mac_target(a - 1);
    else return false;
    const char *r = strstr(s, " range ");
    if (r && sscanf(r, " range %d %d", &a, &b) == 2 && a >= 0 && a <= 100 && b >= 0 && b <= 100) { mapping_set_min(&m, a); mapping_set_max(&m, b); }
    const char *c = strstr(s, " curve ");
    if (c && sscanf(c, " curve %15s", tok) == 1 && curve_by_name(tok) >= 0) m.curve = curve_by_name(tok);
    *out = m;
    return true;
}

int modifiers_page_to_text(int page, char *buf, int cap, int n) {
    for (int l = 0; l < MODL_COUNT; l++)
        for (int i = 0; i < cand_count() && n < cap; i++) {
            const control_id_t c = cand_at(i);
            const int d = diff_of(page, l, c);
            if (d < 0) continue;
            const mod_entry_t *e = &g_d[d].e;
            char ct[16], what[64];
            ctl_token(c, ct, sizeof ct);
            if (e->kind == ME_DEFAULT) {
                snprintf(what, sizeof what, "act default");
            } else if (e->kind == ME_PARAM) {
                const mapping_t mp = modifiers_mapping(e);
                char t[56];
                if (!mapping_to_text(&mp, t, sizeof t)) continue;
                snprintf(what, sizeof what, "param %s", t);
            } else {
                const char *tok = NULL;
                for (int k = 0; k < N_KNOB_FNS; k++) if (modifiers_ctl_is_knob(c) && knob_fns[k].act == e->act && knob_fns[k].arg == e->arg) tok = knob_fns[k].tok;
                char kt[16];
                if (!tok) { keymap_fn_token((key_fn_t){e->act, e->arg}, kt, sizeof kt); tok = kt; }
                snprintf(what, sizeof what, "act %s", tok);
            }
            n += snprintf(buf + n, (size_t)(cap - n), "%s %s %s\n", layer_word(l), ct, what);
        }
    return n < cap ? n : cap;
}

bool modifiers_page_line(int page, const char *line) {
    char w1[16], w2[16], w3[16];
    int at = 0;
    if (sscanf(line, "%15s %15s %15s %n", w1, w2, w3, &at) != 3 || at == 0) return false;
    int layer = -1;
    for (int l = 0; l < MODL_COUNT; l++) if (!strcmp(w1, layer_word(l))) layer = l;
    if (layer < 0) return false;
    control_id_t c = CTL_NONE;
    for (int i = 0; i < cand_count(); i++) {
        char t[16];
        ctl_token(cand_at(i), t, sizeof t);
        if (!strcmp(t, w2)) c = cand_at(i);
    }
    if (c == CTL_NONE || (is_key(c) && (c - CTL_KEY_FIRST) % KEY_COLS >= KEYMAP_PAGE_COLS)) return false;   // (a page has 4 columns)
    const char *rest = line + at;
    mod_entry_t e = {ME_ACTION, ACT_NONE, 0, {MACRO_NONE, 0, 0}};
    if (!strcmp(w3, "act")) {
        char tok[16];
        key_fn_t f;
        if (sscanf(rest, "%15s", tok) != 1) return false;
        bool ok = false;
        if (!strcmp(tok, "default")) { e.kind = ME_DEFAULT; ok = true; }
        for (int k = 0; k < N_KNOB_FNS; k++) if (modifiers_ctl_is_knob(c) && !strcmp(tok, knob_fns[k].tok)) { e.act = knob_fns[k].act; e.arg = knob_fns[k].arg; ok = true; }
        if (!ok && keymap_fn_parse(rest, &f) && key_fn_ok(f)) { e.act = f.act; e.arg = f.arg; ok = true; }
        if (!ok) return false;
    } else if (!strcmp(w3, "param")) {
        mapping_t mp;
        if (!modifiers_ctl_is_knob(c) || !mapping_parse(rest, &mp)) return false;
        e = (mod_entry_t){ME_PARAM, ACT_NONE, 0, mp.t, (uint8_t)mapping_min(&mp), (uint8_t)(100 - mapping_max(&mp)), (uint8_t)mp.curve};
    } else return false;
    if (!put(page, layer, c, e)) return false;
    g_edits++;                                                   // (shown once the layout is read: modifiers_view)
    return true;
}
