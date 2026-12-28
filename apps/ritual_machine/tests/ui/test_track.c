// The backtrack (ADR-067): "Capture song" in the Pads Rec list, the song's track.cfg, what the engine is told, the synth's switch.
#include "ui_test.h"
#include <stdlib.h>
#include "app/app_internal.h"
#include "core/card_layout.h"
#include "core/ui_screen.h"

extern int ui_stub_cap_state, ui_stub_cap_bar, ui_stub_track_index, ui_stub_track_ticks, ui_stub_track_level;
extern int ui_stub_cap_loop, ui_stub_cap_listening, ui_stub_track_from, ui_stub_track_from_level, ui_stub_track_from_start;
extern char ui_stub_cap_name[];
extern int ui_stub_renders, ui_stub_render_op, ui_stub_render_amount, ui_stub_render_amount2;
extern char ui_stub_render_src[];
extern uint32_t ui_stub_render_from, ui_stub_render_to, ui_stub_track_start, ui_stub_track_end;
extern uint32_t ui_stub_cap_limit;
void ui_stub_capture_sound(uint32_t frames);

#define SHIFT CTL_BTN_3
static char buf[STORAGE_FILE_MAX];
static bool on_card(const char *file) { return storage_read(file, buf, sizeof buf) >= 0; }
static void shift_play(void) { ev_press(SHIFT); ev_tap(CTL_PLAY); ev_release(SHIFT); }
static bool list_pick(const char *label) {
    shift_play();
    for (int i = 0; i < POPUP_CHOICES; i++) ev_tap(CTL_JOY_UP);
    const bool ok = ui_list_pick(label);
    ev_idle(1);
    return ok;
}
// A song of one bar twice (16 sixteenths, one hit) at 120 BPM, in the Pads section.
static void a_song(void) {
    ui_stub_ramcard(false); ui_stub_ramcard(true);                      // an empty card
    ui_fresh();
    ui_app.seq.bpm = 120;
    app_set_section(&ui_app, true);
    ev_idle(1);
    pseq_toggle(&ui_app.pbank.pat[0], 0, 0);
    ui_app.pbank.song[0].rep = 2;
    ev_idle(1);
}
static void capture_it(void) {
    CHECK(list_pick("Capture song"));
    ev_idle(3);
    CHECK(ui_app.pads_run);
    ui_stub_capture_sound(ui_stub_cap_limit);
    ev_idle(3);
}

TEST(capture_song_records_one_pass_of_the_chain_and_it_becomes_the_songs_backtrack) {
    a_song();
    CHECK(!ui_app.pbank.song_on);
    CHECK(list_pick("Capture song"));
    CHECK_EQ(ui_stub_cap_state, CAPTURE_ST_ARMED);
    CHECK_EQ(ui_stub_cap_bar, CAPTURE_AT_CLOCK);                        // armed before the run, so that it begins with it
    CHECK_EQ(ui_stub_cap_limit, 2u * 96000u);                           // two bars at 120 BPM
    ev_idle(3);
    CHECK(ui_app.pads_run && ui_app.pbank.song_on && ui_app.pbank.sel == 0);
    ui_stub_capture_sound(ui_stub_cap_limit);
    ev_idle(3);
    CHECK_EQ(ui_app.capture.stage, 0);
    CHECK_STR(ui_app.track.file, "track1");
    CHECK_EQ(ui_app.track.ticks, 2 * 4 * 96);
    CHECK_EQ(ui_app.track.bpm, 120);
    CHECK(!ui_app.pbank.song_on && !ui_app.pads_run);                   // the song's settings are as they were
    ev_idle(900);
    CHECK(on_card("system/config/track.cfg") && strstr(buf, "track track1\n") && strstr(buf, "ticks 768\n"));

    app_set_section(&ui_app, false);                                    // the synth plays it on its clock
    ev_idle(3);
    CHECK(ui_stub_track_index >= 0);
    CHECK(ui_stub_track_ticks == 768 && ui_stub_track_level == 100);
    ui_fresh();                                                          // a restart: the song still has it
    ev_idle(3);
    CHECK_STR(ui_app.track.file, "track1");
    CHECK(ui_app.track.ticks == 768 && ui_app.track.bpm == 120);
}

