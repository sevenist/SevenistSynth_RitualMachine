#include "app/key_leds.h"
#include "app/app_internal.h"
#include "core/modifiers.h"
#include "core/keymap.h"
#include "core/led_roles.h"
#include "core/audio.h"
#include "core/controls.h"

#define KEY_LEDS_PERIOD_MS 20                                // repaint rate without input (the Play LED follows the sequencer)
#define MUTE_PULSE_MS      800                               // a muted pad that sounds: red <-> its playing colour, one round trip

static led_color_t mix(led_color_t a, led_color_t b, int t256) {    // t256 = 0 (a) .. 256 (b)
    return (led_color_t){(uint8_t)(a.r + ((b.r - a.r) * t256 >> 8)), (uint8_t)(a.g + ((b.g - a.g) * t256 >> 8)), (uint8_t)(a.b + ((b.b - a.b) * t256 >> 8))};
}

static bool beat_flash(void) {                               // the clock runs: a flash on every beat, a longer one on beat 1
    int bar, beat, frac;
    if (!audio_transport(&bar, &beat, &frac)) return false;
    return frac < (beat == 1 ? 128 : 64);
}

// Whether a key's role is in its active state now (see led_roles.h).
static bool key_active(const app_t *app, control_id_t ctl, key_fn_t f) {
    switch (f.act) {
        case ACT_NOTE:   return app->in.held[ctl] != 0;
        case ACT_SHIFT:  return app->in.shift;
        case ACT_MOD:    return app->in.mod;
        case ACT_MENU:   return !synth_ui_at_home(&app->ui, &app->rack);   // (lit away from home, the map: Menu goes back there)
        case ACT_PLAY: case ACT_TEMPO: case ACT_TAP: return beat_flash();
        case ACT_METRONOME: return app->metronome;
        case ACT_LATCH: case ACT_SELECT: case ACT_VALUE_ADJUST: case ACT_VALUE_FINE: case ACT_VALUE_RESET: return app->ui.latched;
        case ACT_ZOOM:   return synth_ui_map_can_zoom(&app->ui, f.arg);
        case ACT_KEY_PAGE: return keymap_shows(f.arg);                        // (its page is shown)
        case ACT_SECTION: return app->section == SECTION_PADS;
        case ACT_PAD_SELECT: return app->in.pad_select;
        case ACT_PAD_MUTE: return app->in.pad_mute;
        case ACT_PAD_STOP: return app->pads_shown != 0;     // something to stop
        case ACT_JOY_MODE: return app->ui.joy_xy;
        case ACT_OCTAVE: return f.arg > 0 ? app->in.octave > 0 : app->in.octave < 0;
        case ACT_PAD:    return (app->pads_shown >> (app->ui.pad_bank * PADS_PER_BANK + (f.arg & 15))) & 1;    // the pad sounds
        case ACT_PAD_BANK: return app->ui.pad_bank == f.arg;
        default:         return false;
    }
}

/* ---------------- the pots (ADR-045): on a board with LEDs under them ---------------- */

// v 0..1: pale (white at the colour's brightness with a quarter of the colour) .. the full colour.
static led_color_t saturate(led_color_t c, float v) {
    const int m = c.r > c.g ? (c.r > c.b ? c.r : c.b) : (c.g > c.b ? c.g : c.b);
    const int t = 64 + (int)((v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v) * 192.0f);
    return mix((led_color_t){(uint8_t)m, (uint8_t)m, (uint8_t)m}, c, t);
}

// A pot of `role`: its Active shade once caught, else Idle; the value as saturation when the role says so (v < 0: no value).
static led_color_t pot_color(int role, bool caught, float v) {
    const led_color_t c = led_role_rgb(role, caught);
    return led_role(role)->value && v >= 0.0f ? saturate(c, v) : c;
}

static const control_id_t macro_knob[3] = {CTL_KNOB_R1, CTL_KNOB_R2, CTL_KNOB_R3};

// A pot that plays macro k: the macro's colour at the Knob role's Caught brightness, at its Away brightness while the macro has no
// destination or the knob has not caught it; its value `v` as saturation when the Knob role says so.
static led_color_t macro_shade(const app_t *app, int k, bool caught, float v) {
    const macro_def_t *m = &app->ui.macro[k];
    const led_role_def_t *kr = led_role(LR_KNOB);
    const led_color_t c = led_shade_rgb((led_shade_t){m->color, m->n && caught ? kr->active.pct : kr->idle.pct});
    return kr->value && m->n && v >= 0.0f ? saturate(c, v) : c;
}

// The LEDS tab: the pots of the role shown light (Idle on the Idle rows), the others are off.
static void pot_preview(const app_t *app, bool idle) {
    const int r = app->ui.led_role;
    const led_color_t knob = r == LR_KNOB ? led_role_rgb(LR_KNOB, !idle) : (led_color_t){0, 0, 0};
    for (int k = 0; k < SYNTH_UI_COL_KNOBS; k++) controls_led((control_id_t)(CTL_COL_KNOB_0 + k), knob);
    for (int k = 0; k < 3; k++) controls_led(macro_knob[k], knob);
    controls_led(CTL_VOLUME, r == LR_VOLUME ? led_role_rgb(LR_VOLUME, !idle) : (led_color_t){0, 0, 0});
    controls_led(CTL_ENC_A, r == LR_ENC ? led_role_rgb(LR_ENC, !idle) : (led_color_t){0, 0, 0});
}

