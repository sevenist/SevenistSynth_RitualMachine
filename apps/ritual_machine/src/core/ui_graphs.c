// The pictures that fill the graph box: each one only needs the display, a rectangle and the values to show.
#include "core/ui_internal.h"
#include "core/dx7_algos.h"
#include "core/ui_theme.h"
#include "core/audio.h"
#include <math.h>
#include <stdio.h>

// A simple waveform at phase ph (0..1), -1..1.
static float wave_at(int wave, float ph, float pulse_width) {
    switch (wave) {
        case WAVE_SINE:     return sinf(2 * PI_F * ph);
        case WAVE_PULSE:    return ph < pulse_width ? 1.0f : -1.0f;
        case WAVE_SAW_DOWN: return 1.0f - 2.0f * ph;
        case WAVE_SAW_UP:   return 2.0f * ph - 1.0f;
        default:            return 4.0f * fabsf(ph - 0.5f) - 1.0f;       // WAVE_TRIANGLE
    }
}

// `cycles` periods of the selected waveform (the style's wave_cycles).
void draw_wave(u8g2_t *g, gui_rect_t box, int wave, float pulse_width, float cycles) {
    const int cy = box.y + box.h / 2, amp = box.h / 2 - 3;
    uint32_t noise = 12345;
    int px = 0, py = 0;
    for (int i = 0; i < box.w - 2; i++) {
        float ph = fmodf((float)i * cycles / (float)(box.w - 2), 1.0f), v;
        switch (wave) {
            case WAVE_SINE: case WAVE_PULSE: case WAVE_SAW_DOWN: case WAVE_SAW_UP: case WAVE_TRIANGLE: v = wave_at(wave, ph, pulse_width); break;
            default: noise = noise * 1664525u + 1013904223u; v = ((noise >> 16) & 0xFF) / 127.5f - 1.0f; break;
        }
        int x = box.x + 1 + i, y = cy - (int)(v * amp);
        if (i > 0) u8g2_DrawLine(g, px, py, x, y);
        px = x; py = y;
    }
}

// The rendered oscillators: the Mutable Instruments models (src 0, rack Wav >= OC_FIRST_MI, audio_osc_preview) and the engines (src 1,
// OC_FIRST_ENGINE.., audio_engine_preview), rendered by the engine itself and kept until one of their values changes (one 2 KB buffer for
// both: one picture is shown at a time). Scaled to fill the box: the levels of the models and engines differ, the picture is the shape
// (silence stays flat). A wave shows `cycles` of its picture's period (the last ones rendered); a decay the peak of each pixel column's
// slice of the 4096 samples rendered (~90 ms at 44.1 kHz); noise, pulses or a slow pattern each column's span (min .. max).
// Without an engine (ui_dump, the UI tests) the name.
static void draw_rendered(u8g2_t *g, gui_rect_t box, int src, int model, float timbre, float morph, float harm, float cycles, const char *name) {
    enum { P = 64, N = 1024 };                                                    // period of the rendered pitch (689 Hz at 44.1 kHz), samples (2 KB)
    static int16_t buf[N];
    static int kind = -1, periods = 1, c_src = -1, c_model = -1;
    static float c_t, c_m, c_h;
    if (src != c_src || model != c_model || timbre != c_t || morph != c_m || harm != c_h) {
        periods = 1;
        kind = src ? audio_engine_preview(model, timbre, morph, P, buf, N, &periods) : audio_osc_preview(model, timbre, morph, harm, P, buf, N);
        c_src = src; c_model = model; c_t = timbre; c_m = morph; c_h = harm;
    }
    if (kind <= 0) { gui_draw_text_centered(g, box, name); return; }
    const int cy = box.y + box.h / 2, amp = box.h / 2 - 3, w = box.w - 2;
    int span = N;
    if (kind == 1) {
        span = (int)(cycles * (float)(P * (periods > 0 ? periods : 1)));
        if (span < 2) span = 2;
        if (span > N) span = N;
    }
    int pk = 0;                                                                   // the peak of what is shown: the scale
    for (int i = N - span; i < N; i++) { const int a = buf[i] < 0 ? -buf[i] : buf[i]; if (a > pk) pk = a; }
    const int den = pk >= 64 ? pk : 32768;
    if (kind == 2 || kind == 3) {
        for (int x = 0; x < w; x++) {
            int lo = 0, hi = 0;
            for (int i = x * N / w; i < (x + 1) * N / w; i++) { if (buf[i] < lo) lo = buf[i]; if (buf[i] > hi) hi = buf[i]; }
            if (kind == 2) { hi = hi > -lo ? hi : -lo; lo = -hi; }                // (a decay: symmetric, its envelope)
            const int y0 = cy - hi * amp / den, y1 = cy - lo * amp / den;
            u8g2_DrawVLine(g, box.x + 1 + x, y0, y1 - y0 + 1);
        }
        return;
    }
    int px = 0, py = 0;
    for (int i = 0; i < w; i++) {
        const int x = box.x + 1 + i, y = cy - buf[N - span + i * span / w] * amp / den;
        if (i > 0) u8g2_DrawLine(g, px, py, x, y);
        px = x; py = y;
    }
}

void draw_mi_preview(u8g2_t *g, gui_rect_t box, int model, float timbre, float morph, float harm, float cycles, const char *name) {
    draw_rendered(g, box, 0, model, timbre, morph, harm, cycles, name);
}

void draw_engine_preview(u8g2_t *g, gui_rect_t box, int engine, float timbre, float morph, float cycles, const char *name) {
    draw_rendered(g, box, 1, engine, timbre, morph, 0.0f, cycles, name);
}

