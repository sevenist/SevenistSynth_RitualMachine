// What an action does: app_run_action runs one binding (core/bindings.h) or key function (core/keymap.h) for one input event, mostly by
// giving the UI an event. Also the notes of the keyboard and the tempo.
#include "app/app_internal.h"
#include "core/fine_step.h"
#include "core/keymap.h"
#include <stdio.h>
#include <string.h>

static void set_status(app_t *app, const binding_t *b, int amount) {
    snprintf(app->status, sizeof app->status, "%s > %s %+d", control_name(b->ctl), action_name(b->act), amount);
}

/* ---------------- UI events ---------------- */

// What the UI asks the app to say: a popup.
static void ui_messages(app_t *app) {
    if (app->ui.seq_msg[0]) {                                                                                  // a sequencer tool ran: what it did
        popup_info(&app->popup, "SEQUENCER", app->ui.seq_msg, 0, audio_millis(), POPUP_INFO_MS);
        app->ui.seq_msg[0] = 0;
    }
    if (app->ui.rack_msg[0]) {                                                                                 // the map: a Connect cancelled ...
        popup_info(&app->popup, "RACK", app->ui.rack_msg, 0, audio_millis(), POPUP_INFO_MS);
        app->ui.rack_msg[0] = 0;
    }
}

// A Delete picked (ui->del_ask): asked (No focused); Yes picks it again, the menu being as it was under the question.
static void on_delete(void *ctx, bool yes) {
    app_t *app = ctx;
    if (!yes) return;
    app->ui.del_ok = true;
    app_ui_event(app, UI_LATCH);
    app->ui.del_ok = false;
}
static void delete_asked(app_t *app) {
    if (!app->ui.del_ask[0]) return;
    char t[40];
    snprintf(t, sizeof t, "Delete %s?", app->ui.del_ask);
    app->ui.del_ask[0] = 0;
    popup_ask(&app->popup, "DELETE", t, false, on_delete, app);
    app->dirty = true;
}

// Gives the UI one event; pushes the sound to the audio side when a value changed.
void app_ui_event(app_t *app, ui_event_t ev) {
    if (app->ui.br_open) {                                                                                   // the sample browser is on top
        const int was = app->ui.br_cur;
        browse_ui_event(&app->ui, ev, audio_millis());
        app_browse_listen(app, was);
        app->dirty = true;
        return;
    }
    if (app->ui.qp_open && ev != UI_PLAY) { app_qpage_event(app, ev); return; }                              // a quick page is on top
    if (app->ui.smp_ed && ev != UI_PLAY) { app_smp_edit_event(app, ev); return; }                            // ... a Sampler's EDIT page
    if (in_pads(app)) { app_pads_event(app, ev); delete_asked(app); return; }
    if (synth_ui_handle(&app->ui, &app->params, &app->seq, &app->rack, ev)) audio_set_params(&app->rack, &app->params);
    if (app->ui.br_req) { const int w = app->ui.br_req; app->ui.br_req = 0; app_browse_open(app, w); }        // a File row (SAMPLES tab, Sampler)
    if (app->ui.track_req) { const int r = app->ui.track_req; app->ui.track_req = 0; if (r == TRACK_REQ_DUB) app_overdub_key(app); else if (r == TRACK_REQ_FIT) app_fit_key(app); else app_overdub_undo(app); }   // the OUT's page
    if (app->ui.smp_edit_req) { const int id = app->ui.smp_edit_req - 1; app->ui.smp_edit_req = 0; if (id == SMP_ED_TRACK - 1) app_track_edit_open(app); else app_smp_edit_open(app, id); }   // ... its Edit
    if (app->ui.storage_req) { app->ui.storage_req = false; app_storage_ask(app); }                            // the MACHINE tab's Storage
    if (app->ui.import_req) { app->ui.import_req = false; app_import_key(app); }                               // ... its Import
    if (app->ui.reset_id) { const uint8_t id = app->ui.reset_id; app->ui.reset_id = 0; app_module_reset_ask(app, id); }   // a cog's Reset
    delete_asked(app);
    ui_messages(app);
    app->dirty = true;
    app_catch_stale = true;
}

