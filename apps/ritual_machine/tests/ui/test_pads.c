// The Pads section (core/pads.h, scr_pads.c, app/app_pads.c; ADR-041 decisions 14-26): Shift + Menu, the Pads key layout, pad keys with Select /
// Mute / Shift / banks, the grid and the pad editor, the column knobs, pads.cfg, the LEDs.
#include "ui_test.h"
#include "core/led_roles.h"
#include <math.h>

extern int ui_stub_builds, ui_stub_pads_builds, ui_stub_pad_sets, ui_stub_pad_pushes, ui_stub_pad_releases, ui_stub_pads_stops, ui_stub_last_pad;
extern led_color_t ui_stub_led[CTL_COUNT];

#define SHIFT CTL_BTN_3
#define MENU  CTL_BTN_1
#define BACK  CTL_BTN_2
#define PAD_KEY(k)  CTL_KEY(1 + (k) / 4, (k) % 4)                  // the left 4 x 4 block, pad 1 top left
#define BANK_KEY(b) CTL_KEY(1, 4 + (b))
#define SELECT_KEY  CTL_KEY(2, 4)
#define MUTE_KEY    CTL_KEY(2, 5)
#define STOP_KEY    CTL_KEY(2, 7)

// Shift + Menu: the page list (ADR-044); the other mode in it.
static void shift_menu(void) { const bool pads = ui_app.section == SECTION_PADS; ev_press(SHIFT); ev_tap(MENU); ev_release(SHIFT); CHECK(ui_list_pick(pads ? "Synth" : "Pads")); }
static bool same_rgb(led_color_t a, led_color_t b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

// What the card holds: pads.cfg, padsfx.cfg.
static bool card_pads(pads_t *ps)  { static char b[STORAGE_FILE_MAX]; return storage_read(PADS_FILE, b, sizeof b) >= 0 && pads_from_text(ps, b); }
static bool card_pads_fx(rack_t *fx) { static char b[STORAGE_FILE_MAX]; return storage_read(PADS_FX_FILE, b, sizeof b) >= 0 && pads_fx_from_text(fx, b); }

TEST(pads_shift_menu_switches_the_section_and_the_keys) {
    ui_fresh();
    const int builds = ui_stub_builds, pads_builds = ui_stub_pads_builds;
    CHECK_EQ(keymap_get(1 * KEY_COLS).act, ACT_NOTE);
    shift_menu();
    CHECK_EQ(ui_app.section, SECTION_PADS);
    CHECK_EQ(ui_stub_pads_builds, pads_builds + 1);
    CHECK(!ui_app.ui.in_rack);                                           // Shift + Menu does not open the menu
    CHECK_STR(ui_app.popup.info.title, "PADS");
    CHECK(keymap_get(1 * KEY_COLS).act == ACT_PAD && keymap_get(1 * KEY_COLS).arg == 0);
    CHECK(keymap_get(4 * KEY_COLS + 3).act == ACT_PAD && keymap_get(4 * KEY_COLS + 3).arg == 15);
    CHECK_EQ(keymap_get(1 * KEY_COLS + 4).act, ACT_PAD_BANK);
    CHECK_EQ(keymap_get(0).act, ACT_SHIFT);                              // the function row stays
    ev_tap(MENU);                                                        // Menu alone does nothing here (settings: phase 6)
    CHECK(!ui_app.ui.in_rack);
    shift_menu();
    CHECK_EQ(ui_app.section, SECTION_SYNTH);
    CHECK_EQ(ui_stub_builds, builds + 1);                                // the synth comes back
    CHECK_EQ(keymap_get(1 * KEY_COLS).act, ACT_NOTE);
    CHECK_EQ(keymap_layout(), 0);                                        // the chosen layout was kept
}

TEST(pads_keys_play_select_mute_and_banks) {
    ui_fresh();
    snprintf(ui_app.pads.pad[0].file, PAD_NAME_MAX, "demo0");
    shift_menu();
    const int pushes = ui_stub_pad_pushes, releases = ui_stub_pad_releases, sets = ui_stub_pad_sets;
    ev_press(PAD_KEY(1));
    CHECK_EQ(ui_stub_pad_pushes, pushes + 1);
    CHECK_EQ(ui_stub_last_pad, 1);
    CHECK_EQ(ui_app.ui.pad_cur, 1);
    ev_release(PAD_KEY(1));
    CHECK_EQ(ui_stub_pad_releases, releases + 1);
    ev_press(SHIFT); ev_tap(PAD_KEY(2)); ev_release(SHIFT);              // Shift + pad: selects, no sound
    CHECK_EQ(ui_stub_pad_pushes, pushes + 1);
    CHECK_EQ(ui_app.ui.pad_cur, 2);
    CHECK(!ui_app.ui.pad_edit);
    ev_press(SELECT_KEY); ev_tap(PAD_KEY(3)); ev_release(SELECT_KEY);    // Select + pad: its editor, no sound
    CHECK_EQ(ui_stub_pad_pushes, pushes + 1);
    CHECK_EQ(ui_app.ui.pad_cur, 3);
    CHECK(ui_app.ui.pad_edit);
    ev_tap(BACK);
    ev_press(MUTE_KEY); ev_tap(PAD_KEY(0)); ev_release(MUTE_KEY);        // Mute + pad: toggles its mute, sent to the engine
    CHECK(ui_app.pads.pad[0].mute);
    CHECK_EQ(ui_stub_pad_sets, sets + 1);
    CHECK_EQ(ui_stub_pad_pushes, pushes + 1);
    ev_press(PAD_KEY(0));                                                // held across a bank change: its release still reaches pad 0
    ev_tap(BANK_KEY(1));
    CHECK_EQ(ui_app.ui.pad_bank, 1);
    ev_release(PAD_KEY(0));
    CHECK_EQ(ui_stub_pad_releases, releases + 2);
    CHECK(!(audio_pads_playing() & 1));
    ev_tap(PAD_KEY(0));                                                  // bank B: pad 17
    CHECK_EQ(ui_stub_last_pad, 16);
    const int stops = ui_stub_pads_stops;
    ev_tap(STOP_KEY);
    ev_press(SHIFT); ev_tap(BACK); ev_release(SHIFT);                    // Shift + Back: Stop all too (the 4-column boards)
    CHECK_EQ(ui_stub_pads_stops, stops + 2);
}

TEST(pads_grid_and_editor) {
    ui_fresh();
    shift_menu();
    ev_turn(CTL_ENC_A, 5);                                               // encoder A walks the pads of the bank
    CHECK_EQ(ui_app.ui.pad_cur, 5);
    ev_turn(CTL_ENC_B, 1);                                               // encoder B changes the bank
    CHECK_EQ(ui_app.ui.pad_bank, 1);
    ev_turn(CTL_ENC_B, -2);
    CHECK_EQ(ui_app.ui.pad_bank, 3);
    ev_tap(CTL_JOY_SW);                                                  // a push opens the pad's editor on its sample row
    CHECK(ui_app.ui.pad_edit);
    CHECK_EQ(ui_app.ui.pad_row, 1);
    const int sets = ui_stub_pad_sets, pad = 3 * PADS_PER_BANK + 5;
    ev_turn(CTL_ENC_B, 1);                                               // the sample row: the browser, on the library's root
    CHECK_EQ(ui_app.ui.br_open, BROWSE_PAD);
    ev_turn(CTL_ENC_A, 1);                                               // past the folder "kit": demo0
    ev_idle(30);                                                         // the highlight rests: the pad takes the file (its key plays it)
    CHECK_STR(ui_app.pads.pad[pad].file, "demo0");
    CHECK_EQ(ui_stub_pad_sets, sets + 1);
    ev_tap(BACK);                                                        // Back: nothing chosen, the pad is as it was
    CHECK(!ui_app.ui.br_open);
    CHECK_STR(ui_app.pads.pad[pad].file, "");
    ev_tap(CTL_JOY_SW);                                                  // a push on the row opens the browser too
    CHECK_EQ(ui_app.ui.br_open, BROWSE_PAD);
    ev_turn(CTL_ENC_A, 2);                                               // demo1 has loop points: they are loaded
    ev_tap(CTL_JOY_SW);                                                  // chosen, before the highlight rested
    CHECK(!ui_app.ui.br_open);
    CHECK_STR(ui_app.pads.pad[pad].file, "demo1");
    CHECK_EQ(ui_app.pads.pad[pad].loop, PAD_LOOP_FILE);
    ev_turn(CTL_ENC_B, 1);                                               // the browser again, on demo1; encoder B moves the highlight too
    ev_turn(CTL_ENC_B, 1);                                               // demo2 has no loop points: File goes
    ev_tap(CTL_JOY_SW);
    CHECK_STR(ui_app.pads.pad[pad].file, "demo2");
    CHECK_EQ(ui_app.pads.pad[pad].loop, PAD_LOOP_OFF);
    ev_turn(CTL_ENC_A, 4);                                               // Loop: Off -> Trim -> (no File here) Off
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui_app.pads.pad[pad].loop, PAD_LOOP_TRIM);
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui_app.pads.pad[pad].loop, PAD_LOOP_OFF);
    ev_turn(CTL_ENC_A, -4);
    ev_turn(CTL_ENC_A, 1);                                               // Mode
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui_app.pads.pad[pad].mode, PAD_GATE);
    CHECK_EQ(ui_app.ui.row, 0);                                          // the synth screens' focus was not touched
    ev_turn(CTL_ENC_A, -2);                                              // the header: encoder B steps the page (PLAY, TONE, CHOP)
    CHECK_EQ(ui_app.ui.pad_row, 0);
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui_app.ui.pad_page, 1);
    CHECK_EQ(ui_app.ui.pad_cur, 5);                                      // the pad stays (a pad key changes it)
    ev_tap(BACK);                                                        // Back: TONE -> PLAY -> the grid
    CHECK(ui_app.ui.pad_edit && ui_app.ui.pad_page == 0);
    ev_tap(BACK);
    CHECK(!ui_app.ui.pad_edit);
    ev_tap(MENU);
    CHECK_EQ(ui_app.section, SECTION_PADS);
}

TEST(pads_knobs_edit_the_selected_pad) {
    ui_fresh();
    snprintf(ui_app.pads.pad[0].file, PAD_NAME_MAX, "demo0");
    shift_menu();
    const int sets = ui_stub_pad_sets;
    ev_knob(CTL_COL_KNOB_0, INPUT_VALUE_MAX / 2);                         // Start: half of demo0's 96000 frames
    CHECK(ui_app.pads.pad[0].start >= 47500 && ui_app.pads.pad[0].start <= 48500);
    ev_knob(CTL_COL_KNOB_1, 0);                                          // End: never before Start
    CHECK_EQ(pad_end(&ui_app.pads.pad[0], 96000), ui_app.pads.pad[0].start + 2);
    ev_knob(CTL_COL_KNOB_2, INPUT_VALUE_MAX);                            // Tune
    CHECK_EQ(ui_app.pads.pad[0].tune, 24);
    ev_knob(CTL_COL_KNOB_3, 0);                                          // Cut
    CHECK_EQ(ui_app.pads.pad[0].cut, 0);
    CHECK_EQ(ui_stub_pad_sets, sets + 4);
    CHECK_STR(ui_app.popup.info.title, "A1 Cut");
}

