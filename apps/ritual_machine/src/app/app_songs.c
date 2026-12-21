// The songs (ADR-067): a song is the Pads side, saved by name: the pads and the kit's quick pages (pads.cfg), the FX chains
// (padsfx.cfg), the patterns and the song chain (padseq.cfg, padpatN.cfg), the sample sequencer (smpseq*.cfg) and the tempo
// (tempo.cfg) and the backtrack's record (track.cfg). The samples stay in the shared library. The loaded song saves itself, each file a moment after it changes.
//
// On the card: the first song ("Song 1") is the files in system/config, where the machine kept them before there were songs, so
// nothing has to be moved; every other song is a folder of system/songs with the same files. system/config/song.cfg names the one
// that is loaded ("song <folder>"; no file or no name: the first).
#include "app/app_internal.h"
#include "core/card_layout.h"
#include "core/pads.h"
#include "hal/hal_mem.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SONG_FILE      STORAGE_DIR_CONFIG "/song.cfg"
#define SONG_FIRST     "Song 1"
#define SONGS_MAX      64
#define SONG_SAVE_MS   2000
#define SONG_INFO_MS   2000

char app_pads_path[SONG_PATH_MAX], app_fx_path[SONG_PATH_MAX], app_tempo_path[SONG_PATH_MAX];

static char (*s_names)[AUDIO_NAME_MAX];         // the list's songs ("" = the first), bulk memory
static int s_count;

void app_song_path(const app_t *app, const char *file, char *out, int n) {
    if (app->song[0]) snprintf(out, (size_t)n, STORAGE_DIR_SONGS "/%s/%s", app->song, file);
    else snprintf(out, (size_t)n, STORAGE_DIR_CONFIG "/%s", file);
}

static void name_set(app_t *app, const char *name) {
    snprintf(app->song, sizeof app->song, "%s", name);
    app_song_path(app, "pads.cfg", app_pads_path, SONG_PATH_MAX);
    app_song_path(app, "padsfx.cfg", app_fx_path, SONG_PATH_MAX);
    app_song_path(app, "tempo.cfg", app_tempo_path, SONG_PATH_MAX);
    app_song_path(app, "track.cfg", app_track_path, SONG_PATH_MAX);
}

void app_songs_init(app_t *app) { name_set(app, ""); }

const char *app_song_name(const app_t *app) { return app->song[0] ? app->song : SONG_FIRST; }

/* ---------------- on the card ---------------- */

