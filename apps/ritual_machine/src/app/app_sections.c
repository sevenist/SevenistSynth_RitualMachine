// The sections on HWV2 (core/sections.h): F1..F4 open the current section's screens, B1 / B2 / B3 are Mod / Shift / Back, Shift + Back is
// the menu, Mod + Back the settings of the screen on show. The section is read from the screen on show, not from a history. Encoder A's
// click changes what the 16 keys are (ADR-066): the section's playing keys, or the steps of its sequencer.
#include "app/app_internal.h"
#include "core/keymap.h"
#include "core/led_roles.h"
#include "core/led_palette.h"

#define SEC_INFO_MS 1500
#define ASSIGN_MS   8000         // "To a key": how long the next key is waited for

static bool is_page(sec_target_t t) { return t >= TGT_SOUND_PAGE1 && t <= TGT_KIT_PAGE3; }

// A tab's pages (ADR-074): the screens its key goes through when it is pressed again. One screen: the key's own "again" (MAP: its top,
// GRID: out of a pad's editor, STEPS: the next page of 16 steps).
static int family(sec_target_t t, sec_target_t f[3]) {
    switch (t) {
        case TGT_SOUND: case TGT_PRESETS:     f[0] = TGT_SOUND; f[1] = TGT_PRESETS; return 2;
        case TGT_SEQ: case TGT_SEQ_SETUP:     f[0] = TGT_SEQ; f[1] = TGT_SEQ_SETUP; return 2;
        case TGT_MACROS: case TGT_GLOBAL:     f[0] = TGT_MACROS; f[1] = TGT_GLOBAL; return 2;
        case TGT_GRID: case TGT_FILES:        f[0] = TGT_GRID; f[1] = TGT_FILES; return 2;
        case TGT_SOUND_PAGE1: case TGT_SOUND_PAGE2: case TGT_SOUND_PAGE3:
            for (int i = 0; i < 3; i++) f[i] = (sec_target_t)(TGT_SOUND_PAGE1 + i);
            return 3;
        case TGT_KIT_PAGE1: case TGT_KIT_PAGE2: case TGT_KIT_PAGE3:
            for (int i = 0; i < 3; i++) f[i] = (sec_target_t)(TGT_KIT_PAGE1 + i);
            return 3;
        default: f[0] = t; return 1;
    }
}
static int page_of(sec_target_t key, sec_target_t shown, int *pages) {   // the page of `key`'s tab that `shown` is, -1: not of it
    sec_target_t f[3];
    const int n = family(key, f);
    for (int i = 0; i < n; i++) if (f[i] == shown) { *pages = n; return i; }
    return -1;
}

static sec_t section_now(const app_t *app) {
    if (app->ui.qp_open) return (sec_t)app->ui.qp_sec;            // a quick page lies over its section's screen
    if (in_pads(app)) return app->ui.in_rack && synth_ui_where(&app->ui, &app->rack) == SYNTH_GO_JOY ? SEC_PADS2 : SEC_PADS;   // (the stick's XY pad over the pads)
    const synth_go_t w = synth_ui_where(&app->ui, &app->rack);
    return app->ui.in_rack && (w == SYNTH_GO_MACROS || w == SYNTH_GO_JOY || w == SYNTH_GO_GMACROS) ? SEC_SYNTH2 : SEC_SYNTH;
}