// The oscillator live: its last 1024 samples (23 ms) from the engine's scope tap. Its period is found in them (YIN's difference
// function on the newest 256: the first lag whose normalised difference dips under 0.15, else the deepest dip if it is under 0.4; at
// most 768 samples, 57 Hz), then `cycles` periods are drawn from the rising zero crossing before a period's peak, the same point of
// the wave every frame: a steady wave stands still. When they and a period before them to trigger in do not fit in the 1024 samples
// (a low note), the last period is drawn repeated. Without a period (noise, dust, a note under 57 Hz) the span (min .. max) of each
// column of the 1024 samples. Scaled to fill the box, as the rendered pictures. False when it is silent: the caller draws those.
bool draw_osc_scope(u8g2_t *g, gui_rect_t box, int rack_id, float cycles) {
    enum { N = 1024, W = 128, TMAX = 768 };                                       // samples; terms of the difference (every other one); lags
    static int16_t x[N];
    audio_osc_scope(rack_id, x, N);
    int pk = 0;
    for (int i = 0; i < N; i++) { const int a = x[i] < 0 ? -x[i] : x[i]; if (a > pk) pk = a; }
    if (pk < 64) return false;
    int period = 0, best_t = 0;
    float run = 0.0f, best = 1.0f, prev = 2.0f;
    for (int t = 1; t <= TMAX; t++) {                                             // d(t) = sum |x[i] - x[i - t]|, d'(t) = d(t) t / sum d(1..t)
        int32_t d = 0;
        for (int k = 0; k < W; k++) { const int i = N - 1 - 2 * k, v = x[i] - x[i - t]; d += v < 0 ? -v : v; }
        run += (float)d;
        const float dn = run > 0.0f ? (float)d * (float)t / run : 1.0f;
        if (dn < best) { best = dn; best_t = t; }
        if (prev < 0.15f && dn >= prev) { period = t - 1; break; }                // (the bottom of the first dip under the threshold)
        prev = dn;
    }
    if (!period && best < 0.4f) period = best_t;
    const int cy = box.y + box.h / 2, amp = box.h / 2 - 3, w = box.w - 2;
    if (period < 2) {                                                             // no period: each column's span (joined to the last one's)
        for (int c = 0; c < w; c++) {
            const int i0 = c * N / w, i1 = (c + 1) * N / w;
            int lo = x[i0 > 0 ? i0 - 1 : 0], hi = lo;
            for (int i = i0; i < i1; i++) { if (x[i] < lo) lo = x[i]; if (x[i] > hi) hi = x[i]; }
            const int y0 = cy - hi * amp / pk, y1 = cy - lo * amp / pk;
            u8g2_DrawVLine(g, box.x + 1 + c, y0, y1 - y0 + 1);
        }
        return true;
    }
    int span = (int)(cycles * (float)period);
    if (span < 2) span = 2;
    const bool fold = span + period > N;                                          // (a low note: the last period, repeated)
    const int from = fold ? N - period : N - span - period;                       // the trigger: in the period before the span (or the last)
    int m = from;
    for (int i = from; i < from + period; i++) if (x[i] > x[m]) m = i;
    int start = m - from;                                                         // (in the period from `from`)
    for (int j = 0; j < period; j++) {
        const int k = (m - from - j + period) % period, kp = (k + period - 1) % period;
        if ((fold || k > 0) && x[from + kp] < 0 && x[from + k] >= 0) { start = k; break; }
    }
    int spk = 0;
    for (int i = 0; i < span; i++) {
        const int k = fold ? from + (start + i) % period : from + start + i;
        const int a = x[k] < 0 ? -x[k] : x[k];
        if (a > spk) spk = a;
    }
    const int den = spk >= 64 ? spk : pk;
    int px = 0, py = 0;
    for (int i = 0; i < w; i++) {
        const int o = start + i * span / w, k = fold ? from + o % period : from + o;
        const int xx = box.x + 1 + i, y = cy - x[k] * amp / den;
        if (i > 0) u8g2_DrawLine(g, px, py, xx, y);
        px = xx; py = y;
    }
    return true;
}

// Progress 0..1 of a segment at phase p for a curve in percent (see engine/dsp/curve.h): + fast start / slow end, - the opposite.
float curve_shape(float pct, float p) {
    float k = 8.0f * pct / 100.0f;
    if (fabsf(k) < 1e-3f) return p;
    return (1.0f - expf(-k * p)) / (1.0f - expf(-k));
}

// One curved segment drawn from (x0, y0) to (x1, y1); returns nothing, the caller continues from (x1, y1).
void draw_curve_seg(u8g2_t *g, int x0, int y0, int x1, int y1, float pct) {
    int px = x0, py = y0;
    const int n = x1 - x0 < 1 ? 1 : x1 - x0;
    for (int i = 1; i <= n; i++) {
        float p = (float)i / (float)n;
        int x = x0 + (int)((float)(x1 - x0) * p), y = y0 + (int)((float)(y1 - y0) * curve_shape(pct, p));
        u8g2_DrawLine(g, px, py, x, y);
        px = x; py = y;
    }
}

// ADSR shape (attack, hold, decay, sustain, release, each with its curve) with a dotted marker where the note is released.
void draw_env(u8g2_t *g, gui_rect_t box, const env_params_t *e) {
    float body = e->attack_ms + e->hold_ms + e->decay_ms + e->release_ms;
    float hold = body * 0.25f + 1.0f;
    float total = body + hold;
    const int bottom = box.y + box.h - 3, span = box.h - 6, w = box.w - 3;
    float t[6] = {0, e->attack_ms, e->attack_ms + e->hold_ms, e->attack_ms + e->hold_ms + e->decay_ms,
                  e->attack_ms + e->hold_ms + e->decay_ms + hold, total};
    float v[6] = {0, 1, 1, e->sustain, e->sustain, 0};
    float crv[5] = {e->a_curve, 0, e->d_curve, 0, e->r_curve};
    int px = box.x + 1, py = bottom;
    for (int i = 1; i < 6; i++) {
        int x = box.x + 1 + (int)(t[i] / total * (float)w);
        int y = bottom - (int)(v[i] * (float)span);
        draw_curve_seg(g, px, py, x, y, crv[i - 1]);
        px = x; py = y;
    }
    int rx = box.x + 1 + (int)(t[4] / total * (float)w);
    for (int y = box.y + 2; y < bottom; y += 3) u8g2_DrawPixel(g, rx, y);
}

// The Strings voice's envelope (its stages are straight) with a point at the end of each: the times on a log scale, so a short attack shows
// beside a long release; dotted: the key let go. The FM operator's editor (draw_eg_editor) looks the same.
void draw_env_editor(u8g2_t *g, gui_rect_t box, const env_params_t *e, int sel) {
    const gui_rect_t in = gui_rect(box.x + 4, box.y + 4, box.w - 8, box.h - 8);
    const float t[4] = {e->attack_ms, e->decay_ms, 0, e->release_ms}, v[4] = {1, e->sustain, e->sustain, 0};
    int px[5] = {in.x}, py[5] = {in.y + in.h - 1};
    float x = 0;
    for (int i = 0; i < 4; i++) {                                                // 4 .. 30 of 116 wide each (1 ms .. 10 s); the sustain: 26
        const float l = log10f(t[i] < 1 ? 1 : t[i]) / 4.0f;
        x += i == 2 ? 26.0f : 4.0f + 26.0f * (l > 1 ? 1 : l);
        px[i + 1] = in.x + (int)(x / 116.0f * (float)(in.w - 1) + 0.5f);
        py[i + 1] = in.y + (int)((1.0f - v[i]) * (float)(in.h - 1) + 0.5f);
    }
    ui_ink(g, UC_DIM);
    for (int y = in.y; y < in.y + in.h; y += 3) u8g2_DrawPixel(g, px[3], y);
    ui_ink(g, UC_MOD);
    for (int i = 0; i < 4; i++) u8g2_DrawLine(g, px[i], py[i], px[i + 1], py[i + 1]);
    for (int i = 0; i < 4; i++) if (i != sel) u8g2_DrawFrame(g, px[i + 1] - 1, py[i + 1] - 1, 3, 3);
    if (sel < 0) return;
    ui_ink(g, UC_TEXT);
    u8g2_DrawBox(g, px[sel + 1] - 2, py[sel + 1] - 2, 5, 5);
    const char *name = param_label((param_id_t)(P_AMP_A + sel));
    u8g2_DrawStr(g, box.x + box.w - 3 - u8g2_GetStrWidth(g, name), box.y + 2 + u8g2_GetAscent(g), name);
}

