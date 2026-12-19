// The sections on HWV2 (core/sections.h): F1..F4 open the current section's screens, B1 / B2 / B3 are Mod / Shift / Back, Shift + Back is
// the menu, Mod + Back the settings of the screen on show. The section is read from the screen on show, not from a history.
#include "app/app_internal.h"
#include "core/keymap.h"

#define SEC_INFO_MS 1500

static bool is_page(sec_target_t t) { return t >= TGT_SOUND_PAGE1 && t <= TGT_KIT_PAGE3; }

static sec_t section_now(const app_t *app) {
    if (app->ui.qp_open) return (sec_t)app->ui.qp_sec;            // a quick page lies over its section's screen
    if (in_pads(app)) return SEC_PADS;
    const synth_go_t w = synth_ui_where(&app->ui, &app->rack);
    return app->ui.in_rack && (w == SYNTH_GO_MACROS || w == SYNTH_GO_JOY) ? SEC_PERFORM : SEC_SYNTH;
}

// The screen on show as a target; TGT_NONE: none of them (a setup tab, a browser).
static sec_target_t screen_now(const app_t *app) {
    const synth_ui_t *ui = &app->ui;
    if (ui->br_open) return TGT_NONE;
    if (ui->qp_open) return (sec_target_t)(TGT_SOUND_PAGE1 + ui->qp_open - 1);
    if (in_pads(app)) {
        if (ui->in_rack) return TGT_NONE;
        if (ui->pad_fx) return TGT_PAD_FX;
        if (ui->pad_steps) return ui->pseq_setup ? TGT_PAD_PATTERNS : TGT_STEPS;
        return TGT_GRID;
    }
    switch (synth_ui_where(ui, &app->rack)) {
        case SYNTH_GO_RACK:      return TGT_MAP;
        case SYNTH_GO_SOUND:     return TGT_SOUND;
        case SYNTH_GO_SEQ:
        case SYNTH_GO_SEQ_SETUP: return TGT_SEQ;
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

static void go(app_t *app, sec_target_t t) {
    synth_ui_t *ui = &app->ui;
    const bool again = screen_now(app) == t;                      // the key of the screen on show: its top
    if (ui->br_open) app_browse_close(app, false);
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
        if (t <= TGT_SOUND_PAGE3) side(app, false);
        const sec_t s = section_now(app);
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
            if (ui->pad_steps) { ui->pseq_setup = t == TGT_PAD_PATTERNS; ui->pseq_row = 0; ui->pad_smp = false; }
            break;
        case TGT_FILES:
            side(app, true);
            app_pads_view_go(app, VIEW_EDIT);
            app_browse_open(app, BROWSE_PAD);
            break;
        default: notice(app, "KEYS", "Nothing on this key"); break;
    }
    app->dirty = true;
    app_catch_stale = true;
}

// A section: the screen it was left on; its own section again: its first screen.
static void go_section(app_t *app, sec_t s) {
    const bool here = section_now(app) == s;
    sec_target_t t = here ? sections_home(s) : (sec_target_t)app->sec_screen[s];
    if (!is_page(t) && sections_of(t) != (int)s) t = sections_home(s);
    if (is_page(t) && !here) go(app, sections_home(s));           // (the section's screen under the page)
    go(app, t);
    if (here && s == SEC_SYNTH) map_top(app);
}

void app_sections_key(app_t *app, int key) {
    const int layer = app->in.shift && app->in.mod ? -1 : app->in.shift ? SEC_SHIFT : app->in.mod ? SEC_MOD : SEC_PLAIN;
    if (layer < 0) return;                                        // (Shift + Mod + F: free)
    const sec_t s = section_now(app);
    const sec_target_t t = sections_resolve(&app->secmap, s, key, layer);
    if (t >= TGT_GO_SYNTH && t <= TGT_GO_PERFORM) go_section(app, (sec_t)(t - TGT_GO_SYNTH));
    else go(app, t);
    app_sections_note(app);
}

void app_sections_close_page(app_t *app) {
    const sec_t s = section_now(app);
    go(app, sections_home(s));
    app_sections_note(app);
}

// Mod + Back: the settings of the screen on show (its cog), or back out of them.
void app_sections_settings(app_t *app) {
    synth_ui_t *ui = &app->ui;
    if (ui->br_open) return;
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
    static const char *const badge[SEC_COUNT] = {"SYN", "PAD", "PRF"};
    synth_ui_t *ui = &app->ui;
    const sec_t s = section_now(app);
    const sec_target_t t = screen_now(app);
    if (t != TGT_NONE && (is_page(t) || sections_of(t) == (int)s)) app->sec_screen[s] = (uint8_t)t;
    ui->hdr_sec = !ui->br_open && !ui->qp_open && ui->in_rack && synth_ui_view(ui, &app->rack) == VIEW_SETUP ? "SET" : badge[s];
    ui->hdr_colour = (uint8_t)s;
    ui->hdr_tab_on = -1;
    for (int k = 0; k < SEC_FKEYS; k++) {
        const sec_target_t key = sections_resolve(&app->secmap, s, k, SEC_PLAIN);
        ui->hdr_tab[k] = sections_tab(key);
        if (key == t && t != TGT_NONE) ui->hdr_tab_on = (int8_t)k;
    }
}
