// The SOUND tab of the menu (apps/ritual_machine/docs/DESIGN.md ADR-044: GENERAL, SAMPLES and ALGORITHM in one screen): first the preset's rows,
// as on the PRESETS tab (Load, Save, Save as, Init, Seq: scr_preset.c; the user, 2026-12-05: the map's cog opens this page, the sound and
// its preset in one place; Back then goes straight back to the map); then synth type, FM patch, voices,
// master volume (output, speaker and knob mode: SETUP > MACHINE since ADR-046, scr_machine.c); then, Modular only, a sample for the rack (File opens the browser, scr_browse.c, Tgt is
// the sampler it goes to, New = a new sampler at the end of the rack, Assign does it); then, FM only, the DX7 patch's Algo and Fb and
// the Op row (left / right pick an operator in the tree, a push opens its page in the main view: OPn, then OPn ENV; ui_pages.c,
// fm_page_row). The picture on the right follows the part the focus is in: the preset's box, the info box, the file's overview, the operator tree.
// A declarative screen (see ui_screen.h). A tall screen (ADR-073): the name card and the four preset buttons on top, under them rows of
// the full width that scroll; on the sample rows and the algorithm's their picture takes the card's and the buttons' place. A short one:
// list on the left, picture on the right; the list scrolls.
#include "core/ui_screen.h"
#include "core/ui_widgets.h"
#include "hal/hal_display.h"
#include <stdio.h>

/* ---------------- the synth's settings (GENERAL) ---------------- */

// arg = the setting (cfg_param_id_t). Structural changes (voices, the patch in FM mode) are applied when the menu closes; the volume is live.
static const char *cfg_label(const ui_ctx_t *c) { return synth_config_label((cfg_param_id_t)c->arg); }
static void cfg_value(const ui_ctx_t *c, char *out, int n) { synth_config_format(&c->rack->cfg, (cfg_param_id_t)c->arg, out, (size_t)n); }
static bool cfg_adjust(const ui_ctx_t *c, int dir) {
    if (c->arg == CFGP_TYPE) {                                // another engine, with its own sound (the app: app_engine_switch)
        c->ui->engine_req = (uint8_t)((c->rack->cfg.type + dir + SYNTH_TYPE_COUNT) % SYNTH_TYPE_COUNT + 1);
        return false;
    }
    const cfg_effect_t fx = synth_config_adjust(&c->rack->cfg, (cfg_param_id_t)c->arg, dir);
    if (fx == CFG_REBUILD) c->ui->rack_dirty = true;
    return fx == CFG_LIVE;
}

// Only the rows that apply are shown: Patch, Algo, Fb, Op for FM; Glide and Legato when it plays mono (Voices = 1, ADR-041); the
// sample rows for a Modular synth.
static bool en_fm(const ui_ctx_t *c)      { return synth_type_is_fm(c->rack->cfg.type); }
static bool en_mono(const ui_ctx_t *c)    { return synth_config_is_mono(&c->rack->cfg); }
static bool en_modular(const ui_ctx_t *c) { return synth_type_is_rack(c->rack->cfg.type); }
static bool en_voices(const ui_ctx_t *c)  { return !synth_type_is_input(c->rack->cfg.type); }   // (the Input type has none)
// The play mode's rows (ADR-075): the mode and the snap for every type that plays notes, the rest by the mode.
static bool en_play(const ui_ctx_t *c)    { return !synth_type_is_input(c->rack->cfg.type); }
static bool en_play_on(const ui_ctx_t *c) { return en_play(c) && (c->rack->cfg.play.mode != PLAY_OFF || c->rack->cfg.play.snap != 0); }
static bool en_arp(const ui_ctx_t *c)     { return en_play(c) && c->rack->cfg.play.mode == PLAY_ARP; }
static bool en_timed(const ui_ctx_t *c)   { return en_play(c) && (c->rack->cfg.play.mode == PLAY_ARP || c->rack->cfg.play.mode == PLAY_DELAY); }
static bool en_chord(const ui_ctx_t *c)   { return en_play(c) && c->rack->cfg.play.mode == PLAY_CHORD; }
static bool en_harm(const ui_ctx_t *c)    { return en_play(c) && c->rack->cfg.play.mode == PLAY_HARM; }
static bool en_echo(const ui_ctx_t *c)    { return en_play(c) && c->rack->cfg.play.mode == PLAY_DELAY; }