// Four periods of the Strings voice's two oscillators added: the second one drifts against the first by the detune.
void draw_str_osc(u8g2_t *g, gui_rect_t box, const str_params_t *s) {
    static const int wave[STRW_COUNT] = {WAVE_SAW_UP, WAVE_PULSE, WAVE_TRIANGLE};
    const int cy = box.y + box.h / 2, amp = box.h / 2 - 3, w = box.w - 2, sh = wave[s->wave < STRW_COUNT ? s->wave : 0];
    ui_ink(g, UC_DIM);
    for (int x = box.x + 1; x < box.x + box.w - 1; x += 3) u8g2_DrawPixel(g, x, cy);
    ui_ink(g, UC_SRC);
    int px = 0, py = 0;
    for (int i = 0; i < w; i++) {
        const float t = 4.0f * (float)i / (float)w, t2 = t * (1.0f + s->detune / 1200.0f) + 0.18f;
        const float v = (wave_at(sh, fmodf(t, 1.0f), s->pw) + s->mix * wave_at(sh, fmodf(t2, 1.0f), s->pw)) / (1.0f + s->mix);
        const int x = box.x + 1 + i, y = cy - (int)(v * (float)amp);
        if (i > 0) u8g2_DrawLine(g, px, py, x, y);
        px = x; py = y;
    }
}

// The Strings voice's lowpass, 40 Hz .. 18 kHz: where a note starts (dim) and where the envelope takes it at its top, an arrow between them.
static void lp_curve(u8g2_t *g, gui_rect_t in, float fc) {
    int px = 0, py = 0;
    for (int i = 0; i < in.w; i++) {
        const float f = 40.0f * powf(450.0f, (float)i / (float)(in.w - 1)), db = fc > 0 ? 20.0f * log10f(filter_gain(FILT_LP6, f, fc, 0)) : 0;
        const int x = in.x + i, y = clampi(in.y - (int)(db / 38.0f * (float)in.h), in.y, in.y + in.h - 1);
        if (i > 0) u8g2_DrawLine(g, px, py, x, y);
        px = x; py = y;
    }
}
void draw_str_lp(u8g2_t *g, gui_rect_t box, const str_params_t *s) {
    const gui_rect_t in = gui_rect(box.x + 2, box.y + box.h / 7, box.w - 4, box.h * 5 / 7);
    ui_ink(g, UC_DIM);
    lp_curve(g, in, s->lp_on ? s->lp_cut : 0);                                  // (off: flat)
    if (!s->lp_on) return;
    const float top = fminf(s->lp_cut * powf(2.0f, s->lp_env), 18000.0f);
    ui_ink(g, UC_SHP);
    lp_curve(g, in, top);
    lp_curve(g, gui_rect(in.x, in.y + 1, in.w, in.h), top);
    const int x0 = in.x + (int)(logf(s->lp_cut / 40.0f) / logf(450.0f) * (float)(in.w - 1)), x1 = in.x + (int)(logf(top / 40.0f) / logf(450.0f) * (float)(in.w - 1));
    const int y = box.y + box.h - 4, tw = u8g2_GetStrWidth(g, "ENV");
    if (x1 <= x0) return;
    ui_ink(g, UC_MOD);
    u8g2_DrawHLine(g, x0, y, x1 - x0 + 1);
    for (int i = 1; i < 3 && x1 - i >= x0; i++) u8g2_DrawVLine(g, x1 - i, y - i, 2 * i + 1);
    u8g2_DrawStr(g, x0 + tw < box.x + box.w - 2 ? x0 : box.x + box.w - 2 - tw, y - 4, "ENV");
}

// Magnitude of a 2-pole filter at frequency f.
float filter_gain(int type, float f, float fc, float q) {
    float r = f / fc;
    float lp = 1.0f / sqrtf((1 - r * r) * (1 - r * r) + (r / q) * (r / q));
    switch (type) {
        case FILT_LP:    return lp;
        case FILT_LP24:  return lp * lp;
        case FILT_BP:    return (r / q) * lp;
        case FILT_HP:    return r * r * lp;
        case FILT_NOTCH: return fabsf(1 - r * r) * lp;
        case FILT_CHAM:  return lp;
        case FILT_AP:    return 1.0f;                                // all-pass: flat (draw_filter shows its phase)
        case FILT_LP6:   return 1.0f / sqrtf(1 + r * r);
        case FILT_LADDER: {                                          // four one-poles in a loop with gain k (resonance from q, like the engine)
            const float k = 3.9f * fminf(fmaxf((q - 0.5f) / 9.5f, 0.0f), 1.0f);
            const float g2 = 1.0f / (1 + r * r);                      // |one pole|^2; the pole's phase is -atan(r)
            const float a = g2 * g2, ph = -4.0f * atanf(r);           // four poles: magnitude^2 and phase
            const float mag = sqrtf(a), re = 1 + k * mag * cosf(ph), im = k * mag * sinf(ph);
            return mag / sqrtf(re * re + im * im) * (1.0f + 0.5f * k);
        }
        default:         return 1.0f;
    }
}

// Frequency response, 20 Hz..20 kHz (log) by -36..+18 dB, with 0 dB and cutoff markers. The all-pass, whose level is flat, shows its phase
// instead: 0 degrees at the top, -360 at the bottom (the dotted line is -180, reached at the cutoff).
void draw_filter(u8g2_t *g, gui_rect_t box, int type, float cutoff_hz, float resonance) {
    const float db_min = -36.0f, db_max = 18.0f;
    const int bottom = box.y + box.h - 2, span = box.h - 4, w = box.w - 2;
    if (type == FILT_AP) {
        const int top = box.y + 2, mid = top + (bottom - top) / 2;
        for (int x = box.x + 1; x < box.x + box.w - 1; x += 3) u8g2_DrawPixel(g, x, mid);
        int px = 0, py = 0;
        for (int i = 0; i < w; i++) {
            const float r = 20.0f * powf(1000.0f, i / (float)(w - 1)) / cutoff_hz;
            const float ph = 2.0f * atan2f(r / resonance, 1.0f - r * r);      // 0..2 pi
            const int x = box.x + 1 + i, y = top + (int)(ph / (2.0f * PI_F) * (float)(bottom - top));
            if (i > 0) u8g2_DrawLine(g, px, py, x, y);
            px = x; py = y;
        }
        const int cx = box.x + 1 + (int)(logf(cutoff_hz / 20.0f) / logf(1000.0f) * (w - 1));
        for (int y = box.y + 2; y < bottom; y += 3) u8g2_DrawPixel(g, cx, y);
        return;
    }
    int y0 = bottom - (int)((0 - db_min) / (db_max - db_min) * span);
    for (int x = box.x + 1; x < box.x + box.w - 1; x += 3) u8g2_DrawPixel(g, x, y0);
    int px = 0, py = 0;
    for (int i = 0; i < w; i++) {
        float f = 20.0f * powf(1000.0f, i / (float)(w - 1));
        float db = 20.0f * log10f(filter_gain(type, f, cutoff_hz, resonance) + 1e-6f);
        int y = clampi(bottom - (int)((db - db_min) / (db_max - db_min) * span), box.y + 1, bottom);
        int x = box.x + 1 + i;
        if (i > 0) u8g2_DrawLine(g, px, py, x, y);
        px = x; py = y;
    }
    if (type != FILT_OFF) {
        float pos = logf(cutoff_hz / 20.0f) / logf(1000.0f);
        int cx = box.x + 1 + (int)(pos * (w - 1));
        for (int y = box.y + 2; y < bottom; y += 3) u8g2_DrawPixel(g, cx, y);
    }
}

