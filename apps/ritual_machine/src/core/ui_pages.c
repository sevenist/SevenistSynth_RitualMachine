// The page tables: what each module / global page shows, the page list generated from the rack, and the menu tabs.
// (Types and shared declarations: ui_internal.h.)
#include "core/ui_screen.h"
#include "core/modifiers.h"
#include "core/controls.h"
#include "core/nav_graph.h"
#include "core/audio.h"
#include <stdio.h>
#include <string.h>

/* ---- pages are generated from the rack: every module contributes its own pages, then the
 *      global pages follow (amp envelope, sequencer). ---- */

typedef struct { const char *fmt; graph_t graph; int count; int p[6]; bool needs_mod; } mpage_def_t;   // needs_mod: only while the module acts as a modulator

static const mpage_def_t oc_pages[] = {
    {"%d OSC",      GRAPH_WAVE,   4, {MP_OC_WAVE, MP_OC_PW, MP_OC_MORPH, MP_OC_LEVEL}},
    {"%d OSC TUNE", GRAPH_WAVE,   2, {MP_OC_COARSE, MP_OC_FINE}},
    {"%d OSC DEST", GRAPH_WAVE,   3, {PRM_TGT, PRM_TPRM, MP_OC_DEPTH}},   // Tgt "--" = a plain oscillator
};
static const mpage_def_t fl_pages[] = {
    {"%d FILTER",   GRAPH_FILTER, 4, {MP_FL_TYPE, MP_FL_CUT, MP_FL_RES, MP_FL_ENVAMT}},
    {"%d FILT ENV", GRAPH_ENV,    4, {MP_FL_A, MP_FL_D, MP_FL_S, MP_FL_R}},
    {"%d FILT CRV", GRAPH_ENV,    3, {MP_FL_ACV, MP_FL_DCV, MP_FL_RCV}},
};
static const mpage_def_t sa_pages[] = {{"%d SAT", GRAPH_SAT, 6, {MP_SA_MODE, MP_SA_DRIVE, MP_SA_OUT, MP_SA_MIX, MP_SA_BITS, MP_SA_RATE}}};
static const mpage_def_t lf_pages[] = {
    {"%d LFO",      GRAPH_WAVE, 3, {MP_LF_SHAPE, MP_LF_RATE, MP_LF_DEPTH}},
    {"%d LFO DEST", GRAPH_WAVE, 3, {PRM_TGT, PRM_TPRM, MP_LF_DEPTH}},
};
static const mpage_def_t en_pages[] = {
    {"%d ENV",      GRAPH_ENV, 5, {MP_EN_A, MP_EN_D, MP_EN_S, MP_EN_R, MP_EN_DEPTH}},
    {"%d ENV CRV",  GRAPH_ENV, 5, {MP_EN_ACV, MP_EN_DCV, MP_EN_RCV, MP_EN_HOLD, MP_EN_START}},
    {"%d ENV DEST", GRAPH_ENV, 3, {PRM_TGT, PRM_TPRM, MP_EN_DEPTH}},
};
// multi-stage envelope: page 1 edits the selected point (rows Pt / Time / Lvl / Crv, drawn by hand), page 2 the rest
static const mpage_def_t eg_pages[] = {
    {"%d EG",     GRAPH_EG,     4, {0}},
    {"%d EG REL", GRAPH_EG_REL, 5, {MP_EG_SUS, MP_EG_REL, MP_EG_RCV, MP_EG_ONE, MP_EG_DEPTH}},
    {"%d EG DEST", GRAPH_EG_REL, 3, {PRM_TGT, PRM_TPRM, MP_EG_DEPTH}},
};
// motion sequencer: its rows are drawn and edited by hand (the data is not in slot.v[]): Lane / Step / Val / On, and Lane / Tgt / Mode / Pol / Dpth
static const mpage_def_t rs_pages[] = {{"%d RES", GRAPH_COMB, 5, {MP_RS_TUNE, MP_RS_FB, MP_RS_DAMP, MP_RS_INT, MP_RS_MIX}}};
static const mpage_def_t sm_pages[] = {
    {"%d SMP",       GRAPH_SAMPLE, 4, {MP_SM_FILE, MP_SM_LEVEL, MP_SM_COARSE, MP_SM_FINE}},
    {"%d SMP LOOP",  GRAPH_SAMPLE, 4, {MP_SM_LOOP, MP_SM_REV, MP_SM_START, MP_SM_TRACK}},
    {"%d SMP SLICE", GRAPH_SAMPLE, 2, {MP_SM_SLICE, MP_SM_SMODE}},
};
// Sum and FX modules (ADR-040): one page each; Spectral's last three rows sit behind its cog (mod_hidden)
static const mpage_def_t tr_pages[] = {{"%d TREM",     GRAPH_FX, 4, {MP_TR_RATE, MP_TR_DEPTH, MP_TR_SHAPE, MP_TR_MODE}}};
static const mpage_def_t eq_pages[] = {{"%d EQ",       GRAPH_FX, 4, {MP_EQ_LOW, MP_EQ_MID, MP_EQ_MIDF, MP_EQ_HIGH}}};
static const mpage_def_t rg_pages[] = {{"%d RING",     GRAPH_FX, 3, {MP_RG_MODE, MP_RG_FREQ, MP_RG_MIX}}};
static const mpage_def_t ph_pages[] = {{"%d PHASER",   GRAPH_FX, 4, {MP_PH_RATE, MP_PH_DEPTH, MP_PH_FB, MP_PH_MIX}}};
static const mpage_def_t fg_pages[] = {{"%d FLANGER",  GRAPH_FX, 4, {MP_PH_RATE, MP_PH_DEPTH, MP_PH_FB, MP_PH_MIX}}};
static const mpage_def_t cp_pages[] = {{"%d COMP",     GRAPH_FX, 4, {MP_CP_THR, MP_CP_RATIO, MP_CP_REL, MP_CP_GAIN}}};
static const mpage_def_t dl_pages[] = {{"%d DELAY",    GRAPH_FX, 4, {MP_DL_TIME, MP_DL_FB, MP_DL_MIX, MP_DL_PONG}}};
static const mpage_def_t rv_pages[] = {{"%d REVERB",   GRAPH_FX, 4, {MP_RV_MIX, MP_RV_DEC, MP_RV_SIZE, MP_RV_DAMP}}};
static const mpage_def_t ch_pages[] = {{"%d CHORUS",   GRAPH_FX, 2, {MP_CH_MODE, MP_CH_MIX}}};
static const mpage_def_t sp_pages[] = {{"%d SPECTRAL", GRAPH_FX, 4, {MP_SP_MODE, MP_SP_SHIFT, MP_SP_AMT, MP_SP_MIX}}};
static const mpage_def_t cb_pages[] = {{"%d CAB",      GRAPH_FX, 4, {MP_CB_IR, MP_CB_LEN, MP_CB_MIX, MP_CB_LEVEL}}};
static const mpage_def_t es_pages[] = {{"%d ENSEMBLE", GRAPH_FX, 4, {MP_ES_RATE, MP_ES_DEPTH, MP_ES_SHIM, MP_ES_MIX}}};
static const mpage_def_t hd_pages[] = {{"%d HADAMARD", GRAPH_FX, 4, {MP_HD_MIX, MP_HD_DEC, MP_HD_SIZE, MP_HD_DAMP}}};
static const mpage_def_t vl_pages[] = {{"%d VEL", GRAPH_FX, 3, {PRM_TGT, PRM_TPRM, MP_VL_DEPTH}}};   // (the box shows its name)
// envelope follower: its response, then its target (what it listens to: the audio cables into it, made on the map)
static const mpage_def_t ef_pages[] = {
    {"%d FOLLOW",      GRAPH_FX, 4, {MP_EF_ATK, MP_EF_REL, MP_EF_GAIN, MP_EF_DEPTH}},
    {"%d FOLLOW DEST", GRAPH_FX, 3, {PRM_TGT, PRM_TPRM, MP_EF_DEPTH}},
};
static const mpage_def_t gn_pages[] = {{"%d GAIN", GRAPH_FX, 2, {MP_GN_LVL, MP_GN_GAIN}}};
static const mpage_def_t lm_pages[] = {{"%d LIMIT", GRAPH_FX, 3, {MP_LM_DRIVE, MP_LM_CEIL, MP_LM_REL}}};
static const mpage_def_t gl_pages[] = {{"%d GLITCH", GRAPH_FX, 4, {MP_GL_MODE, MP_GL_ACT, MP_GL_DIV, MP_GL_MIX}}};
// mixer (ADR-054): its four inputs' levels, then their pans (per voice the pans do nothing: a voice is panned as a whole)
static const mpage_def_t mx_pages[] = {
    {"%d MIXER", GRAPH_FX, 4, {MP_MX_L1, MP_MX_L2, MP_MX_L3, MP_MX_L4}},
    {"%d MIX PAN", GRAPH_FX, 4, {MP_MX_P1, MP_MX_P2, MP_MX_P3, MP_MX_P4}},
};
static const mpage_def_t ms_pages[] = {
    {"%d MOTION",  GRAPH_MS_STEPS, 4, {0}},
    {"%d MS LANE", GRAPH_MS_LANE,  5, {0}},
};

