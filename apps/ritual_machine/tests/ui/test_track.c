// The backtrack (ADR-067): "Capture song" in the Pads Rec list, the song's track.cfg, what the engine is told, the synth's switch.
#include "ui_test.h"
#include "app/app_internal.h"
#include "core/card_layout.h"

extern int ui_stub_cap_state, ui_stub_cap_bar, ui_stub_track_index, ui_stub_track_ticks, ui_stub_track_bpm, ui_stub_track_on;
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
    CHECK(ui_stub_track_ticks == 768 && ui_stub_track_bpm == 120 && ui_stub_track_on);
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
    CHECK(ui_stub_track_on);
    CHECK(list_pick("Backtrack: On"));
    ev_idle(1);
    CHECK(ui_app.track.off && !ui_stub_track_on);
    CHECK(list_pick("Backtrack: Off"));
    ev_idle(1);
    CHECK(ui_stub_track_on);
    CHECK(list_pick("Playing >"));                                       // a recording of the synth: it is still heard (the engine keeps it out of the take)
    CHECK(ui_list_pick("Record at a sound"));
    ev_idle(1);
    CHECK_EQ(ui_app.capture.stage, 1);
    CHECK(ui_stub_track_on);
    shift_play();
    ev_idle(3);
    CHECK(ui_stub_track_on);
}