// Transfer curve of the saturator (input -1..1 on x, output on y), blended with the dry line by mix.
// The transfer curve: Drv (dB) into the mode's curve, Bits' steps, Out (dB), Mix. (Rate does not change the curve: not drawn.)
void draw_sat(u8g2_t *g, gui_rect_t box, const rack_slot_t *ms) {
    const int mode = (int)ms->v[MP_SA_MODE];
    const float drive = powf(10.0f, ms->v[MP_SA_DRIVE] / 20.0f), out = powf(10.0f, ms->v[MP_SA_OUT] / 20.0f), mix = ms->v[MP_SA_MIX];
    const int bits = (int)ms->v[MP_SA_BITS];
    const float levels = bits < 16 ? (float)(1 << (bits - 1)) : 0.0f;
    const int w = box.w - 2, cy = box.y + box.h / 2, amp = box.h / 2 - 3;
    for (int x = box.x + 1; x < box.x + box.w - 1; x += 3) u8g2_DrawPixel(g, x, cy);   // zero line
    int px = 0, py = 0;
    for (int i = 0; i < w; i++) {
        float x = (i / (float)(w - 1)) * 2.0f - 1.0f, y;
        float d = x * drive;
        switch (mode) {                                                   // the engine's order (rack.c sat_names)
            case 0:  y = tanhf(d); break;                                 // Tanh
            case 1:  y = d; break;                                        // Clip (clamped below)
            case 2:  y = sinf(d * PI_F / 2.0f); break;                    // Fold
            case 3:  y = d; break;                                        // Lofi (clamped below; Bits' steps after)
            case 4:  y = tanhf(d + 0.3f) - tanhf(0.3f); break;            // Tube
            case 5:  y = tanhf(d) * 0.9f; break;                          // Tape
            case 6:  y = d >= 0 ? tanhf(d) : 0.6f * tanhf(0.45f * d); break;   // Diode
            case 7: {                                                     // Cheb
                float c = d > 1 ? 1 : (d < -1 ? -1 : d);
                y = ((4 * c * c * c - 3 * c) + (16 * powf(c, 5) - 20 * c * c * c + 5 * c)) * 0.5f;
            } break;
            case 8:  y = 2.0f * fabsf(d > 1 ? 1 : (d < -1 ? -1 : d)) - 0.5f; break;   // Rect (DC removed on the real signal)
            case 9:  y = d / (1.0f + fabsf(d)); break;                    // Soft
            case 10: y = d >= 0 ? 3.0f * (d - 0.05f) : 3.0f * (d + 0.05f);   // Fuzz
                     y = d >= 0 ? (y < 0 ? 0 : y > 1 ? 1 : y) : (y > 0 ? 0 : y < -0.55f ? -0.55f : y); break;
            case 11: { const float p = d + 1 - 4.0f * floorf((d + 1) / 4.0f); y = p < 2 ? p - 1 : 3 - p; } break;   // Tri
            case 12: y = d > 0.1f ? d - 0.1f : d < -0.1f ? d + 0.1f : 0; break;    // Cross
            case 13: y = d + 1 - 2.0f * floorf((d + 1) / 2.0f) - 1; break;         // Wrap
            default: y = d; break;
        }
        if (y > 1) y = 1;
        if (y < -1) y = -1;
        if (levels > 0) y = floorf(y * levels + 0.5f) / levels;
        y *= out;
        if (y > 1) y = 1;
        if (y < -1) y = -1;
        y = x + (y - x) * mix;
        int px_ = box.x + 1 + i, py_ = cy - (int)(y * amp);
        if (i > 0) u8g2_DrawLine(g, px, py, px_, py_);
        px = px_; py = py_;
    }
}

// The lane value (0..100, or -1 = nothing) at a position in steps, by the same rule as the engine module
// (engine/modules/motion_seq.cpp): between ACTIVE steps, STEP holds the previous one, LINEAR interpolates to the next.
float ms_value_at(const ms_lane_t *l, int steps, float pos) {
    unsigned mask = l->active & ((1u << steps) - 1u);
    if (!mask) return -1.0f;
    int k = (int)pos;
    if (k >= steps) k = steps - 1;
    float frac = pos - (float)k;
    int prev = k;
    for (int d = 0; d < steps; d++) { int i = (k - d + steps) % steps; if (mask >> i & 1u) { prev = i; break; } }
    if (!l->linear || (mask & (mask - 1)) == 0) return (float)l->val[prev];
    int next = prev;
    for (int d = 1; d <= steps; d++) { int i = (k + d) % steps; if (mask >> i & 1u) { next = i; break; } }
    int dist = (next - prev + steps) % steps, done = (k - prev + steps) % steps;
    float t = ((float)done + frac) / (float)dist;
    return (float)l->val[prev] + ((float)l->val[next] - (float)l->val[prev]) * t;
}

// The lane as a curve over the pattern (what the engine will output), bipolar lanes around a centre line.
void draw_ms_curve(u8g2_t *g, gui_rect_t box, const ms_lane_t *l, int steps) {
    u8g2_DrawFrame(g, box.x, box.y, box.w, box.h);
    const int top = box.y + 2, bottom = box.y + box.h - 3, w = box.w - 4;
    if (l->bipolar) for (int x = box.x + 2; x < box.x + box.w - 2; x += 3) u8g2_DrawPixel(g, x, (top + bottom) / 2);
    int px = 0, py = 0;
    for (int i = 0; i < w; i++) {
        float v = ms_value_at(l, steps, (float)i * (float)steps / (float)w);
        if (v < 0) { px = 0; continue; }
        int x = box.x + 2 + i, y = bottom - (int)(v * (float)(bottom - top) / 100.0f);
        if (px) u8g2_DrawLine(g, px, py, x, y);
        px = x; py = y;
    }
}

