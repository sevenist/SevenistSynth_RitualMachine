// Processing a pad's sample into a new version (ADR-041 decisions 36-38, 43): the EDIT page's Apply, and the padding a Grid chop needs.
// The card thread writes the new file (core/audio.h: audio_render_*); the pad then takes it and the history records it (core/history.h).
#include "app/app_internal.h"
#include "core/card_layout.h"
#include <stdio.h>
#include <string.h>

bool app_version_name(app_t *app, const char *file, char *name) {
    history_open(&app->history, file);
    if (!history_room(&app->history)) return false;                         // (nothing is deleted by itself, ADR-068)
    char root[HISTORY_NAME], stem[HISTORY_STEM];
    history_root(&app->history, file, root);
    history_new_name(&app->history, root, name);
    history_stem(root, stem);
    for (int k = 2; app_sample_use(app, name, true) >= 0 && k < 100; k++) snprintf(name, PAD_NAME_MAX, "%s~%d", stem, k);   // a file of that name is already on the card (an older history): further on
    return true;
}

// `op`: an EDIT_* operation and its amount as the page shows it; `chop`: a padding to `amount` frames instead (then the chop follows).
void app_render_start(app_t *app, int pad, int op, int32_t amount, bool chop) {
    pad_render_t *r = &app->render;
    const pad_t *p = pad < 0 ? &app->ui.smp_pad : &app->pads.pad[pad];       // (pad < 0: the EDIT page on a Sampler's file)
    audio_sample_info_t in;
    const int idx = app_lib_index(p->file);
    if (r->stage || idx < 0 || !audio_sample_info(idx, &in)) return;
    static const char *const shortname[PAD_EDIT_OPS] = {"Norm", "Gain", "FadeIn", "FadeOut", "Trim", "Crop", "Reverse", "DC", "Stretch", "Pitch", "Speed", "Fit", "FitSpd",
                                                        "Paul", "Rate", "Bits", "Drive", "LP", "HP"};
    static const uint8_t proc_of[PAD_EDIT_OPS] = {PROC_NORMALIZE, PROC_GAIN, PROC_FADE_IN, PROC_FADE_OUT, PROC_TRIM, PROC_CROP, PROC_REVERSE, PROC_DC,
                                                  PROC_STRETCH, PROC_PITCH, PROC_RESAMPLE, PROC_STRETCH, PROC_RESAMPLE, PROC_PAUL,
                                                  PROC_DECIMATE, PROC_BITS, PROC_DRIVE, PROC_LOWPASS, PROC_HIGHPASS};
    char amt[14] = "";
    const char *name = "Pad";
    int proc = PROC_PAD_TO;                                                 // what the engine runs (ProcOp) and its amounts
    int32_t arg = amount, arg2 = 0;
    if (!chop) {
        op %= PAD_EDIT_OPS;
        proc = proc_of[op];
        name = shortname[op];
        if (app->ui.edit_tonal && (op == EDIT_STRETCH || op == EDIT_PITCH || op == EDIT_FIT)) {   // Algo: Tonal (the phase vocoder)
            static const char *const tonal[3] = {"StretchT", "PitchT", "FitT"};
            proc = op == EDIT_PITCH ? PROC_PITCH_TONAL : PROC_STRETCH_TONAL;
            name = tonal[op == EDIT_STRETCH ? 0 : op == EDIT_PITCH ? 1 : 2];
        }
        pads_ui_op_amount(op, amount, amt, sizeof amt);
        switch (op) {
            case EDIT_PAUL:                                                 // x1.5 .. x64, as far as the card and the patience go
                arg = amount * 100000;
                if ((uint64_t)in.frames * (uint32_t)amount / 10u > PAUL_FRAMES_MAX) {
                    char msg[64];                                           // (the result's limit, said as the sample's at this factor)
                    const uint32_t ds = (uint32_t)((uint64_t)PAUL_FRAMES_MAX * 100u / (uint32_t)amount / (in.rate ? in.rate : 48000u));   // tenths of a second
                    snprintf(msg, sizeof msg, "Sample max %u.%u s at x%d.%d", (unsigned)(ds / 10), (unsigned)(ds % 10), (int)(amount / 10), (int)(amount % 10));
                    popup_info(&app->popup, "EDIT", msg, 0, audio_millis(), POPUP_INFO_MS);
                    return;
                }
                break;
            case EDIT_STRETCH: arg = amount * 10000; break;
            case EDIT_SPEED:   arg = 100000000 / (amount > 0 ? amount : 100); break;   // twice the speed = half the length
            case EDIT_CROP:                                                 // the pad's Start..End
                arg = (int32_t)p->start;
                arg2 = (int32_t)pad_end(p, in.frames);
                if (!p->start && (uint32_t)arg2 >= in.frames) {
                    popup_info(&app->popup, "EDIT", "Nothing to change", 0, audio_millis(), POPUP_INFO_MS);
                    return;
                }
                break;
            case EDIT_FIT: case EDIT_FIT_SPEED: {                           // the pad's loop (or Start..End) to `amount` beats at the clock's tempo
                const uint32_t ppm = pad_fit_ppm(pad_fit_region(p, in.frames, in.loop_start, in.loop_end), in.rate, (int)amount, app->seq.bpm);
                if (ppm < PROC_PPM_MIN || ppm > PROC_PPM_MAX) {
                    popup_info(&app->popup, "EDIT", "Too far: x0.25 to x4 only", 0, audio_millis(), POPUP_INFO_MS);
                    return;
                }
                arg = (int32_t)ppm;
                snprintf(amt, sizeof amt, "%db@%d", (int)amount, app->seq.bpm);
            } break;
            default: break;
        }
        if (pad < 0 && app->ui.smp_ed == SMP_ED_TRACK && !p->start && !p->end && (proc == PROC_STRETCH || proc == PROC_STRETCH_TONAL)) arg2 = 1;   // (a loop from end to end: its ends meet)
        if (((proc == PROC_STRETCH || proc == PROC_RESAMPLE || proc == PROC_STRETCH_TONAL) && arg == 1000000) || ((proc == PROC_PITCH || proc == PROC_PITCH_TONAL) && arg == 0)) {
            popup_info(&app->popup, "EDIT", "Nothing to change", 0, audio_millis(), POPUP_INFO_MS);
            return;
        }
    }
    if (!app_version_name(app, p->file, r->name)) {
        popup_info(&app->popup, "EDIT", "Version history is full", 0, audio_millis(), POPUP_INFO_MS);
        return;
    }
    snprintf(r->what, sizeof r->what, "%s%s%s", name, amt[0] ? " " : "", amt);
    snprintf(r->parent, sizeof r->parent, "%s", p->file);
    r->pad = pad; r->op = proc; r->chop = chop; r->frames_in = in.frames;
    r->trim[0] = p->start; r->trim[1] = p->end;
    r->mod = app->ui.smp_ed ? (uint8_t)(app->ui.smp_ed - 1) : 0;
    audio_dir_close();                                                      // (the browser's folder list: the job wants its memory)
    if (!audio_render_start(p->file, r->name, proc, arg, arg2)) {
        popup_info(&app->popup, "EDIT", "Busy, no card or no memory", 0, audio_millis(), POPUP_INFO_MS);
        return;
    }
    r->stage = 1;
    app->ui.render_pct = 0;
    app->dirty = true;
}

