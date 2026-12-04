// The KEYS tab of the menu: what every key does, the panel's buttons Play, B1..B3 too (core/keymap.h). Layout picks one of the built-in layouts or User 1..4; Key
// picks a key (pressing a key on the board does the same); Func gives it a function (on a built-in layout: copied into the User layout
// chosen last, a popup says which); Reset goes back to the first layout. On the right: the list of the keys with their functions, the
// selected one highlighted. Saved to the card when the tab is left.
// A declarative screen (see ui_screen.h).
#include "core/ui_screen.h"
#include "core/ui_widgets.h"
#include "core/keymap.h"
#include "core/modifiers.h"
#include "core/controls.h"
#include <stdio.h>

// "F1".."F8" for the function row, "A1".."D8" for the note rows from the top, then "Play", "B1".."B3" (the MODIFIERS tab's names).
static void key_label(int key, char *out, int n) { modifiers_ctl_name(keymap_ctl_of(key), out, n); }

static bool present(int key) { return key < KEYMAP_BTN ? controls_key_present(key / KEY_COLS, key % KEY_COLS) : controls_present(keymap_ctl_of(key)); }

static void layout_value(const ui_ctx_t *c, char *out, int n) { (void)c; snprintf(out, (size_t)n, "%s", keymap_layout_name(keymap_layout())); }
static bool layout_adjust(const ui_ctx_t *c, int dir) {
    (void)c;
    keymap_select((keymap_layout() + dir + KEYMAP_LAYOUTS) % KEYMAP_LAYOUTS);
    return false;
}

static void key_value(const ui_ctx_t *c, char *out, int n) { key_label(c->ui->key_cur, out, n); }
static bool key_adjust(const ui_ctx_t *c, int dir) {
    int k = c->ui->key_cur;
    for (int i = 0; i < KEYMAP_KEYS; i++) {                     // the next key the board has
        k = (k + dir + KEYMAP_KEYS) % KEYMAP_KEYS;
        if (present(k)) break;
    }
    c->ui->key_cur = k;
    return false;
}

static void fn_value(const ui_ctx_t *c, char *out, int n) { keymap_fn_name(keymap_get(c->ui->key_cur), out, n); }
static bool fn_adjust(const ui_ctx_t *c, int dir) {
    const int count = keymap_fn_count();
    const int i = (keymap_fn_index(keymap_get(c->ui->key_cur)) + dir + count) % count;
    keymap_set(c->ui->key_cur, keymap_fn_at(i));
    const int to = keymap_copied();
    if (to >= 0) snprintf(c->ui->rack_msg, sizeof c->ui->rack_msg, "Copied to %s", keymap_layout_name(to));   // (the app shows it)
    return false;
}

static void reset_activate(const ui_ctx_t *c) { (void)c; keymap_reset(); }

static const el_def_t elements[] = {
    {"Layout", EL_VALUE,  0, 0, 1, layout_value, layout_adjust, NULL, NULL, NULL},
    {"Key",    EL_VALUE,  1, 0, 1, key_value,    key_adjust,    NULL, NULL, NULL},
    {"Func",   EL_VALUE,  2, 0, 1, fn_value,     fn_adjust,     NULL, NULL, NULL},
    {"Reset",  EL_BUTTON, 3, 0, 1, NULL,         NULL,          reset_activate, NULL, NULL},
};
#define N_ELEMENTS ((int)(sizeof elements / sizeof elements[0]))

static void layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    (void)c;
    ui_layout_column(g, st, area, N_ELEMENTS, rect);
}

// The key list in the picture box: one line per key the board has, scrolled so the selected key stays in view (a third from the top).
static void draw_extra(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, const gui_rect_t *rect) {
    const gui_rect_t box = ui_picture_box(st);
    uw_box(g, box);                                         // (the picture's frame: dim in colour)
    const int lh = gui_text_h(g) + 1;
    const int lines = (box.h - 2) / lh;
    int keys[KEYMAP_KEYS], n = 0, sel = 0;
    for (int k = 0; k < KEYMAP_KEYS; k++) if (present(k)) { if (k == c->ui->key_cur) sel = n; keys[n++] = k; }
    int first = sel - lines / 3;
    if (first > n - lines) first = n - lines;
    if (first < 0) first = 0;
    for (int i = 0; i < lines && first + i < n; i++) {
        const int k = keys[first + i];
        char name[8], fn[12], line[24];
        key_label(k, name, sizeof name);
        keymap_fn_name(keymap_get(k), fn, sizeof fn);
        snprintf(line, sizeof line, "%-5s%s", name, fn);
        const gui_rect_t r = gui_rect(box.x + 1, box.y + 1 + i * lh, box.w - 2, lh);
        if (k == c->ui->key_cur) { u8g2_DrawBox(g, r.x, r.y, r.w, r.h); u8g2_SetDrawColor(g, 0); }
        u8g2_DrawStr(g, r.x + 2, r.y + lh - 2, line);
        u8g2_SetDrawColor(g, 1);
    }
    // under the rows on the left: whether the layout still has to go to the card
    const int rh = gui_row_h(g, st);
    const gui_rect_t list = gui_rect(area.x, area.y, st->list_w, area.h);
    if (gui_bottom(rect[N_ELEMENTS - 1]) + 2 * rh <= gui_bottom(list)) {
        gui_draw_text_left(g, st, gui_rect(list.x, gui_bottom(list) - 2 * rh, list.w, rh), "Press a key");
        gui_draw_text_left(g, st, gui_rect(list.x, gui_bottom(list) - rh, list.w, rh), keymap_dirty() ? "Saved on exit" : "Saved");
    }
}

const screen_def_t scr_keys_screen = {elements, N_ELEMENTS, false, false, layout, NULL, NULL, draw_extra};
