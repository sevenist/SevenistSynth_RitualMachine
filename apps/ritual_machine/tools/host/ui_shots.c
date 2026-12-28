// Screenshots of the application's screens as PNG files, on the second prototype's colour screen (128 x 160), one pixel a pixel: for
// drawing over them in an image editor (the user's Aseprite folder). No SDL, no audio: the app runs on the stubs of ui_stubs.c, drawn
// into an RGB565 colour canvas (framework/ui/canvas.h), as the simulator does, and written with the library's host/png.h.
//
//   powershell: .\tools\host\build_ui_shots.ps1            (builds and runs it; the PNGs go to <repo>/aseprite/screens)
//   build/ui_shots.exe <folder>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app/app.h"
#include "app/app_internal.h"
#include "core/audio.h"
#include "core/nav_graph.h"
#include "core/ui_theme.h"
#include "core/ui_internal.h"
#include "hal/hal_display.h"
#include "host/png.h"              // the library's PNG writer

#include "ui_stubs.c"            // the platform stand-ins (no audio, no card), shared with the UI tests

/* ---------------- the app on the canvas ---------------- */

static app_t app;
static uint16_t px[DISPLAY_WIDTH * DISPLAY_HEIGHT];
static canvas_t canvas;
static const char *out_dir;
static int n_shots;

static void idle(void);

// The frame as it rests: the notices gone (not a modal popup; keep: the notice stays), drawn until the map's floating graph and the view's
// glide stop.
static void shot_keep(const char *name, bool keep) {
    for (int k = 0; !keep && k < 5000 && popup_info_showing(&app.popup) && !popup_modal(&app.popup); k++) idle();
    app_draw_frame(&app);
    for (int k = 0; k < 2000 && synth_ui_map_animating(&app.ui); k++) app_draw_frame(&app);
    app_draw_frame(&app);
    char path[512];
    snprintf(path, sizeof path, "%s/%02d_%s.png", out_dir, ++n_shots, name);
    if (!png_write_rgb565(path, px, DISPLAY_WIDTH, DISPLAY_HEIGHT, 1)) { fprintf(stderr, "could not write %s\n", path); exit(1); }
    printf("%s\n", path);
}
static void shot(const char *name) { shot_keep(name, false); }

static void idle(void) { app_step(&app, (input_event_t){CTL_NONE, IN_NONE, 0, false}); }
static void ui_ev(ui_event_t e) { synth_ui_handle(&app.ui, &app.params, &app.seq, &app.rack, e); idle(); }
static void go(synth_go_t where) { synth_ui_go(&app.ui, &app.rack, where); app.ui.sound_from_cog = false; idle(); }

#define MENU_ROW(i) (NAV_NODES + 1 + (i) + 1)          // ui->row of the map menu's item i (0 Edit ... 12 Mod to: scr_map.c's k_items)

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
}

static void map_home(int row) {
    app.ui.rack_menu = false; app.ui.map_menu = 0; app.ui.map_act = 0; app.ui.map_at = 0; app.ui.latched = false;
    app.ui.in_rack = true;
    app.ui.menu_tab = tab_index_of(&app.rack, TAB_RACK);
    app.ui.row = row;
    idle();
}

