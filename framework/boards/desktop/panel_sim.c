#ifdef PLATFORM_SIM
#include "boards/desktop/panel_sim.h"
#include "boards/desktop/leds_sim.h"
#include "boards/desktop/sim_window.h"
#include "boards/desktop/sim_paint.h"
#include "hal/hal_display.h"
#include "boards/hwv2/hwv2_layout.h"                                    // the VU meter's levels and colours
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* The simulator's window shows the front of the board the program was built for (sim_board.h), at its proportions, painted at the
 * window's size (sim_paint.h): the case, the parts where they sit, the screen in its window (display_sim.c sends its frames;
 * sim_window.c shows them over the board, filling the glass at any size, its pixels kept sharp).
 *
 * Nothing here knows a board. The parts, their places and the case come from the board's front and table (sim_board.c): a key, a
 * button, an encoder, an endless pot, a knob, a joystick, each painted by its kind at its place and found under the mouse by its body.
 * The PC keys written on a part are input_sim.c's; the mouse over a part names it. Under the case: what the application last did
 * (panel_set_status).
 *
 * The LEDs are shown as light, not as a monitor's colour: a LED's level is perceived far brighter than the same value on a screen,
 * so its colour goes through a gamma of 1 / 2.2 (led_light) and lights the cap, or the case around a knob. */

#define NONE INPUT_NO_CONTROL
#define PI_F 3.14159265f

static sim_panel_t layout;
static bool laid_out;

static int  val[SIM_CONTROL_COUNT];            // knob / axis positions; an endless pot's position when it reports one
static int  angle[SIM_CONTROL_COUNT];          // encoder / endless pot rotation in detents (drawing only)
static bool down[SIM_CONTROL_COUNT];
static char status[64];
static int  oct, shift;
static bool dirty = true;
static Uint32 last_draw;

// The painting: the window's pixels, the background (the case and what never moves) kept between frames.
static paint_canvas_t cv;
static uint32_t *bg;
static bool bg_ok;
static float S = 4.0f, OX, OY;                 // pixels a mm, the drawing's top left in the window
static int  hover = -1, mouse_x, mouse_y;      // the part under the mouse, the mouse in the window's pixels

static const sim_deco_t *vu;                    // the front's meter (none: NULL)
static float  vu_level;
static Uint32 vu_frame;                         // when the level last fell
static int    vu_lit, drawn_vu = -1;

static const sim_deco_t *vu_of(const sim_front_t *f) {
    if (f)
        for (int i = 0; i < f->deco_count; i++)
            if (f->decos[i].kind == DECO_VU) return &f->decos[i];
    return NULL;
}

static float PX(float mm) { return OX + mm * S; }
static float PY(float mm) { return OY + mm * S; }

const sim_panel_t *panel_layout(void) {
    if (!laid_out) {
        laid_out = true;
        const int place[2] = {SIM_SCREEN_PLACE};
        sim_panel_build(&layout, SIM_CONTROLS, SIM_CONTROL_COUNT, SIM_FRONT, place[0], place[1], DISPLAY_WIDTH, DISPLAY_HEIGHT);
        vu = vu_of(&layout.front);
        for (int i = 0; i < layout.count; i++) {                    // where the parts rest
            const sim_part_t *p = &layout.parts[i];
            if (p->kind == PART_KNOB) val[p->ctl] = INPUT_VALUE_MAX / 2;
            if (p->kind == PART_JOYSTICK) { val[p->ctl] = INPUT_AXIS_CENTER; if (p->ctl2 != NONE) val[p->ctl2] = INPUT_AXIS_CENTER; }
        }
    }
    return &layout;
}

/* ---------------- light and colour ---------------- */

typedef struct { float x, y, z; } v3_t;

