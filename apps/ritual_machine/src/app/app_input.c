// Where an input event goes: a key (the matrix's, Play, B1..B3) takes its function from the key layout (core/keymap.h), the other controls theirs from the
// binding table (core/bindings.h), after the Shift / Mod layers (app_layers.c). The joystick is four buttons, or an XY controller.
#include "app/app_internal.h"
#include "core/keymap.h"
#include "core/curves.h"
#include <stdio.h>

// Looks the event up in the binding table and runs every row that matches. The table is always used as without a modifier: Shift and
// Mod are the layers (only a control whose layer entry is Default gets here).
static void app_dispatch(app_t *app, input_event_t e) {
    const uint8_t mods = MODS_NONE;
    for (int i = 0; i < bindings_count; i++) {
        const binding_t *b = &bindings[i];
        if (b->ctl != e.ctl) continue;
        if (e.kind == IN_RELEASE) {                         // only hold actions care, and the modifier state does not matter
            if (action_is_hold(b->act) && b->on == IN_PRESS) app_run_action(app, b, e);
        } else if (b->on == e.kind && (b->mods & mods)) {
            app_run_action(app, b, e);
        }
    }
}

// Every control but the keys and the joystick axes.
static void control_event(app_t *app, input_event_t e) {
    if (e.kind == IN_RELEASE) { app_seq_note_up(app, e.ctl); app_seq_erase_up(app, e.ctl); app_menu_up(app, e.ctl); app_push_up(app, e.ctl); app_note_off(app, e.ctl); app_dispatch(app, e); return; }   // a layer may have started a note on it
    const bool page = app->ui.qp_open != 0;                  // a quick page: K1..K4 are its values (a modifier held: the layer's, as ever)
    if (page && e.kind == IN_VALUE && e.ctl >= CTL_COL_KNOB_0 && e.ctl <= CTL_COL_KNOB_3 && app_active_layer(app) < 0 && !popup_modal(&app->popup)) {
        app_qpage_knob(app, e.ctl - CTL_COL_KNOB_0, e.value);
        return;
    }
    // the punch screen: K1..K4 play a kit's quick page. Before the layers, which note where a knob stands: its catch looks at where it stood.
    if (!page && app_punch_knobs(app) && e.kind == IN_VALUE && e.ctl >= CTL_COL_KNOB_0 && e.ctl <= CTL_COL_KNOB_3 && app_active_layer(app) < 0
        && !popup_modal(&app->popup)) {
        app_punch_knob(app, e.ctl - CTL_COL_KNOB_0, e.value);
        return;
    }
    if (!page && (app_curves_tab_knob(app, e) || app_mods_tab_select(app, e))) return;     // (the screen under a page takes no control)
    if (app->sections && e.ctl == CTL_ENC_A_SW && e.kind == IN_PRESS && app_sections_push(app)) return;
    if (app_layer_event(app, e) || app_map_knob(app, e)) return;
    app_dispatch(app, e);
}

/* ---------------- the keys: their function comes from the key layout (core/keymap.h) ---------------- */

// With sections (HWV2) the panel's buttons are fixed, whatever the key layout: B1 = Mod, B2 = Shift, B3 = Back.
static key_fn_t key_function(const app_t *app, control_id_t ctl, int key) {
    if (app->sections && ctl >= CTL_BTN_1 && ctl <= CTL_BTN_3)
        return (key_fn_t){ctl == CTL_BTN_1 ? ACT_MOD : ctl == CTL_BTN_2 ? ACT_SHIFT : ACT_BACK, 0};
    return keymap_get(key);
}