int main(int argc, char **argv) {
    out_dir = argc > 1 ? argv[1] : "build/screens";
    if (!canvas_init(&canvas, px, DISPLAY_WIDTH, DISPLAY_HEIGHT)) { fprintf(stderr, "no canvas for %dx%d\n", DISPLAY_WIDTH, DISPLAY_HEIGHT); return 1; }
    ui_colour_attach(&canvas);
    app_init(&app, canvas_u8g2(&canvas));
    idle();

    // the RACK section: the map (its three zooms), a node's menu, Mod to, the new cable's popup, a node's page, SOUND
    sample_rack();
    map_home(2);                                               // (the cursor on the filter)
    app.ui.map_zoom = 0;  shot("map_zoom0");
    app.ui.map_zoom = 1;  shot("map_zoom1");
    app.ui.map_zoom = -1; shot("map_zoom-1");
    map_home(NAV_OUT + 1);                                     // the OUT: the backtrack's reel, empty, then with a loop; its page
    app.ui.map_zoom = 0;  shot("map_out_empty");
    app_ui_event(&app, UI_LATCH); shot("map_out_menu");
    app_ui_event(&app, UI_LATCH); idle(); shot("out_page_empty");
    app_track_take(&app, "demo0");
    app.track.level = 80;
    idle();                             shot("out_page");
    app.ui.row += 2; ui_ev(UI_LATCH);   shot("out_page_lvl");
    ui_ev(UI_LATCH);
    app.ui.row += 2; app.track.start = 12000; app.track.end = 84000; shot("out_page_start");
    app.ui.row += 1; ui_ev(UI_LATCH); shot("out_page_end"); ui_ev(UI_LATCH);
    app.ui.row += 1; shot("out_page_snap");
    app.ui.row += 1; shot("out_page_fit");
    app.ui.track_dub = TRACK_DUB_FIT; app.ui.track_dub_pct = 40; shot("out_page_fitting");
    app.ui.row += 1;
    app.ui.track_dub = TRACK_DUB_REC; app.ui.track_dub_pct = 40; app.ui.track_layers = 2; shot("out_page_dub");
    app.ui.track_dub = 0; app.ui.row += 1; shot("out_page_undo");
    app.ui.track_layers = 0;
    app.ui.row += 1; shot("out_page_edit");
    app_ui_event(&app, UI_LATCH); idle(); shot("out_edit");
    app_ui_event(&app, UI_BACK);
    map_home(NAV_OUT + 1);
    app.ui.map_zoom = 0;  shot("map_out_zoom0");
    app.ui.map_zoom = 1;  shot("map_out_zoom1");
    app.ui.map_zoom = -1; shot("map_out_zoom-1");
    app.track.off = 1;
    app.ui.map_zoom = 0;  shot("map_out_off");
    map_home(MENU_ROW(43));                                     // the cog
    shot("map_cog");
    map_home(4);                                               // the LFO: its menu
    ui_ev(UI_LATCH);                    shot("map_node_menu");
    app.ui.row = MENU_ROW(12);          ui_ev(UI_LATCH);       // Mod to: choosing the target
    app.ui.row = 3;                     shot("map_mod_to_pick");   // (on the second oscillator)
    ui_ev(UI_LATCH);                    shot("map_new_mod_prm_dpth");
    map_home(2);                                               // the filter: Edit, its page
    ui_ev(UI_LATCH); ui_ev(UI_LATCH);   shot("node_page_filter");
    map_home(1);                                               // the oscillator's page
    ui_ev(UI_LATCH); ui_ev(UI_LATCH);   shot("node_page_osc");
    map_home(2);
    go(SYNTH_GO_SOUND);                 app.ui.row = 1; shot("sound");

    // PERFORM, PRESETS, SETUP
    go(SYNTH_GO_MACROS);   shot("perform_macros");
    go(SYNTH_GO_JOY);      shot("perform_joy");
    go(SYNTH_GO_PRESETS);  shot("presets");
    go(SYNTH_GO_KEYBOARD); shot("setup_keyboard");
    go(SYNTH_GO_KEYS);     shot("setup_keys");
    go(SYNTH_GO_MODS);     shot("setup_modifiers");
    go(SYNTH_GO_GMACROS);  shot("setup_global_macros");
    go(SYNTH_GO_LEDS);     shot("setup_leds");
    go(SYNTH_GO_CURVES);   shot("setup_curves");
    go(SYNTH_GO_MACHINE);  shot("setup_machine");

    // the sequencer's view
    seq_init(&app.seq); idle();                                // (notes in the pattern)
    go(SYNTH_GO_SEQ);        shot("seq_sequencer");
    go(SYNTH_GO_PATTERNS);   shot("seq_patterns");
    go(SYNTH_GO_SEQ_SETUP);  shot("seq_setup");

    // the Pads section
    app_set_section(&app, true); idle();
    shot("pads");
    app_set_section(&app, false); idle();

    // popups over the map
    map_home(2);
    popup_info(&app.popup, "RACK", "Cable removed", 0, audio_millis(), 100000);
    shot_keep("popup_info", true);
    popup_ask(&app.popup, "RESET", "Put FL1 back to its default?", false, NULL, NULL);
    shot("popup_ask");
    popup_init(&app.popup);

    // the sequencer's modes (last: the numbers before stay)
    static const char *const mode[SEQ_MODES] = {"", "seq_euclid", "seq_snake", "seq_bounce", "seq_tree"};
    static const uint8_t tune[SEQ_BOARD] = {48, 0, 55, 51, 60, 58, 0, 63, 48, 55, 0, 60, 63, 62, 60, 0};
    go(SYNTH_GO_SEQ);
    for (int m = SEQ_MODE_EUCLID; m < SEQ_MODES; m++) {
        seq_t *const q = &app.seq;
        seq_mode_set(q, m);
        if (m == SEQ_MODE_TREE) {
            static const uint8_t on[] = {0, 0, 1, 1, 2, 3, 3};
            for (int k = 0; k < (int)sizeof on; k++) { const int at = seq_tree_add(q, on[k]); q->step[at].note[0] = tune[(at * 5) % 16] ? tune[(at * 5) % 16] : 67; }
            seq_tree_back(q, 5, 2);
        } else for (int k = 0; k < q->steps; k++) q->step[k].note[0] = tune[k];
        if (m == SEQ_MODE_BOUNCE) { seq_adjust_width(q, 2, 1); seq_adjust_width(q, 2, 1); seq_adjust_bounce(q, 4, 1); seq_adjust_bounce(q, 4, 1); seq_adjust_bounce(q, 5, -1); }
        app.ui.cursor = m == SEQ_MODE_TREE ? 5 : 2;
        app.ui.row = SEQ_ROW_PIC;
        shot(mode[m]);
    }
    go(SYNTH_GO_SEQ_SETUP); shot("seq_setup_tree");

    // HWV2's sections (app_sections.c): the line of tabs and the section's badge, on the screens the F keys open
    static const char *const sec_shot[SEC_COUNT][4] = {
        {"sec_synth_map", "sec_synth_sound", "sec_synth_seq", "sec_synth_patterns"},
        {"sec_synth2_macros", "sec_synth2_joy", NULL, NULL},
        {"sec_pads_grid", "sec_pads_fx", "sec_pads_steps", "sec_pads_ppat"},
        {NULL, NULL, NULL, NULL}};
    seq_mode_set(&app.seq, SEQ_MODE_LIST);
    seq_init(&app.seq);
    app.sections = true;
    for (int s = 0; s < SEC_COUNT; s++) {
        app.in.shift = true; app_sections_key(&app, s); app_sections_key(&app, s); app.in.shift = false;   // Shift + F twice: the section's first screen
        for (int k = 0; k < 4 && sec_shot[s][k]; k++) { app_sections_key(&app, k); idle(); shot(sec_shot[s][k]); }
    }
    app.in.shift = true; app_sections_key(&app, SEC_SYNTH); app.in.shift = false; app_sections_key(&app, 1); app_sections_key(&app, 1); idle(); shot("sec_synth_presets");   // SOUND again
    app.in.shift = true; app_sections_key(&app, SEC_PADS); app.in.shift = false; app_sections_key(&app, 0); idle(); shot("sec_pads_files");                                 // GRID again

    // the quick pages (ADR-065): a sound page half full, a kit page, and Mod + push's "ADD TO"
    app.in.shift = true; app_sections_key(&app, SEC_SYNTH); app.in.shift = false;
    qpage_add(&app.ui.qp_sound, 0, (ctl_target_t){MACRO_CFG, 0, CFGP_VOLUME});
    for (int id = 1, n = 1; id < 16 && n < 5; id++) {
        char name[24], val[24];
        const ctl_target_t t = {MACRO_MODULE, (uint8_t)id, 0};
        if (synth_ui_target_describe(&app.params, &app.seq, &app.rack, &t, name, sizeof name, val, sizeof val)) n += qpage_add(&app.ui.qp_sound, 0, t);
    }
    app.in.mod = true; app_sections_key(&app, 0); app.in.mod = false; idle(); shot("page_sound");
    qpage_ui_close(&app.ui);
    app.in.shift = true; app_sections_key(&app, SEC_PADS); app.in.shift = false;
    qpage_add(&app.ui.qp_kit, 0, (ctl_target_t){QP_KIND_PAD, 0, PADP_LEVEL});
    qpage_add(&app.ui.qp_kit, 0, (ctl_target_t){QP_KIND_PAD, 0, PADP_MODE});
    qpage_add(&app.ui.qp_kit, 0, (ctl_target_t){QP_KIND_PAD, 1, PADP_LEVEL});
    qpage_add(&app.ui.qp_kit, 0, (ctl_target_t){QP_KIND_PSEQ, 0, PSP_SWING});
    app.in.mod = true; app_sections_key(&app, 0); app.in.mod = false; idle(); shot("page_kit");
    app.ui.qp_latched = true; shot("page_kit_latched");
    app.ui.qp_latched = false;
    app.in.shift = true; app_sections_key(&app, 0); app.in.shift = false;
    app_sections_key(&app, 1); idle();
    for (int r = 1; r < 20; r++) { macro_t m; app.ui.row = r; if (synth_ui_target_at_cursor(&app.ui, &app.rack, &m) && m.prm == CFGP_VOLUME) break; }
    app_qpage_mod_push(&app); shot("page_add_to");

    // "+ add"'s two lists, and the map's "To a key"
    popup_cancel(&app.popup);
    app.in.mod = true; app_sections_key(&app, 1); app.in.mod = false; idle();
    app_qpage_event(&app, UI_LATCH); shot("page_add_groups");
    popup_confirm(&app.popup); popup_confirm(&app.popup);                 // the group's first value onto the page, then again: marked
    app.ui.qp_sel = app.ui.qp_sound.n[1]; app_qpage_event(&app, UI_LATCH); popup_confirm(&app.popup); shot("page_add_values");
    popup_cancel(&app.popup); popup_cancel(&app.popup);
    qpage_ui_close(&app.ui);
    app_list_open(&app, false);
    for (int k = 0; k < 30 && popup_modal(&app.popup); k++) popup_move(&app.popup, 1);
    shot("menu_to_key");

    // the F KEYS tab (ADR-066) and the steps layout's mark
    qpage_ui_close(&app.ui);
    popup_cancel(&app.popup);
    app.in.shift = true; app_sections_key(&app, 0); app.in.shift = false;
    go(SYNTH_GO_FKEYS); shot("fkeys_all");
    app.ui.fk_scope = 1 + SEC_SYNTH; app.ui.row = 5; shot("fkeys_synth");
    app.ui.row = 2 + SEC_LAYERS * SEC_SLOTS + 1; shot("fkeys_layouts");
    app_sections_push(&app); app.ui.row = 0; app_sections_key(&app, 0); app_sections_push(&app); idle(); shot("steps_layout");

    printf("%d screens in %s\n", n_shots, out_dir);
    return 0;
}
