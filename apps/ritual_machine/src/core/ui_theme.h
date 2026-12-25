#pragma once
// Colour for the UI (apps/ritual_machine/docs/UI.md section 15.4), on a board whose screen has it.
//
// The app draws with u8g2 as always. In colour, the platform hands the app the u8g2 of a colour canvas (framework/ui/canvas.h) instead of the
// display's own, and attaches that canvas here (ui_colour_attach): every u8g2 call then paints the canvas's ink, the theme's text colour on
// its background unless a widget says otherwise. In one colour nothing is attached: ui_colour() is false, ui_ink / ui_fill do nothing and the
// widgets (ui_widgets.h) draw their one-colour replacement. So no existing screen changes: it is drawn white on near-black.
//
// The build flag UI_COLOUR_MODE says which (platformio.ini, or the platform's default below):
//   UI_MONO     one colour (HWV1's OLED; any board, to compare)
//   UI_PALETTE  an indexed canvas: a byte a pixel, an index into the theme's colours (ui_palette); the canvas and the display's three frames
//               take 80 KB at 128 x 160
//   UI_RGB      an RGB565 canvas: 160 KB at 128 x 160
// Both colour modes look the same: the theme only uses its own colours (UC_*), so a palette holds them all.
//
// The rules: colour is never the only channel (a widget's one-colour drawing must say the same thing), and a widget that changes the ink
// puts it back to UC_TEXT before it returns.
#include <stdbool.h>
#include <stdint.h>
#include "u8g2.h"
#include "ui/canvas.h"
#include "core/rack.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UI_MONO    0
#define UI_PALETTE 1
#define UI_RGB     2

typedef enum {
    UC_BG, UC_PANEL, UC_TILE, UC_TEXT, UC_DIM, UC_CURSOR, UC_HILITE,
    UC_SRC, UC_SHP, UC_MOD, UC_FX, UC_UTL, UC_OUT, UC_GATE,          // the families (a node's band) and the gate cable
    UC_SRC_DIM, UC_SHP_DIM, UC_MOD_DIM, UC_FX_DIM, UC_UTL_DIM, UC_OUT_DIM,   // the same over a tile, dimmed (a value's bar)
    UC_R1, UC_R2, UC_R3,                  // the values R1..R3 drive on the RACK map's wide tiles: the colours of their LEDs (led_roles.c)
    UC_R1_DIM, UC_R2_DIM, UC_R3_DIM,
    UC_COUNT
} ui_colour_t;

// The palette holds the theme's colours twice: UC_* and, UC_COUNT further, the same darkened (ui_style_shade, behind a pie).
#define UI_PALETTE_N (2 * UC_COUNT)

const uint16_t *ui_palette(void);             // the theme's colours, RGB565, UI_PALETTE_N of them: an indexed canvas's palette

void     ui_colour_attach(canvas_t *c);       // the canvas the app draws into (RGB565 or indexed); NULL: one colour
bool     ui_colour(const u8g2_t *g);          // g draws in colour
uint16_t ui_rgb(ui_colour_t c);               // RGB565
ui_colour_t ui_dim(ui_colour_t family);       // a family's dim colour (UC_SRC -> UC_SRC_DIM); others: UC_TILE
// The screen's accent: the colour of what is on show (a module's page: its family; a menu tab: its own), set at the start of each frame
// (synth_ui_draw); the generic rows, buttons and pictures take it (ui_screen.c, ui_draw.c). One colour: unused.
void        ui_accent_set(ui_colour_t c);
ui_colour_t ui_accent(void);

void ui_ink(u8g2_t *g, ui_colour_t c);                           // the colour of what u8g2 draws next (colour index 1); one colour: nothing
void ui_style_ink(u8g2_t *g, int role);                          // gui_style_t.ink: popups and pies in the screen's accent (GUI_INK_*)
void ui_style_shade(u8g2_t *g);                                  // gui_style_t.shade: the frame so far darkened (one colour: a checkerboard)
void ui_fill(u8g2_t *g, int x, int y, int w, int h, ui_colour_t c);      // a filled rectangle in that colour; one colour: nothing

// A frame: clear it (the background colour, or u8g2's buffer), and send it (the colour canvas, or display_send).
void ui_clear(u8g2_t *g);
void ui_frame_send(u8g2_t *g);
// The last indexed frame handed to the display (w x h palette indexes), NULL before the first or without a palette canvas: for the
// dev serial command `screen`. Good until two more frames have been sent.
const uint8_t *ui_frame_sent(int *w, int *h);

// The family of a module type: its node's colour (sources, shapers, modulators, effects).
ui_colour_t ui_family(module_type_t t);

#ifdef __cplusplus
}
#endif
