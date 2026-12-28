#pragma once
// Declarative screens: a screen is a TABLE of elements. The same table drives the drawing, the focus navigation and the
// editing, so a screen can no longer disagree with itself about what "row 3" means.
//
// An element has a label, a kind, a position in a small grid (used for the joystick's spatial navigation) and callbacks:
//   value()     the text shown for it
//   adjust()    change it by one step (dir = +1 / -1)
//   activate()  do it (buttons)
//   draw()      only for elements that are not a simple field (the module strip of the rack screen)
// Where an element sits is either data, its `box` (widget geometry: absolute or relative position, size in pixels, percent, cells or text
// rows; below), or code: the screen's layout() callback gives every element a rectangle (below the strip, in a column on the left, in a
// grid inside the remaining area, ...). ui_layout_column() is the layout of the "list on the left, picture on the right" screens.
// The two mix: boxes are resolved after layout() and win for the elements that have one.
//
// Interaction model (see screen_event):
//   joystick        moves the focus; on a DIRECT element (the module strip) left / right change it; on the header they change the tab
//   joystick push   LATCHES the focused value element: the joystick then changes the value; push again releases. On a button it activates it.
//   encoder A       previous / next element
//   encoder B       changes the focused value without a latch; its push activates a button
//
// Screens are written in scr_*.c, each exporting one screen_def_t, and are found by menu tab through screen_for_tab().
#include <stdbool.h>
#include "core/ui_internal.h"
#include "core/ui_theme.h"