// Encoder A (ADR-045): the section (Enc A's Idle shade in the synth, Active in Pads); a recording armed blinks it, one running lights
// it, in Rec's Active colour as the Rec key: the synth's notes (armed, then with the sequencer running), the pattern's sound, the Pads' capture
// and their sequencer's live record.
static void enc_led(const app_t *app, uint32_t now_ms) {
    const bool pads = app->section == SECTION_PADS;
    const int cap = app->ui.cap_state;
    const bool recording = (app->rec.armed && app->seq.running) || app->ui.seq_audio || cap == CAPTURE_ST_RECORDING
                           || cap == CAPTURE_ST_FINISHING || (app->ui.pseq_rec && app->pads_run);
    const bool armed = (app->rec.armed && !app->seq.running) || cap == CAPTURE_ST_ARMED || (app->ui.pseq_rec && !app->pads_run);
    if (recording || (armed && (now_ms / 150) % 2)) controls_led(CTL_ENC_A, led_role_rgb(LR_REC, true));
    else controls_led(CTL_ENC_A, led_role_rgb(LR_ENC, pads));
}

// A pot shows what it drives now (the knob resolver, app_knobs.c): dark when nothing, else its role's shade (Away until caught) or its
// macro's colour, with the value as saturation.
static led_color_t pot_led(const app_t *app, const knob_drive_t *d) {
    if (d->cell.state < 0) return (led_color_t){0, 0, 0};
    if (d->map_place >= 0) {                                 // R1..R3 on the wide map: the colour of the bar they drive
        const led_color_t c = led_shade_rgb(led_map_knob_shade(d->map_place, true));
        return led_role(LR_KNOB)->value && d->cell.value >= 0.0f ? saturate(c, d->cell.value) : c;
    }
    if (d->macro >= 0) return macro_shade(app, d->macro, d->cell.state == 1, d->cell.value);
    return pot_color(d->role, d->cell.state == 1, d->cell.value);
}

static void pot_leds(app_t *app) {
    knob_drive_t pot[APP_POTS];
    app_knobs_resolve(app, pot);
    for (int i = 0; i < APP_POTS; i++) controls_led(pot[i].ctl, pot_led(app, &pot[i]));
}

// What a key does now: its layout function, or, while a modifier is held, the Action its entry in that layer gives it (core/modifiers.h;
// a Default entry keeps the layout's function). Shift and Mod keys stay what they are: they are the modifier held.
static key_fn_t key_fn_now(const app_t *app, control_id_t ctl, key_fn_t f) {
    const int layer = app_active_layer(app);
    if (layer < 0 || f.act == ACT_SHIFT || f.act == ACT_MOD) return f;
    const mod_entry_t me = app_layer_entry(app, layer, ctl);
    return me.kind == ME_ACTION ? keymap_resolve(keymap_key_of(ctl), (key_fn_t){me.act, me.arg}) : f;
}

