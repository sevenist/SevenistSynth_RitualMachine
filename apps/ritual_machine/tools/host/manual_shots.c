// The user manual's screenshots (docs/manual/img/*.png): the second prototype's colour screen (128 x 160) as a player sees it, with the
// sections' tabs, driven by the same control events as the board (B1 = Mod, B2 = Shift, B3 = Back, F1..F4, encoders, the stick).
// No SDL, no audio: the app runs on the stubs of ui_stubs.c, with a RAM card and its few demo samples, drawn into a colour canvas.
//
//   powershell: .\tools\host\build_manual_shots.ps1         (builds and runs it; the PNGs go to docs/manual/img)
//   build/manual_shots.exe <folder>
// A shot is named for the manual: "<chapter>_<what>.png", no numbers, so the page's <img> stay put when one is added.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app/app.h"
#include "app/app_internal.h"
#include "core/audio.h"
#include "core/nav_graph.h"
#include "core/pages.h"
#include "core/ui_theme.h"
#include "core/ui_internal.h"
#include "hal/hal_display.h"
#include "host/png.h"

#include "ui_stubs.c"

static app_t app;
static uint16_t px[DISPLAY_WIDTH * DISPLAY_HEIGHT];
static canvas_t canvas;
static const char *out_dir;
static int n_shots;

/* ---------------- control events, as the board sends them ---------------- */
#define MOD   CTL_BTN_1
#define SHIFT CTL_BTN_2
#define BACK  CTL_BTN_3
#define F(k)  CTL_KEY(0, (k))
#define KEY16(k) CTL_KEY(1 + (k) / 4, (k) % 4)

static void send(input_event_t e) { app_step(&app, e); }
static void idle(int n) { for (int i = 0; i < n; i++) send((input_event_t){CTL_NONE, IN_NONE, 0, false}); }
static void press(control_id_t c)   { send((input_event_t){c, IN_PRESS, 0, false}); }
static void release(control_id_t c) { send((input_event_t){c, IN_RELEASE, 0, false}); }
static void tap(control_id_t c)     { press(c); release(c); idle(1); }
static void turn(control_id_t c, int d) { send((input_event_t){c, IN_DELTA, d, false}); idle(1); }
static void with(control_id_t m, control_id_t c) { press(m); tap(c); release(m); idle(1); }
static void shift_f(int k) { with(SHIFT, F(k)); }
static void mod_f(int k)   { with(MOD, F(k)); }
static void joy(control_id_t d) { tap(d); }
static void stick(int x, int y, int far) {
    const int c = INPUT_AXIS_CENTER, r = c - 1;
    send((input_event_t){CTL_JOY_X, IN_VALUE, c + x * r * far / 100, false});
    send((input_event_t){CTL_JOY_Y, IN_VALUE, c + y * r * far / 100, false});
}
static void flick(int x, int y) { stick(x, y, 80); stick(0, 0, 0); idle(1); }


// A pie or a list on screen: the stick to the option of that name (behind More when the first page has not got it), then its push.
static bool ui_list_pick(const char *name) {
    for (int page = 0; page < 2 && popup_pie_open(&app.popup); page++) {
        const popup_msg_t *m = &app.popup.queue[0];
        int more = -1;
        for (int s = 0; s < PIE_SLOTS; s++) {
            char t[POPUP_LABEL_LEN];
            m->label(m->ctx, s, t, (int)sizeof t);
            if (!strcmp(t, name)) { popup_point(&app.popup, s); tap(CTL_JOY_SW); return true; }
            if (!strcmp(t, "More")) more = s;
        }
        if (page || more < 0) return false;
        popup_point(&app.popup, more);
        tap(CTL_JOY_SW);
    }
    for (int k = 0; k < POPUP_CHOICES && popup_modal(&app.popup); k++) {
        const popup_msg_t *m = &app.popup.queue[0];
        char t[POPUP_LABEL_LEN];
        if (m->label) m->label(m->ctx, m->focus, t, (int)sizeof t);
        else snprintf(t, sizeof t, "%s", m->options[m->focus]);
        if (!strcmp(t, name)) { tap(CTL_JOY_SW); return true; }
        tap(CTL_JOY_DOWN);
    }
    return false;
}