#ifdef __cplusplus
extern "C" {
#endif

// What every callback receives. `arg` is the `arg` of the element the callback belongs to (so one function can serve a family of rows).
// params / seq: the synth's values, for a screen that drives them (the MACROS tab's Value); NULL on the Pads FX pages.
typedef struct { synth_ui_t *ui; rack_t *rack; int arg; synth_params_t *params; seq_t *seq; } ui_ctx_t;
bool ui_node_cog_toggle(const ui_ctx_t *c);      // scr_node.c: the node page's cog (SET and back), false: none
bool ui_map_cog_open(const ui_ctx_t *c);         // scr_map.c: the map's cog (SOUND), false: not now

typedef enum {
    EL_VALUE,       // a value: joystick moves the focus, push latches, then the joystick (or encoder B at any time) changes it
    EL_DIRECT,      // a value the joystick changes directly with left / right (no latch): a selector such as the slot strip; push runs activate() if set
    EL_BUTTON,      // an action: push activates it
} el_kind_t;

enum {
    EF_HIDE_WHEN_DISABLED = 1,           // do not draw the element at all while enabled() is false (default: drawn as "n/a")
    EF_STATIC = 2,                       // a widget that only shows (a label, a picture): the focus and the navigation skip it
    EF_PUSH = 8,                         // a value whose push does more than latch: the push calls adjust(c, 0) (dir 0 = the push), which
                                         // latches it, flips it or runs it itself, and returns true when a sound value changed; latched,
                                         // up / down step it by four (the node page's values, as the main view's pages did)
    EF_SCROLL = 4,                       // one of the rows of a list: those move up together so the focused one is in view (no scroll state:
                                         // it is worked out from the focus), and a row moved above where the list starts is not drawn
    EF_HEAD = 16,                        // the title of a screen with no top bar: with the sections (HWV2) its box is as high as the other
                                         // screens' header, and what is placed under it moves down
};

// Widget geometry: where an element sits and how big it is, as plain data. All zero = not placed by data: the screen's layout() gives it
// its rectangle, as before. An element with a `place` is positioned by ui_layout_boxes(), after layout() when there is one (so a screen can
// place some elements by data and the others by code), and may only refer to elements before it in the table.
//   PL_IN         absolute: the top-left corner is x, y from the corner of the parent (the screen's area, or the element `ref`)
//   PL_BELOW etc  relative: next to the element `ref` (0 = the one before it in the table); x, y move it from there (the gap)
// Percentages are of the parent (PL_IN: the ref element, or the area) or, for the relative places, of the area.
typedef enum { UN_PX, UN_PCT, UN_CELL, UN_FILL, UN_ROW, UN_GAP, UN_SAME } ui_unit_t;
//   UN_PX   pixels               UN_PCT   v % of the parent       UN_CELL  v cells of the 8 px grid
//   UN_FILL to the parent's far edge, less v px                    UN_ROW   v text rows (the style's row height)
//   UN_GAP  v style gaps         UN_SAME  as the ref element (a size)
typedef struct { int16_t v; uint8_t unit; int8_t adj; } ui_len_t;      // the length is v in `unit`, plus adj pixels
typedef enum { PL_NONE, PL_IN, PL_BELOW, PL_ABOVE, PL_RIGHT_OF, PL_LEFT_OF } ui_place_t;
#define UI_REF(i) ((uint8_t)((i) + 1))   // `ref` of a box: the element i of the table (0 = the default: the area for PL_IN, the previous element otherwise)
typedef struct { uint8_t place, ref; ui_len_t x, y, w, h; } ui_box_t;

typedef struct {
    const char *label;
    el_kind_t   kind;
    uint8_t     row, col, span;                                   // position in the navigation grid; span = columns covered
    void (*value)(const ui_ctx_t *c, char *out, int n);           // text of the value (NULL: none); a button with a value shows it as its caption
    bool (*adjust)(const ui_ctx_t *c, int dir);                   // true when a sound value changed
    void (*activate)(const ui_ctx_t *c);                          // buttons
    void (*draw)(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t r, bool focused, bool latched);   // custom drawing (NULL: a field / button)
    bool (*enabled)(const ui_ctx_t *c);                           // NULL = always; a disabled element is drawn as n/a and skipped by the focus
    const char *(*label_dyn)(const ui_ctx_t *c);                  // NULL = `label`; otherwise the label depends on the state (an effect's parameter names)
    int         arg;                                              // handed to the callbacks as ctx->arg
    uint8_t     flags;                                            // EF_*
    ui_box_t    box;                                              // where it sits (all zero: the screen's layout() places it)
} el_def_t;

typedef struct {
    const el_def_t *el;
    int             n;
    bool            compact;                                      // on a short screen (under 100 px) draw with padding 0 and gap 0 so more rows fit
    bool            use_latch;                                    // joystick push latches EL_VALUE elements so L/R edits them (for dense multi-column screens like the rack)
    // gives every element its rectangle, inside `area` (what is left under the header). NULL: every element has a `box`; with both, the
    // boxes are resolved after it and win for the elements that have one
    void (*layout)(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, gui_rect_t *rect);
    bool (*back)(const ui_ctx_t *c);                              // the Back button (NULL: nothing)
    void (*after_edit)(const ui_ctx_t *c);                        // called after anything changed (keep the scroll in view, mark the rack dirty...)
    void (*draw_extra)(u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area, const gui_rect_t *rect);   // drawn before the elements (pictures, connections)
    // The joystick's move from element `cur` (-1: the header) towards 'l', 'r', 'u' or 'd': the element it lands on, -1 for the header, `cur` when
    // there is nowhere to go. NULL: the grid of the elements' row / col fields (screens whose elements are not at fixed cells, such as the MAP)
    int (*move)(const ui_ctx_t *c, int cur, char dir);
    bool no_header;                                               // no top bar, so no focus on it (the RACK tab: the map, a node's page, PICK): the screen has its
                                                                  // room, the battery and the marks are drawn in its top right corner (ui_marks_draw)
} screen_def_t;

// Element 0..n-1 is focused when ui->row == index + 1; ui->row == 0 is the header (page / tab selector).
// Handles one UI event on the screen. Returns true when a sound value changed. Left / right on the header change the menu tab.
bool screen_event(const screen_def_t *s, const ui_ctx_t *c, ui_event_t e);

void screen_draw(const screen_def_t *s, u8g2_t *g, const gui_style_t *st, const ui_ctx_t *c, gui_rect_t area);

// The grid's move (the elements' row / col fields): from element `cur` (-1: the header) towards 'l', 'r', 'u', 'd'; what a screen's own
// `move` falls back to.
int screen_grid_move(const screen_def_t *s, const ui_ctx_t *c, int cur, char dir);
// The row a screen starts on: what is below the header (`move` from it), else its first element the focus can land on; 0: none.
int screen_first_row(const screen_def_t *s, const ui_ctx_t *c);

// Resolves the `box` of every element of `el` (n of them) into rect[i], inside `area`; the elements without a box keep their rect.
// head_h: the least height of an EF_HEAD element's box.
void ui_layout_boxes(u8g2_t *g, const gui_style_t *st, gui_rect_t area, const el_def_t *el, int n, gui_rect_t *rect, int head_h);

// Layout of the "list on the left, picture on the right" screens: the elements in one column of rows, in table order, in the list
// column of the style. The picture box is `ui_picture_box(st)`.
void ui_layout_column(u8g2_t *g, const gui_style_t *st, gui_rect_t area, int n, gui_rect_t *rect);
gui_rect_t ui_picture_box(const gui_style_t *st);

// A tall screen (HWV2's 128 x 160; the tests' 128 x 128) has room for rows of the full width with the picture above or below them; a
// short one (HWV1's 64 px) keeps the list on the left and the picture on the right (ADR-073).
#define UI_TALL_H 128
#define UI_ROW_H  10
bool ui_tall(u8g2_t *g);
// n rows of the area's full width, one under the other, from y down.
void ui_layout_rows(gui_rect_t area, int y, int n, gui_rect_t *rect);
// The name card: a panel with a stripe in the screen's colour, a title and a line under it (20 px high; long ones slide).
void ui_card(u8g2_t *g, gui_rect_t r, const char *title, const char *info);
// The joystick's move for a screen whose buttons are side by side only when tall: up / down through the elements in table order.
int screen_list_move(const screen_def_t *s, const ui_ctx_t *c, int cur, char dir);


// The screen of a menu tab.
const screen_def_t *screen_for_tab(tab_t t);
// The screen on show for a tab: the same, except where a tab has more than one (the MAP tab: the map, a node's page, the PICK list).
const screen_def_t *screen_shown(const synth_ui_t *ui, const rack_t *rack, tab_t t);

extern const screen_def_t scr_rack_screen, scr_sound_screen, scr_keys_screen,
                          scr_mods_screen, scr_macros_screen, scr_curves_screen, scr_leds_screen, scr_joy_screen, scr_play_screen,
                          scr_machine_screen, scr_keyboard_screen, scr_map_screen, scr_node_screen, scr_pick_screen, scr_op_screen, scr_ops_screen,
                          scr_voices_screen, scr_fkeys_screen, scr_out_screen;
extern const int scr_out_first_row;       // (its File row, as ui->row)

// A box of the Strings voice on the map (nav_graph.h NAV_VOICE, NAV_OP0 + k): its colour; grey: a voice that is free or muted, the lowpass off.
ui_colour_t scr_str_family(const synth_params_t *p, int node);
// scr_map.c, the menus as pies (ADR-071): a node's pie is up; an event on it (true: a value of the sound changed).
bool scr_map_pie_open(const synth_ui_t *ui);
bool scr_map_list_open(const synth_ui_t *ui);      // Insert's / Add mod's list of modules (its events: scr_map_pie_event)
bool scr_map_pie_event(const ui_ctx_t *c, ui_event_t e);

// The SOUND tab's synth setting (cfg_param_id_t, the rows that were GENERAL) on focus row `row` (ui->row), -1 for none.
int scr_general_setting(int row);
int scr_play_setting(int row);           // the same for the VOICES tab (scr_play.c)
// The PRESETS tab's pieces, which the SOUND tab shows too (its first rows, the map's cog: the user, 2026-12-05): a button's push (the
// element's arg: PRESET_REQ_*), the Seq row, the box that names the preset.
void scr_preset_request(const ui_ctx_t *c);
void scr_preset_seq_value(const ui_ctx_t *c, char *out, int n);
bool scr_preset_seq_adjust(const ui_ctx_t *c, int dir);
void scr_preset_info(u8g2_t *g, const gui_style_t *st, const synth_ui_t *ui, gui_rect_t box);
void scr_preset_card(u8g2_t *g, const ui_ctx_t *c, gui_rect_t r);   // a tall screen's: the preset's name, what kind of sound it is
// The focus a node's page opens on (ui->row): its first value row; Strings' VOICES (a table): the voice's first cell.
int scr_node_first_row(synth_ui_t *ui, const rack_t *rack, int node);
// The title of a page of the map: the section's badge (with the sections), `name` on its colour, `what` it is at the right.
void scr_node_title(u8g2_t *g, const ui_ctx_t *c, gui_rect_t r, const char *name, const char *what, ui_colour_t family);
// Strings' VOICES, one page for four nodes: the node on show (ui->map_at) is the voice the cursor is on. After every event.
void scr_node_follow(synth_ui_t *ui, const rack_t *rack);
int scr_machine_setting(int row);        // the same for the MACHINE tab (Out, Spk, Knob, LEDs, Limit)

#ifdef __cplusplus
}
#endif
