// The working state and the presets (core/patch.h). The sound that plays is a working copy: it is written to the card a moment after
// its last change (synth.cfg, with the sequencer) and read back at power-on. A preset is a file of the card's presets folder: Load
// copies one into the working copy, Save and Save as write the working copy out, and nothing else ever changes a preset.
// Each engine (Modular, FM, Strings, Input) has a working sound of its own (the user, 2026-12-04): the SOUND tab's Type, or a preset of
// another engine, puts the one that plays away as it is, its edits and the name of its preset with it, and brings back the one the other
// engine had (app_engine_switch; the start sound the first time). synth.cfg is the one that plays, synth_<engine>.cfg the others.
// The presets: a folder per engine (presets/FM/...), any of them can be loaded.
// The PRESETS tab (scr_preset.c) asks through ui.preset_req; the browser (scr_browse.c, app_library.c) lists the folder.
#include "app/app_internal.h"
#include "core/patch.h"
#include "hal/hal_mem.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STATE_LOOK_MS  250              // how often the sound is compared with what the card holds, and with its preset
#define STATE_SAVE_MS  2000             // ... and how long after its last change it is written (not while a knob still turns)
#define PRESET_INFO_MS 2000

static uint32_t sound_hash(const app_t *app) { return patch_hash(&app->rack, &app->params, &app->ui); }
static bool edited(const app_t *app) { return app->preset[0] && sound_hash(app) != app->preset_hash; }

// The preset the sound counts as coming from (""  = none), unchanged since (`clean`) or not.
static void set_preset(app_t *app, const char *name, bool clean) {
    if (name != app->preset) snprintf(app->preset, sizeof app->preset, "%s", name);
    app->preset_hash = clean ? sound_hash(app) : ~sound_hash(app);
    snprintf(app->ui.preset_name, sizeof app->ui.preset_name, "%s", app->preset);
    app->ui.preset_edited = edited(app);
}

// The sound was replaced as a whole: no note of the old one stays, the pages are made again, the engine gets the new one.
static void sound_replaced(app_t *app, bool fresh) {
    for (int c = 0; c < CTL_COUNT; c++) {
        if (app->in.held[c] && !in_pads(app)) { audio_note_off(app->in.held[c] - 1); audio_midi_send(MIDI_NOTE_OFF, app->in.held[c] - 1, 0); }
        app->in.held[c] = 0;
        app->in.latched[c] = false;
    }
    if (fresh) synth_ui_sound_new(&app->ui, &app->rack); else synth_ui_sound_loaded(&app->ui, &app->rack);
    if (!in_pads(app)) audio_build_patch(&app->rack, &app->params);
    app_catch_stale = true;
    app->dirty = true;
}

/* ---------------- the sounds of the other engines ---------------- */

// An engine's sound as its patch text (with the "from" line), kept in memory: it can be changed with no card, and at once.
typedef enum { ES_ASK, ES_NONE, ES_HAVE } engine_text_t;      // not looked for on the card yet; it has none; here
static struct { char *text; uint8_t state; bool unsaved; } g_es[SYNTH_TYPE_COUNT];
static char    *g_es_mem;
static uint32_t g_es_ms;                                      // when the last one was put away

static void engines_init(void) {
    if (!g_es_mem) g_es_mem = mem_bulk_alloc((size_t)SYNTH_TYPE_COUNT * STORAGE_FILE_MAX);
    for (int t = 0; t < SYNTH_TYPE_COUNT; t++) { g_es[t].text = g_es_mem ? g_es_mem + t * STORAGE_FILE_MAX : NULL; g_es[t].state = ES_ASK; g_es[t].unsaved = false; }
}

// The sound that plays, put away as its engine's. False: too large for a file.
static bool engine_keep(app_t *app) {
    const int t = app->rack.cfg.type;
    if (!g_es[t].text) return true;
    if (patch_to_text(&app->rack, &app->params, &app->ui, true, app->preset, edited(app), g_es[t].text, STORAGE_FILE_MAX) < 0) return false;
    g_es[t].state = ES_HAVE;
    g_es_ms = audio_millis();
    return true;
}

static bool engine_save(int t) {
    char file[48];
    patch_engine_file(t, file, sizeof file);
    if (!g_es[t].unsaved) return true;
    if (!storage_write(file, g_es[t].text, (int)strlen(g_es[t].text))) return false;
    g_es[t].unsaved = false;
    return true;
}

void app_engines_save(app_t *app) { (void)app; for (int t = 0; t < SYNTH_TYPE_COUNT; t++) engine_save(t); }

