// Clean up (ADR-068): old sample versions (name~n) that no song and no saved sound uses are deleted, when the user asks; originals
// always stay. It saves everything first, so that the card says what is in use, then reads every place a sample's name is kept: the
// files of system/config (the first song's pads, the synth's sounds), every other song's pads.cfg, every preset, and what is in
// memory. **If one of them cannot be listed or read in full, nothing is deleted.** The deleted versions leave their sample's history,
// their children hang on the parent.
#include "app/app_internal.h"
#include "core/card_layout.h"
#include "core/history.h"
#include "core/patch.h"
#include "hal/hal_mem.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define CLEAN_MAX      256                      // versions looked at in one run
#define CLEAN_FOLDERS  64                       // folders a walk can queue
#define CLEAN_INFO_MS  3000

typedef struct {
    char     ver[CLEAN_MAX][AUDIO_NAME_MAX];    // the version files of the library
    uint8_t  used[CLEAN_MAX];
    char     folder[CLEAN_FOLDERS][AUDIO_NAME_MAX];
    int      n, folders;
    bool     more;                              // more versions than CLEAN_MAX: another run does the rest
    uint32_t generation;                        // the card that was looked at
} clean_t;

static clean_t *s_c;                            // bulk memory, taken at the first Clean up

static void say(app_t *app, const char *text) {
    popup_info(&app->popup, "CLEAN UP", text, 0, audio_millis(), CLEAN_INFO_MS);
    app->dirty = true;
}

/* ---------------- what is in use ---------------- */

static bool same_name(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;     // (the card's names ignore case)
    return true;
}

// A version whose name ends a line of `txt` is in use: so every file of the machine writes a sample's name, last on its line.
static void mark_text(const char *txt) {
    for (const char *line = txt; *line;) {
        size_t len = strcspn(line, "\r\n");
        const char *next = line + len;
        while (len && line[len - 1] == ' ') len--;
        for (int i = 0; i < s_c->n; i++) {
            const size_t nl = strlen(s_c->ver[i]);
            if (nl <= len && same_name(line + len - nl, s_c->ver[i], nl)) s_c->used[i] = 1;
        }
        line = next + strspn(next, "\r\n");
    }
}

static bool mark_file(const char *path) {
    if (storage_read(path, g_storage_buf, STORAGE_FILE_MAX) < 0) return false;
    mark_text(g_storage_buf);
    return true;
}

static void mark_name(const char *name) {
    for (int i = 0; i < s_c->n; i++) {
        const size_t nl = strlen(s_c->ver[i]);
        if (strlen(name) == nl && same_name(name, s_c->ver[i], nl)) s_c->used[i] = 1;
    }
}

// What is loaded: the pads, and the sound's samplers (a sound too large to be saved names its files nowhere else).
static void mark_memory(const app_t *app) {
    audio_sample_info_t from;                                                // (the layer that plays until the backtrack's takes over)
    if (app->track_from.index >= 0 && audio_sample_info(app->track_from.index, &from)) mark_name(from.name);
    if (app->track.file[0]) mark_name(app->track.file);
    for (int k = 0; k < PAD_COUNT; k++) if (app->pads.pad[k].file[0]) mark_name(app->pads.pad[k].file);
    for (int i = 0; i < app->rack.count; i++) {
        const rack_slot_t *s = &app->rack.slot[i];
        audio_sample_info_t in;
        const int index = s->type == MOD_SAMPLER ? (int)(s->v[MP_SM_FILE] + 0.5f) - 1 : -1;
        if (index >= 0 && audio_sample_info(index, &in)) mark_name(in.name);
    }
}

// Whether the folder `parent` (a '^' listing) holds the folder `name`. -1: it could not be listed.
static int has_folder(const char *parent, const char *name) {
    const int total = audio_dir_open(parent);
    if (total < 0) return -1;
    audio_dir_entry_t e;
    for (int i = 0; i < total; i++) {
        if (audio_dir_read(i, &e, 1) != 1) return -1;
        if (e.dir && !strcmp(e.name, name)) return 1;
    }
    return 0;
}

static bool queue(const char *folder, const char *name) {
    if (s_c->folders >= CLEAN_FOLDERS) return false;
    const int n = snprintf(s_c->folder[s_c->folders], AUDIO_NAME_MAX, "%s%s%s", folder, folder[0] ? "/" : "", name);
    if (n < AUDIO_NAME_MAX) s_c->folders++;          // (a longer path holds no library name)
    return true;
}

// The library's version files, folder by folder.
static bool find_versions(void) {
    s_c->n = 0; s_c->folders = 1; s_c->folder[0][0] = 0; s_c->more = false;
    for (int f = 0; f < s_c->folders; f++) {
        char dir[AUDIO_NAME_MAX + 2];
        snprintf(dir, sizeof dir, "~%s", s_c->folder[f]);
        const int total = audio_dir_open(dir);
        if (total < 0) return false;
        for (int i = 0; i < total; i++) {
            audio_dir_entry_t e;
            if (audio_dir_read(i, &e, 1) != 1) return false;
            if (e.dir) { if (!queue(s_c->folder[f], e.name)) return false; continue; }
            if (s_c->n >= CLEAN_MAX) { s_c->more = true; continue; }
            const int n = snprintf(s_c->ver[s_c->n], AUDIO_NAME_MAX, "%s%s%s", s_c->folder[f], s_c->folder[f][0] ? "/" : "", e.name);
            if (n < AUDIO_NAME_MAX) s_c->used[s_c->n++] = 0;
        }
    }
    return true;
}

