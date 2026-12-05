// The card's import folder (ADR-056): .wav / .mp3 files put in import/ become samples of the library. The card thread looks and converts
// (core/audio.h: audio_import_*), in the background: the machine plays on. Here is when:
//   a card that shows up (the start too) is looked at once. Up to IMPORT_AUTO files are converted at once; for more it asks, since that can
//   take minutes. The answer No is kept with a hash of the files' names (import.cfg): the same files are not asked about again, at no
//   start; another file among them, and it asks.
//   SETUP > MACHINE > Import looks again and converts what is there, however many; while it runs it is Stop (after the current file).
#include "app/app_internal.h"
#include "core/card_layout.h"
#include <stdio.h>
#include <string.h>

#define IMPORT_AUTO     10                      // files that are converted without a question
#define IMPORT_INFO_MS  3000

static void info(app_t *app, const char *text) {
    popup_info(&app->popup, "IMPORT", text, 0, audio_millis(), IMPORT_INFO_MS);
    app->dirty = true;
}

/* ---------------- the batch the user said No to ---------------- */

static bool refused(const audio_import_t *s) {
    int n = 0;
    unsigned hash = 0;
    return storage_read(IMPORT_FILE, g_storage_buf, STORAGE_FILE_MAX) >= 0 && sscanf(g_storage_buf, "later %d %x", &n, &hash) == 2 &&
           n == s->found && hash == (unsigned)s->hash;
}

static void refuse(int found, uint32_t hash) {
    const int n = snprintf(g_storage_buf, STORAGE_FILE_MAX, "later %d %x\n", found, (unsigned)hash);
    storage_write(IMPORT_FILE, g_storage_buf, n);
}

/* ---------------- the run ---------------- */

static void start(app_t *app) {
    app_import_t *im = &app->import;
    char t[POPUP_TEXT_LEN];
    if (!app->ui.br_open) audio_dir_close();                                // (the browser's folder list: an .mp3 wants its memory)
    if (!audio_import_start()) { im->stage = IMPORT_STAGE_NONE; info(app, "No memory for it now"); return; }
    im->stage = IMPORT_STAGE_RUN;
    app->ui.import_at = 0;
    app->ui.import_n = app->ui.import_new;
    snprintf(t, sizeof t, "Converting %d new sample%s", im->found, im->found == 1 ? "" : "s");
    info(app, t);
}

static void on_answer(void *ctx, bool yes) {
    app_t *app = ctx;
    app->dirty = true;
    if (app->import.stage != IMPORT_STAGE_ASKED) return;                    // (the card went meanwhile)
    if (yes) { start(app); return; }
    app->import.stage = IMPORT_STAGE_NONE;
    refuse(app->import.found, app->import.hash);
    info(app, "Later: SETUP > Machine > Import");
}

static void looked(app_t *app, const audio_import_t *s) {
    app_import_t *im = &app->import;
    const bool asked_for = im->asked_for;
    im->asked_for = false;
    im->found = s->found;
    im->hash = s->hash;
    im->stage = IMPORT_STAGE_NONE;
    app->ui.import_new = s->found;
    if (!s->found) {
        if (asked_for) info(app, "Nothing new. Put .wav / .mp3 files in the card's import folder");
        return;
    }
    if (asked_for || s->found <= IMPORT_AUTO) { start(app); return; }
    if (refused(s)) return;
    char t[POPUP_TEXT_LEN];
    snprintf(t, sizeof t, "%d new samples on the card. Convert them now?", s->found);
    if (popup_ask(&app->popup, "IMPORT", t, true, on_answer, app)) im->stage = IMPORT_STAGE_ASKED;
    app->dirty = true;
}

static void ended(app_t *app, const audio_import_t *s) {
    app_import_t *im = &app->import;
    char t[POPUP_TEXT_LEN], where[AUDIO_NAME_MAX + 4] = "the library";
    const int left = app->ui.import_n - s->done - s->failed;
    im->stage = IMPORT_STAGE_NONE;
    app->ui.import_n = 0;
    app->ui.import_new = left > 0 ? left : 0;
    if (s->done) {
        im->list_old = true;                                                // the browser's folder list is no longer what the card holds
        app->lib_missing = 0;                                               // (a pad's missing file may be there now)
        app->lib_dirty = true;
    }
    if (s->folder[0]) snprintf(where, sizeof where, "%s", s->folder);
    if (s->why == IMPORT_CARD) {
        snprintf(t, sizeof t, "Stopped after %d: the card is full or cannot be written.", s->done);
        popup_error(&app->popup, "IMPORT", t, NULL, NULL);
        app->dirty = true;
        return;
    }
    if (s->why == IMPORT_MEMORY) { info(app, "Stopped: not enough memory now"); return; }
    if (s->failed) snprintf(t, sizeof t, "%d in %.16s. %d not readable: see import/converted.txt", s->done, where, s->failed);
    else snprintf(t, sizeof t, "%d new sample%s in %s", s->done, s->done == 1 ? "" : "s", where);
    info(app, t);
}

/* ---------------- called by the rest of the app ---------------- */

// The card changed. A run stops with a card that goes (its file starts again next time).
void app_import_card(app_t *app) {
    app_import_t *im = &app->import;
    const bool in = audio_sd_state() == SD_OK;
    if (in && im->stage == IMPORT_STAGE_RUN) return;                        // (its folders were made, say: the run goes on)
    if (!in) {
        audio_import_cancel();
        app->ui.import_new = app->ui.import_n = 0;
    }
    im->asked_for = false;
    im->stage = IMPORT_STAGE_LOOK;                                          // (once there is a card)
}

// SETUP > MACHINE > Import / Stop.
void app_import_key(app_t *app) {
    app_import_t *im = &app->import;
    if (im->stage == IMPORT_STAGE_RUN) { audio_import_stop(); info(app, "Stops after this sample"); return; }
    if (audio_sd_state() != SD_OK) { info(app, "No card"); return; }
    im->asked_for = true;
    if (im->stage == IMPORT_STAGE_NONE) im->stage = IMPORT_STAGE_LOOK;
}

// Every step.
void app_import_poll(app_t *app) {
    app_import_t *im = &app->import;
    if (im->list_old && !app->ui.br_open) { im->list_old = false; audio_dir_close(); }
    if (im->stage == IMPORT_STAGE_NONE || im->stage == IMPORT_STAGE_ASKED || audio_sd_state() != SD_OK) return;
    if (im->stage == IMPORT_STAGE_LOOK) {
        audio_import_done();                                                // (what ended just as its card went: nobody took it)
        if (app->started && audio_import_look()) im->stage = IMPORT_STAGE_LOOKING;   // (after the start: the pads' samples come first)
        return;
    }
    audio_import_t s;
    const int st = audio_import_poll(&s);
    if (st == IMPORT_IDLE) {                                                // the card went and came back between two looks at it
        im->stage = IMPORT_STAGE_LOOK;
        app->ui.import_n = 0;
        return;
    }
    if (st == IMPORT_DONE) {
        const bool ran = im->stage == IMPORT_STAGE_RUN;
        audio_import_done();
        if (ran) ended(app, &s); else looked(app, &s);
        return;
    }
    if (im->stage == IMPORT_STAGE_RUN && app->ui.import_at != s.done + s.failed) {
        app->ui.import_at = s.done + s.failed;
        if (synth_ui_where(&app->ui, &app->rack) == SYNTH_GO_MACHINE) app->dirty = true;
    }
}