static const struct { const mpage_def_t *defs; int n; } mod_pages[MOD_TYPE_COUNT] = {
    [MOD_OSC]    = {oc_pages, 3},
    [MOD_FILTER] = {fl_pages, 3},
    [MOD_SAT]    = {sa_pages, 1},
    [MOD_LFO]    = {lf_pages, 2},
    [MOD_MSEQ]   = {ms_pages, 2},
    [MOD_ENV]    = {en_pages, 3},
    [MOD_EG]     = {eg_pages, 3},
    [MOD_COMB]   = {rs_pages, 1},
    [MOD_SAMPLER] = {sm_pages, 3},
    [MOD_TREM]    = {tr_pages, 1}, [MOD_EQ]     = {eq_pages, 1}, [MOD_RING]     = {rg_pages, 1},
    [MOD_PHASER]   = {ph_pages, 1}, [MOD_FLANGER] = {fg_pages, 1}, [MOD_COMP]   = {cp_pages, 1}, [MOD_DELAY]    = {dl_pages, 1},
    [MOD_REVERB]   = {rv_pages, 1}, [MOD_CHORUS]  = {ch_pages, 1}, [MOD_SPECTRAL] = {sp_pages, 1}, [MOD_CAB]    = {cb_pages, 1},
    [MOD_ENSEMBLE] = {es_pages, 1},
    [MOD_VEL]      = {vl_pages, 1},
    [MOD_HADAMARD] = {hd_pages, 1},
    [MOD_FOLLOW]   = {ef_pages, 2},
    [MOD_GAIN]     = {gn_pages, 1},
    [MOD_LIMIT]    = {lm_pages, 1},
    [MOD_GLITCH]   = {gl_pages, 1},
    [MOD_MIXER]    = {mx_pages, 2},
};

// The hidden settings of a module: rarely used rows, on the node page's last page, SET, then Reset (ADR-046 phase 5). Every module has
// that page but the two whose first page is hand-drawn (motion sequencer, EG).
static const struct { int n; int p[4]; } mod_hidden[MOD_TYPE_COUNT] = {
    [MOD_OSC] = {3, {MP_OC_QUAL, MP_OC_MUTE, MP_OC_HARM}},   // Harm: the MI models' third control
    [MOD_SPECTRAL] = {3, {MP_SP_HOLD, MP_SP_LO, MP_SP_HI}},   // ADR-040: Freeze's hold, the Gate band
    [MOD_HADAMARD] = {2, {MP_HD_DIFF, MP_HD_MOD}},            // the input diffusion, the two modulated lines
    [MOD_FILTER] = {2, {MP_FL_FMQ, MP_FL_CLIP}},              // its cost under audio-rate cutoff FM, what it does above full scale
    [MOD_REVERB] = {2, {MP_RV_QUAL, MP_RV_OUT}},              // its cost: the tank's rate, one side or both
    [MOD_GLITCH] = {1, {MP_GL_DEC}},                          // each repeat quieter
};

int module_hidden_count(int type) { return type >= 0 && type < MOD_TYPE_COUNT ? mod_hidden[type].n : 0; }

static bool type_has_cog(int type) { return type != MOD_MSEQ && type != MOD_EG; }