static bool mark_folder(const char *folder) {                                // its .cfg files
    char dir[AUDIO_NAME_MAX + sizeof STORAGE_DIR_SONGS + 4];
    snprintf(dir, sizeof dir, "!^%s", folder);
    const int total = audio_dir_open(dir);
    if (total < 0) return false;
    for (int i = 0; i < total; i++) {
        audio_dir_entry_t e;
        char path[2 * AUDIO_NAME_MAX + sizeof STORAGE_DIR_SONGS + 2];
        if (audio_dir_read(i, &e, 1) != 1) return false;
        const size_t len = strlen(e.name);
        if (e.dir || len < 4 || strcmp(e.name + len - 4, ".cfg")) continue;
        snprintf(path, sizeof path, "%s/%s", folder, e.name);
        if (!mark_file(path)) return false;
    }
    return true;
}

// Every song after the first has its pads.cfg (app_songs.c writes it when the song is made or left), and track.cfg when it has a
// backtrack (an overdubbed one is a version): all its .cfg files are read. One folder is listed at a time, so the songs' is opened again.
static bool mark_songs(void) {
    const int any = has_folder("^system", "songs");
    if (any <= 0) return any == 0;
    const int total = audio_dir_open("!+");
    if (total < 0) return false;
    for (int i = 0; i < total; i++) {
        audio_dir_entry_t e;
        char path[2 * AUDIO_NAME_MAX];
        if (audio_dir_read(i, &e, 1) != 1) return false;
        if (!e.dir) continue;
        snprintf(path, sizeof path, STORAGE_DIR_SONGS "/%s/pads.cfg", e.name);
        if (!mark_file(path)) return false;
        snprintf(path, sizeof path, STORAGE_DIR_SONGS "/%s", e.name);
        if (!mark_folder(path) || audio_dir_open("!+") != total) return false;
    }
    return true;
}

static bool mark_presets(void) {
    const int any = has_folder("^", "presets");
    if (any <= 0) return any == 0;
    s_c->folders = 1; s_c->folder[0][0] = 0;
    for (int f = 0; f < s_c->folders; f++) {
        char dir[AUDIO_NAME_MAX + 3];
        snprintf(dir, sizeof dir, "!:%s", s_c->folder[f]);
        const int total = audio_dir_open(dir);
        if (total < 0) return false;
        for (int i = 0; i < total; i++) {
            audio_dir_entry_t e;
            char name[2 * AUDIO_NAME_MAX], path[2 * AUDIO_NAME_MAX + 24];
            if (audio_dir_read(i, &e, 1) != 1) return false;
            if (e.dir) { if (!queue(s_c->folder[f], e.name)) return false; continue; }
            snprintf(name, sizeof name, "%s%s%s", s_c->folder[f], s_c->folder[f][0] ? "/" : "", e.name);
            if (!preset_file(name, path, sizeof path) || !mark_file(path)) return false;
        }
    }
    return true;
}

static int unused(void) {
    int n = 0;
    for (int i = 0; i < s_c->n; i++) n += !s_c->used[i];
    return n;
}

/* ---------------- deleting ---------------- */

static void remove_versions(app_t *app) {
    int done = 0, failed = 0;
    for (int i = 0; i < s_c->n; i++) {
        if (s_c->used[i]) continue;
        const char *name = s_c->ver[i];
        char path[sizeof STORAGE_DIR_SAMPLES + AUDIO_NAME_MAX + 8];
        history_open(&app->history, name);                  // (read before the file goes)
        snprintf(path, sizeof path, STORAGE_DIR_SAMPLES "/%s.smp", name);
        if (!storage_remove(path)) { failed++; continue; }
        const int index = audio_sample_find(name);
        if (index >= 0) audio_sample_hide(index);
        if (history_remove(&app->history, name)) history_save(&app->history);
        done++;
    }
    history_close(&app->history);
    audio_dir_close();
    char t[POPUP_TEXT_LEN];
    if (failed) snprintf(t, sizeof t, "Deleted %d, %d could not be", done, failed);
    else snprintf(t, sizeof t, "Deleted %d%s", done, s_c->more ? ". Run it again for the rest" : "");
    say(app, t);
}

static void on_answer(void *ctx, bool yes) {
    app_t *app = (app_t *)ctx;
    app->dirty = true;
    if (!yes) return;
    if (audio_sd_generation() != s_c->generation || audio_sd_state() == SD_NONE) { say(app, "The card changed: nothing deleted"); return; }
    remove_versions(app);
}

// The look, a step after its popup, so that the popup is on screen while the card is read.
static void look(app_t *app) {
    s_c->generation = audio_sd_generation();
    bool ok = find_versions();
    if (ok && s_c->n) {
        mark_memory(app);
        ok = mark_folder(STORAGE_DIR_CONFIG) && mark_songs() && mark_presets();
    }
    audio_dir_close();
    ok &= audio_sd_generation() == s_c->generation;
    if (!ok) { say(app, "Could not read the whole card: nothing deleted"); return; }
    if (!unused()) { say(app, "Nothing to delete"); return; }
    char t[POPUP_TEXT_LEN];
    const int n = unused();
    snprintf(t, sizeof t, n == 1 ? "Delete %d old version? Its Undo goes too" : "Delete %d old versions? Their Undo goes too", n);
    popup_ask(&app->popup, "CLEAN UP", t, false, on_answer, app);
    app->dirty = true;
}

void app_clean_start(app_t *app) {
    if (!s_c) s_c = (clean_t *)mem_bulk_alloc(sizeof(clean_t));
    if (!s_c) { say(app, "No memory"); return; }
    if (!app_song_leave_ready(app)) return;              // (everything on the card, nothing playing or on its way to a pad)
    say(app, "Looking...");
    app->clean_pending = 2;                             // (a step for the popup to be drawn)
}

void app_clean_poll(app_t *app) {
    if (!app->clean_pending || --app->clean_pending) return;
    look(app);
}