TEST(a_song_capture_stopped_early_leaves_no_backtrack_and_the_song_as_it_was) {
    a_song();
    CHECK(list_pick("Capture song"));
    ev_idle(3);
    ui_stub_capture_sound(30000);
    ev_tap(CTL_PLAY);                                                    // the run stopped by hand
    ev_idle(5);
    CHECK_EQ(ui_app.capture.stage, 0);
    CHECK_STR(ui_app.track.file, "");
    CHECK(!ui_app.pbank.song_on && !ui_app.pads_run);
    a_song();                                                            // an empty song: nothing to capture
    pseq_toggle(&ui_app.pbank.pat[0], 0, 0);
    CHECK(list_pick("Capture song"));
    CHECK_EQ(ui_stub_cap_state, CAPTURE_ST_IDLE);
}

TEST(the_backtrack_is_each_songs_own_and_switched_off_in_the_synths_rec_list) {
    a_song();
    capture_it();
    CHECK_STR(ui_app.track.file, "track1");
    app_songs_open(&ui_app);
    for (int i = 0; i < POPUP_CHOICES; i++) ev_tap(CTL_JOY_UP);
    CHECK(ui_list_pick("New song"));
    ev_idle(3);
    CHECK_STR(ui_app.track.file, "");                                    // another song has its own (none)
    app_songs_open(&ui_app);
    for (int i = 0; i < POPUP_CHOICES; i++) ev_tap(CTL_JOY_UP);
    CHECK(ui_list_pick("Song 1"));
    ev_idle(3);
    CHECK_STR(ui_app.track.file, "track1");

    app_set_section(&ui_app, false);
    ev_idle(3);
    CHECK(ui_stub_track_level == 100);
    CHECK(list_pick("Backtrack: On"));
    ev_idle(1);
    CHECK(ui_app.track.off && ui_stub_track_level == 0);
    CHECK(list_pick("Backtrack: Off"));
    ev_idle(1);
    CHECK(ui_stub_track_level == 100);
    CHECK(list_pick("Playing >"));                                       // a recording of the synth: it is still heard (the engine keeps it out of the take)
    CHECK(ui_list_pick("Record at a sound"));
    ev_idle(1);
    CHECK_EQ(ui_app.capture.stage, 1);
    CHECK(ui_stub_track_level == 100);
    shift_play();
    ev_idle(3);
    CHECK(ui_stub_track_level == 100);
}

/* ---------------- the OUT's page ---------------- */

static void out_page(void) {
    ui_stub_ramcard(false); ui_stub_ramcard(true);
    ui_fresh();
    ui_app.seq.bpm = 120;
    CHECK(synth_ui_go(&ui_app.ui, &ui_app.rack, SYNTH_GO_RACK));
    ui_app.ui.row = NAV_OUT + 1;
    app_draw_frame(&ui_app);
    app_ui_event(&ui_app, UI_LATCH);                                     // the OUT's menu: Edit is what a push does
    CHECK(ui_app.ui.rack_menu);
    app_ui_event(&ui_app, UI_LATCH);
    app_draw_frame(&ui_app);
    CHECK_EQ(ui_app.ui.map_at, NAV_OUT + 1);
    CHECK(screen_shown(&ui_app.ui, &ui_app.rack, TAB_RACK) == &scr_out_screen);
    CHECK_EQ(ui_app.ui.row, scr_out_first_row);
}
static void ev(ui_event_t e) { app_ui_event(&ui_app, e); ev_idle(2); app_draw_frame(&ui_app); }
static void pick(const char *name) {                                     // File, then the sample of that name
    ui_app.ui.row = scr_out_first_row;
    ev(UI_LATCH);
    CHECK_EQ(ui_app.ui.br_open, BROWSE_TRACK);
    char at[PAD_NAME_MAX];
    for (int i = 0; i < 10 && !(browse_ui_file(&ui_app.ui, at, sizeof at) && !strcmp(at, name)); i++) ev(UI_NAV_DOWN);
    CHECK_STR(at, name);
}