TEST(pads_cfg_text_and_autosave) {
    pads_t a, b;
    pads_init(&a);
    pad_t *p = &a.pad[PADS_PER_BANK + 2];                                // B3
    snprintf(p->file, PAD_NAME_MAX, "kick 01");
    p->mode = PAD_TOGGLE; p->loop = PAD_LOOP_TRIM; p->start = 1200; p->end = 90000; p->lstart = 4800; p->xfade_ms = 40; p->xpost = 1; p->from = 1; p->tail_ms = 50; p->tune = -2; p->fine = 10;
    p->level = 70; p->pan = -10; p->cut = 60; p->res = 20; p->choke = 3; p->mute = 1;
    snprintf(a.pad[63].file, PAD_NAME_MAX, "snare");
    static char txt[STORAGE_FILE_MAX];
    pads_to_text(&a, txt, sizeof txt);
    CHECK(strstr(txt, "pad B3 mode toggle loop 1 start 1200 end 90000 lstart 4800 xfade 40 xpos post from loop tail 50 tune -2 fine 10 level 70 pan -10 cut 60 res 20 choke 3 mute 1 file kick 01\n") != NULL);
    CHECK(strstr(txt, "pad D16 file snare\n") != NULL);
    CHECK(strstr(txt, "pad A1") == NULL);                                // an empty default pad has no line
    pads_init(&b);
    CHECK(pads_from_text(&b, txt));
    CHECK(!memcmp(&a, &b, sizeof a));
    CHECK(!pads_from_text(&b, "layout user\n"));                         // not a pads file: kept

    ui_stub_ramcard(true);
    ui_fresh();
    shift_menu();
    ev_tap(CTL_JOY_SW);
    ev_turn(CTL_ENC_B, 1);                                               // the browser
    ev_turn(CTL_ENC_A, 1);
    ev_tap(CTL_JOY_SW);                                                  // A1 takes demo0
    ev_idle(400);                                                        // a few seconds of app steps: pads.cfg is written
    pads_init(&b);
    CHECK(card_pads(&b));
    CHECK_STR(b.pad[0].file, "demo0");
    ui_fresh();                                                          // power-on: the pads come back from the card
    CHECK_STR(ui_app.pads.pad[0].file, "demo0");
}

TEST(pads_leds_show_empty_loaded_playing_and_bank) {
    ui_fresh();
    snprintf(ui_app.pads.pad[0].file, PAD_NAME_MAX, "demo0");
    snprintf(ui_app.pads.pad[1].file, PAD_NAME_MAX, "demo1");
    ui_app.pads.pad[1].mute = 1;
    shift_menu();
    ev_press(PAD_KEY(0));                                                // a key event repaints at once
    ev_idle(1);
    CHECK(same_rgb(ui_stub_led[PAD_KEY(0)], led_role_rgb(LR_PAD, true)));       // sounding
    CHECK(same_rgb(ui_stub_led[PAD_KEY(1)], led_role_rgb(LR_BACK, false)));     // muted
    CHECK(same_rgb(ui_stub_led[PAD_KEY(2)], (led_color_t){0, 0, 0}));          // empty
    CHECK(same_rgb(ui_stub_led[BANK_KEY(0)], led_role_rgb(LR_BANK, true)));     // the bank shown
    CHECK(same_rgb(ui_stub_led[BANK_KEY(1)], led_role_rgb(LR_BANK, false)));
    ev_release(PAD_KEY(0));
    ev_idle(1);
    CHECK(same_rgb(ui_stub_led[PAD_KEY(0)], led_role_rgb(LR_PAD, false)));      // loaded, silent
}

extern int ui_stub_clock_bpm, ui_stub_clock_run, ui_stub_metronome;
#define TAP_KEY      CTL_KEY(3, 4)
#define CLICK_KEY    CTL_KEY(3, 5)
#define BPM_DN_KEY   CTL_KEY(3, 6)
#define BPM_UP_KEY   CTL_KEY(3, 7)

TEST(pads_play_runs_the_shared_clock) {
    ui_fresh();
    shift_menu();
    ev_idle(1);
    CHECK_EQ(ui_stub_clock_run, 0);
    ev_tap(CTL_PLAY);                                                    // Play in the Pads section: the clock, not the sequencer
    ev_idle(1);
    CHECK_EQ(ui_stub_clock_run, 1);
    CHECK(!ui_app.seq.running);
    CHECK_EQ(ui_stub_clock_bpm, ui_app.seq.bpm);                         // one tempo: the sequencer's
    ev_tap(CTL_PLAY);
    ev_idle(1);
    CHECK_EQ(ui_stub_clock_run, 0);
    ev_tap(CTL_PLAY);
    shift_menu();                                                        // leaving the section stops it
    ev_idle(1);
    CHECK_EQ(ui_stub_clock_run, 0);
    ev_tap(CTL_PLAY);                                                    // the synth: the sequencer, and the clock with it
    ev_idle(1);
    CHECK(ui_app.seq.running);
    CHECK_EQ(ui_stub_clock_run, 1);
}

TEST(pads_tempo_keys_tap_click_and_bindings) {
    ui_fresh();
    shift_menu();
    const int bpm = ui_app.seq.bpm;
    ev_tap(BPM_UP_KEY);
    CHECK_EQ(ui_app.seq.bpm, bpm + 1);
    ev_tap(BPM_DN_KEY); ev_tap(BPM_DN_KEY);
    CHECK_EQ(ui_app.seq.bpm, bpm - 1);
    CHECK(strcmp(ui_app.popup.info.title, "TEMPO") != 0);                // no popup: the Pads header shows the BPM
    ev_tap(CLICK_KEY);
    CHECK_EQ(ui_stub_metronome, 1);
    ev_tap(CLICK_KEY);
    CHECK_EQ(ui_stub_metronome, 0);
    // Shift + a pad bound to BPM +5 (a layer entry, MODIFIERS tab): the tempo moves, the pad does not play
    modifiers_set(MODL_SHIFT, PAD_KEY(0), (mod_entry_t){ME_ACTION, ACT_TEMPO, 5, {MACRO_NONE, 0, 0}});
    const int pushes = ui_stub_pad_pushes;
    ev_press(SHIFT); ev_tap(PAD_KEY(0)); ev_release(SHIFT);
    CHECK_EQ(ui_app.seq.bpm, bpm + 4);
    CHECK_EQ(ui_stub_pad_pushes, pushes);
    // an encoder with the "Tempo" step function (Mod + encoder B, say)
    CHECK(modifiers_fn_index(CTL_ENC_B, (mod_entry_t){ME_ACTION, ACT_TEMPO, 1, {MACRO_NONE, 0, 0}}) > 0);
    modifiers_set(MODL_SHIFT, CTL_ENC_B, (mod_entry_t){ME_ACTION, ACT_TEMPO, 1, {MACRO_NONE, 0, 0}});
    ev_press(SHIFT); ev_turn(CTL_ENC_B, -3); ev_release(SHIFT);
    CHECK_EQ(ui_app.seq.bpm, bpm + 1);
    ev_tap(TAP_KEY);                                                     // one tap: nothing yet
    CHECK_EQ(ui_app.seq.bpm, bpm + 1);
}

TEST(pads_tap_tempo_averages_the_last_taps) {
    seq_tap_t t;
    memset(&t, 0, sizeof t);
    CHECK_EQ(seq_tap(&t, 1000), 0);
    CHECK_EQ(seq_tap(&t, 1500), 120);
    CHECK_EQ(seq_tap(&t, 2000), 120);
    CHECK_EQ(seq_tap(&t, 2600), 113);                                    // 500 500 600 ms: 533 on average
    CHECK_EQ(seq_tap(&t, 6000), 0);                                      // a long pause starts again
    CHECK_EQ(seq_tap(&t, 6250), 240);                                    // clamped
}

TEST(pads_grid_setting_in_the_editor_and_the_file) {
    ui_fresh();
    shift_menu();
    ev_tap(CTL_JOY_SW);
    ev_turn(CTL_ENC_A, 6);                                               // Grid: Mode Strt End Loop Tail Grid (the loop rows are hidden)
    ev_turn(CTL_ENC_B, 3);                                               // Beat, 2 beats, a bar
    CHECK_EQ(ui_app.pads.pad[0].grid, PAD_GRID_BAR);
    static char txt[STORAGE_FILE_MAX];
    pads_to_text(&ui_app.pads, txt, sizeof txt);
    CHECK(strstr(txt, "pad A1 grid bar") != NULL);
    pads_t b;
    pads_init(&b);
    CHECK(pads_from_text(&b, txt));
    CHECK_EQ(b.pad[0].grid, PAD_GRID_BAR);
}

TEST(pads_loop_rows_show_while_the_pad_loops) {
    ui_fresh();
    snprintf(ui_app.pads.pad[0].file, PAD_NAME_MAX, "demo0");
    shift_menu();
    ev_tap(CTL_JOY_SW);                                                  // the editor of A1, on Smp
    ev_turn(CTL_ENC_A, 4);                                               // Loop
    ev_turn(CTL_ENC_B, 1);                                               // Trim: LStr and XFad appear
    CHECK_EQ(ui_app.pads.pad[0].loop, PAD_LOOP_TRIM);
    ev_turn(CTL_ENC_A, 1);
    CHECK_EQ(ui_app.ui.pad_row, 6);                                      // LStr (element 6)
    ev_turn(CTL_ENC_B, 3);                                               // 3 steps of 1/200 of 96000 frames
    CHECK_EQ(pad_lstart(&ui_app.pads.pad[0], 96000), 3 * 480);
    ev_turn(CTL_ENC_A, 1);                                               // XFad
    ev_turn(CTL_ENC_B, 2);
    CHECK_EQ(ui_app.pads.pad[0].xfade_ms, 10);
    ev_turn(CTL_ENC_A, 1);                                               // XPos (shown once there is a crossfade)
    CHECK_EQ(ui_app.ui.pad_row, 8);
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui_app.pads.pad[0].xpost, 1);
    ev_turn(CTL_ENC_A, 2);                                               // Tail, Grid
    ev_turn(CTL_ENC_B, 1);                                               // Beat: From appears in the right column
    CHECK_EQ(ui_app.pads.pad[0].grid, PAD_GRID_BEAT);
    ev_turn(CTL_ENC_A, 2);                                               // Sync, From
    CHECK_EQ(ui_app.ui.pad_row, pads_ui_row(0, PADP_FROM));
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui_app.pads.pad[0].from, 1);
}


