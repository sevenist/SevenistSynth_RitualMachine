// The map (Shift + Menu; apps/ritual_machine/docs/DESIGN.md ADR-044, ADR-071): a pie (the sections and screens, a direction each, the rest
// under More; SETUP, a pie of the machine's settings; an entry keeps its direction) or, with SETUP > Machine > Menus on List, a list: MODES,
// then each view's screens under its heading, and SETUP >, a submenu. The entries follow the section: in Pads the synth's own are left out
// (Sound, Presets, Seq setup, Patterns), Sequencer is Steps and Rack Pad FX, the pads' Grid is offered (in the pie where Sound stands);
// the synth's tabs picked in Pads go to the synth.
// And the page list (Menu held MENU_LONG_MS, the synth only: in Pads a long press is a short one, user 2026-10-29): the pages of the view on
// show; a short Menu press acts at its release, as it did at the press.
#include "app/app_internal.h"
#include "hal/hal_storage.h"
#include <stdio.h>

#define MENU_LONG_MS 500

typedef enum {
    LE_NONE,
    LE_HEAD_MODES, LE_HEAD_EDIT, LE_HEAD_SEQ, LE_HEAD_RACK, LE_HEAD_PERFORM, LE_HEAD_PRESETS, LE_HEAD_ASSIGN, LE_HEAD_SETUP,   // headings (a list's)
    LE_SYNTH, LE_PADS, LE_EDIT, LE_SEQ, LE_SEQ_SETUP, LE_PATTERNS, LE_RACK, LE_SOUND, LE_MACROS, LE_JOY, LE_PRESETS, LE_TO_SECTION,
    LE_TO_GLOBAL, LE_SETUP, LE_MORE, LE_BACK,
    LE_KEYBOARD, LE_KEYS, LE_MODS, LE_GMACROS, LE_LEDS, LE_CURVES, LE_MACHINE, LE_STORAGE, LE_FKEYS,   // the SETUP pie
    LE_COUNT
} list_entry_t;

static bool is_heading(list_entry_t e) { return e > LE_NONE && e <= LE_HEAD_SETUP; }

static const char *entry_name(const app_t *app, list_entry_t e) {
    static const char *const n[LE_COUNT] = {
        [LE_NONE] = "", [LE_HEAD_MODES] = "MODES", [LE_HEAD_EDIT] = "EDIT", [LE_HEAD_SEQ] = "SEQ", [LE_HEAD_RACK] = "RACK",
        [LE_HEAD_PERFORM] = "PERFORM", [LE_HEAD_PRESETS] = "PRESETS", [LE_HEAD_ASSIGN] = "THIS SCREEN", [LE_HEAD_SETUP] = "SETUP",
        [LE_SYNTH] = "Synth", [LE_PADS] = "Pads", [LE_EDIT] = "Grid", [LE_SEQ] = "Sequencer", [LE_SEQ_SETUP] = "Seq setup",
        [LE_PATTERNS] = "Patterns", [LE_RACK] = "Rack", [LE_SOUND] = "Sound", [LE_MACROS] = "Macros", [LE_JOY] = "Joy", [LE_PRESETS] = "Presets",
        [LE_SETUP] = "Setup", [LE_MORE] = "More", [LE_BACK] = "Back", [LE_TO_GLOBAL] = "To global",
        [LE_KEYBOARD] = "Keyboard", [LE_KEYS] = "Keys", [LE_GMACROS] = "G.macros", [LE_LEDS] = "LEDs", [LE_MODS] = "Modifiers",
        [LE_CURVES] = "Curves", [LE_MACHINE] = "Machine", [LE_STORAGE] = "Storage", [LE_FKEYS] = "F keys",
    };
    const bool pie = !app->rack.cfg.menu_list;                  // (a pie's room is short, a list's lines say more)
    if (e == LE_TO_SECTION) {                                   // (the section the screen is in)
        static const char *const to[2][SEC_COUNT] = {{"To a SYNTH key", "To a SYNTH 2 key", "To a PADS key", "To a PADS 2 key"}, {"To SYNTH", "To SYNTH 2", "To PADS", "To PADS 2"}};
        return to[pie][app->menu_sec % SEC_COUNT];
    }
    if (!pie && e == LE_SETUP) return "Setup >";
    if (!pie && e == LE_GMACROS) return "Global macros";
    if (!pie && e == LE_TO_GLOBAL) return "To a global key";
    if (in_pads(app) && e == LE_RACK) return "Pad FX";
    if (in_pads(app) && e == LE_SEQ) return "Steps";
    return n[e];
}

static bool list_label(void *ctx, int i, char *out, int n) {
    const app_t *app = ctx;
    const list_entry_t e = i >= 0 && i < app->list_n ? (list_entry_t)app->list_ent[i] : LE_NONE;
    snprintf(out, (size_t)n, "%s", entry_name(app, e));
    return is_heading(e);
}