TEST(the_outs_page_loads_a_loop_that_plays_along) {
    out_page();
    ev(UI_NAV_DOWN);
    CHECK_EQ(ui_app.ui.row, scr_out_first_row);                          // no file: nothing else to set
    pick("demo1");
    CHECK_STR(ui_app.track.file, "");                                    // only highlighted
    ev(UI_BACK);
    CHECK(!ui_app.ui.br_open && !ui_app.track.file[0]);                  // Back: none, as it was
    CHECK_EQ(ui_app.ui.map_at, NAV_OUT + 1);
    pick("demo1");
    ev(UI_LATCH);
    ev_idle(3);
    CHECK(!ui_app.ui.br_open);
    CHECK_STR(ui_app.track.file, "demo1");                               // 2 s: at 120 BPM one bar
    CHECK(ui_app.track.ticks == 384 && ui_app.track.bpm == 120 && ui_app.track.level == 100 && !ui_app.track.off);
    CHECK(ui_stub_track_index == 1 && ui_stub_track_ticks == 384 && ui_stub_track_level == 100);

    const int file = scr_out_first_row;
    ui_app.ui.row = file + 1;                                            // Play
    ev(UI_LATCH);
    CHECK(ui_app.track.off && ui_stub_track_level == 0);
    ev(UI_LATCH);
    CHECK(!ui_app.track.off && ui_stub_track_level == 100);
    ui_app.ui.row = file + 2;                                            // Lvl: a push takes it, then the joystick
    ev(UI_LATCH);
    for (int i = 0; i < 10; i++) ev(UI_NAV_LEFT);
    ev(UI_LATCH);
    CHECK(ui_app.track.level == 80 && ui_stub_track_level == 80);
    ui_app.ui.row = file + 3;                                            // Length: twice the bars, twice as fast
    ev(UI_LATCH);
    ev(UI_NAV_RIGHT);
    ev(UI_LATCH);
    CHECK(ui_app.track.ticks == 768 && ui_app.track.bpm == 240 && ui_stub_track_ticks == 768);

    ev_idle(900);                                                        // kept in the song, found again at a restart
    CHECK(on_card("system/config/track.cfg") && strstr(buf, "level 80\n"));
    ui_fresh();
    ev_idle(3);
    CHECK_STR(ui_app.track.file, "demo1");
    CHECK(ui_app.track.ticks == 768 && ui_app.track.level == 80 && ui_stub_track_level == 80);
}

TEST(the_outs_page_removes_the_backtrack_and_back_is_the_map_on_the_out) {
    out_page();
    pick("demo0");
    ev(UI_LATCH);
    ev_idle(3);
    CHECK_STR(ui_app.track.file, "demo0");
    ui_app.ui.row = scr_out_first_row + 11;
    ev(UI_LATCH);
    CHECK(!ui_app.track.file[0] && ui_stub_track_index == -1);
    CHECK_EQ(ui_app.ui.row, scr_out_first_row);
    ev(UI_BACK);
    CHECK(ui_app.ui.map_at == 0 && ui_app.ui.row == NAV_OUT + 1);
}

// Its reels turn: the page asks for frames while the sequencer runs, and only with something to turn for.
TEST(the_outs_page_moves_while_the_backtrack_plays) {
    out_page();
    CHECK(!synth_ui_shows_playhead(&ui_app.ui, &ui_app.rack));
    pick("demo0");
    ev(UI_LATCH);
    ev_idle(3);
    CHECK(synth_ui_shows_playhead(&ui_app.ui, &ui_app.rack));
    ui_app.track.off = 1;
    CHECK(!synth_ui_shows_playhead(&ui_app.ui, &ui_app.rack));
}

TEST(a_song_from_before_the_level_plays_its_backtrack_in_full) {
    ui_stub_ramcard(false); ui_stub_ramcard(true);
    storage_write("system/config/track.cfg", "track demo2\nbpm 90\nticks 1536\noff 0\n", 40);
    ui_fresh();
    ev_idle(3);
    CHECK_STR(ui_app.track.file, "demo2");
    CHECK(ui_app.track.level == 100 && ui_app.track.ticks == 1536);
}

TEST(a_backtracks_length_is_guessed_from_the_tempo_and_steps_through_the_bars) {
    backtrack_t t;
    backtrack_clear(&t);
    backtrack_take(&t, "x", 48000 * 8, 48000, 118);                      // 8 s: 4 bars at 120
    CHECK(t.ticks == 4 * 384 && t.bpm == 120);
    backtrack_take(&t, "x", 44100 * 2, 44100, 70);                       // 2 s: 2 beats at 60, 1 bar at 120
    CHECK(t.ticks == 192 && t.bpm == 60);
    char s[16];
    static const char *const up[] = {"3 beats", "1 bar", "2 bars", "3 bars", "4 bars", "6 bars"};
    for (int i = 0; i < 6; i++) { backtrack_step_length(&t, 1); backtrack_length_text(t.ticks, s, sizeof s); CHECK_STR(s, up[i]); }
    t.ticks = 384 * 21 / 4;                                              // a captured song of 5.25 bars
    backtrack_length_text(t.ticks, s, sizeof s);
    CHECK_STR(s, "5.25 bars");
    backtrack_step_length(&t, -1);
    CHECK_EQ(t.ticks, 4 * 384);
    for (int i = 0; i < 40; i++) backtrack_step_length(&t, 1);
    CHECK_EQ(t.ticks, 128 * 384);
    for (int i = 0; i < 40; i++) backtrack_step_length(&t, -1);
    CHECK_EQ(t.ticks, 96);
}