TEST(pads_chop_equal_grid_transient_manual_and_apply) {
    ui_fresh();
    snprintf(ui_app.pads.pad[0].file, PAD_NAME_MAX, "demo0");               // 96000 frames at 48 kHz
    ui_app.pads.pad[0].level = 55;
    shift_menu();
    ev_tap(CTL_JOY_SW);                                                  // the editor of A1
    ev_press(SHIFT); ev_turn(CTL_ENC_A, 2); ev_release(SHIFT);           // Shift + encoder A = Page: TONE, CHOP
    CHECK_EQ(ui_app.ui.pad_page, 2);
    CHECK_EQ(ui_app.ui.chop.mode, CHOP_EQUAL);
    CHECK_EQ(ui_app.ui.chop.n_cuts, 3);                                  // Equal 4: 3 cuts
    CHECK_EQ(ui_app.ui.chop.cut[0], 24000);
    ui_app.ui.pad_row = 2;                                               // N: 8 slices
    ev_turn(CTL_ENC_B, 4);
    CHECK_EQ(ui_app.ui.chop.n_cuts, 7);
    ui_app.ui.pad_row = 1;                                               // Mode: Transients (the stub's scan: 2 strong, 2 faint)
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui_app.ui.chop.mode, CHOP_TRANSIENT);
    CHECK_EQ(ui_app.ui.chop.n_cuts, 2);
    CHECK(ui_app.ui.chop.cut[0] == 12000 && ui_app.ui.chop.cut[1] == 48000);
    ui_app.ui.pad_row = 2;                                               // more sensitive: the faint ones too
    ev_turn(CTL_ENC_B, 10);
    CHECK_EQ(ui_app.ui.chop.n_cuts, 4);
    ui_app.ui.pad_row = 1;                                               // Grid at 120 BPM, 1/4: a cut every 24000 frames
    ev_turn(CTL_ENC_B, 1);
    ui_app.seq.bpm = 120;
    ui_app.ui.pad_row = 2;
    ev_turn(CTL_ENC_B, 0);
    ev_turn(CTL_ENC_B, 1); ev_turn(CTL_ENC_B, -1);
    CHECK_EQ(ui_app.ui.chop.mode, CHOP_GRID);
    CHECK_EQ(ui_app.ui.chop.n_cuts, 3);
    CHECK_EQ(ui_app.ui.chop.cut[1], 48000);
    ui_app.ui.pad_row = 6;                                               // Del: becomes Manual, the selected (first) cut goes
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui_app.ui.chop.mode, CHOP_MANUAL);
    CHECK_EQ(ui_app.ui.chop.n_cuts, 2);
    ui_app.ui.pad_row = 3;                                               // Pos: move it 2 steps of 1/400 of the file to the right
    ev_turn(CTL_ENC_B, 2);
    CHECK_EQ(ui_app.ui.chop.cut[0], 48000 + 480);
    ui_app.ui.pad_row = 7;                                               // Chop to pads: asks, then A2.. get the slices
    ev_tap(CTL_JOY_SW);
    CHECK(popup_modal(&ui_app.popup));
    const int sets = ui_stub_pad_sets;
    ev_tap(CTL_JOY_LEFT);                                                // the joystick moves to Yes (No is the default) ...
    ev_tap(CTL_JOY_SW);                                                  // ... and answers
    CHECK(!popup_modal(&ui_app.popup));
    CHECK_EQ(ui_stub_pad_sets, sets + 3);
    const pad_t *s1 = &ui_app.pads.pad[1], *s3 = &ui_app.pads.pad[3];
    CHECK_STR(s1->file, "demo0");
    CHECK(s1->start == 0 && s1->end == 48480);
    CHECK(s3->start == 72000 && s3->end == 0);                           // the last slice runs to the file's end
    CHECK_EQ(s1->level, 55);                                             // the source pad's settings
}

TEST(pads_next_setting_and_file) {
    ui_fresh();
    shift_menu();
    ev_tap(CTL_JOY_SW);
    ui_app.ui.pad_row = pads_ui_row(0, PADP_NEXT);
    ev_turn(CTL_ENC_B, 4);
    CHECK_EQ(ui_app.pads.pad[0].next, PAD_NEXT_RIGHT);
    static char txt[STORAGE_FILE_MAX];
    pads_to_text(&ui_app.pads, txt, sizeof txt);
    CHECK(strstr(txt, "pad A1 next right") != NULL);
}

TEST(pads_poly_is_a_setting_kept_in_the_file) {
    pad_t p;
    pad_default(&p);
    char t[16];
    pad_param_format(&p, PADP_POLY, 0, 0, t, sizeof t);
    CHECK_STR(t, "Off");
    CHECK(pad_param_adjust(&p, PADP_POLY, 1, 0));
    CHECK_EQ(p.poly, 1);
    CHECK_STR(pad_param_label(PADP_POLY), "Poly");
    pad_default(&p);
    pad_parse(&p, "poly 1 file kick");
    CHECK_EQ(p.poly, 1);
    CHECK(pads_ui_row(0, PADP_POLY) > 0);
}

TEST(pads_note_repeat_is_a_rate_kept_in_the_file_and_sent_as_starts_a_beat) {
    pad_t p;
    pad_default(&p);
    char t[16];
    pad_param_format(&p, PADP_REPEAT, 0, 0, t, sizeof t);
    CHECK_STR(t, "Off");
    CHECK_STR(pad_param_label(PADP_REPEAT), "Rpt");
    CHECK(pad_param_adjust(&p, PADP_REPEAT, 1, 0));
    pad_param_format(&p, PADP_REPEAT, 0, 0, t, sizeof t);
    CHECK_STR(t, "1/4");
    for (int i = 0; i < 3; i++) pad_param_adjust(&p, PADP_REPEAT, 1, 0);
    pad_param_format(&p, PADP_REPEAT, 0, 0, t, sizeof t);
    CHECK_STR(t, "1/16");
    CHECK_EQ(pad_repeat_div(p.repeat), 4);
    CHECK_EQ(pad_repeat_div(PAD_REP_8T), 3);
    CHECK_EQ(pad_repeat_div(PAD_REP_OFF), 0);
    CHECK(pad_param_adjust(&p, PADP_REPEAT, -1, 0) && pad_param_adjust(&p, PADP_REPEAT, -1, 0) && pad_param_adjust(&p, PADP_REPEAT, -1, 0) && pad_param_adjust(&p, PADP_REPEAT, -1, 0));
    CHECK_EQ(p.repeat, PAD_REP_OFF);
    CHECK(pad_param_adjust(&p, PADP_REPEAT, -1, 0));                         // it wraps round
    CHECK_EQ(p.repeat, PAD_REP_32);
    pads_t ps;
    pads_init(&ps);
    ps.pad[3].repeat = PAD_REP_16T;
    static char txt[STORAGE_FILE_MAX];
    CHECK(pads_to_text(&ps, txt, sizeof txt) > 0 && strstr(txt, " repeat 16t") != NULL);
    pads_t back;
    pads_init(&back);
    CHECK(pads_from_text(&back, txt));
    CHECK_EQ(back.pad[3].repeat, PAD_REP_16T);
    CHECK_EQ(back.pad[2].repeat, PAD_REP_OFF);
    CHECK(pads_ui_row(1, PADP_REPEAT) >= 0);
}

TEST(pads_clear_empties_the_pad_after_asking) {
    ui_fresh();
    shift_menu();
    pad_t *p = &ui_app.pads.pad[0];
    snprintf(p->file, sizeof p->file, "Drums/kick");
    p->level = 50; p->mute = 1; p->loop = PAD_LOOP_TRIM;
    ev_tap(CTL_JOY_SW);                                                  // the editor
    const int clear = pads_ui_row(0, PADP_POLY) + 1;                     // (the last of PLAY)
    ui_app.ui.pad_row = clear;
    ev_tap(CTL_JOY_SW);
    CHECK(popup_modal(&ui_app.popup) && ui_app.popup.queue[0].kind == POPUP_ASK);
    CHECK_STR(ui_app.popup.queue[0].text, "Empty A1? Its sample stays in the library.");
    popup_confirm(&ui_app.popup);                                        // No is the focused one
    CHECK(!strcmp(p->file, "Drums/kick") && p->level == 50);
    ev_tap(CTL_JOY_SW);
    const int sets = ui_stub_pad_sets;
    ev_tap(CTL_JOY_LEFT);                                                // Yes (on the left)
    ev_tap(CTL_JOY_SW);
    CHECK(pad_empty(p) && p->level == 80 && !p->mute && p->loop == PAD_LOOP_OFF);
    CHECK(ui_stub_pad_sets > sets);                                      // the engine has it
    CHECK(popup_info_showing(&ui_app.popup) && !strcmp(ui_app.popup.info.text, "A1 is empty"));
    CHECK_EQ(ui_app.ui.pad_row, pads_ui_row(0, PADP_FILE));              // on the sample row: a push picks another
    ui_app.ui.pad_row = clear;                                           // an empty pad has no Clear
    ev_tap(CTL_JOY_SW);
    CHECK(!popup_modal(&ui_app.popup));
}

TEST(pads_chop_page_back_path_and_stop_popup) {
    ui_fresh();
    snprintf(ui_app.pads.pad[0].file, PAD_NAME_MAX, "demo0");
    shift_menu();
    ev_tap(CTL_JOY_SW);                                                  // the pad page
    ui_app.ui.pad_row = 0;                                               // the header: PLAY -> TONE -> CHOP
    ev_tap(CTL_JOY_RIGHT); ev_tap(CTL_JOY_RIGHT);
    CHECK_EQ(ui_app.ui.pad_page, 2);
    CHECK_EQ(ui_app.ui.chop.n_cuts, 3);
    ev_tap(BACK);                                                        // CHOP -> the pad page
    CHECK(ui_app.ui.pad_edit && ui_app.ui.pad_page == 0);
    ev_tap(BACK);                                                        // -> the grid
    CHECK(!ui_app.ui.pad_edit);
    ev_tap(STOP_KEY);                                                    // the Stop key says so, like Shift + Back
    CHECK_STR(ui_app.popup.info.text, "Stop all");
}


TEST(pads_snap_moves_the_trim_to_beats_sixteenths_attacks_and_zeros) {
    ui_fresh();
    snprintf(ui_app.pads.pad[0].file, PAD_NAME_MAX, "demo0");               // 96000 frames at 48 kHz
    ui_app.seq.bpm = 120;                                                // a beat = 24000 frames
    shift_menu();
    ev_tap(CTL_JOY_SW);
    pad_t *p = &ui_app.pads.pad[0];
    const int strt = pads_ui_row(0, PADP_START), snap = pads_ui_row(0, PADP_SNAP), end = pads_ui_row(0, PADP_END);
    ui_app.ui.pad_row = snap; ev_turn(CTL_ENC_B, 1);                      // Beat
    ui_app.ui.pad_row = strt; ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(p->start, 24000);
    ui_app.ui.pad_row = end; ev_turn(CTL_ENC_B, -1);                      // End counts from Start: 72000 (2 beats), then 48000
    CHECK_EQ(pad_end(p, 96000), 72000);
    ev_turn(CTL_ENC_B, -1);
    CHECK_EQ(pad_end(p, 96000), 48000);
    ui_app.ui.pad_row = snap; ev_turn(CTL_ENC_B, 1);                      // 1/16: a 16th note at the tempo, 6000 frames
    ui_app.ui.pad_row = strt; ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(p->start, 30000);
    ui_app.seq.bpm = 60;                                                 // the tempo halved: a 16th note = 12000 frames (not 1/16 of the file)
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(p->start, 36000);
    ev_turn(CTL_ENC_B, -1);
    CHECK_EQ(p->start, 24000);
    p->tune = -12;                                                       // an octave down plays the file half as fast: 6000 frames
    ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(p->start, 30000);
    p->tune = 0;
    ui_app.seq.bpm = 120;
    ui_app.ui.pad_row = snap; ev_turn(CTL_ENC_B, 1);                      // Attack (the stub's onsets: 12000 30000 48000 72000)
    ui_app.ui.pad_row = strt; ev_turn(CTL_ENC_B, -1);
    CHECK_EQ(p->start, 12000);
    ui_app.ui.pad_row = snap; ev_turn(CTL_ENC_B, 1);                      // Zero (the stub's: every 1000 frames)
    ui_app.ui.pad_row = strt; ev_turn(CTL_ENC_B, 1);                      // a step of 480, then the next crossing
    CHECK_EQ(p->start, 13000);
    ev_knob(CTL_COL_KNOB_0, 5);                                          // a knob: the nearest crossing to where it points
    CHECK_EQ(p->start % 1000, 0);
}