typedef struct { const char *title; graph_t graph; int count; int params[6]; } gpage_def_t;
enum { GP_AMP_ENV, GP_SEQ, GP_SEQ_CFG, GP_FM, GP_AMP_CRV, GP_STR_OSC, GP_STR_TONE, GP_STR_LP, GP_STR_FILTER, GP_SEQ_PAT, GP_STR_MULTI, GP_INPUT, GP_FM_OPS };   // (saved in jump slots: append only)
const int ui_def_fm_ops = GP_FM_OPS;
static const gpage_def_t global_pages[] = {
    [GP_AMP_ENV] = {"AMP ENV",   GRAPH_AMP_ENV, 4, {P_AMP_A, P_AMP_D, P_AMP_S, P_AMP_R}},
    [GP_SEQ]     = {"SEQUENCER", GRAPH_SEQ,     SEQ_ROWS, {0}},   // rows: Note, Len, Vel, Prob, Rtch, Tool, On, the cog, the type (handle_seq), then the type's own (get_page); the picture: seq_nav
    [GP_SEQ_CFG] = {"SEQ SETUP", GRAPH_SEQ_CFG, 5, {SQP_MODE, SQP_BPM, SQP_TRANSPOSE, SQP_SWING, SQP_RATE}},   // then the type's own (get_page)
    [GP_AMP_CRV] = {"AMP CURVE", GRAPH_AMP_ENV, 4, {P_AMP_HOLD, P_AMP_ACV, P_AMP_DCV, P_AMP_RCV}},
    [GP_FM]      = {"FM SYNTH",  GRAPH_FM,      6, {0}},       // FM mode: Patch, Algo, Vol, Bright, Time, Fb (fm_page_row)
    [GP_FM_OPS]  = {"OPERATORS", GRAPH_FM_OPS,  DX7_OPS, {0}}, // the six operators, a row each (scr_node.c draws them)
    [GP_STR_OSC]    = {"STRINGS",    GRAPH_STR_OSC,    4, {P_STR_WAVE, P_STR_OSC, P_STR_DETUNE, P_STR_MIX}},   // the Strings type (ADR-037)
    [GP_STR_TONE]   = {"STR TONE",   GRAPH_STR_OSC,    2, {P_STR_PW, P_STR_LEVEL}},
    [GP_STR_LP]     = {"VOICE LP",   GRAPH_STR_LP,     4, {P_STR_LP, P_STR_LPCUT, P_STR_LPENV, P_STR_LPKEY}},
    [GP_STR_FILTER] = {"STR FILTER", GRAPH_STR_FILTER, 3, {P_STR_FTYPE, P_STR_FCUT, P_STR_FRES}},
    [GP_SEQ_PAT]    = {"PATTERNS",   GRAPH_SEQ_PAT,    PAT_ROWS, {0}},   // rows: Pat, Chain, Len, Slot, Is (see handle_seq_pat)
    [GP_STR_MULTI]  = {"MULTI",      GRAPH_STR_MULTI,  0, {0}},   // no rows: its table is the page (scr_node.c, MULTI)
    [GP_INPUT]      = {"INPUT",      GRAPH_INPUT,      5, {P_IN_JACK, P_IN_GAIN, P_IN_CHAN, P_IN_LEVEL, P_IN_REC}},   // the Input type (ADR-053); the graph: its level
};

// The synth's own pages on the map's node pages (Strings' and the Input's voice; FM's: ui_node_page_list), and the main view's: the SEQ view.
static const uint8_t str_globals[]     = {GP_STR_OSC, GP_STR_MULTI, GP_STR_TONE, GP_STR_LP, GP_STR_FILTER, GP_AMP_ENV};
static const uint8_t in_globals[]      = {GP_INPUT};

static const uint8_t seq_globals[]     = {GP_SEQ, GP_SEQ_PAT, GP_SEQ_CFG};   // (SEQ SETUP last: behind the cog, out of the ring)

bool ui_page_off_ring(const synth_ui_t *ui, int idx) { return idx >= 0 && idx < ui->page_count && ui->pg_def[idx] == GP_SEQ_CFG; }

// The main view's pages: the SEQ view's (SEQUENCER, PATTERNS; SEQ SETUP behind the SEQUENCER page's cog). The sound is edited on the map's node pages (2026-11-27: the
// EDIT view and its pages are gone; the module and synth pages are the node pages', ui_node_page_list).
void synth_ui_rebuild_pages(synth_ui_t *ui, const rack_t *rack) {
    int n = 0;
    for (int d = 0; d < (int)sizeof seq_globals && n < SYNTH_UI_MAX_PAGES; d++) ui->pg_def[n++] = seq_globals[d];
    ui->page_count = n;
    if (ui->page >= n) ui->page = n - 1;
    if (ui->page < 0) ui->page = 0;
    synth_ui_jump_resolve(ui, rack);
    synth_ui_macros_prune(ui, rack);            // a macro's destination whose module was deleted is dropped
}

// The node whose pages hold the synth's page `def` (the voice's, an operator's), or -1; and where it is in a node's list (0: not there).
static int node_of_global(const rack_t *rack, int def) {
    if (def >= GP_FM_OP_BASE && def < GP_FM_ENV_BASE + DX7_OPS) {             // (the envelope's old page: the operator's)
        const int node = NAV_OP0 + (def - GP_FM_OP_BASE) % DX7_OPS;
        return synth_ui_node_has_page(rack, node) ? node : -1;
    }
    int defs[UI_NODE_PAGES];
    if (!synth_ui_node_has_page(rack, NAV_VOICE)) return -1;
    const int n = ui_node_page_list(rack, NAV_VOICE, defs);
    for (int i = 0; i < n; i++) if (defs[i] == def) return NAV_VOICE;
    return -1;
}
static int page_in_list(const rack_t *rack, int node, int def) {
    int defs[UI_NODE_PAGES];
    const int n = ui_node_page_list(rack, node, defs);
    for (int i = 0; i < n; i++) if (defs[i] == def) return i;
    return 0;
}

/* ---------------- jump slots: saved by identity, resolved once per page rebuild ---------------- */

void synth_ui_jump_save(synth_ui_t *ui, const rack_t *rack, int k) {
    jump_slot_t *j = &ui->jump[k];
    memset(j, 0, sizeof *j);
    j->valid = true;
    j->row = (uint8_t)(ui->row < 0 ? 0 : ui->row);
    const int node = ui->map_at - 1;
    if (ui->in_rack && tab_kind(rack, ui->menu_tab) == TAB_RACK && synth_ui_node_has_page(rack, node)) {   // a node's page: the page on show
        int defs[UI_NODE_PAGES];
        const int n = ui_node_page_list(rack, node, defs);
        j->def = (uint8_t)(ui->map_set ? UI_PAGE_SET : n > 0 ? defs[ui->map_mpage < n ? ui->map_mpage : 0] : 0);
        if (node < RACK_MAX) { j->mod_id = rack->slot[node].id; j->mod_type = rack->slot[node].type; }
        j->node = (int8_t)node;
        return;
    }
    j->node = -1;
    if (ui->in_rack) {
        j->in_rack = true;
        j->tab = (uint8_t)tab_kind(rack, ui->menu_tab);
        j->at = (int16_t)ui->menu_tab;
        return;
    }
    j->def = ui->pg_def[ui->page];
    j->at = (int16_t)ui->page;
}