// Paraphonic (ADR-078): the module the voices are summed in front of, chosen here instead of on the map's menu or the node's ports. The rack
// keeps it as the module's own switch (rack_slot_t.para); this row shows the first one and sets exactly one.
static bool en_para(const ui_ctx_t *c) {
    if (c->rack->fx) return false;
    for (int i = 0; i < c->rack->count; i++) if (rack_can_para(c->rack, i)) return true;
    return false;
}
static int para_slot(const ui_ctx_t *c) {
    for (int i = 0; i < c->rack->count; i++) if (c->rack->slot[i].para) return i;
    return RACK_NONE;
}
static bool en_para_on(const ui_ctx_t *c) { return en_para(c) && para_slot(c) != RACK_NONE; }
static void para_value(const ui_ctx_t *c, char *out, int n) {
    const int s = para_slot(c);
    if (s == RACK_NONE) snprintf(out, (size_t)n, "Off"); else rack_slot_name(c->rack, s, out, n);
}
static bool para_adjust(const ui_ctx_t *c, int dir) {
    rack_t *r = c->rack;
    int cand[RACK_MAX], n = 0, cur = 0;                         // 0: Off, then each module that can run once on the sum
    for (int i = 0; i < r->count; i++) if (rack_can_para(r, i)) cand[n++] = i;
    const int now = para_slot(c);
    for (int k = 0; k < n; k++) if (cand[k] == now) cur = k + 1;
    const uint8_t penv = now != RACK_NONE ? r->slot[now].penv : PARA_ENV_LEGATO;
    for (int i = 0; i < r->count; i++) r->slot[i].para = 0;
    for (int step = 1; step <= n; step++) {                     // the next one the rack accepts (a resonator behind it, or no voice bus left, refuses)
        const int k = ((cur + dir * step) % (n + 1) + (n + 1)) % (n + 1);
        if (k == 0) break;
        if (rack_set_para(r, cand[k - 1], true)) { r->slot[cand[k - 1]].penv = penv; break; }
    }
    c->ui->rack_dirty = true;
    return false;
}
static void ptrig_value(const ui_ctx_t *c, char *out, int n) {
    const int s = para_slot(c);
    snprintf(out, (size_t)n, "%s", rack_penv_name(s == RACK_NONE ? PARA_ENV_LEGATO : c->rack->slot[s].penv));
}
static bool ptrig_adjust(const ui_ctx_t *c, int dir) {
    (void)dir;
    const int s = para_slot(c);
    if (s == RACK_NONE) return false;
    c->rack->slot[s].penv = c->rack->slot[s].penv == PARA_ENV_RETRIG ? PARA_ENV_LEGATO : PARA_ENV_RETRIG;
    c->ui->rack_dirty = true;
    return false;
}

/* ---------------- a sample for the rack (SAMPLES) ---------------- */

static void file_value(const ui_ctx_t *c, char *out, int n) {
    audio_sample_info_t in;
    file_label(audio_sample_info(c->ui->smp_cur, &in) ? c->ui->smp_cur : -1, out, n);
}
static bool file_adjust(const ui_ctx_t *c, int dir) { (void)dir; c->ui->br_req = BROWSE_RACK; return false; }   // the app opens the browser