// The screen on show as a target; TGT_NONE: none of them (a setup tab, a browser).
static sec_target_t screen_now(const app_t *app) {
    const synth_ui_t *ui = &app->ui;
    if (ui->smp_ed) return TGT_NONE;
    if (ui->br_open) return in_pads(app) && ui->br_open == BROWSE_PAD ? TGT_FILES : TGT_NONE;
    if (ui->qp_open) return (sec_target_t)(TGT_SOUND_PAGE1 + ui->qp_open - 1);
    if (in_pads(app)) {
        if (ui->in_rack) return synth_ui_where(ui, &app->rack) == SYNTH_GO_JOY ? TGT_PAD_JOY : TGT_NONE;
        if (ui->pad_fx) return TGT_PAD_FX;
        if (ui->pad_steps) return ui->pseq_setup ? TGT_PAD_PATTERNS : TGT_STEPS;
        return TGT_GRID;
    }
    switch (synth_ui_where(ui, &app->rack)) {
        case SYNTH_GO_RACK:      return TGT_MAP;
        case SYNTH_GO_SOUND:     return TGT_SOUND;
        case SYNTH_GO_SEQ:       return TGT_SEQ;
        case SYNTH_GO_SEQ_SETUP: return TGT_SEQ_SETUP;
        case SYNTH_GO_GMACROS:   return TGT_GLOBAL;
        case SYNTH_GO_PATTERNS:  return TGT_PATTERNS;
        case SYNTH_GO_MACROS:    return TGT_MACROS;
        case SYNTH_GO_JOY:       return TGT_JOY;
        case SYNTH_GO_PRESETS:   return TGT_PRESETS;
        default:                 return TGT_NONE;
    }
}

static void notice(app_t *app, const char *title, const char *text) {
    popup_info(&app->popup, title, text, 0, audio_millis(), SEC_INFO_MS);
}

static void side(app_t *app, bool pads) { if (in_pads(app) != pads) app_set_section(app, pads); }

// The map again: a node page, its SET page or the node menu closed (as Back does it).
static void map_top(app_t *app) {
    for (int i = 0; i < 4 && (app->ui.map_at || app->ui.rack_menu); i++) app_ui_event(app, UI_BACK);
}

int app_sections_layout(const app_t *app) { return app->sections ? app->layout[section_now(app)] : LAY_PLAY; }
bool app_sections_steps(const app_t *app) { return app_sections_layout(app) == LAY_STEPS; }

// The 16 keys' next layout among those the section has on. The Pads' STEPS screen keys are steps whatever the layout.
static void cycle_layout(app_t *app, int dir) {
    const sec_t s = section_now(app);
    if (in_pads(app) && !app->ui.in_rack && app->ui.pad_steps) { notice(app, "KEYS", "Steps on this screen"); app->dirty = true; return; }
    const int was = app->layout[s];
    app->layout[s] = (uint8_t)sections_layout_step(&app->secmap, s, was, dir);
    char t[20];
    snprintf(t, sizeof t, app->layout[s] == was ? "%s only" : "%s", sections_layout_name(s, app->layout[s]));
    notice(app, "KEYS", t);
    app->dirty = true;
}