static int record_text(void *ctx, char *buf, int cap) {
    const int n = snprintf(buf, (size_t)cap, "song %s\n", ((const app_t *)ctx)->song);
    return n < cap ? n : -1;
}
static bool record_parse(void *ctx, const char *txt) {
    if (strncmp(txt, "song ", 5) != 0) return false;
    char name[AUDIO_NAME_MAX];
    size_t len = strcspn(txt + 5, "\r\n");
    if (len >= sizeof name) return false;
    memcpy(name, txt + 5, len);
    name[len] = 0;
    name_set((app_t *)ctx, name);
    return true;
}
static uint32_t record_rev(void *ctx) {
    uint32_t h = 2166136261u;
    for (const char *s = ((const app_t *)ctx)->song; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u;
    return h;
}
const persist_def_t app_song_keep = {.path = SONG_FILE, .to_text = record_text, .from_text = record_parse, .rev = record_rev, .delay_ms = SONG_SAVE_MS};

static int tempo_text(void *ctx, char *buf, int cap) {
    const int n = snprintf(buf, (size_t)cap, "tempo %d\n", ((const app_t *)ctx)->seq.bpm);
    return n < cap ? n : -1;
}
static bool tempo_parse(void *ctx, const char *txt) {
    if (strncmp(txt, "tempo ", 6) != 0) return false;
    const int bpm = atoi(txt + 6);
    if (bpm < 40 || bpm > 240) return false;
    ((app_t *)ctx)->seq.bpm = bpm;
    return true;
}
static uint32_t tempo_rev(void *ctx) { return (uint32_t)((const app_t *)ctx)->seq.bpm; }
const persist_def_t app_tempo_keep = {.path = app_tempo_path, .to_text = tempo_text, .from_text = tempo_parse, .rev = tempo_rev, .delay_ms = SONG_SAVE_MS};

/* ---------------- loading, saving ---------------- */

static const uint8_t SONG_ITEMS[] = {KEEP_PADS, KEEP_PADS_FX, KEEP_PSEQ, KEEP_SSEQ, KEEP_TEMPO, KEEP_TRACK};
#define SONG_ITEM_N (int)(sizeof SONG_ITEMS)

// The loaded song is on the card as it is now (the tempo even unchanged: a song without its file would keep the next one's).
static bool leave(app_t *app) {
    app_save_now(app);
    if (!persist_save(&app->keep, KEEP_TEMPO, audio_millis())) return false;
    if (!persist_save(&app->keep, KEEP_PADS, audio_millis())) return false;     // (a song that is not loaded always says its samples)
    for (int i = 0; i < SONG_ITEM_N; i++)
        if (persist_changed(&app->keep, SONG_ITEMS[i])) return false;
    return true;
}

// Every file of the song written, changed or not: a new folder, or the loaded song under another name.
static bool write_all(app_t *app) {
    bool ok = true;
    app_pseq_unwritten(app);
    app_sseq_unwritten(app);
    for (int i = 0; i < SONG_ITEM_N; i++) ok &= persist_save(&app->keep, SONG_ITEMS[i], audio_millis());
    return ok;
}

// An empty song, the tempo as it is.
static void empty(app_t *app) {
    pads_init(&app->pads);
    memset(&app->ui.qp_kit, 0, sizeof app->ui.qp_kit);
    memset(synth_ui_joy_set(&app->ui, true), 0, 2 * sizeof(mapping_t));        // (a song has its own kit's joystick)
    app_pseq_reset(app);
    app_sseq_init(app);
    memset(&app->track, 0, sizeof app->track);
    app->track_missing = false;
    app_punch_clear(app);
    for (int i = 0; i < SONG_ITEM_N; i++) persist_mark(&app->keep, SONG_ITEMS[i]);
}

// The pads changed under the engine and the library: their files are looked for again, the section's graph is built again.
static void took_effect(app_t *app) {
    app->lib_missing = 0;
    app->lib_tries = 0;
    app->lib_dirty = true;
    app->rec_next = 0;
    memset(app->lib_stamp, 0, sizeof app->lib_stamp);
    if (in_pads(app)) audio_pads_build(&app->pads, &app->rack);
    app->dirty = true;
    app_catch_stale = true;
}

static void say(app_t *app, const char *text) {
    popup_info(&app->popup, "SONGS", text, 0, audio_millis(), SONG_INFO_MS);
    app->dirty = true;
}

// Nothing may be on its way to a pad of the song that is left, and there must be a card. False: said why.
bool app_song_leave_ready(app_t *app) {
    if (audio_sd_state() == SD_NONE) { say(app, "No card"); return false; }
    if (app->capture.stage) { say(app, "Recording: stop it first"); return false; }
    if (app->render.stage) { say(app, "A sample is being made"); return false; }
    audio_pads_stop();
    app->pads_run = false;                              // (the music stops with its song)
    app_pseq_rec_set(app, false);
    if (!leave(app)) { say(app, "The card could not be written"); return false; }
    return true;
}

static void said_song(app_t *app, const char *what) {
    char t[POPUP_TEXT_LEN];
    snprintf(t, sizeof t, "%s%s", what, app_song_name(app));
    say(app, t);
}

static void open_song(app_t *app, const char *name) {
    if (!strcmp(name, app->song)) return;
    if (!app_song_leave_ready(app)) return;
    name_set(app, name);
    empty(app);
    for (int i = 0; i < SONG_ITEM_N; i++) persist_load(&app->keep, SONG_ITEMS[i]);
    persist_save(&app->keep, KEEP_SONG, audio_millis());
    took_effect(app);
    said_song(app, "");
}

// The first "Song N" no song has.
static void free_name(char *out, int n) {
    int top = 1;
    for (int i = 0; i < s_count; i++)
        if (!strncmp(s_names[i], "Song ", 5) && atoi(s_names[i] + 5) > top) top = atoi(s_names[i] + 5);
    snprintf(out, (size_t)n, "Song %d", top + 1);
}

// copy: the loaded song under a new name; not: an empty one.
static void new_song(app_t *app, bool copy) {
    char name[AUDIO_NAME_MAX];
    if (!app_song_leave_ready(app)) return;
    free_name(name, sizeof name);
    name_set(app, name);
    if (!copy) empty(app);
    const bool ok = write_all(app);
    persist_save(&app->keep, KEEP_SONG, audio_millis());
    took_effect(app);
    if (ok) said_song(app, copy ? "Saved as " : "New: ");
    else say(app, "The card could not be written");
}

/* ---------------- the list ---------------- */

static bool song_label(void *ctx, int i, char *out, int n) {
    const app_t *app = (const app_t *)ctx;
    if (i < s_count) snprintf(out, (size_t)n, "%s%s", s_names[i][0] ? s_names[i] : SONG_FIRST, strcmp(s_names[i], app->song) ? "" : " *");
    else snprintf(out, (size_t)n, "%s", i == s_count ? "New song" : i == s_count + 1 ? "Save as new" : "Clean up");
    return false;
}

static void on_song(void *ctx, int i) {
    app_t *app = (app_t *)ctx;
    app->dirty = true;
    if (i < 0) return;
    if (i < s_count) open_song(app, s_names[i]);
    else if (i < s_count + 2) new_song(app, i > s_count);
    else app_clean_start(app);
}

// The first song, then the folders of system/songs.
static void list_songs(void) {
    s_names[0][0] = 0;
    s_count = 1;
    const int total = audio_dir_open("+");
    audio_dir_entry_t e[8];
    for (int k = 0; k < total && s_count < SONGS_MAX;) {
        const int got = audio_dir_read(k, e, 8);
        if (got <= 0) break;
        for (int i = 0; i < got && s_count < SONGS_MAX; i++)
            if (e[i].dir) snprintf(s_names[s_count++], AUDIO_NAME_MAX, "%s", e[i].name);
        k += got;
    }
    audio_dir_close();                                   // (read afresh every time: songs are made and copied)
}

void app_songs_open(app_t *app) {
    if (!s_names) s_names = (char (*)[AUDIO_NAME_MAX])mem_bulk_alloc(SONGS_MAX * AUDIO_NAME_MAX);
    if (!s_names) return;
    if (audio_sd_state() == SD_NONE) { say(app, "No card"); return; }
    list_songs();
    int at = 0;
    for (int i = 0; i < s_count; i++) if (!strcmp(s_names[i], app->song)) at = i;
    popup_choose_labels(&app->popup, "SONGS", s_count + 3, at, song_label, on_song, app);
    app->dirty = true;
}
