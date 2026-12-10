#pragma once
// A small software painter for the simulator's board (panel_sim.c): ARGB8888 pixels, smooth (anti-aliased) shapes, soft light and
// shadow, a bitmap font. Coordinates are pixels, floats: a pixel's centre is at +0.5. No SDL here.
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { float r, g, b; } paint_rgb_t;          // 0..1
typedef struct {
    uint32_t *px;
    int w, h;
    int cx0, cy0, cx1, cy1;                             // the clip: nothing is painted outside it (paint_clip)
} paint_canvas_t;

static inline paint_rgb_t paint_rgb(float r, float g, float b) { paint_rgb_t c = {r, g, b}; return c; }
static inline paint_rgb_t paint_grey(float v) { paint_rgb_t c = {v, v, v}; return c; }
static inline paint_rgb_t paint_scale(paint_rgb_t c, float k) { paint_rgb_t o = {c.r * k, c.g * k, c.b * k}; return o; }
static inline paint_rgb_t paint_mix(paint_rgb_t a, paint_rgb_t b, float t) {
    paint_rgb_t o = {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
    return o;
}

// A shader: the colour and the opacity (0..1) of the pixel centred on (x, y). False: nothing there.
typedef bool (*paint_shader_fn)(float x, float y, const void *ctx, paint_rgb_t *color, float *alpha);

// Only the box (x0, y0) - (x1, y1) gets painted from now on (whole pixels; clipped to the canvas). paint_unclip: all of it.
void paint_clip(paint_canvas_t *c, int x0, int y0, int x1, int y1);
void paint_unclip(paint_canvas_t *c);

void paint_clear(paint_canvas_t *c, paint_rgb_t color);
// Runs a shader on every pixel of the box (x0, y0) - (x1, y1), blending what it gives over the canvas.
void paint_area(paint_canvas_t *c, float x0, float y0, float x1, float y1, paint_shader_fn fn, const void *ctx);

void paint_rrect(paint_canvas_t *c, float x0, float y0, float x1, float y1, float radius, paint_rgb_t color, float alpha);
// The same, its colour going from `top` to `bottom`.
void paint_rrect_v(paint_canvas_t *c, float x0, float y0, float x1, float y1, float radius, paint_rgb_t top, paint_rgb_t bottom, float alpha);
// The outline of a rounded rectangle, `width` wide, inside its edge.
void paint_rrect_line(paint_canvas_t *c, float x0, float y0, float x1, float y1, float radius, float width, paint_rgb_t color, float alpha);
void paint_disc(paint_canvas_t *c, float cx, float cy, float r, paint_rgb_t color, float alpha);
void paint_ring(paint_canvas_t *c, float cx, float cy, float r, float width, paint_rgb_t color, float alpha);   // centred on r
void paint_capsule(paint_canvas_t *c, float x0, float y0, float x1, float y1, float width, paint_rgb_t color, float alpha);
void paint_triangle(paint_canvas_t *c, float ax, float ay, float bx, float by, float cx, float cy, paint_rgb_t color, float alpha);

// Light added to the canvas around a disc of radius r0 (and inside it), fading to nothing at r1.
void paint_glow(paint_canvas_t *c, float cx, float cy, float r0, float r1, paint_rgb_t color, float strength);
// The same around a rounded rectangle, fading over `spread`.
void paint_glow_rrect(paint_canvas_t *c, float x0, float y0, float x1, float y1, float radius, float spread, paint_rgb_t color, float strength);
// A soft shadow: a rounded rectangle (a disc: radius = half its size) darkened, blurred over `blur`.
void paint_shadow(paint_canvas_t *c, float x0, float y0, float x1, float y1, float radius, float blur, float strength);

// Text in a 5 x 7 font, `dot` pixels a dot, at whole pixels. Lower case shows as upper case; UTF-8 "u grave" has its glyph.
int  paint_text_w(const char *s, int dot);
void paint_text(paint_canvas_t *c, int x, int y, int dot, const char *s, paint_rgb_t color, float alpha);

// Signed distance (pixels, negative inside) from a point to a rounded rectangle.
float paint_sdf_rrect(float x, float y, float x0, float y0, float x1, float y1, float radius);

#ifdef __cplusplus
}
#endif