// The entry of the screen on show.
static list_entry_t entry_on_show(const app_t *app) {
    if (in_pads(app) && !app->ui.in_rack) return app->ui.pad_fx ? LE_RACK : app->ui.pad_steps ? LE_SEQ : LE_EDIT;
    switch (synth_ui_where(&app->ui, &app->rack)) {
        case SYNTH_GO_RACK:      return LE_RACK;
        case SYNTH_GO_PRESETS:   return LE_PRESETS;
        case SYNTH_GO_SOUND:     return LE_SOUND;
        case SYNTH_GO_SEQ:       return LE_SEQ;
        case SYNTH_GO_SEQ_SETUP: return LE_SEQ_SETUP;
        case SYNTH_GO_PATTERNS:  return LE_PATTERNS;
        case SYNTH_GO_MACROS:    return LE_MACROS;
        case SYNTH_GO_JOY:       return LE_JOY;
        case SYNTH_GO_KEYBOARD:  return LE_KEYBOARD;
        case SYNTH_GO_GMACROS:   return LE_GMACROS;
        case SYNTH_GO_KEYS:      return LE_KEYS;
        case SYNTH_GO_LEDS:      return LE_LEDS;
        case SYNTH_GO_MODS:      return LE_MODS;
        case SYNTH_GO_CURVES:    return LE_CURVES;
        case SYNTH_GO_MACHINE:   return LE_MACHINE;
        case SYNTH_GO_FKEYS:     return LE_FKEYS;
        default:                 return LE_RACK;          // (SYNTH_GO_MAIN: home, the map)
    }
}

static void open_list(app_t *app, bool setup, bool more, list_entry_t want);

// A synth screen: the PERFORM and SETUP tabs open over the pads in Pads (ADR-046 phase 3); the others go to the synth section first.
static void go_synth(app_t *app, synth_go_t where) {
    const bool over = where == SYNTH_GO_MACROS || where == SYNTH_GO_JOY || where == SYNTH_GO_KEYS || where == SYNTH_GO_LEDS ||
                      where == SYNTH_GO_KEYBOARD || where == SYNTH_GO_GMACROS || where == SYNTH_GO_MODS || where == SYNTH_GO_CURVES || where == SYNTH_GO_MACHINE || where == SYNTH_GO_FKEYS;
    if (in_pads(app) && over) { app_pads_tab(app, where); return; }
    if (in_pads(app)) app_set_section(app, false);
    synth_ui_go(&app->ui, &app->rack, where);
}

// Storage: the USB card reader (hal_storage.h), once asked; everything saved first, since the machine restarts.
static void on_storage(void *ctx, bool yes) {
    app_t *app = ctx;
    app->dirty = true;
    if (!yes) return;
    app_save_now(app);
    if (!storage_card_reader()) popup_info(&app->popup, "STORAGE", "No card reader on this platform", 0, audio_millis(), POPUP_INFO_MS);
}

void app_storage_ask(app_t *app) {
    popup_ask(&app->popup, "STORAGE", "Restart as a USB card reader? Back: the joystick held 2 s", false, on_storage, app);
    app->dirty = true;
}

// The pads' grid: the editor, the steps, the FX chains and a tab over the pads closed.
static void pads_grid(app_t *app) {
    app_set_section(app, true);
    app->pads_edit_keep = false;
    app->ui.pad_edit = false;
    app_pads_view_go(app, VIEW_EDIT);
}

static void run_entry(app_t *app, list_entry_t e) {
    switch (e) {
        case LE_SYNTH:    if (in_pads(app)) app_set_section(app, false); break;   // the synth as it was left
        case LE_PADS:     pads_grid(app); break;
        case LE_EDIT:     if (in_pads(app)) pads_grid(app); else go_synth(app, SYNTH_GO_MAIN); break;
        case LE_RACK:      if (in_pads(app)) app_pads_view_go(app, VIEW_RACK); else go_synth(app, SYNTH_GO_RACK); break;
        case LE_SEQ:       if (in_pads(app)) app_pads_view_go(app, VIEW_SEQ); else go_synth(app, SYNTH_GO_SEQ); break;
        case LE_SEQ_SETUP: go_synth(app, SYNTH_GO_SEQ_SETUP); break;
        case LE_PATTERNS:  go_synth(app, SYNTH_GO_PATTERNS); break;
        case LE_PRESETS:   go_synth(app, SYNTH_GO_PRESETS); break;
        case LE_SOUND:     go_synth(app, SYNTH_GO_SOUND); break;
        case LE_MACROS:    go_synth(app, SYNTH_GO_MACROS); break;
        case LE_JOY:       go_synth(app, SYNTH_GO_JOY); break;
        case LE_KEYBOARD:  go_synth(app, SYNTH_GO_KEYBOARD); break;
        case LE_KEYS:      go_synth(app, SYNTH_GO_KEYS); break;
        case LE_GMACROS:   go_synth(app, SYNTH_GO_GMACROS); break;
        case LE_LEDS:      go_synth(app, SYNTH_GO_LEDS); break;
        case LE_MODS:      go_synth(app, SYNTH_GO_MODS); break;
        case LE_CURVES:    go_synth(app, SYNTH_GO_CURVES); break;
        case LE_MACHINE:   go_synth(app, SYNTH_GO_MACHINE); break;
        case LE_FKEYS:     go_synth(app, SYNTH_GO_FKEYS); break;
        case LE_STORAGE:   app_storage_ask(app); break;
        case LE_TO_SECTION: app_sections_assign_start(app, false); return;
        case LE_TO_GLOBAL:  app_sections_assign_start(app, true); return;
        case LE_SETUP:     open_list(app, true, false, entry_on_show(app)); return;
        case LE_MORE:      open_list(app, app->list_setup, true, entry_on_show(app)); return;
        case LE_BACK:      open_list(app, app->list_setup, false, LE_MORE); return;
        default: return;
    }
    app->dirty = true;
    app_catch_stale = true;
}