static void key_event(app_t *app, input_event_t e, int key, uint32_t now) {
    if (e.kind == IN_RELEASE) {
        app_seq_note_up(app, e.ctl);                        // (the key is up, whether its note is latched or not: Rec, app_seq.c)
        app_seq_erase_up(app, e.ctl);
        app_menu_up(app, e.ctl);                            // (Menu's short press acts at its release: app_lists.c)
        app_push_up(app, e.ctl);                            // (so does the push on a page's parameter row)
        app_note_off(app, e.ctl);
        app_pad_key_up(app, e.ctl);
        app_pads_back_up(app, e.ctl);
        const key_fn_t rf = keymap_get(key);
        if (rf.act == ACT_PAD_SELECT) app->in.pad_select = false;
        if (rf.act == ACT_PAD_MUTE)   app->in.pad_mute = false;
        if (app->in.shift_key == e.ctl) { app->in.shift = false; app->in.shift_key = CTL_NONE; }
        if (app->in.mod_key == e.ctl)   { app->in.mod = false;   app->in.mod_key = CTL_NONE; }
        gst_up(&app->in.reset, e.ctl);
        return;
    }
    if (e.kind != IN_PRESS) return;
    if (e.ctl == KEYMAP_RESET_KEY && now - app->boot_ms < KEYMAP_RESET_WINDOW_MS) gst_down(&app->in.reset, e.ctl, now);
    if (app->sections && e.ctl >= CTL_KEY(0, 0) && e.ctl <= CTL_KEY(0, 3)) {       // F1..F4: the section's screens (the layout's row 0 is not used)
        if (!popup_modal(&app->popup)) app_sections_key(app, e.ctl - CTL_KEY(0, 0));
        return;
    }
    if (app_sections_step_key(app, e.ctl)) return;
    const key_fn_t f = key_function(app, e.ctl, key);
    const bool modifier = f.act == ACT_SHIFT || f.act == ACT_MOD;      // a modifier key is always itself (a layer never takes it)
    const bool keys_tab = synth_ui_on_keys_tab(&app->ui, &app->rack), mods_tab = synth_ui_on_mods_tab(&app->ui, &app->rack);
    const bool header = app->ui.row == 0;                   // (the focus on the header: no key is being chosen)
    const bool back = f.act == ACT_BACK && (header || (keys_tab && app->ui.key_cur == key) || (mods_tab && app->ui.mods_ctl == e.ctl));   // (Back twice: the second goes back)
    const bool popup = popup_modal(&app->popup);            // (a popup takes the key)
    if (keys_tab && !back && !popup) {                      // the KEYS tab: a key selects itself in the list; only notes, the modifiers and Menu still act
        app->ui.key_cur = key;
        app->dirty = true;
        if (f.act != ACT_NOTE && !modifier && f.act != ACT_MENU) return;
    }
    if (!modifier && f.act != ACT_MENU && !back && !popup && app_mods_tab_select(app, e) && f.act != ACT_NOTE) return;   // the MODIFIERS tab: the same
    if (f.act == ACT_SHIFT) app->in.shift_key = e.ctl;
    if (f.act == ACT_MOD)   app->in.mod_key = e.ctl;
    if (!modifier && app_layer_event(app, e)) return;
    const binding_t b = {e.ctl, IN_PRESS, MODS_ANY, (action_id_t)f.act, f.arg};
    app_run_action(app, &b, e);
}

// The top-left function key held for KEYMAP_RESET_HOLD_MS, pressed during the first seconds after power-on: back to Default 1.
static void key_reset_check(app_t *app, uint32_t now) {
    if (!gst_held(&app->in.reset, now, KEYMAP_RESET_HOLD_MS)) return;
    keymap_reset();
    keymap_save();                      // no card yet: saved when it shows up (app_check_sd)
    app->keys_notice = true;
    app->keys_notice_ms = now;
    app->dirty = true;
}

static bool pie_open(const app_t *app);
static void pie_pick(app_t *app);

/* ---------------- the joystick as an XY controller (synth_ui.h: synth_ui_joy_*) ---------------- */

#define JOY_INFO_MS 1500

#define PUSH_LONG_MS 500

// The push on the synth's pages (ADR-046 phase 2): Enter (a value latches, a cog opens ...). On a parameter row it waits for the release, as
// held PUSH_LONG_MS it binds the row to the joystick instead (the user's design of 2026-10-07, which used the plain push). In XY mode a push
// binds at once (the stick plays: there is nothing to latch).
static void push_down(app_t *app, control_id_t ctl, uint32_t now);

