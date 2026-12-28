#pragma once
// The node GUI's widgets (apps/ritual_machine/docs/UI.md section 15.3): what the MAP, NODE and PICK screens are made of.
// Each draws itself in a rectangle it is given (a screen's element rect: ui_screen.h places it, by data or by layout()), in colour on a colour
// board (core/ui_theme.h) and as a high-contrast one-colour replacement elsewhere, saying the same thing:
//
//   widget        colour                                              one colour
//   tile          tile fill, the family's band at the left, a value   a frame (a modulator: corners cut), the value as a 1 px line; the
//                 bar under the name; the cursor a white outline       cursor fills it
//   cable         audio solid text colour, modulation dashed amber,  audio solid, modulation and gate dotted
//                 gate dotted magenta
//   chip          a framed label in a colour                          a framed label
//   title         a band in the family's colour                       a filled band, the text cut out
//   tabs          the selected one filled                             the same
//   value row     the value as a bar in the family's dim colour       the field as gui_draw_field_state, the value as a 1 px line under it;
//                 behind the text; modulated: an amber line under it  modulated: "~" after the label
//   port row      the focused one on a highlight, a modulation in     the focused one filled
//                 amber
//   list row      a family band, the focused one on a highlight       a band, the focused one filled
//   panel         a strip's background                                a rule on its top
// Every widget leaves the ink at UC_TEXT and the style's font.
#include "core/audio.h"
#include "core/pads.h"
#include <stdbool.h>
#include "ui/gui.h"
#include "core/ui_theme.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { UW_CABLE_AUDIO, UW_CABLE_MOD, UW_CABLE_GATE } uw_cable_t;

// A cable as an S curve (the map, 2026-12-05): a cubic Bezier from (x[0], y[0]) to (x[3], y[3]), 1 and 2 its handles; the dashes run on
// along it. bright: the selected node's (audio white, modulation amber); else dim (grey, dim amber). Cut at the clip window.
void uw_curve(u8g2_t *g, const int x[4], const int y[4], uw_cable_t k, bool bright);
// A wide tile's value (uw_tile_wide, uw_node): its label and a bar (frac < 0: no bar). col: the bar's colour (UC_BG: the tile's family).
// knob >= 0: an R knob drives it and has not caught it yet: the bar is dim and a tick marks where the knob stands (the value is where the
// bar ends); caught, the bar is in its full colour and has no tick.
typedef struct { const char *label; float frac; ui_colour_t col; float knob; } uw_bar_t;
// A small rounded node (the map zoomed out): filled with its family's colour, its label on it (small: in the small font), the cursor's outline
// around it. One colour: an outline, filled when focused. n > 0: its first 3 values as 2 px bars, upright, on a dark strip at its right end
// (UW_NODE_BARS_W px, 1 px in from the edge; the user, 2026-12-06: zoom 0 shows the wide tile's R1..R3 values), the label in the rest.
#define UW_NODE_BARS_W 10
// The strip for n bars (1..3): no empty slot (the user, 2026-12-06: a module with 1 or 2 values has a narrower box, no dark slots).
static inline int uw_node_bars_w(int n) { return 3 * (n < 1 ? 1 : n > 3 ? 3 : n) + 1; }
void uw_node(u8g2_t *g, gui_rect_t r, const char *label, ui_colour_t family, bool focused, bool small, const uw_bar_t *bar, int n);
// A tape reel (the map's OUT and its page, ADR-093), r px about cx, cy: a disc with a hole in its middle and three round it. ON: in
// `family`; OFF: grey; EMPTY: its rim alone. turn: 0..3, twelfths of a turn (the fourth is the first again). Cut at the clip window.
typedef enum { UW_REEL_EMPTY, UW_REEL_OFF, UW_REEL_ON } uw_reel_t;
void uw_reel(u8g2_t *g, int cx, int cy, int r, uw_reel_t look, ui_colour_t family, int turn);
// A compact tile of up to three centred lines: a name, then what it is set to (the lines that fit its height; NULL: none).
void uw_tile_lines(u8g2_t *g, gui_rect_t r, const char *name, const char *a, const char *b, ui_colour_t family);
void uw_node_free(u8g2_t *g, gui_rect_t r, const char *label, bool focused);     // an empty place: a dotted box, what a push does ("+"); the cursor 2 px around it
// A wide tile (the map zoomed in): the band, the name then its type (dim), then a row per value, its label and its bar.
void uw_tile_wide(u8g2_t *g, gui_rect_t r, const char *name, const char *kind, ui_colour_t family, const uw_bar_t *bar, int n, bool focused,
                  bool modulator);