static void on_pick(void *ctx, int i) {
    app_t *app = ctx;
    if (i < 0) {                                                // Back: a level out (the second page, the SETUP pie), then closed
        if (app->list_more) open_list(app, app->list_setup, false, LE_MORE);
        else if (app->list_setup) open_list(app, false, false, LE_SETUP);
        app->dirty = true;
        return;
    }
    if (i < app->list_n && app->list_ent[i] != LE_NONE) run_entry(app, (list_entry_t)app->list_ent[i]);
}

// The map or its SETUP submenu as a list, on the entry `want`; a setting wanted in the map is its Setup > entry. A heading whose entries are
// all left out in this section is left out too.
static void open_as_list(app_t *app, bool setup, list_entry_t want) {
    static const uint8_t main_list[] = {LE_HEAD_MODES, LE_SYNTH, LE_PADS, LE_HEAD_EDIT, LE_EDIT, LE_HEAD_SEQ, LE_SEQ, LE_SEQ_SETUP, LE_PATTERNS,
                                        LE_HEAD_RACK, LE_RACK, LE_SOUND, LE_HEAD_PERFORM, LE_MACROS, LE_JOY, LE_HEAD_PRESETS, LE_PRESETS,
                                        LE_HEAD_ASSIGN, LE_TO_SECTION, LE_TO_GLOBAL, LE_HEAD_SETUP, LE_SETUP};
    static const uint8_t setup_list[] = {LE_KEYBOARD, LE_KEYS, LE_MODS, LE_GMACROS, LE_LEDS, LE_CURVES, LE_MACHINE, LE_STORAGE, LE_FKEYS};
    _Static_assert(sizeof main_list <= sizeof app->list_ent, "app->list_ent holds the map");
    const uint8_t *src = setup ? setup_list : main_list;
    const int n = setup ? (int)sizeof setup_list : (int)sizeof main_list;
    app->list_n = 0;
    for (int k = 0; k < n; k++) {
        const list_entry_t e = (list_entry_t)src[k];
        if (e == LE_FKEYS && !app->sections) continue;
        if ((e == LE_TO_SECTION || e == LE_TO_GLOBAL) && app->menu_screen == TGT_NONE) continue;   // (no screen to give a key)
        if (in_pads(app) && (e == LE_SEQ_SETUP || e == LE_PATTERNS || e == LE_SOUND || e == LE_PRESETS)) continue;   // the synth's own
        if (!in_pads(app) && (e == LE_HEAD_EDIT || e == LE_EDIT)) continue;   // (the synth's EDIT view went: its sound is on the map, Rack)
        if (app->list_n && is_heading(e) && is_heading((list_entry_t)app->list_ent[app->list_n - 1])) app->list_n--;   // (an empty heading)
        app->list_ent[app->list_n++] = (uint8_t)e;
    }
    if (app->list_n && is_heading((list_entry_t)app->list_ent[app->list_n - 1])) app->list_n--;
    if (!setup && want >= LE_KEYBOARD) want = LE_SETUP;             // (the submenu's entries)
    int focus = 0;
    for (int k = 0; k < app->list_n; k++) if (app->list_ent[k] == want) focus = k;
    popup_choose_labels(&app->popup, setup ? "SETUP" : "MAP", app->list_n, focus, list_label, on_pick, app);
    app->dirty = true;
}