void app_push_down(app_t *app, control_id_t ctl, uint32_t now) {
    const bool was = pie_open(app);
    push_down(app, ctl, now);
    if (!was && pie_open(app)) { app->in.pie_push = (int16_t)ctl; app->in.pie_pointed = false; }
}

// What the stick changed on the pads goes to the engine (the kit's bindings, ui->joy_apply), and the kit's bindings are saved with the pads.
static void joy_flush(app_t *app) {
    const uint8_t f = app->ui.joy_apply;
    if (!f) return;
    app->ui.joy_apply = 0;
    if (f & QP_PAD) app_pad_changed(app, app->ui.qp_pad);
    if (f & QP_FX) app_fx_changed(app);
}

static void push_down(app_t *app, control_id_t ctl, uint32_t now) {
    macro_t m;
    if (in_pads(app)) {                                 // the kit's bindings: a value of the pad editor, an FX module or the pattern's settings (not its Steps)
        const bool value = !app->ui.smp_ed && pads_ui_target_at_cursor(&app->ui, &m) && !(m.kind == QP_KIND_PSEQ && m.prm == PSP_STEPS);
        if (value && app->ui.joy_xy && app_joy_bind(app)) return;
        if (value && !app->ui.joy_xy) { gst_down(&app->in.push, ctl, now); return; }
        app_ui_event(app, UI_LATCH);
        return;
    }
    const bool pages = !in_pads(app) && !app->ui.smp_ed && (app->ui.in_rack ? synth_ui_node_target(&app->ui, &app->rack, &m) : !synth_ui_shows_seq(&app->ui));   // (a node page's value row)
    if (pages && app->ui.joy_xy && app_joy_bind(app)) return;
    if (pages && !app->ui.joy_xy && synth_ui_target_at_cursor(&app->ui, &app->rack, &m)) {
        gst_down(&app->in.push, ctl, now);
        return;
    }
    app_ui_event(app, UI_LATCH);
}

void app_push_poll(app_t *app, uint32_t now) {
    if (gst_held(&app->in.push, now, PUSH_LONG_MS)) app_joy_bind(app);
}

void app_push_up(app_t *app, control_id_t ctl) {
    if (app->in.pie_push == (int16_t)ctl) {                     // the push that opened a pie, held, the stick pointed: let go, it picks
        app->in.pie_push = 0;
        if (app->in.pie_pointed && pie_open(app)) {
            pie_pick(app);
        }
    }
    if (gst_up(&app->in.push, ctl) == GST_SHORT) app_ui_event(app, UI_LATCH);
}

// A push held on a page row: binds its parameter (the rules: synth_ui_joy_click). False when the row is not a parameter.
bool app_joy_bind(app_t *app) {
    int axis = 0;
    const joy_click_t r = synth_ui_joy_click(&app->ui, &app->rack, &axis);
    if (r == JOY_CLICK_NONE) return false;
    char name[24], t[40];
    const mapping_t *m = &app->ui.joy[axis];
    if (!synth_ui_target_describe(NULL, NULL, &app->rack, &m->t, name, sizeof name, NULL, 0)) snprintf(name, sizeof name, "?");
    snprintf(t, sizeof t, "%s %s%s", axis ? "Y" : "X", name, mapping_min(m) > mapping_max(m) ? " (inv)" : "");
    popup_info(&app->popup, r == JOY_CLICK_SWAPPED ? "JOY SWAP" : "JOY", t, 0, audio_millis(), JOY_INFO_MS);
    if (app->ui.joy_xy) synth_ui_joy_mode(&app->ui, &app->params, &app->seq, &app->rack, true);   // XY mode: the new binding rests where its value is
    joy_flush(app);
    if (app->ui.joy_kit) persist_touch(&app->keep, KEEP_PADS, audio_millis());
    app->dirty = true;
    return true;
}

void app_joy_xy_off(app_t *app) {                 // leaving the section: XY mode off, its parameters back where they were
    if (app->ui.joy_xy) synth_ui_joy_mode(&app->ui, &app->params, &app->seq, &app->rack, false);
    joy_flush(app);
}

