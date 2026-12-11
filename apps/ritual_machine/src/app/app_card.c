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
static int  pads_text(void *ctx, char *buf, int cap) { return pads_to_text(&of(ctx)->pads, buf, cap); }
static bool pads_parse(void *ctx, const char *txt)   { return pads_from_text(&of(ctx)->pads, txt); }
static bool pads_hold(void *ctx)                     { return of(ctx)->ui.br_open == BROWSE_PAD; }
static const persist_def_t pads_keep = {.path = PADS_FILE, .to_text = pads_text, .from_text = pads_parse, .hold = pads_hold, .delay_ms = SETTINGS_SAVE_MS};

static int  fx_text(void *ctx, char *buf, int cap) { return pads_fx_to_text(&of(ctx)->pads.fx, buf, cap); }
static bool fx_parse(void *ctx, const char *txt)   { return pads_fx_from_text(&of(ctx)->pads.fx, txt); }
static const persist_def_t fx_keep = {.path = PADS_FX_FILE, .to_text = fx_text, .from_text = fx_parse, .delay_ms = SETTINGS_SAVE_MS};

static const persist_def_t *const KEEP[KEEP_COUNT] = {
    [KEEP_KEYS] = &keys_keep, [KEEP_CURVES] = &curves_keep, [KEEP_STATE] = &app_state_keep, [KEEP_SEQ] = &app_seq_keep,
    [KEEP_PSEQ] = &app_pseq_keep, [KEEP_UI] = &ui_keep, [KEEP_PADS] = &pads_keep, [KEEP_PADS_FX] = &fx_keep,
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
    app->lib_dirty = true;
    app->rec_next = 0;
    memset(app->lib_stamp, 0, sizeof app->lib_stamp);
    if (audio_sd_state() != SD_NONE) {
        app_engines_card(app);                                          // the sounds of the other engines
        persist_card(&app->keep, audio_millis());
        history_load(&app->history);
    }
    app_import_card(app);
    if (in_pads(app)) audio_pads_build(&app->pads, &app->rack);         // the samples are looked up again by name
    else audio_build_patch(&app->rack, &app->params);                  // (the card's sound: a patch of its own)
    app->dirty = true;
}

/* ---------------- card events (hal_storage.h): what the platform found, told with popups ---------------- */

#define CARD_INFO_MS 2000
#define CARD_QUIET_MS 5000              // no "Card inserted" in the first seconds after start (the boot-time mount); errors and questions still show

static void answer_folders(void *ctx, bool yes) {
    (void)ctx;
    if (yes) storage_make_folders();                    // STORAGE_EV_FOLDERS_DONE follows
}

void app_card_events(app_t *app) {
    storage_event_t ev;
    char t[POPUP_TEXT_LEN];
    while (storage_poll_event(&ev)) {
        app->dirty = true;
        switch (ev.kind) {
        case STORAGE_EV_INSERTED:
            if (ev.slow) {
                snprintf(t, sizeof t, "A read takes %u ms (max %u). Samples are off for this card.",
                         (unsigned)((ev.read_us + 500) / 1000), (unsigned)(ev.read_limit_us / 1000));
                popup_error(&app->popup, "SD CARD TOO SLOW", t, NULL, NULL);
            } else if (audio_millis() - app->boot_ms >= CARD_QUIET_MS) {   // a card that was in at power-on is no news
                popup_info(&app->popup, "SD CARD", "Card inserted", 0, audio_millis(), CARD_INFO_MS);
            }
            if (ev.missing) {                           // the card is not set up (or only partly): ask before writing to it
                static const char *const dirs[STORAGE_FOLDER_COUNT] = STORAGE_FOLDERS;
                int n = 0, all = (1 << STORAGE_FOLDER_COUNT) - 1;
                if ((ev.missing & all) == all) n = snprintf(t, sizeof t, "No SynthCore folders on this card. Create them?");
                else {
                    n = snprintf(t, sizeof t, "Missing:");
                    for (int i = 0; i < STORAGE_FOLDER_COUNT && n < (int)sizeof t; i++)
                        if (ev.missing & (1 << i)) n += snprintf(t + n, sizeof t - (size_t)n, " %s", dirs[i]);
                    if (n < (int)sizeof t) snprintf(t + n, sizeof t - (size_t)n, ". Create?");
                }
                popup_ask(&app->popup, "SD CARD", t, false, answer_folders, app);
            }
            break;
        case STORAGE_EV_REMOVED:
            popup_info(&app->popup, "SD CARD", "Card removed", 0, audio_millis(), CARD_INFO_MS);
            break;
        case STORAGE_EV_FOLDERS_DONE:
            if (ev.ok) popup_info(&app->popup, "SD CARD", ev.moved ? "Folders created, old files moved to /system" : "Folders created", 0, audio_millis(), CARD_INFO_MS);
            else popup_error(&app->popup, NULL, "The folders could not be created on the card.", NULL, NULL);
            break;
        default: break;
        }
    }
}