// One pass over the pages per slot (at most SYNTH_UI_MAX_PAGES bytes), only when the pages were rebuilt; a key press then reads `at`.
void synth_ui_jump_resolve(synth_ui_t *ui, const rack_t *rack) {
    for (int k = 0; k < SYNTH_UI_JUMP_SLOTS; k++) {
        jump_slot_t *j = &ui->jump[k];
        if (!j->valid) continue;
        j->node = -1;
        if (j->in_rack) { j->at = (int16_t)tab_index_of(rack, (tab_t)j->tab); continue; }
        j->at = -1;
        if (j->mod_id) {                                              // a module's node page
            const int s = rack_find(rack, j->mod_id);
            if (s == RACK_NONE || rack->slot[s].type != j->mod_type) { j->valid = false; continue; }   // the module is gone: the slot is free again
            j->node = (int8_t)s;
            continue;
        }
        j->node = (int8_t)node_of_global(rack, j->def);               // the AMP's or the voice's page (not in this synth type: the slot waits)
        if (j->node >= 0) continue;
        for (int p = 0; p < ui->page_count; p++) if (ui->pg_def[p] == j->def) { j->at = (int16_t)p; break; }   // a SEQ view page
    }
}

bool synth_ui_jump_ready(const synth_ui_t *ui, const rack_t *rack, int k) {
    const jump_slot_t *j = &ui->jump[k];
    if (!j->valid) return false;
    if (j->in_rack) return tab_index_of(rack, (tab_t)j->tab) >= 0;             // the tab list follows the synth type at once, so it is looked up here
    if (j->node >= 0) return synth_ui_node_has_page(rack, j->node);
    return j->at >= 0 && j->at < ui->page_count;
}

static void global_page(int def, page_t *out) {
    out->slot = GLOBAL_PAGE; out->def = def;
    if (def >= GP_FM_OP_BASE) {                                              // an FM operator's page
        snprintf(out->title, sizeof out->title, "OP%d", def - GP_FM_OP_BASE + 1);
        out->graph = GRAPH_FM_OP;
        out->count = 6;
        for (int i = 0; i < 6; i++) out->params[i] = 0;
        return;
    }
    const gpage_def_t *g = &global_pages[def];
    snprintf(out->title, sizeof out->title, "%s", g->title);
    out->graph = g->graph; out->count = g->count;
    for (int i = 0; i < 6; i++) out->params[i] = g->params[i];
}

// The settings that belong to a type of sequencer (seq_mode_has: to which).
static const uint8_t seq_own[] = {SQP_STEPS, SQP_DIR, SQP_WAY, SQP_PIECE, SQP_ORDER, SQP_PULSE, SQP_HITS, SQP_ROT, SQP_BARS, SQP_LIFE};

void get_page(const synth_ui_t *ui, const rack_t *rack, int idx, page_t *out) {
    (void)rack;
    global_page(ui->pg_def[idx], out);
    if (!ui->pattern) return;
    if (out->graph == GRAPH_SEQ) out->count += seq_own_rows(ui->pattern->how.mode);
    if (out->graph != GRAPH_SEQ_CFG) return;
    for (int i = 0; i < (int)sizeof seq_own; i++)
        if (seq_mode_has(ui->pattern->how.mode, (seq_param_id_t)seq_own[i])) out->params[out->count++] = seq_own[i];
}

int seq_own_param(int mode, int i) {
    if (mode == SEQ_MODE_LIST || mode == SEQ_MODE_TREE) return -1;
    for (int k = 0; k < (int)sizeof seq_own; k++) if (seq_mode_has(mode, (seq_param_id_t)seq_own[k]) && i-- == 0) return seq_own[k];
    return -1;
}

int seq_own_rows(int mode) {
    int n = 0;
    while (seq_own_param(mode, n) >= 0) n++;
    return mode == SEQ_MODE_TREE ? SEQ_TREE_ROWS : n;
}

void ui_module_page(const rack_t *rack, int slot, int def, page_t *out) {
    const int type = rack->slot[slot].type;
    const bool set = def == UI_PAGE_SET;
    const mpage_def_t *m = &mod_pages[type].defs[set ? 0 : def];
    out->slot = slot; out->def = def;
    snprintf(out->title, sizeof out->title, m->fmt, rack->slot[slot].id);
    out->graph = m->graph; out->count = m->count;
    for (int i = 0; i < 6; i++) out->params[i] = m->p[i];
    if (set) {
        const int n = mod_hidden[type].n;
        out->count = n + 1;
        strncat(out->title, " SET", sizeof out->title - strlen(out->title) - 1);
        for (int i = 0; i < 6; i++) out->params[i] = i < n ? mod_hidden[type].p[i] : i == n ? PRM_RESET : 0;
    }
}

int ui_module_page_list(const rack_t *rack, int slot, int defs[UI_NODE_PAGES]) {
    const int t = rack->slot[slot].type;
    int n = 0;
    for (int d = 0; d < mod_pages[t].n && n < UI_NODE_PAGES - 1; d++) {
        if (mod_pages[t].defs[d].needs_mod && !rack_slot_is_mod(rack, slot)) continue;
        defs[n++] = d;
    }
    if (type_has_cog(t)) defs[n++] = UI_PAGE_SET;
    return n;
}

_Static_assert(sizeof str_globals <= UI_NODE_PAGES, "the voice's pages fit a node page's list");
int ui_node_page_list(const rack_t *rack, int node, int defs[UI_NODE_PAGES]) {
    if (node >= 0 && node < rack->count) return ui_module_page_list(rack, node, defs);
    int n = 0;
    if (node == NAV_VOICE && synth_type_is_strings(rack->cfg.type))                                            // Strings: its own, AMP ENV
        for (int d = 0; d < (int)sizeof str_globals; d++) defs[n++] = str_globals[d];
    else if (node == NAV_VOICE && synth_type_is_input(rack->cfg.type))                                              // Input: its one page
        for (int d = 0; d < (int)sizeof in_globals; d++) defs[n++] = in_globals[d];
    else if (node == NAV_VOICE && synth_type_is_fm(rack->cfg.type)) { defs[n++] = GP_FM; defs[n++] = GP_FM_OPS; }   // FM: FM SYNTH, OPERATORS
    else if (node >= NAV_OP0 && synth_ui_node_has_page(rack, node)) defs[n++] = GP_FM_OP_BASE + node - NAV_OP0;      // ... each operator's own
    return n;
}

void ui_node_page(const rack_t *rack, int node, int def, page_t *out) {
    if (node >= 0 && node < rack->count) ui_module_page(rack, node, def, out);
    else global_page(def, out);
}