// The joystick's direction as a control: pressed (again: the repeat), let go.
static void joy_button(app_t *app, int dir, input_kind_t kind) {
    static const uint8_t ctl[GST_DIRS] = {CTL_NONE, CTL_JOY_LEFT, CTL_JOY_RIGHT, CTL_JOY_UP, CTL_JOY_DOWN};
    if (dir != GST_CENTRE) control_event(app, (input_event_t){(control_id_t)ctl[dir], kind, 0, false});
}

void app_joy_mode(app_t *app, bool on) {
    if (on) {                                           // a held direction is let go: the stick stops navigating
        joy_button(app, app->in.joy.dir, IN_RELEASE);
        app->in.joy.dir = GST_CENTRE;
    }
    synth_ui_joy_mode(&app->ui, &app->params, &app->seq, &app->rack, on);
    joy_flush(app);
    popup_info(&app->popup, "JOY", on ? "XY mode" : "Navigation", 0, audio_millis(), JOY_INFO_MS);
    app->dirty = true;
}

/* ---------------- joystick as four buttons ---------------- */

// A pie is up (ADR-071): a popup's, or the SEQUENCER page's own.
static bool pie_open(const app_t *app) {
    if (popup_modal(&app->popup)) return popup_pie_open(&app->popup);
    if (app->ui.br_open || app->ui.qp_open || app->ui.smp_ed) return false;
    return in_pads(app) ? pads_ui_pie_open(&app->ui) : synth_ui_pie_open(&app->ui, &app->rack);
}

// Picks what the pie on screen has highlighted.
static void pie_pick(app_t *app) {
    if (popup_modal(&app->popup)) popup_confirm(&app->popup);
    else app_ui_event(app, UI_LATCH);
    app->dirty = true;
}

// Where the stick is, for the pie's dot: -100..100 an axis, 0 around the centre (its noise).
static int pie_axis(int d) {
    const int v = d * 100 / (INPUT_AXIS_CENTER - 1);
    return v > 100 ? 100 : v < -100 ? -100 : v > -5 && v < 5 ? 0 : v;
}

// The joystick in a pie: it points (the nearest option), all the way out it picks; no navigation until it is back in the middle.
// False: the stick is not a pie's.
static bool joy_pie(app_t *app, uint32_t now) {
    const int dx = app->in.axis_x - INPUT_AXIS_CENTER, dy = app->in.axis_y - INPUT_AXIS_CENTER;
    const int oct = gst_stick_oct(dx, dy, JOY_OUT);
    const bool open = pie_open(app), was_out = app->in.joy_out;
    app->in.joy_out = oct >= 0;
    const int x = pie_axis(dx), y = pie_axis(dy);
    if (open && (x != app->ui.pie_x || y != app->ui.pie_y)) app->dirty = true;
    app->ui.pie_x = (int8_t)x;
    app->ui.pie_y = (int8_t)y;
    popup_stick(&app->popup, x, y);
    if (oct < 0) app->in.pie_full_ms = 0;
    if (!open && !app->in.pie_stick) return false;
    if (oct < 0) { app->in.pie_stick = app->in.pie_spent = false; app->in.pie_far = 0; return true; }
    if (!app->in.pie_stick) {                                                   // a direction held from before is let go
        gst_stick_move(&app->in.joy, GST_CENTRE, now, JOY_REPEAT_FIRST_MS);
        app->in.pie_stick = true;
        app->in.pie_spent = was_out;                                            // (out before the pie: it picks nothing by itself)
    }
    if (!open) return true;                                                     // (closed with the stick still out)
    const int32_t far = (int32_t)dx * dx + (int32_t)dy * dy;
    if (far < (int32_t)JOY_PICK * JOY_PICK) app->in.pie_full_ms = 0;
    if (far < app->in.pie_far / 16 * 9) return true;                            // (springing back: under 3/4 of where it was)
    app->in.pie_far = far;
    app->in.pie_pointed = app->in.pie_plain = true;
    if (popup_modal(&app->popup)) popup_point_near(&app->popup, x, y);
    else app_ui_event(app, (ui_event_t)(UI_POINT + oct));
    app->dirty = true;
    if (far >= (int32_t)JOY_PICK * JOY_PICK && !app->in.pie_spent && (!app->in.pie_full_ms || app->in.pie_full_oct != oct)) {
        app->in.pie_full_ms = now ? now : 1;
        app->in.pie_full_oct = (uint8_t)oct;
    }
    return true;
}

