// The sound's working state and the presets (core/patch.h, app/app_preset.c, scr_preset.c): the text of a patch, the sound that comes
// back after a restart, Save as / Save / Load / Init in the PRESETS tab, the browser that tries a preset before it is kept.
#include "ui_test.h"
#include "app/app_internal.h"
#include "core/patch.h"

#define MENU CTL_BTN_1
#define BACK CTL_BTN_2

extern int ui_stub_builds;                  // tools/host/ui_stubs.c: audio_build calls
static int ui_stub_builds_count(void) { return ui_stub_builds; }

static uint32_t sound(void) { return patch_hash(&ui_app.rack, &ui_app.params, &ui_app.ui); }

// The menu on the PRESETS tab, then a push on its row `row` (1 Load, 2 Save, 3 Save as, 4 Init).
static void preset_button(int row) {
    if (!ui_app.ui.in_rack) ui_app.ui.in_rack = true;
    ui_app.ui.menu_tab = tab_index_of(&ui_app.rack, TAB_PRESET);
    ui_app.ui.row = row;
    ev_tap(CTL_JOY_SW);
}

static int first_of(module_type_t t) {
    for (int i = 0; i < ui_app.rack.count; i++) if (ui_app.rack.slot[i].type == t) return i;
    return -1;
}

TEST(patch_text_round_trip_keeps_the_sound_and_the_machine_settings) {
    ui_fresh();
    const int fl = first_of(MOD_FILTER);
    CHECK(fl >= 0);
    if (fl < 0) return;
    ui_app.rack.slot[fl].v[MP_FL_CUT] = 1234.0f;
    for (int k = 0; k < ui_app.rack.n_cables; k++) if (ui_app.rack.cable[k].kind == CABLE_AUDIO) { ui_app.rack.cable[k].amt = 0.7f; break; }   // (a cable: the sound)
    ui_app.rack.cfg.voices = 3;
    ui_app.params.amp_env.release_ms = 750.0f;
    memset(ui_app.ui.macro, 0, sizeof ui_app.ui.macro);
    synth_ui_macro_add(&ui_app.ui, 2, &(macro_t){MACRO_MODULE, ui_app.rack.slot[fl].id, MP_FL_RES});
    const uint32_t h = sound();
    const int count = ui_app.rack.count, id = ui_app.rack.slot[fl].id;
    static char txt[STORAGE_FILE_MAX];
    const int n = patch_to_text(&ui_app.rack, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt);
    CHECK(n > 0 && n < 2000);                                            // the start sound: well inside a settings file
    CHECK(strstr(txt, "patch 3\n") != NULL);
    CHECK(strstr(txt, "seq ") == NULL && strstr(txt, "from ") == NULL);  // a preset: no sequencer, no "from"
    rack_init(&ui_app.rack);                                             // another sound, another volume: the text brings the first back
    synth_params_default(&ui_app.params);
    memset(ui_app.ui.macro, 0, sizeof ui_app.ui.macro);
    ui_app.rack.cfg.volume = 1.5f;
    ui_app.rack.cfg.knob_mode = 1;
    CHECK(sound() != h);
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    CHECK_EQ(sound(), h);
    CHECK_EQ(ui_app.rack.count, count);
    CHECK_EQ(ui_app.rack.slot[fl].id, id);
    CHECK_EQ((int)ui_app.rack.slot[fl].v[MP_FL_CUT], 1234);
    CHECK_EQ(ui_app.ui.macro[2].n, 1);
    CHECK_EQ((int)(ui_app.rack.cfg.volume * 10), 15);                    // the machine's settings are not the patch's
    CHECK_EQ(ui_app.rack.cfg.knob_mode, 1);
    CHECK(!patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL, "knob catch\nvol 1\n"));   // not a patch: nothing changes
    CHECK_EQ(sound(), h);
    CHECK_EQ(patch_to_text(&ui_app.rack, &ui_app.params, &ui_app.ui, false, NULL, false, txt, 200), -1);            // does not fit: said so
}