static void go(app_t *app, sec_target_t t, sec_t in) {      // `in`: the section a quick page opens in
    synth_ui_t *ui = &app->ui;
    if (t == TGT_LAYOUT_NEXT || t == TGT_LAYOUT_PREV) { cycle_layout(app, t == TGT_LAYOUT_PREV ? -1 : 1); return; }
    const bool again = screen_now(app) == t;                      // the key of the screen on show: its top
    if (ui->br_open) app_browse_close(app, false);
    ui->smp_ed = 0;
    ui->latched = false;
    ui->view_sel = ui->cog_sel = false;
    if (t >= TGT_KEYS1 && t <= TGT_KEYS_NEXT) {
        const binding_t b = {CTL_NONE, IN_PRESS, MODS_ANY, ACT_KEY_PAGE, t - TGT_KEYS1};     // (KEYS_NEXT: KEYMAP_PAGES)
        app_run_action(app, &b, (input_event_t){CTL_NONE, IN_PRESS, 0, false});
        return;
    }
    qpage_ui_close(ui);
    app_catch_stale = true;
    if (is_page(t)) {                                             // a quick page: over the screen on show (a sound's: the synth's side)
        sec_t s = in;
        if (t <= TGT_SOUND_PAGE3) { side(app, false); if (sections_pads(s)) s = SEC_SYNTH; }      // (a sound's page is the synth's)
        else if (sections_pads(s)) side(app, true);                                              // (a kit's: PADS and PADS 2 are on the pads)
        qpage_ui_open(ui, t - TGT_SOUND_PAGE1 + 1);
        ui->qp_sec = (uint8_t)s;
        app->dirty = true;
        return;
    }
    switch (t) {
        case TGT_MAP:      side(app, false); synth_ui_go(ui, &app->rack, SYNTH_GO_RACK); if (again) map_top(app); break;
        case TGT_SOUND:    side(app, false); synth_ui_go(ui, &app->rack, SYNTH_GO_SOUND); break;
        case TGT_SEQ:      side(app, false); synth_ui_go(ui, &app->rack, SYNTH_GO_SEQ); break;
        case TGT_PATTERNS: side(app, false); synth_ui_go(ui, &app->rack, SYNTH_GO_PATTERNS); break;
        case TGT_MACROS:   side(app, false); synth_ui_go(ui, &app->rack, SYNTH_GO_MACROS); break;
        case TGT_JOY:      side(app, false); synth_ui_go(ui, &app->rack, SYNTH_GO_JOY); break;
        case TGT_PRESETS:  side(app, false); synth_ui_go(ui, &app->rack, SYNTH_GO_PRESETS); break;
        case TGT_SEQ_SETUP: side(app, false); synth_ui_go(ui, &app->rack, SYNTH_GO_SEQ_SETUP); break;
        case TGT_GLOBAL:   side(app, false); synth_ui_go(ui, &app->rack, SYNTH_GO_GMACROS); break;
        case TGT_GRID:
            side(app, true);
            app_pads_view_go(app, VIEW_EDIT);
            if (again) { ui->pad_edit = false; app->pads_edit_keep = false; }
            break;
        case TGT_PAD_FX:
            side(app, true);
            app_pads_view_go(app, VIEW_RACK);
            break;
        case TGT_STEPS:
        case TGT_PAD_PATTERNS:
            side(app, true);
            app_pads_view_go(app, VIEW_SEQ);
            if (ui->pad_steps) { ui->pseq_setup = t == TGT_PAD_PATTERNS; ui->pseq_song = false; ui->pseq_row = 0; ui->pad_smp = false; }
            if (again && t == TGT_STEPS) pads_ui_steps_turn(ui);          // (STEPS again: the next page of 16 steps)
            break;
        case TGT_FILES:
            side(app, true);
            app_pads_view_go(app, VIEW_EDIT);
            app_browse_open(app, BROWSE_PAD);
            break;
        case TGT_PAD_JOY:                                             // the JOY tab over the pads: the kit's two bindings
            side(app, true);
            app_pads_tab(app, SYNTH_GO_JOY);
            break;
        default: notice(app, "KEYS", "Nothing on this key"); break;
    }
    app->dirty = true;
    app_catch_stale = true;
}

// The screen under a section's quick page: the section's first, PADS 2's (a page) is the grid.
static sec_target_t under(sec_t s) { return s == SEC_PADS2 ? TGT_GRID : sections_home(s); }

// A section: the screen it was left on; its own section again: its first screen.
static void go_section(app_t *app, sec_t s) {
    const bool here = section_now(app) == s;
    sec_target_t t = here ? sections_home(s) : (sec_target_t)app->sec_screen[s];
    if (!is_page(t) && sections_of(t) != (int)s) t = sections_home(s);
    if (is_page(t) && !here) go(app, under(s), s);                // (the section's screen under the page)
    go(app, t, s);
    if (here && s == SEC_SYNTH) map_top(app);
}

// What a key does (ADR-074): its target, or, when the screen on show is a page of the key's tab, the tab's next page. The Shift and Mod
// layers keep to their own page unless it is the one on show.
static sec_target_t turn(const app_t *app, sec_target_t t, int layer) {
    sec_target_t f[3];
    const int n = family(t, f);
    if (n < 2) return t;
    const sec_target_t now = screen_now(app);
    int at = -1;
    for (int i = 0; i < n; i++) if (f[i] == now) at = i;
    if (at < 0 || (t == TGT_GRID && app->ui.pad_edit)) return t;  // (out of a pad's editor first)
    return layer == SEC_PLAIN || now == t ? f[(at + 1) % n] : t;
}

static int layer_now(const app_t *app) { return app->in.shift && app->in.mod ? -1 : app->in.shift ? SEC_SHIFT : app->in.mod ? SEC_MOD : SEC_PLAIN; }