// Comb response over 0 .. 8 harmonics of the tuned pitch: peaks at every harmonic (every other one for a negative feedback), sharper with Fb.
void draw_comb(u8g2_t *g, gui_rect_t box, float fb_pct, float mix) {
    u8g2_DrawFrame(g, box.x, box.y, box.w, box.h);
    const float fb = fb_pct / 100.0f;
    const int w = box.w - 4, bottom = box.y + box.h - 3, span = box.h - 7;
    float peak = 1.0f / (1.0f - (fb < 0 ? -fb : fb) + 1e-3f);
    int px = 0, py = 0;
    for (int i = 0; i < w; i++) {
        const float x = 8.0f * (float)i / (float)w;                                 // harmonics of the pitch
        const float h = 1.0f / sqrtf(1.0f + fb * fb - 2.0f * fb * cosf(2.0f * PI_F * x));
        const float y = 1.0f + mix * (h / peak * 4.0f - 1.0f);                       // dry + mix * (comb - dry), comb scaled so its peaks reach the top
        int px_ = box.x + 2 + i, py_ = bottom - (int)(fminf(y, 1.0f) * (float)span);
        if (i > 0) u8g2_DrawLine(g, px, py, px_, py_);
        px = px_; py = py_;
    }
}

// The whole shape: points with their curves (square-root time scale so a 1 ms attack and a 300 ms decay both show), a flat sustain after the
// sustain point, then the release. The selected point (sel >= 0) is drawn as a box.
void draw_eg_graph(u8g2_t *g, gui_rect_t box, const rack_slot_t *s, int sel) {
    u8g2_DrawFrame(g, box.x, box.y, box.w, box.h);
    const int left = box.x + 3, right = box.x + box.w - 4, top = box.y + 4, bottom = box.y + box.h - 5;
    const int sus = (int)s->v[MP_EG_SUS];
    float wd[4], total = 0;
    for (int i = 0; i < 4; i++) { wd[i] = (i < sus && s->v[3 * i] > 0) ? sqrtf(s->v[3 * i]) : 0; total += wd[i]; }
    const float sus_w = total * 0.25f + 1.0f, rel_w = sqrtf(s->v[MP_EG_REL]);
    total += sus_w + rel_w;
    int px = left, py = bottom;
    float acc = 0;
    int bx[4], by[4];
    for (int i = 0; i < 4; i++) {
        bx[i] = -1; by[i] = 0;
        if (wd[i] <= 0) continue;
        acc += wd[i];
        const int x = left + (int)(acc / total * (float)(right - left)), y = bottom - (int)(s->v[3 * i + 1] * (float)(bottom - top) / 100.0f);
        draw_curve_seg(g, px, py, x, y, s->v[3 * i + 2]);
        px = x; py = y; bx[i] = x; by[i] = y;
    }
    acc += sus_w;
    const int xs = left + (int)(acc / total * (float)(right - left));
    u8g2_DrawLine(g, px, py, xs, py);
    for (int y = top; y <= bottom; y += 3) u8g2_DrawPixel(g, xs, y);
    draw_curve_seg(g, xs, py, right, bottom, s->v[MP_EG_RCV]);
    for (int i = 0; i < 4; i++) {
        if (bx[i] < 0) continue;
        if (i == sel) u8g2_DrawBox(g, bx[i] - 2, by[i] - 2, 5, 5);
        else          u8g2_DrawFrame(g, bx[i] - 1, by[i] - 1, 3, 3);
    }
}

// Amplitude overview (mirrored around the centre line) with optional slice ticks, a loop bracket and a start marker.
void draw_sample_graph(u8g2_t *g, gui_rect_t box, const audio_sample_info_t *in, int sel_slice, float start_ms, bool show_loop) {
    u8g2_DrawFrame(g, box.x, box.y, box.w, box.h);
    if (in && in->pending) {                                     // a .wav / .mp3 that has not been decoded yet
        u8g2_DrawStr(g, box.x + 4, box.y + box.h / 2 - 3, in->kind == 2 ? "mp3 file" : "wav file");
        u8g2_DrawStr(g, box.x + 4, box.y + box.h / 2 + 7, "converts on");
        u8g2_DrawStr(g, box.x + 4, box.y + box.h / 2 + 15, "assign");
        return;
    }
    if (!in || in->frames == 0) { for (int x = box.x + 2; x < box.x + box.w - 2; x += 3) u8g2_DrawPixel(g, x, box.y + box.h / 2); return; }
    const int w = box.w - 2, mid = box.y + box.h / 2, amp = box.h / 2 - 2;
    for (int x = 0; x < w; x++) {
        int p = in->peaks[x * AUDIO_PEAKS / w] * amp / 255;
        u8g2_DrawVLine(g, box.x + 1 + x, mid - p, 2 * p + 1);
    }
    u8g2_SetDrawColor(g, 2);                                     // XOR over the waveform so markers stay visible
    for (int i = 0; i < in->slices; i++) {
        int x = box.x + 1 + (int)((uint64_t)in->slice[i] * (uint64_t)(w - 1) / in->frames);
        if (i == sel_slice) u8g2_DrawVLine(g, x, box.y + 1, box.h - 2);
        else                for (int y = box.y + 1; y < box.y + 6; y++) u8g2_DrawPixel(g, x, y);
    }
    if (show_loop && in->loop_end > in->loop_start + 1) {
        int x0 = box.x + 1 + (int)((uint64_t)in->loop_start * (uint64_t)(w - 1) / in->frames);
        int x1 = box.x + 1 + (int)((uint64_t)in->loop_end * (uint64_t)(w - 1) / in->frames);
        u8g2_DrawHLine(g, x0, box.y + box.h - 3, x1 - x0 + 1);
        u8g2_DrawVLine(g, x0, box.y + box.h - 6, 4);
        u8g2_DrawVLine(g, x1, box.y + box.h - 6, 4);
    }
    if (start_ms > 0.0f) {
        uint64_t sf = (uint64_t)(start_ms * (float)in->rate / 1000.0f);
        if (sf < in->frames) u8g2_DrawVLine(g, box.x + 1 + (int)(sf * (uint64_t)(w - 1) / in->frames), box.y + 1, box.h - 2);
    }
    u8g2_SetDrawColor(g, 1);
}

// Chorus: the LFO (its rate follows the mode).
void draw_chorus_graph(u8g2_t *g, gui_rect_t box, int mode, int mix, float rate, float deep) {
    u8g2_DrawFrame(g, box.x, box.y, box.w, box.h);
    const int cy = box.y + box.h / 2, half = box.h / 2 - 4;
    if (mode == 0) {
        for (int x = box.x + 2; x < box.x + box.w - 2; x += 3) u8g2_DrawPixel(g, x, cy);
        return;
    }
    static const float turns[4] = {0, 1.0f, 1.7f, 7.0f};
    static const float depth[4] = {0, 0.6f, 0.6f, 0.15f};                               // (165 %: the whole height)
    float cycles = turns[mode & 3] * rate;                                              // more than a line every three pixels is only a block: drawn as that
    if (cycles > (float)box.w / 6.0f) cycles = (float)box.w / 6.0f;
    int px = 0, py = 0;
    for (int i = 0; i < box.w - 4; i++) {
        float ph = cycles * (float)i / (float)(box.w - 4);
        float tri = 4.0f * fabsf(ph - floorf(ph + 0.5f)) - 1.0f;
        int x = box.x + 2 + i, y = cy - (int)(tri * depth[mode & 3] * deep * (float)half * (float)mix / 100.0f);
        if (i > 0) u8g2_DrawLine(g, px, py, x, y);
        px = x; py = y;
    }
}