// The same event `n` times in the direction of n's sign (an encoder can report several detents at once).
static void ui_event_n(app_t *app, int n, ui_event_t down_or_next, ui_event_t up_or_prev) {
    bool changed = false;
    const ui_event_t ev = n > 0 ? down_or_next : up_or_prev;
    if (n < 0) n = -n;
    if (n > 16) n = 16;
    if (app->ui.br_open || app->ui.qp_open || app->ui.smp_ed || in_pads(app)) { for (int i = 0; i < n; i++) app_ui_event(app, ev); return; }
    for (int i = 0; i < n && !app->ui.br_req; i++) changed |= synth_ui_handle(&app->ui, &app->params, &app->seq, &app->rack, ev);
    if (app->ui.br_req) { const int w = app->ui.br_req; app->ui.br_req = 0; app_browse_open(app, w); }
    if (changed) audio_set_params(&app->rack, &app->params);
    ui_messages(app);                                       // (a value stepped may say something)
    app->dirty = true;
    app_catch_stale = true;
}

/* ---------------- notes ---------------- */

static void note_on(app_t *app, control_id_t ctl, int semitones) {
    const int note = KEYBOARD_BASE_NOTE + semitones + 12 * app->in.octave;
    if (note < 0 || note > 127 || app->in.held[ctl]) return;
    app->in.held[ctl] = (uint8_t)(note + 1);
    audio_note_on(note);
    if (!synth_config_play_makes_notes(&app->rack.cfg)) audio_midi_send(MIDI_NOTE_ON, note, 100);   // the keys go out too (ADR-070), on channel 1
                                                             // (an arp or an echo sends the notes it makes instead: engine MIDI sink)
    app_seq_note_down(app, ctl, note);
}

void app_note_off(app_t *app, control_id_t ctl) {
    if (!app->in.held[ctl] || app->in.latched[ctl]) return;     // a latched note keeps sounding after its key is released
    audio_note_off(app->in.held[ctl] - 1);
    audio_midi_send(MIDI_NOTE_OFF, app->in.held[ctl] - 1, 0);
    app->in.held[ctl] = 0;
}

// Shift + Back: stops every latched note (see ACT_NOTE). Returns how many.
static int release_latched(app_t *app) {
    int n = 0;
    for (int c = 0; c < CTL_COUNT; c++)
        if (app->in.latched[c]) { app->in.latched[c] = false; app_note_off(app, (control_id_t)c); n++; }
    return n;
}

/* ---------------- a modal popup takes the actions ---------------- */

// While a modal popup is up it gets the actions (so the key layout works as elsewhere). Notes, Shift and the master volume still act;
// everything else is ignored, so nothing edits the screen behind the popup. Returns true when the popup took the action.
static bool popup_action(app_t *app, const binding_t *b, input_event_t e) {
    const int amount = e.kind == IN_DELTA ? e.value * b->arg : b->arg;
    switch (b->act) {
        case ACT_NOTE: case ACT_SHIFT: case ACT_MOD: case ACT_MASTER_VOLUME: case ACT_VOLUME_STEP:
            return false;
        case ACT_NAV:
            if (popup_pie_open(&app->popup)) popup_point(&app->popup, b->arg == NAV_UP ? 0 : b->arg == NAV_RIGHT ? 2 : b->arg == NAV_DOWN ? 4 : 6);
            else if (b->arg == NAV_LEFT || b->arg == NAV_RIGHT) popup_move(&app->popup, b->arg == NAV_LEFT ? -1 : 1);
            else if (app->popup.queue[0].kind == POPUP_CHOOSE) popup_move(&app->popup, b->arg == NAV_UP ? -1 : 1);   // a list: up / down
            break;
        case ACT_VALUE_ADJUST: case ACT_VALUE_FINE: case ACT_ROW_MOVE: case ACT_PAGE_MOVE:
            popup_move(&app->popup, amount);
            break;
        case ACT_LATCH: case ACT_SELECT:
            if (e.kind != IN_RELEASE) popup_confirm(&app->popup);
            break;
        case ACT_BACK:
            if (e.kind != IN_RELEASE) popup_cancel(&app->popup);
            break;
        default: break;
    }
    app->dirty = true;
    return true;
}

/* ---------------- the machine clock (ADR-041 decision 24): one tempo, the sequencer's BPM ---------------- */