void key_leds_update(app_t *app, bool input_event, uint32_t now_ms) {
    if (app->asleep) { app_sleep_leds(app, now_ms); return; }       // sleep mode's light show
    static uint32_t last_ms;
    static unsigned last_rev;
    const bool edited = led_roles_rev() != last_rev;          // a colour edited in the LEDS tab shows at once
    if (!input_event && !edited && now_ms - last_ms < KEY_LEDS_PERIOD_MS) return;
    last_ms = now_ms;
    last_rev = led_roles_rev();
    // The LEDS tab: only the keys of the role shown light, in the shade being edited (Idle on the Idle rows, else Active); the others are off
    // so no other colour hides it.
    const bool preview = synth_ui_on_leds_tab(&app->ui, &app->rack);
    const bool preview_idle = app->ui.row == 2 || app->ui.row == 3;   // scr_leds.c rows: 1 Role, 2 Idle, 3 Idle %, 4 Active, 5 Act %
    for (int r = 0; r < KEY_ROWS; r++)
        for (int c = 0; c < KEY_COLS; c++) {
            if (!controls_key_present(r, c)) continue;
            const control_id_t ctl = (control_id_t)CTL_KEY(r, c);
            const key_fn_t base = keymap_get(r * KEY_COLS + c);
            const bool fkey = app->sections && r == 0 && c < 4;      // F1..F4: the section's screens, not the key layout's (ADR-064)
            if (preview) {
                const int role = fkey ? LR_SECTION : led_role_of(base);
                controls_led(ctl, role == app->ui.led_role ? led_role_rgb(role, !preview_idle) : (led_color_t){0, 0, 0});
                continue;
            }
            if (fkey) {
                controls_led(ctl, app_sections_led_rgb(app, c));
                continue;
            }
            if (!in_pads(app) && app_sections_steps(app) && r > 0 && c < 4 && app_active_layer(app) < 0) {   // the synth's steps (ADR-066)
                const seq_t *q = &app->seq;
                const int cursor = app->ui.cursor < q->steps ? app->ui.cursor : q->steps - 1;
                const int step = cursor / SEQ_PAGE * SEQ_PAGE + (r - 1) * 4 + c;
                if (step >= q->steps) controls_led(ctl, (led_color_t){0, 0, 0});
                else if (q->running && step == q->pos) controls_led(ctl, led_role_rgb(LR_PLAY, true));
                else controls_led(ctl, led_role_rgb(LR_PAD, !seq_step_is_rest(&q->step[step])));
                continue;
            }
            const key_fn_t f = key_fn_now(app, ctl, base);
            const int role = led_role_of(f);
            if (f.act == ACT_PAD && app_pads_chroma(app) && !app->in.shift && !app->in.mod) {      // chromatic mode: the keys' notes
                const int semis = app_pads_chroma_semis(app, f.arg & 15);
                if (semis == CHROMA_NONE || pad_empty(&app->pads.pad[pads_ui_pad(&app->ui)])) controls_led(ctl, (led_color_t){0, 0, 0});
                else controls_led(ctl, led_role_rgb(led_role_of((key_fn_t){ACT_NOTE, (int8_t)semis}), app->in.pad_note[ctl] != 0));
                continue;
            }
            if (f.act == ACT_PAD && app_pads_punch(app) && !app->in.shift && !app->in.mod) {       // punch keys: in, out, or no module
                const int st = app_punch_led(app, f.arg & 15);
                controls_led(ctl, st < 0 ? (led_color_t){0, 0, 0} : st ? led_role_rgb(LR_BACK, true) : led_role_rgb(LR_PAD, false));
                continue;
            }
            if (f.act == ACT_PAD && (app->ui.pad_steps || app_sections_steps(app)) && app->pbank.pat && !pads_ui_song_shown(&app->ui)) {   // step mode: the selected pad's steps of the page shown
                const pseq_pattern_t *pt = &app->pbank.pat[app->pbank.cur];
                const int cursor = app->ui.pseq_step < pt->steps ? app->ui.pseq_step : pt->steps - 1;
                const int step = cursor / SEQ_PAGE * SEQ_PAGE + (f.arg & 15);
                const bool hit = step < pt->steps && pseq_find(pt, pads_ui_pad(&app->ui), step) >= 0;
                if (step >= pt->steps || (hit ? false : step >= pseq_lane_len(pt, pads_ui_pad(&app->ui)))) controls_led(ctl, (led_color_t){0, 0, 0});   // past the pattern's end, or the track's lane
                else if (step == app->ui.pseq_pos) controls_led(ctl, led_role_rgb(LR_PLAY, true));     // the playhead
                else if (hit) controls_led(ctl, led_role_rgb(LR_PAD, true));
                else controls_led(ctl, led_role_rgb(LR_PAD, false));
                continue;
            }
            if (f.act == ACT_PAD) {                          // an empty pad is dark, a muted one shows Back's idle colour (unless it sounds)
                const int pad = app->ui.pad_bank * PADS_PER_BANK + (f.arg & 15);
                const pad_t *p = &app->pads.pad[pad];
                const pseq_bank_t *b = &app->pbank;
                // muted as it sounds: the pad's, or the song's; on the song list, the entry under the cursor
                const bool muted = !b->pat ? p->mute : pads_ui_song_shown(&app->ui) ? p->mute || (b->song[b->sel < b->len ? b->sel : 0].mutes >> pad & 1)
                                                                                    : pseq_pad_muted(b, pad, p->mute);
                if (pad_empty(p)) { controls_led(ctl, (led_color_t){0, 0, 0}); continue; }
                if (muted && !key_active(app, ctl, f)) { controls_led(ctl, led_role_rgb(LR_BACK, false)); continue; }
                if (muted) {                                 // muted but sounding (user, 2026-10-10): a smooth pulse red <-> the pad colour
                    const int ph = (int)(now_ms % MUTE_PULSE_MS) * 512 / MUTE_PULSE_MS;     // 0..511: up, then down
                    controls_led(ctl, mix(led_role_rgb(LR_BACK, true), led_role_rgb(LR_PAD, true), ph < 256 ? ph : 511 - ph));
                    continue;
                }
            }
            if (f.act == ACT_PAD_REC) {                      // Rec: Idle, blinking to Active while armed, Active while it records
                const int st = app->ui.cap_state;
                const bool lit = st == CAPTURE_ST_RECORDING || st == CAPTURE_ST_FINISHING || (st == CAPTURE_ST_ARMED && (now_ms / 150) % 2);
                controls_led(ctl, led_role_rgb(LR_REC, lit));
                continue;
            }
            controls_led(ctl, led_role_rgb(role, key_active(app, ctl, f)));
        }
    if (preview) pot_preview(app, preview_idle);
    else { pot_leds(app); enc_led(app, now_ms); }
    leds_set_brightness(app->rack.cfg.led_pct);              // (the MACHINE tab's LEDs)
    leds_show();                                             // the driver sends only when something changed
}