void app_engines_card(app_t *app) {
    app_engines_save(app);
    for (int t = 0; t < SYNTH_TYPE_COUNT; t++) if (!g_es[t].unsaved) g_es[t].state = ES_ASK;
}

void app_engine_switch(app_t *app, int type) {
    if (type < 0 || type >= SYNTH_TYPE_COUNT || type == app->rack.cfg.type) return;
    const int was = app->rack.cfg.type;
    if (!engine_keep(app)) {
        popup_error(&app->popup, "SOUND", "This sound is too large to be kept: take out macros or modules.", NULL, NULL);
        app->dirty = true;
        return;
    }
    g_es[was].unsaved = g_es[was].text != NULL;
    if (g_es[type].state == ES_ASK && g_es[type].text) {
        char file[48];
        patch_engine_file(type, file, sizeof file);
        g_es[type].state = storage_read(file, g_es[type].text, STORAGE_FILE_MAX) > 0 ? ES_HAVE : ES_NONE;
    }
    char name[PRESET_NAME_MAX] = "";
    bool was_edited = false;
    const bool ok = g_es[type].state == ES_HAVE && patch_from_text(&app->rack, &app->params, &app->ui, name, &was_edited, g_es[type].text) &&
                    app->rack.cfg.type == type;
    if (!ok) {                                               // never played yet: its start sound
        const synth_config_t machine = app->rack.cfg;
        rack_init_engine(&app->rack, (synth_type_t)type);
        synth_config_keep_machine(&app->rack.cfg, &machine);
        synth_params_default(&app->params);
        name[0] = 0;
    }
    sound_replaced(app, !ok);
    set_preset(app, name, !was_edited);
    app_seq_link(app);
    char t[POPUP_TEXT_LEN];
    snprintf(t, sizeof t, "%s", app->preset[0] ? pad_file_base(app->preset) : ok ? "as you left it" : "new sound");
    char title[16];
    snprintf(title, sizeof title, "%s", synth_type_name((synth_type_t)type));
    popup_info(&app->popup, title, t, 0, audio_millis(), PRESET_INFO_MS);
    app->dirty = true;
}

/* ---------------- the working state (synth.cfg) ---------------- */

void app_state_init(app_t *app) {
    engines_init();
    app->preset[0] = 0;
    app->preset_tried = false;
    app->sound_look_ms = audio_millis();
    set_preset(app, "", false);
}

static bool state_load(void *ctx) {
    app_t *app = (app_t *)ctx;
    char name[PRESET_NAME_MAX] = "";
    bool was_edited = false;
    const bool ok = patch_load(PATCH_STATE_FILE, &app->rack, &app->params, &app->ui, name, &was_edited);
    if (ok) {
        synth_ui_sound_loaded(&app->ui, &app->rack);
        set_preset(app, name, !was_edited);
        app_catch_stale = true;
        app->dirty = true;
    }
    return ok;
}

static int state_save(void *ctx) {
    app_t *app = (app_t *)ctx;
    bool too_big = false;
    if (!patch_save(PATCH_STATE_FILE, &app->rack, &app->params, &app->ui, true, app->preset, edited(app), &too_big)) {
        if (!too_big) return PERSIST_FAILED;
        popup_error(&app->popup, "SOUND", "This sound is too large to be saved: take out macros or modules.", NULL, NULL);
        app->dirty = true;                                   // (said once: this very sound is not tried again)
    }
    return PERSIST_DONE;
}

static uint32_t state_rev(void *ctx)  { return sound_hash((const app_t *)ctx); }                    // (the sequencer has its own files: app_seq.c)
static bool     state_hold(void *ctx) { return ((const app_t *)ctx)->ui.br_open == BROWSE_PRESET; }  // a preset is being tried: not the working state

// synth.cfg: written when the sound has been still for a moment.
const persist_def_t app_state_keep = {.load = state_load, .save = state_save, .rev = state_rev, .hold = state_hold,
                                      .delay_ms = STATE_SAVE_MS, .look_ms = STATE_LOOK_MS, .settle = true};

// Every step, a few times a second: is the sound still its preset's, and the engines' sounds that were put away.
static void sound_poll(app_t *app, uint32_t now) {
    if (now - app->sound_look_ms < STATE_LOOK_MS) return;
    app->sound_look_ms = now;
    if (app->ui.br_open == BROWSE_PRESET) return;            // a preset is being tried
    if (now - g_es_ms >= STATE_SAVE_MS && audio_sd_state() != SD_NONE)      // an engine's sound that was put away, one at a look
        for (int t = 0; t < SYNTH_TYPE_COUNT; t++) if (g_es[t].unsaved) { if (!engine_save(t)) g_es_ms = now; break; }
    const bool ed = edited(app);
    if (ed != app->ui.preset_edited) { app->ui.preset_edited = ed; app->dirty = true; }
}