/* ---------------- the overdub ---------------- */

#define START_ROW (scr_out_first_row + 4)
#define END_ROW  (scr_out_first_row + 5)
#define SNAP_ROW (scr_out_first_row + 6)
#define FIT_ROW  (scr_out_first_row + 7)
#define DUB_ROW  (scr_out_first_row + 8)
#define UNDO_ROW (scr_out_first_row + 9)
#define EDIT_ROW (scr_out_first_row + 10)
static void push_row(int row) { ui_app.ui.row = row; ev(UI_LATCH); }
static void a_loop(void) {                                               // demo0 on the page: one bar at 120 BPM, at 80 %
    out_page();
    pick("demo0");
    ev(UI_LATCH);
    ui_app.track.level = 80;
    ev_idle(3);
}
static void dub(uint32_t frames) {                                       // one overdub, the engine recording `frames`
    push_row(DUB_ROW);
    ev_idle(2);
    ui_stub_capture_sound(frames);
    ev_idle(1);
    audio_capture_stop();                                                // (the loop's end, in the engine)
    ev_idle(3);
}

TEST(an_overdub_is_a_new_version_at_full_level_and_undo_goes_back_a_layer) {
    a_loop();
    CHECK(ui_app.ui.track_layers == 0 && !ui_app.seq.running);
    push_row(DUB_ROW);
    CHECK_EQ(ui_stub_cap_loop, 384);
    ev_idle(2);
    CHECK(ui_app.seq.running);                                           // it starts the run, once the file is open
    CHECK_EQ(ui_app.ui.track_dub, TRACK_DUB_WAIT);
    ui_stub_capture_sound(48000);
    ev_idle(1);
    CHECK(ui_app.ui.track_dub == TRACK_DUB_REC && ui_app.ui.track_dub_pct == 50);
    CHECK_STR(ui_app.track.file, "demo0");
    ui_stub_capture_sound(48000);
    audio_capture_stop();
    ev_idle(3);
    CHECK_STR(ui_app.track.file, "demo0~1");
    CHECK(ui_app.track.level == 100 && ui_app.track.ticks == 384 && ui_app.track.bpm == 120);
    CHECK(ui_app.ui.track_dub == TRACK_DUB_NONE && ui_app.ui.track_layers == 1 && ui_app.capture.stage == 0);
    CHECK(ui_stub_track_from == 0 && ui_stub_track_from_level == 80 && ui_stub_track_from_start);     // the loop before plays on to its end
    CHECK(ui_app.seq.running);

    dub(96000);                                                          // a second layer on the first
    CHECK_STR(ui_app.track.file, "demo0~2");
    CHECK_EQ(ui_app.ui.track_layers, 2);
    push_row(UNDO_ROW);
    CHECK_STR(ui_app.track.file, "demo0~1");
    CHECK(ui_app.track.level == 100 && ui_app.ui.track_layers == 1);
    CHECK(!ui_stub_track_from_start && ui_stub_track_from >= 3);         // at once
    push_row(UNDO_ROW);
    CHECK_STR(ui_app.track.file, "demo0");
    CHECK(ui_app.track.level == 80 && ui_app.ui.track_layers == 0 && ui_stub_track_level == 80);       // at the level it had
    push_row(UNDO_ROW);
    CHECK_STR(ui_app.track.file, "demo0");                               // no more

    dub(96000);                                                          // from here a layer of its own: no name is used twice
    CHECK_STR(ui_app.track.file, "demo0~3");
    CHECK_EQ(ui_app.ui.track_layers, 1);
    seq_set_running(&ui_app.seq, false);
    ev_idle(2);
    CHECK_EQ(ui_stub_track_from, -1);
}

