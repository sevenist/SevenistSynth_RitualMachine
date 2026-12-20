// The songs (ADR-067, app/app_songs.c): the Pads side saved by name. The first is the files in system/config, every other one a folder
// of system/songs; the loaded one saves itself and song.cfg names it.
#include "ui_test.h"
#include "app/app_internal.h"
#include "core/card_layout.h"

extern int ui_stub_pads_builds, ui_stub_sd;

static char buf[STORAGE_FILE_MAX];

static void pads_section(void) { ui_fresh(); app_set_section(&ui_app, true); ev_idle(1); }
static bool on_card(const char *file) { return storage_read(file, buf, sizeof buf) >= 0; }
static bool pick(const char *label) {
    app_songs_open(&ui_app);
    for (int i = 0; i < POPUP_CHOICES; i++) ev_tap(CTL_JOY_UP);              // (the list opens on the loaded song)
    const bool ok = ui_list_pick(label);
    ev_idle(1);
    return ok;
}
// Something of each kind that a song holds: a pad's setting, a hit, the song chain, a pattern's settings, the tempo.
static void fill(int k) {
    ui_app.pads.pad[0].tune = (int8_t)k;
    app_pad_changed(&ui_app, 0);
    pseq_toggle(&ui_app.pbank.pat[0], 0, k);
    ui_app.pbank.song[0].rep = (uint8_t)(k + 1);
    ui_app.seq.bpm = 100 + k;
    ev_idle(2);
}
static bool holds(int k) {
    return ui_app.pads.pad[0].tune == k && ui_app.pbank.pat[0].n == 1 && pseq_find(&ui_app.pbank.pat[0], 0, k) >= 0
           && ui_app.pbank.song[0].rep == k + 1 && ui_app.seq.bpm == 100 + k;
}
static bool blank(void) { return ui_app.pads.pad[0].tune == 0 && ui_app.pbank.pat[0].n == 0 && ui_app.pbank.song[0].rep == 1; }

TEST(songs_the_first_is_what_was_there_and_a_new_one_is_empty_in_its_own_folder) {
    ui_stub_ramcard(true);
    pads_section();
    CHECK_STR(app_song_name(&ui_app), "Song 1");
    fill(3);
    const int builds = ui_stub_pads_builds;
    CHECK(pick("New song"));
    CHECK_STR(app_song_name(&ui_app), "Song 2");
    CHECK(blank());
    CHECK_EQ(ui_app.seq.bpm, 103);                                            // (the tempo stays)
    CHECK(ui_stub_pads_builds > builds);                                      // the engine has the new pads
    CHECK(on_card("system/config/pads.cfg") && on_card("system/config/padpat1.cfg") && on_card("system/config/tempo.cfg"));
    CHECK(on_card("system/songs/Song 2/pads.cfg") && on_card("system/songs/Song 2/padseq.cfg") && on_card("system/songs/Song 2/tempo.cfg"));
    CHECK(!on_card("system/songs/Song 2/padpat1.cfg"));                       // an empty pattern has no file
    CHECK(on_card("system/config/song.cfg") && !strcmp(buf, "song Song 2\n"));
    fill(5);
    ev_idle(900);                                                             // the loaded song saves itself
    CHECK(on_card("system/songs/Song 2/padpat1.cfg"));
    CHECK(on_card("system/config/padpat1.cfg") && strstr(buf, "hit 0 3\n") != NULL && strstr(buf, "hit 0 5\n") == NULL);

    CHECK(pick("Song 1"));
    CHECK_STR(app_song_name(&ui_app), "Song 1");
    CHECK(holds(3));
    CHECK(pick("Song 2"));
    CHECK(holds(5));
    CHECK(!persist_changed(&ui_app.keep, KEEP_PADS) && !persist_changed(&ui_app.keep, KEEP_PSEQ) && !persist_changed(&ui_app.keep, KEEP_SSEQ));
    ui_stub_ramcard(false);
}

TEST(songs_save_as_copies_the_loaded_one_and_it_is_loaded_again_after_power_off) {
    ui_stub_ramcard(true);
    pads_section();
    fill(2);
    ui_app.pads.fx.fx_route = 1;
    persist_touch(&ui_app.keep, KEEP_PADS_FX, 0);
    CHECK(pick("Save as new"));
    CHECK_STR(app_song_name(&ui_app), "Song 2");
    CHECK(holds(2));
    CHECK(on_card("system/songs/Song 2/padpat1.cfg") && on_card("system/songs/Song 2/padsfx.cfg") && on_card("system/songs/Song 2/smpseq.cfg"));
    fill(7);                                                                  // only the copy changes
    ev_idle(900);
    ui_fresh();                                                               // power off, power on
    CHECK_STR(app_song_name(&ui_app), "Song 2");
    CHECK_EQ(ui_app.pads.pad[0].tune, 7);
    CHECK_EQ(ui_app.pads.fx.fx_route, 1);
    CHECK_EQ(ui_app.seq.bpm, 107);
    app_set_section(&ui_app, true); ev_idle(1);
    CHECK(pick("Song 1"));
    CHECK_EQ(ui_app.pads.pad[0].tune, 2);
    CHECK_EQ(ui_app.pbank.pat[0].n, 1);
    CHECK_EQ(ui_app.seq.bpm, 102);
    CHECK(pick("New song"));                                                  // Song 2 is taken
    CHECK_STR(app_song_name(&ui_app), "Song 3");
    ui_stub_ramcard(false);
}

TEST(songs_open_from_the_step_settings_and_need_a_card) {
    pads_section();
    ui_app.ui.pseq_setup = true; ui_app.ui.pad_steps = true;
    ui_app.ui.pseq_row = 8;                                                   // Songs, after Tools
    ui_stub_sd = SD_NONE;
    ev_tap(CTL_JOY_SW); ev_idle(1);
    CHECK(!popup_modal(&ui_app.popup));
    ui_stub_sd = -1;
    ui_stub_ramcard(true);
    pads_section();
    ui_app.ui.pseq_setup = true; ui_app.ui.pad_steps = true;
    ui_app.ui.pseq_row = 8;
    ev_tap(CTL_JOY_SW); ev_idle(1);
    CHECK(popup_modal(&ui_app.popup));
    CHECK(ui_list_pick("New song"));
    CHECK_STR(app_song_name(&ui_app), "Song 2");
    ui_stub_ramcard(false);
}