// A pie: the map or the SETUP pie, its first page or the one behind More, the entry `want` highlighted (on the other page: More).
static void open_list(app_t *app, bool setup, bool more, list_entry_t want) {
    //                                       up           up-right      right         down-right    down         down-left   left           up-left
    static const uint8_t page[4][PIE_SLOTS] = {
        {LE_RACK,     LE_SEQ,      LE_PADS,      LE_PRESETS,   LE_SETUP,    LE_MORE,    LE_SYNTH,      LE_SOUND},       // the map
        {LE_PATTERNS, LE_MACROS,   LE_JOY,       LE_TO_GLOBAL, LE_NONE,     LE_BACK,    LE_TO_SECTION, LE_SEQ_SETUP},   // ... More
        {LE_MACHINE,  LE_KEYBOARD, LE_KEYS,      LE_MODS,      LE_FKEYS,    LE_MORE,    LE_LEDS,       LE_GMACROS},     // SETUP
        {LE_CURVES,   LE_NONE,     LE_STORAGE,   LE_NONE,      LE_NONE,     LE_BACK,    LE_NONE,       LE_NONE},        // ... More
    };
    if (app->ui.br_open) app_browse_close(app, false);          // (the sample browser goes first, nothing chosen)
    app->list_setup = setup;
    app->list_more = more;
    if (app->rack.cfg.menu_list) { app->list_more = false; open_as_list(app, setup, want); return; }
    app->list_n = PIE_SLOTS;
    int focus = -1;
    for (int k = 0; k < PIE_SLOTS; k++) {
        list_entry_t e = (list_entry_t)page[(setup ? 2 : 0) + (more ? 1 : 0)][k];
        if (e == LE_FKEYS && !app->sections) e = LE_NONE;
        if ((e == LE_TO_SECTION || e == LE_TO_GLOBAL) && app->menu_screen == TGT_NONE) e = LE_NONE;   // (no screen to give a key)
        if (in_pads(app) && e == LE_SOUND) e = LE_EDIT;                                               // (the grid)
        if (in_pads(app) && (e == LE_SEQ_SETUP || e == LE_PATTERNS || e == LE_PRESETS)) e = LE_NONE;   // the synth's own
        app->list_ent[k] = (uint8_t)e;
        if (e == want && e != LE_NONE) focus = k;
    }
    if (focus < 0 && !more && want != LE_NONE && want != LE_SETUP && (want >= LE_KEYBOARD) == setup) focus = 5;   // (it is behind More)
    if (!setup && !more && want >= LE_KEYBOARD) focus = 4;                             // (a setting on show: Setup)
    popup_pie(&app->popup, setup ? more ? "SETUP: MORE" : "SETUP" : more ? "MAP: MORE" : "MAP", list_label, focus < 0 ? 0 : focus, on_pick, app);
    app->dirty = true;
}

void app_list_open(app_t *app, bool setup) {
    const list_entry_t on = entry_on_show(app);
    app_sections_menu_open(app);
    open_list(app, setup, false, on);
}

/* ---------------- the page list: Menu held ---------------- */

static bool page_label(void *ctx, int i, char *out, int n) {
    const app_t *app = ctx;
    synth_ui_view_page_title(&app->ui, &app->rack, (view_t)app->list_view, i, out, n);
    return false;
}

static void on_page(void *ctx, int i) {
    app_t *app = ctx;
    if (i < 0) { app->dirty = true; return; }
    synth_ui_view_page_go(&app->ui, &app->rack, (view_t)app->list_view, i);
    app->dirty = true;
    app_catch_stale = true;
}

static void page_list_open(app_t *app) {
    if (app->ui.br_open) app_browse_close(app, false);
    const view_t v = synth_ui_view(&app->ui, &app->rack);
    int first;
    const int n = synth_ui_view_pages(&app->ui, &app->rack, v, &first);
    char title[16];
    snprintf(title, sizeof title, "%s", synth_ui_view_name(v));
    for (char *p = title; *p; p++) if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 'a' + 'A');
    app->list_view = (uint8_t)v;
    popup_choose_labels(&app->popup, title, n, (app->ui.in_rack ? app->ui.menu_tab : app->ui.page) - first, page_label, on_page, app);
    app->dirty = true;
}

void app_menu_down(app_t *app, control_id_t ctl, uint32_t now) {
    gst_down(&app->in.menu, ctl, now);
}

void app_menu_poll(app_t *app, uint32_t now) {
    if (in_pads(app) || !gst_held(&app->in.menu, now, MENU_LONG_MS)) return;    // (Pads: never a long press)
    if (!popup_modal(&app->popup)) page_list_open(app);
}

void app_menu_up(app_t *app, control_id_t ctl) {
    if (gst_up(&app->in.menu, ctl) != GST_SHORT || popup_modal(&app->popup)) return;
    if (in_pads(app)) app_pads_menu(app);                       // Pads: EDIT <-> the last other view (PAD FX at first)
    else app_ui_event(app, UI_MENU);
}