TEST(an_overdub_that_is_not_one_whole_pass_adds_nothing) {
    a_loop();
    push_row(DUB_ROW);                                                   // given up by a second push
    ev_idle(2);
    ui_stub_capture_sound(30000);
    push_row(DUB_ROW);
    ev_idle(3);
    CHECK_STR(ui_app.track.file, "demo0");
    CHECK(ui_app.capture.stage == 0 && ui_app.ui.track_dub == TRACK_DUB_NONE && !ui_app.ui.seq_audio);
    push_row(DUB_ROW);                                                   // the sequencer stopped
    ev_idle(2);
    ui_stub_capture_sound(30000);
    seq_set_running(&ui_app.seq, false);
    ev_idle(3);
    CHECK_STR(ui_app.track.file, "demo0");
    CHECK_EQ(ui_app.capture.stage, 0);
    push_row(DUB_ROW);                                                   // another tempo
    ev_idle(2);
    ui_app.seq.bpm = 140;
    ui_stub_capture_sound(30000);
    ev_idle(3);
    CHECK_STR(ui_app.track.file, "demo0");
    CHECK_EQ(ui_app.capture.stage, 0);
    ui_app.seq.bpm = 120;
    dub(50000);                                                          // half a pass, whatever ended it
    CHECK_STR(ui_app.track.file, "demo0");
    push_row(DUB_ROW);                                                   // the section left
    ev_idle(2);
    ui_stub_capture_sound(30000);
    app_set_section(&ui_app, true);
    ev_idle(3);
    CHECK_STR(ui_app.track.file, "demo0");
    CHECK(ui_app.capture.stage == 0 && !ui_app.pads_run);
    app_set_section(&ui_app, false);
    ui_app.track.off = 1;                                                // off: the pass would be without it
    ev_idle(2);
    app_overdub_key(&ui_app);
    CHECK_EQ(ui_app.capture.stage, 0);
}

TEST(the_overdubs_undo_is_there_after_a_restart_and_the_rec_key_gives_one_up) {
    a_loop();
    dub(96000);
    ev_idle(900);
    ui_fresh();
    ev_idle(3);
    CHECK_STR(ui_app.track.file, "demo0~1");
    CHECK_EQ(ui_app.ui.track_layers, 1);
    app_overdub_undo(&ui_app);
    CHECK_STR(ui_app.track.file, "demo0");
    CHECK_EQ(ui_app.track.level, 80);
    ev_idle(2);
    app_overdub_key(&ui_app);
    CHECK_EQ(ui_app.capture.stage, 1);
    ev_idle(2);
    ui_stub_capture_sound(100);
    shift_play();
    ev_idle(3);
    CHECK_EQ(ui_app.capture.stage, 0);
    CHECK(!popup_modal(&ui_app.popup));
    CHECK_STR(ui_app.track.file, "demo0");
}

/* ---------------- Fit ---------------- */

static uint32_t track_frames(void) {
    audio_sample_info_t in;
    const int i = audio_sample_find(ui_app.track.file);
    return i >= 0 && audio_sample_info(i, &in) ? in.frames : 0;
}

TEST(fit_makes_a_version_at_the_machines_tempo_from_the_unstretched_sample) {
    a_loop();                                                            // 2 s, a bar at 120
    const int before = ui_stub_renders;
    push_row(FIT_ROW);
    CHECK(ui_stub_renders == before && ui_app.render.stage == 0);        // at 120 already
    ui_app.seq.bpm = 100;
    push_row(FIT_ROW);
    CHECK(ui_stub_renders == before + 1 && ui_stub_render_op == PROC_STRETCH && ui_stub_render_amount == 1200000 && ui_stub_render_amount2 == 1);
    ev_idle(3);
    CHECK_STR(ui_app.track.file, "demo0~1");
    CHECK(ui_app.track.bpm == 100 && ui_app.track.ticks == 384 && ui_app.track.level == 80 && track_frames() == 115200);
    CHECK(ui_app.ui.track_dub == TRACK_DUB_NONE && ui_app.ui.track_fit == 1 && ui_app.ui.track_layers == 0 && ui_app.ui.render_pct == -1);
    push_row(FIT_ROW);
    CHECK_EQ(ui_stub_renders, before + 1);                               // nothing to do

    ev(UI_VALUE_INC);                                                    // Tonal, at the same tempo: from the sample before the Fit
    CHECK_EQ(ui_app.ui.track_tonal, 1);
    ev(UI_LATCH);
    ev_idle(3);
    CHECK(ui_stub_render_op == PROC_STRETCH_TONAL && ui_stub_render_amount == 1200000);
    CHECK_STR(ui_stub_render_src, "demo0");
    CHECK_STR(ui_app.track.file, "demo0~2");
    CHECK_EQ(ui_app.ui.track_fit, 2);
    ui_app.seq.bpm = 150;                                                // another tempo: from there too
    push_row(FIT_ROW);
    ev_idle(3);
    CHECK_STR(ui_stub_render_src, "demo0");
    CHECK_EQ(ui_stub_render_amount, 800000);
    CHECK_STR(ui_app.track.file, "demo0~3");
    ui_app.seq.bpm = 120;                                                // its own: the sample itself
    const int made = ui_stub_renders;
    push_row(FIT_ROW);
    ev_idle(3);
    CHECK_STR(ui_app.track.file, "demo0");
    CHECK(ui_stub_renders == made && ui_app.ui.track_fit == 0 && ui_app.track.bpm == 120);
}