// The F KEYS tab (off the header): a key picks its own row. Returns false elsewhere.
static bool editor_pick(app_t *app, int slot) {
    synth_ui_t *ui = &app->ui;
    if (ui->qp_open || ui->br_open || !synth_ui_on_fkeys_tab(ui, &app->rack) || ui->row == 0) return false;
    const int layer = layer_now(app);
    if (layer >= 0) { ui->row = 2 + layer * SEC_SLOTS + slot; ui->latched = false; app->dirty = true; }   // (row 1: "Keys of")
    return true;
}

/* ---------------- "To a key" (the map's entries): the screen under the menu onto the next key ---------------- */

void app_sections_menu_open(app_t *app) {
    app->assign_to = 0;
    app->menu_screen = (uint8_t)(app->sections ? screen_now(app) : TGT_NONE);
    app->menu_sec = (uint8_t)section_now(app);
    qpage_ui_close(&app->ui);
}

void app_sections_assign_start(app_t *app, bool global) {
    app->assign_to = global ? 2 : 1;
    app->assign_until = audio_millis() + ASSIGN_MS;
    if (is_page((sec_target_t)app->menu_screen)) go(app, (sec_target_t)app->menu_screen, (sec_t)app->menu_sec);  // (the page the menu closed)
    popup_info(&app->popup, "TO A KEY", "Now press the key", 0, audio_millis(), ASSIGN_MS);
    app->dirty = true;
}

static bool assign_waiting(app_t *app) {
    if (app->assign_to && (int32_t)(audio_millis() - app->assign_until) >= 0) app->assign_to = 0;
    return app->assign_to != 0;
}

bool app_sections_assign_cancel(app_t *app) {
    if (!assign_waiting(app)) return false;
    app->assign_to = 0;
    notice(app, "TO A KEY", "Cancelled");
    app->dirty = true;
    return true;
}

// The key pressed while it waits (with its layer): it takes the screen. False: not waiting.
static bool assign_key(app_t *app, int slot) {
    if (!assign_waiting(app)) return false;
    const int layer = layer_now(app);
    if (layer < 0) return true;                                   // (Shift + Mod: free; it still waits)
    const int i = layer * SEC_SLOTS + slot;
    const sec_t s = (sec_t)app->menu_sec;
    const bool global = app->assign_to == 2;
    app->assign_to = 0;
    static const char *const lay[SEC_LAYERS] = {"", "Sh ", "Mod "}, *const key[SEC_SLOTS] = {"F1", "F2", "F3", "F4", "Enc A"};
    char t[40];
    (global ? app->secmap.global : app->secmap.sec[s])[i] = app->menu_screen;
    if (global && app->secmap.sec[section_now(app)][i] != TGT_INHERIT) snprintf(t, sizeof t, "%s has its own", sections_name(section_now(app)));
    else snprintf(t, sizeof t, "%s%s: %s", lay[layer], key[slot], sections_target_name((sec_target_t)app->menu_screen));
    persist_touch(&app->keep, KEEP_SECTIONS, audio_millis());
    app_sections_note(app);
    notice(app, global ? "GLOBAL KEY" : sections_name(s), t);
    app->dirty = true;
    return true;
}

// F1..F4's LEDs, for what they do with the modifiers held: -1 nothing on the key, 1 it is what is on show, 0 else.
int app_sections_led(const app_t *app, int key) {
    const int layer = layer_now(app);
    if (layer < 0) return -1;
    const sec_t s = section_now(app);
    const sec_target_t t = sections_resolve(&app->secmap, s, key, layer);
    if (t == TGT_NONE) return -1;
    if (t >= TGT_GO_SYNTH && t <= TGT_GO_PADS2) return s == (sec_t)(t - TGT_GO_SYNTH);
    if (t >= TGT_KEYS1 && t <= TGT_KEYS4) return keymap_shows(t - TGT_KEYS1);
    if (t == TGT_LAYOUT_NEXT || t == TGT_LAYOUT_PREV) return app_sections_layout(app) != LAY_PLAY;
    int n;
    return layer == SEC_PLAIN ? page_of(t, screen_now(app), &n) >= 0 : screen_now(app) == t;
}