TEST(pads_sync_and_grid_units_in_the_file) {
    pads_t a, b;
    pads_init(&a);
    a.pad[0].sync = 1; a.pad[0].grid = PAD_GRID_3BAR; a.pad[0].snap = PAD_SNAP_ZERO;
    static char txt[STORAGE_FILE_MAX];
    pads_to_text(&a, txt, sizeof txt);
    CHECK(strstr(txt, " grid 3bar") && strstr(txt, " sync 1") && strstr(txt, " snap zero"));
    pads_init(&b);
    CHECK(pads_from_text(&b, txt));
    CHECK(!memcmp(&a, &b, sizeof a));
    CHECK_EQ(pad_grid_beats(PAD_GRID_BEAT), 1);
    CHECK_EQ(pad_grid_beats(PAD_GRID_2BEAT), 2);
    CHECK_EQ(pad_grid_beats(PAD_GRID_BAR), 4);
    CHECK_EQ(pad_grid_beats(PAD_GRID_8BAR), 32);
}


TEST(pads_cfg_line_ends_at_its_end) {
    static pads_t ps;
    pads_init(&ps);
    CHECK(pads_from_text(&ps, "pads\npad B7 mute 1\npad B8 level\npad C1 file\npad D16 tune 3 file zzrec\n"));
    CHECK_STR(ps.pad[22].file, "");                                      // B7: a muted pad does not take a later pad's sample
    CHECK_EQ(ps.pad[22].mute, 1);
    CHECK_EQ(ps.pad[22].tune, 0);
    CHECK_STR(ps.pad[23].file, "");                                      // ... nor does a line that stops after a key
    CHECK_EQ(ps.pad[23].mute, 0);
    CHECK_STR(ps.pad[32].file, "");
    CHECK_STR(ps.pad[63].file, "zzrec");
    CHECK_EQ(ps.pad[63].tune, 3);
}


#include "core/history.h"
extern int ui_stub_renders, ui_stub_render_op, ui_stub_render_amount, ui_stub_render_amount2, ui_stub_removed;
extern char ui_stub_render_src[AUDIO_NAME_MAX], ui_stub_removed_last[96];

TEST(history_tree_names_undo_and_redo) {
    history_t h;
    history_init(&h);
    char n[HISTORY_NAME], r[HISTORY_NAME];
    history_new_name(&h, "kick", n);
    CHECK_STR(n, "kick~1");
    CHECK(history_add(&h, "kick~1", "kick", "Norm -0.3dB"));
    CHECK(history_add(&h, "kick~2", "kick~1", "Reverse"));
    CHECK(history_add(&h, "kick~3", "kick~1", "Gain +6.0dB"));         // a branch from ~1
    history_new_name(&h, "kick", n);
    CHECK_STR(n, "kick~4");
    history_root(&h, "kick~3", r);
    CHECK_STR(r, "kick");
    history_parent(&h, "kick~2", n);
    CHECK_STR(n, "kick~1");
    history_newest_child(&h, "kick~1", n);                               // Redo from ~1: the newest branch
    CHECK_STR(n, "kick~3");
    history_newest_child(&h, "kick~3", n);
    CHECK_STR(n, "");
    static char txt[STORAGE_FILE_MAX];
    history_to_text(&h, txt, sizeof txt);
    CHECK(strstr(txt, "|~3|~1|") && strstr(txt, "|~1|kick|"));           // a version is "~n" in the file, the root by its name
    static history_t b;
    history_init(&b);
    CHECK(history_from_text(&b, txt));
    CHECK_STR(b.stem, "kick");
    CHECK(b.n == 3 && !strcmp(b.v[1].what, "Reverse") && !strcmp(b.v[2].name, "kick~3") && !strcmp(b.v[2].parent, "kick~1"));
    CHECK(!history_add(&b, "snare~1", "snare", "Gain"));                 // one sample's history: no other's versions
}

TEST(history_stems_and_long_names) {
    char s[HISTORY_STEM];
    history_stem("kick~12", s);                       CHECK_STR(s, "kick");
    history_stem("Drums/kick 01~3", s);               CHECK_STR(s, "Drums/kick 01");
    history_stem("kick", s);                          CHECK_STR(s, "kick");
    history_stem("a~b", s);                           CHECK_STR(s, "a~b");        // not a version's name
    const char *const longest = "0123456789012345678901234567890123456789ABCDEFG";   // 47 characters
    history_stem(longest, s);
    CHECK_EQ((int)strlen(s), HISTORY_STEM - 1);
    static history_t h, b;                            // its versions carry the cut name, the root stays whole
    history_init(&h);
    char n[HISTORY_NAME], r[HISTORY_NAME];
    history_new_name(&h, longest, n);
    CHECK(history_add(&h, n, longest, "Gain"));
    static char txt[STORAGE_FILE_MAX];
    history_to_text(&h, txt, sizeof txt);
    history_init(&b);
    CHECK(history_from_text(&b, txt));
    history_root(&b, n, r);
    CHECK_STR(r, longest);
}

TEST(history_is_one_file_a_sample_and_reads_the_old_one) {
    ui_stub_ramcard(false); ui_stub_ramcard(true);                       // an empty card
    ui_fresh();
    static const char old[] = "history 7\nv 6 |demo0~1|demo0| 1 2 3 4 5 6 Norm\nv 7 |demo1~1|demo1| 0 0 0 0 0 0 Reverse\n";
    CHECK(storage_write(HISTORY_OLD_FILE, old, (int)strlen(old)));       // history.cfg: every sample's in one file
    static history_t h;
    history_init(&h);
    history_open(&h, "demo0~1");
    CHECK(h.n == 1 && h.seq == 7 && !strcmp(h.v[0].name, "demo0~1") && h.v[0].ptrim[1] == 2);
    CHECK(history_add(&h, "demo0~2", "demo0~1", "Gain"));
    CHECK(history_save(&h));                                             // now it has its own file ...
    history_close(&h);
    history_open(&h, "demo0");
    CHECK(h.n == 2 && h.seq == 8);
    history_open(&h, "demo1");                                           // ... and the other one still comes from the old
    CHECK(h.n == 1 && !strcmp(h.v[0].name, "demo1~1"));
    history_open(&h, "demo2");
    CHECK_EQ(h.n, 0);
}

TEST(history_is_full_before_its_file_is) {
    static history_t h;
    history_init(&h);
    char n[HISTORY_NAME], prev[HISTORY_NAME] = "kick";
    const uint32_t trim[3] = {123456, 2345678, 345678};
    int k = 0;
    for (; k < HISTORY_MAX + 1 && history_room(&h); k++) {
        history_new_name(&h, "kick", n);
        CHECK(history_add(&h, n, prev, "Stretch 150%"));
        history_set_trim(&h, n, trim, trim);
        snprintf(prev, sizeof prev, "%s", n);
    }
    CHECK_EQ(k, HISTORY_MAX);                                            // short names: the table is the limit
    static char txt[STORAGE_FILE_MAX];
    CHECK(history_to_text(&h, txt, sizeof txt) < STORAGE_FILE_MAX - 1);
    // a 47-character root is written whole as a parent: a long history of its branches meets the file's size first
    const char *const longest = "0123456789012345678901234567890123456789ABCDEFG";
    history_init(&h);
    const uint32_t far[3] = {4000000000u, 4000000000u, 4000000000u};
    for (k = 0; k < HISTORY_MAX + 1 && history_room(&h); k++) {
        history_new_name(&h, longest, n);
        CHECK(history_add(&h, n, longest, "Stretch 150%"));
        history_set_trim(&h, n, far, far);
    }
    CHECK(k > 20 && k < HISTORY_MAX);
    CHECK(history_to_text(&h, txt, sizeof txt) < STORAGE_FILE_MAX - 1);  // ... and it is never cut
}

// ADR-067: the Sampler's Edit button opens the same page on the Sampler's file; the new version and Undo go to the Sampler.
TEST(a_samplers_edit_button_opens_the_edit_page_on_its_file) {
    ui_stub_ramcard(false);
    ui_stub_ramcard(true);
    ui_fresh();
    synth_ui_t *ui = &ui_app.ui;
    rack_t *r = &ui_app.rack;
    CHECK(rack_insert(r, r->count, MOD_SAMPLER));
    const int sm = r->count - 1;
    r->slot[sm].v[MP_SM_FILE] = 1;                                       // demo0
    synth_ui_rebuild_pages(ui, r);
    CHECK(ui_open_node_row(sm, PRM_EDIT) > 0);
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui->smp_ed, r->slot[sm].id + 1);
    CHECK_STR(ui->smp_pad.file, "demo0");
    const int renders = ui_stub_renders, pads_before = ui_stub_pad_sets;
    ui->smp_ed_row = 4;                                                  // Apply (Normalize)
    ev_tap(CTL_JOY_SW);
    ev_idle(3);
    CHECK_EQ(ui_stub_renders, renders + 1);
    CHECK_STR(ui_stub_render_src, "demo0");
    CHECK_STR(ui->smp_pad.file, "demo0~1");
    audio_sample_info_t in;
    CHECK(audio_sample_info((int)r->slot[sm].v[MP_SM_FILE] - 1, &in));
    CHECK_STR(in.name, "demo0~1");                                       // the Sampler plays the new version
    CHECK_EQ(ui_stub_pad_sets, pads_before);                             // no pad was touched
    CHECK(pad_empty(&ui_app.pads.pad[0]));
    ui->smp_ed_row = 6; ev_tap(CTL_JOY_SW);                              // Undo
    CHECK(audio_sample_info((int)r->slot[sm].v[MP_SM_FILE] - 1, &in));
    CHECK_STR(in.name, "demo0");
    ev_tap(CTL_BTN_2);                                                   // Back: the node page again
    CHECK(!ui->smp_ed);
    CHECK_EQ(ui->map_at, sm + 1);
    // no file: it says so
    r->slot[sm].v[MP_SM_FILE] = 0;
    ev_tap(CTL_JOY_SW);
    CHECK(!ui->smp_ed);
    CHECK_STR(ui_app.popup.info.text, "No sample on this Sampler");
    ui_stub_ramcard(false);
}