TEST(fit_and_overdubs_are_undone_one_by_one) {
    a_loop();
    dub(96000);                                                          // ~1, over 80 %
    ui_app.track.level = 60;
    ui_app.seq.bpm = 100;
    push_row(FIT_ROW);
    ev_idle(3);
    CHECK_STR(ui_stub_render_src, "demo0~1");
    CHECK_STR(ui_app.track.file, "demo0~2");
    CHECK(ui_app.track.level == 60 && ui_app.ui.track_layers == 1 && ui_app.ui.track_fit == 1);
    CHECK(ui_stub_track_from >= 3 && !ui_stub_track_from_start);         // the old one until it is loaded, then at once
    app_overdub_undo(&ui_app);
    CHECK_STR(ui_app.track.file, "demo0~1");
    CHECK(ui_app.track.level == 60 && ui_app.track.bpm == 120 && ui_app.ui.track_layers == 1 && ui_app.ui.track_fit == 0);
    app_overdub_undo(&ui_app);
    CHECK_STR(ui_app.track.file, "demo0");
    CHECK(ui_app.track.level == 80 && ui_app.ui.track_layers == 0);
    push_row(FIT_ROW);                                                   // the same after a restart
    ev_idle(900);
    ui_fresh();
    ev_idle(3);
    CHECK_STR(ui_app.track.file, "demo0~3");
    CHECK(ui_app.ui.track_layers == 0 && ui_app.ui.track_fit == 1);
    app_overdub_undo(&ui_app);
    CHECK_STR(ui_app.track.file, "demo0");
}

TEST(fit_is_refused_or_thrown_away_when_it_does_not_apply) {
    a_loop();
    const int before = ui_stub_renders;
    ui_app.seq.bpm = 20;                                                 // x6
    push_row(FIT_ROW);
    CHECK(ui_stub_renders == before && !ui_app.ui.track_dub);
    ui_app.seq.bpm = 100;
    push_row(DUB_ROW);                                                   // during an overdub
    app_fit_key(&ui_app);
    CHECK_EQ(ui_stub_renders, before);
    push_row(DUB_ROW);
    ev_idle(3);
    CHECK_EQ(ui_app.capture.stage, 0);
    app_fit_key(&ui_app);
    CHECK_EQ(ui_app.ui.track_dub, TRACK_DUB_FIT);
    app_overdub_key(&ui_app);                                            // no overdub and no Undo during it
    app_overdub_undo(&ui_app);
    CHECK(ui_app.capture.stage == 0 && !strcmp(ui_app.track.file, "demo0"));
    ui_app.track.ticks = 768;                                            // another Length meanwhile
    ev_idle(3);
    CHECK_STR(ui_app.track.file, "demo0");
    CHECK(ui_app.render.stage == 0 && ui_app.ui.track_dub == TRACK_DUB_NONE && ui_app.ui.track_fit == 0);
}

/* ---------------- Start and End, and the EDIT page ---------------- */

static void turn(int row, int steps) {                                   // a row's value, latched
    push_row(row);
    CHECK(ui_app.ui.latched);
    for (int i = 0; i < abs(steps); i++) ev(steps > 0 ? UI_VALUE_INC : UI_VALUE_DEC);
    ev(UI_LATCH);
}