// The history the EDIT page shows is the pad's sample's: one sample's is held at a time (core/history.h).
void app_history_sync(app_t *app) {
    const char *file = app->ui.smp_ed ? app->ui.smp_pad.file
                     : in_pads(app) && app->ui.pad_edit && app->ui.pad_page == 3 ? app->pads.pad[pads_ui_pad(&app->ui)].file : "";
    if (file[0]) history_open(&app->history, file);
}

/* ---------------- the EDIT page on a Sampler's file (ADR-067) ---------------- */

void app_smp_edit_open(app_t *app, int mod_id) {
    const int slot = rack_find(&app->rack, mod_id);
    if (slot == RACK_NONE || app->rack.slot[slot].type != MOD_SAMPLER) return;
    audio_sample_info_t in;
    if (!audio_sample_info((int)app->rack.slot[slot].v[MP_SM_FILE] - 1, &in)) {
        popup_info(&app->popup, "EDIT", "No sample on this Sampler", 0, audio_millis(), POPUP_INFO_MS);
        app->dirty = true;
        return;
    }
    app_smp_edit_show(app, mod_id + 1, in.name);
}

void app_smp_edit_show(app_t *app, int smp_ed, const char *file) {
    pad_default(&app->ui.smp_pad);
    snprintf(app->ui.smp_pad.file, PAD_NAME_MAX, "%s", file);
    app->ui.smp_ed = (uint8_t)smp_ed;
    app->ui.smp_ed_row = 1;
    app->ui.smp_ed_latched = app->ui.latched = false;
    app_history_sync(app);
    app->dirty = true;
}