// F1..F4's colour as the header's tabs show it (ADR-074): the section's, bright for what is on show and dim for the rest; with Shift each key
// in the colour of the section it goes to. Dark: nothing on the key. The Section role (LEDS tab) sets the two brightnesses; the hue is the section's.
led_color_t app_sections_led_rgb(const app_t *app, int key) {
    const int on = app_sections_led(app, key);
    if (on < 0) return (led_color_t){0, 0, 0};
    sec_t s = section_now(app);
    if (layer_now(app) == SEC_SHIFT) {
        const sec_target_t t = sections_resolve(&app->secmap, s, key, SEC_SHIFT);
        if (t >= TGT_GO_SYNTH && t <= TGT_GO_PADS2) s = (sec_t)(t - TGT_GO_SYNTH);
    }
    static const uint8_t hue[SEC_COUNT] = {LP_GREEN, LP_AMBER, LP_SKY, LP_RED};     // (as the screens' SYNTH, SYNTH 2, PADS, PADS 2)
    const led_role_def_t *d = led_role(LR_SECTION);
    return led_shade_rgb((led_shade_t){hue[s], on ? d->active.pct : d->idle.pct});
}

// F1..F4 (key 0..3) and encoder A's click (SEC_PUSH): what the map has there. False: nothing.
static bool run_slot(app_t *app, int key) {
    const int layer = layer_now(app);
    if (layer < 0) return false;                                  // (Shift + Mod: free)
    const sec_t s = section_now(app);
    const sec_target_t t = sections_resolve(&app->secmap, s, key, layer);
    if (t == TGT_NONE) return false;
    if (t >= TGT_GO_SYNTH && t <= TGT_GO_PADS2) go_section(app, (sec_t)(t - TGT_GO_SYNTH));
    else go(app, turn(app, t, layer), s);
    app_sections_note(app);
    return true;
}

void app_sections_key(app_t *app, int key) {
    if (!assign_key(app, key) && !editor_pick(app, key) && !run_slot(app, key) && layer_now(app) >= 0) notice(app, "KEYS", "Nothing on this key");
    app->dirty = true;
}

// False: nothing on it in the map, the click keeps its old job.
bool app_sections_push(app_t *app) { return !popup_modal(&app->popup) && (assign_key(app, SEC_PUSH) || editor_pick(app, SEC_PUSH) || run_slot(app, SEC_PUSH)); }

// A key of the 16 while they are the synth's steps: its note out, or in; with Shift only the cursor goes there. The page of 16 is the
// cursor's. (The Pads' steps go by their pad keys: app_pads.c.) False: not such a key, it does what it always does.
bool app_sections_step_key(app_t *app, control_id_t ctl) {
    if (in_pads(app) || !app_sections_steps(app) || app->in.mod || popup_modal(&app->popup) || app->ui.br_open) return false;
    if (synth_ui_on_keys_tab(&app->ui, &app->rack) || synth_ui_on_mods_tab(&app->ui, &app->rack)) return false;
    int k = -1;
    for (int r = 1; r < KEY_ROWS; r++)
        for (int c = 0; c < 4; c++)
            if (ctl == CTL_KEY(r, c)) k = (r - 1) * 4 + c;
    if (k < 0) return false;
    seq_t *q = &app->seq;
    const int cursor = app->ui.cursor < q->steps ? app->ui.cursor : q->steps - 1;
    const int step = cursor / SEQ_PAGE * SEQ_PAGE + k;
    if (step >= q->steps) return true;                            // past the pattern's end
    app->ui.cursor = step;
    app->ui.seq_touch++;
    if (!app->in.shift) {
        if (seq_step_is_rest(&q->step[step])) seq_note_toggle(q, step, 0);
        else { seq_undo_keep(q); seq_step_empty(q, step); }
    }
    app->dirty = true;
    return true;
}

void app_sections_close_page(app_t *app) {
    const sec_t s = section_now(app);
    go(app, under(s), s);
    app_sections_note(app);
}