TEST(the_loops_start_and_end_are_set_on_the_outs_page) {
    a_loop();                                                            // 96000 frames, a bar at 120
    ui_app.ui.track_snap = PAD_SNAP_OFF;
    turn(START_ROW, 25);                                                 // 25 steps of 1/200
    CHECK(ui_app.track.start == 12000 && ui_app.track.end == 0 && ui_stub_track_start == 12000 && ui_stub_track_end == 0);
    CHECK(ui_app.track.ticks == 384 && ui_app.track.bpm == 137);         // still nearest a bar: the same length, a little slower
    turn(START_ROW, -25);
    turn(END_ROW, -100);
    CHECK(ui_app.track.start == 0 && ui_app.track.end == 48000 && ui_stub_track_end == 48000);
    CHECK(ui_app.track.ticks == 192 && ui_app.track.bpm == 120);         // half of it: half a bar, at its speed
    ev_idle(900);
    CHECK(on_card("system/config/track.cfg") && strstr(buf, "start 0\n") && strstr(buf, "end 48000\n"));
    ui_fresh();                                                          // a restart
    ev_idle(3);
    CHECK(ui_app.track.end == 48000 && ui_stub_track_end == 48000 && ui_app.track.ticks == 192);

    a_loop();
    push_row(SNAP_ROW);                                                  // Zero at first, a push: the next, Off, then Attack
    push_row(SNAP_ROW);
    CHECK_EQ(ui_app.ui.track_snap, PAD_SNAP_ATTACK);
    turn(START_ROW, 1);
    CHECK_EQ(ui_app.track.start, 12000u);                                // the file's first attack
    turn(END_ROW, -1);
    CHECK_EQ(ui_app.track.end, 72000u);                                  // its last
    pick("demo1");                                                       // another file: whole
    ev(UI_LATCH);
    ev_idle(3);
    CHECK(ui_app.track.start == 0 && ui_app.track.end == 0);
    push_row(DUB_ROW);                                                   // locked while a pass is recorded
    ui_app.ui.row = START_ROW;
    ev(UI_VALUE_INC);
    CHECK_EQ(ui_app.track.start, 0u);
    push_row(DUB_ROW);
    ev_idle(3);
}

TEST(a_length_chosen_by_hand_stays_when_the_points_move) {
    backtrack_t t;
    backtrack_clear(&t);
    backtrack_take(&t, "x", 96000 * 3, 48000, 120);                      // 3 bars at 120: 4 are proposed
    CHECK(t.ticks == 4 * 384 || t.ticks == 2 * 384);
    t.ticks = 3 * 384;
    backtrack_set_part(&t, 1000, 0, 96000 * 3, 48000, 120, 120);
    CHECK(t.ticks == 3 * 384 && t.bpm == 120);
    t.ticks = 384 * 3 / 4;                                               // far too slow, on purpose
    backtrack_set_part(&t, 2000, 0, 96000 * 3, 48000, 30, 120);
    CHECK_EQ(t.ticks, 384 * 3 / 4);
    t.start = 5; t.end = 6;                                              // points past a file, or crossed: the whole of it
    CHECK_EQ(backtrack_part(&t, 1000, NULL), 1000u - 994u);
    t.start = 5000; t.end = 9000;
    uint32_t s;
    CHECK(backtrack_part(&t, 1000, &s) == 1000 && s == 0);
}

TEST(fit_and_overdubs_take_the_part_that_loops_and_undo_gives_it_back) {
    a_loop();
    ui_app.track.start = 24000; ui_app.track.end = 72000; ui_app.track.ticks = 192;   // 1 s: 2 beats at 120
    ui_app.seq.bpm = 100;
    push_row(FIT_ROW);
    ev_idle(3);
    CHECK_STR(ui_stub_render_src, "demo0");
    CHECK(ui_stub_render_from == 24000 && ui_stub_render_to == 72000 && ui_stub_render_amount == 1200000);
    CHECK_STR(ui_app.track.file, "demo0~1");
    CHECK(ui_app.track.start == 0 && ui_app.track.end == 0 && ui_app.track.ticks == 192 && track_frames() == 57600);
    ui_app.track.start = 28800; ui_app.track.ticks = 96;                 // its second half, then another tempo: that half in the first sample
    ui_app.seq.bpm = 150;
    push_row(FIT_ROW);
    ev_idle(3);
    CHECK_STR(ui_stub_render_src, "demo0");
    CHECK(ui_stub_render_from == 48000 && ui_stub_render_to == 72000 && ui_stub_render_amount == 800000);
    app_overdub_undo(&ui_app);
    CHECK_STR(ui_app.track.file, "demo0");
    CHECK(ui_app.track.start == 48000 && ui_app.track.end == 72000 && ui_app.track.bpm == 120);

    ui_app.seq.bpm = 120;
    ev_idle(3);
    dub(24000);                                                          // one pass of the part
    CHECK_STR(ui_app.track.file, "demo0~3");
    CHECK(ui_app.track.start == 0 && ui_app.track.end == 0 && ui_app.track.ticks == 96);
    ev_idle(900);
    ui_fresh();                                                          // (the history has the points)
    ev_idle(3);
    app_overdub_undo(&ui_app);
    CHECK_STR(ui_app.track.file, "demo0");
    CHECK(ui_app.track.start == 48000 && ui_app.track.end == 72000);
}