// Delay taps: spacing = time, heights = feedback.
void draw_delay_graph(u8g2_t *g, gui_rect_t box, int mix, int ms, int fb) {
    u8g2_DrawFrame(g, box.x, box.y, box.w, box.h);
    const int base = box.y + box.h - 3, span = box.h - 8, w = box.w - 8;
    u8g2_DrawHLine(g, box.x + 2, base, box.w - 4);
    u8g2_DrawVLine(g, box.x + 4, base - span, span);                                   // the dry hit
    float level = (float)mix / 100.0f;
    for (int k = 1; k < 6 && level > 0.04f; k++) {
        int x = box.x + 4 + (int)((float)w * (float)(k * ms) / 3000.0f);
        if (x >= box.x + box.w - 2) break;
        int h = (int)((float)span * level);
        if (h > 0) u8g2_DrawVLine(g, x, base - h, h);
        level *= (float)fb / 100.0f;
    }
}

// Reverb tail: pre-delay gap, then an exponential decay whose speed follows Decay; Damp thins the line.
void draw_reverb_graph(u8g2_t *g, gui_rect_t box, int mix, int decay, int size, int damp) {
    u8g2_DrawFrame(g, box.x, box.y, box.w, box.h);
    const int base = box.y + box.h - 3, span = box.h - 7, w = box.w - 6;
    u8g2_DrawHLine(g, box.x + 2, base, box.w - 4);
    const int x0 = box.x + 3 + 20 * w / 800;
    u8g2_DrawVLine(g, box.x + 3, base - span, span);                                   // the dry hit
    if (mix == 0) return;
    float rate = 1.0f / (0.05f + 0.01f * (float)decay * (0.5f + 0.01f * (float)size) * 3.0f);   // decay per unit of box width
    for (int x = x0; x < box.x + box.w - 2; x += 1 + (damp > 60)) {
        float t = (float)(x - x0) / (float)w;
        float a = expf(-t * 4.0f * rate * 0.35f) * (float)mix / 100.0f;
        int h = (int)(a * (float)span);
        if (h < 1) break;
        if (((x * 7) & 3) != 0 || damp < 30) u8g2_DrawVLine(g, x, base - h, h);       // gaps give the tail its grain
    }
}

// Compressor: input level (x) against output level (y), -60 .. 0 dB, with the threshold marked.
void draw_comp_graph(u8g2_t *g, gui_rect_t box, int thr, int ratio, int gain) {
    u8g2_DrawFrame(g, box.x, box.y, box.w, box.h);
    const int w = box.w - 4, h = box.h - 4;
    int px = 0, py = 0;
    for (int i = 0; i < w; i++) {
        float in_db = -60.0f + 60.0f * (float)i / (float)(w - 1), out_db = in_db > (float)thr ? (float)thr + (in_db - (float)thr) / (float)ratio : in_db;
        out_db += (float)gain;
        int x = box.x + 2 + i, y = box.y + 2 + h - 1 - (int)((out_db + 60.0f) / 60.0f * (float)(h - 1));
        if (y < box.y + 2) y = box.y + 2;
        if (y > box.y + 2 + h - 1) y = box.y + 2 + h - 1;
        if (i > 0) u8g2_DrawLine(g, px, py, x, y);
        px = x; py = y;
    }
    const int tx = box.x + 2 + (int)((float)(thr + 60) / 60.0f * (float)(w - 1));
    for (int y = box.y + 2; y < box.y + box.h - 2; y += 3) u8g2_DrawPixel(g, tx, y);
}

// EQ: the combined response of the three bands, 20 Hz .. 20 kHz by +-15 dB.
void draw_eq_graph(u8g2_t *g, gui_rect_t box, int low, int mid, int midf, int high) {
    u8g2_DrawFrame(g, box.x, box.y, box.w, box.h);
    const int w = box.w - 4, cy = box.y + box.h / 2, half = box.h / 2 - 3;
    for (int x = box.x + 2; x < box.x + box.w - 2; x += 3) u8g2_DrawPixel(g, x, cy);
    const float fm = 440.0f * powf(2.0f, ((float)midf - 69.0f) / 12.0f);
    int px = 0, py = 0;
    for (int i = 0; i < w; i++) {
        const float f = 20.0f * powf(1000.0f, (float)i / (float)(w - 1));
        float db = (float)low / (1.0f + powf(f / 150.0f, 2.0f)) + (float)high / (1.0f + powf(6000.0f / f, 2.0f));
        float l = logf(f / fm) / 0.7f;
        db += (float)mid * expf(-l * l);
        int x = box.x + 2 + i, y = cy - (int)(db / 15.0f * (float)half);
        if (y < box.y + 1) y = box.y + 1;
        if (y > box.y + box.h - 2) y = box.y + box.h - 2;
        if (i > 0) u8g2_DrawLine(g, px, py, x, y);
        px = x; py = y;
    }
}

// An FX rack module's picture: its effect's sketch when it has one (the values converted to the sketches' units: %, MIDI note), else its
// name in a frame.
// The envelope follower: two hits of a signal (dotted, its peaks) over 1 s and the level it follows, with its attack and release (ms) and
// its gain (clipped at the top, as the module is).
static void draw_follow_graph(u8g2_t *g, gui_rect_t box, float atk, float rel, float gain, bool gate, float thr) {
    const int bottom = box.y + box.h - 3, span = box.h - 6, w = box.w - 2;
    const float dt = 1000.0f / (float)w;                                         // ms per column
    float e = 0;
    bool on = false;
    int px = box.x + 1, py = bottom;
    if (gate) for (int i = 0; i < w; i += 3) u8g2_DrawPixel(g, box.x + 1 + i, bottom - (int)(thr * (float)span));     // the level it compares with
    for (int i = 0; i < w; i++) {
        const float t = (float)i * dt;
        const float in = t < 60.0f ? 0.0f : t < 360.0f ? 0.7f * expf(-(t - 60.0f) / 250.0f) : t < 600.0f ? 0.0f : t < 700.0f ? 0.4f : 0.0f;
        const float c = in > e ? atk : rel;
        e += (in - e) * (1.0f - expf(-dt / (c < 1.0f ? 1.0f : c)));
        float v = e * gain;
        if (v > 1.0f) v = 1.0f;
        if (gate) { on = on ? v > thr * 0.7f : v > thr; v = on ? 1.0f : 0.0f; }
        if (in > 0 && (i & 1) == 0) u8g2_DrawPixel(g, box.x + 1 + i, bottom - (int)(in * (float)span));
        const int x = box.x + 1 + i, y = bottom - (int)(v * (float)span);
        if (i > 0) u8g2_DrawLine(g, px, py, x, y);
        px = x; py = y;
    }
}