TEST(pads_edit_page_renders_a_version_and_undo_goes_back) {
    ui_stub_ramcard(true);
    ui_fresh();
    snprintf(ui_app.pads.pad[0].file, PAD_NAME_MAX, "demo0");
    shift_menu();
    ev_tap(CTL_JOY_SW);
    ui_app.ui.pad_row = 0;
    ev_tap(CTL_JOY_LEFT);                                                // the header: PLAY <- EDIT
    CHECK_EQ(ui_app.ui.pad_page, 3);
    const int renders = ui_stub_renders;
    ui_app.ui.pad_row = 4;                                               // Apply (Normalize to -0.3 dB by default)
    ev_tap(CTL_JOY_SW);
    ev_idle(3);                                                          // rendered, listed, adopted
    CHECK_EQ(ui_stub_renders, renders + 1);
    CHECK_EQ(ui_stub_render_op, 0);
    CHECK_EQ(ui_stub_render_amount, -3);
    CHECK_STR(ui_stub_render_src, "demo0");
    CHECK_STR(ui_app.pads.pad[0].file, "demo0~1");                       // the pad plays the new version
    CHECK_EQ(ui_app.history.n, 1);
    CHECK_STR(ui_app.history.v[0].what, "Norm -0.3dB");
    CHECK_EQ(ui_app.ui.render_pct, -1);
    ui_app.ui.pad_row = 1; ev_turn(CTL_ENC_B, 6);                         // Op: Reverse
    CHECK_STR(pads_ui_op_name(ui_app.ui.edit_op), "Reverse");
    ui_app.pads.pad[0].start = 5000;
    ui_app.ui.pad_row = 4; ev_tap(CTL_JOY_SW); ev_idle(3);
    CHECK_STR(ui_app.pads.pad[0].file, "demo0~2");
    CHECK_EQ(ui_app.pads.pad[0].start, 0);                               // reversed: the old trim means nothing
    ui_app.ui.pad_row = 6; ev_tap(CTL_JOY_SW);                           // Undo: the parent
    CHECK_STR(ui_app.pads.pad[0].file, "demo0~1");
    ev_tap(CTL_JOY_SW);
    CHECK_STR(ui_app.pads.pad[0].file, "demo0");
    ui_app.ui.pad_row = 7; ev_tap(CTL_JOY_SW);                           // Redo: the newest child
    CHECK_STR(ui_app.pads.pad[0].file, "demo0~1");
    ui_app.ui.pad_row = 5; ev_turn(CTL_ENC_B, 1);                         // Ver: the next version
    CHECK_STR(ui_app.pads.pad[0].file, "demo0~2");
    static history_t h;                                                  // demo0.hist was written
    history_init(&h);
    history_open(&h, "demo0");
    CHECK_EQ(h.n, 2);
    ev_tap(BACK);                                                        // the Smp row does not offer the versions
    ui_app.ui.pad_row = 1;
    ev_turn(CTL_ENC_B, 1);
    CHECK(strchr(ui_app.pads.pad[0].file, '~') == NULL);
}

void app_sample_to_rack(app_t *app, const char *file);                // (app_internal.h)

TEST(pads_edit_page_edit_in_rack_puts_the_sample_on_a_sampler_of_a_minimal_sound) {
    ui_stub_ramcard(false); ui_stub_ramcard(true);
    ui_fresh();
    snprintf(ui_app.pads.pad[0].file, PAD_NAME_MAX, "demo0");
    shift_menu();
    ev_tap(CTL_JOY_SW);
    ui_app.ui.pad_row = 0;
    ev_tap(CTL_JOY_LEFT);                                                // the header: PLAY <- EDIT
    CHECK_EQ(ui_app.ui.pad_page, 3);
    CHECK((ui_app.section == SECTION_PADS));
    ui_app.ui.pad_row = 8;                                               // Edit in rack (after Redo)
    const int count = ui_app.rack.count;
    ev_tap(CTL_JOY_SW);
    CHECK(popup_modal(&ui_app.popup));                                   // the sound that plays is not saved: asked first
    CHECK_EQ(ui_app.rack.count, count);
    ev_tap(CTL_JOY_RIGHT);                                               // No
    ev_tap(CTL_JOY_SW);
    CHECK((ui_app.section == SECTION_PADS) && ui_app.rack.count == count);
    ui_app.ui.pad_row = 8;
    ev_tap(CTL_JOY_SW);
    ev_tap(CTL_JOY_LEFT);                                                // Yes
    ev_tap(CTL_JOY_SW);
    ev_idle(3);
    rack_t *r = &ui_app.rack;
    CHECK(!(ui_app.section == SECTION_PADS));                                            // the synth, on the rack's map
    CHECK_EQ(r->count, 4);                                               // the Sampler, a filter, the amp (Gain and its Env)
    CHECK_EQ(r->slot[0].type, MOD_SAMPLER);
    CHECK_EQ(r->slot[1].type, MOD_FILTER);
    CHECK_EQ(r->slot[2].type, MOD_GAIN);
    CHECK_EQ(r->slot[3].type, MOD_ENV);
    CHECK(rack_audio_cable(r, 0, 1, 0) >= 0 && rack_audio_cable(r, 1, 2, 0) >= 0 && rack_audio_cable(r, 2, RACK_OUT, 0) >= 0);
    audio_sample_info_t in;
    CHECK(audio_sample_info((int)r->slot[0].v[MP_SM_FILE] - 1, &in));
    CHECK_STR(in.name, "demo0");                                         // no browsing for it
    CHECK(ui_app.ui.in_rack && ui_app.ui.row == 1);
    CHECK_STR(ui_app.pads.pad[0].file, "demo0");                         // the pad is as it was
    // such a sound already: another sample goes on its Sampler with no question, and what was set on the filter stays
    r->slot[1].v[MP_FL_CUT] = 1234;
    app_sample_to_rack(&ui_app, "demo0");
    CHECK(!popup_modal(&ui_app.popup));
    CHECK_EQ(r->count, 4);
    CHECK(r->slot[1].v[MP_FL_CUT] > 1233.5f && r->slot[1].v[MP_FL_CUT] < 1234.5f);
    ui_stub_ramcard(false);
}

TEST(pads_edit_undo_reaches_a_version_the_catalog_does_not_hold) {
    ui_stub_ramcard(false); ui_stub_ramcard(true);
    ui_fresh();
    static const char hist[] = "history 1 demo1\nv 1 |demo1|kit/snare| 0 0 0 0 0 0 Norm\n";   // demo1 came from a file nothing has loaded
    CHECK(storage_write(STORAGE_DIR_SAMPLES "/demo1.hist", hist, (int)strlen(hist)));
    snprintf(ui_app.pads.pad[0].file, PAD_NAME_MAX, "demo1");
    shift_menu();
    ev_tap(CTL_JOY_SW);
    ui_app.ui.pad_page = 3;
    ev_idle(1);
    CHECK(audio_sample_find("kit/snare") < 0);                           // as after a restart: only the files in use are loaded
    ui_app.ui.pad_row = 6; ev_tap(CTL_JOY_SW); ev_idle(3);               // Undo
    CHECK_STR(ui_app.pads.pad[0].file, "kit/snare");
    CHECK(audio_sample_find("kit/snare") >= 0);                          // ... and it was read
}

TEST(pads_edit_deletes_no_version_and_says_when_the_history_is_full) {
    ui_stub_ramcard(false); ui_stub_ramcard(true);
    ui_fresh();
    snprintf(ui_app.pads.pad[0].file, PAD_NAME_MAX, "demo0");
    shift_menu();
    ev_tap(CTL_JOY_SW);
    ui_app.ui.pad_page = 3;
    const int removed = ui_stub_removed;
    for (int k = 0; k < 10; k++) { ui_app.ui.pad_row = 4; ev_tap(CTL_JOY_SW); ev_idle(3); }
    CHECK_STR(ui_app.pads.pad[0].file, "demo0~10");
    CHECK_EQ(ui_app.history.n, 10);                                     // every one of them (ADR-068)
    CHECK_EQ(ui_stub_removed, removed);
    while (history_room(&ui_app.history)) {                               // the table filled by hand: stub renders are slow
        char n[HISTORY_NAME];
        history_new_name(&ui_app.history, "demo0", n);
        CHECK(history_add(&ui_app.history, n, "demo0", "Gain"));
    }
    const int renders = ui_stub_renders;
    ui_app.ui.pad_row = 4; ev_tap(CTL_JOY_SW); ev_idle(3);
    CHECK_EQ(ui_stub_renders, renders);                                  // refused, and said so
    CHECK_STR(ui_app.pads.pad[0].file, "demo0~10");
    CHECK(popup_info_showing(&ui_app.popup));
}

TEST(pads_grid_chop_pads_the_sample_to_whole_grid_units) {
    ui_fresh();
    snprintf(ui_app.pads.pad[0].file, PAD_NAME_MAX, "demo0");               // 96000 frames = 2 s
    ui_app.seq.bpm = 100;                                                // a beat = 28800 frames: 2 s is 3.33 beats
    shift_menu();
    ev_tap(CTL_JOY_SW);
    ui_app.ui.pad_page = 2;                                              // CHOP
    ui_app.ui.pad_row = 1; ev_turn(CTL_ENC_B, 2);                         // Mode: Grid (1/4 note)
    CHECK_EQ(ui_app.ui.chop.mode, CHOP_GRID);
    const int renders = ui_stub_renders;
    ui_app.ui.pad_row = 7; ev_tap(CTL_JOY_SW);                           // Chop to pads
    ev_tap(CTL_JOY_LEFT); ev_tap(CTL_JOY_SW);                            // Yes
    ev_idle(3);
    CHECK_EQ(ui_stub_renders, renders + 1);                              // a padded version: 4 beats = 115200 frames
    CHECK_EQ(ui_stub_render_op, 7);
    CHECK_EQ(ui_stub_render_amount, 115200);
    CHECK_STR(ui_app.pads.pad[0].file, "demo0~1");
    const pad_t *s1 = &ui_app.pads.pad[1], *s4 = &ui_app.pads.pad[4];
    CHECK_STR(s1->file, "demo0~1");                                      // 4 slices of one beat on A2..A5
    CHECK(s1->start == 0 && s1->end == 28800);
    CHECK(s4->start == 86400 && s4->end == 0);
    CHECK(pad_empty(&ui_app.pads.pad[5]));
    // a trim that the file can fill: End moves to the grid line, no render
    ui_fresh();
    snprintf(ui_app.pads.pad[0].file, PAD_NAME_MAX, "demo0");
    ui_app.seq.bpm = 120;                                                // a beat = 24000
    ui_app.pads.pad[0].end = 40000;
    shift_menu();
    ev_tap(CTL_JOY_SW);
    ui_app.ui.pad_page = 2;
    ui_app.ui.pad_row = 1; ev_turn(CTL_ENC_B, 2);
    const int r2 = ui_stub_renders;
    ui_app.ui.pad_row = 7; ev_tap(CTL_JOY_SW);
    ev_tap(CTL_JOY_LEFT); ev_tap(CTL_JOY_SW);
    ev_idle(2);
    CHECK_EQ(ui_stub_renders, r2);
    CHECK_EQ(ui_app.pads.pad[2].end, 48000);                             // the second slice ends on the beat, with the file's own audio
}

// The EDIT page's Apply on pad A1 with operation `op` and amount `amt` (the stub renders at once).
static void edit_apply(int op, int32_t amt) {
    ui_app.ui.pad_page = 3;
    ui_app.ui.edit_op = (uint8_t)op;
    ui_app.ui.edit_amt[op] = amt;
    ui_app.ui.pad_row = 4;
    ev_tap(CTL_JOY_SW);
    ev_idle(3);
}

