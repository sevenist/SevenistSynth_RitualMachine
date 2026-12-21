// The card: the table of what it keeps (framework/control/persist.h: read when it shows up, saved a moment after a change), and what the
// platform found on it is told with popups (hal_storage.h).
#include "app/app_internal.h"
#include "core/keymap.h"
#include "core/curves.h"
#include "core/ui_settings.h"
#include "core/card_layout.h"
#include <stdio.h>
#include <string.h>

#define SETTINGS_SAVE_MS 2000           // after the first change: a few edits in a row make one write

/* ---------------- what the card keeps (KEEP_*) ---------------- */

static app_t *of(void *ctx) { return (app_t *)ctx; }
static int wrote(bool ok) { return ok ? PERSIST_DONE : PERSIST_FAILED; }

// The key layouts (core/keymap.h: a file a layout). Not while the KEYS or MODIFIERS tab is open: they are saved when it is left (app_step).
static bool keys_load(void *ctx)    { (void)ctx; return keymap_load(); }
static int  keys_save(void *ctx)    { (void)ctx; return wrote(keymap_save()); }
static bool keys_changed(void *ctx) { (void)ctx; return keymap_dirty(); }
static bool keys_hold(void *ctx)    { return of(ctx)->menu_open; }
static const persist_def_t keys_keep = {.load = keys_load, .save = keys_save, .changed = keys_changed, .hold = keys_hold, .delay_ms = SETTINGS_SAVE_MS};

static int      curves_text(void *ctx, char *buf, int cap) { (void)ctx; return curves_to_text(buf, cap); }
static bool     curves_parse(void *ctx, const char *txt)   { (void)ctx; return curves_from_text(txt); }
static uint32_t curves_now(void *ctx)                      { (void)ctx; return curves_rev(); }
static const persist_def_t curves_keep = {.path = CURVES_FILE, .to_text = curves_text, .from_text = curves_parse, .rev = curves_now, .delay_ms = SETTINGS_SAVE_MS};

static bool ui_load(void *ctx)    { return ui_settings_load(&of(ctx)->ui, &of(ctx)->rack); }
static int  ui_save(void *ctx)    { return wrote(ui_settings_save(&of(ctx)->ui, &of(ctx)->rack)); }
static bool ui_changed(void *ctx) { return ui_settings_changed(&of(ctx)->ui, &of(ctx)->rack); }
static const persist_def_t ui_keep = {.load = ui_load, .save = ui_save, .changed = ui_changed, .delay_ms = SETTINGS_SAVE_MS};

// The pads (app_pad_changed). Not while the browser tries samples on a pad: that file is not the pad's yet, and each write held the card
// and the UI for a moment (every two seconds).
static int  pads_text(void *ctx, char *buf, int cap) {                 // ... and the kit's quick pages after the pads
    int n = qpages_to_text(&of(ctx)->ui.qp_kit, buf, cap, pads_to_text(&of(ctx)->pads, buf, cap));
    const mapping_t *joy = synth_ui_joy_get(&of(ctx)->ui, true);                  // ... and the stick's two bindings there
    for (int a = 0; a < 2 && n < cap; a++) {
        char t[64];
        if (mapping_to_text(&joy[a], t, sizeof t)) n += snprintf(buf + n, (size_t)(cap - n), "joy %s %s\n", a ? "y" : "x", t);
    }
    return n < cap ? n : cap - 1;
}
static bool pads_parse(void *ctx, const char *txt) {
    if (!pads_from_text(&of(ctx)->pads, txt)) return false;
    qpages_t *q = &of(ctx)->ui.qp_kit;
    memset(q, 0, sizeof *q);
    mapping_t *joy = synth_ui_joy_set(&of(ctx)->ui, true);
    memset(joy, 0, 2 * sizeof *joy);
    for (const char *line = txt; line && *line; line = strchr(line, '\n'), line = line ? line + 1 : NULL) {
        if (qpages_from_line(q, line)) continue;
        char w[4];
        int at = 0;
        mapping_t mp;
        if (!strncmp(line, "joy ", 4) && sscanf(line, "joy %3s %n", w, &at) == 1 && at && (!strcmp(w, "x") || !strcmp(w, "y")) && mapping_parse(line + at, &mp))
            joy[w[0] == 'y'] = mp;
    }
    return true;
}
static bool pads_hold(void *ctx)                     { return of(ctx)->ui.br_open == BROWSE_PAD; }
static const persist_def_t pads_keep = {.path = app_pads_path, .to_text = pads_text, .from_text = pads_parse, .hold = pads_hold, .delay_ms = SETTINGS_SAVE_MS};