static void tgt_value(const ui_ctx_t *c, char *out, int n) {
    const int slot = c->ui->smp_tgt > 0 ? sampler_slot(c->rack, c->ui->smp_tgt) : RACK_NONE;
    if (slot == RACK_NONE) snprintf(out, (size_t)n, "New"); else rack_slot_name(c->rack, slot, out, n);
}
static bool tgt_adjust(const ui_ctx_t *c, int dir) {
    const int targets = sampler_count(c->rack) + 1;
    c->ui->smp_tgt = (c->ui->smp_tgt + dir + targets) % targets;
    return false;
}

static void assign_activate(const ui_ctx_t *c) {
    synth_ui_t *ui = c->ui;
    rack_t *rack = c->rack;
    audio_sample_info_t in;
    if (!audio_sample_info(ui->smp_cur, &in) || !in.name[0] || !audio_sample_prepare(ui->smp_cur)) return;   // a .wav / .mp3 is converted now
    int slot = ui->smp_tgt > 0 ? sampler_slot(rack, ui->smp_tgt) : RACK_NONE;
    if (slot == RACK_NONE) {                                  // a new sampler at the end of the rack
        if (!rack_insert(rack, rack->count, MOD_SAMPLER)) return;
        slot = rack->count - 1;
        ui->smp_tgt = sampler_count(rack);
    }
    rack->slot[slot].v[MP_SM_FILE] = (float)(ui->smp_cur + 1);
    rack->slot[slot].v[MP_SM_SLICE] = 0;
    ui->rack_dirty = true;                                    // applied when the menu closes, like every rack edit
}

/* ---------------- the DX7 patch (ALGORITHM): rack->cfg.fm, edits are live ---------------- */

static dx7_patch_t *patch(const ui_ctx_t *c) { return &c->rack->cfg.fm; }

static void algo_value(const ui_ctx_t *c, char *out, int n) { snprintf(out, (size_t)n, "%d", patch(c)->algorithm); }
static bool algo_adjust(const ui_ctx_t *c, int dir) { return dx7_algorithm_adjust(patch(c), dir); }
static void fb_value(const ui_ctx_t *c, char *out, int n) { dx7_feedback_format(patch(c), out, (size_t)n); }
static bool fb_adjust(const ui_ctx_t *c, int dir) { return dx7_feedback_adjust(patch(c), dir); }

static void op_value(const ui_ctx_t *c, char *out, int n) { snprintf(out, (size_t)n, "OP%d >", c->ui->fm_op + 1); }
static bool op_adjust(const ui_ctx_t *c, int dir) { c->ui->fm_op = (c->ui->fm_op + dir + DX7_OPS) % DX7_OPS; return false; }
static void op_activate(const ui_ctx_t *c) { synth_ui_open_page(c->ui, c->rack, GLOBAL_PAGE, GP_FM_OP_BASE + c->ui->fm_op); }

enum { EL_GENERAL = 5, EL_SAMPLES = 13, EL_ALGO = 16, EL_PLAY = 19 };     // the first element of each part after the preset's (the picture follows them)