TEST(pads_edit_stretch_pitch_speed_and_the_trim_points_follow) {
    ui_stub_ramcard(false); ui_stub_ramcard(true);                       // an empty card
    ui_fresh();
    pad_t *p = &ui_app.pads.pad[0];
    snprintf(p->file, PAD_NAME_MAX, "demo0");                            // 96000 frames at 48 kHz = 2 s
    p->start = 10000; p->end = 40000; p->lstart = 20000;
    shift_menu();
    ev_tap(CTL_JOY_SW);
    ui_app.ui.pad_page = 3;
    ui_app.ui.pad_row = 1; ev_turn(CTL_ENC_B, 8);                         // Op: the 9th is Stretch
    CHECK_STR(pads_ui_op_name(ui_app.ui.edit_op), "Stretch");
    ui_app.ui.pad_row = 2; ev_turn(CTL_ENC_B, 1);                         // its amount: 100 % -> 105 %
    CHECK_EQ(ui_app.ui.edit_amt[EDIT_STRETCH], 105);
    const int renders = ui_stub_renders;
    edit_apply(EDIT_STRETCH, 100);                                       // 100 %: nothing to do, no file written
    CHECK_EQ(ui_stub_renders, renders);
    CHECK_STR(p->file, "demo0");
    edit_apply(EDIT_STRETCH, 150);
    CHECK_EQ(ui_stub_renders, renders + 1);
    CHECK_EQ(ui_stub_render_op, PROC_STRETCH);
    CHECK_EQ(ui_stub_render_amount, 1500000);
    CHECK_STR(p->file, "demo0~1");
    CHECK_STR(ui_app.history.v[0].what, "Stretch 150%");
    CHECK(p->start == 15000 && p->end == 60000 && p->lstart == 30000);   // the trim points went with the audio
    edit_apply(EDIT_SPEED, 200);                                         // twice the speed: half the length
    CHECK_EQ(ui_stub_render_op, PROC_RESAMPLE);
    CHECK_EQ(ui_stub_render_amount, 500000);
    CHECK(p->start == 7500 && p->end == 30000 && p->lstart == 15000);
    CHECK_STR(ui_app.history.v[1].what, "Speed 200%");
    edit_apply(EDIT_PITCH, -350);                                        // the length stays, the points too
    CHECK_EQ(ui_stub_render_op, PROC_PITCH);
    CHECK_EQ(ui_stub_render_amount, -350);
    CHECK(p->start == 7500 && p->end == 30000);
    CHECK_STR(ui_app.history.v[2].what, "Pitch -3.50st");
    CHECK_STR(p->file, "demo0~3");
    edit_apply(EDIT_PITCH, 0);                                           // 0 cents: nothing
    CHECK_STR(p->file, "demo0~3");
}

TEST(pads_edit_fit_makes_the_loop_last_whole_beats) {
    ui_stub_ramcard(false); ui_stub_ramcard(true);                       // an empty card
    ui_fresh();
    pad_t *p = &ui_app.pads.pad[0];
    snprintf(p->file, PAD_NAME_MAX, "demo0");                            // 2 s
    ui_app.seq.bpm = 120;                                                // a beat = 24000 frames
    shift_menu();
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(pad_fit_ppm(96000, 48000, 4, 120), 1000000u);
    CHECK_EQ(pad_fit_ppm(96000, 48000, 5, 120), 1250000u);
    CHECK_EQ(pad_fit_ppm(96000, 44100, 4, 120), 918750u);                // (at the file's own rate: 4 beats = 88200 of its frames)
    const int renders = ui_stub_renders;
    edit_apply(EDIT_FIT, 4);                                             // 2 s are 4 beats already
    CHECK_EQ(ui_stub_renders, renders);
    edit_apply(EDIT_FIT, 128);                                           // 64 s out of 2: refused
    CHECK_EQ(ui_stub_renders, renders);
    edit_apply(EDIT_FIT, 5);                                             // the whole pad to 5 beats
    CHECK_EQ(ui_stub_render_op, PROC_STRETCH);
    CHECK_EQ(ui_stub_render_amount, 1250000);
    CHECK_STR(ui_app.history.v[0].what, "Fit 5b@120");
    // a looping pad: the loop (loop start .. End) is what must fit, the lead-in before it stretches along
    ui_stub_ramcard(false); ui_stub_ramcard(true);                       // (an empty card again: no history)
    ui_fresh();
    p = &ui_app.pads.pad[0];
    snprintf(p->file, PAD_NAME_MAX, "demo0");
    ui_app.seq.bpm = 100;                                                // a beat = 28800 frames
    p->loop = PAD_LOOP_TRIM; p->lstart = 36000; p->end = 90000;           // a loop of 54000 frames
    shift_menu();
    ev_tap(CTL_JOY_SW);
    edit_apply(EDIT_FIT_SPEED, 2);                                       // to 2 beats = 57600 frames, by the speed
    CHECK_EQ(ui_stub_render_op, PROC_RESAMPLE);
    CHECK_EQ(ui_stub_render_amount, 1066667);
    CHECK_STR(ui_app.history.v[0].what, "FitSpd 2b@100");
    audio_sample_info_t in;
    bool found = false;
    for (int i = 0; i < audio_sample_count() && !found; i++) found = audio_sample_info(i, &in) && !strcmp(in.name, p->file);
    CHECK(found);
    const uint32_t loop = pad_end(p, in.frames) - pad_lstart(p, in.frames);
    CHECK(loop >= 57599 && loop <= 57601);                               // the loop is 2 beats long now
}

TEST(pads_edit_crop_and_undo_puts_the_trim_points_back) {
    ui_stub_ramcard(false); ui_stub_ramcard(true);                       // an empty card
    ui_fresh();
    pad_t *p = &ui_app.pads.pad[0];
    snprintf(p->file, PAD_NAME_MAX, "demo0");                            // 96000 frames
    shift_menu();
    ev_tap(CTL_JOY_SW);
    const int renders = ui_stub_renders;
    edit_apply(EDIT_CROP, 0);                                            // not trimmed: nothing to crop
    CHECK_EQ(ui_stub_renders, renders);
    p->start = 10000; p->end = 40000; p->lstart = 20000;
    edit_apply(EDIT_CROP, 0);
    CHECK_EQ(ui_stub_render_op, PROC_CROP);
    CHECK(ui_stub_render_amount == 10000 && ui_stub_render_amount2 == 40000);
    CHECK_STR(p->file, "demo0~1");
    CHECK_STR(ui_app.history.v[0].what, "Crop");
    CHECK(p->start == 0 && p->end == 0 && p->lstart == 10000);           // the new file is the old region; the loop start moved with it
    edit_apply(EDIT_STRETCH, 200);                                       // twice as long
    CHECK_STR(p->file, "demo0~2");
    CHECK_EQ(p->lstart, 20000u);
    ui_app.ui.pad_row = 6; ev_tap(CTL_JOY_SW);                           // Undo: the crop, with its own loop start
    CHECK_STR(p->file, "demo0~1");
    CHECK(p->start == 0 && p->end == 0 && p->lstart == 10000);
    ev_tap(CTL_JOY_SW);                                                  // Undo: the original, trimmed as it was
    CHECK_STR(p->file, "demo0");
    CHECK(p->start == 10000 && p->end == 40000 && p->lstart == 20000);
    ui_app.ui.pad_row = 7; ev_tap(CTL_JOY_SW);                           // Redo
    CHECK_STR(p->file, "demo0~1");
    CHECK(p->start == 0 && p->end == 0 && p->lstart == 10000);
    ui_app.ui.pad_row = 5; ev_turn(CTL_ENC_B, 1);                         // Ver: on to the stretched one
    CHECK_STR(p->file, "demo0~2");
    CHECK_EQ(p->lstart, 20000u);
    ev_turn(CTL_ENC_B, 1);                                               // Ver wraps to the original: two steps up the chain
    CHECK_STR(p->file, "demo0");
    CHECK(p->start == 10000 && p->end == 40000 && p->lstart == 20000);
    static history_t h;                                                  // and the card remembers them
    history_init(&h);
    history_open(&h, "demo0");
    CHECK_EQ(h.n, 2);
    CHECK(h.v[0].ptrim[0] == 10000 && h.v[0].ptrim[1] == 40000 && h.v[0].ctrim[2] == 10000);
    CHECK_STR(h.v[1].what, "Stretch 200%");
}

TEST(pads_edit_color_operations_and_their_amounts) {
    ui_stub_ramcard(false); ui_stub_ramcard(true);
    ui_fresh();
    pad_t *p = &ui_app.pads.pad[0];
    snprintf(p->file, PAD_NAME_MAX, "demo0");
    shift_menu();
    ev_tap(CTL_JOY_SW);
    char t[16];
    CHECK_STR(pads_ui_op_name(EDIT_RATE), "Lo-fi rate");
    pads_ui_op_amount(EDIT_RATE, ui_app.ui.edit_amt[EDIT_RATE], t, sizeof t);
    CHECK_STR(t, "12000Hz");
    edit_apply(EDIT_RATE, 8000);
    CHECK(ui_stub_render_op == PROC_DECIMATE && ui_stub_render_amount == 8000);
    CHECK_STR(ui_app.history.v[0].what, "Rate 8000Hz");
    edit_apply(EDIT_BITS, 8);
    CHECK(ui_stub_render_op == PROC_BITS && ui_stub_render_amount == 8);
    CHECK_STR(ui_app.history.v[1].what, "Bits 8");
    edit_apply(EDIT_DRIVE, 120);
    CHECK(ui_stub_render_op == PROC_DRIVE && ui_stub_render_amount == 120);
    CHECK_STR(ui_app.history.v[2].what, "Drive +12.0dB");
    edit_apply(EDIT_LOWPASS, 4000);
    CHECK(ui_stub_render_op == PROC_LOWPASS && ui_stub_render_amount == 4000);
    CHECK_STR(ui_app.history.v[3].what, "LP 4000Hz");
    edit_apply(EDIT_HIGHPASS, 200);
    CHECK(ui_stub_render_op == PROC_HIGHPASS && ui_stub_render_amount == 200);
    CHECK_STR(p->file, "demo0~5");
    ui_app.ui.pad_page = 3;                                              // the cutoff moves by about a semitone a step, and stays in range
    ui_app.ui.edit_op = EDIT_LOWPASS;
    ui_app.ui.edit_amt[EDIT_LOWPASS] = 1000;
    ui_app.ui.pad_row = 2; ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui_app.ui.edit_amt[EDIT_LOWPASS], 1060);
    ui_app.ui.edit_amt[EDIT_LOWPASS] = 20000; ev_turn(CTL_ENC_B, 1);
    CHECK_EQ(ui_app.ui.edit_amt[EDIT_LOWPASS], 20000);
    ui_app.ui.edit_op = EDIT_BITS; ui_app.ui.edit_amt[EDIT_BITS] = 2; ev_turn(CTL_ENC_B, -1);
    CHECK_EQ(ui_app.ui.edit_amt[EDIT_BITS], 2);
}

TEST(pads_edit_tonal_algo_and_paulstretch) {
    ui_stub_ramcard(false); ui_stub_ramcard(true);
    ui_fresh();
    pad_t *p = &ui_app.pads.pad[0];
    snprintf(p->file, PAD_NAME_MAX, "demo0");                            // 96000 frames
    p->start = 10000; p->end = 40000;
    shift_menu();
    ev_tap(CTL_JOY_SW);
    ui_app.ui.pad_page = 3;
    ui_app.ui.edit_op = EDIT_STRETCH;
    ui_app.ui.pad_row = 3; ev_turn(CTL_ENC_B, 1);                         // the Algo row: Beat -> Tonal
    CHECK_EQ(ui_app.ui.edit_tonal, 1);
    edit_apply(EDIT_STRETCH, 150);
    CHECK(ui_stub_render_op == PROC_STRETCH_TONAL && ui_stub_render_amount == 1500000);
    CHECK_STR(ui_app.history.v[0].what, "StretchT 150%");
    CHECK(p->start == 15000 && p->end == 60000);
    edit_apply(EDIT_PITCH, 700);
    CHECK(ui_stub_render_op == PROC_PITCH_TONAL && ui_stub_render_amount == 700);
    CHECK_STR(ui_app.history.v[1].what, "PitchT +7.00st");
    edit_apply(EDIT_SPEED, 50);                                          // Speed has no Algo: the resampler as before
    CHECK_EQ(ui_stub_render_op, PROC_RESAMPLE);
    ui_app.ui.edit_tonal = 0;
    edit_apply(EDIT_PITCH, 100);
    CHECK_EQ(ui_stub_render_op, PROC_PITCH);
    // paulstretch: x8 by default, the trim points go along, a result past the limit is refused
    ui_stub_ramcard(false); ui_stub_ramcard(true);
    ui_fresh();
    p = &ui_app.pads.pad[0];
    snprintf(p->file, PAD_NAME_MAX, "demo0");
    p->start = 10000; p->end = 40000;
    shift_menu();
    ev_tap(CTL_JOY_SW);
    char t[16];
    pads_ui_op_amount(EDIT_PAUL, ui_app.ui.edit_amt[EDIT_PAUL], t, sizeof t);
    CHECK_STR(t, "x8.0");
    edit_apply(EDIT_PAUL, 80);
    CHECK(ui_stub_render_op == PROC_PAUL && ui_stub_render_amount == 8000000);
    CHECK_STR(ui_app.history.v[0].what, "Paul x8.0");
    CHECK(p->start == 80000 && p->end == 320000);
    const int renders = ui_stub_renders;
    edit_apply(EDIT_PAUL, 640);                                          // 768000 frames x64 = 49 million: too long
    CHECK_EQ(ui_stub_renders, renders);
}

