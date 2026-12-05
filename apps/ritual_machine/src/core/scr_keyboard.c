// The KEYBOARD tab of the menu (SETUP; the user, 2026-12-04): the scale the "Keys" keys play, its root, whether they play only its notes or
// every semitone with the scale on the LEDs, and where the notes go from one key to the next (core/keyboard.h). On the right the keys of the
// page shown with the note each plays now, the octave included; a root is filled, a note out of the scale dim. A key of the page that is not
// a note is empty. Heard at once; saved with the machine's settings (ui.cfg).
// A declarative screen (see ui_screen.h).
#include "core/ui_screen.h"
#include "core/ui_widgets.h"
#include "core/keyboard.h"
#include "core/keymap.h"
#include "core/controls.h"
#include <stdio.h>

enum { F_SCALE, F_ROOT, F_MODE, F_ORIENT };

static void value(const ui_ctx_t *c, char *out, int n) {
    const keyboard_t *k = keyboard();
    const char *s = c->arg == F_SCALE ? keyboard_scale_name(k->scale) : c->arg == F_ROOT ? keyboard_root_name(k->root)
                  : c->arg == F_MODE ? (k->chromatic ? "Chrom" : "In key") : keyboard_orient_name(k->orient);
    snprintf(out, (size_t)n, "%s", s);
}

static bool adjust(const ui_ctx_t *c, int dir) {
    keyboard_t k = *keyboard();
    switch (c->arg) {
        case F_SCALE:  k.scale = (unsigned char)((k.scale + dir + KB_SCALES) % KB_SCALES); break;
        case F_ROOT:   k.root = (unsigned char)((k.root + dir + 12) % 12); break;
        case F_MODE:   k.chromatic = !k.chromatic; break;
        default:       k.orient = (unsigned char)((k.orient + dir + KB_ORIENTS) % KB_ORIENTS); break;
    }
    keyboard_set(k);
    return false;
}

static bool scale_on(const ui_ctx_t *c) { (void)c; return keyboard()->scale != 0; }

static const el_def_t elements[] = {
    {"Scale",  EL_VALUE, 0, 0, 1, value, adjust, NULL, NULL, NULL,     NULL, F_SCALE},
    {"Root",   EL_VALUE, 1, 0, 1, value, adjust, NULL, NULL, scale_on, NULL, F_ROOT},
    {"Mode",   EL_VALUE, 2, 0, 1, value, adjust, NULL, NULL, scale_on, NULL, F_MODE},
    {"Dir",    EL_VALUE, 3, 0, 1, value, adjust, NULL, NULL, NULL,     NULL, F_ORIENT},
};
#define N_ELEMENTS ((int)(sizeof elements / sizeof elements[0]))

static void layout(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect) {
    (void)c;
    ui_layout_column(g, st, area, N_ELEMENTS, rect);
}

static void draw_extra(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, const gui_rect_t *rect) {
    (void)area; (void)rect;
    const gui_rect_t box = ui_picture_box(st);
    uw_box(g, box);                                         // (the picture's frame: dim in colour)
    const int cols = keymap_two_pages() ? KEY_COLS : KEYMAP_PAGE_COLS, rows = KEY_ROWS - 1;
    const int w = (box.w - 3) / cols, h = (box.h - 3) / rows;
    for (int r = 0; r < rows; r++)
        for (int k = 0; k < cols; k++) {
            if (!controls_key_present(r + 1, k)) continue;
            const key_fn_t f = keymap_get((r + 1) * KEY_COLS + k);
            const gui_rect_t cell = gui_rect(box.x + 2 + k * w, box.y + 2 + r * h, w - 1, h - 1);
            const bool note = f.act == ACT_NOTE, root = note && keyboard_is_root(f.arg), in = note && keyboard_in_key(f.arg);
            char t[8] = "";
            if (note) snprintf(t, sizeof t, "%s%d", keyboard_root_name(f.arg), (KEYBOARD_BASE_NOTE + f.arg + 12 * c->ui->kb_octave) / 12 - 1);
            uw_cell(g, cell, u8g2_GetStrWidth(g, t) <= cell.w - 2 ? t : note ? keyboard_root_name(f.arg) : "", UC_MOD, root ? GUI_FOCUSED : GUI_PLAIN, note && !in, in);
        }
}

const screen_def_t scr_keyboard_screen = {elements, N_ELEMENTS, false, false, layout, NULL, NULL, draw_extra};