static const el_def_t elements[] = {
    {"Load",    EL_BUTTON,  0, 0, 1, NULL, NULL, scr_preset_request, NULL, NULL, NULL, PRESET_REQ_LOAD,    0},
    {"Save",    EL_BUTTON,  0, 1, 1, NULL, NULL, scr_preset_request, NULL, NULL, NULL, PRESET_REQ_SAVE,    0},
    {"Save as", EL_BUTTON,  1, 0, 1, NULL, NULL, scr_preset_request, NULL, NULL, NULL, PRESET_REQ_SAVE_AS, 0},
    {"Init",    EL_BUTTON,  1, 1, 1, NULL, NULL, scr_preset_request, NULL, NULL, NULL, PRESET_REQ_INIT,    0},
    {"Seq",     EL_VALUE,   2, 0, 2, scr_preset_seq_value, scr_preset_seq_adjust, NULL, NULL, NULL, NULL, 0, 0},
    {"Type",   EL_VALUE,   3, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, NULL,       cfg_label, CFGP_TYPE,   0},
    {"Patch",  EL_VALUE,   4, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_fm,      cfg_label, CFGP_PATCH,  EF_HIDE_WHEN_DISABLED},
    {"Voices", EL_VALUE,   5, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_voices,  cfg_label, CFGP_VOICES, EF_HIDE_WHEN_DISABLED},
    {"Para",   EL_VALUE,  6, 0, 2, para_value, para_adjust, NULL, NULL, en_para,    NULL, -1, EF_HIDE_WHEN_DISABLED},
    {"Trig",   EL_VALUE,  7, 0, 2, ptrig_value, ptrig_adjust, NULL, NULL, en_para_on, NULL, -1, EF_HIDE_WHEN_DISABLED},
    {"Glide",  EL_VALUE,   8, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_mono,    cfg_label, CFGP_GLIDE,  EF_HIDE_WHEN_DISABLED},
    {"Legato", EL_VALUE,   9, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_mono,    cfg_label, CFGP_LEGATO, EF_HIDE_WHEN_DISABLED},
    {"Vol",    EL_VALUE,  10, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, NULL,       cfg_label, CFGP_VOLUME, 0},
    {"File",   EL_VALUE,  11, 0, 2, file_value, file_adjust, NULL, NULL, en_modular, NULL, 0, EF_HIDE_WHEN_DISABLED},
    {"Tgt",    EL_VALUE, 12, 0, 2, tgt_value,  tgt_adjust,  NULL, NULL, en_modular, NULL, 0, EF_HIDE_WHEN_DISABLED},
    {"Assign", EL_BUTTON,13, 0, 2, NULL,       NULL,        assign_activate, NULL, en_modular, NULL, 0, EF_HIDE_WHEN_DISABLED},
    {"Algo",   EL_VALUE, 14, 0, 2, algo_value, algo_adjust, NULL, NULL, en_fm,      NULL, 0, EF_HIDE_WHEN_DISABLED},
    {"Fb",     EL_VALUE, 15, 0, 2, fb_value,   fb_adjust,   NULL, NULL, en_fm,      NULL, 0, EF_HIDE_WHEN_DISABLED},
    {"Op",     EL_DIRECT,16, 0, 2, op_value,   op_adjust,   op_activate, NULL, en_fm, NULL, 0, EF_HIDE_WHEN_DISABLED},
    // The play mode (ADR-075): how the notes played reach the voices; the rows after the mode follow it.
    {"Play",   EL_VALUE, 17, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_play,    cfg_label, CFGP_PLAY,        EF_HIDE_WHEN_DISABLED},
    {"Snap",   EL_VALUE, 18, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_play,    cfg_label, CFGP_SNAP,        EF_HIDE_WHEN_DISABLED},
    {"Order",  EL_VALUE, 19, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_arp,     cfg_label, CFGP_ARP_ORDER,   EF_HIDE_WHEN_DISABLED},
    {"Oct",    EL_VALUE, 20, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_arp,     cfg_label, CFGP_ARP_OCT,     EF_HIDE_WHEN_DISABLED},
    {"Rate",   EL_VALUE, 21, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_timed,   cfg_label, CFGP_PLAY_RATE,   EF_HIDE_WHEN_DISABLED},
    {"Gate",   EL_VALUE, 22, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_timed,   cfg_label, CFGP_PLAY_GATE,   EF_HIDE_WHEN_DISABLED},
    {"Swing",  EL_VALUE, 23, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_arp,     cfg_label, CFGP_ARP_SWING,   EF_HIDE_WHEN_DISABLED},
    {"Latch",  EL_VALUE, 24, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_arp,     cfg_label, CFGP_ARP_LATCH,   EF_HIDE_WHEN_DISABLED},
    {"Chord",  EL_VALUE, 25, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_chord,   cfg_label, CFGP_CHORD,       EF_HIDE_WHEN_DISABLED},
    {"Inv",    EL_VALUE, 26, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_chord,   cfg_label, CFGP_CHORD_INV,   EF_HIDE_WHEN_DISABLED},
    {"Unit",   EL_VALUE, 27, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_harm,    cfg_label, CFGP_HARM_UNIT,   EF_HIDE_WHEN_DISABLED},
    {"Add1",   EL_VALUE, 28, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_harm,    cfg_label, CFGP_HARM_1,      EF_HIDE_WHEN_DISABLED},
    {"Add2",   EL_VALUE, 29, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_harm,    cfg_label, CFGP_HARM_2,      EF_HIDE_WHEN_DISABLED},
    {"Echoes", EL_VALUE, 30, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_echo,    cfg_label, CFGP_ECHOES,      EF_HIDE_WHEN_DISABLED},
    {"Decay",  EL_VALUE, 31, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_echo,    cfg_label, CFGP_ECHO_DECAY,  EF_HIDE_WHEN_DISABLED},
    {"SeqIn",  EL_VALUE, 32, 0, 2, cfg_value,  cfg_adjust,  NULL, NULL, en_play_on, cfg_label, CFGP_PLAY_SEQ,    EF_HIDE_WHEN_DISABLED},
};
#define N_ELEMENTS ((int)(sizeof elements / sizeof elements[0]))
_Static_assert(N_ELEMENTS == EL_PLAY + 16, "the parts: the preset (5), the settings (8), the sample (3), the algorithm (3), the play mode (16)");

