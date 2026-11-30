// The Input synth type (ADR-053): its voice node IN on the map with its one page (the live level as its graph), R1 / R2 on Lvl and Gain,
// the SOUND tab without Voices, a preset keeping its settings, and Shift + Play's list of recordings.
#include "ui_test.h"
#include "core/patch.h"

#define SHIFT CTL_BTN_3

extern int ui_stub_cap_state, ui_stub_cap_bar;
extern uint32_t ui_stub_cap_limit, ui_stub_cap_frames;
extern char ui_stub_cap_name[AUDIO_NAME_MAX];
void ui_stub_capture_sound(uint32_t frames);

TEST(input_type_has_an_in_node_with_its_page) {
    ui_fresh();
    ui_set_type(SYNTH_INPUT);
    nav_graph_t g;
    nav_build(&g, &ui_app.rack);
    CHECK_EQ(g.node[NAV_VOICE].kind, NODE_VOICE);                       // the input on top, row M under it
    CHECK_EQ(g.node[NAV_AMP].kind, NODE_NONE);                          // (no branches: no AMP, no MIX)
    CHECK(synth_ui_node_has_page(&ui_app.rack, NAV_VOICE));
    int defs[UI_NODE_PAGES];
    CHECK_EQ(ui_node_page_list(&ui_app.rack, NAV_VOICE, defs), 1);
    CHECK(synth_ui_open_node(&ui_app.ui, &ui_app.rack, NAV_VOICE, -1));
    page_t pg;
    ui_node_page_now(&pg);
    CHECK_STR(pg.title, "INPUT");
    CHECK_EQ(pg.count, 5);
    CHECK(pg.params[0] == P_IN_JACK && pg.params[1] == P_IN_GAIN && pg.params[2] == P_IN_CHAN && pg.params[3] == P_IN_LEVEL && pg.params[4] == P_IN_REC);
    CHECK(synth_ui_shows_input_meter(&ui_app.ui, &ui_app.rack));       // (redrawn while it shows)
    ev_idle(2);                                                          // (drawn: the meter)
    macro_t t;
    CHECK(synth_ui_node_r_target(&ui_app.rack, NAV_VOICE, 0, &t) && t.kind == MACRO_GLOBAL && t.prm == P_IN_LEVEL);
    CHECK(synth_ui_node_r_target(&ui_app.rack, NAV_VOICE, 1, &t) && t.prm == P_IN_GAIN);
    CHECK(!synth_ui_node_r_target(&ui_app.rack, NAV_VOICE, 2, &t));
    ui_set_type(SYNTH_MODULAR);
    CHECK(!synth_ui_shows_input_meter(&ui_app.ui, &ui_app.rack));
}

TEST(input_type_settings_go_with_the_preset) {
    ui_fresh();
    ui_set_type(SYNTH_INPUT);
    in_params_t *in = &ui_app.params.in;
    in->jack = 1; in->gain = 12; in->chan = IN_CH_DIFF; in->level = 2.5f; in->rec = IN_REC_DRY;
    static char txt[16384];
    CHECK(patch_to_text(&ui_app.rack, &ui_app.params, &ui_app.ui, false, NULL, false, txt, sizeof txt) > 0);
    CHECK(strstr(txt, "\ninput ") != NULL);
    synth_params_default(&ui_app.params);
    ui_app.rack.cfg.type = SYNTH_MODULAR;
    CHECK(patch_from_text(&ui_app.rack, &ui_app.params, &ui_app.ui, NULL, NULL, txt));
    CHECK_EQ(ui_app.rack.cfg.type, SYNTH_INPUT);
    CHECK(in->jack == 1 && in->chan == IN_CH_DIFF && in->rec == IN_REC_DRY);
    CHECK(in->gain > 11.9f && in->gain < 12.1f && in->level > 2.49f && in->level < 2.51f);
    CHECK_EQ(in_gain_db(in), 12);
    in->gain = 13; CHECK_EQ(in_gain_db(in), 12);                         // (the board's 3 dB steps)
    in->gain = 23; CHECK_EQ(in_gain_db(in), 24);
}

// Shift + Play: the Input type's own list (no notes to record); a recording of 1 bar, then where it goes.
TEST(input_type_rec_list_records_the_input) {
    ui_stub_ramcard(false); ui_stub_ramcard(true);
    ui_fresh();
    ui_set_type(SYNTH_INPUT);
    ui_app.seq.bpm = 120;
    ev_press(SHIFT); ev_tap(CTL_PLAY); ev_release(SHIFT);
    CHECK(popup_modal(&ui_app.popup));
    CHECK(ui_list_pick("Record 1 bar"));
    CHECK_EQ(ui_stub_cap_state, CAPTURE_ST_ARMED);
    CHECK(ui_stub_cap_bar == 0 && ui_stub_cap_limit == 96000u);         // the sequencer stopped: at once, 1 bar of 2 s
    CHECK(ui_app.ui.seq_audio && !ui_app.rec.armed);                     // (the notes' Rec is not armed)
    ui_stub_capture_sound(96000);                                        // its length: it stopped by itself
    ev_idle(4);
    CHECK(popup_modal(&ui_app.popup) && !ui_app.ui.seq_audio);           // where does it go? the selected pad (empty), the library
    ev_tap(CTL_JOY_SW);
    const pad_t *p = &ui_app.pads.pad[0];
    CHECK_STR(p->file, ui_stub_cap_name);
    CHECK(p->loop == PAD_LOOP_TRIM && p->grid == PAD_GRID_BAR);           // a length: it loops on the bar
    CHECK_EQ(ui_app.capture.stage, 0);
    // Record (until Shift + Play again), stopped by hand
    ev_press(SHIFT); ev_tap(CTL_PLAY); ev_release(SHIFT);
    CHECK(ui_list_pick("Record"));
    CHECK(ui_stub_cap_state == CAPTURE_ST_ARMED && ui_stub_cap_limit == 300u * 48000u);
    ui_stub_capture_sound(48000);
    ev_press(SHIFT); ev_tap(CTL_PLAY); ev_release(SHIFT);                // stop
    ev_idle(4);
    CHECK(popup_modal(&ui_app.popup));
    ev_tap(CTL_BTN_2);                                                   // Back: the library only
    ev_idle(1);
    CHECK_EQ(ui_app.capture.stage, 0);
    CHECK_EQ(ui_app.rack.cfg.type, SYNTH_INPUT);
}