void synth_ui_init(synth_ui_t *ui, const rack_t *rack) {
    ui->page = 0; ui->row = 0; ui->cursor = 0; ui->seq_voice = 0; ui->seq_row_back = SEQ_ROW_NOTE; ui->seq_tool = 0; ui->seq_scope = 0; ui->seq_msg[0] = 0; ui->seq_knob_key = 0; ui->seq_rec = false; ui->seq_erase = false; ui->seq_audio = false; ui->seq_follow = false; ui->seq_touch = 0; ui->seq_chain_cur = 0; ui->bank = NULL; ui->pattern = NULL;
    ui->rack_cur = 0; ui->rack_scroll = 0; ui->rack_type = MOD_FILTER; ui->mod_type = MOD_LFO;
    ui->rack_row = synth_type_is_rack(rack->cfg.type) ? 0 : ROW_M; ui->rack_menu = false;
    ui->map_at = 0; ui->map_page = 0; ui->map_mpage = 0; ui->map_mpage_id = 0; ui->map_set = false; ui->map_pick = false; ui->pick_param = 0; ui->map_menu = 0;
    for (int l = 0; l < RACK_ROWS; l++) ui->rack_col[l] = 0;
    ui->rack_dirty = false; ui->rebuild = false; ui->engine_req = 0; ui->seq_link = 0; ui->seq_link_req = false; ui->in_rack = false; ui->menu_tab = 0; ui->fm_op = 0; ui->fm_pt = 0; ui->fm_lat = 0; ui->fm_from_list = false;
    ui->view_sel = false; ui->view_last = VIEW_SEQ; ui->storage_req = false; ui->import_req = false; ui->import_new = ui->import_at = ui->import_n = 0; ui->reset_id = 0; ui->map_row = 0;
    for (int v = 0; v < VIEW_COUNT; v++) ui->view_at[v] = 0;
    ui->run_anim = GUI_ANIM_INVALID; ui->ms_lane = 0; ui->ms_step = 0; ui->smp_cur = 0; ui->smp_tgt = 0; ui->key_cur = KEY_COLS; ui->key_erase = false; ui->kb_octave = 0; ui->eg_pt = 0;
    ui->mods_layer = 0; ui->mods_ctl = CTL_COL_KNOB_0; ui->learn_req = false; ui->learn_wait = false; ui->batt_pct = -1; ui->layer_held = -1;
    ui->learn_macro = -1; ui->macro_cur = 0; ui->macro_dest = 0; ui->macro_link = 0; ui->curve_cur = 0; ui->curve_pt = 0; ui->led_role = 0;
    ui->preset_req = PRESET_REQ_NONE;
    ui->scope_at = 0; ui->scope_n = 0; ui->scope_ms = 0; ui->scope_live = false;
    memset(ui->joy, 0, sizeof ui->joy); memset(ui->joy_prev, 0, sizeof ui->joy_prev);
    ui->joy_fresh = -1; ui->joy_next = 0; ui->joy_xy = false; ui->joy_tab = 0;
    for (int a = 0; a < 2; a++) { ui->joy_rest[a] = -1.0f; ui->joy_centre[a] = 0.5f; ui->joy_wrote[a] = 0.0f; ui->joy_last[a] = JOY_POS_CENTRE; }
    for (int i = 0; i < SYNTH_UI_JUMP_SLOTS; i++) ui->jump[i].valid = false;
    memset(ui->macro, 0, sizeof ui->macro);     // the rebuild below prunes the macros: none yet (macros_default sets them after it)
    synth_ui_rebuild_pages(ui, rack);
    macros_default(ui, rack);
    for (int k = SYNTH_UI_SOUND_MACROS; k < SYNTH_UI_MACROS; k++) ui->macro[k].color = synth_ui_macro_default_color(k);
    for (int k = 0; k < SYNTH_UI_MACROS; k++) ui->macro[k].pos = -1.0f;   // not set since the start
    ui->in_rack = true;                         // home: the map (2026-11-27)
    ui->menu_tab = tab_index_of(rack, TAB_RACK);
}

void synth_ui_sound_loaded(synth_ui_t *ui, const rack_t *rack) {
    ui->page = 0; ui->cursor = 0; ui->seq_voice = 0; ui->seq_knob_key = 0; ui->rack_cur = 0; ui->rack_scroll = 0; ui->rack_menu = false; ui->map_at = 0; ui->map_menu = 0; ui->map_pick = false;
    ui->map_act = 0; ui->map_src = 0;
    ui->rack_row = synth_type_is_rack(rack->cfg.type) ? 0 : ROW_M;
    for (int l = 0; l < RACK_ROWS; l++) ui->rack_col[l] = 0;
    ui->fm_op = 0; ui->fm_pt = 0; ui->ms_lane = 0; ui->ms_step = 0; ui->eg_pt = 0; ui->smp_tgt = 0; ui->macro_cur = 0; ui->macro_dest = 0;
    ui->learn_wait = false; ui->learn_macro = -1;
    ui->joy_fresh = -1; ui->joy_xy = false;
    for (int a = 0; a < 2; a++) { ui->joy_rest[a] = -1.0f; ui->joy_last[a] = JOY_POS_CENTRE; }
    ui->rack_dirty = false; ui->rebuild = false;
    if (!ui->in_rack) { ui->row = 0; ui->latched = false; ui->view_sel = false; }
    else if (ui->menu_tab >= tab_count(rack)) { ui->menu_tab = 0; ui->row = 0; ui->latched = false; }
    synth_ui_rebuild_pages(ui, rack);
}

void synth_ui_sound_new(synth_ui_t *ui, const rack_t *rack) {
    memset(ui->joy, 0, sizeof ui->joy);
    memset(ui->joy_prev, 0, sizeof ui->joy_prev);
    memset(ui->jump, 0, sizeof ui->jump);                          // (the jump slots are the sound's: nowhere yet)
    ui->seq_link = 0;
    synth_ui_sound_loaded(ui, rack);
    macros_default(ui, rack);
}

bool synth_ui_shows_seq(const synth_ui_t *ui) { return !ui->in_rack && ui->pg_def[ui->page] == GP_SEQ; }

// (the motion sequencer's steps on its node page show the playhead too: drawn from the same ticks)
// The Input type's page is open (its graph is the input's level: redrawn while it shows).
bool synth_ui_shows_input_meter(const synth_ui_t *ui, const rack_t *rack) {
    if (!ui->in_rack || tab_kind(rack, ui->menu_tab) != TAB_RACK || ui->map_page != 0 || ui->map_at - 1 != NAV_VOICE) return false;
    if (!synth_type_is_input(rack->cfg.type) || rack->fx) return false;
    int defs[UI_NODE_PAGES];
    const int n = ui_node_page_list(rack, NAV_VOICE, defs);
    return !ui->map_set && ui->map_mpage < n && defs[ui->map_mpage] == GP_INPUT;
}

