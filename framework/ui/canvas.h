#pragma once
// The colour canvas: a frame of RGB565 pixels that u8g2 draws into. Every u8g2 call and every call of the drawing kit (ui/gui.h) works on
// it unchanged: the canvas gives u8g2 its own line routine (u8g2's ll_hvline), which paints the canvas's colours instead of setting bits.
//
//   u8g2 draw colour 1 (set, the default)  -> the foreground colour
//   u8g2 draw colour 0 (clear)             -> the background colour (also the background of a font drawn in solid mode)
//   u8g2 draw colour 2 (XOR)               -> swaps the two: a pixel in the foreground colour becomes the background one and back
//
// So drawing in colour is: canvas_color(c, fg, bg), then the u8g2 / gui calls as on a one-colour screen. The frame is the application's
// memory; it goes to the screen with display_send_rgb565 (hal/hal_display.h) or canvas_send. A board with a one-colour screen shows it
// too (each pixel lit when it is bright), so a colour application still runs there.
//
// Not u8g2's own buffer functions: u8g2_ClearBuffer / u8g2_SendBuffer work on a one-bit buffer the canvas only keeps for u8g2's book-
// keeping. Clear with canvas_clear, send with canvas_send.
#include <stdbool.h>
#include <stdint.h>
#include "u8g2.h"

#ifdef __cplusplus
extern "C" {
#endif

// The largest canvas (each canvas_t holds a one-bit buffer of this size for u8g2). A desktop program that draws a large window raises it
// with -DCANVAS_MAX_W=... -DCANVAS_MAX_H=... (apps/studio: 800 x 480); the boards keep 160 x 160.
#ifndef CANVAS_MAX_W
#define CANVAS_MAX_W 160
#endif
#ifndef CANVAS_MAX_H
#define CANVAS_MAX_H 160
#endif

// A colour in RGB565 from 8-bit red, green, blue, and from a web-style 0xRRGGBB number.
#define CANVAS_RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | (((b) & 0xFF) >> 3)))
#define CANVAS_HEX(rgb)     CANVAS_RGB(((rgb) >> 16) & 0xFF, ((rgb) >> 8) & 0xFF, (rgb) & 0xFF)

typedef struct canvas {
    u8g2_t u8g2;                                    // first: u8g2's callbacks find the canvas from the u8g2 they are given
    u8x8_display_info_t info;                       // the size u8g2 sees
    uint16_t *px;                                   // w x h pixels, row by row from the top left (native byte order); NULL when indexed
    uint8_t *idx;                                   // an indexed canvas (canvas_init_indexed): w x h palette indexes instead; NULL otherwise
    const uint16_t *palette;                        // ... its colours (RGB565)
    int w, h;
    uint16_t fg, bg;
    uint8_t mono[CANVAS_MAX_W * CANVAS_MAX_H / 8];  // u8g2's one-bit buffer: nothing is drawn in it (see above)
} canvas_t;

// `pixels` holds w x h colours and stays the caller's. w and h: multiples of 8, at most CANVAS_MAX_W x CANVAS_MAX_H. False = a size
// that does not fit (the canvas is not usable). The frame is cleared to black, the colours are white on black.
bool canvas_init(canvas_t *c, uint16_t *pixels, int w, int h);
// An indexed canvas: a byte a pixel, an index into `palette` (RGB565 colours, at most 256; it stays the caller's and is read when the frame
// is sent). Half the memory of an RGB565 frame. Every colour given to the canvas (canvas_color, canvas_clear, canvas_fill) is then an INDEX into
// the palette; canvas_get still answers a colour (the palette's), and canvas_send sends it with display_send_indexed.
bool canvas_init_indexed(canvas_t *c, uint8_t *indexes, int w, int h, const uint16_t *palette);
static inline u8g2_t *canvas_u8g2(canvas_t *c) { return &c->u8g2; }
static inline void canvas_color(canvas_t *c, uint16_t fg, uint16_t bg) { c->fg = fg; c->bg = bg; }

void canvas_clear(canvas_t *c, uint16_t color);                                 // the whole frame
void canvas_fill(canvas_t *c, int x, int y, int w, int h, uint16_t color);      // a rectangle, clipped to the frame
// The frame as drawn so far, through a filter: every pixel becomes map[its value]. An indexed canvas only (`map`: 256 indexes).
void canvas_remap(canvas_t *c, const uint8_t *map);
// The same for an RGB565 canvas: every pixel's red, green and blue times k / 256 (k < 256: darker).
void canvas_scale(canvas_t *c, int k);
uint16_t canvas_get(const canvas_t *c, int x, int y);                           // a pixel's colour, RGB565 (0 outside the frame): for tests
void canvas_send(const canvas_t *c);                                            // display_send_rgb565 of the frame

#ifdef __cplusplus
}
#endif