void app_smp_edit_event(app_t *app, ui_event_t ev) {
    const int id = app->ui.smp_ed - 1;
    const bool track = app->ui.smp_ed == SMP_ED_TRACK;
    const int slot = track ? RACK_NONE : rack_find(&app->rack, id);
    app->dirty = true;
    if (track ? !app->track.file[0] : slot == RACK_NONE || app->rack.slot[slot].type != MOD_SAMPLER) { app->ui.smp_ed = 0; return; }   // (another sound was loaded)
    pads_ui_smp_edit_handle(&app->ui, &app->rack, ev);
    if (app->ui.pad_render_req) {
        app->ui.pad_render_req = false;
        app_render_start(app, -1, app->ui.edit_op, app->ui.edit_amt[app->ui.edit_op % PAD_EDIT_OPS], false);
    }
    if (app->ui.pad_ver_changed) {                          // Ver / Undo / Redo: that version onto the Sampler
        app->ui.pad_ver_changed = false;
        if (!track) app_sampler_take(app, id, app->ui.smp_pad.file);
        else if (!app_track_version(app, app->ui.smp_pad.file, app->ui.smp_pad.start, app->ui.smp_pad.end)) app->ui.smp_ed = 0;   // (not on the card: the page would show another)
    }
}

// The new file is in the library: the pad takes it and the history records it.
static void render_adopt(app_t *app) {
    pad_render_t *r = &app->render;
    const bool sampler = r->pad < 0, track = sampler && r->mod == SMP_ED_TRACK - 1;   // for a Sampler module: it has no trim of a pad's; the backtrack has
    pad_t own;
    if (sampler) { pad_default(&own); snprintf(own.file, PAD_NAME_MAX, "%s", r->parent); }
    if (track) { own.start = r->trim[0]; own.end = r->trim[1]; }
    pad_t *p = sampler ? &own : &app->pads.pad[r->pad];
    const uint32_t before[3] = {p->start, p->end, p->lstart};             // the trim points on the parent: Undo puts them back
    snprintf(p->file, PAD_NAME_MAX, "%s", r->name);
    if (r->op == PROC_TRIM || r->op == PROC_REVERSE) { p->start = p->end = p->lstart = 0; }   // the audio moved: the old points mean nothing
    if (r->op == PROC_CROP) {                                                // the new file is the old Start..End
        p->lstart = p->lstart > p->start ? p->lstart - p->start : 0;
        p->start = p->end = 0;
    }
    if (r->op == PROC_PAD_TO) p->end = 0;                                    // padded: to the new end
    audio_sample_info_t made;
    const int made_idx = app_lib_index(r->name);
    if ((r->op == PROC_STRETCH || r->op == PROC_RESAMPLE || r->op == PROC_STRETCH_TONAL || r->op == PROC_PAUL) && r->frames_in && made_idx >= 0 &&
        audio_sample_info(made_idx, &made)) {
        const uint64_t f = made.frames, was = r->frames_in;                  // the length changed: the trim points go with the audio
        p->start = (uint32_t)((p->start * f + was / 2) / was);
        p->lstart = (uint32_t)((p->lstart * f + was / 2) / was);
        if (p->end) p->end = (uint32_t)((p->end * f + was / 2) / was);
    }
    if (track && r->op == PROC_REVERSE) {                                    // (its loop is the same part, the other way round)
        p->start = before[1] && before[1] < r->frames_in ? r->frames_in - before[1] : 0;
        p->end = before[0] ? r->frames_in - before[0] : 0;
    }
    const uint32_t after[3] = {p->start, p->end, p->lstart};
    history_open(&app->history, r->parent);                                  // (the page may be on another pad's by now)
    history_add(&app->history, r->name, r->parent, r->what);
    history_set_trim(&app->history, r->name, before, after);
    history_save(&app->history);
    app_render_end(app);
    if (track) {
        const backtrack_t *t = &app->track;
        if (strcmp(t->file, r->parent) || t->start != before[0] || t->end != before[1]) {      // (it changed meanwhile: the version stays in the library)
            popup_info(&app->popup, "EDIT", "The backtrack changed: not used", 0, audio_millis(), POPUP_INFO_MS);
            app->dirty = true;
            return;
        }
        if (app_track_version(app, r->name, own.start, own.end) && app->ui.smp_ed == SMP_ED_TRACK) {
            snprintf(app->ui.smp_pad.file, PAD_NAME_MAX, "%s", r->name);
            app->ui.smp_pad.start = own.start;
            app->ui.smp_pad.end = own.end;
        }
    } else if (!sampler) app_pad_changed(app, r->pad);
    else if (app_sampler_take(app, r->mod, r->name) && app->ui.smp_ed == r->mod + 1) snprintf(app->ui.smp_pad.file, PAD_NAME_MAX, "%s", r->name);
    char t[48];
    snprintf(t, sizeof t, "%s: %s", r->what, r->name);
    popup_info(&app->popup, "EDIT", t, 0, audio_millis(), POPUP_INFO_MS);
    if (r->chop) {                                                           // a Grid chop that needed the padding: now on the padded version
        app->ui.chop_pad = -1;
        const pad_chop_t keep = app->ui.chop;
        pads_ui_chop_refresh(&app->ui);
        app->ui.chop.mode = keep.mode; app->ui.chop.div = keep.div; app->ui.chop.to = keep.to;
        pads_ui_chop_refresh(&app->ui);
        audio_sample_info_t in;
        const int idx = app_lib_index(p->file);
        if (idx >= 0 && audio_sample_info(idx, &in)) {
            const int w = pad_chop_apply(&app->pads, r->pad, &app->ui.chop, in.frames);
            for (int k = 0; k < w; k++) app_pad_changed(app, app->ui.chop.to + k);
        }
    }
    app->dirty = true;
}