/* ---------------- presets ---------------- */

static bool preset_write(app_t *app, const char *name) {
    char file[PRESET_NAME_MAX + 24], t[POPUP_TEXT_LEN];
    bool too_big = false;
    if (!preset_file(name, file, sizeof file) || !patch_save(file, &app->rack, &app->params, &app->ui, false, NULL, false, &too_big)) {
        popup_error(&app->popup, "PRESETS", too_big ? "This sound is too large for a preset: take out macros or modules." : "The preset could not be written to the card.",
                    NULL, NULL);
        app->dirty = true;
        return false;
    }
    audio_dir_close();                                       // (the folder's list is no longer what the card holds)
    set_preset(app, name, true);
    persist_save(&app->keep, KEEP_STATE, audio_millis());    // (the working state names it at once)
    snprintf(t, sizeof t, "Saved: %s", pad_file_base(name));
    popup_info(&app->popup, "PRESETS", t, 0, audio_millis(), PRESET_INFO_MS);
    app->dirty = true;
    return true;
}

// The first name "Preset N" (N from 1) no preset has in the engine's folder, or in the folder below it the current preset is in.
static bool preset_new_name(const app_t *app, char *out, int n) {
    char dir[PRESET_NAME_MAX], path[PRESET_NAME_MAX + 2];
    const char *engine = synth_type_name((synth_type_t)app->rack.cfg.type), *base = pad_file_base(app->preset);
    const size_t el = strlen(engine);
    if (!strncmp(app->preset, engine, el) && app->preset[el] == '/') snprintf(dir, sizeof dir, "%.*s", (int)(base - app->preset - 1), app->preset);
    else snprintf(dir, sizeof dir, "%s", engine);
    if (audio_dir_open(":") < 0) return false;
    snprintf(path, sizeof path, ":%s", dir);
    const int total = audio_dir_open(path);                  // (not there yet: the write makes it)
    int top = 0;
    audio_dir_entry_t e[BROWSE_PAGE];
    for (int k = 0; k < total;) {
        const int got = audio_dir_read(k, e, BROWSE_PAGE);
        if (got <= 0) break;
        for (int i = 0; i < got; i++)
            if (!e[i].dir && !strncmp(e[i].name, "Preset ", 7) && atoi(e[i].name + 7) > top) top = atoi(e[i].name + 7);
        k += got;
    }
    const int len = snprintf(out, (size_t)n, "%s/Preset %d", dir, top + 1);
    return len > 0 && len < n;
}

static void save_as(app_t *app) {
    char name[PRESET_NAME_MAX];
    if (preset_new_name(app, name, sizeof name)) { preset_write(app, name); return; }
    popup_info(&app->popup, "PRESETS", "No presets folder", 0, audio_millis(), PRESET_INFO_MS);
    app->dirty = true;
}

static void save_answer(void *ctx, bool yes) {
    app_t *app = (app_t *)ctx;
    if (yes) preset_write(app, app->preset);
}

static void init_answer(void *ctx, bool yes) {
    app_t *app = (app_t *)ctx;
    if (!yes) return;
    const synth_config_t machine = app->rack.cfg;            // the machine's settings stay (ui.cfg)
    rack_init_engine(&app->rack, (synth_type_t)machine.type);            // (the same engine)
    synth_config_keep_machine(&app->rack.cfg, &machine);
    synth_params_default(&app->params);
    sound_replaced(app, true);
    set_preset(app, "", false);
}

/* ---------------- a pad's sample on a Sampler ("Edit in rack", the user, 2026-12-24) ---------------- */

// The sound becomes a Sampler on the file through a filter and an amp (rack_init_sample), and the synth's map is on it. The sound that plays is
// asked about first unless nothing is lost by it: a preset, unchanged since it was loaded (or saved); or a sound that is such a Sampler already
// (it keeps its filter and amp as they are: only the file changes, the next sample in the same sound).
static char g_rack_file[PAD_NAME_MAX];

static bool rack_is_sample_sound(const rack_t *r) {
    static const uint8_t want[4] = {MOD_SAMPLER, MOD_FILTER, MOD_GAIN, MOD_ENV};
    if (r->cfg.type != SYNTH_MODULAR || r->count != 4) return false;
    for (int i = 0; i < 4; i++) if (r->slot[i].type != want[i]) return false;
    return true;
}

