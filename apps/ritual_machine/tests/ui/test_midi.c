// MIDI (ADR-070): what comes in plays and is recorded like the keys, keys go out, and SETUP > MACHINE takes the clock from MIDI IN.
#include "ui_test.h"
#include "app/app_internal.h"
#include "control/midi.h"
#include "core/ui_settings.h"

extern void ui_stub_midi_in(int status, int d1, int d2);
extern uint8_t ui_stub_midi_out[64][3];
extern int ui_stub_midi_outs, ui_stub_midi_ext, ui_stub_midi_mbpm, ui_stub_bend, ui_stub_vel, ui_stub_hit_pad, ui_stub_hit_level, ui_stub_hits;
extern int ui_stub_note, ui_stub_note_ons, ui_stub_note_off_last, ui_stub_key_cols;

#define SHIFT CTL_BTN_2
#define F(k) CTL_KEY(0, (k))

static void in(int status, int d1, int d2) { ui_stub_midi_in(status, d1, d2); ev_idle(1); }
static void fresh(void) {
    ui_fresh();
    ui_app.sections = true;
    ev_idle(1);
}

TEST(midi_notes_play_the_synth_with_their_velocity) {
    fresh();
    ui_stub_note_ons = 0;
    in(0x93, 64, 80);                                   // any channel
    CHECK_EQ(ui_stub_note, 64);
    CHECK_EQ(ui_stub_vel, 80);
    in(0x83, 64, 0);
    CHECK_EQ(ui_stub_note_off_last, 64);
    in(0x90, 67, 90);
    in(0x90, 67, 0);                                    // a note on at velocity 0 is a note off
    CHECK_EQ(ui_stub_note_off_last, 67);
    CHECK_EQ(ui_stub_note_ons, 2);
    in(0xE0, 0, 127);                                   // the wheel nearly all the way up
    CHECK(ui_stub_bend > 500 && ui_stub_bend <= 512);
    in(0xE0, 0, 64);
    CHECK_EQ(ui_stub_bend, 0);
}

TEST(midi_notes_are_recorded_like_the_keys) {
    fresh();
    app_seq_rec_set(&ui_app, true);                     // stopped: step entry at the cursor
    ui_app.ui.cursor = 0;
    in(0x90, 55, 100);
    in(0x90, 59, 100);
    in(0x80, 55, 0);
    in(0x80, 59, 0);
    CHECK_EQ(ui_app.seq.step[0].note[0], 55 - ui_app.seq.transpose);
    CHECK_EQ(ui_app.seq.step[0].note[1], 59 - ui_app.seq.transpose);
    CHECK_EQ(ui_app.ui.cursor, 1);                      // the last one up: the next step
}

TEST(midi_notes_from_36_are_the_pads_and_a_held_one_is_let_go_after_a_section_change) {
    fresh();
    in(0x90, 40, 100);                                  // the synth holds it ...
    ev_press(SHIFT); ev_tap(F(SEC_PADS)); ev_release(SHIFT);   // ... and the Pads come up
    in(0x80, 40, 0);
    CHECK_EQ(ui_stub_note_off_last, 40);                // still the synth's note off
    ui_stub_hits = 0;
    in(0x99, 38, 127);                                  // pad A3
    CHECK_EQ(ui_stub_hit_pad, 2);
    CHECK_EQ(ui_stub_hit_level, 15);
    in(0x89, 38, 0);
    in(0x90, 20, 100);                                  // below the pads: nothing
    CHECK_EQ(ui_stub_hits, 1);
}

TEST(midi_the_keys_go_out) {
    fresh();
    ui_stub_midi_outs = 0;
    ev_press(CTL_KEY(2, 0));
    CHECK_EQ(ui_stub_midi_outs, 1);
    CHECK_EQ(ui_stub_midi_out[0][0], 0x90);
    ev_release(CTL_KEY(2, 0));
    CHECK_EQ(ui_stub_midi_outs, 2);
    CHECK_EQ(ui_stub_midi_out[1][0], 0x80);
    CHECK_EQ(ui_stub_midi_out[1][1], ui_stub_midi_out[0][1]);
    in(0x90, 64, 80);                                   // what came in is not sent back
    in(0x80, 64, 0);
    CHECK_EQ(ui_stub_midi_outs, 2);
}

TEST(midi_the_outside_clock_is_a_machine_setting_and_runs_the_section) {
    fresh();
    CHECK_EQ(ui_stub_midi_ext, 0);
    in(0xFA, 0, 0);
    CHECK(!ui_app.seq.running);                         // on the machine's clock Start is not followed
    char val[16];
    synth_config_format(&ui_app.rack.cfg, CFGP_CLOCK, val, sizeof val);
    CHECK_STR(val, "Int");
    CHECK(synth_config_adjust(&ui_app.rack.cfg, CFGP_CLOCK, 1) == CFG_LIVE);
    synth_config_format(&ui_app.rack.cfg, CFGP_CLOCK, val, sizeof val);
    CHECK_STR(val, "Ext");
    static char txt[STORAGE_FILE_MAX];
    ui_settings_to_text(&ui_app.ui, &ui_app.rack, txt, sizeof txt);
    CHECK(strstr(txt, "\nclock ext\n"));
    ui_app.rack.cfg.clock_ext = 0;
    CHECK(ui_settings_from_text(&ui_app.ui, &ui_app.rack, txt));
    CHECK_EQ(ui_app.rack.cfg.clock_ext, 1);
    ui_stub_midi_mbpm = 93400;
    ev_idle(2);
    CHECK_EQ(ui_stub_midi_ext, 1);
    CHECK_EQ(ui_app.seq.bpm, 93);
    in(0xFA, 0, 0);
    CHECK(ui_app.seq.running);
    in(0xFC, 0, 0);
    CHECK(!ui_app.seq.running);
    in(0xFB, 0, 0);
    CHECK(ui_app.seq.running);
    in(0xFC, 0, 0);
    ev_press(SHIFT); ev_tap(F(SEC_PADS)); ev_release(SHIFT);   // Pads: the same three run the clock there
    in(0xFA, 0, 0);
    CHECK(ui_app.pads_run);
    in(0xFC, 0, 0);
    CHECK(!ui_app.pads_run);
    ui_stub_midi_mbpm = 0;
}