bool synth_ui_shows_playhead(const synth_ui_t *ui, const rack_t *rack) {
    if (synth_ui_shows_seq(ui)) return true;
    const int slot = ui->map_at - 1;
    if (!ui->in_rack || tab_kind(rack, ui->menu_tab) != TAB_RACK || ui->map_page != 0 || slot < 0 || slot >= rack->count) return false;
    int defs[UI_NODE_PAGES];
    const int n = ui_node_page_list(rack, slot, defs), d = !ui->map_set && ui->map_mpage < n ? defs[ui->map_mpage] : -1;
    return d >= 0 && d != UI_PAGE_SET && mod_pages[rack->slot[slot].type].defs[d].graph == GRAPH_MS_STEPS;
}

// The oscillator whose page (its picture) is on show: its slot, -1 for none.
static int scope_slot(const synth_ui_t *ui, const rack_t *rack) {
    const int slot = ui->map_at - 1;
    if (!ui->in_rack || tab_kind(rack, ui->menu_tab) != TAB_RACK || ui->map_page != 0 || ui->map_set || slot < 0 || slot >= rack->count) return -1;
    if (rack->slot[slot].type != MOD_OSC) return -1;
    int defs[UI_NODE_PAGES];
    const int n = ui_node_page_list(rack, slot, defs), d = ui->map_mpage < n ? defs[ui->map_mpage] : -1;
    return d >= 0 && d != UI_PAGE_SET && mod_pages[MOD_OSC].defs[d].graph == GRAPH_WAVE ? slot : -1;
}

bool synth_ui_scope_tick(synth_ui_t *ui, const rack_t *rack, bool shown, uint32_t now_ms) {
    const int slot = shown ? scope_slot(ui, rack) : -1, at = slot >= 0 ? rack->slot[slot].id + 1 : 0;
    if (at != ui->scope_at) {                                       // another oscillator, or none: tapped from now on (the page changed:
        ui->scope_at = at;                                          // that frame is drawn anyway, with the rendered picture)
        ui->scope_n = audio_osc_scope(at - 1, NULL, 0);
        ui->scope_live = false;
        return false;
    }
    if (!at || (ui->scope_live && now_ms - ui->scope_ms < SYNTH_UI_SCOPE_MS)) return false;
    const uint32_t n = audio_osc_scope(at - 1, NULL, 0);
    if (!ui->scope_live && n != ui->scope_n && n - ui->scope_n < 1024) return false;   // a note starts: once the 1024 samples read are its own
    const bool live = n != ui->scope_n, frame = live || ui->scope_live;   // a frame while it plays, one more when it stops
    ui->scope_n = n;
    ui->scope_live = live;
    if (frame) ui->scope_ms = now_ms;
    return frame;
}

/* ---------------- menu tabs, grouped by view ----------------
 * Every synth type, in view order (ADR-046 phase 3): RACK view: RACK (the rack as a map of nodes, scr_map.c; FM, Strings: row M only, ADR-041), SOUND (the synth's settings, then
 * the rack's sample (Modular) or the DX7 patch's algorithm (FM): ADR-044); PERFORM: MACROS, JOY; PRESETS; SETUP: KEYBOARD (the scale and the orientation),
 * KEYS, MODIFIERS, GLOBAL (the macros M13..M16), LEDS, CURVES, MACHINE (Out, Spk, Knob, Storage). */

#define TABS 12

static const tab_t tab_order[TABS] = {TAB_RACK, TAB_SOUND, TAB_MACROS, TAB_JOY, TAB_PRESET,
                                       TAB_KEYBOARD, TAB_KEYS, TAB_MODS, TAB_GMACROS, TAB_LEDS, TAB_CURVES, TAB_MACHINE};
static const struct { uint8_t first, n; } view_tabs[VIEW_COUNT] = {
    [VIEW_RACK] = {0, 2}, [VIEW_PERFORM] = {2, 2}, [VIEW_PRESETS] = {4, 1}, [VIEW_SETUP] = {5, 7},
};

int tab_count(const rack_t *r) { (void)r; return TABS; }

tab_t tab_kind(const rack_t *r, int idx) {
    (void)r;
    return tab_order[(idx % TABS + TABS) % TABS];
}

const char *tab_name(tab_t t) {
    static const char *const n[] = {"RACK", "GENERAL", "ALGORITHM", "OPERATOR", "ENVELOPE", "FX RACK", "SAMPLES", "KEYS", "MODIFIERS", "MACROS", "CURVES", "LEDS", "JOY", "PRESETS", "SOUND", "MACHINE", "MAP", "GLOBAL", "KEYBOARD"};
    return n[t];
}

/* ---------------- views (ADR-046 phase 3) ---------------- */

const char *synth_ui_view_name(view_t v) {
    static const char *const n[VIEW_COUNT] = {"Edit", "Seq", "Rack", "Perform", "Presets", "Setup"};
    return v >= 0 && v < VIEW_COUNT ? n[v] : "";
}

const char *synth_ui_view_abbr(view_t v) {
    static const char *const n[VIEW_COUNT] = {"ED", "SQ", "RK", "PF", "PR", "ST"};
    return v >= 0 && v < VIEW_COUNT ? n[v] : "";
}

view_t synth_ui_view(const synth_ui_t *ui, const rack_t *rack) {
    (void)rack;
    if (!ui->in_rack) return VIEW_SEQ;
    const int t = (ui->menu_tab % TABS + TABS) % TABS;
    for (int v = VIEW_RACK; v < VIEW_COUNT; v++) if (t >= view_tabs[v].first && t < view_tabs[v].first + view_tabs[v].n) return (view_t)v;
    return VIEW_RACK;
}

int synth_ui_view_pages(const synth_ui_t *ui, const rack_t *rack, view_t v, int *first) {
    (void)rack;
    *first = 0;
    switch (v) {
        case VIEW_EDIT: return 0;                                    // (the synth has no EDIT view: the Pads' grid is app_pads.c's)
        case VIEW_SEQ: {                                            // the ring: the pages before SEQ SETUP
            int n = 0;
            while (n < ui->page_count && !ui_page_off_ring(ui, n)) n++;
            return n;
        }
        default:
            if (v < 0 || v >= VIEW_COUNT) return 0;
            *first = view_tabs[v].first;
            return view_tabs[v].n;
    }
}

void ui_view_note(synth_ui_t *ui, const rack_t *rack) {
    const view_t v = synth_ui_view(ui, rack);
    int first;
    synth_ui_view_pages(ui, rack, v, &first);
    ui->view_at[v] = (int16_t)(ui->in_rack ? ui->menu_tab - first : ui_page_off_ring(ui, ui->page) ? 0 : ui->page - first);   // (SEQ SETUP: its cog's page)
    if (v != VIEW_RACK) ui->view_last = (uint8_t)v;
    if (ui->in_rack && tab_kind(rack, ui->menu_tab) == TAB_RACK && !ui->map_at) ui->map_row = (uint8_t)(ui->row < 0 ? 0 : ui->row);   // (the map's cursor)
}