static void rack_on_show(app_t *app) {
    synth_ui_go(&app->ui, &app->rack, SYNTH_GO_RACK);
    app->ui.row = 1;                                         // (the Sampler's node)
}

static void sample_to_rack_now(app_t *app) {
    if (in_pads(app)) app_set_section(app, false);
    if (app->rack.cfg.type != SYNTH_MODULAR) app_engine_switch(app, SYNTH_MODULAR);
    if (app->rack.cfg.type != SYNTH_MODULAR) return;         // (refused: its popup says why)
    const synth_config_t machine = app->rack.cfg;
    rack_init_sample(&app->rack, 0);
    synth_config_keep_machine(&app->rack.cfg, &machine);
    synth_params_default(&app->params);
    sound_replaced(app, true);
    set_preset(app, "", false);
    app_seq_link(app);
    if (app_sampler_take(app, app->rack.slot[0].id, g_rack_file)) rack_on_show(app);
    app->dirty = true;
}

static void sample_to_rack_answer(void *ctx, bool yes) { if (yes) sample_to_rack_now((app_t *)ctx); }

void app_sample_to_rack(app_t *app, const char *file) {
    if (!file[0]) return;
    snprintf(g_rack_file, sizeof g_rack_file, "%s", file);
    const rack_t *r = &app->rack;
    if (rack_is_sample_sound(r)) {                           // (its Sampler takes the file; the rest stays)
        if (in_pads(app)) app_set_section(app, false);
        if (app_sampler_take(app, r->slot[0].id, g_rack_file)) rack_on_show(app);
        app->dirty = true;
        return;
    }
    const bool kept = r->cfg.type == SYNTH_MODULAR && app->preset[0] && !edited(app);
    if (kept) { sample_to_rack_now(app); return; }
    popup_ask(&app->popup, "EDIT IN RACK", "Put this sample on a new sound? What is not saved is lost.", false, sample_to_rack_answer, app);
    app->dirty = true;
}

static int g_try_type;                                       // the engine that played when the browser opened

bool app_preset_browse_begin(app_t *app) {
    app->preset_tried = false;
    g_try_type = app->rack.cfg.type;
    engine_keep(app);                                        // (a preset of another engine may be chosen)
    return persist_save(&app->keep, KEEP_STATE, audio_millis());      // what plays now is on the card: Back reads it again
}

bool app_preset_try(app_t *app, const char *name) {
    char file[PRESET_NAME_MAX + 24];
    if (!preset_file(name, file, sizeof file) || !patch_load(file, &app->rack, &app->params, &app->ui, NULL, NULL)) return false;
    app->preset_tried = true;
    sound_replaced(app, false);
    return true;
}

void app_preset_browse_end(app_t *app, const char *chosen) {
    if (chosen) {
        if (app->rack.cfg.type != g_try_type && g_es[g_try_type].state == ES_HAVE) g_es[g_try_type].unsaved = true;   // the sound that played: its engine's
        set_preset(app, chosen, true);
        app_seq_link(app);                                   // (not while it is only tried)
        persist_save(&app->keep, KEEP_STATE, audio_millis());
    }
    else if (app->preset_tried && persist_load(&app->keep, KEEP_STATE)) sound_replaced(app, false);
    app->preset_tried = false;
    app->dirty = true;
}

void app_preset_poll(app_t *app, uint32_t now) {
    if (app->ui.seq_link_req) { app->ui.seq_link_req = false; app_seq_link(app); }
    if (app->ui.engine_req) { const int t = app->ui.engine_req - 1; app->ui.engine_req = 0; app_engine_switch(app, t); }
    sound_poll(app, now);
    const int req = app->ui.preset_req;
    if (req == PRESET_REQ_NONE) return;
    app->ui.preset_req = PRESET_REQ_NONE;
    app->dirty = true;
    if (req == PRESET_REQ_INIT) {
        popup_ask(&app->popup, "PRESETS", "Start a new sound? What is not saved is lost.", false, init_answer, app);
        return;
    }
    if (audio_sd_state() != SD_OK) { popup_info(&app->popup, "PRESETS", "No card", 0, now, PRESET_INFO_MS); return; }
    if (req == PRESET_REQ_LOAD) app_browse_open(app, BROWSE_PRESET);
    else if (req == PRESET_REQ_SAVE && app->preset[0]) {
        char t[POPUP_TEXT_LEN];
        snprintf(t, sizeof t, "Save over %s?", pad_file_base(app->preset));
        popup_ask(&app->popup, "PRESETS", t, true, save_answer, app);
    } else save_as(app);                                     // Save as, or Save on a sound that has no preset yet
}