int scr_general_setting(int row) { return row > EL_GENERAL && row <= EL_SAMPLES ? elements[row - 1].arg : -1; }

// A tall screen: the card and the buttons are HEAD_H high; the rows after them start under it.
#define HEAD_H    46
#define N_BUTTONS 4

static bool row_shown(const ui_ctx_t *c, int i) { return !(elements[i].flags & EF_HIDE_WHEN_DISABLED) || !elements[i].enabled || elements[i].enabled(c); }

static void layout_tall(const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    const int focus = c->ui->row - 1;
    for (int i = 0; i < N_BUTTONS; i++) {                     // two by two; away while a picture has their place
        rect[i] = gui_rect(area.x + (i & 1) * (area.w / 2 + 1), area.y + 22 + i / 2 * 12, area.w / 2 - 1, 11);
        if (focus >= EL_SAMPLES) rect[i].y = -100;
    }
    const int y0 = area.y + HEAD_H + 1, fit = (area.y + area.h - y0) / UI_ROW_H;
    int shown_n = 0, focus_k = 0;
    for (int i = N_BUTTONS; i < N_ELEMENTS; i++) {
        if (!row_shown(c, i)) continue;
        if (focus == i) focus_k = shown_n;
        shown_n++;
    }
    const int first = shown_n > fit && focus_k >= fit ? focus_k - fit + 1 : 0;
    for (int i = N_BUTTONS, k = 0; i < N_ELEMENTS; i++) {
        const int pos = row_shown(c, i) ? k++ - first : -1;
        rect[i] = gui_rect(area.x, pos < 0 || pos >= fit ? -100 : y0 + pos * UI_ROW_H, area.w, UI_ROW_H);
    }
}

// The visible rows follow each other without gaps (a hidden row takes no room).
static void layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    if (ui_tall(g)) { layout_tall(c, area, rect); return; }
    gui_rect_t slot[N_ELEMENTS];
    ui_layout_column(g, st, area, N_ELEMENTS, slot);
    const int stride = slot[1].y - slot[0].y;
    const int fit = stride > 0 ? (area.y + area.h - slot[0].y) / stride : N_ELEMENTS;
    int shown_n = 0, focus_k = 0;
    for (int i = 0; i < N_ELEMENTS; i++) {
        if (!row_shown(c, i)) continue;
        if (c->ui->row == i + 1) focus_k = shown_n;
        shown_n++;
    }
    const int first = shown_n > fit && focus_k >= fit ? focus_k - fit + 1 : 0;      // the list scrolls to keep the focused row on screen
    int k = 0;
    for (int i = 0; i < N_ELEMENTS; i++) {
        if (!row_shown(c, i)) { rect[i] = slot[N_ELEMENTS - 1]; rect[i].y = -100; continue; }   // a hidden row is not drawn: out of the way
        const int pos = k++ - first;
        rect[i] = slot[pos < 0 ? 0 : pos];
        if (pos < 0 || pos >= fit) rect[i].y = -100;                   // scrolled out: clipped away
    }
}