TEST(the_edit_page_opens_on_the_backtracks_sample) {
    a_loop();
    ui_app.track.start = 24000; ui_app.track.end = 72000; ui_app.track.ticks = 192;
    ev_idle(2);
    push_row(EDIT_ROW);
    synth_ui_t *ui = &ui_app.ui;
    CHECK_EQ(ui->smp_ed, SMP_ED_TRACK);
    CHECK_STR(ui->smp_pad.file, "demo0");
    CHECK(ui->smp_pad.start == 24000 && ui->smp_pad.end == 72000);
    ui->edit_op = EDIT_CROP;
    ui->smp_ed_row = 4;                                                  // Apply
    ev(UI_LATCH);
    ev_idle(3);
    CHECK(ui_stub_render_amount == 24000 && ui_stub_render_amount2 == 72000);
    CHECK_STR(ui_app.track.file, "demo0~1");                             // the same loop, the rest cut off
    CHECK_STR(ui->smp_pad.file, "demo0~1");
    CHECK(ui_app.track.start == 0 && ui_app.track.end == 0 && ui_app.track.ticks == 192 && track_frames() == 48000);
    ui->edit_op = EDIT_STRETCH; ui->edit_amt[EDIT_STRETCH] = 200;        // twice as long: twice the Length, not half the speed
    ev(UI_LATCH);
    ev_idle(3);
    CHECK_STR(ui_app.track.file, "demo0~2");
    CHECK(ui_app.track.ticks == 384 && ui_app.track.bpm == 120 && ui_stub_render_amount2 == 1);
    ui->smp_ed_row = 6;                                                  // Undo
    ev(UI_LATCH);
    CHECK_STR(ui_app.track.file, "demo0~1");
    CHECK_EQ(ui_app.track.ticks, 192);
    ui->smp_ed_row = 5;                                                  // Ver: demo0, ~1, ~2 and round
    ev(UI_VALUE_INC);
    CHECK_STR(ui_app.track.file, "demo0~2");
    ev(UI_VALUE_DEC);
    CHECK_STR(ui_app.track.file, "demo0~1");
    ev(UI_BACK);
    CHECK(!ui->smp_ed && ui->map_at == NAV_OUT + 1 && ui->row == EDIT_ROW);
    CHECK_EQ(ui->track_fit, 3);                                          // the OUT's Undo takes an edit off too
    push_row(UNDO_ROW);
    CHECK_STR(ui_app.track.file, "demo0");
    CHECK(ui_app.track.start == 24000 && ui_app.track.end == 72000 && ui_app.track.ticks == 192 && ui->track_fit == 0);
}

TEST(an_edit_of_the_backtrack_is_not_taken_when_it_changed_meanwhile) {
    a_loop();
    ui_app.track.start = 24000;
    push_row(EDIT_ROW);
    ui_app.ui.edit_op = EDIT_REVERSE;                                    // the same part, the other way round
    ui_app.ui.smp_ed_row = 4;
    ev(UI_LATCH);
    ev_idle(3);
    CHECK_STR(ui_app.track.file, "demo0~1");
    CHECK(ui_app.track.start == 0 && ui_app.track.end == 72000);
    app_ui_event(&ui_app, UI_LATCH);
    ui_app.track.start = 1000;
    ev_idle(4);
    CHECK_STR(ui_app.track.file, "demo0~1");
    CHECK_EQ(ui_app.render.stage, 0);
}