// Every step: the stick held all the way out picks; the highlighted box shows how far that is.
static void pie_step(app_t *app, uint32_t now) {
    if (app->in.pie_full_ms && now - app->in.pie_full_ms >= JOY_PICK_MS) {
        app->in.pie_full_ms = 0;
        if (pie_open(app)) {
            app->in.pie_spent = true;
            app->in.pie_push = 0;               // (the push that opened the pie, still held: let go, nothing more)
            pie_pick(app);
        }
    }
    // (the push that opened the pie, still held: letting it go picks what is pointed at, so that shows)
    int fx = app->in.pie_plain && !app->in.pie_push && pie_open(app) ? PIE_FX_PLAIN : PIE_FX_NONE;
    if (app->in.pie_full_ms && pie_open(app)) fx = 1 + (int)((now - app->in.pie_full_ms) * 99 / JOY_PICK_MS);
    if (fx != app->ui.pie_fx) app->dirty = true;
    app->ui.pie_fx = (int8_t)fx;
    popup_fx(&app->popup, fx);
}

static void joy_update(app_t *app, uint32_t now) {
    if (joy_pie(app, now)) return;
    if (app->ui.joy_xy) {                               // XY mode: the axes drive the bound parameters (the pads': the kit's), no navigation
        const int16_t lx = app->ui.joy_last[0], ly = app->ui.joy_last[1];
        bool changed = synth_ui_joy_axis(&app->ui, &app->params, &app->seq, &app->rack, 0, app->in.axis_x);
        changed |= synth_ui_joy_axis(&app->ui, &app->params, &app->seq, &app->rack, 1, app->in.axis_y);
        if (changed) { if (in_pads(app)) joy_flush(app); else audio_set_params(&app->rack, &app->params); app->dirty = true; app_catch_stale = true; }
        else if (lx != app->ui.joy_last[0] || ly != app->ui.joy_last[1]) app->dirty = true;   // the stick moved but wrote nothing (no target, back to centre): the XY pad still follows it
        return;
    }
    const int was = app->in.joy.dir, dir = gst_stick_dir(app->in.axis_x - INPUT_AXIS_CENTER, app->in.axis_y - INPUT_AXIS_CENTER, JOY_OUT);
    if (!gst_stick_move(&app->in.joy, dir, now, JOY_REPEAT_FIRST_MS)) return;
    joy_button(app, was, IN_RELEASE);
    joy_button(app, dir, IN_PRESS);
}

/* ---------------- the step's side ---------------- */

// One input event: a joystick axis, a key, or any other control.
void app_input_event(app_t *app, input_event_t e, uint32_t now) {
    const int key = keymap_key_of(e.ctl);
    if (e.ctl == CTL_JOY_X || e.ctl == CTL_JOY_Y) {
        if (e.ctl == CTL_JOY_X) app->in.axis_x = e.value; else app->in.axis_y = e.value;
        joy_update(app, now);
        return;
    }
    if (e.ctl != CTL_NONE) app->in.pie_plain = false;       // (a key or an encoder: the highlight is theirs again)
    if (key >= 0) {
        key_event(app, e, key, now);
    } else {
        control_event(app, e);
    }
}

// Every step: the held joystick direction repeats, the key that resets the layout is watched, Menu held long opens the page list.
void app_input_poll(app_t *app, uint32_t now) {
    if (gst_stick_repeat(&app->in.joy, now, JOY_REPEAT_MS)) joy_button(app, app->in.joy.dir, IN_PRESS);
    key_reset_check(app, now);
    app_menu_poll(app, now);
    app_push_poll(app, now);
    pie_step(app, now);
}