/* ---------------- the FX chains (ADR-041 decisions 23, 47-49) ---------------- */
extern int ui_stub_pads_fx;

TEST(pads_fx_page_chains_a_module_and_its_values) {
    ui_stub_ramcard(false); ui_stub_ramcard(true);                       // an empty card
    ui_fresh();
    rack_t *fx = &ui_app.pads.fx;
    CHECK(fx->fx && fx->count == 0);
    shift_menu();                                                        // the Pads section
    CHECK_EQ(ui_app.ui.pad_fx, 0);
    ev_tap(MENU);                                                        // Menu: the FX chains
    CHECK_EQ(ui_app.ui.pad_fx, 1);
    CHECK_EQ(ui_app.ui.fx_row, 1);                                       // chain A, its + cell
    const int sent = ui_stub_pads_fx;
    ev_tap(CTL_JOY_SW);                                                  // push: the menu (Type, Insert)
    CHECK(ui_app.ui.rack_menu);
    ui_app.ui.rack_type = MOD_OSC;                                       // Type only offers what a chain takes
    ev_turn(CTL_ENC_B, 1);
    CHECK(rack_is_processor((module_type_t)ui_app.ui.rack_type));
    ui_app.ui.rack_type = MOD_REVERB;
    ui_app.ui.fx_row = 6;                                                // Insert
    ev_tap(CTL_JOY_SW);
    CHECK(fx->count == 1 && fx->slot[0].type == MOD_REVERB && fx->slot[0].row == 0);
    CHECK(ui_stub_pads_fx > sent);                                       // the engine got the chains
    CHECK(!ui_app.ui.rack_menu);
    ui_app.ui.fx_row = 1; ui_app.ui.rack_col[0] = 0;                     // the reverb's cell: push, Edit is the menu's first row
    ev_tap(CTL_JOY_SW);
    CHECK(ui_app.ui.rack_menu && ui_app.ui.fx_row == 4);
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui_app.ui.pad_fx, 2);                                       // its values
    const float mix = fx->slot[0].v[MP_RV_MIX], dec = fx->slot[0].v[MP_RV_DEC];
    const int sent2 = ui_stub_pads_fx;
    ui_app.ui.fx_row = 1;
    ev_turn(CTL_ENC_B, 1);
    CHECK(fx->slot[0].v[MP_RV_MIX] > mix);
    CHECK(ui_stub_pads_fx > sent2);
    ev_knob(CTL_COL_KNOB_0 + 1, INPUT_VALUE_MAX);                         // the second column knob: the second value, to its top
    CHECK(fx->slot[0].v[MP_RV_DEC] > dec);
    ev_idle(1);
    ev_tap(BACK);                                                        // back to the chains
    CHECK_EQ(ui_app.ui.pad_fx, 1);
    ui_app.ui.fx_row = 0;                                                // the header: the routing
    ev_tap(CTL_JOY_RIGHT);
    CHECK_EQ(fx->fx_route, RACK_ROUTE_AB_C);
    ev_idle(1);
    ev_tap(BACK);                                                        // and back to the pads
    CHECK_EQ(ui_app.ui.pad_fx, 0);
    CHECK(ui_app.section == SECTION_PADS);
    ev_idle(400);                                                        // a few seconds: padsfx.cfg is written
    rack_t back;
    rack_init_fx(&back);
    CHECK(card_pads_fx(&back));
    CHECK(back.fx && back.count == 1 && back.slot[0].type == MOD_REVERB && back.fx_route == RACK_ROUTE_AB_C);
    CHECK(fabs((double)back.slot[0].v[MP_RV_DEC] - (double)fx->slot[0].v[MP_RV_DEC]) < 1e-3);
    pads_t loaded;                                                       // pads.cfg does not touch the chains, and carries a pad's bus
    pads_init(&loaded);
    loaded.fx = *fx;
    CHECK(pads_from_text(&loaded, "pads\npad A1 bus b file demo0\n"));
    CHECK(loaded.fx.count == 1 && loaded.pad[0].bus == 2);
    static char txt[STORAGE_FILE_MAX];
    pads_to_text(&loaded, txt, sizeof txt);
    CHECK(strstr(txt, " bus b") != NULL);
}

TEST(pads_fx_rack_rules_and_the_synth_rack_keeps_its_own) {
    rack_t fx;
    rack_init_fx(&fx);
    CHECK_EQ(rack_fx_load_pct(&fx), 27);                                 // the 8 pad voices alone
    CHECK(!rack_can_insert(&fx, 0, 0, MOD_OSC) && !rack_can_insert(&fx, 0, 0, MOD_LFO) && !rack_can_insert(&fx, 0, 1, MOD_COMB));
    for (int k = 0; k < RACK_FX_SLOTS; k++) CHECK(rack_insert_row(&fx, fx.count, 1, k & 1 ? MOD_DELAY : MOD_FILTER));
    CHECK(!rack_can_insert(&fx, fx.count, 1, MOD_EQ));                    // chain B is full
    CHECK(rack_insert_row(&fx, fx.count, 2, MOD_EQ));
    CHECK(rack_set_row(&fx, fx.count - 1, 0));                           // the EQ moves from C to A
    CHECK(!rack_set_row(&fx, fx.count - 1, 1));                          // not into the full chain
    CHECK(!rack_can_para(&fx, 0) && rack_slot_is_shared(&fx, 0));
    CHECK_EQ(rack_fx_param_count(MOD_FILTER), 3);
    CHECK(rack_fx_load_pct(&fx) > 45 && rack_fx_load_pct(&fx) < 55);     // 2 filters, 2 delays, an EQ next to the 8 pads: about 50 %
    CHECK_STR(rack_route_name(RACK_ROUTE_AC_AB), "A+C/A+B");
    static char txt[STORAGE_FILE_MAX];
    pads_fx_to_text(&fx, txt, sizeof txt);
    rack_t b;
    rack_init_fx(&b);
    CHECK(pads_fx_from_text(&b, txt));
    CHECK_EQ(b.count, fx.count);
    for (int i = 0; i < fx.count; i++) CHECK(b.slot[i].type == fx.slot[i].type && b.slot[i].row == fx.slot[i].row);
    CHECK(!pads_fx_from_text(&b, "keys\n"));                             // not that file: kept
    CHECK_EQ(b.count, fx.count);
    rack_t synth;                                                        // the synth's rack: sources and modulators as before
    rack_init_startup(&synth);
    CHECK(!synth.fx && rack_can_insert(&synth, 0, 0, MOD_OSC));
}

/* ---------------- capture / resampling: the Rec key ---------------- */
extern int ui_stub_cap_state, ui_stub_cap_bar;
extern uint32_t ui_stub_cap_limit, ui_stub_cap_frames;
extern char ui_stub_cap_name[AUDIO_NAME_MAX];
void ui_stub_capture_sound(uint32_t frames);
#define REC_KEY CTL_KEY(2, 6)                                            // the Pads layout: the right block's second row, third key

TEST(pads_rec_key_records_onto_an_empty_pad) {
    ui_stub_ramcard(false); ui_stub_ramcard(true);
    ui_fresh();
    shift_menu();
    CHECK_EQ(keymap_get(2 * KEY_COLS + 6).act, ACT_PAD_REC);
    snprintf(ui_app.pads.pad[0].file, PAD_NAME_MAX, "demo0");            // A1 is taken: the recording goes to A2
    ev_tap(REC_KEY);
    CHECK_EQ(ui_stub_cap_state, CAPTURE_ST_ARMED);
    CHECK_STR(ui_stub_cap_name, "rec1");
    CHECK(ui_stub_cap_bar == 0 && ui_stub_cap_limit == 300u * 48000u);   // no length: from the first sound, 5 minutes at most
    ev_idle(2);
    CHECK_EQ(ui_app.ui.cap_state, CAPTURE_ST_ARMED);
    ui_stub_capture_sound(3 * 48000);
    ev_idle(2);
    CHECK(ui_app.ui.cap_state == CAPTURE_ST_RECORDING && ui_app.ui.cap_secs == 3);
    ev_tap(REC_KEY);                                                     // Rec again: stop
    ev_idle(4);
    CHECK_EQ(ui_app.ui.cap_state, CAPTURE_ST_IDLE);
    const pad_t *p = &ui_app.pads.pad[1];
    CHECK_STR(p->file, "rec1");
    CHECK(p->level == 100 && p->loop == PAD_LOOP_OFF && p->bus == 0);
    CHECK(ui_app.ui.pad_cur == 1 && ui_app.ui.pad_bank == 0);            // and it is the selected pad now
    ev_tap(REC_KEY);                                                     // the next one: rec2 on A3; stopped before any sound: nothing
    CHECK_STR(ui_stub_cap_name, "rec2");
    ev_tap(REC_KEY);
    ev_idle(3);
    CHECK(pad_empty(&ui_app.pads.pad[2]));
    CHECK_EQ(ui_app.capture.stage, 0);
}

TEST(pads_rec_with_a_length_runs_on_the_clock_and_makes_a_loop) {
    ui_stub_ramcard(false); ui_stub_ramcard(true);
    ui_fresh();
    shift_menu();
    ui_app.seq.bpm = 120;
    ev_press(SHIFT); ev_tap(REC_KEY); ev_tap(REC_KEY); ev_release(SHIFT);   // Shift + Rec twice: 1 bar, then 2
    CHECK_EQ(ui_app.capture.bars, 2);
    CHECK_EQ(ui_stub_cap_state, CAPTURE_ST_IDLE);
    ui_app.pads_run = true;                                              // the clock runs
    ev_tap(REC_KEY);
    CHECK(ui_stub_cap_bar == 1 && ui_stub_cap_limit == 2u * 96000u);     // from the next bar line, 2 bars of 2 s
    ui_stub_capture_sound(250000);                                       // more than its length: it stopped by itself
    ev_idle(4);
    const pad_t *p = &ui_app.pads.pad[0];
    CHECK_STR(p->file, "rec1");
    CHECK(p->loop == PAD_LOOP_TRIM && p->grid == PAD_GRID_BAR);
    audio_sample_info_t in;
    bool found = false;
    for (int i = 0; i < audio_sample_count() && !found; i++) found = audio_sample_info(i, &in) && !strcmp(in.name, "rec1");
    CHECK(found && in.frames == 192000u);
    // no empty pad left: refused
    for (int i = 0; i < PAD_COUNT; i++) snprintf(ui_app.pads.pad[i].file, PAD_NAME_MAX, "demo0");
    ev_tap(REC_KEY);
    CHECK_EQ(ui_stub_cap_state, CAPTURE_ST_IDLE);
}