bool synth_ui_at_home(const synth_ui_t *ui, const rack_t *rack) { return ui->in_rack && tab_kind(rack, ui->menu_tab) == TAB_RACK; }

// Coming to the RACK tab from another: the map's cursor as it was left (a node page: its first value row); 0: the screen's first row.
static void map_arrive(synth_ui_t *ui, const rack_t *rack, bool was) {
    if (!was && synth_ui_at_home(ui, rack)) ui->row = ui->map_at ? scr_node_first_row(ui, rack, ui->map_at - 1) : ui->map_row;
}

void synth_ui_go_home(synth_ui_t *ui, const rack_t *rack) {
    ui->sound_from_cog = false;
    ui_view_note(ui, rack);
    const bool was = synth_ui_at_home(ui, rack);
    ui->in_rack = true;
    ui->menu_tab = tab_index_of(rack, TAB_RACK);
    ui->latched = false; ui->view_sel = false; ui->seq_knob_key = 0;
    map_arrive(ui, rack, was);
    ui_view_note(ui, rack);
}

bool synth_ui_open_node(synth_ui_t *ui, const rack_t *rack, int node, int def) {
    if (!synth_ui_node_has_page(rack, node)) return false;
    ui_view_note(ui, rack);
    ui->in_rack = true;
    ui->menu_tab = tab_index_of(rack, TAB_RACK);
    ui->rack_menu = false; ui->map_act = 0; ui->map_pick = false; ui->map_src = 0;
    ui->map_at = (uint8_t)(node + 1);
    ui->map_page = 0;
    ui->map_mpage = (uint8_t)page_in_list(rack, node, def);       // (SET: scr_node.c turns it into map_set)
    ui->map_set = false; ui->fm_from_list = false;
    ui->map_mpage_id = node >= RACK_MAX ? synth_ui_own_key(node) : rack->slot[node].id;
    ui->row = scr_node_first_row(ui, rack, node);                 // its first value row (MULTI: Vox)
    if (node >= NAV_OP0 && def >= GP_FM_ENV_BASE) ui->row = NODE_ENV_ROW;   // (an old jump slot: the operator's envelope)
    ui->latched = false; ui->view_sel = false; ui->seq_knob_key = 0;
    ui_view_note(ui, rack);
    return true;
}

void ui_leave_menu(synth_ui_t *ui, const rack_t *rack) {
    if (!ui->in_rack) return;
    ui->in_rack = false;
    if (ui->rack_dirty) { ui->rebuild = true; ui->rack_dirty = false; synth_ui_rebuild_pages(ui, rack); }
}

bool synth_ui_view_go(synth_ui_t *ui, const rack_t *rack, view_t v) {
    if (v < 0 || v >= VIEW_COUNT) return false;
    if (v == VIEW_EDIT) { synth_ui_go_home(ui, rack); return true; }   // (home now: the map)
    ui->sound_from_cog = false;
    ui_view_note(ui, rack);
    const bool was = synth_ui_at_home(ui, rack);
    ui->latched = false; ui->view_sel = false; ui->seq_knob_key = 0;
    if (v == VIEW_SEQ) ui_leave_menu(ui, rack);
    int first;
    const int n = synth_ui_view_pages(ui, rack, v, &first);
    if (n <= 0) return false;
    const int at = ui->view_at[v] < 0 ? 0 : ui->view_at[v] >= n ? n - 1 : ui->view_at[v];
    if (v == VIEW_SEQ) ui->page = first + at;
    else { ui->in_rack = true; ui->menu_tab = first + at; }
    map_arrive(ui, rack, was);
    ui_view_note(ui, rack);
    return true;
}

void synth_ui_view_page_title(const synth_ui_t *ui, const rack_t *rack, view_t v, int i, char *out, int n) {
    int first;
    const int count = synth_ui_view_pages(ui, rack, v, &first);
    if (i < 0 || i >= count) { if (n > 0) out[0] = 0; return; }
    if (v == VIEW_SEQ) synth_ui_page_title(ui, rack, first + i, out, n);
    else snprintf(out, (size_t)n, "%s", tab_name(tab_kind(rack, first + i)));
}

bool synth_ui_view_page_go(synth_ui_t *ui, const rack_t *rack, view_t v, int i) {
    int first;
    const int count = synth_ui_view_pages(ui, rack, v, &first);
    if (i < 0 || i >= count) return false;
    if (v == VIEW_SEQ) return synth_ui_go_page(ui, rack, first + i);
    ui_view_note(ui, rack);
    const bool was = synth_ui_at_home(ui, rack);
    if (!ui->in_rack || ui->menu_tab != first + i) { ui->row = 1; ui->latched = false; }
    ui->in_rack = true; ui->menu_tab = first + i; ui->view_sel = false; ui->seq_knob_key = 0;
    map_arrive(ui, rack, was);
    ui_view_note(ui, rack);
    return true;
}

void synth_ui_view_step(synth_ui_t *ui, const rack_t *rack, int dir) {
    int first;
    const view_t v = synth_ui_view(ui, rack);
    const int n = synth_ui_view_pages(ui, rack, v, &first);
    if (n <= 0) return;
    if (!ui->in_rack && ui_page_off_ring(ui, ui->page)) return;   // (SEQ SETUP: Back goes back to its cog)
    if (v == VIEW_RACK) return;                                   // (the map and SOUND, its settings: the cog and Back only; the user, 2026-12-06)
    const bool was = synth_ui_at_home(ui, rack);
    if (ui->in_rack) ui->menu_tab = first + ((ui->menu_tab - first + dir) % n + n) % n;
    else ui->page = first + ((ui->page - first + dir) % n + n) % n;
    map_arrive(ui, rack, was);
    ui_view_note(ui, rack);
}

bool ui_on_fm_env(const synth_ui_t *ui) { return ui && ui->in_rack && ui->map_at > NAV_OP0 && ui->row == NODE_ENV_ROW; }

bool fm_page_row(const synth_ui_t *ui, const page_t *pg, int row, fm_row_t *out) {
    static const uint8_t all[6] = {0, DXG_ALGO, 0, DXG_BRIGHT, DXG_TIME, DXG_FB};          // (R1..R3 as on the map)
    static const uint8_t of_op[6] = {DXV_LEVEL, DXV_COARSE, DXV_FINE, DXV_VEL, DXV_KEY, DXV_FIXED};
    *out = (fm_row_t){DX7_GLOBAL_OP, 0, -1};
    if (row < 1 || row > pg->count) return false;
    switch (pg->graph) {
        case GRAPH_FM:
            if (row == 1) out->cfg = CFGP_PATCH;
            else if (row == 3) out->cfg = CFGP_VOLUME;
            else out->v = all[row - 1];
            return true;
        case GRAPH_FM_OP:
            out->op = pg->def - GP_FM_OP_BASE;
            out->v = row <= 2 && ui_on_fm_env(ui) ? (row == 1 ? DXV_EG_L1 : DXV_EG_T1) + (ui->fm_pt & 3) : of_op[row - 1];
            return true;
        case GRAPH_FM_OPS:
            out->op = row - 1;
            out->v = DXV_LEVEL;
            return true;
        default: return false;
    }
}