// The frame as it rests: notices gone (unless keep), drawn until the map's floating graph and the glide stop.
static void shot_keep(const char *name, bool keep) {
    for (int k = 0; !keep && k < 5000 && popup_info_showing(&app.popup) && !popup_modal(&app.popup); k++) idle(1);
    app_draw_frame(&app);
    for (int k = 0; k < 2000 && synth_ui_map_animating(&app.ui); k++) app_draw_frame(&app);
    app_draw_frame(&app);
    char path[512];
    snprintf(path, sizeof path, "%s/%s.png", out_dir, name);
    if (!png_write_rgb565(path, px, DISPLAY_WIDTH, DISPLAY_HEIGHT, 1)) { fprintf(stderr, "could not write %s\n", path); exit(1); }
    n_shots++;
    printf("%s\n", name);
}
static void shot(const char *name) { shot_keep(name, false); }

// Back out of anything: popups, pies, latches, pages. (Back climbs one level a press; the sections' home needs no more than a few.)
static void calm(void) {
    for (int k = 0; k < 8 && popup_modal(&app.popup); k++) { popup_cancel(&app.popup); idle(1); }
    for (int k = 0; k < 6; k++) tap(BACK);
    idle(2);
}
static void clear_notices(void) { for (int k = 0; k < 400 && popup_info_showing(&app.popup); k++) idle(1); }

/* ---------------- a machine to show ---------------- */
#define MENU_ROW(i) (NAV_NODES + 1 + (i) + 1)

// The map on a known rack: OC1 -> FL1, FL1 and OC2 -> DL -> RV -> OUT, LF1 on the filter's cutoff.
static void sample_rack(void) {
    rack_t *r = &app.rack;
    rack_clear(r);
    rack_insert_row(r, 0, 0, MOD_OSC);
    rack_insert_row(r, 1, 0, MOD_FILTER);
    rack_insert_row(r, 2, 1, MOD_OSC);
    rack_insert_row(r, 3, 0, MOD_LFO);
    rack_insert_row(r, 4, ROW_M, MOD_DELAY);
    rack_insert_row(r, 5, ROW_M, MOD_REVERB);
    r->slot[3].tgt_id = r->slot[1].id;
    r->slot[3].tgt_param = MP_FL_CUT;
    rack_cables_from_rows(r);
    synth_ui_rebuild_pages(&app.ui, r);
    idle(2);
}
static void go(synth_go_t where) { synth_ui_go(&app.ui, &app.rack, where); app.ui.sound_from_cog = false; idle(2); }
static void map_home(int row) {
    app.ui.rack_menu = false; app.ui.map_menu = 0; app.ui.map_act = 0; app.ui.map_at = 0; app.ui.latched = false;
    app.ui.in_rack = true;
    app.ui.menu_tab = tab_index_of(&app.rack, TAB_RACK);
    app.ui.row = row;
    idle(2);
}

// Pads with sounds on them: the demo library's samples, a few pads left empty, a pattern with hits.
static void load_kit(void) {
    static const char *const kit[] = {"kit/hat", "kit/snare", "demo0", "kit/tom", "demo1", "demo2"};
    for (int i = 0; i < 16; i++) {
        pad_t *p = &app.pads.pad[i];
        const char *f = kit[(i * 5 + (i >> 2)) % 6];
        if (i == 5 || i == 10 || i == 14) { p->file[0] = 0; continue; }
        snprintf(p->file, sizeof p->file, "%s", f);
        audio_sample_use(f);
        p->mode = (uint8_t)(i % 4 == 0 ? 1 : 0);
        p->level = 90 - (i % 3) * 8;
        app_pad_changed(&app, i);
    }
    snprintf(app.pads.pad[0].file, sizeof app.pads.pad[0].file, "demo0");
    app_pad_changed(&app, 0);
}
static void kit_pattern(void) {
    pseq_pattern_t *pat = &app.pbank.pat[0];
    static const struct { int step, pad; } hit[] = {{0, 0}, {4, 1}, {8, 0}, {12, 1}, {2, 2}, {6, 2}, {10, 2}, {14, 2}, {3, 3}, {11, 4}};
    for (unsigned k = 0; k < sizeof hit / sizeof hit[0]; k++) pseq_toggle(pat, hit[k].pad, hit[k].step);
    app.pbank.song[0].rep = 2;
    app.pbank.song[1].pat = 1; app.pbank.song[1].rep = 1;
    idle(2);
}
static void bass_line(void) {
    seq_init(&app.seq);
    idle(2);
}