// The play mode's part: the mode and the focused row's value, with a line about it (the card on a tall screen, the picture's box on a short one).
static void play_picture(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t box, bool tall) {
    const synth_config_t *cfg = &c->rack->cfg;
    const int id = elements[c->ui->row - 1].arg;
    char mode[16], val[24], line[40];
    synth_config_format(cfg, CFGP_PLAY, mode, sizeof mode);
    synth_config_format(cfg, (cfg_param_id_t)id, val, sizeof val);
    snprintf(line, sizeof line, "%s: %s", synth_config_label((cfg_param_id_t)id), val);
    const char *hint = synth_config_play_hint(cfg, (cfg_param_id_t)id);
    if (tall) { ui_card(g, gui_rect(area.x, area.y, area.w, 20), line, hint[0] ? hint : mode); return; }
    const int rh = gui_row_h(g, st);
    uw_box(g, box);
    gui_draw_text_centered(g, gui_rect(box.x, box.y + 2, box.w, rh), mode);
    gui_draw_text_centered(g, gui_rect(box.x, box.y + 2 + rh, box.w, rh), val);
}

static void draw_extra(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, const gui_rect_t *rect) {
    (void)rect;
    const bool tall = ui_tall(g);
    const gui_rect_t box = tall ? gui_rect(area.x, area.y, area.w, HEAD_H) : ui_picture_box(st);
    const int el = c->ui->row - 1;
    if (el >= EL_PLAY) { play_picture(g, st, c, area, box, tall); return; }
    if (el >= EL_ALGO) { draw_algo(g, box, patch(c), c->ui->fm_op); return; }
    if (el >= EL_SAMPLES) {
        audio_sample_info_t in;
        const bool have = audio_sample_info(c->ui->smp_cur, &in) && in.name[0];
        draw_sample_graph(g, box, have ? &in : NULL, -1, 0.0f, true);
        return;
    }
    if (tall) { scr_preset_card(g, c, gui_rect(area.x, area.y, area.w, 20)); return; }
    if (el < EL_GENERAL) { scr_preset_info(g, st, c->ui, box); return; }
    uw_box(g, box);                                         // (the picture's frame: dim in colour)
    draw_synth_info(g, st, box, c->rack);                               // (the battery: the header, and the MACHINE tab's picture)
}

// Keep the file inside the catalog.
static void after_edit(const ui_ctx_t *c) { if (c->ui->smp_cur >= audio_sample_count()) c->ui->smp_cur = 0; }

// Back, on a SOUND the map's cog opened: the map at once, its cursor on the cog (else as on any tab: the header, then the map).
static bool back(const ui_ctx_t *c) {
    if (!c->ui->sound_from_cog) return false;
    synth_ui_go_home(c->ui, c->rack);
    return true;
}

// (the buttons are two by two only on a tall screen: a short one has them in the column, up / down goes through it)
static int move(const ui_ctx_t *c, int cur, char dir) {
    return DISPLAY_HEIGHT >= UI_TALL_H ? screen_grid_move(&scr_sound_screen, c, cur, dir) : screen_list_move(&scr_sound_screen, c, cur, dir);
}

const screen_def_t scr_sound_screen = {elements, N_ELEMENTS, true, false, layout, back, after_edit, draw_extra, move};   // compact: up to 6 rows fit on a 64 px screen