bool synth_ui_open_page(synth_ui_t *ui, const rack_t *rack, int slot, int def) {
    if (slot != GLOBAL_PAGE) return synth_ui_open_node(ui, rack, slot, def);   // a module's page: its node page
    const int node = node_of_global(rack, def);
    if (node >= 0) return synth_ui_open_node(ui, rack, node, def);            // the AMP's, the voice's
    ui_view_note(ui, rack);
    ui_leave_menu(ui, rack);                                      // leaving the menu: the same as closing it with MENU
    ui->latched = false; ui->view_sel = false;
    for (int p = 0; p < ui->page_count; p++)
        if (ui->pg_def[p] == def) { ui->page = p; ui->row = 1; ui_view_note(ui, rack); return true; }
    ui->row = 0;
    return false;
}

// The page list's screens (ADR-044): the tab of each (NOT_A_TAB: a page of the main view).
#define NOT_A_TAB ((tab_t)255)
static const tab_t go_tab[SYNTH_GO_COUNT] = {
    [SYNTH_GO_MAIN] = NOT_A_TAB, [SYNTH_GO_RACK] = TAB_RACK, [SYNTH_GO_PRESETS] = TAB_PRESET, [SYNTH_GO_SOUND] = TAB_SOUND,
    [SYNTH_GO_SEQ] = NOT_A_TAB, [SYNTH_GO_MACROS] = TAB_MACROS, [SYNTH_GO_KEYS] = TAB_KEYS, [SYNTH_GO_LEDS] = TAB_LEDS,
    [SYNTH_GO_MODS] = TAB_MODS, [SYNTH_GO_JOY] = TAB_JOY, [SYNTH_GO_CURVES] = TAB_CURVES,
    [SYNTH_GO_SEQ_SETUP] = NOT_A_TAB, [SYNTH_GO_PATTERNS] = NOT_A_TAB, [SYNTH_GO_MACHINE] = TAB_MACHINE, [SYNTH_GO_GMACROS] = TAB_GMACROS,
    [SYNTH_GO_KEYBOARD] = TAB_KEYBOARD,
};

bool synth_ui_go(synth_ui_t *ui, const rack_t *rack, synth_go_t where) {
    if (where < 0 || where >= SYNTH_GO_COUNT) return false;
    ui->seq_knob_key = 0;                                         // (as synth_ui_handle on a change of screen)
    ui->view_sel = false;
    if (where == SYNTH_GO_SEQ) return synth_ui_open_page(ui, rack, GLOBAL_PAGE, GP_SEQ);
    if (where == SYNTH_GO_SEQ_SETUP) return synth_ui_open_page(ui, rack, GLOBAL_PAGE, GP_SEQ_CFG);
    if (where == SYNTH_GO_PATTERNS) return synth_ui_open_page(ui, rack, GLOBAL_PAGE, GP_SEQ_PAT);
    if (where == SYNTH_GO_MAIN) { synth_ui_go_home(ui, rack); return true; }   // home: the map as it was left
    const int t = tab_index_of(rack, go_tab[where]);
    if (t < 0) return false;
    ui_view_note(ui, rack);
    const bool was = synth_ui_at_home(ui, rack);
    if (!ui->in_rack || ui->menu_tab != t) { ui->row = 1; ui->latched = false; }
    ui->in_rack = true;
    ui->menu_tab = t;
    map_arrive(ui, rack, was);
    ui_view_note(ui, rack);
    return true;
}

void synth_ui_page_title(const synth_ui_t *ui, const rack_t *rack, int idx, char *out, int n) {
    if (idx < 0 || idx >= ui->page_count) { if (n > 0) out[0] = 0; return; }
    page_t pg;
    get_page(ui, rack, idx, &pg);
    snprintf(out, (size_t)n, "%s", pg.title);
}

bool synth_ui_go_page(synth_ui_t *ui, const rack_t *rack, int idx) {
    ui_view_note(ui, rack);
    ui_leave_menu(ui, rack);
    ui->view_sel = false;
    ui->seq_knob_key = 0;
    if (idx < 0 || idx >= ui->page_count) return false;
    ui->page = idx;
    ui->row = 1;
    ui->latched = false;
    ui_view_note(ui, rack);
    return true;
}

synth_go_t synth_ui_where(const synth_ui_t *ui, const rack_t *rack) {
    if (!ui->in_rack) {
        switch (ui->pg_def[ui->page]) {
            case GP_SEQ_CFG: return SYNTH_GO_SEQ_SETUP;
            case GP_SEQ_PAT: return SYNTH_GO_PATTERNS;
            default:         return SYNTH_GO_SEQ;
        }
    }
    const tab_t t = tab_kind(rack, ui->menu_tab);
    for (int w = 0; w < SYNTH_GO_COUNT; w++) if (go_tab[w] == t) return (synth_go_t)w;
    return SYNTH_GO_MAIN;
}

bool synth_ui_on_keys_tab(const synth_ui_t *ui, const rack_t *rack) { return ui->in_rack && tab_kind(rack, ui->menu_tab) == TAB_KEYS; }
bool synth_ui_on_mods_tab(const synth_ui_t *ui, const rack_t *rack) { return ui->in_rack && tab_kind(rack, ui->menu_tab) == TAB_MODS; }
bool synth_ui_on_curves_tab(const synth_ui_t *ui, const rack_t *rack) { return ui->in_rack && tab_kind(rack, ui->menu_tab) == TAB_CURVES; }
bool synth_ui_on_leds_tab(const synth_ui_t *ui, const rack_t *rack) { return ui->in_rack && tab_kind(rack, ui->menu_tab) == TAB_LEDS; }

int tab_rows(tab_t t) { return screen_for_tab(t)->n; }      // every tab is a declarative screen: its rows are its elements

int tab_index_of(const rack_t *r, tab_t t) {
    if (t == TAB_GENERAL || t == TAB_SAMPLES || t == TAB_FM_ALGO) t = TAB_SOUND;     // (a jump slot saved before ADR-044)
    for (int i = 0; i < tab_count(r); i++) if (tab_kind(r, i) == t) return i;
    return -1;
}
