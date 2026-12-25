// The play mode (ADR-075): a sound's setting (synth_config.h play_cfg_t), its rows on the SOUND screen (scr_sound.c), and its line in the
// preset text (patch.c). What the engine does with it: tests/engine/test_play_mode.cpp, framework/tests/test_note_fx.cpp.
#include "ui_test.h"
#include "core/patch.h"
#include "core/ui_screen.h"
#include <string.h>

static void fmt(cfg_param_id_t id, char *out, size_t n) { synth_config_format(&ui_app.rack.cfg, id, out, n); }

TEST(play_defaults_are_off_and_every_value_steps_inside_its_range) {
    ui_fresh();
    const play_cfg_t *p = &ui_app.rack.cfg.play;
    CHECK_EQ(p->mode, PLAY_OFF);
    CHECK_EQ(p->snap, 0);
    CHECK_EQ(p->octaves, 1);
    CHECK_EQ(p->gate, 70);
    CHECK_EQ(p->add1, 4);
    CHECK_EQ(p->add2, 7);
    char v[24];
    for (int i = 0; i < 6; i++) synth_config_adjust(&ui_app.rack.cfg, CFGP_PLAY, 1);
    CHECK_EQ(p->mode, PLAY_MODES - 1);                                           // (it stops at its end)
    fmt(CFGP_PLAY, v, sizeof v); CHECK_STR(v, "Echo");
    synth_config_adjust(&ui_app.rack.cfg, CFGP_PLAY, -1);
    synth_config_adjust(&ui_app.rack.cfg, CFGP_PLAY, -1);
    synth_config_adjust(&ui_app.rack.cfg, CFGP_PLAY, -1);
    fmt(CFGP_PLAY, v, sizeof v); CHECK_STR(v, "Arp");
    CHECK_EQ(synth_config_adjust(&ui_app.rack.cfg, CFGP_PLAY, 1), CFG_LIVE);     // no rebuild: the stage is told, the voices stay
    for (int i = 0; i < 40; i++) synth_config_adjust(&ui_app.rack.cfg, CFGP_ARP_OCT, 1);
    CHECK_EQ(p->octaves, 4);
    for (int i = 0; i < 40; i++) synth_config_adjust(&ui_app.rack.cfg, CFGP_PLAY_GATE, -1);
    CHECK_EQ(p->gate, 5);
    for (int i = 0; i < 40; i++) synth_config_adjust(&ui_app.rack.cfg, CFGP_PLAY_GATE, 1);
    CHECK_EQ(p->gate, 100);
    for (int i = 0; i < 40; i++) synth_config_adjust(&ui_app.rack.cfg, CFGP_ARP_SWING, 1);
    CHECK_EQ(p->swing, 75);
    for (int i = 0; i < 40; i++) synth_config_adjust(&ui_app.rack.cfg, CFGP_CHORD, 1);
    CHECK_EQ(p->chord, PLAY_CHORDS - 1);
    fmt(CFGP_CHORD, v, sizeof v); CHECK_STR(v, "7th");
    for (int i = 0; i < 40; i++) synth_config_adjust(&ui_app.rack.cfg, CFGP_ECHOES, 1);
    CHECK_EQ(p->echoes, 8);
    for (int i = 0; i < 40; i++) synth_config_adjust(&ui_app.rack.cfg, CFGP_ECHO_DECAY, 1);
    CHECK_EQ(p->decay, 90);
    for (int i = 0; i < 40; i++) synth_config_adjust(&ui_app.rack.cfg, CFGP_PLAY_RATE, 1);
    fmt(CFGP_PLAY_RATE, v, sizeof v); CHECK_STR(v, "1/32");
    for (int i = 0; i < 40; i++) synth_config_adjust(&ui_app.rack.cfg, CFGP_PLAY_RATE, -1);   // the slowest: a half note (the slow ones are saved after the old ones)
    fmt(CFGP_PLAY_RATE, v, sizeof v); CHECK_STR(v, "1/2");
    synth_config_adjust(&ui_app.rack.cfg, CFGP_PLAY_RATE, 1); fmt(CFGP_PLAY_RATE, v, sizeof v); CHECK_STR(v, "1/2T");
    synth_config_adjust(&ui_app.rack.cfg, CFGP_PLAY_RATE, 1); synth_config_adjust(&ui_app.rack.cfg, CFGP_PLAY_RATE, 1); synth_config_adjust(&ui_app.rack.cfg, CFGP_PLAY_RATE, 1);
    fmt(CFGP_PLAY_RATE, v, sizeof v); CHECK_STR(v, "1/8");
    fmt(CFGP_ARP_ORDER, v, sizeof v); CHECK_STR(v, "Up");
    CHECK_STR(synth_config_label(CFGP_PLAY), "Play");
    CHECK_STR(synth_config_label(CFGP_ECHO_DECAY), "Decay");
}

