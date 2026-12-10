// The simulator's software painter (sim_paint.h).
#include "boards/desktop/sim_paint.h"
#include <math.h>
#include <string.h>

static inline float clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
static inline float cover(float d) { return clamp01(0.5f - d); }        // a pixel's coverage at a signed distance d from an edge

static inline uint32_t pack(paint_rgb_t c) {
    const uint32_t r = (uint32_t)(clamp01(c.r) * 255.0f + 0.5f), g = (uint32_t)(clamp01(c.g) * 255.0f + 0.5f), b = (uint32_t)(clamp01(c.b) * 255.0f + 0.5f);
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

static inline paint_rgb_t unpack(uint32_t p) {
    paint_rgb_t c = {(float)((p >> 16) & 255) / 255.0f, (float)((p >> 8) & 255) / 255.0f, (float)(p & 255) / 255.0f};
    return c;
}

static inline void blend(uint32_t *p, paint_rgb_t c, float a) {
    if (a <= 0.0f) return;
    if (a >= 1.0f) { *p = pack(c); return; }
    *p = pack(paint_mix(unpack(*p), c, a));
}

static inline void add_light(uint32_t *p, paint_rgb_t c, float k) {
    if (k <= 0.0f) return;
    const paint_rgb_t d = unpack(*p);
    *p = pack(paint_rgb(d.r + c.r * k, d.g + c.g * k, d.b + c.b * k));
}

// The whole pixels of a box, clipped to the canvas.
typedef struct { int x0, y0, x1, y1; } box_t;

static bool clip(const paint_canvas_t *c, float x0, float y0, float x1, float y1, box_t *b) {
    b->x0 = (int)floorf(x0); b->y0 = (int)floorf(y0);
    b->x1 = (int)ceilf(x1);  b->y1 = (int)ceilf(y1);
    if (b->x0 < c->cx0) b->x0 = c->cx0;
    if (b->y0 < c->cy0) b->y0 = c->cy0;
    if (b->x1 > c->cx1) b->x1 = c->cx1;
    if (b->y1 > c->cy1) b->y1 = c->cy1;
    return b->x0 < b->x1 && b->y0 < b->y1;
}

void paint_clip(paint_canvas_t *c, int x0, int y0, int x1, int y1) {
    c->cx0 = x0 < 0 ? 0 : x0;
    c->cy0 = y0 < 0 ? 0 : y0;
    c->cx1 = x1 > c->w ? c->w : x1;
    c->cy1 = y1 > c->h ? c->h : y1;
}

void paint_unclip(paint_canvas_t *c) { paint_clip(c, 0, 0, c->w, c->h); }

void paint_clear(paint_canvas_t *c, paint_rgb_t color) {
    const uint32_t v = pack(color);
    for (int y = c->cy0; y < c->cy1; y++)
        for (int x = c->cx0; x < c->cx1; x++) c->px[(size_t)y * (size_t)c->w + (size_t)x] = v;
}

void paint_area(paint_canvas_t *c, float x0, float y0, float x1, float y1, paint_shader_fn fn, const void *ctx) {
    box_t b;
    if (!clip(c, x0, y0, x1, y1, &b)) return;
    for (int y = b.y0; y < b.y1; y++) {
        uint32_t *row = c->px + (size_t)y * (size_t)c->w;
        for (int x = b.x0; x < b.x1; x++) {
            paint_rgb_t col;
            float a;
            if (fn((float)x + 0.5f, (float)y + 0.5f, ctx, &col, &a)) blend(&row[x], col, a);
        }
    }
}

float paint_sdf_rrect(float x, float y, float x0, float y0, float x1, float y1, float radius) {
    const float hw = (x1 - x0) * 0.5f, hh = (y1 - y0) * 0.5f;
    if (radius > hw) radius = hw;
    if (radius > hh) radius = hh;
    const float qx = fabsf(x - (x0 + hw)) - (hw - radius), qy = fabsf(y - (y0 + hh)) - (hh - radius);
    const float ox = qx > 0.0f ? qx : 0.0f, oy = qy > 0.0f ? qy : 0.0f;
    const float inside = qx > qy ? qx : qy;
    return sqrtf(ox * ox + oy * oy) + (inside < 0.0f ? inside : 0.0f) - radius;
}

void paint_rrect_v(paint_canvas_t *c, float x0, float y0, float x1, float y1, float radius, paint_rgb_t top, paint_rgb_t bottom, float alpha) {
    box_t b;
    if (!clip(c, x0 - 1.0f, y0 - 1.0f, x1 + 1.0f, y1 + 1.0f, &b)) return;
    const float span = y1 - y0 > 0.0f ? y1 - y0 : 1.0f;
    for (int y = b.y0; y < b.y1; y++) {
        const float py = (float)y + 0.5f;
        const paint_rgb_t col = paint_mix(top, bottom, clamp01((py - y0) / span));
        uint32_t *row = c->px + (size_t)y * (size_t)c->w;
        for (int x = b.x0; x < b.x1; x++) {
            const float a = cover(paint_sdf_rrect((float)x + 0.5f, py, x0, y0, x1, y1, radius)) * alpha;
            blend(&row[x], col, a);
        }
    }
}

void paint_rrect(paint_canvas_t *c, float x0, float y0, float x1, float y1, float radius, paint_rgb_t color, float alpha) {
    paint_rrect_v(c, x0, y0, x1, y1, radius, color, color, alpha);
}

void paint_rrect_line(paint_canvas_t *c, float x0, float y0, float x1, float y1, float radius, float width, paint_rgb_t color, float alpha) {
    box_t b;
    if (!clip(c, x0 - 1.0f, y0 - 1.0f, x1 + 1.0f, y1 + 1.0f, &b)) return;
    for (int y = b.y0; y < b.y1; y++) {
        uint32_t *row = c->px + (size_t)y * (size_t)c->w;
        for (int x = b.x0; x < b.x1; x++) {
            const float d = paint_sdf_rrect((float)x + 0.5f, (float)y + 0.5f, x0, y0, x1, y1, radius);
            const float a = cover(d) * cover(-d - width) * alpha;
            blend(&row[x], color, a);
        }
    }
}

void paint_disc(paint_canvas_t *c, float cx, float cy, float r, paint_rgb_t color, float alpha) {
    box_t b;
    if (!clip(c, cx - r - 1.0f, cy - r - 1.0f, cx + r + 1.0f, cy + r + 1.0f, &b)) return;
    for (int y = b.y0; y < b.y1; y++) {
        const float dy = (float)y + 0.5f - cy;
        uint32_t *row = c->px + (size_t)y * (size_t)c->w;
        for (int x = b.x0; x < b.x1; x++) {
            const float dx = (float)x + 0.5f - cx;
            blend(&row[x], color, cover(sqrtf(dx * dx + dy * dy) - r) * alpha);
        }
    }
}

void paint_ring(paint_canvas_t *c, float cx, float cy, float r, float width, paint_rgb_t color, float alpha) {
    const float R = r + width * 0.5f + 1.0f;
    box_t b;
    if (!clip(c, cx - R, cy - R, cx + R, cy + R, &b)) return;
    for (int y = b.y0; y < b.y1; y++) {
        const float dy = (float)y + 0.5f - cy;
        uint32_t *row = c->px + (size_t)y * (size_t)c->w;
        for (int x = b.x0; x < b.x1; x++) {
            const float dx = (float)x + 0.5f - cx;
            blend(&row[x], color, cover(fabsf(sqrtf(dx * dx + dy * dy) - r) - width * 0.5f) * alpha);
        }
    }
}

static float seg_dist(float px, float py, float x0, float y0, float x1, float y1) {
    const float vx = x1 - x0, vy = y1 - y0, wx = px - x0, wy = py - y0;
    const float len2 = vx * vx + vy * vy;
    const float t = len2 > 0.0f ? clamp01((wx * vx + wy * vy) / len2) : 0.0f;
    const float dx = wx - vx * t, dy = wy - vy * t;
    return sqrtf(dx * dx + dy * dy);
}

void paint_capsule(paint_canvas_t *c, float x0, float y0, float x1, float y1, float width, paint_rgb_t color, float alpha) {
    const float h = width * 0.5f;
    box_t b;
    if (!clip(c, fminf(x0, x1) - h - 1.0f, fminf(y0, y1) - h - 1.0f, fmaxf(x0, x1) + h + 1.0f, fmaxf(y0, y1) + h + 1.0f, &b)) return;
    for (int y = b.y0; y < b.y1; y++) {
        uint32_t *row = c->px + (size_t)y * (size_t)c->w;
        for (int x = b.x0; x < b.x1; x++)
            blend(&row[x], color, cover(seg_dist((float)x + 0.5f, (float)y + 0.5f, x0, y0, x1, y1) - h) * alpha);
    }
}

static float edge(float px, float py, float ax, float ay, float bx, float by) {   // signed distance to the line a -> b (positive: its right)
    const float vx = bx - ax, vy = by - ay, len = sqrtf(vx * vx + vy * vy);
    return len > 0.0f ? ((px - ax) * vy - (py - ay) * vx) / len : 0.0f;
}

void paint_triangle(paint_canvas_t *c, float ax, float ay, float bx, float by, float cx, float cy, paint_rgb_t color, float alpha) {
    if (edge(cx, cy, ax, ay, bx, by) < 0.0f) { const float tx = bx, ty = by; bx = cx; by = cy; cx = tx; cy = ty; }   // c on the right of a -> b
    box_t b;
    if (!clip(c, fminf(ax, fminf(bx, cx)) - 1.0f, fminf(ay, fminf(by, cy)) - 1.0f, fmaxf(ax, fmaxf(bx, cx)) + 1.0f, fmaxf(ay, fmaxf(by, cy)) + 1.0f, &b)) return;
    for (int y = b.y0; y < b.y1; y++) {
        uint32_t *row = c->px + (size_t)y * (size_t)c->w;
        for (int x = b.x0; x < b.x1; x++) {
            const float px = (float)x + 0.5f, py = (float)y + 0.5f;
            const float d = fmaxf(-edge(px, py, ax, ay, bx, by), fmaxf(-edge(px, py, bx, by, cx, cy), -edge(px, py, cx, cy, ax, ay)));
            blend(&row[x], color, cover(d) * alpha);
        }
    }
}

static inline float smooth_fall(float t) { t = clamp01(t); t = 1.0f - t; return t * t * (3.0f - 2.0f * t); }

void paint_glow(paint_canvas_t *c, float cx, float cy, float r0, float r1, paint_rgb_t color, float strength) {
    box_t b;
    if (r1 <= r0 || !clip(c, cx - r1, cy - r1, cx + r1, cy + r1, &b)) return;
    for (int y = b.y0; y < b.y1; y++) {
        const float dy = (float)y + 0.5f - cy;
        uint32_t *row = c->px + (size_t)y * (size_t)c->w;
        for (int x = b.x0; x < b.x1; x++) {
            const float dx = (float)x + 0.5f - cx, d = sqrtf(dx * dx + dy * dy);
            if (d >= r1) continue;
            const float k = d <= r0 ? 1.0f : smooth_fall((d - r0) / (r1 - r0));
            add_light(&row[x], color, k * k * strength);
        }
    }
}

void paint_glow_rrect(paint_canvas_t *c, float x0, float y0, float x1, float y1, float radius, float spread, paint_rgb_t color, float strength) {
    box_t b;
    if (spread <= 0.0f || !clip(c, x0 - spread, y0 - spread, x1 + spread, y1 + spread, &b)) return;
    for (int y = b.y0; y < b.y1; y++) {
        uint32_t *row = c->px + (size_t)y * (size_t)c->w;
        for (int x = b.x0; x < b.x1; x++) {
            const float d = paint_sdf_rrect((float)x + 0.5f, (float)y + 0.5f, x0, y0, x1, y1, radius);
            if (d >= spread) continue;
            const float k = d <= 0.0f ? 1.0f : smooth_fall(d / spread);
            add_light(&row[x], color, k * k * strength);
        }
    }
}

void paint_shadow(paint_canvas_t *c, float x0, float y0, float x1, float y1, float radius, float blur, float strength) {
    box_t b;
    if (blur < 0.5f) blur = 0.5f;
    if (!clip(c, x0 - blur, y0 - blur, x1 + blur, y1 + blur, &b)) return;
    const paint_rgb_t black = {0.0f, 0.0f, 0.0f};
    for (int y = b.y0; y < b.y1; y++) {
        uint32_t *row = c->px + (size_t)y * (size_t)c->w;
        for (int x = b.x0; x < b.x1; x++) {
            const float d = paint_sdf_rrect((float)x + 0.5f, (float)y + 0.5f, x0, y0, x1, y1, radius);
            const float k = smooth_fall((d + blur * 0.5f) / (blur * 1.5f));
            blend(&row[x], black, k * strength);
        }
    }
}

/* ---------------- text ---------------- */

// Classic 5x7 font, ASCII 0x20..0x60 (upper case only), one byte per column, bit 0 = top row.
static const unsigned char font5x7[65][5] = {
    {0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x5F,0x00,0x00},{0x00,0x07,0x00,0x07,0x00},{0x14,0x7F,0x14,0x7F,0x14},{0x24,0x2A,0x7F,0x2A,0x12},
    {0x23,0x13,0x08,0x64,0x62},{0x36,0x49,0x56,0x20,0x50},{0x00,0x08,0x07,0x03,0x00},{0x00,0x1C,0x22,0x41,0x00},{0x00,0x41,0x22,0x1C,0x00},
    {0x2A,0x1C,0x7F,0x1C,0x2A},{0x08,0x08,0x3E,0x08,0x08},{0x00,0x80,0x70,0x30,0x00},{0x08,0x08,0x08,0x08,0x08},{0x00,0x00,0x60,0x60,0x00},
    {0x20,0x10,0x08,0x04,0x02},{0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},{0x72,0x49,0x49,0x49,0x46},{0x21,0x41,0x49,0x4D,0x33},
    {0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x31},{0x41,0x21,0x11,0x09,0x07},{0x36,0x49,0x49,0x49,0x36},
    {0x46,0x49,0x49,0x29,0x1E},{0x00,0x00,0x14,0x00,0x00},{0x00,0x40,0x34,0x00,0x00},{0x00,0x08,0x14,0x22,0x41},{0x14,0x14,0x14,0x14,0x14},
    {0x00,0x41,0x22,0x14,0x08},{0x02,0x01,0x59,0x09,0x06},{0x3E,0x41,0x5D,0x59,0x4E},{0x7C,0x12,0x11,0x12,0x7C},{0x7F,0x49,0x49,0x49,0x36},
    {0x3E,0x41,0x41,0x41,0x22},{0x7F,0x41,0x41,0x41,0x3E},{0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x09,0x01},{0x3E,0x41,0x41,0x51,0x73},
    {0x7F,0x08,0x08,0x08,0x7F},{0x00,0x41,0x7F,0x41,0x00},{0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},
    {0x7F,0x02,0x1C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},{0x7F,0x09,0x09,0x09,0x06},{0x3E,0x41,0x51,0x21,0x5E},
    {0x7F,0x09,0x19,0x29,0x46},{0x26,0x49,0x49,0x49,0x32},{0x03,0x01,0x7F,0x01,0x03},{0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},
    {0x3F,0x40,0x38,0x40,0x3F},{0x63,0x14,0x08,0x14,0x63},{0x03,0x04,0x78,0x04,0x03},{0x61,0x59,0x49,0x4D,0x43},
    {0x00,0x7F,0x41,0x41,0x00},{0x02,0x04,0x08,0x10,0x20},{0x00,0x41,0x41,0x7F,0x00},{0x04,0x02,0x01,0x02,0x04},{0x40,0x40,0x40,0x40,0x40},
    {0x00,0x01,0x02,0x04,0x00},
};
static const unsigned char glyph_u_grave[5] = {0x3C,0x41,0x42,0x20,0x7C};       // (the AZERTY key right of M)
static const unsigned char glyph_unknown[5] = {0x02,0x01,0x59,0x09,0x06};       // '?'

// The glyph of the character at *s, and the bytes it takes.
static const unsigned char *glyph(const char *s, int *len) {
    const unsigned char c = (unsigned char)s[0];
    *len = 1;
    if (c < 0x80) {
        int k = c >= 'a' && c <= 'z' ? c - 32 : c == '{' ? '(' : c == '}' ? ')' : c == '|' ? '!' : c == '~' ? '-' : c;
        return k >= 0x20 && k <= 0x60 ? font5x7[k - 0x20] : glyph_unknown;
    }
    int n = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
    for (int i = 1; i < n; i++) if (!s[i]) { n = i; break; }
    *len = n;
    if (n == 2 && c == 0xC3 && ((unsigned char)s[1] == 0xB9 || (unsigned char)s[1] == 0x99)) return glyph_u_grave;   // u / U grave
    return glyph_unknown;
}

int paint_text_w(const char *s, int dot) {
    int n = 0, len;
    for (; *s; s += len, n++) (void)glyph(s, &len);
    return n > 0 ? n * 6 * dot - dot : 0;
}

void paint_text(paint_canvas_t *c, int x, int y, int dot, const char *s, paint_rgb_t color, float alpha) {
    const uint32_t v = pack(color);
    int len;
    for (; *s; s += len, x += 6 * dot) {
        const unsigned char *g = glyph(s, &len);
        for (int col = 0; col < 5; col++)
            for (int row = 0; row < 8; row++) {
                if (!(g[col] & (1 << row))) continue;
                for (int yy = y + row * dot; yy < y + (row + 1) * dot; yy++) {
                    if (yy < c->cy0 || yy >= c->cy1) continue;
                    for (int xx = x + col * dot; xx < x + (col + 1) * dot; xx++) {
                        if (xx < c->cx0 || xx >= c->cx1) continue;
                        uint32_t *p = &c->px[(size_t)yy * (size_t)c->w + (size_t)xx];
                        if (alpha >= 1.0f) *p = v; else blend(p, color, alpha);
                    }
                }
            }
    }
}