static v3_t v3(float x, float y, float z) { const float l = sqrtf(x * x + y * y + z * z); v3_t v = {x / l, y / l, z / l}; return v; }
static float dot3(v3_t a, v3_t b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float smooth(float e0, float e1, float x) { const float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

static v3_t light_dir, half_dir;                // the light from the top left, and half way to the eye

static void light_init(void) {
    light_dir = v3(-0.45f, -0.65f, 0.62f);
    half_dir = v3(light_dir.x, light_dir.y, light_dir.z + 1.0f);
}

static float diffuse(v3_t n) { const float d = dot3(n, light_dir); return d > 0.0f ? d : 0.0f; }
static float specular(v3_t n, float shine) { const float d = dot3(n, half_dir); return d > 0.0f ? powf(d, shine) : 0.0f; }

// The normal of a round surface at (u, v) of its radius, tilted outwards by phi (radians).
static v3_t tilt(float u, float v, float rho, float phi) {
    if (rho < 1e-4f) { v3_t up = {0.0f, 0.0f, 1.0f}; return up; }
    const float s = sinf(phi) / rho;
    v3_t n = {u * s, v * s, cosf(phi)};
    return n;
}

static paint_rgb_t led_light(led_color_t l) {
    return paint_rgb(powf((float)l.r / 255.0f, 1.0f / 2.2f), powf((float)l.g / 255.0f, 1.0f / 2.2f), powf((float)l.b / 255.0f, 1.0f / 2.2f));
}

static bool led_lit(led_color_t l) { return (l.r | l.g | l.b) != 0; }

static paint_rgb_t add_rgb(paint_rgb_t a, paint_rgb_t b) { return paint_rgb(a.r + b.r, a.g + b.g, a.b + b.b); }

/* ---------------- knobs and encoders ----------------
 * The user's pick (2026-12-10), from four looks: soft-touch, the pots translucent as on the board. */

typedef struct {
    float cx, cy, R;                            // pixels
    float turn;                                 // the pointer: radians clockwise from up
    bool  encoder, pressed, lit;
    paint_rgb_t led;
} knob_t;

// Coverage (0..1) of a mark from radius r0 to r1 along the pointer, half_w wide (all in the knob's radius).
static float mark(const knob_t *k, float u, float v, float r0, float r1, float half_w) {
    const float dx = sinf(k->turn), dy = -cosf(k->turn);
    float t = u * dx + v * dy;
    t = clampf(t, r0, r1);
    const float ex = u - dx * t, ey = v - dy * t, d = sqrtf(ex * ex + ey * ey);
    return clampf((half_w - d) * k->R + 0.5f, 0.0f, 1.0f);
}

static float dot_mark(const knob_t *k, float u, float v, float at, float radius) {
    const float ex = u - sinf(k->turn) * at, ey = v + cosf(k->turn) * at;
    return clampf((radius - sqrtf(ex * ex + ey * ey)) * k->R + 0.5f, 0.0f, 1.0f);
}

static paint_rgb_t lit_matte(paint_rgb_t base, v3_t n, float amb, float dif, float spec, float shine) {
    const float l = amb + dif * diffuse(n), s = spec * specular(n, shine);
    return paint_rgb(base.r * l + s, base.g * l + s, base.b * l + s);
}

/* A pot, as on the groovebox (the user, 2026-12-10): a smoked translucent plastic, a flat top, a chamfer, a knurled side (its ridges
 * turn with it); smoother than the encoders. Its LED lights it from inside, brightest at its rim (the light crosses more of it
 * there). Its line is an inserted plastic piece at the edge, over the chamfer and the side, inside the knob's outline: white on the
 * dark knob, dark against the light. */
#define POT_TOP     0.62f                       // the flat top's radius (of the knob's)
#define POT_CHAMFER 0.76f                       // the chamfer's outer edge; the knurled side beyond
#define POT_RIDGES  24

static paint_rgb_t pot(const knob_t *k, float u, float v, float rho) {
    v3_t n;
    float face = 1.0f;                                              // how much of the light gets out (the ridges' grooves less)
    if (rho < POT_TOP) n = tilt(u, v, rho, rho * 0.05f);
    else if (rho < POT_CHAMFER) n = tilt(u, v, rho, 0.70f);
    else {                                                          // the side: each ridge two facets, facing either way round
        const float theta = atan2f(v, u), f = (theta - k->turn) * (float)POT_RIDGES / (2.0f * PI_F), ph = f - floorf(f);
        const float az = theta + (ph < 0.5f ? 0.55f : -0.55f), phi = 1.10f;
        n = (v3_t){cosf(az) * sinf(phi), sinf(az) * sinf(phi), cosf(phi)};
        const float edge = fminf(fminf(ph, fabsf(ph - 0.5f)), 1.0f - ph);   // 0 at a groove or a crest
        face = 0.78f + 0.22f * smooth(0.0f, 0.12f, edge);
    }
    paint_rgb_t c = paint_scale(lit_matte(paint_rgb(0.15f, 0.155f, 0.17f), n, 0.34f, 1.0f, 0.24f, 38.0f), face);
    float glow = 0.0f;
    if (k->lit) {
        glow = 0.50f + 0.45f * smooth(0.45f, 1.0f, rho) + 0.12f * (1.0f - rho) + (rho >= POT_TOP && rho < POT_CHAMFER ? 0.10f : 0.0f);
        c = add_rgb(paint_scale(c, 0.45f), paint_scale(k->led, glow * face * (0.80f + 0.25f * diffuse(n))));
        c = add_rgb(c, paint_grey(0.18f * specular(n, 38.0f)));
    }
    const float lum = k->lit ? (0.3f * k->led.r + 0.59f * k->led.g + 0.11f * k->led.b) * glow : 0.0f;
    paint_rgb_t line = paint_mix(paint_grey(0.92f), paint_grey(0.07f), smooth(0.40f, 0.46f, lum));   // white or dark, not grey
    if (rho >= POT_TOP) {                                           // the insert follows the chamfer and the side: lit as they are
        const v3_t m = rho < POT_CHAMFER ? tilt(u, v, rho, 0.70f) : tilt(u, v, rho, 1.10f);
        line = paint_scale(line, 0.72f + 0.38f * diffuse(m));
    }
    return paint_mix(c, line, mark(k, u, v, POT_TOP + 0.02f, 0.97f, 0.075f + 0.5f / k->R));
}

// An encoder: soft-touch black rubber, a plain side, a white dot.
static paint_rgb_t encoder(const knob_t *k, float u, float v, float rho) {
    v3_t n;
    if (rho < 0.70f) n = tilt(u, v, rho, rho * 0.10f);
    else if (rho < 0.78f) n = tilt(u, v, rho, (rho - 0.70f) / 0.08f * 1.0f);
    else n = tilt(u, v, rho, 1.15f);
    paint_rgb_t c = lit_matte(paint_grey(0.12f), n, 0.32f, 1.05f, 0.07f, 10.0f);
    if (rho >= 0.78f) c = paint_scale(c, 0.85f);
    if (k->lit) c = add_rgb(c, paint_scale(k->led, 0.30f * smooth(0.82f, 1.0f, rho)));   // the LED under it, on its rim
    return paint_mix(c, paint_grey(0.92f), dot_mark(k, u, v, 0.50f, 0.075f));
}

static bool knob_shader(float x, float y, const void *ctx, paint_rgb_t *out, float *alpha) {
    const knob_t *k = (const knob_t *)ctx;
    const float u = (x - k->cx) / k->R, v = (y - k->cy) / k->R, rho = sqrtf(u * u + v * v);
    const float a = clampf((1.0f - rho) * k->R + 0.5f, 0.0f, 1.0f);
    if (a <= 0.0f) return false;
    paint_rgb_t c = k->encoder ? encoder(k, u, v, rho) : pot(k, u, v, rho);
    if (k->pressed) c = paint_scale(c, 0.80f);
    *out = c;
    *alpha = a;
    return true;
}

/* ---------------- keys and buttons ---------------- */

typedef struct {
    float cx, cy, hs;                           // pixels: the centre, half the cap's side
    float side, top, bottom, corner;            // the slopes around the top face (pixels)
    bool  pressed, lit;
    paint_rgb_t led;
} cap_t;

static bool cap_shader(float x, float y, const void *ctx, paint_rgb_t *out, float *alpha) {
    const cap_t *k = (const cap_t *)ctx;
    const float dx = x - k->cx, dy = y - k->cy;
    const float d_cap = paint_sdf_rrect(dx, dy, -k->hs, -k->hs, k->hs, k->hs, k->corner);
    const float a = clampf(0.5f - d_cap, 0.0f, 1.0f);
    if (a <= 0.0f) return false;
    const float sink = k->pressed ? S * 0.45f : 0.0f;
    const float fx0 = -k->hs + k->side, fx1 = k->hs - k->side, fy0 = -k->hs + k->top + sink, fy1 = k->hs - k->bottom + sink * 0.4f;
    const float d_face = paint_sdf_rrect(dx, dy, fx0, fy0, fx1, fy1, k->corner * 0.7f);
    // the slopes: the one whose outer edge is nearest, in its own width (the lines between them run to the corners)
    const float l = (dx + k->hs) / k->side, r = (k->hs - dx) / k->side, t = (dy + k->hs) / (k->top + sink), b = (k->hs - dy) / (k->bottom - sink * 0.4f);
    float m = l, slope = 0.78f;
    if (r < m) { m = r; slope = 0.66f; }
    if (t < m) { m = t; slope = 0.93f; }
    if (b < m) { m = b; slope = 0.54f; }
    slope *= 0.88f + 0.12f * clampf(m, 0.0f, 1.0f);
    const float face = 1.03f - 0.08f * clampf((dy - fy0) / (fy1 - fy0), 0.0f, 1.0f);
    const float on_face = clampf(0.5f - d_face, 0.0f, 1.0f);
    float shade = slope + (face - slope) * on_face;
    shade *= 0.80f + 0.20f * clampf(-d_cap / 1.5f, 0.0f, 1.0f);           // the cap's edge
    if (k->pressed) shade *= 0.90f;
    const paint_rgb_t base = paint_rgb(0.25f, 0.255f, 0.27f);
    paint_rgb_t c = paint_scale(base, shade);
    if (k->lit) {                                                     // the light through the cap: brightest over the LED, at the top
        const float hx = dx / k->hs, hy = dy / k->hs + 0.35f;
        const float hot = expf(-(hx * hx + hy * hy) * 2.2f);
        const float through = (0.50f + 0.30f * on_face + 0.35f * hot) * (0.75f + 0.25f * shade);
        c = add_rgb(paint_scale(c, 0.30f), paint_scale(k->led, through));
        const float lum = 0.3f * k->led.r + 0.59f * k->led.g + 0.11f * k->led.b;
        c = add_rgb(c, paint_grey(0.10f * hot * lum));
    }
    *out = c;
    *alpha = a;
    return true;
}

typedef struct { float cx, cy, R; bool pressed; } button_t;

static bool button_shader(float x, float y, const void *ctx, paint_rgb_t *out, float *alpha) {
    const button_t *k = (const button_t *)ctx;
    const float u = (x - k->cx) / k->R, v = (y - k->cy) / k->R, rho = sqrtf(u * u + v * v);
    const float a = clampf((1.0f - rho) * k->R + 0.5f, 0.0f, 1.0f);
    if (a <= 0.0f) return false;
    const float edge = clampf((rho - 0.68f) / 0.32f, 0.0f, 1.0f);     // a flat top, its edge rounded off (the user, 2026-12-10)
    const paint_rgb_t c = lit_matte(paint_grey(k->pressed ? 0.17f : 0.23f), tilt(u, v, rho, edge * edge * 1.15f), 0.35f, 0.95f, 0.10f, 14.0f);
    *out = c;
    *alpha = a;
    return true;
}

/* ---------------- joystick ---------------- */

typedef struct { float cx, cy, R, sx, sy, rc; bool pressed; } stick_t;

static bool stick_shader(float x, float y, const void *ctx, paint_rgb_t *out, float *alpha) {
    const stick_t *k = (const stick_t *)ctx;
    const float u = (x - k->cx) / k->R, v = (y - k->cy) / k->R, rho = sqrtf(u * u + v * v);
    const float a = clampf((1.0f - rho) * k->R + 0.5f, 0.0f, 1.0f);
    if (a <= 0.0f) return false;
    const float bezel = 0.883f;
    paint_rgb_t c;
    if (rho > bezel) {                                                // the hole's chamfer, facing the middle
        const v3_t n = tilt(-u, -v, rho, 0.75f);
        c = lit_matte(paint_grey(0.20f), n, 0.35f, 0.85f, 0.06f, 12.0f);
    } else {
        c = paint_grey(0.035f + 0.03f * rho);                         // the boot, deep in the hole
        const float sx = x - k->sx - S * 0.5f, sy = y - k->sy - S * 0.9f;  // the cap's shadow
        const float sd = sqrtf(sx * sx + sy * sy) / (k->rc + S * 1.4f);
        c = paint_scale(c, 0.55f + 0.45f * smooth(0.65f, 1.0f, sd));
    }
    const float cu = (x - k->sx) / k->rc, cv2 = (y - k->sy) / k->rc, cr = sqrtf(cu * cu + cv2 * cv2);
    const float ca = clampf((1.0f - cr) * k->rc + 0.5f, 0.0f, 1.0f);
    if (ca > 0.0f) {                                                  // the thumb cap: a rounded rim, a dish in the middle
        v3_t n;
        if (cr > 0.60f) n = tilt(cu, cv2, cr, (cr - 0.60f) / 0.40f * 1.2f);
        else n = tilt(cu, cv2, cr, -(cr / 0.60f) * 0.30f);
        paint_rgb_t cc = lit_matte(paint_grey(k->pressed ? 0.12f : 0.17f), n, 0.35f, 1.0f, 0.05f, 8.0f);
        const float ring = fabsf(cr - 0.52f) * k->rc, ring2 = fabsf(cr - 0.60f) * k->rc;
        if (ring < 0.8f) cc = paint_scale(cc, 0.75f + 0.25f * ring / 0.8f);
        if (ring2 < 0.8f) cc = paint_scale(cc, 0.80f + 0.20f * ring2 / 0.8f);
        c = paint_mix(c, cc, ca);
    }
    *out = c;
    *alpha = a;
    return true;
}

/* ---------------- the case and what does not move ---------------- */

static void slot(float x0, float y0, float x1, float y1, float w, paint_rgb_t inside) {
    paint_capsule(&cv, PX(x0), PY(y0 + 0.18f), PX(x1), PY(y1 + 0.18f), (w + 0.3f) * S, paint_grey(0.32f), 0.55f);   // the lower lip, lit
    paint_capsule(&cv, PX(x0), PY(y0), PX(x1), PY(y1), w * S, paint_grey(0.03f), 1.0f);
    paint_capsule(&cv, PX(x0), PY(y0 + 0.30f), PX(x1), PY(y1 + 0.30f), (w - 0.7f) * S, inside, 1.0f);
}

static void holes(const sim_deco_t *d) {
    const float cx = PX(d->x0), cy = PY(d->y0), r = d->w * S;
    paint_disc(&cv, cx + S * 0.25f, cy + S * 0.4f, r, paint_grey(0.0f), 0.35f);
    paint_disc(&cv, cx, cy, r, paint_grey(0.25f), 1.0f);
    paint_ring(&cv, cx, cy, r - S * 0.35f, S * 0.5f, paint_grey(0.30f), 1.0f);
    paint_disc(&cv, cx, cy, r * 0.78f, paint_grey(0.13f), 1.0f);
    paint_disc(&cv, cx, cy + S * 0.15f, r * 0.74f, paint_grey(0.17f), 1.0f);
    static const float at[3][2] = {{0.0f, -2.4f}, {-2.2f, 1.2f}, {2.2f, 1.2f}};
    for (int i = 0; i < 3; i++) {
        paint_disc(&cv, cx + at[i][0] * S, cy + (at[i][1] + 0.12f) * S, 1.05f * S, paint_grey(0.30f), 0.6f);
        paint_disc(&cv, cx + at[i][0] * S, cy + at[i][1] * S, 1.0f * S, paint_grey(0.02f), 1.0f);
    }
}

/* ---------------- the VU meter ----------------
 * As the HWV2 has it (hwv2_leds.cpp, hwv2_layout.h): six LEDs behind the frosted light pipe, green, orange, red from the bottom, lit
 * by the peak of what the engine plays (audio_out_sim_peak) with a fall of about 30 dB a second. The pipe (DECO_VU) is drawn unlit
 * with the case; its light is painted over it, again when the number of lit LEDs changes. */

// The level, frame by frame as on the board: the fall, then the peak since the last frame.
static void vu_update(Uint32 now) {
    if (!vu) return;
    const Uint32 frames = (now - vu_frame) / HWV2_VU_FRAME_MS;
    if (frames == 0) return;
    vu_frame += frames * HWV2_VU_FRAME_MS;
    vu_level *= frames > 200 ? 0.0f : powf(HWV2_VU_FALL, (float)frames);
    const int peak = audio_out_sim_peak();
    if ((float)peak > vu_level) vu_level = (float)peak;
    vu_lit = hwv2_vu_lit((int)vu_level);
    if (vu_lit != drawn_vu) dirty = true;
}

static SDL_Rect vu_box(void) {
    if (!vu) return (SDL_Rect){0, 0, 0, 0};
    const float m = vu->w * 0.5f + 5.0f;                            // the pipe and its light on the face
    const int x0 = (int)floorf(PX(fminf(vu->x0, vu->x1) - m)), x1 = (int)ceilf(PX(fmaxf(vu->x0, vu->x1) + m));
    const int y0 = (int)floorf(PY(vu->y0 - m)), y1 = (int)ceilf(PY(vu->y1 + m));
    return (SDL_Rect){x0, y0, x1 - x0, y1 - y0};
}

typedef struct {
    float cx, top, bottom, hw;                  // the pipe's inside: its axis, its ends, its half width (pixels)
    float led_y[HWV2_VU_COUNT], spread;         // each LED's place along it, how far its light goes (pixels)
    paint_rgb_t light[HWV2_VU_COUNT];           // lit: its light; off: black
} pipe_t;

// The frosted pipe lit from behind: each LED a soft patch that runs into its neighbours, the middle of the pipe the brightest.
static bool pipe_shader(float x, float y, const void *ctx, paint_rgb_t *out, float *alpha) {
    const pipe_t *p = (const pipe_t *)ctx;
    const float dx = x - p->cx, dy = y < p->top ? p->top - y : y > p->bottom ? y - p->bottom : 0.0f;
    const float a = clampf(0.5f - (sqrtf(dx * dx + dy * dy) - p->hw), 0.0f, 1.0f);
    if (a <= 0.0f) return false;
    const float across = 1.0f - 0.35f * clampf(dx / p->hw, -1.0f, 1.0f) * clampf(dx / p->hw, -1.0f, 1.0f);
    paint_rgb_t c = paint_rgb(0.16f, 0.15f, 0.15f);
    float most = 0.0f;
    for (int i = 0; i < HWV2_VU_COUNT; i++) {
        const float t = (y - p->led_y[i]) / p->spread, k = expf(-t * t) * across;
        c = add_rgb(c, paint_scale(p->light[i], k * 1.15f));
        if (k > most && (p->light[i].r + p->light[i].g + p->light[i].b) > 0.0f) most = k;
    }
    c = add_rgb(c, paint_grey(0.22f * most * most * most));          // the hot middle of a lit patch
    *out = paint_rgb(fminf(c.r, 1.0f), fminf(c.g, 1.0f), fminf(c.b, 1.0f));
    *alpha = a;
    return true;
}

static void draw_vu(void) {
    if (!vu) return;
    pipe_t p;
    p.cx = PX(vu->x0);
    p.top = PY(vu->y0 + 0.30f);                                     // as slot() draws its inside
    p.bottom = PY(vu->y1 + 0.30f);
    p.hw = (vu->w - 0.7f) * S * 0.5f;
    const float step = (vu->y1 - vu->y0) / (float)HWV2_VU_COUNT;
    p.spread = step * S * 0.48f;
    for (int i = 0; i < HWV2_VU_COUNT; i++) {                       // i from the bottom
        p.led_y[i] = PY(vu->y1 - step * ((float)i + 0.5f) + 0.30f);
        p.light[i] = i < vu_lit ? led_light(kHwv2VuColors[i]) : paint_grey(0.0f);
    }
    if (vu_lit == 0) return;                                        // (the background has it unlit)
    paint_area(&cv, p.cx - p.hw - 1.0f, p.top - p.hw - 1.0f, p.cx + p.hw + 1.0f, p.bottom + p.hw + 1.0f, pipe_shader, &p);
    for (int i = 0; i < vu_lit; i++)                                // what the pipe sheds on the face around it
        paint_glow(&cv, p.cx, p.led_y[i], p.hw, p.hw + 4.0f * S, p.light[i], 0.22f);
}

static int text_dot(float mm) { const int d = (int)lroundf(mm * S / 7.0f); return d < 1 ? 1 : d; }

static void label(float cx_mm, float y_mm, const char *s, paint_rgb_t col) {
    if (!s || !s[0]) return;
    const int dot = text_dot(1.7f);
    paint_text(&cv, (int)lroundf(PX(cx_mm)) - paint_text_w(s, dot) / 2, (int)lroundf(PY(y_mm)), dot, s, col, 0.9f);
}

/* The power button, on the case's top edge (DECO_SWITCH: its box), as the user drew it (2026-12-10): the shell's chamfered
 * cylinder stands out of the edge and melts into the rim in a curve; in it, the red push button, a chamfered cylinder too.
 * Sizes in mm from the box: 14 mm wide on HWV2. */

// Where the shell melts into the rim: a disc's lower arc, from the box's sides at the case's edge down to 3.4 mm under it.
typedef struct { float cx, cy, r, top; } scoop_t;

static bool scoop_shader(float x, float y, const void *ctx, paint_rgb_t *out, float *alpha) {
    const scoop_t *k = (const scoop_t *)ctx;
    const float dx = x - k->cx, dy = y - k->cy, d = sqrtf(dx * dx + dy * dy);
    const float a = clampf(k->r - d + 0.5f, 0.0f, 1.0f) * clampf(y - k->top + 0.5f, 0.0f, 1.0f);
    if (a <= 0.0f) return false;
    const float t = clampf((y - k->top) / (k->cy + k->r - k->top), 0.0f, 1.0f);
    paint_rgb_t c = paint_grey(0.30f - 0.08f * t);                   // the shell's curve, darker as it turns down to the face
    const float edge = (k->r - d) / S;                                // its line on the face
    if (edge < 0.30f) c = paint_scale(c, 0.45f + 0.55f * edge / 0.30f);
    *out = c;
    *alpha = a;
    return true;
}

// A chamfered cylinder seen from the side: a band, its top narrowing by `inset` over `chamfer`, shaded across as a cylinder lit from the left.
typedef struct { float l, r, top, chamfer, inset, bottom; paint_rgb_t base; } drum_t;

static bool drum_shader(float x, float y, const void *ctx, paint_rgb_t *out, float *alpha) {
    const drum_t *k = (const drum_t *)ctx;
    const float in = clampf((y - k->top) / (k->chamfer > 0.5f ? k->chamfer : 0.5f), 0.0f, 1.0f);   // 0 at the top, 1 under the chamfer
    const float inset = (1.0f - in) * k->inset;
    const float d = fmaxf(fmaxf(k->l + inset - x, x - (k->r - inset)), fmaxf(k->top - y, y - k->bottom));
    const float a = clampf(0.5f - d, 0.0f, 1.0f);
    if (a <= 0.0f) return false;
    const float u = clampf((x - k->l) / (k->r - k->l), 0.0f, 1.0f);
    float shade = 0.55f + 0.65f * expf(-(u - 0.32f) * (u - 0.32f) * 9.0f) - 0.25f * u;   // brightest left of the middle
    if (y < k->top + k->chamfer) shade *= 1.15f;                      // the chamfer faces up a little
    *out = paint_scale(k->base, shade);
    *alpha = a;
    return true;
}

// What stands above the case's edge (painted before the case): the shell's top and the button.
static void switch_behind(const sim_deco_t *d) {
    const float w = d->x1 - d->x0, edge = layout.front.y;
    const drum_t shell = {PX(d->x0), PX(d->x1), PY(edge - 1.15f), 1.0f * S, 0.65f * S, PY(edge + 1.0f), paint_grey(0.30f)};
    paint_area(&cv, shell.l - 1.0f, shell.top - 1.0f, shell.r + 1.0f, shell.bottom + 1.0f, drum_shader, &shell);
    const float bl = d->x0 + w * 0.16f, br = d->x1 - w * 0.16f;
    const drum_t button = {PX(bl), PX(br), PY(edge - 3.45f), 1.66f * S, 1.24f * S, PY(edge - 1.0f), paint_rgb(0.78f, 0.07f, 0.05f)};
    paint_area(&cv, button.l - 1.0f, button.top - 1.0f, button.r + 1.0f, button.bottom + 1.0f, drum_shader, &button);
    paint_rrect(&cv, PX(bl), PY(edge - 1.84f), PX(br), PY(edge - 1.74f), 0.0f, paint_grey(0.0f), 0.35f);   // the chamfer's line
}

// The shell's curve on the rim (painted on the case).
static void switch_on(const sim_deco_t *d) {
    const float half = (d->x1 - d->x0) * 0.5f - 0.2f, sag = 3.4f, edge = layout.front.y;
    const float r = (half * half + sag * sag) / (2.0f * sag);
    const scoop_t k = {PX((d->x0 + d->x1) * 0.5f), PY(edge + sag - r), r * S, PY(edge - 0.2f)};
    paint_area(&cv, PX(d->x0) - 1.0f, k.top - 1.0f, PX(d->x1) + 1.0f, PY(edge + sag) + 1.0f, scoop_shader, &k);
}

static void paint_background(void) {
    const sim_front_t *f = &layout.front;
    paint_clear(&cv, paint_rgb(0.075f, 0.08f, 0.09f));
    const float x0 = PX(f->x), y0 = PY(f->y), x1 = PX(f->x + f->w), y1 = PY(f->y + f->h);
    paint_shadow(&cv, x0 + S * 1.2f, y0 + S * 2.0f, x1 + S * 1.2f, y1 + S * 2.0f, f->corner * S, S * 5.0f, 0.65f);
    for (int i = 0; i < f->deco_count; i++)                            // what of the switch stands above the case's edge
        if (f->decos[i].kind == DECO_SWITCH) switch_behind(&f->decos[i]);
    paint_rrect_v(&cv, x0, y0, x1, y1, f->corner * S, paint_grey(0.23f), paint_grey(0.12f), 1.0f);
    const float in = f->inset * S;
    paint_rrect_v(&cv, x0 + in, y0 + in, x1 - in, y1 - in, f->face_corner * S, paint_rgb(0.205f, 0.21f, 0.225f), paint_rgb(0.18f, 0.185f, 0.20f), 1.0f);
    paint_rrect_line(&cv, x0 + in, y0 + in, x1 - in, y1 - in, f->face_corner * S, S * 0.35f, paint_grey(1.0f), 0.05f);
    paint_rrect_line(&cv, x0, y0, x1, y1, f->corner * S, S * 0.3f, paint_grey(1.0f), 0.06f);
    for (int i = 0; i < f->deco_count; i++) {
        const sim_deco_t *d = &f->decos[i];
        switch (d->kind) {
            case DECO_FRAME:
                paint_rrect(&cv, PX(d->x0) - S * 0.25f, PY(d->y0), PX(d->x1) + S * 0.25f, PY(d->y1) + S * 0.35f, d->w * S, paint_grey(0.30f), 0.5f);
                paint_rrect_v(&cv, PX(d->x0), PY(d->y0), PX(d->x1), PY(d->y1), d->w * S, paint_grey(0.07f), paint_grey(0.12f), 1.0f);
                break;
            case DECO_SLOT: slot(d->x0, d->y0, d->x1, d->y1, d->w, paint_grey(0.06f)); break;
            case DECO_VU: slot(d->x0, d->y0, d->x1, d->y1, d->w, paint_rgb(0.16f, 0.15f, 0.15f)); break;   // frosted, unlit (draw_vu)
            case DECO_HOLES: holes(d); break;
            case DECO_SWITCH: switch_on(d); break;
        }
    }
    if (f->sw > 0.0f) {                                                // the screen's window: a recess, the glass black
        const float sx0 = PX(f->sx), sy0 = PY(f->sy), sx1 = PX(f->sx + f->sw), sy1 = PY(f->sy + f->sh);
        paint_rrect(&cv, sx0 - S * 0.7f, sy0 - S * 0.7f, sx1 + S * 0.7f, sy1 + S * 0.9f, S * 1.6f, paint_grey(0.30f), 0.45f);
        paint_rrect(&cv, sx0 - S * 0.6f, sy0 - S * 0.6f, sx1 + S * 0.6f, sy1 + S * 0.6f, S * 1.5f, paint_grey(0.06f), 1.0f);
        paint_rrect(&cv, sx0, sy0, sx1, sy1, S * 0.8f, paint_grey(0.012f), 1.0f);
    }
    const paint_rgb_t engraved = paint_rgb(0.52f, 0.53f, 0.57f);       // what the PC keys of the round parts are
    for (int i = 0; i < layout.count; i++) {
        const sim_part_t *p = &layout.parts[i];
        char keys[40];
        if (p->kind == PART_ENCODER || p->kind == PART_ENDLESS) {
            const char *turn = input_sim_key_hint(p->ctl), *push = p->sw != NONE ? input_sim_key_hint(p->sw) : "";
            snprintf(keys, sizeof keys, "%s%s%s", turn, turn[0] && push[0] ? "  " : "", push);
            label(p->x, p->y + p->r + 1.4f, keys, engraved);
        } else if (p->kind == PART_BUTTON && p->round) label(p->x, p->y + p->r + 1.2f, input_sim_key_hint(p->ctl), engraved);
    }
}

/* ---------------- the parts ---------------- */

static bool is_down(int ctl) { return ctl != NONE && down[ctl]; }

static void draw_round(const sim_part_t *p, bool encoder, float turn) {
    const float cx = PX(p->x), cy = PY(p->y), R = p->r * S;
    const led_color_t l = SIM_CONTROLS[p->ctl].led ? leds_sim_get(p->ctl) : (led_color_t){0, 0, 0};
    const bool pressed = is_down(p->sw);
    paint_shadow(&cv, cx - R + S * 0.35f, cy - R + S * 0.7f, cx + R + S * 0.35f, cy + R + S * 0.7f, R, S * 1.6f, 0.6f);
    if (led_lit(l)) {                                               // a bright LED lights the case around (a dim one does not show)
        const paint_rgb_t light = led_light(l);
        const float lum = 0.3f * light.r + 0.59f * light.g + 0.11f * light.b, strength = 0.40f * smooth(0.40f, 0.90f, lum);
        if (strength > 0.0f) paint_glow(&cv, cx, cy, R, R + S * 6.0f, light, strength);
    }
    const knob_t k = {cx, cy, pressed ? R * 0.97f : R, turn, encoder, pressed, led_lit(l), led_light(l)};
    paint_area(&cv, cx - R - 1.0f, cy - R - 1.0f, cx + R + 1.0f, cy + R + 1.0f, knob_shader, &k);
}

static void draw_cap(const sim_part_t *p, bool lit, paint_rgb_t led, bool pressed, bool even) {
    const float cx = PX(p->x), cy = PY(p->y), hs = p->r * S;
    if (lit) paint_glow_rrect(&cv, cx - hs, cy - hs, cx + hs, cy + hs, S * 1.2f, S * 1.8f, led, 0.35f);
    const float slope = hs * (even ? 0.20f : 0.34f);
    const cap_t k = {cx, cy, hs, slope, even ? slope : hs * 0.035f, slope, S * (even ? 3.5f : 1.0f), pressed, lit, led};
    paint_area(&cv, cx - hs - 1.0f, cy - hs - 1.0f, cx + hs + 1.0f, cy + hs + 1.0f, cap_shader, &k);
}

// The legend: light on a dark cap, the LED's colour paled on a lit one, dark on a pale lit one (white, grey, yellow light).
static paint_rgb_t legend_color(bool lit, paint_rgb_t led) {
    if (!lit) return paint_rgb(0.80f, 0.81f, 0.84f);
    const float lum = 0.3f * led.r + 0.59f * led.g + 0.11f * led.b;
    return lum > 0.40f ? paint_scale(led, 0.20f) : paint_mix(led, paint_grey(1.0f), 0.6f);
}

static void draw_key(const sim_part_t *p) {
    const led_color_t l = SIM_CONTROLS[p->ctl].led ? leds_sim_get(p->ctl) : (led_color_t){0, 0, 0};
    const bool lit = led_lit(l), pressed = down[p->ctl];
    const paint_rgb_t led = led_light(l);
    draw_cap(p, lit, led, pressed, false);
    const char *key = input_sim_key_hint(p->ctl);
    const char *s = key[0] ? key : SIM_CONTROLS[p->ctl].name;
    const int dot = text_dot(key[0] ? 2.6f : 1.6f);
    const float face_mid = p->y - p->r * 0.16f + (pressed ? 0.45f : 0.0f);
    paint_text(&cv, (int)lroundf(PX(p->x)) - paint_text_w(s, dot) / 2, (int)lroundf(PY(face_mid) - 3.5f * (float)dot), dot, s, legend_color(lit, led), 0.95f);
}

static void draw_button(const sim_part_t *p) {
    const bool pressed = down[p->ctl];
    const char *key = input_sim_key_hint(p->ctl);
    if (p->round) {
        const float cx = PX(p->x), cy = PY(p->y), R = p->r * S;
        paint_shadow(&cv, cx - R + S * 0.3f, cy - R + S * 0.6f, cx + R + S * 0.3f, cy + R + S * 0.6f, R, S * 1.4f, 0.5f);
        const button_t k = {cx, cy, pressed ? R * 0.95f : R, pressed};
        paint_area(&cv, cx - R - 1.0f, cy - R - 1.0f, cx + R + 1.0f, cy + R + 1.0f, button_shader, &k);
        return;
    }
    draw_cap(p, false, paint_grey(0.0f), pressed, true);
    const float sink = pressed ? 0.3f : 0.0f, cx = PX(p->x);
    const char *name = SIM_CONTROLS[p->ctl].name;
    const paint_rgb_t ink = legend_color(false, paint_grey(0.0f));
    if (!strcmp(name, "PLAY")) {                                      // the play sign, and the PC key under it
        const float t = p->r * 0.30f * S, ty = PY(p->y - p->r * 0.18f + sink);
        paint_triangle(&cv, cx - t * 0.75f, ty - t, cx - t * 0.75f, ty + t, cx + t, ty, ink, 0.95f);
    } else {
        const int dot = text_dot(1.8f);
        paint_text(&cv, (int)lroundf(cx) - paint_text_w(name, dot) / 2, (int)lroundf(PY(p->y - p->r * 0.30f + sink)), dot, name, ink, 0.95f);
    }
    const int dot = text_dot(1.6f);
    paint_text(&cv, (int)lroundf(cx) - paint_text_w(key, dot) / 2, (int)lroundf(PY(p->y + p->r * 0.30f + sink)), dot, key, ink, 0.8f);
}

static void draw_joystick(const sim_part_t *p) {
    const float cx = PX(p->x), cy = PY(p->y), R = p->r * S, travel = p->r * 0.30f * S;
    const int vy = p->ctl2 != NONE ? val[p->ctl2] : INPUT_AXIS_CENTER;
    const float sx = cx + (float)(val[p->ctl] - INPUT_AXIS_CENTER) / (float)INPUT_AXIS_CENTER * travel;
    const float sy = cy + (float)(vy - INPUT_AXIS_CENTER) / (float)INPUT_AXIS_CENTER * travel;
    const bool pressed = is_down(p->sw);
    const stick_t k = {cx, cy, R, sx, sy, p->r * 0.40f * S * (pressed ? 0.97f : 1.0f), pressed};       // the thumb cap: 6.2 mm across on HWV2
    paint_area(&cv, cx - R - 1.0f, cy - R - 1.0f, cx + R + 1.0f, cy + R + 1.0f, stick_shader, &k);
}

static void draw_part(const sim_part_t *p) {
    switch (p->kind) {
        case PART_KEY:      draw_key(p); break;
        case PART_BUTTON:   draw_button(p); break;
        case PART_ENCODER:  draw_round(p, true, (float)angle[p->ctl] * 15.0f * PI_F / 180.0f); break;
        case PART_ENDLESS:  draw_round(p, true, ((float)angle[p->ctl] * 15.0f + 360.0f * (float)val[p->ctl] / (float)(INPUT_VALUE_MAX + 1)) * PI_F / 180.0f); break;
        case PART_KNOB:     draw_round(p, false, (-135.0f + 270.0f * (float)val[p->ctl] / (float)INPUT_VALUE_MAX) * PI_F / 180.0f); break;
        case PART_JOYSTICK: draw_joystick(p); break;
        default: break;
    }
}

// The box beside the mouse naming the part under it, with its PC keys.
typedef struct { SDL_Rect box; int dot; char name[24], keys[48]; } tip_t;

static bool tip_of(tip_t *t) {
    memset(t, 0, sizeof *t);                                        // (compared whole with the last one)
    if (hover < 0) return false;
    const sim_part_t *p = &layout.parts[hover];
    char push[16];
    snprintf(t->name, sizeof t->name, "%s", SIM_CONTROLS[p->ctl].name);
    if (p->kind == PART_JOYSTICK) { char *cut = strrchr(t->name, ' '); if (cut) *cut = 0; }   // "JOY X" -> "JOY"
    const char *turn = input_sim_key_hint(p->ctl);
    snprintf(push, sizeof push, "%s", p->sw != NONE ? input_sim_key_hint(p->sw) : "");
    if (p->kind == PART_KNOB) snprintf(t->keys, sizeof t->keys, "DRAG / WHEEL%s%s", push[0] ? "  PUSH " : "", push);
    else if (p->kind == PART_KEY || p->kind == PART_BUTTON) snprintf(t->keys, sizeof t->keys, "%s", turn);
    else snprintf(t->keys, sizeof t->keys, "%s%s%s", turn[0] ? turn : "WHEEL", push[0] ? "  PUSH " : "", push);
    const int dot = text_dot(1.9f), pad = dot * 3, line = dot * 10;
    const int wn = paint_text_w(t->name, dot), wk = paint_text_w(t->keys, dot);
    const int w = (wn > wk ? wn : wk) + 2 * pad, h = (t->keys[0] ? 2 * line : line) - dot * 2 + 2 * pad;
    int x = mouse_x + dot * 6, y = mouse_y + dot * 8;
    if (x + w > cv.w) x = mouse_x - w - dot * 2;
    if (y + h > cv.h) y = mouse_y - h - dot * 2;
    t->box = (SDL_Rect){x, y, w, h};
    t->dot = dot;
    return true;
}

static void draw_tip(const tip_t *t) {
    const int dot = t->dot, pad = dot * 3, line = dot * 10;
    const float x0 = (float)t->box.x, y0 = (float)t->box.y, x1 = x0 + (float)t->box.w, y1 = y0 + (float)t->box.h;
    paint_rrect(&cv, x0, y0, x1, y1, (float)dot * 2.0f, paint_rgb(0.05f, 0.055f, 0.065f), 0.92f);
    paint_rrect_line(&cv, x0, y0, x1, y1, (float)dot * 2.0f, 1.0f, paint_grey(0.45f), 0.8f);
    paint_text(&cv, t->box.x + pad, t->box.y + pad, dot, t->name, paint_rgb(1.0f, 0.75f, 0.24f), 1.0f);
    if (t->keys[0]) paint_text(&cv, t->box.x + pad, t->box.y + pad + line, dot, t->keys, paint_grey(0.85f), 1.0f);
}

// Under the case: what the app last did, its octave and Shift, the board's name.
static SDL_Rect status_box(void) {
    const sim_front_t *f = &layout.front;
    const int y = (int)floorf(PY(f->y + f->h + 0.5f));
    return (SDL_Rect){0, y, cv.w, cv.h - y};
}

static void draw_status(void) {
    const sim_front_t *f = &layout.front;
    const int dot = text_dot(2.0f), x = (int)lroundf(PX(f->x + 4.0f));
    int y = (int)lroundf(PY(f->y + f->h + 1.8f));
    char line[96];
    snprintf(line, sizeof line, "%s", status[0] ? status : "-");
    paint_text(&cv, x, y, dot, line, paint_rgb(1.0f, 0.75f, 0.24f), 1.0f);
    snprintf(line, sizeof line, "OCTAVE %+d    SHIFT %s", oct, shift ? "ON" : "OFF");
    paint_text(&cv, x, y + dot * 11, dot, line, shift ? paint_rgb(1.0f, 0.75f, 0.24f) : paint_grey(0.62f), 1.0f);
    const char *board = "BOARD " SIM_BOARD_NAME;
    paint_text(&cv, (int)lroundf(PX(f->x + f->w - 4.0f)) - paint_text_w(board, dot), y + dot * 11, dot, board, paint_grey(0.45f), 1.0f);
}

/* ---------------- the window ---------------- */

// The scale that fits the window, and the screen's place: it fills its glass, whatever the size (sim_window.c keeps its pixels sharp).
static void fit(int w, int h) {
    const float sw = (float)w / layout.width, sh = (float)h / layout.height;
    S = sw < sh ? sw : sh;
    OX = ((float)w - layout.width * S) * 0.5f;
    OY = ((float)h - layout.height * S) * 0.5f;
    float ax, ay, aw, ah;
    sim_screen_area(&layout, DISPLAY_WIDTH, DISPLAY_HEIGHT, &ax, &ay, &aw, &ah);
    SDL_Rect at = {0, 0, 0, 0};
    if (aw > 0.0f) {
        const float kx = aw * S / (float)DISPLAY_WIDTH, ky = ah * S / (float)DISPLAY_HEIGHT;
        const float k = kx < ky ? kx : ky;
        at.w = (int)lroundf(DISPLAY_WIDTH * k);
        at.h = (int)lroundf(DISPLAY_HEIGHT * k);
        at.x = (int)lroundf(PX(ax + aw * 0.5f)) - at.w / 2;
        at.y = (int)lroundf(PY(ay + ah * 0.5f)) - at.h / 2;
    }
    sim_window_screen_at(at);
}

/* What a part looked like when it was last painted: it is painted again (with what its light and shadow reach) only when that
 * changes. A playhead lights a few keys a step: those, not the whole board. */
typedef struct { led_color_t led; int v, v2, turn; uint8_t press, push; } look_t;

static look_t drawn[SIM_PARTS_MAX];
static char   drawn_status[96];
static tip_t  drawn_tip;
static bool   drawn_tip_on;

static look_t look_of(const sim_part_t *p) {
    look_t l;
    memset(&l, 0, sizeof l);
    if (SIM_CONTROLS[p->ctl].led) l.led = leds_sim_get(p->ctl);
    l.v = val[p->ctl];
    l.v2 = p->ctl2 != NONE ? val[p->ctl2] : 0;
    l.turn = angle[p->ctl];
    l.press = down[p->ctl];
    l.push = is_down(p->sw);
    return l;
}

// The pixels a part's painting can touch: its body, its shadow, its light.
static SDL_Rect reach_of(const sim_part_t *p) {
    const float m = p->r + 4.0f;
    const int x0 = (int)floorf(PX(p->x - m)), y0 = (int)floorf(PY(p->y - m)), x1 = (int)ceilf(PX(p->x + m)), y1 = (int)ceilf(PY(p->y + m));
    return (SDL_Rect){x0, y0, x1 - x0, y1 - y0};
}

static bool meets(const SDL_Rect *a, const SDL_Rect *b) {
    return a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h;
}

#define BOXES_MAX (SIM_PARTS_MAX + 4)

static void add_box(SDL_Rect *boxes, int *n, SDL_Rect r) {
    if (r.x < 0) { r.w += r.x; r.x = 0; }
    if (r.y < 0) { r.h += r.y; r.y = 0; }
    if (r.x + r.w > cv.w) r.w = cv.w - r.x;
    if (r.y + r.h > cv.h) r.h = cv.h - r.y;
    if (r.w > 0 && r.h > 0 && *n < BOXES_MAX) boxes[(*n)++] = r;
}

static int shot_done;

void panel_render(void) {
    if (!sim_window_is_open()) return;
    const Uint32 now = SDL_GetTicks();
    if (getenv("OLED_SIM_PANEL_SHOT") && !shot_done && now > 700) dirty = true;
    if (sim_window_board_lost()) { bg_ok = false; dirty = true; }
    static unsigned leds_rev;                                       // an LED changed with no control moving (a playhead, a blink)
    if (leds_sim_rev() != leds_rev) { leds_rev = leds_sim_rev(); dirty = true; }
    vu_update(now);
    if (!dirty || now - last_draw < 15) return;
    dirty = false; last_draw = now;
    int w, h;
    sim_window_size(&w, &h);
    if (w != cv.w || h != cv.h || !cv.px) {
        free(cv.px); free(bg);
        cv.px = (uint32_t *)malloc((size_t)w * (size_t)h * 4u);
        bg = (uint32_t *)malloc((size_t)w * (size_t)h * 4u);
        if (!cv.px || !bg) { free(cv.px); free(bg); cv.px = bg = NULL; cv.w = cv.h = 0; return; }
        cv.w = w; cv.h = h;
        bg_ok = false;
    }
    char status_now[96];
    snprintf(status_now, sizeof status_now, "%s|%d|%d", status, oct, shift);
    tip_t tip;
    const bool tip_on = tip_of(&tip);
    SDL_Rect boxes[BOXES_MAX];
    int n = 0;
    const bool all = !bg_ok;
    if (all) {                                                   // a new size: all of it
        paint_unclip(&cv);
        fit(w, h);
        paint_background();
        memcpy(bg, cv.px, (size_t)w * (size_t)h * 4u);
        bg_ok = true;
        draw_vu();
        for (int i = 0; i < layout.count; i++) draw_part(&layout.parts[i]);
        draw_status();
        if (tip_on) draw_tip(&tip);
    } else {                                                        // what changed: those boxes painted again, from the background up
        for (int i = 0; i < layout.count; i++) {
            const look_t l = look_of(&layout.parts[i]);
            if (memcmp(&l, &drawn[i], sizeof l)) add_box(boxes, &n, reach_of(&layout.parts[i]));
        }
        if (strcmp(status_now, drawn_status)) add_box(boxes, &n, status_box());
        if (vu_lit != drawn_vu) add_box(boxes, &n, vu_box());
        if (tip_on != drawn_tip_on || (tip_on && memcmp(&tip, &drawn_tip, sizeof tip))) {
            if (drawn_tip_on) add_box(boxes, &n, drawn_tip.box);
            if (tip_on) add_box(boxes, &n, tip.box);
        }
        const SDL_Rect status_at = status_box(), vu_at = vu_box();
        for (int b = 0; b < n; b++) {
            const SDL_Rect *r = &boxes[b];
            for (int y = r->y; y < r->y + r->h; y++) memcpy(cv.px + (size_t)y * (size_t)w + (size_t)r->x, bg + (size_t)y * (size_t)w + (size_t)r->x, (size_t)r->w * 4u);
            paint_clip(&cv, r->x, r->y, r->x + r->w, r->y + r->h);
            if (meets(r, &vu_at)) draw_vu();
            for (int i = 0; i < layout.count; i++) {
                const SDL_Rect reach = reach_of(&layout.parts[i]);
                if (meets(r, &reach)) draw_part(&layout.parts[i]);
            }
            if (meets(r, &status_at)) draw_status();
            if (tip_on && meets(r, &tip.box)) draw_tip(&tip);
        }
        paint_unclip(&cv);
    }
    const char *shot = getenv("OLED_SIM_PANEL_SHOT");                 // debugging aid: save the window's picture (the board and its screen) as a BMP
    const bool shoot = shot && !shot_done && SDL_GetTicks() > 700;
    if (!all && n == 0 && !shoot) return;                           // (nothing that shows changed)
    for (int i = 0; i < layout.count; i++) drawn[i] = look_of(&layout.parts[i]);
    snprintf(drawn_status, sizeof drawn_status, "%s", status_now);
    drawn_vu = vu_lit;
    drawn_tip = tip;
    drawn_tip_on = tip_on;
    sim_window_board(cv.px, w, h, boxes, n);
    if (shoot) {
        if (!sim_window_save(shot)) fprintf(stderr, "panel: could not save %s\n", shot);
        shot_done = 1;
    }
    sim_window_present();
}

void panel_open(void) {
    if (sim_window_is_open()) return;
    panel_layout();
    light_init();
    int room_w, room_h;
    if (!sim_window_room(&room_w, &room_h)) return;
    // The first size: the largest at which the screen shows at whole pixels (2, 3 ... a pixel, the crispest) and the board fits the
    // monitor. Resized, the screen follows the window at any size.
    float ax, ay, aw, ah, s = 0.0f;
    sim_screen_area(&layout, DISPLAY_WIDTH, DISPLAY_HEIGHT, &ax, &ay, &aw, &ah);
    const char *size = getenv("OLED_SIM_WINDOW");                    // "<w>x<h>": a size of one's own (the screenshots)
    int w = 0, h = 0;
    if (size && sscanf(size, "%dx%d", &w, &h) == 2 && w > 0 && h > 0) {
    } else {
        if (aw > 0.0f) {
            const float per = (float)DISPLAY_WIDTH / aw > (float)DISPLAY_HEIGHT / ah ? (float)DISPLAY_WIDTH / aw : (float)DISPLAY_HEIGHT / ah;
            for (int k = 2; layout.width * per * (float)k <= (float)room_w && layout.height * per * (float)k <= (float)room_h; k++) s = per * (float)k;
        }
        if (s <= 0.0f) { const float a = (float)room_w / layout.width, b = (float)room_h / layout.height; s = (a < b ? a : b) * 0.9f; }
        w = (int)ceilf(layout.width * s);
        h = (int)ceilf(layout.height * s);
    }
    if (!sim_window_open("Simulator - board " SIM_BOARD_NAME, w, h, DISPLAY_WIDTH, DISPLAY_HEIGHT)) return;
    dirty = true;
    last_draw = SDL_GetTicks() - 1000;
    panel_render();                                                 // the board at once, before the first frame of the screen
}

void panel_redraw(void) { bg_ok = false; dirty = true; }

int panel_owns_window(Uint32 id) { return sim_window_is_open() && sim_window_id() == id; }

void panel_track(int ctl, input_kind_t kind, int value) {
    if (ctl < 0 || ctl >= SIM_CONTROL_COUNT) return;
    switch (kind) {
        case IN_PRESS:   down[ctl] = true; break;
        case IN_RELEASE: down[ctl] = false; break;
        case IN_DELTA:   angle[ctl] += value; break;
        case IN_VALUE:   val[ctl] = value; break;
        default: break;
    }
    dirty = true;
}

void panel_set_status(const char *s, int octave, int sh) {
    if (strcmp(status, s) || oct != octave || shift != sh) dirty = true;
    snprintf(status, sizeof status, "%s", s);
    oct = octave; shift = sh;
}

/* ---------------- the mouse ---------------- */

// The part under a point of the window (its pixels): a key or a square button by its cap, a round part by its body (a knob with a
// little room around it, it is small).
static int hit(int x, int y) {
    const float mx = ((float)x + 0.5f - OX) / S, my = ((float)y + 0.5f - OY) / S;
    for (int i = layout.count - 1; i >= 0; i--) {
        const sim_part_t *p = &layout.parts[i];
        const float dx = mx - p->x, dy = my - p->y;
        if (p->kind == PART_KEY || (p->kind == PART_BUTTON && !p->round)) { if (fabsf(dx) <= p->r && fabsf(dy) <= p->r) return i; continue; }
        const float r = p->r + (p->kind == PART_KNOB ? 1.5f : 0.5f);
        if (dx * dx + dy * dy <= r * r) return i;
    }
    return -1;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static int held = NONE, held_right = NONE;   // the controls the left / the right mouse button holds down
static int drag = -1, drag_y0, drag_v0;      // knob or endless pot being dragged: where the drag started, the knob's value then
static int drag_sent;                        // endless pot: the steps the drag has reported
static int drag_joy = -1;                    // joystick being dragged

#define DRAG_PER_STEP 6                      // pixels of drag for one step of an endless pot

static void joy_from_mouse(const sim_part_t *p, int x, int y, panel_emit_fn emit) {
    const float R = p->r * S;
    const int jx = clampi(INPUT_AXIS_CENTER + (int)(((float)x - PX(p->x)) * (float)INPUT_AXIS_CENTER / R), 0, INPUT_VALUE_MAX);
    const int jy = clampi(INPUT_AXIS_CENTER + (int)(((float)y - PY(p->y)) * (float)INPUT_AXIS_CENTER / R), 0, INPUT_VALUE_MAX);
    if (jx != val[p->ctl]) emit(p->ctl, IN_VALUE, jx);
    if (p->ctl2 != NONE && jy != val[p->ctl2]) emit(p->ctl2, IN_VALUE, jy);
}

void panel_handle_event(const SDL_Event *ev, panel_emit_fn emit) {
    switch (ev->type) {
        case SDL_MOUSEBUTTONDOWN: {
            int bx, by;
            sim_window_to_pixels(ev->button.x, ev->button.y, &bx, &by);
            const int i = hit(bx, by);
            if (i < 0) break;
            const sim_part_t *p = &layout.parts[i];
            if (ev->button.button == SDL_BUTTON_RIGHT) {            // the push of a round part
                if (p->sw != NONE && held_right == NONE) { held_right = p->sw; emit(p->sw, IN_PRESS, 0); }
                break;
            }
            if (ev->button.button != SDL_BUTTON_LEFT) break;
            switch (p->kind) {
                case PART_KNOB:
                case PART_ENDLESS:  drag = i; drag_y0 = by; drag_v0 = val[p->ctl]; drag_sent = 0; break;
                case PART_JOYSTICK: drag_joy = i; joy_from_mouse(p, bx, by, emit); break;
                case PART_ENCODER:  if (p->sw != NONE && held == NONE) { held = p->sw; emit(p->sw, IN_PRESS, 0); } break;
                default:            if (held == NONE) { held = p->ctl; emit(p->ctl, IN_PRESS, 0); } break;
            }
            break;
        }
        case SDL_MOUSEMOTION: {
            int bx, by;
            sim_window_to_pixels(ev->motion.x, ev->motion.y, &bx, &by);
            mouse_x = bx; mouse_y = by;
            const int over = drag >= 0 ? drag : drag_joy >= 0 ? drag_joy : hit(bx, by);
            if (over != hover || over >= 0) { hover = over; dirty = true; }   // (the box follows the mouse)
            if (drag >= 0) {
                const sim_part_t *p = &layout.parts[drag];
                const int moved = drag_y0 - by;
                if (p->kind == PART_KNOB) {
                    const int v = clampi(drag_v0 + moved * 6, 0, INPUT_VALUE_MAX);
                    if (v != val[p->ctl]) emit(p->ctl, IN_VALUE, v);
                } else if (moved / DRAG_PER_STEP != drag_sent) {
                    const int steps = moved / DRAG_PER_STEP - drag_sent;
                    drag_sent += steps;
                    emit(p->ctl, IN_DELTA, steps);
                }
            } else if (drag_joy >= 0) joy_from_mouse(&layout.parts[drag_joy], bx, by, emit);
            break;
        }
        case SDL_MOUSEBUTTONUP:
            if (ev->button.button == SDL_BUTTON_RIGHT) {
                if (held_right != NONE) { emit(held_right, IN_RELEASE, 0); held_right = NONE; }
                break;
            }
            if (ev->button.button != SDL_BUTTON_LEFT) break;
            if (held != NONE) { emit(held, IN_RELEASE, 0); held = NONE; }
            if (drag_joy >= 0) {                                  // the stick springs back
                const sim_part_t *p = &layout.parts[drag_joy];
                emit(p->ctl, IN_VALUE, INPUT_AXIS_CENTER);
                if (p->ctl2 != NONE) emit(p->ctl2, IN_VALUE, INPUT_AXIS_CENTER);
            }
            drag = drag_joy = -1;
            break;
        case SDL_MOUSEWHEEL: {
            int mx, my;
            SDL_GetMouseState(&mx, &my);
            sim_window_to_pixels(mx, my, &mx, &my);
            const int i = hit(mx, my);
            if (i < 0) break;
            const sim_part_t *p = &layout.parts[i];
            const int d = ev->wheel.y * (ev->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1);
            if (p->kind == PART_ENCODER || p->kind == PART_ENDLESS) emit(p->ctl, IN_DELTA, d);
            else if (p->kind == PART_KNOB) { const int v = clampi(val[p->ctl] + d * 24, 0, INPUT_VALUE_MAX); if (v != val[p->ctl]) emit(p->ctl, IN_VALUE, v); }
            break;
        }
        case SDL_WINDOWEVENT:
            if (ev->window.event == SDL_WINDOWEVENT_LEAVE && hover >= 0) { hover = -1; dirty = true; }
            break;
        default: break;
    }
}
#endif // PLATFORM_SIM