int  uw_tile_wide_rows(int h);                                                   // the value rows a wide tile of that height holds
void uw_title(u8g2_t *g, gui_rect_t r, const char *left, const char *right, ui_colour_t family);
void uw_tabs(u8g2_t *g, gui_rect_t r, const char *const *names, int n, int sel, bool focused);
// A sample's overview in `box`: dotted outside the pad's trim, its points as lines. in: the pad's sample, of 4 frames or more.
void pads_ui_overview(u8g2_t *g, gui_rect_t box, const pad_t *p, const audio_sample_info_t *in);
// A value's row on the node page: its label and text, under them its bar as on the wide tiles (frac < 0: none, a list value), in `family`.
// modulated: "~" after the label, amber. r_knob 1..3: R1..R3 drive it: "R1" after the label and the bar in that knob's colour, its LED's
// (0: none). knob >= 0: that knob has not caught it yet: the bar is dim, as its LED, and a tick marks where the knob stands.
void uw_value_row(u8g2_t *g, const gui_style_t *st, gui_rect_t r, const char *label, const char *value, float frac, ui_colour_t family,
                  gui_state_t state, bool modulated, int r_knob, float knob);
// A row of a menu or a page in colour (the node page's look): its label left and its value right on a tile; focused: the cursor's frame;
// latched: the value <between> in the accent, an accent frame; dim: a value that does not apply (n/a). One colour: the drawing kit's
// field (gui_draw_field_state), as before.
void uw_field(u8g2_t *g, const gui_style_t *st, gui_rect_t r, const char *label, const char *value, ui_colour_t accent, gui_state_t state,
              bool dim);
// A button in colour: a tile with its label in the middle; focused: filled with the accent. One colour: gui_draw_button, as before.
void uw_button(u8g2_t *g, const gui_style_t *st, gui_rect_t r, const char *label, ui_colour_t accent, gui_state_t state);
void uw_port_row(u8g2_t *g, const gui_style_t *st, gui_rect_t r, const char *left, const char *right, ui_colour_t right_c, bool focused);
void uw_list_row(u8g2_t *g, const gui_style_t *st, gui_rect_t r, const char *name, const char *info, ui_colour_t family, bool focused);
void uw_panel(u8g2_t *g, gui_rect_t r);
// A cell of a table (the KEYBOARD tab's keys): its text centred, transparent over the fill. In colour: on a tile (tile: an editable cell),
// focused: the cursor's frame, latched: the text <between> in the accent on the highlight, an accent frame; dim: a value that does not act
// now. One colour: focused framed, latched filled.
void uw_cell(u8g2_t *g, gui_rect_t r, const char *text, ui_colour_t accent, gui_state_t state, bool dim, bool tile);
void uw_box(u8g2_t *g, gui_rect_t r);                                            // a picture's frame: dim in colour, plain in one colour
void uw_text(u8g2_t *g, int x, int baseline, const char *s, ui_colour_t c);      // text in a colour (one colour: plain), transparent over fills

// Text in a window `w` px wide from x (the user, 2026-11-19): as it is when it fits; wider, cut at the window's edges, and while `moving` (it
// or what holds it is selected) it slides through the window and wraps around: its start held 1 s, then 25 px a second, the text again 16 px
// after its end. The clock is the frame's (uw_frame_begin, from synth_ui_draw); uw_marquee_moving() says a text is sliding (the app keeps
// drawing frames). Inside the clip window in use (kept).
void uw_marquee(u8g2_t *g, int x, int baseline, int w, const char *s, ui_colour_t c, bool moving);
void uw_frame_begin(uint32_t now_ms);
bool uw_marquee_moving(void);

#ifdef __cplusplus
}
#endif