// A hit (dots) and what the shaper makes of it (the line): the two followers of the engine's (fx2_modules.h, TransientShaper), stepped in floats.
static void draw_transient_graph(u8g2_t *g, gui_rect_t box, float atk, float sus, int speed) {
    static const float t[3][4] = {{0.3f, 8.0f, 8.0f, 60.0f}, {0.5f, 16.0f, 15.0f, 120.0f}, {1.0f, 30.0f, 30.0f, 250.0f}};
    const float *k = t[speed < 0 ? 0 : speed > 2 ? 2 : speed];
    const int bottom = box.y + box.h - 3, span = box.h - 6, w = box.w - 2;
    const int sub = 4;
    const float dt = 500.0f / (float)(w * sub);                                  // ms per step: the graph shows 500 ms
    float ef = 0, es = 0, gs = 0;
    int px = box.x + 1, py = bottom;
    for (int i = 0; i < w; i++) {
        float in = 0, out = 0;
        for (int s = 0; s < sub; s++) {
            const float tm = ((float)i * (float)sub + (float)s) * dt;
            in = tm < 20.0f ? 0.0f : 0.8f * expf(-(tm - 20.0f) / 110.0f) * (tm < 21.0f ? tm - 20.0f : 1.0f);
            ef += (in - ef) * (1.0f - expf(-dt / (in > ef ? k[0] : k[1])));
            es += (in - es) * (1.0f - expf(-dt / (in > es ? k[2] : k[3])));
            float d = (ef > 0.002f || es > 0.002f) ? log2f((ef + 1e-4f) / (es + 1e-4f)) : 0.0f;
            d = d > 6.0f ? 6.0f : d < -6.0f ? -6.0f : d;
            float go = d > 0.0f ? d * atk * 0.005f : -d * sus * 0.02f;
            go = go > 2.0f ? 2.0f : go < -4.0f ? -4.0f : go;
            gs += (go - gs) * 0.2f;
            out = in * exp2f(gs);
        }
        if (in > 0 && (i & 1) == 0) u8g2_DrawPixel(g, box.x + 1 + i, bottom - (int)(in * (float)span));
        float v = out > 1.0f ? 1.0f : out;
        const int x = box.x + 1 + i, y = bottom - (int)(v * (float)span);
        if (i > 0) u8g2_DrawLine(g, px, py, x, y);
        px = x; py = y;
    }
}

// The Scope module's picture: the signal that passes through it as it plays (the oscillator page's scope, on the tap of this node), a flat line while it is silent.
static void draw_scope_module(u8g2_t *g, gui_rect_t box, int rack_id, int cycles) {
    if (draw_osc_scope(g, box, rack_id, (float)cycles)) return;
    u8g2_DrawHLine(g, box.x + 1, box.y + box.h / 2, box.w - 2);
}

// The Looper's picture: the loop's beats as ticks (the bar lines taller), and its mode in the middle (Rec in the Rec colour).
static void draw_looper_module(u8g2_t *g, gui_rect_t box, int mode, int len) {
    static const int beats[4] = {2, 4, 8, 16};
    static const char *const name[4] = {"CLEAR", "REC", "PLAY", "DUB"};
    static const char *const live[6] = {NULL, NULL, "WAIT", "REC", "PLAY", "DUB"};         // (audio_looper_state: what the module does now)
    const uint32_t st = audio_looper_state();
    const int n = beats[len & 3], base = box.y + box.h - 2;
    u8g2_DrawFrame(g, box.x, box.y, box.w, box.h);
    for (int i = 0; i <= n; i++) {
        const int x = box.x + 1 + i * (box.w - 3) / n;
        u8g2_DrawVLine(g, x, base - (i % 4 == 0 ? 7 : 3), i % 4 == 0 ? 7 : 3);
    }
    const char *word = (st & 0xFF) < 6 && live[st & 0xFF] ? live[st & 0xFF] : name[mode & 3];
    gui_draw_text_centered(g, gui_rect(box.x, box.y + (box.h - 8) / 2 - 4, box.w, 9), word);
    if ((st & 0xFF) >= 3) u8g2_DrawBox(g, box.x + 1 + (int)((st >> 8) % 101) * (box.w - 3) / 100 - 1, box.y + 2, 3, 3);     // the place in the loop
}

void draw_fx_module(u8g2_t *g, gui_rect_t box, const rack_slot_t *ms) {
    const float *v = ms->v;
    const int pct = 100;
    switch (ms->type) {
        case MOD_CHORUS: draw_chorus_graph(g, box, (int)v[MP_CH_MODE], (int)lroundf(v[MP_CH_MIX] * pct), v[MP_CH_RATE], v[MP_CH_DEPTH] / 100.0f); return;
        case MOD_DELAY:  draw_delay_graph(g, box, (int)lroundf(v[MP_DL_MIX] * pct), v[MP_DL_SYNC] >= 0.5f ? (int)(rack_sync_beats(ms) * 500.0f) : (int)v[MP_DL_TIME],   // (synced: as at 120 BPM)
                                          (int)lroundf(v[MP_DL_FB] * pct)); return;
        case MOD_REVERB: draw_reverb_graph(g, box, (int)lroundf(v[MP_RV_MIX] * pct), (int)lroundf(v[MP_RV_DEC] * pct), (int)lroundf(v[MP_RV_SIZE] * pct),
                                           (int)lroundf(v[MP_RV_DAMP] * pct)); return;
        case MOD_FOLLOW: draw_follow_graph(g, box, v[MP_EF_ATK], v[MP_EF_REL], v[MP_EF_GAIN], v[MP_EF_MODE] >= 0.5f, v[MP_EF_THR]); return;
        case MOD_HADAMARD: draw_reverb_graph(g, box, (int)lroundf(v[MP_HD_MIX] * pct), (int)lroundf(100.0f * log10f(v[MP_HD_DEC] / 0.1f) / log10f(300.0f)),
                                             (int)lroundf(v[MP_HD_SIZE] * pct), (int)lroundf(v[MP_HD_DAMP] * pct)); return;   // Dec 0.1 .. 30 s as 0 .. 100
        case MOD_LOOPER: draw_looper_module(g, box, (int)v[MP_LP_MODE], (int)v[MP_LP_LEN]); return;
        case MOD_SCOPE: draw_scope_module(g, box, ms->id, (int)v[MP_SC_CYC]); return;
        case MOD_TRANSIENT: draw_transient_graph(g, box, v[MP_TS_ATK], v[MP_TS_SUS], (int)v[MP_TS_SPD]); return;
        case MOD_COMP:   draw_comp_graph(g, box, (int)v[MP_CP_THR], (int)v[MP_CP_RATIO], (int)v[MP_CP_GAIN]); return;
        case MOD_LIMIT:  draw_comp_graph(g, box, (int)lroundf(v[MP_LM_CEIL] - v[MP_LM_DRIVE]), 1000, (int)lroundf(v[MP_LM_DRIVE])); return;   // in + Drv, flat at Ceil
        case MOD_EQ:     draw_eq_graph(g, box, (int)v[MP_EQ_LOW], (int)v[MP_EQ_MID], (int)lroundf(69.0f + 12.0f * log2f(v[MP_EQ_MIDF] / 440.0f)),
                                       (int)v[MP_EQ_HIGH]); return;
        default: break;
    }
    u8g2_DrawFrame(g, box.x, box.y, box.w, box.h);
    gui_draw_text_centered(g, gui_rect(box.x, box.y + box.h / 2 - 4, box.w, 9), rack_type_name((module_type_t)ms->type));
}