/* ---------------- the Pads Rec list: Shift + Play (ADR-046 decision 7, phase 5) ---------------- */
extern int ui_stub_metronome;

static void shift_play(void) { ev_press(SHIFT); ev_tap(CTL_PLAY); ev_release(SHIFT); }
static bool rec_focus_is(const char *name) {
    if (!popup_modal(&ui_app.popup)) return false;
    const popup_msg_t *m = &ui_app.popup.queue[0];
    char t[POPUP_LABEL_LEN];
    m->label(m->ctx, m->focus, t, (int)sizeof t);
    return !strcmp(t, name);
}

TEST(pads_rec_list_captures_records_the_pattern_steps_and_clicks) {
    ui_stub_ramcard(false); ui_stub_ramcard(true);
    ui_fresh();
    shift_menu();
    ui_app.seq.bpm = 120;
    shift_play();                                                        // the list, on Capture in a fresh app
    CHECK(rec_focus_is("Capture"));
    CHECK(ui_list_pick("Capture 2 bars"));                               // a length: Shift + Rec's, armed at once
    CHECK(ui_app.capture.bars == 2 && ui_stub_cap_state == CAPTURE_ST_ARMED && ui_stub_cap_limit == 2u * 96000u);
    shift_play();                                                        // a capture runs: Shift + Play stops it, no list
    CHECK(!popup_modal(&ui_app.popup));
    ev_idle(3);
    CHECK_EQ(ui_app.capture.stage, 0);                                   // (no sound: nothing recorded)
    shift_play();
    CHECK(rec_focus_is("Capture 2 bars"));                               // the option chosen last
    CHECK(ui_list_pick("Click: Off"));                                   // the metronome
    CHECK(ui_app.metronome && ui_stub_metronome);
    shift_play();
    CHECK(rec_focus_is("Capture 2 bars"));                               // (Click is not remembered)
    CHECK(ui_list_pick("Click: On"));
    CHECK(!ui_app.metronome && !ui_stub_metronome);
    shift_play(); CHECK(ui_list_pick("Steps on"));                       // step mode, as Select + Play
    CHECK(ui_app.ui.pad_steps && !ui_app.pads_run);
    shift_play(); CHECK(ui_list_pick("Steps off"));
    CHECK(!ui_app.ui.pad_steps);
    shift_play(); CHECK(ui_list_pick("Pattern rec"));                    // the pattern's live record, as Select + Rec
    CHECK(ui_app.prec.armed && ui_app.ui.pseq_rec);
    shift_play();                                                        // armed: Shift + Play turns it off, no list
    CHECK(!ui_app.prec.armed && !popup_modal(&ui_app.popup));
    shift_play(); ev_tap(CTL_BTN_2);                                     // Back closes the list: nothing happens
    CHECK(!popup_modal(&ui_app.popup) && !ui_app.prec.armed && ui_stub_cap_state == CAPTURE_ST_IDLE && !ui_app.ui.pad_steps);
}


/* ---------------- the sample browser (scr_browse.c): folders read when opened, the catalog holds the files in use ---------------- */

void ui_stub_library_reset(void);

TEST(browser_walks_folders_and_plays_the_highlighted_sample_on_the_pad) {
    ui_fresh();
    ui_stub_library_reset();
    shift_menu();
    pad_t *p = &ui_app.pads.pad[0];
    snprintf(p->file, PAD_NAME_MAX, "demo0");
    p->start = 5000; p->tune = 3;
    ev_tap(CTL_JOY_SW);                                                  // the editor of A1
    ev_tap(CTL_JOY_SW);                                                  // its sample row: the browser, on the pad's file
    CHECK_EQ(ui_app.ui.br_open, BROWSE_PAD);
    CHECK_EQ(ui_app.ui.br_total, 4);                                     // kit/ demo0 demo1 demo2
    CHECK_EQ(ui_app.ui.br_cur, 1);
    ev_turn(CTL_ENC_A, -1);                                              // the folder
    ev_tap(CTL_JOY_SW);                                                  // a push opens it: ".." hat snare
    CHECK_STR(ui_app.ui.br_dir, "kit");
    CHECK_EQ(ui_app.ui.br_cur, 0);
    ev_turn(CTL_ENC_A, 2);                                               // snare
    ev_idle(30);                                                         // it rests: read, and on the pad (the whole file, the tune kept)
    CHECK_EQ(ui_app.ui.br_state, BR_SHOWN);
    CHECK_STR(p->file, "kit/snare");
    CHECK_EQ(p->start, 0);
    CHECK_EQ(p->tune, 3);
    const int pushes = ui_stub_pad_pushes;
    ev_press(PAD_KEY(7));                                                // any pad key plays it, on the pad it is for; the selection stays
    CHECK_EQ(ui_stub_pad_pushes, pushes + 1);
    CHECK_EQ(ui_stub_last_pad, 0);
    CHECK_EQ(ui_app.ui.pad_cur, 0);
    ev_release(PAD_KEY(7));
    ev_turn(CTL_ENC_A, -2);                                              // the ".." row: back to the parent, on the folder it came from
    ev_tap(CTL_JOY_SW);
    CHECK_STR(ui_app.ui.br_dir, "");
    CHECK_EQ(ui_app.ui.br_cur, 0);
    ev_tap(BACK);                                                        // Back: the pad is as it was, trim included
    CHECK(!ui_app.ui.br_open);
    CHECK_STR(p->file, "demo0");
    CHECK_EQ(p->start, 5000);
    ev_tap(CTL_JOY_SW);                                                  // again, into the folder, the ".." row leads back
    ev_turn(CTL_ENC_A, -1);
    ev_tap(CTL_JOY_SW);
    ev_tap(CTL_JOY_SW);
    CHECK_STR(ui_app.ui.br_dir, "");
    ev_tap(CTL_JOY_SW);                                                  // kit again, its first sample chosen
    ev_turn(CTL_ENC_A, 1);
    ev_tap(CTL_JOY_SW);
    CHECK(!ui_app.ui.br_open);
    CHECK_STR(p->file, "kit/hat");
    char txt[STORAGE_FILE_MAX];
    pads_to_text(&ui_app.pads, txt, sizeof txt);
    CHECK(strstr(txt, " file kit/hat") != NULL);                         // the path is the name
    ev_tap(CTL_JOY_SW);                                                  // the browser opens on the pad's folder and file
    CHECK_STR(ui_app.ui.br_dir, "kit");
    CHECK_EQ(ui_app.ui.br_cur, 1);
    ev_tap(BACK);
}

extern int ui_stub_request_steps;                                        // tools/host/ui_stubs.c: calls a file's header takes to arrive

// On the board a header takes 20 ms .. 0.4 s (the file's place in its folder): the list must not wait for it (2026-10-11).
TEST(browser_list_moves_on_while_the_card_reads_a_sample) {
    ui_stub_ramcard(true);
    ui_fresh();
    ui_stub_library_reset();
    shift_menu();
    pad_t *p = &ui_app.pads.pad[0];
    ev_tap(CTL_JOY_SW);                                                  // the editor of A1
    ev_tap(CTL_JOY_SW);                                                  // the browser: kit/ demo0 demo1 demo2
    ev_tap(CTL_JOY_SW);                                                  // into kit: .. hat snare tom
    ui_stub_request_steps = 100000;                                      // a card that does not answer
    ev_turn(CTL_ENC_A, 1);                                               // hat
    ev_idle(60);
    CHECK_EQ(ui_app.ui.br_state, BR_FRESH);                              // being read: the overview says "..."
    CHECK_STR(p->file, "");
    ev_turn(CTL_ENC_A, 1);                                               // the highlight moves on meanwhile
    CHECK_EQ(ui_app.ui.br_cur, 2);
    ev_idle(60);
    ui_stub_request_steps = 3;                                           // the card answers after a few steps
    ev_turn(CTL_ENC_A, 1);                                               // tom
    ev_idle(60);
    CHECK_EQ(ui_app.ui.br_state, BR_SHOWN);
    CHECK_STR(p->file, "kit/tom");
    CHECK_EQ(audio_sample_find("kit/hat"), -1);                          // the samples passed on the way never joined the catalog
    CHECK_EQ(audio_sample_find("kit/snare"), -1);
    ev_idle(400);                                                        // seconds in the browser: pads.cfg is not written with a sample
    pads_t saved;                                                        // that is only being tried
    pads_init(&saved);
    CHECK(!card_pads(&saved) || !saved.pad[0].file[0]);
    ui_stub_request_steps = 100000;
    ev_turn(CTL_ENC_A, -1);                                              // snare, chosen before the card answered: the choice waits for it
    ev_tap(CTL_JOY_SW);
    CHECK(!ui_app.ui.br_open);
    CHECK_STR(p->file, "kit/snare");
    ev_idle(400);                                                        // out of the browser: saved
    pads_init(&saved);
    CHECK(card_pads(&saved));
    CHECK_STR(saved.pad[0].file, "kit/snare");
    ui_stub_request_steps = 0;
    ui_stub_ramcard(false);
}

TEST(pads_files_enter_the_catalog_when_they_are_used) {
    ui_fresh();
    ui_stub_library_reset();
    CHECK_EQ(audio_sample_find("kit/snare"), -1);                        // on the card, not in the catalog
    shift_menu();
    snprintf(ui_app.pads.pad[2].file, PAD_NAME_MAX, "kit/snare");
    snprintf(ui_app.pads.pad[3].file, PAD_NAME_MAX, "nowhere");
    app_pad_changed(&ui_app, 2);
    app_pad_changed(&ui_app, 3);
    const int sets = ui_stub_pad_sets;
    ev_idle(10);
    CHECK(audio_sample_find("kit/snare") >= 0);                          // looked up by the app, the pad sent again with its sample
    CHECK_EQ(ui_stub_pad_sets, sets + 1);
    CHECK_EQ(audio_sample_find("nowhere"), -1);
    ev_idle(10);
    CHECK_EQ(ui_stub_pad_sets, sets + 1);                                // a file that is not on the card is not asked for again
}

TEST(browser_keeps_only_the_last_unused_samples_loaded) {
    ui_fresh();
    ui_stub_library_reset();
    shift_menu();
    ev_tap(CTL_JOY_SW);                                                  // the editor of A1
    ev_tap(CTL_JOY_SW);                                                  // the browser: kit/ demo0 demo1 demo2
    ev_tap(CTL_JOY_SW);                                                  // into kit: .. hat snare tom
    for (int k = 0; k < 3; k++) { ev_turn(CTL_ENC_A, 1); ev_idle(30); }  // each one heard in turn
    CHECK(audio_sample_find("kit/hat") >= 0 && audio_sample_find("kit/snare") >= 0 && audio_sample_find("kit/tom") >= 0);
    ev_turn(CTL_ENC_A, -3);
    ev_tap(CTL_JOY_SW);                                                  // the ".." row: the root again, on kit
    for (int k = 0; k < 3; k++) { ev_turn(CTL_ENC_A, 1); ev_idle(30); }  // demo0, demo1, demo2
    CHECK_STR(ui_app.pads.pad[0].file, "demo2");
    CHECK_EQ(audio_sample_find("kit/hat"), -1);                          // five samples nothing uses: the one heard first has left
    CHECK(audio_sample_find("kit/snare") >= 0 && audio_sample_find("kit/tom") >= 0);
    ev_tap(BACK);
    CHECK_STR(ui_app.pads.pad[0].file, "");
}