// The tempo; a popup only for Tap (the Pads header shows the BPM: user, 2026-10-10) and in the synth section, which has no BPM on screen.
static void set_tempo(app_t *app, int bpm, const char *title) {
    app->seq.bpm = bpm < 40 ? 40 : bpm > 240 ? 240 : bpm;
    char t[16];
    snprintf(t, sizeof t, "%d BPM", app->seq.bpm);
    if (!in_pads(app) || !strcmp(title, "TAP")) popup_info(&app->popup, title, t, 0, audio_millis(), POPUP_INFO_MS);
    app->dirty = true;
    app_catch_stale = true;                                     // a knob on the BPM row re-measures it
}

/* ---------------- defaults (ADR-046 phase 5) ---------------- */

// The action Reset (a key, a Shift / Mod entry; Shift + push while a value is latched): the focused value back to its default (one
// value: not asked; a latch stays).
static void value_reset(app_t *app) {
    macro_t m;
    char name[24], val[16];
    const int r = synth_ui_target_at_cursor(&app->ui, &app->rack, &m) ? synth_ui_target_reset(&app->params, &app->seq, &app->rack, &m) : -1;
    if (r > 0) { audio_set_params(&app->rack, &app->params); app_catch_stale = true; }
    if (r < 0 || !synth_ui_target_describe(&app->params, &app->seq, &app->rack, &m, name, sizeof name, val, sizeof val))
        popup_info(&app->popup, "RESET", "No default here", 0, audio_millis(), POPUP_INFO_MS);
    else {
        char t[32];
        snprintf(t, sizeof t, "Default: %s", val);
        popup_info(&app->popup, name, t, 0, audio_millis(), POPUP_INFO_MS);
    }
    app->dirty = true;
}

// A cog's Reset: asked (No focused), then every value of that module back to its default.
static uint8_t reset_module_id;
static void on_module_reset(void *ctx, bool yes) {
    app_t *app = ctx;
    const int slot = rack_find(&app->rack, reset_module_id);
    if (!yes || slot == RACK_NONE) return;
    char nm[8], t[24];
    rack_slot_name(&app->rack, slot, nm, sizeof nm);
    if (rack_slot_reset(&app->rack, slot)) { audio_set_params(&app->rack, &app->params); app_catch_stale = true; }
    snprintf(t, sizeof t, "%s: defaults", nm);
    popup_info(&app->popup, "RESET", t, 0, audio_millis(), POPUP_INFO_MS);
    app->dirty = true;
}

void app_module_reset_ask(app_t *app, uint8_t id) {
    const int slot = rack_find(&app->rack, id);
    if (slot == RACK_NONE) return;
    char nm[8], t[40];
    rack_slot_name(&app->rack, slot, nm, sizeof nm);
    snprintf(t, sizeof t, "Every value of %s back to its default?", nm);
    reset_module_id = id;
    popup_ask(&app->popup, "RESET", t, false, on_module_reset, app);
    app->dirty = true;
}

void app_click_toggle(app_t *app) {
    app->metronome = !app->metronome;
    audio_set_metronome(app->metronome);
    popup_info(&app->popup, "CLICK", app->metronome ? "On" : "Off", 0, audio_millis(), POPUP_INFO_MS);
    app->dirty = true;
}

/* ---------------- actions ---------------- */

