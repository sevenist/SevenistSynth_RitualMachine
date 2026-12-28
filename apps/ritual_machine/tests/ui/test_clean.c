// Clean up (ADR-068, app/app_clean.c): from the SONGS list, old sample versions no song and no saved sound uses are deleted, asked first.
#include "ui_test.h"
#include "app/app_internal.h"
#include "core/card_layout.h"
#include "core/history.h"

extern int ui_stub_sd;

static char buf[STORAGE_FILE_MAX];

static void put(const char *file, const char *text) { CHECK(storage_write(file, text, (int)strlen(text))); }
static void version(const char *name) {
    char f[80];
    snprintf(f, sizeof f, "system/samples/%s.smp", name);
    put(f, "x");
}
static bool there(const char *name) {
    char f[80];
    snprintf(f, sizeof f, "system/samples/%s.smp", name);
    return storage_read(f, buf, sizeof buf) >= 0;
}
static void start(void) {
    ui_stub_ramcard(true);
    ui_fresh(); app_set_section(&ui_app, true); ev_idle(1);
}
// The SONGS list's last entry, then the steps the look takes.
static void clean_up(void) {
    app_songs_open(&ui_app);
    CHECK(ui_list_pick("Clean up"));
    ev_idle(4);
}
static bool asked(const char *text) {
    const popup_msg_t *m = &ui_app.popup.queue[0];
    return popup_modal(&ui_app.popup) && strstr(m->text, text) != NULL;
}
static void answer(bool yes) {                                              // (No is focused first)
    if (yes) ev_tap(CTL_JOY_LEFT);
    ev_tap(CTL_JOY_SW);
    ev_idle(2);
}

TEST(clean_up_deletes_only_what_no_song_and_no_sound_uses) {
    start();
    version("a~1"); version("a~2"); version("a~3"); version("b~1"); version("kit/c~1"); version("d~1"); version("e~10"); version("e~1");
    version("plain");                                                        // an original: never
    put("system/config/pads.cfg", "pads\npad A1 file a~1\n");              // (the first song's, read when another is loaded)
    ui_fresh(); app_set_section(&ui_app, true); ev_idle(1);
    app_songs_open(&ui_app); CHECK(ui_list_pick("Save as new")); ev_idle(2);      // Song 2: a copy, loaded
    snprintf(ui_app.pads.pad[0].file, sizeof ui_app.pads.pad[0].file, "b~1");
    app_pad_changed(&ui_app, 0);
    put("presets/Bass/Wob.preset", "patch 3\nsmp 4 kit/c~1\n");
    put("system/config/synth_para.cfg", "patch 3\nsmp 2 E~10\n");            // (the card's names ignore case)
    ui_app.history.n = 0;
    history_open(&ui_app.history, "a");
    const uint32_t t1[3] = {1, 2, 3}, t2[3] = {4, 5, 6};
    CHECK(history_add(&ui_app.history, "a~1", "a", "Norm") && history_add(&ui_app.history, "a~2", "a~1", "Rev") && history_add(&ui_app.history, "a~3", "a~2", "Crop"));
    history_set_trim(&ui_app.history, "a~2", t1, t1);
    history_set_trim(&ui_app.history, "a~3", t2, t2);
    CHECK(history_save(&ui_app.history));
    history_close(&ui_app.history);

    clean_up();
    CHECK(asked("Delete 4 old versions"));                                   // a~2, a~3, d~1, e~1
    answer(false);
    CHECK(there("a~2") && there("d~1"));                                     // No: nothing

    clean_up();
    answer(true);
    CHECK(!there("a~2") && !there("a~3") && !there("d~1") && !there("e~1"));
    CHECK(there("a~1"));                                                     // the first song's pad
    CHECK(there("b~1"));                                                     // the loaded one's
    CHECK(there("kit/c~1"));                                                 // a preset's
    CHECK(there("e~10"));                                                    // an engine's sound (and e~1 is not it)
    CHECK(there("plain"));
    history_open(&ui_app.history, "a");
    CHECK_EQ(ui_app.history.n, 1);
    CHECK(history_find(&ui_app.history, "a~1") != NULL);
    ui_stub_ramcard(false);
}

TEST(clean_up_needs_the_whole_card_and_says_when_there_is_nothing) {
    start();
    put("system/config/pads.cfg", "# pads\n");
    clean_up();
    CHECK(!popup_modal(&ui_app.popup));                                      // nothing to delete: no question
    version("a~1");
    put("system/songs/Old/tempo.cfg", "tempo 90\n");                         // a song whose pads cannot be read
    clean_up();
    CHECK(!popup_modal(&ui_app.popup));
    CHECK(there("a~1"));
    put("system/songs/Old/pads.cfg", "# pads\n");
    clean_up();
    CHECK(asked("Delete 1 old version?"));
    answer(false);
    ui_stub_ramcard(false);
}

// An overdubbed backtrack is a version: the one of a song that is not loaded stays too.
TEST(clean_up_keeps_every_songs_backtrack) {
    start();
    version("a~1"); version("a~2"); version("a~3"); version("a~4");
    put("system/config/pads.cfg", "# pads\n");
    put("system/config/track.cfg", "track a~1\nbpm 120\nticks 384\noff 0\n");
    put("system/songs/Old/pads.cfg", "# pads\n");
    put("system/songs/Old/track.cfg", "track a~2\nbpm 120\nticks 384\noff 0\n");
    put("system/songs/Two/pads.cfg", "# pads\n");
    put("system/songs/Two/track.cfg", "track a~3\nbpm 120\nticks 384\noff 0\n");
    clean_up();
    CHECK(asked("Delete 1 old version?"));                                   // a~4
    answer(false);
    ui_stub_ramcard(false);
}

// A version taken out of the middle: the newer one hangs on the older, with the pad's trim there.
TEST(clean_up_history_remove_hangs_the_children_on_the_parent) {
    static history_t h;
    history_init(&h);
    const uint32_t a[3] = {1, 2, 3}, b[3] = {4, 5, 6};
    CHECK(history_add(&h, "s~1", "s", "A") && history_add(&h, "s~2", "s~1", "B") && history_add(&h, "s~3", "s~2", "C"));
    history_set_trim(&h, "s~2", a, a);
    history_set_trim(&h, "s~3", b, b);
    CHECK(history_remove(&h, "s~2"));
    CHECK(!history_remove(&h, "s~2"));
    CHECK_EQ(h.n, 2);
    char parent[HISTORY_NAME];
    history_parent(&h, "s~3", parent);
    CHECK_STR(parent, "s~1");
    CHECK_EQ(history_find(&h, "s~3")->ptrim[0], 1);
}