TEST(play_harmonizer_intervals_follow_the_unit) {
    ui_fresh();
    play_cfg_t *p = &ui_app.rack.cfg.play;
    char v[24];
    fmt(CFGP_HARM_1, v, sizeof v); CHECK_STR(v, "+4 st");
    synth_config_adjust(&ui_app.rack.cfg, CFGP_HARM_UNIT, 1);                    // semitones -> steps of the scale: a third and a fifth
    CHECK_EQ(p->add1, 2);
    CHECK_EQ(p->add2, 4);
    fmt(CFGP_HARM_1, v, sizeof v); CHECK_STR(v, "3rd");
    fmt(CFGP_HARM_2, v, sizeof v); CHECK_STR(v, "5th");
    for (int i = 0; i < 20; i++) synth_config_adjust(&ui_app.rack.cfg, CFGP_HARM_2, 1);
    CHECK_EQ(p->add2, 7);                                                        // an octave is the most in key
    fmt(CFGP_HARM_2, v, sizeof v); CHECK_STR(v, "8ve");
    for (int i = 0; i < 30; i++) synth_config_adjust(&ui_app.rack.cfg, CFGP_HARM_2, -1);
    CHECK_EQ(p->add2, -7);
    fmt(CFGP_HARM_2, v, sizeof v); CHECK_STR(v, "-8ve");
    p->add2 = 0;
    fmt(CFGP_HARM_2, v, sizeof v); CHECK_STR(v, "Off");
    synth_config_adjust(&ui_app.rack.cfg, CFGP_HARM_UNIT, -1);                   // and back
    CHECK_EQ(p->add1, 4);
    p->add2 = 24;
    for (int i = 0; i < 5; i++) synth_config_adjust(&ui_app.rack.cfg, CFGP_HARM_2, 1);
    CHECK_EQ(p->add2, 24);                                                       // two octaves in semitones
}

// The VOICES screen's play rows that are shown now: the mode and the snap always, the rest by the mode.
static int shown(void) {
    int n = 0;
    for (int i = 0; i < scr_play_screen.n; i++) {
        const el_def_t *e = &scr_play_screen.el[i];
        ui_ctx_t c = {&ui_app.ui, &ui_app.rack, e->arg, &ui_app.params, &ui_app.seq};
        if (e->kind == EL_VALUE && e->arg >= CFGP_PLAY && e->arg < CFGP_GENERAL_COUNT && (!e->enabled || e->enabled(&c))) n++;
    }
    return n;
}
static int shown_in(int mode) {
    ui_fresh();
    ui_app.rack.cfg.play.mode = (uint8_t)mode;
    return shown();
}

TEST(play_rows_on_the_voices_screen_follow_the_mode) {
    CHECK_EQ(shown_in(PLAY_OFF), 2);                  // Play, Snap
    CHECK_EQ(shown_in(PLAY_ARP), 2 + 6 + 1);          // + Order Oct Rate Gate Swing Latch, + SeqIn
    CHECK_EQ(shown_in(PLAY_CHORD), 2 + 2 + 1);        // + Chord Inv
    CHECK_EQ(shown_in(PLAY_HARM), 2 + 3 + 1);         // + Unit Add1 Add2
    CHECK_EQ(shown_in(PLAY_DELAY), 2 + 4 + 1);        // + Rate Gate Echoes Decay
    ui_fresh();
    ui_app.rack.cfg.type = SYNTH_INPUT;               // the Input type plays no notes
    ui_app.rack.cfg.play.mode = PLAY_ARP;
    CHECK_EQ(shown(), 0);
}