static int  fx_text(void *ctx, char *buf, int cap) { return pads_fx_to_text(&of(ctx)->pads.fx, buf, cap); }
static bool fx_parse(void *ctx, const char *txt)   { return pads_fx_from_text(&of(ctx)->pads.fx, txt); }
static const persist_def_t fx_keep = {.path = app_fx_path, .to_text = fx_text, .from_text = fx_parse, .delay_ms = SETTINGS_SAVE_MS};

// The sections' key maps (core/sections.h): what differs from the factory's, as the F KEYS tab left it.
#define SECTIONS_FILE STORAGE_DIR_CONFIG "/sections.cfg"
static int  sec_text(void *ctx, char *buf, int cap) { return sections_to_text(&of(ctx)->secmap, buf, cap); }
static bool sec_parse(void *ctx, const char *txt)   { return sections_from_text(&of(ctx)->secmap, txt); }
static const persist_def_t sec_keep = {.path = SECTIONS_FILE, .to_text = sec_text, .from_text = sec_parse, .delay_ms = SETTINGS_SAVE_MS};

static const persist_def_t *const KEEP[KEEP_COUNT] = {
    [KEEP_KEYS] = &keys_keep, [KEEP_SONG] = &app_song_keep, [KEEP_TEMPO] = &app_tempo_keep, [KEEP_TRACK] = &app_track_keep, [KEEP_CURVES] = &curves_keep, [KEEP_STATE] = &app_state_keep, [KEEP_SEQ] = &app_seq_keep,
    [KEEP_PSEQ] = &app_pseq_keep, [KEEP_SSEQ] = &app_sseq_keep, [KEEP_UI] = &ui_keep, [KEEP_PADS] = &pads_keep, [KEEP_PADS_FX] = &fx_keep, [KEEP_SECTIONS] = &sec_keep,
};

void app_keep_init(app_t *app) { persist_init(&app->keep, KEEP, app->keep_item, KEEP_COUNT, app, g_storage_buf, STORAGE_FILE_MAX); }

void app_autosave(app_t *app, uint32_t now) { persist_poll(&app->keep, now, audio_sd_state() != SD_NONE); }

void app_save_now(app_t *app) {
    if (audio_sd_state() == SD_NONE) return;
    app_engines_save(app);
    persist_save_all(&app->keep, audio_millis());
}

// The card changed (inserted, removed, or its files were listed): the sampler modules look their file up again.
// What it keeps follows it: a card that shows up gives its files, except for what was changed meanwhile (that is written to it).
void app_check_sd(app_t *app) {
    const uint32_t gen = audio_sd_generation();
    if (gen == app->sd_gen) return;
    app->sd_gen = gen;
    if (app->ui.br_open) app_browse_close(app, false);                      // (the folder it shows may be gone)
    app->lib_missing = 0;                                               // the pads' files are looked for again (app_pads_resolve)
    app->track_missing = false;
    app->lib_dirty = true;
    app->rec_next = 0;
    memset(app->lib_stamp, 0, sizeof app->lib_stamp);
    history_close(&app->history);                                          // (another card, or none: read again when asked for)
    if (audio_sd_state() != SD_NONE) {
        app_engines_card(app);                                          // the sounds of the other engines
        persist_card(&app->keep, audio_millis());
    }
    app_import_card(app);
    if (in_pads(app)) audio_pads_build(&app->pads, &app->rack);         // the samples are looked up again by name
    else audio_build_patch(&app->rack, &app->params);                  // (the card's sound: a patch of its own)
    app->dirty = true;
}

/* ---------------- card events (hal_storage.h): what the platform found, told with popups (framework/ui/notices.h) ---------------- */

#define CARD_QUIET_MS 5000              // no "Card inserted" in the first seconds after start (the boot-time mount)

void app_card_events(app_t *app) {
    static const char *const folders[STORAGE_FOLDER_COUNT] = STORAGE_FOLDERS;
    storage_event_t ev;
    while (storage_poll_event(&ev)) {
        const uint32_t now = audio_millis();
        notice_card(&app->popup, &ev, folders, STORAGE_FOLDER_COUNT, now, now - app->boot_ms < CARD_QUIET_MS);
        app->dirty = true;
    }
}