void app_render_end(app_t *app) {
    audio_render_done();
    app->render.stage = 0;
    app->ui.render_pct = -1;
    if (app->ui.track_dub == TRACK_DUB_FIT) { app->ui.track_dub = TRACK_DUB_NONE; app->ui.track_dub_pct = 0; }
    app->dirty = true;
}

void app_render_poll(app_t *app, uint32_t now) {
    pad_render_t *r = &app->render;
    if (r->stage == 1) {
        int pct = 0;
        const int st = audio_render_poll(&pct);
        if (pct != app->ui.render_pct) { app->ui.render_pct = pct; app->dirty = true; }
        if (r->pad == RENDER_TRACK) app->ui.track_dub_pct = (uint8_t)pct;
        if (st == RENDER_STATE_DONE) { r->stage = 2; r->since = now; }
        else if (st == RENDER_STATE_FAILED) {
            app_render_end(app);
            popup_error(&app->popup, r->pad == RENDER_TRACK ? "FIT" : "EDIT", "The new sample could not be written to the card.", NULL, NULL);
            app->dirty = true;
        }
    }
    if (r->stage == 2) {
        if (app_sample_use(app, r->name, true) >= 0) { if (r->pad == RENDER_TRACK) app_fit_adopt(app); else render_adopt(app); }   // the new file, into the catalog
        else if (now - r->since > 15000) {                                   // it cannot be read back (or the catalog stays full)
            app_render_end(app);
            popup_error(&app->popup, r->pad == RENDER_TRACK ? "FIT" : "EDIT", "The new sample did not show up in the library.", NULL, NULL);
            app->dirty = true;
        }
    }
}