static void boot(void) {
    ui_stub_key_cols = 4;
    ui_stub_ramcard(true);
    app_init(&app, canvas_u8g2(&canvas));
    app.sections = true;
    app.seq.bpm = 118;
    idle(3);
    clear_notices();
}

// Into a section: Shift + F1..F3 (the screen it was left on).
static void section(int s) { shift_f(s); idle(1); }

int main(int argc, char **argv) {
    out_dir = argc > 1 ? argv[1] : "build/manual";
    if (!canvas_init(&canvas, px, DISPLAY_WIDTH, DISPLAY_HEIGHT)) { fprintf(stderr, "no canvas for %dx%d\n", DISPLAY_WIDTH, DISPLAY_HEIGHT); return 1; }
    ui_colour_attach(&canvas);
    boot();
    sample_rack();
    bass_line();
    load_kit(); kit_pattern();

    /* ===== Getting around: the three sections ===== */
    section(0); tap(F(0));
    shot("nav_synth_map");
    tap(F(1));    shot("nav_synth_sound");
    tap(F(2));    shot("nav_synth_seq");
    tap(F(3));    shot("nav_synth_patterns");
    tap(F(0));
    with(SHIFT, BACK);              shot("nav_menu_pie");           // Shift + Back: the menu, a pie
    tap(BACK);
    section(SEC_PADS); section(SEC_PADS);   // (again: the grid, F1 would turn to the files)
    shot("nav_pads_grid");
    tap(F(1));    shot("nav_pads_fx");
    tap(F(2));    shot("nav_pads_steps");
    tap(F(3));    shot("nav_pads_patterns");
    section(SEC_SYNTH2);   shot("nav_perform_macros");
    tap(F(1));    shot("nav_perform_joy");

    /* ===== Synth: the map and its menus ===== */
    section(0); tap(F(0));
    map_home(2);
    app.ui.map_zoom = 1;  shot("synth_map_zoom1");
    app.ui.map_zoom = -1; shot("synth_map_zoom-1");
    app.ui.map_zoom = 0;
    map_home(2);                    shot("synth_map");
    map_home(4);  tap(CTL_JOY_SW);  shot("synth_map_pie");          // a module's pie
    map_home(2);  tap(CTL_JOY_SW);  app.ui.map_slot = 1; tap(CTL_JOY_SW); shot("synth_insert_cats");   // Insert: the categories
    app.ui.map_cat = 4;             tap(CTL_JOY_SW);             shot("synth_insert_list");   // ... Mod FX, its modules
    tap(BACK); tap(BACK); tap(BACK);
    tap(BACK);
    map_home(4);  tap(CTL_JOY_SW);  tap(CTL_JOY_SW); idle(2);  shot("synth_node_values");
    app.ui.map_page = 1;            shot("synth_node_ports");
    app.ui.map_page = 0;
    map_home(2);  tap(CTL_JOY_SW);  tap(CTL_JOY_SW); idle(2);  shot("synth_node_filter");
    map_home(1);  tap(CTL_JOY_SW);  tap(CTL_JOY_SW); idle(2);  shot("synth_node_osc");
    map_home(2);
    map_home(MENU_ROW(43)); shot("synth_map_cog");

    /* ===== Synth: sound, presets ===== */
    go(SYNTH_GO_SOUND);             shot("synth_sound");
    go(SYNTH_GO_PRESETS);           shot("synth_voices");

    /* ===== Synth: FM and Strings ===== */
    app.rack.cfg.type = 1; synth_ui_rebuild_pages(&app.ui, &app.rack); idle(2);
    go(SYNTH_GO_RACK); map_home(1); shot("fm_map");
    tap(CTL_JOY_SW); tap(CTL_JOY_SW); idle(2); shot("fm_page");
    calm(); go(SYNTH_GO_SOUND); shot("fm_sound");
    app.rack.cfg.type = 2; synth_ui_rebuild_pages(&app.ui, &app.rack); idle(2);
    go(SYNTH_GO_RACK); map_home(1); shot("strings_map");
    tap(CTL_JOY_SW); tap(CTL_JOY_SW); idle(2); shot("strings_page");
    app.rack.cfg.type = 0; synth_ui_rebuild_pages(&app.ui, &app.rack); idle(2);
    sample_rack();

    /* ===== Synth: the sequencer ===== */
    go(SYNTH_GO_SEQ);               shot("seq_poly");
    app.ui.row = SEQ_ROW_PIC; app.ui.cursor = 2;
    tap(CTL_JOY_SW);                shot("seq_step_pie");
    flick(-1, -1); tap(CTL_JOY_SW); idle(2); shot("seq_chord");
    calm();
    go(SYNTH_GO_SEQ_SETUP);         shot("seq_setup");
    go(SYNTH_GO_PATTERNS);          shot("seq_patterns");
    {
        static const char *const mode[SEQ_MODES] = {"", "seq_euclid", "seq_snake", "seq_bounce", "seq_tree", "seq_classic"};
        static const uint8_t tune[SEQ_BOARD] = {48, 0, 55, 51, 60, 58, 0, 63, 48, 55, 0, 60, 63, 62, 60, 0};
        go(SYNTH_GO_SEQ);
        for (int m = SEQ_MODE_EUCLID; m < SEQ_MODES; m++) {
            seq_t *const q = &app.seq;
            seq_mode_set(q, m);
            if (m == SEQ_MODE_TREE) {
                static const uint8_t on[] = {0, 0, 1, 1, 2, 3, 3};
                for (int k = 0; k < (int)sizeof on; k++) { const int at = seq_tree_add(q, on[k]); q->step[at].note[0] = tune[(at * 5) % 16] ? tune[(at * 5) % 16] : 67; }
                seq_tree_back(q, 5, 2);
            } else if (m != SEQ_MODE_CLASSIC) for (int k = 0; k < q->steps; k++) q->step[k].note[0] = tune[k];
            if (m == SEQ_MODE_BOUNCE) { seq_adjust_width(q, 2, 1); seq_adjust_width(q, 2, 1); seq_adjust_bounce(q, 4, 1); seq_adjust_bounce(q, 4, 1); seq_adjust_bounce(q, 5, -1); }
            app.ui.cursor = m == SEQ_MODE_TREE ? 5 : 2;
            app.ui.row = SEQ_ROW_PIC;
            idle(2);
            if (mode[m][0]) shot(mode[m]);
        }
        seq_mode_set(&app.seq, SEQ_MODE_LIST); bass_line();
    }
    go(SYNTH_GO_SEQ);
    with(SHIFT, CTL_PLAY);          shot("seq_rec_list");
    calm();

    go(SYNTH_GO_SEQ);
    tap(CTL_ENC_A_SW);              shot("seq_step_keys");          // encoder A's click: the 16 keys are steps ("ST")
    tap(CTL_ENC_A_SW);

    /* ===== Pads ===== */
    section(SEC_PADS); section(SEC_PADS);   // (again: the grid, F1 would turn to the files)
    app.ui.pad_cur = 0; idle(2);
    shot("pads_grid");
    tap(CTL_JOY_SW);                shot("pads_editor_play");
    tap(CTL_JOY_SW);                shot("pads_browser");           // Smp: the sample browser
    tap(BACK);
    app.ui.pad_page = 1; idle(2);   shot("pads_editor_tone");
    app.ui.pad_page = 2; idle(2);   shot("pads_editor_chop");
    app.ui.pad_page = 3; idle(2);   shot("pads_editor_edit");
    calm();
    tap(F(1));                      shot("pads_fx");
    tap(F(2));                      shot("pads_steps");
    tap(F(3));                      shot("pads_patterns");
    app.ui.pseq_setup = true; app.ui.pseq_song = true; idle(2);
    shot("pads_song");
    app.ui.pseq_song = false; idle(2);
    app_songs_open(&app); idle(2);  shot("pads_songs");
    calm();
    app_pseq_tools_open(&app, -1); idle(2); shot("pads_tools");
    calm();
    tap(F(0));
    {   // the FX chains: a delay and a filter on A, a reverb on B, a chorus on C
        rack_t *fx = &app.pads.fx;
        while (fx->count) rack_delete(fx, 0);
        rack_insert_row(fx, fx->count, 0, MOD_DELAY);
        rack_insert_row(fx, fx->count, 0, MOD_FILTER);
        rack_insert_row(fx, fx->count, 1, MOD_REVERB);
        rack_insert_row(fx, fx->count, 2, MOD_CHORUS);
        idle(2);
    }
    tap(F(1));                      shot("pads_fx_chains");
    tap(F(0));
    tap(CTL_ENC_A_SW);              shot("pads_step_keys");         // layout 2: STEPS
    tap(CTL_ENC_A_SW);              shot("pads_chroma");            // layout 3: CHROMA
    tap(CTL_ENC_A_SW);              shot("pads_punch");             // layout 4: PUNCH
    tap(CTL_ENC_A_SW);
    with(SHIFT, CTL_PLAY);          shot("pads_rec_list");
    calm();

    /* ===== Perform: quick pages ===== */
    section(0); tap(F(0));
    qpage_add(&app.ui.qp_sound, 0, (ctl_target_t){MACRO_CFG, 0, CFGP_VOLUME});
    for (int id = 1, n = 1; id < 16 && n < 6; id++) {
        char name[24], val[24];
        const ctl_target_t tg = {MACRO_MODULE, (uint8_t)id, 0};
        if (synth_ui_target_describe(&app.params, &app.seq, &app.rack, &tg, name, sizeof name, val, sizeof val)) n += qpage_add(&app.ui.qp_sound, 0, tg);
    }
    qpage_add(&app.ui.qp_kit, 0, (ctl_target_t){QP_KIND_PAD, 0, PADP_LEVEL});
    qpage_add(&app.ui.qp_kit, 0, (ctl_target_t){QP_KIND_PAD, 0, PADP_MODE});
    qpage_add(&app.ui.qp_kit, 0, (ctl_target_t){QP_KIND_PAD, 1, PADP_LEVEL});
    qpage_add(&app.ui.qp_kit, 0, (ctl_target_t){QP_KIND_PSEQ, 0, PSP_SWING});
    mod_f(0);                       shot("page_sound");
    app.ui.qp_latched = true;       shot("page_sound_latched");
    app.ui.qp_latched = false;
    calm();
    section(SEC_PADS); section(SEC_PADS);   // (again: the grid, F1 would turn to the files)
    mod_f(0);                       shot("page_kit");
    calm();

    /* ===== Setup ===== */
    section(0); tap(F(0));
    go(SYNTH_GO_KEYBOARD); shot("setup_keyboard");
    go(SYNTH_GO_KEYS);     shot("setup_keys");
    go(SYNTH_GO_MODS);     shot("setup_modifiers");
    go(SYNTH_GO_GMACROS);  shot("setup_global_macros");
    go(SYNTH_GO_LEDS);     shot("setup_leds");
    go(SYNTH_GO_CURVES);   shot("setup_curves");
    go(SYNTH_GO_MACHINE);  shot("setup_machine");
    go(SYNTH_GO_FKEYS);    shot("setup_fkeys");
    app.ui.fk_scope = 1 + SEC_SYNTH; app.ui.row = 5; shot("setup_fkeys_synth");
    go(SYNTH_GO_PRESETS);  shot("setup_presets");

    printf("%d screens in %s\n", n_shots, out_dir);
    return 0;
}