// Mod + Back: the settings of the screen on show (its cog), or back out of them.
void app_sections_settings(app_t *app) {
    synth_ui_t *ui = &app->ui;
    if (ui->br_open || ui->smp_ed) return;
    if (ui->qp_open) { notice(app, "SETTINGS", "None here"); app->dirty = true; return; }
    if (in_pads(app) && !ui->in_rack) {
        if (ui->pad_steps && ui->pseq_setup) app_ui_event(app, UI_BACK);
        else if (pads_ui_has_cog(ui)) { ui->cog_sel = true; app_ui_event(app, UI_LATCH); }
        else notice(app, "SETTINGS", "None here");
    } else if (synth_ui_settings(ui, &app->params, &app->seq, &app->rack)) {
        app_catch_stale = true;
    } else {
        notice(app, "SETTINGS", "None here");
    }
    app->dirty = true;
}

// Every step and before a frame: the screen on show is where its section's Shift + F goes back to; the header's tabs and badge.
void app_sections_note(app_t *app) {
    static const char *const badge[SEC_COUNT] = {"SYN", "SY2", "PAD", "PA2"};
    synth_ui_t *ui = &app->ui;
    const sec_t s = section_now(app);
    const sec_target_t t = screen_now(app);
    if (t != TGT_NONE && (is_page(t) || sections_of(t) == (int)s)) app->sec_screen[s] = (uint8_t)t;
    ui->hdr_sec = !ui->br_open && !ui->qp_open && ui->in_rack && s != SEC_SYNTH2 && synth_ui_view(ui, &app->rack) == VIEW_SETUP ? "SET" : badge[s];   // (GLOBAL, a setup tab, is a page of SYNTH 2's MACROS)
    ui->hdr_colour = (uint8_t)s;
    ui->secmap = &app->secmap;
    ui_tabs_fkeys(true);
    if (ui->fk_edited) {                                          // the F KEYS tab changed the map: saved, and a layout gone off is left
        ui->fk_edited = false;
        persist_touch(&app->keep, KEEP_SECTIONS, audio_millis());
        app->dirty = true;
    }
    for (int k = 0; k < SEC_COUNT; k++)
        if (!(app->secmap.layouts[k] >> app->layout[k] & 1)) app->layout[k] = (uint8_t)sections_layout_step(&app->secmap, (sec_t)k, app->layout[k], 1);
    ui->hdr_keys = app->layout[s];
    if (ui->qp_open > QPAGES) app->punch_page = (uint8_t)(ui->qp_open - QPAGES - 1);   // (the punch layout's knobs: that page)
    ui->hdr_tab_on = -1;
    ui->hdr_pages = ui->hdr_page = 0;
    ui->hdr_shift = layer_now(app) == SEC_SHIFT;                  // Shift held: the tabs are the sections (Shift + F), each in its own colour
    if (ui->hdr_shift) {
        for (int k = 0; k < SEC_FKEYS; k++) {
            const sec_target_t key = sections_resolve(&app->secmap, s, k, SEC_SHIFT);
            const bool go = key >= TGT_GO_SYNTH && key <= TGT_GO_PADS2;
            ui->hdr_tab[k] = sections_tab(key);
            ui->hdr_tab_sec[k] = go ? (uint8_t)(key - TGT_GO_SYNTH) : 255;
            if (go && key - TGT_GO_SYNTH == (int)s) ui->hdr_tab_on = (int8_t)k;
        }
        return;
    }
    for (int k = 0; k < SEC_FKEYS; k++) {
        const sec_target_t key = sections_resolve(&app->secmap, s, k, SEC_PLAIN);
        ui->hdr_tab[k] = sections_tab(key);
        int pages = 1;
        const int at = t != TGT_NONE && ui->hdr_tab_on < 0 ? page_of(key, t, &pages) : -1;
        if (at < 0) continue;
        ui->hdr_tab_on = (int8_t)k;
        ui->hdr_tab[k] = sections_tab(t);                         // (the page on show names itself: PRE under SOUND)
        ui->hdr_pages = (uint8_t)(pages > 1 ? pages : 0);
        ui->hdr_page = (uint8_t)at;
        if (key == TGT_STEPS && t == TGT_STEPS) {
            int page = 0;
            const int n = pads_ui_steps_pages(ui, &page);
            ui->hdr_pages = (uint8_t)(n > 1 ? n : 0);
            ui->hdr_page = (uint8_t)page;
        }
    }
}
