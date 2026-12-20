// The F KEYS tab of the menu (SETUP; ADR-066; only with the sections, core/sections.h): what F1..F4 and encoder A's click do, alone, with
// Shift and with Mod, in the global map and in each section's (where "=" means the global entry), and the layouts a section's 16 keys can
// take. While the tab is on screen an F key picks its row instead of opening a screen (app/app_sections.c).
// A declarative screen (see ui_screen.h).
#include "core/ui_screen.h"
#include "core/ui_widgets.h"
#include "core/sections.h"
#include <stdio.h>

#define N_SLOTS (SEC_LAYERS * SEC_SLOTS)
enum { E_SCOPE, E_SLOT, E_PLAY = E_SLOT + N_SLOTS, E_STEPS, E_CHROMA, E_PUNCH, E_RESET, E_COUNT };

static uint8_t *map_of(const ui_ctx_t *c) { return c->ui->fk_scope ? c->ui->secmap->sec[c->ui->fk_scope - 1] : c->ui->secmap->global; }

static void scope_value(const ui_ctx_t *c, char *out, int n) {
    snprintf(out, (size_t)n, "%s", c->ui->fk_scope ? sections_name((sec_t)(c->ui->fk_scope - 1)) : "ALL");
}
static bool scope_adjust(const ui_ctx_t *c, int dir) {
    c->ui->fk_scope = (uint8_t)((c->ui->fk_scope + (dir < 0 ? SEC_COUNT : 1)) % (SEC_COUNT + 1));
    return false;
}

// arg: layer * SEC_SLOTS + slot (sections.h's own order).
static void slot_value(const ui_ctx_t *c, char *out, int n) {
    if (!c->ui->secmap) { snprintf(out, (size_t)n, "-"); return; }
    const uint8_t t = map_of(c)[c->arg];
    if (t == TGT_INHERIT) snprintf(out, (size_t)n, "=%s", sections_target_name((sec_target_t)c->ui->secmap->global[c->arg]));
    else snprintf(out, (size_t)n, "%s", sections_target_name((sec_target_t)t));
}
static bool slot_adjust(const ui_ctx_t *c, int dir) {
    if (!c->ui->secmap) return false;
    uint8_t *m = map_of(c);
    const int first = c->ui->fk_scope ? TGT_INHERIT : TGT_NONE, n = TGT_COUNT - first;     // the global map inherits nothing
    m[c->arg] = (uint8_t)(first + ((m[c->arg] - first + dir) % n + n) % n);
    c->ui->fk_edited = true;
    return false;
}

static bool in_section(const ui_ctx_t *c) { return c->ui->secmap && c->ui->fk_scope; }
static bool in_pads_scope(const ui_ctx_t *c) { return in_section(c) && sections_pads((sec_t)(c->ui->fk_scope - 1)); }
static const char *layout_label(const ui_ctx_t *c) {
    static char t[16];
    snprintf(t, sizeof t, "Keys %s", sections_layout_name((sec_t)(c->ui->fk_scope ? c->ui->fk_scope - 1 : 0), c->arg));
    return t;
}
static void layout_value(const ui_ctx_t *c, char *out, int n) {
    snprintf(out, (size_t)n, "%s", in_section(c) && c->ui->secmap->layouts[c->ui->fk_scope - 1] >> c->arg & 1 ? "on" : "off");
}
static bool layout_adjust(const ui_ctx_t *c, int dir) {
    (void)dir;
    if (in_section(c) && sections_layout_toggle(c->ui->secmap, (sec_t)(c->ui->fk_scope - 1), c->arg)) c->ui->fk_edited = true;
    return false;
}

static void reset_activate(const ui_ctx_t *c) {     // the scope on show: back to the factory map
    if (!c->ui->secmap) return;
    sec_map_t f;
    sections_default(&f);
    const int s = c->ui->fk_scope - 1;
    for (int i = 0; i < SEC_KEYS; i++) map_of(c)[i] = s < 0 ? f.global[i] : f.sec[s][i];
    if (s >= 0) c->ui->secmap->layouts[s] = f.layouts[s];
    c->ui->fk_edited = true;
}

#define SLOT(layer, slot, label) [E_SLOT + (layer) * SEC_SLOTS + (slot)] = \
    {label, EL_VALUE, (uint8_t)(E_SLOT + (layer) * SEC_SLOTS + (slot)), 0, 1, slot_value, slot_adjust, NULL, NULL, NULL, NULL, (layer) * SEC_SLOTS + (slot), EF_SCROLL}
#define LAYER(layer, p) SLOT(layer, 0, p "F1"), SLOT(layer, 1, p "F2"), SLOT(layer, 2, p "F3"), SLOT(layer, 3, p "F4"), SLOT(layer, 4, p "EncA")

static const el_def_t elements[E_COUNT] = {
    [E_SCOPE] = {"Keys of", EL_VALUE, E_SCOPE, 0, 1, scope_value, scope_adjust, NULL, NULL, NULL, NULL, 0, EF_SCROLL},
    LAYER(SEC_PLAIN, ""), LAYER(SEC_SHIFT, "Sh "), LAYER(SEC_MOD, "Md "),
    [E_PLAY]  = {"", EL_VALUE, E_PLAY, 0, 1, layout_value, layout_adjust, NULL, NULL, in_section, layout_label, LAY_PLAY, EF_SCROLL | EF_HIDE_WHEN_DISABLED},
    [E_STEPS] = {"", EL_VALUE, E_STEPS, 0, 1, layout_value, layout_adjust, NULL, NULL, in_section, layout_label, LAY_STEPS, EF_SCROLL | EF_HIDE_WHEN_DISABLED},
    [E_CHROMA] = {"", EL_VALUE, E_CHROMA, 0, 1, layout_value, layout_adjust, NULL, NULL, in_pads_scope, layout_label, LAY_CHROMA, EF_SCROLL | EF_HIDE_WHEN_DISABLED},
    [E_PUNCH] = {"", EL_VALUE, E_PUNCH, 0, 1, layout_value, layout_adjust, NULL, NULL, in_pads_scope, layout_label, LAY_PUNCH, EF_SCROLL | EF_HIDE_WHEN_DISABLED},
    [E_RESET] = {"Reset", EL_BUTTON, E_RESET, 0, 1, NULL, NULL, reset_activate, NULL, NULL, NULL, 0, EF_SCROLL},
};

static void layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    const int rh = gui_row_h(g, st);
    gui_rect_t row = gui_rect(area.x, area.y + st->list_top, area.w, rh);
    for (int i = 0; i < E_COUNT; i++) {
        rect[i] = row;
        if ((i == E_PLAY || i == E_STEPS) && !in_section(c)) continue;     // (hidden: the next row takes its place)
        if ((i == E_CHROMA || i == E_PUNCH) && !in_pads_scope(c)) continue;
        row = gui_below(row, st->gap, rh);
    }
}

const screen_def_t scr_fkeys_screen = {elements, E_COUNT, true, false, layout};