// Algorithm diagram (generated sprite) with the selected operator inverted (sel_op < 0: none).
void draw_algo(u8g2_t *g, gui_rect_t box, const dx7_patch_t *p, int sel_op) {
    const dx7_algo_gfx_t *a = &dx7_algo_gfx[(p->algorithm - 1) & 31];
    const int x = box.x + (box.w > DX7_ALGO_W ? (box.w - DX7_ALGO_W) / 2 : 0);    // centred in the box
    const int y = box.y + (box.h > DX7_ALGO_H ? (box.h - DX7_ALGO_H) / 2 : 0);
    u8g2_SetBitmapMode(g, 1);                                 // transparent: the box frame stays
    u8g2_DrawBitmap(g, (u8g2_uint_t)x, (u8g2_uint_t)y, 8, DX7_ALGO_H, a->bits);
    u8g2_SetBitmapMode(g, 0);
    if (sel_op < 0 || sel_op >= DX7_OPS) return;
    u8g2_SetDrawColor(g, 2);                                  // XOR: inverts the box and its digit
    u8g2_DrawBox(g, x + a->opx[sel_op], y + a->opy[sel_op], DX7_ALGO_BOX, DX7_ALGO_BOX);
    u8g2_SetDrawColor(g, 1);
}

// Graphical envelope editor: the 4 stages as a polyline, its points; the point taken drawn as a box, its name and number in
// the corner, the other operators' envelopes dim behind it.
// Horizontal size of a stage grows with the logarithm of its time, so 1 ms and 5 s both stay editable.
static void eg_points(gui_rect_t box, const dx7_op_t *o, int px[5], int py[5]) {
    const int right = box.x + box.w - 1, bottom = box.y + box.h - 1, h = box.h - 1;
    float w[4], total = 0, acc = 0;
    for (int i = 0; i < 4; i++) { w[i] = log2f(1.0f + (float)o->eg_t[i]) + 2.0f; total += w[i]; }
    px[0] = box.x; py[0] = bottom - (int)o->eg_l[3] * h / 99;                     // starts at the release level
    for (int i = 0; i < 4; i++) {
        acc += w[i];
        px[i + 1] = box.x + (int)(acc / total * (float)(right - box.x));
        py[i + 1] = bottom - (int)o->eg_l[i] * h / 99;
    }
}

void draw_eg_line(u8g2_t *g, gui_rect_t box, const dx7_op_t *o) {
    int px[5], py[5];
    eg_points(box, o, px, py);
    for (int i = 0; i < 4; i++) u8g2_DrawLine(g, px[i], py[i], px[i + 1], py[i + 1]);
}

void draw_eg_editor(u8g2_t *g, gui_rect_t box, const dx7_patch_t *p, int op, int sel) {
    const gui_rect_t in = gui_rect(box.x + 4, box.y + 4, box.w - 8, box.h - 8);
    const ui_colour_t col = dx7_is_carrier(p, op) ? UC_SRC : UC_SHP;
    if (ui_colour(g)) {                                                          // (one colour: they would hide this one)
        ui_ink(g, UC_DIM);
        for (int k = 0; k < DX7_OPS; k++) if (k != op && p->op[k].level) draw_eg_line(g, in, &p->op[k]);
    }
    int px[5], py[5];
    eg_points(in, &p->op[op], px, py);
    ui_ink(g, UC_DIM);
    for (int y = in.y; y < in.y + in.h; y += 3) u8g2_DrawPixel(g, px[3], y);     // key-off: the release (stage 4) follows
    ui_ink(g, col);
    draw_eg_line(g, in, &p->op[op]);
    for (int i = 0; i < 4; i++) if (i != sel) u8g2_DrawFrame(g, px[i + 1] - 1, py[i + 1] - 1, 3, 3);
    if (sel < 0) return;
    ui_ink(g, UC_TEXT);
    u8g2_DrawBox(g, px[sel + 1] - 2, py[sel + 1] - 2, 5, 5);
    char t[12];
    snprintf(t, sizeof t, "%s %d/4", dx7_value_label(op, DXV_EG_T1 + sel), sel + 1);
    u8g2_DrawStr(g, box.x + box.w - 3 - u8g2_GetStrWidth(g, t), box.y + 2 + u8g2_GetAscent(g), t);
}

// The Input type's level (ADR-053): the input as it comes in, before its Lvl (what Gain is set by), on a bar from -48 dBFS (empty) to
// 0 dBFS (full), ticks every 12 dB, its peak in dB under it. The bar falls 1.5 dB a frame; "CLIP" at full scale.
void draw_input_meter(u8g2_t *g, gui_rect_t box) {
    static float shown = -96.0f;
    const int peak = audio_input_peak();
    const float db = peak > 0 ? 20.0f * log10f((float)peak / 32768.0f) : -96.0f;
    shown = db > shown ? db : shown - 1.5f;
    if (shown < -96.0f) shown = -96.0f;
    u8g2_DrawFrame(g, box.x, box.y, box.w, box.h);
    const int x0 = box.x + 3, w = box.w - 6, h = 7, y0 = box.y + box.h / 2 - h;
    u8g2_DrawFrame(g, x0, y0, w, h);
    const float f = shown <= -48.0f ? 0.0f : shown >= 0.0f ? 1.0f : (shown + 48.0f) / 48.0f;
    const int fill = (int)(f * (float)(w - 2));
    if (fill > 0) u8g2_DrawBox(g, x0 + 1, y0 + 1, fill, h - 2);
    for (int k = 1; k < 4; k++) u8g2_DrawPixel(g, x0 + k * w / 4, y0 + h);      // -36, -24, -12 dB
    char t[16];
    if (peak >= 32767 || shown >= -0.1f) snprintf(t, sizeof t, "CLIP");
    else if (shown <= -90.0f) snprintf(t, sizeof t, "no signal");
    else snprintf(t, sizeof t, "%.0f dB", (double)shown);
    gui_draw_text_centered(g, gui_rect(box.x, y0 + h + 3, box.w, 9), t);
}