TEST(patch_text_keeps_fm_and_the_motion_sequences) {
    ui_fresh();
    ui_set_type(SYNTH_FM);
    ui_app.rack.cfg.fm.algorithm = 7;
    ui_app.rack.cfg.fm.op[2].eg_t[1] = 4321;
    snprintf(ui_app.rack.cfg.fm.name, DX7_NAME_LEN, "MY BELL 2");
    const uint32_t h = sound();
    static char txt[STORAGE_FILE_MAX];
    CHECK(patch_to_text(&ui_app.rack, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    ui_fresh();
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    CHECK_EQ(ui_app.rack.cfg.type, SYNTH_FM);
    CHECK_EQ(ui_app.rack.cfg.fm.algorithm, 7);
    CHECK_EQ(ui_app.rack.cfg.fm.op[2].eg_t[1], 4321);
    CHECK_STR(ui_app.rack.cfg.fm.name, "MY BELL 2");
    CHECK_EQ(sound(), h);

    dx7_patch_t *fm = &ui_app.rack.cfg.fm;                               // ADR-058: Vel and Key of an operator, the mutes, Bright, Time
    fm->op[4].vel = 35; fm->op[5].key = 60; fm->mute = 0x12; fm->bright = -0.5f; fm->time = 0.25f;
    const int lf = rack_add(&ui_app.rack, MOD_LFO);                      // ... and what modulates the operators
    CHECK(rack_mod_connect(&ui_app.rack, lf, RACK_VOICE, VP_RATIO1 + 3) && rack_mod_connect(&ui_app.rack, lf, RACK_VOICE, VP_PITCH));
    CHECK(sound() != h);
    const uint32_t h3 = sound();
    static char old[STORAGE_FILE_MAX];
    memcpy(old, txt, sizeof old);
    CHECK(patch_to_text(&ui_app.rack, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    CHECK(strstr(txt, "fmall ") && !strstr(old, "fmall "));
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL, old));   // a file without them: none, whatever played before
    CHECK_EQ(sound(), h);
    CHECK(!fm->mute && fm->bright == 0.0f && fm->time == 0.0f && !fm->op[4].vel && !fm->op[5].key);
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    CHECK_EQ(sound(), h3);
    CHECK_EQ(rack_mod_targets(&ui_app.rack, ui_app.rack.count - 1), 2);
    CHECK(ui_app.rack.slot[ui_app.rack.count - 1].tgt_id == RACK_ID_VOICE && ui_app.rack.slot[ui_app.rack.count - 1].tgt_param == VP_RATIO1 + 3);
    CHECK(fm->op[4].vel == 35 && fm->op[5].key == 60 && fm->mute == 0x12 && fm->bright == -0.5f && fm->time == 0.25f);

    ui_fresh();                                                          // a motion sequencer: its lanes go with its module
    CHECK(rack_insert_row(&ui_app.rack, ui_app.rack.count, 0, MOD_MSEQ));
    ms_pattern_t *m = rack_ms(&ui_app.rack, ui_app.rack.count - 1);
    CHECK(m != NULL);
    if (!m) return;
    m->lane[1].val[5] = 85; m->lane[1].active = 0x0421; m->lane[1].tgt_id = ui_app.rack.slot[0].id; m->lane[1].tgt_param = 2; m->lane[1].depth = 0.5f;
    const uint32_t h2 = sound();
    CHECK(patch_to_text(&ui_app.rack, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    ui_fresh();
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    const ms_pattern_t *back = rack_ms_const(&ui_app.rack, ui_app.rack.count - 1);
    CHECK(back != NULL && back->lane[1].val[5] == 85 && back->lane[1].active == 0x0421 && back->lane[1].tgt_param == 2);
    CHECK_EQ(sound(), h2);
}

TEST(sound_and_sequencer_come_back_after_a_restart) {
    ui_stub_ramcard(true);
    ui_fresh();
    const int fl = first_of(MOD_FILTER);
    if (fl < 0) return;
    char buf[64];
    CHECK(storage_read(PATCH_STATE_FILE, buf, sizeof buf) < 0);          // nothing changed yet: nothing written
    ui_app.rack.slot[fl].v[MP_FL_CUT] = 777.0f;
    ui_app.seq.bpm = 97;
    ui_app.seq.step[3].note[0] = 60;
    ui_app.rack.cfg.volume = 0.5f;
    ev_idle(20);
    CHECK(storage_read(PATCH_STATE_FILE, buf, sizeof buf) < 0);          // not at once: a moment after the last change
    ev_idle(600);
    CHECK(storage_read(PATCH_STATE_FILE, buf, sizeof buf) > 0);
    CHECK(storage_read("system/config/seq.cfg", buf, sizeof buf) > 0);   // the sequencer: its own files (app/app_seq.c)
    CHECK(storage_read("system/config/pattern1.cfg", buf, sizeof buf) > 0);
    ui_fresh();                                                          // power off, power on
    CHECK_EQ((int)ui_app.rack.slot[fl].v[MP_FL_CUT], 777);
    CHECK_EQ(ui_app.seq.bpm, 97);
    CHECK_EQ(ui_app.seq.step[3].note[0], 60);
    CHECK_EQ((int)(ui_app.rack.cfg.volume * 10), 5);                     // (the volume: ui.cfg)
    CHECK(!ui_app.keep_item[KEEP_STATE].waiting);
    ev_idle(600);
    CHECK(!ui_app.keep_item[KEEP_STATE].waiting);                                        // what was read is what the card holds: no write follows
}

TEST(preset_save_as_save_and_init) {
    ui_stub_ramcard(true);
    ui_fresh();
    const int fl = first_of(MOD_FILTER);
    if (fl < 0) return;
    char buf[64];
    CHECK_STR(ui_app.preset, "");
    ui_app.rack.slot[fl].v[MP_FL_CUT] = 500.0f;
    preset_button(3);                                                    // Save as: the first free name
    CHECK_STR(ui_app.preset, "Modular/Preset 1");                         // (the engine's folder)
    CHECK_STR(ui_app.ui.preset_name, "Modular/Preset 1");
    CHECK(storage_read("presets/Modular/Preset 1.preset", buf, sizeof buf) > 0);
    CHECK_STR(ui_app.popup.info.text, "Saved: Preset 1");
    ev_idle(60);
    CHECK(!ui_app.ui.preset_edited);
    ui_app.rack.slot[fl].v[MP_FL_CUT] = 900.0f;                          // edited: the tab says so, the file does not follow
    ev_idle(60);
    CHECK(ui_app.ui.preset_edited);
    preset_button(3);                                                    // Save as again: another file
    CHECK_STR(ui_app.preset, "Modular/Preset 2");
    CHECK(storage_read("presets/Modular/Preset 2.preset", buf, sizeof buf) > 0);
    ui_app.rack.slot[fl].v[MP_FL_CUT] = 950.0f;
    preset_button(2);                                                    // Save: asks first, Yes is the focus
    CHECK(popup_modal(&ui_app.popup));
    ev_tap(CTL_JOY_SW);
    CHECK(!popup_modal(&ui_app.popup));
    CHECK_STR(ui_app.preset, "Modular/Preset 2");
    ev_idle(60);
    CHECK(!ui_app.ui.preset_edited);
    ui_fresh();                                                          // a restart: the sound, and the preset it came from
    CHECK_STR(ui_app.preset, "Modular/Preset 2");
    CHECK_EQ((int)ui_app.rack.slot[fl].v[MP_FL_CUT], 950);
    ev_idle(60);
    CHECK(!ui_app.ui.preset_edited);
    const int count = ui_app.rack.count;
    rack_delete(&ui_app.rack, ui_app.rack.count - 1);
    preset_button(4);                                                    // Init: asks, No is the focus; Yes starts the new sound (the 303)
    CHECK(popup_modal(&ui_app.popup));
    ev_tap(CTL_JOY_SW);
    CHECK(!popup_modal(&ui_app.popup));
    CHECK_EQ(ui_app.rack.count, count - 1);                              // (No: nothing happened)
    preset_button(4);
    ev_turn(CTL_ENC_B, -1);                                              // to Yes
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui_app.rack.count, 4);                                      // the new sound: a 303 (oscillator, filter, the amp's Gain and envelope)
    CHECK_EQ(ui_app.rack.cfg.voices, 1);
    CHECK_STR(ui_app.preset, "");
}

TEST(preset_browser_tries_a_preset_and_back_brings_the_sound_back) {
    ui_stub_ramcard(true);
    ui_fresh();
    const int fl = first_of(MOD_FILTER);
    if (fl < 0) return;
    ui_app.rack.slot[fl].v[MP_FL_CUT] = 500.0f;
    preset_button(3);                                                    // Preset 1: 500 Hz
    ui_app.rack.slot[fl].v[MP_FL_CUT] = 900.0f;
    preset_button(3);                                                    // Preset 2: 900 Hz
    ui_app.rack.slot[fl].v[MP_FL_CUT] = 1100.0f;                         // ... edited since
    const int builds = ui_stub_builds_count();
    preset_button(1);                                                    // Load: the browser, on the preset the sound came from
    CHECK_EQ(ui_app.ui.br_open, BROWSE_PRESET);
    CHECK_EQ(ui_app.ui.br_total, 2);
    CHECK_EQ(ui_app.ui.br_cur, 2);                                       // (after "..")
    ev_turn(CTL_ENC_A, -1);                                              // up: Preset 1, tried once the highlight rests
    CHECK_EQ(ui_app.ui.br_cur, 1);
    ev_idle(40);
    CHECK_EQ(ui_app.ui.br_state, BR_SHOWN);
    CHECK_EQ((int)ui_app.rack.slot[fl].v[MP_FL_CUT], 500);
    CHECK(ui_stub_builds_count() > builds);                              // the engine plays it
    CHECK_STR(ui_app.preset, "Modular/Preset 2");                                // (not chosen yet)
    ev_tap(BACK);                                                        // Back: the sound as it was, edits and all
    CHECK(!ui_app.ui.br_open);
    CHECK_EQ((int)ui_app.rack.slot[fl].v[MP_FL_CUT], 1100);
    CHECK_STR(ui_app.preset, "Modular/Preset 2");
    ev_idle(60);
    CHECK(ui_app.ui.preset_edited);
    preset_button(1);                                                    // again, and a push keeps it
    ev_turn(CTL_ENC_A, -1);
    ev_tap(CTL_JOY_SW);
    CHECK(!ui_app.ui.br_open);
    CHECK_STR(ui_app.preset, "Modular/Preset 1");
    CHECK_EQ((int)ui_app.rack.slot[fl].v[MP_FL_CUT], 500);
    ev_idle(600);                                                        // ... and the working state follows
    ui_fresh();
    CHECK_STR(ui_app.preset, "Modular/Preset 1");
    CHECK_EQ((int)ui_app.rack.slot[fl].v[MP_FL_CUT], 500);
}

/* ---------------- each engine has its own sound (the user, 2026-12-04) ---------------- */

// SOUND: Type one step on (dir) with encoder B.
static void type_step(int dir) {
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_SOUND);
    ui_app.ui.row = 6;                                                   // (under the preset's 5 rows)
    ev_turn(CTL_ENC_B, dir);
}

TEST(each_engine_comes_back_as_it_was_left) {
    ui_stub_ramcard(true);
    ui_fresh();
    synth_ui_t *ui = &ui_app.ui;
    const int fl = first_of(MOD_FILTER);
    ui_app.rack.slot[fl].v[MP_FL_CUT] = 500.0f;
    preset_button(3);                                                    // Modular/Preset 1 ...
    ui_app.rack.slot[fl].v[MP_FL_CUT] = 700.0f;                          // ... edited, with a macro, the joystick and a quick page of its own
    synth_ui_macro_add(ui, 5, &(macro_t){MACRO_MODULE, ui_app.rack.slot[fl].id, MP_FL_RES});
    ui->joy[0] = ctl_map_plain((macro_t){MACRO_MODULE, ui_app.rack.slot[fl].id, MP_FL_CUT});
    CHECK(synth_ui_open_node(ui, &ui_app.rack, fl, 0));
    qpage_add(&ui->qp_sound, 0, (ctl_target_t){MACRO_CFG, 0, CFGP_VOLUME});
    ui_app.rack.cfg.volume = 0.5f;
    const uint32_t h = sound();
    const int modules = ui_app.rack.count;
    type_step(1);                                                        // FM, the first time: a new sound
    CHECK_EQ(ui_app.rack.cfg.type, SYNTH_FM);
    CHECK_STR(ui_app.popup.info.title, "FM");
    CHECK_STR(ui_app.popup.info.text, "new sound");
    CHECK_STR(ui_app.preset, "");
    CHECK(ui_app.rack.count < modules && first_of(MOD_FILTER) < 0);      // (its own modules, not the Modular's)
    CHECK(ui->qp_sound.n[0] == 0 && ui->macro[5].n == 0 && ui->joy[0].t.kind == MACRO_NONE);
    CHECK((int)(ui_app.rack.cfg.volume * 10) == 5);                      // (the machine's settings stay)
    CHECK(synth_ui_where(ui, &ui_app.rack) == SYNTH_GO_SOUND);           // still on the Type row
    ui_app.rack.cfg.fm.algorithm = 9;
    type_step(-1);                                                       // back: as it was, unsaved edits and all
    CHECK_EQ(ui_app.rack.cfg.type, SYNTH_MODULAR);
    CHECK_EQ(sound(), h);
    CHECK_STR(ui_app.preset, "Modular/Preset 1");
    CHECK(ui->preset_edited && ui->qp_sound.n[0] == 1 && ui->macro[5].n == 1);
    type_step(1);
    CHECK_EQ(ui_app.rack.cfg.fm.algorithm, 9);
    char buf[64];
    ev_idle(900);                                                        // all of it on the card, and after a restart
    CHECK(storage_read("system/config/synth_modular.cfg", buf, sizeof buf) > 0);
    ui_fresh();
    CHECK(ui_app.rack.cfg.type == SYNTH_FM && ui_app.rack.cfg.fm.algorithm == 9);
    type_step(-1);
    CHECK_EQ(sound(), h);
    CHECK_STR(ui_app.preset, "Modular/Preset 1");
}

TEST(each_engine_keeps_its_sound_without_a_card_and_gives_it_to_one_that_shows_up) {
    extern uint32_t ui_stub_sd_gen;
    ui_fresh();
    const int fl = first_of(MOD_FILTER);
    ui_app.rack.slot[fl].v[MP_FL_CUT] = 321.0f;
    type_step(-1);                                                       // the last one: Input
    CHECK_EQ(ui_app.rack.cfg.type, SYNTH_INPUT);
    type_step(1);
    CHECK_EQ((int)ui_app.rack.slot[fl].v[MP_FL_CUT], 321);
    type_step(1);
    ui_stub_ramcard(true);
    ui_stub_sd_gen = 1;
    ev_idle(2);
    char buf[64];
    CHECK(storage_read("system/config/synth_modular.cfg", buf, sizeof buf) > 0 && storage_read("system/config/synth_input.cfg", buf, sizeof buf) > 0);
    ui_stub_sd_gen = 0;
}

TEST(a_preset_of_another_engine_goes_to_it_and_init_stays_in_the_engine) {
    ui_stub_ramcard(true);
    ui_fresh();
    type_step(1);
    ui_app.rack.cfg.fm.algorithm = 12;
    preset_button(3);
    CHECK_STR(ui_app.preset, "FM/Preset 1");
    ui_app.rack.cfg.fm.algorithm = 20;                                   // FM as it was left: 20
    type_step(-1);
    const int fl = first_of(MOD_FILTER);
    ui_app.rack.slot[fl].v[MP_FL_CUT] = 654.0f;
    preset_button(1);                                                    // Load: every engine's folder (no preset here yet: from the top)
    CHECK_EQ(ui_app.ui.br_open, BROWSE_PRESET);
    CHECK(ui_app.ui.br_total == 1 && ui_app.ui.br_page[0].dir && !strcmp(ui_app.ui.br_page[0].name, "FM"));
    ev_tap(CTL_JOY_SW);
    ev_turn(CTL_ENC_A, 1);
    ev_idle(40);
    CHECK(ui_app.rack.cfg.type == SYNTH_FM && ui_app.rack.cfg.fm.algorithm == 12);   // it plays
    ev_tap(BACK);                                                        // Back: the Modular sound
    CHECK(ui_app.rack.cfg.type == SYNTH_MODULAR && (int)ui_app.rack.slot[fl].v[MP_FL_CUT] == 654);
    preset_button(1);
    ev_tap(CTL_JOY_SW); ev_turn(CTL_ENC_A, 1); ev_idle(40); ev_tap(CTL_JOY_SW);      // kept
    CHECK_STR(ui_app.preset, "FM/Preset 1");
    CHECK(ui_app.rack.cfg.type == SYNTH_FM && ui_app.rack.cfg.fm.algorithm == 12);
    type_step(-1);                                                       // ... and the Modular sound was put away
    CHECK_EQ((int)ui_app.rack.slot[fl].v[MP_FL_CUT], 654);
    type_step(1);
    preset_button(4);                                                    // Init: a new FM sound
    ev_turn(CTL_ENC_B, -1);
    ev_tap(CTL_JOY_SW);
    CHECK_EQ(ui_app.rack.cfg.type, SYNTH_FM);
    CHECK_STR(ui_app.preset, "");
}

// The user, 2026-12-04: the sequences live apart from the presets, a preset is linked to one; a missing one is blank.
TEST(a_preset_goes_to_its_linked_pattern_and_never_holds_one) {
    ui_stub_ramcard(true);
    ui_fresh();
    seq_t *q = &ui_app.seq;
    for (int i = 0; i < SEQ_MAX_STEPS; i++) CHECK(seq_step_is_rest(&q->step[i]));     // (the machine starts blank)
    q->step[0].note[0] = 61;                                             // pattern 1
    preset_button(5);
    CHECK_EQ(ui_app.ui.seq_link, 0);
    ev_turn(CTL_ENC_B, 3);                                               // Seq: Pat 3, taken at once
    CHECK(ui_app.ui.seq_link == 3 && ui_app.bank.cur == 2);
    q->step[0].note[0] = 63;
    ev_idle(60);
    preset_button(3);                                                    // Modular/Preset 1, linked to pattern 3
    ev_idle(60);
    CHECK(!ui_app.ui.preset_edited);
    q->step[1].note[0] = 70;                                             // a note in the pattern is no edit of the preset
    ev_idle(60);
    CHECK(!ui_app.ui.preset_edited);
    static char txt[STORAGE_FILE_MAX];
    CHECK(storage_read("presets/Modular/Preset 1.preset", txt, sizeof txt) > 0 && strstr(txt, "\npat 3\n") && !strstr(txt, "step "));
    type_step(1);                                                        // FM, new: no link, the sequencer is left alone
    CHECK(ui_app.ui.seq_link == 0 && ui_app.bank.cur == 2);
    preset_button(5);
    ev_turn(CTL_ENC_B, 1);
    CHECK(ui_app.bank.cur == 0 && q->step[0].note[0] == 61);
    type_step(-1);                                                       // the Modular sound again, and its pattern as it is now
    CHECK(ui_app.bank.cur == 2 && q->step[0].note[0] == 63 && q->step[1].note[0] == 70);
    type_step(1);
    preset_button(1);                                                    // the browser: tried, it leaves the sequencer; kept, it goes to its pattern
    ev_turn(CTL_ENC_A, 1);
    ev_tap(CTL_JOY_SW); ev_turn(CTL_ENC_A, 1); ev_idle(40);
    CHECK_EQ(ui_app.rack.cfg.type, SYNTH_MODULAR);
    CHECK_EQ(ui_app.bank.cur, 0);
    ui_app.bank.chain_on = 1;
    ev_tap(CTL_JOY_SW);
    CHECK(ui_app.bank.cur == 2 && !ui_app.bank.chain_on);
    q->running = true;                                                   // while it runs: at the end of the playing pattern
    preset_button(5);
    ev_turn(CTL_ENC_B, 1);
    CHECK(ui_app.bank.cur == 2 && ui_app.bank.next == 3);
    q->running = false;
    ev_idle(2);
    ui_app.ui.seq_link = 3; app_seq_link(&ui_app);
    ev_idle(900);
    CHECK(storage_remove("system/config/pattern3.cfg"));                 // its file is gone: blank
    ui_fresh();
    CHECK(ui_app.bank.cur == 2 && ui_app.ui.seq_link == 3);
    for (int i = 0; i < SEQ_MAX_STEPS; i++) CHECK(seq_step_is_rest(&q->step[i]));
    CHECK_EQ(ui_app.bank.pat[0].step[0].note[0], 61);                    // (the others are there)
}

TEST(preset_without_a_card_says_so) {
    ui_fresh();                                                          // (no RAM card: nothing can be written)
    preset_button(3);
    CHECK_STR(ui_app.preset, "");
    CHECK(popup_info_showing(&ui_app.popup) || popup_modal(&ui_app.popup));
}

// The cables (rack_cable_t, ADR-054: the whole audio path): their levels, a Mixer's input, the OUT; saved with the patch, read back the same.
TEST(a_patch_keeps_its_cables) {
    ui_fresh();
    rack_t *r = &ui_app.rack;
    rack_clear(r);
    CHECK(rack_insert_row(r, 0, 0, MOD_OSC));
    CHECK(rack_insert_row(r, 1, 0, MOD_FILTER));
    CHECK(rack_insert_row(r, 2, 1, MOD_MIXER));
    CHECK(rack_insert_row(r, 3, 0, MOD_LFO));
    CHECK(rack_audio_connect(r, 0, 2, 2));                       // into the mixer's third input
    r->cable[0].amt = 0.4f;
    CHECK(rack_audio_connect(r, 0, 1, 0));
    CHECK(rack_audio_connect(r, 1, RACK_OUT, 0));
    CHECK(rack_audio_connect(r, 2, RACK_OUT, 0));
    CHECK(rack_mod_connect(r, 3, 1, 0));
    CHECK(rack_mod_connect(r, 3, 0, 0));
    static char txt[STORAGE_FILE_MAX];
    CHECK(patch_to_text(r, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    const rack_t before = *r;
    rack_init(r);
    CHECK(patch_from_text(r, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    CHECK_EQ(r->n_cables, 5);
    CHECK_EQ(r->cable[0].kind, CABLE_AUDIO);
    CHECK_EQ(r->cable[0].from, before.slot[0].id);
    CHECK_EQ(r->cable[0].to, before.slot[2].id);
    CHECK_EQ(r->cable[0].param, 2);
    CHECK_EQ((int)(r->cable[0].amt * 100 + 0.5f), 40);
    CHECK(rack_audio_cable(r, 1, RACK_OUT, 0) >= 0 && rack_audio_cable(r, 2, RACK_OUT, 0) >= 0);   // the OUT end is kept
    CHECK_EQ(r->cable[4].kind, CABLE_MOD);
    CHECK_EQ(r->cable[4].to, before.slot[0].id);
    CHECK_EQ(r->slot[3].tgt_id, before.slot[1].id);
    CHECK(rack_has_signal(r, RACK_OUT));
}

// Patch 3 (ADR-054) is the graph: an older file (rows, a MIX, chains) is not read, and the sound stays as it was (no presets to keep).
TEST(an_older_patch_is_not_read) {
    ui_fresh();
    rack_t *r = &ui_app.rack;
    const int count = r->count;
    CHECK(!patch_from_text(r, &ui_app.params, &ui_app.ui, NULL, NULL, "patch 2\nmod 1 OC 0 0 0 0 0 : 3\n"));
    CHECK(!patch_from_text(r, &ui_app.params, &ui_app.ui, NULL, NULL, "patch 1\nmod 1 OC 0 0 0 0 0 : 3\n"));
    CHECK_EQ(r->count, count);
    CHECK(patch_from_text(r, &ui_app.params, &ui_app.ui, NULL, NULL, "patch 3\nmod 1 OC 0 0 0 0 0 : 3\ncable a 1 255 1\n"));
    CHECK_EQ(r->count, 1);
    CHECK(rack_audio_cable(r, 0, RACK_OUT, 0) >= 0);
}