TEST(play_a_sound_keeps_its_mode_in_its_preset_text) {
    ui_fresh();
    ui_app.rack.cfg.play = (play_cfg_t){PLAY_HARM, 2, 1, 3, 2, 4, 55, 25, 1, 9, 2, 1, -3, 5, 6, 40};
    static char txt[STORAGE_FILE_MAX];
    CHECK(patch_to_text(&ui_app.rack, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    CHECK(strstr(txt, "\nplay 3 2 1 3 2 4 55 25 1 9 2 1 -3 5 6 40\n") != NULL);
    const play_cfg_t saved = ui_app.rack.cfg.play;
    const uint32_t h = patch_hash(&ui_app.rack, &ui_app.params, &ui_app.ui);
    memset(&ui_app.rack.cfg.play, 0, sizeof ui_app.rack.cfg.play);
    CHECK(patch_hash(&ui_app.rack, &ui_app.params, &ui_app.ui) != h);            // a different mode is a different sound (the preset reads as edited)
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    CHECK(memcmp(&ui_app.rack.cfg.play, &saved, sizeof saved) == 0);
    CHECK_EQ(patch_hash(&ui_app.rack, &ui_app.params, &ui_app.ui), h);

    synth_config_play_init(&ui_app.rack.cfg.play);                               // the default one: no line; a file without one reads as the default
    CHECK(patch_to_text(&ui_app.rack, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    CHECK(strstr(txt, "\nplay ") == NULL);
    ui_app.rack.cfg.play.mode = PLAY_ARP;
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    CHECK_EQ(ui_app.rack.cfg.play.mode, PLAY_OFF);

    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL,   // values out of range come back into it
          "patch 3\ntype 0 voices 1 strvoices 32 glide 0 legato 0 fmpatch 0\nplay 9 9 5 99 9 9 1 200 3 99 9 5 99 -99 0 255\n"));
    const play_cfg_t *p = &ui_app.rack.cfg.play;
    CHECK(p->mode < PLAY_MODES && p->snap <= 3 && p->order <= 5 && p->octaves >= 1 && p->octaves <= 4 && p->rate < PLAY_RATES);
    CHECK(p->gate >= 5 && p->swing <= 75 && p->chord < PLAY_CHORDS && p->inv <= 3 && p->add1 >= -7 && p->add1 <= 7 && p->add2 >= -7);
    CHECK(p->echoes >= 1 && p->echoes <= 8 && p->decay <= 90);
}

TEST(play_only_arp_and_echo_send_their_own_notes_to_midi) {
    ui_fresh();
    play_cfg_t *p = &ui_app.rack.cfg.play;
    CHECK(!synth_config_play_makes_notes(&ui_app.rack.cfg));
    p->mode = PLAY_ARP;   CHECK(synth_config_play_makes_notes(&ui_app.rack.cfg));
    p->mode = PLAY_DELAY; CHECK(synth_config_play_makes_notes(&ui_app.rack.cfg));
    p->mode = PLAY_CHORD; CHECK(!synth_config_play_makes_notes(&ui_app.rack.cfg));
    p->mode = PLAY_HARM;  CHECK(!synth_config_play_makes_notes(&ui_app.rack.cfg));
}

// ADR-083: the VOICES tab (in the PRESETS tab's place) holds the voices and the processor's numbers.
TEST(the_voices_tab_sets_the_voices_and_shows_the_cpu) {
    ui_fresh();
    synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_PRESETS);
    ev_idle(1);
    CHECK_STR(tab_name(tab_kind(&ui_app.rack, ui_app.ui.menu_tab)), "VOICES");
    const int v = synth_config_voices(&ui_app.rack.cfg);
    CHECK(ui_app.ui.cpu.ok);
    CHECK_EQ(ui_app.ui.cpu.voices, v);
    CHECK_EQ(ui_app.ui.cpu.all_pct, v * 12 + 8);                            // (the stub's estimate)
    CHECK_EQ(ui_app.ui.row, 1);                                             // Voices
    ev_turn(CTL_ENC_B, 1);
    ev_idle(1);
    CHECK_EQ(synth_config_voices(&ui_app.rack.cfg), v + 1);
    CHECK_EQ(ui_app.ui.cpu.voices, v + 1);                                  // at once, not at the next half second
}

extern bool ui_stub_input_pending;
TEST(a_knob_that_keeps_the_queue_full_does_not_freeze_the_screen) {
    ui_fresh();
    ui_stub_input_pending = true;
    const uint32_t was = ui_app.frame_ms;
    ui_app.dirty = false;
    for (int i = 0; i < 100 && ui_app.frame_ms == was; i++) ev_turn(CTL_ENC_A, 1);
    CHECK(ui_app.frame_ms != was);
    ui_stub_input_pending = false;
}