// Runs one binding for one event. `e.kind` is IN_RELEASE only for hold actions.
void app_run_action(app_t *app, const binding_t *b, input_event_t e) {
    if (popup_modal(&app->popup) && popup_action(app, b, e)) return;
    if (app->ui.learn_wait && e.kind != IN_RELEASE && app_learn_push(app, b->act)) return;
    const int amount = e.kind == IN_DELTA ? e.value : 1;
    const int n = amount * b->arg;
    bool changed;
    switch (b->act) {
        case ACT_ROW_MOVE:     ui_event_n(app, n, UI_DOWN, UI_UP); set_status(app, b, n); break;
        case ACT_NAV: {
            static const ui_event_t nav[4] = {UI_NAV_LEFT, UI_NAV_RIGHT, UI_NAV_UP, UI_NAV_DOWN};
            app_ui_event(app, nav[b->arg & 3]);
            snprintf(app->status, sizeof app->status, "%s > Nav", control_name(b->ctl));
            break;
        }
        case ACT_LATCH:
            if (app->sections && app->in.mod && !app->in.shift && app_qpage_mod_push(app)) break;
            if (app->ui.qp_open) { app_ui_event(app, UI_LATCH); break; }
            app_push_down(app, b->ctl, audio_millis());       // Enter; on a page's parameter row at the release, held it binds the row to the joystick
            snprintf(app->status, sizeof app->status, "%s > %s", control_name(b->ctl), app->ui.latched ? "Latched" : "Released");
            break;
        case ACT_JOY_MODE:                                  // Shift + push: XY mode; with a value latched, the action Reset (ADR-046 phase 5)
            if (app->ui.qp_open || app->ui.smp_ed) break;    // (not the screen under the page)
            if (app->ui.latched && (!in_pads(app) || app->ui.in_rack)) app_run_action(app, &(binding_t){b->ctl, b->on, b->mods, ACT_VALUE_RESET, 0}, e);
            else if (!(in_pads(app) && app->ui.latched)) app_joy_mode(app, !app->ui.joy_xy);   // (the pads too: their own two bindings)
            break;
        case ACT_VALUE_RESET:  if (!app->ui.qp_open && !app->ui.smp_ed && (!in_pads(app) || app->ui.in_rack)) value_reset(app); break;
        case ACT_KEY_PAGE: {                                // another page of the key layout: its keys and its layers
            char t[24];
            keymap_go_page(b->arg);
            if (keymap_two_pages()) snprintf(t, sizeof t, "Pages %d + %d", keymap_page() + 1, keymap_page() + 2);
            else snprintf(t, sizeof t, "Page %d", keymap_page() + 1);
            popup_info(&app->popup, "KEYS", t, 0, audio_millis(), POPUP_INFO_MS);
            app_catch_stale = true;
            app->dirty = true;
            break;
        }
        case ACT_ZOOM:                                      // (the RACK map on show; elsewhere nothing)
            if (synth_ui_map_zoom(&app->ui, n)) app->dirty = true;
            ui_messages(app);
            break;
        case ACT_VALUE_ADJUST: ui_event_n(app, n, UI_VALUE_INC, UI_VALUE_DEC); set_status(app, b, n); break;
        case ACT_VALUE_FINE:                                // the same in fine steps (core/fine_step.h)
            g_fine_step = true;
            ui_event_n(app, n, UI_VALUE_INC, UI_VALUE_DEC);
            g_fine_step = false;
            set_status(app, b, n);
            break;
        case ACT_PAGE_MOVE:    ui_event_n(app, n, UI_PAGE_NEXT, UI_PAGE_PREV); set_status(app, b, n); break;
        case ACT_ROW_TOP:      app_ui_event(app, UI_ROW_TOP); break;
        case ACT_SELECT: {                                  // Mod + Select on a node page's value: on / off the map's wide tile (R1..R3)
            char msg[32];
            if (app->sections && app->in.mod && !app->in.shift && app_qpage_mod_push(app)) break;
            if (!app->ui.qp_open && app->in.mod && !app->in.shift && synth_ui_node_show_toggle(&app->ui, &app->rack, msg, sizeof msg)) {
                popup_info(&app->popup, "MAP", msg, 0, audio_millis(), POPUP_INFO_MS);
                app->dirty = true;
            } else app_ui_event(app, UI_SELECT);
            break;
        }
        case ACT_MENU:                                      // Shift + Menu (its Shift entry Default): the page list (app_lists.c, ADR-044)
            if (app->ui.br_open) app_browse_close(app, false);  // (the sample browser goes first, nothing chosen)
            app->ui.smp_ed = 0;
            if (app->in.shift && !app->in.mod) app_list_open(app, false);
            else app_menu_down(app, b->ctl, audio_millis());    // a short press acts at the release, a long one is the page list
            break;
        case ACT_SECTION:      app_set_section(app, !in_pads(app)); break;
        case ACT_PAD:
            if (e.kind == IN_RELEASE) app_pad_key_up(app, b->ctl); else app_pad_key_down(app, b->ctl, b->arg);
            break;
        case ACT_PAD_BANK:
            if (in_pads(app) && b->arg >= 0 && b->arg < PAD_BANKS) { app->ui.pad_bank = (uint8_t)b->arg; app->dirty = true; }
            break;
        case ACT_PAD_STOP:                                  // (the same as Shift + Back, with the same popup)
            if (in_pads(app)) {
                audio_pads_stop();
                popup_info(&app->popup, "PADS", "Stop all", 0, audio_millis(), LEARN_INFO_MS);
                app->dirty = true;
            }
            break;
        case ACT_PAD_SELECT:   app->in.pad_select = e.kind != IN_RELEASE; break;
        case ACT_PAD_MUTE:     app->in.pad_mute = e.kind != IN_RELEASE; break;
        case ACT_BACK:                                      // Shift + Back (its Shift entry Default): release all latched notes (Pads: stop every pad), Shift only like the latch
            if (app_sections_assign_cancel(app)) break;         // ("To a key" was waiting)
            if (app->sections && app->in.shift && !app->in.mod) app_list_open(app, false);   // (sections: the menu)
            else if (app->sections && app->in.mod && !app->in.shift) app_sections_settings(app); //  ... the screen's settings
            else if (app->in.shift && !app->in.mod && in_pads(app)) {
                audio_pads_stop();
                popup_info(&app->popup, "PADS", "Stop all", 0, audio_millis(), LEARN_INFO_MS);
                app->dirty = true;
            } else if (app->in.shift && !app->in.mod) {
                snprintf(app->status, sizeof app->status, "Released %d", release_latched(app));
                popup_info(&app->popup, "LATCH", app->status, 0, audio_millis(), LEARN_INFO_MS);
                app->dirty = true;
            } else if (app_pads_back_down(app, b->ctl)) {   // over the pads: with a pad, its tools (app_pads.c); alone, Back when let go
                break;
            } else if (app_seq_erase_down(app, b->ctl)) {   // held while a live recording runs: the playhead erases (app_seq.c)
                snprintf(app->status, sizeof app->status, "%s > Erase", control_name(b->ctl));
            } else app_ui_event(app, UI_BACK);
            break;
        case ACT_PLAY:                                      // Pads: the clock (a start is bar 1); the synth: the sequencer, the clock with it
            // Pads: Select + Play = step mode (user, 2026-10-12); Shift + Play = the Pads Rec list, step mode one of its options (ADR-046
            // decision 7: the capture for a board without the Rec key)
            if (app->sections && app->in.mod && !app->in.shift) {     // sections: Mod + Play stops all (latched notes, pads)
                release_latched(app);
                if (in_pads(app)) audio_pads_stop();
                popup_info(&app->popup, "STOP", "All notes off", 0, audio_millis(), LEARN_INFO_MS);
                app->dirty = true;
            } else if (in_pads(app) && app->in.pad_select) app_pseq_steps_set(app, !app->ui.pad_steps);
            else if (in_pads(app) && app->in.shift && !app->in.mod) app_capture_pads_list(app);
            else if (in_pads(app)) { app->pads_run = !app->pads_run; app->dirty = true; }
            else if (app->in.shift && !app->in.mod) app_capture_synth_key(app);   // Shift + Play (its Shift entry Default): Rec (a list: notes or sound)
            else app_ui_event(app, UI_PLAY);
            break;
        case ACT_TEMPO:        set_tempo(app, app->seq.bpm + n, "TEMPO"); break;
        case ACT_TAP: {
            const int bpm = seq_tap(&app->tap, audio_millis());
            if (bpm) set_tempo(app, bpm, "TAP");
            else { popup_info(&app->popup, "TAP", "Tap again", 0, audio_millis(), POPUP_INFO_MS); app->dirty = true; }
            break;
        }
        case ACT_PAD_REC:                                   // Rec: the Pads section's capture; the synth: the sequencer's recording
            if (in_pads(app) && app->in.pad_select) app_pseq_rec_set(app, !app->prec.armed);       // Select + Rec: the pattern's live record
            else if (in_pads(app)) app_capture_key(app);
            else app_capture_synth_key(app);
            break;
        case ACT_METRONOME:    app_click_toggle(app); break;
        case ACT_SHIFT:
            app->in.shift = e.kind != IN_RELEASE;
            break;
        case ACT_MOD:
            app->in.mod = e.kind != IN_RELEASE;
            break;
        case ACT_NOTE:                                      // Shift + note (its Shift entry Default) latches the note; any next press of the key releases it
            if (e.kind == IN_RELEASE) app_note_off(app, b->ctl);
            else if (app->in.latched[b->ctl]) { app->in.latched[b->ctl] = false; app_note_off(app, b->ctl); }
            else {
                note_on(app, b->ctl, b->arg);
                app->in.latched[b->ctl] = app->in.shift && !app->in.mod && app->in.held[b->ctl];   // Shift only: Mod + note plays as without modifier
            }
            break;
        case ACT_OCTAVE:
            if (app_pads_chroma(app)) { app_pads_chroma_octave(app, n); break; }
            app->in.octave += n;
            if (app->in.octave < KEYBOARD_OCTAVE_MIN) app->in.octave = KEYBOARD_OCTAVE_MIN;
            if (app->in.octave > KEYBOARD_OCTAVE_MAX) app->in.octave = KEYBOARD_OCTAVE_MAX;
            app->ui.kb_octave = (int8_t)app->in.octave;
            snprintf(app->status, sizeof app->status, "Octave %+d", app->in.octave);
            break;
        case ACT_PAGE_KNOB:
            if (in_pads(app) && !app->ui.in_rack) { app_pads_knob(app, b->arg, e.value); break; }   // (a tab over the pads: as in the synth)
            if (in_pads(app)) break;                                            // a synth tab over the pads: the column knobs stay idle
            if (app->ui.smp_ed) break;                                          // (not the page under the EDIT page)
            if (!synth_ui_knobs_on_screen(&app->ui, &app->rack)) {              // K1..K4: macros 1..4 (2026-11-27)
                app->ui.knob_val[b->arg - 1] = e.value;
                app_play_macro(app, -1, e.ctl, b->arg - 1, e);
                break;
            }
            {
                const int k = b->arg - 1;
                changed = synth_ui_knob_row(&app->ui, &app->params, &app->seq, &app->rack, b->arg, e.value);
                if (changed) { audio_set_params(&app->rack, &app->params); app->dirty = true; }
                // Not caught yet, the value does not move but the legend's tick does (where the knob stands): it is redrawn too.
                else if (k >= 0 && k < SYNTH_UI_COL_KNOBS && app->ui.knob_catch_dir[k] != 0 && ui_legend_shown(&app->ui, &app->rack, false)
                         && ui_legend_h(app->display) > 0)
                    app->dirty = true;
            }
            break;
        case ACT_MACRO:
            changed = synth_ui_macro(&app->ui, &app->params, &app->seq, &app->rack, SYNTH_UI_KNOB_MACRO + (b->arg % SYNTH_UI_MACROS), b->arg, e.value);
            if (changed) { audio_set_params(&app->rack, &app->params); app->dirty = true; app_catch_stale = true; }
            synth_ui_macro_describe(&app->ui, &app->rack, b->arg, app->status, (int)sizeof app->status);
            break;
        case ACT_MACRO_LEARN: {                             // adds the row under the cursor to the macro
            char t[24], name[24], x[40];
            macro_t m;
            bool repeat = false;                            // a knob sends many events per turn: "Already in it" only once it was not just added
            snprintf(t, sizeof t, "MACRO %d", b->arg + 1);
            if (!synth_ui_target_at_cursor(&app->ui, &app->rack, &m)) snprintf(x, sizeof x, "Not a parameter");
            else {
                synth_ui_target_describe(NULL, NULL, &app->rack, &m, name, sizeof name, NULL, 0);
                if (synth_ui_macro_add(&app->ui, b->arg, &m)) snprintf(x, sizeof x, "+ %s (%d of %d)", name, app->ui.macro[b->arg].n, SYNTH_UI_MACRO_DESTS);
                else { snprintf(x, sizeof x, "%s", app_macro_refused(app, b->arg, &m)); repeat = e.kind == IN_VALUE; }
            }
            if (!repeat || !popup_info_showing(&app->popup)) popup_info(&app->popup, t, x, 0, audio_millis(), LEARN_INFO_MS);
            synth_ui_macro_describe(&app->ui, &app->rack, b->arg, app->status, (int)sizeof app->status);
            app->dirty = true;
            break;
        }
        case ACT_MASTER_VOLUME:
            if (synth_ui_set_volume(&app->ui, &app->rack, e.value)) { audio_set_master(&app->rack); app->dirty = true; }
            break;
        case ACT_VOLUME_STEP: {
            changed = false;
            for (int k = 0; k < (n < 0 ? -n : n) && k < 40; k++) changed |= synth_config_adjust(&app->rack.cfg, CFGP_VOLUME, n < 0 ? -1 : 1) != CFG_UNCHANGED;
            if (changed) { audio_set_master(&app->rack); app->dirty = true; }
            snprintf(app->status, sizeof app->status, "Volume %.2f", (double)app->rack.cfg.volume);
            break;
        }
        default: break;
    }
}
