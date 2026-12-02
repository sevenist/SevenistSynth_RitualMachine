// The oscilloscope and the waveform viewer: see scope.h.
#include "scope.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <vector>
#include "studio.h"

namespace studio::scope {

namespace {

constexpr int64_t kMask = kFrames - 1;
constexpr int kGuard = 8192;                                // the ring's oldest frames, which the audio thread may be writing over: not read
constexpr int kMatch = 96;                                  // the points of the last picture the trigger compares with
constexpr int kSearch = 4096;                               // how far back the trigger looks for its crossing (two cycles of 22 Hz)

std::atomic<uint32_t> g_ring[kFrames];                      // a frame: left in the low half, right in the high one
std::atomic<int64_t> g_end{0};                              // frames written since the start

constexpr int kTimes[] = {0, 1, 2, 5, 10, 20, 50, 100};     // the scope's width in ms (0: Auto)
constexpr int kLevels[] = {0, 1, 2, 4, 8, 16};              // the pictures' height (0: Fit)
constexpr int kNTimes = static_cast<int>(sizeof kTimes / sizeof kTimes[0]), kNLevels = static_cast<int>(sizeof kLevels / sizeof kLevels[0]);
constexpr double kWaveMin = 0.25, kWaveMax = 5.0, kZoomMin = 0.002;   // the wave's width in s: running; held, it zooms further in

struct View {
    bool scope = true, wave = true, hold = false;
    int time = 0, level = 0;
    double wave_s = 2.0;
    std::vector<uint32_t> copy;                             // held: the ring as it was
    int64_t copy_end = 0;
    double start = 0, span = 1;                             // the scope's picture, in frames
    double wave_start = 0;                                  // held: where the wave's picture starts
    float prev[kMatch] = {};                                // the last picture (the trigger's)
    double prev_span = 0;
    float fit[2] = {1.f, 1.f};                              // the pictures' gain with Fit, as it glides
    gui_rect_t r[5]{};
} v;

// The frames on show: the ring's, or the copy's while held.
struct Src {
    const uint32_t *copy;
    int64_t end;
    int64_t first() const { return std::max<int64_t>(0, end - kFrames + kGuard); }
    int at(int64_t i, int ch) const {
        if (i < first() || i >= end) return 0;
        const uint32_t f = copy ? copy[i & kMask] : g_ring[i & kMask].load(std::memory_order_relaxed);
        return static_cast<int16_t>(ch ? f >> 16 : f & 0xFFFF);
    }
    float lerp(double p, int ch) const {
        const double b = std::floor(p);
        const int64_t i = static_cast<int64_t>(b);
        const float x = static_cast<float>(at(i, ch));
        return x + (static_cast<float>(at(i + 1, ch)) - x) * static_cast<float>(p - b);
    }
};

Src source() {
    if (v.hold) return Src{v.copy.data(), v.copy_end};
    return Src{nullptr, g_end.load(std::memory_order_acquire)};
}

int peak_of(const Src &s, double start, double span) {
    int p = 0;
    for (int64_t i = static_cast<int64_t>(start), n = static_cast<int64_t>(start + span); i < n; i++)
        p = std::max(p, std::max(std::abs(s.at(i, 0)), std::abs(s.at(i, 1))));
    return p;
}

// Where a picture `span` long starts so that a repeating sound stands still: at a rising crossing (of 0; of the middle when the signal
// never crosses 0) that the signal reached from well below. Of the crossings found, the one whose picture is nearest the last one.
double trigger(const Src &s, double span) {
    const double last = static_cast<double>(s.end) - span - 2;
    const int64_t b = static_cast<int64_t>(last), a = std::max(s.first(), b - kSearch);
    if (b - a < 16) return std::max(0.0, last);
    int lo[2] = {32767, 32767}, hi[2] = {-32768, -32768};
    for (int64_t i = a; i <= b; i++)
        for (int ch = 0; ch < 2; ch++) { const int x = s.at(i, ch); lo[ch] = std::min(lo[ch], x); hi[ch] = std::max(hi[ch], x); }
    const int ch = hi[0] - lo[0] >= (hi[1] - lo[1]) / 8 ? 0 : 1;            // the left, unless it is (nearly) silent
    if (hi[ch] - lo[ch] < 4) return last;
    const float level = lo[ch] < 0 && hi[ch] > 0 ? 0.f : 0.5f * static_cast<float>(lo[ch] + hi[ch]);
    const float low = level - 0.05f * static_cast<float>(hi[ch] - lo[ch]);
    static std::vector<double> at;
    at.clear();
    bool armed = false;
    float x0 = static_cast<float>(s.at(a, ch));
    for (int64_t i = a + 1; i <= b; i++) {
        const float x = static_cast<float>(s.at(i, ch));
        if (x0 < low) armed = true;
        if (armed && x0 < level && x >= level) {
            at.push_back(static_cast<double>(i - 1) + static_cast<double>((level - x0) / (x - x0)));
            armed = false;
        }
        x0 = x;
    }
    if (at.empty()) return last;
    double best_at = at.back();
    const double step = span / kMatch;
    if (v.prev_span == span) {                                              // (the newest first: an older one must look better)
        float best = 1e30f;
        for (size_t k = at.size(); k-- > 0;) {
            float e = 0;
            for (int j = 0; j < kMatch && e < best; j++) { const float d = s.lerp(at[k] + j * step, ch) - v.prev[j]; e += d * d; }
            if (e < best * 0.98f - 1.f) { best = e; best_at = at[k]; }
        }
    }
    for (int j = 0; j < kMatch; j++) v.prev[j] = s.lerp(best_at + j * step, ch);
    v.prev_span = span;
    return best_at;
}

// One channel over the box: a column per pixel, from the lowest to the highest sample in it, joined to the column before.
void draw_trace(wg_ctx_t &c, gui_rect_t R, const Src &s, int ch, double start, double span, float gain, uint16_t color) {
    const double step = span / R.w;
    const float mid = static_cast<float>(R.y) + 0.5f * static_cast<float>(R.h - 1), k = gain * 0.5f * static_cast<float>(R.h - 1) / 32768.f;
    auto row = [&](float x) { return std::max(R.y, std::min(R.y + R.h - 1, static_cast<int>(std::lround(mid - x * k)))); };
    int py = row(s.lerp(start, ch));
    for (int x = 0; x < R.w; x++) {
        const double a = start + x * step, b = a + step;
        const float e = s.lerp(b, ch);
        float lo = e, hi = e;
        for (int64_t i = static_cast<int64_t>(std::ceil(a)); static_cast<double>(i) < b; i++) {
            const float y = static_cast<float>(s.at(i, ch));
            lo = std::min(lo, y);
            hi = std::max(hi, y);
        }
        const int y0 = std::min(py, row(hi)), y1 = std::max(py, row(lo));
        wg_fill(&c, gui_rect(R.x + x, y0, 1, y1 - y0 + 1), color);
        py = row(e);
    }
}

// The box: its ground, the middle and quarter lines, both channels (the right one behind), its width and its gain.
void draw_box(wg_ctx_t &c, gui_rect_t R, const Src &s, double start, double span, int rate, int which) {
    const wg_theme_t &t = c.theme;
    const uint16_t grid = wg_mix(t.bg, t.line, 120);
    wg_fill(&c, R, t.bg);
    for (int q = 1; q < 4; q++) wg_fill(&c, gui_rect(R.x + R.w * q / 4, R.y, 1, R.h), grid);
    for (int q = 1; q < 4; q++) wg_fill(&c, gui_rect(R.x, R.y + R.h * q / 4, R.w, 1), q == 2 ? t.line : grid);
    float gain = static_cast<float>(kLevels[v.level]);
    if (!v.level) {                                                         // Fit: the peak near the edge; down at once, up slowly
        const float want = std::min(32.f, 0.92f * 32768.f / static_cast<float>(std::max(1, peak_of(s, start, span))));
        float &f = v.fit[which];
        f = v.hold || want < f ? want : f + (want - f) * 0.08f;
        gain = f;
    }
    draw_trace(c, R, s, 1, start, span, gain, wg_mix(t.bg, t.warn, 170));
    draw_trace(c, R, s, 0, start, span, gain, t.accent);
    if (R.h < 24) return;
    char text[32];
    const double ms = 1000.0 * span / rate;
    if (ms >= 1000) std::snprintf(text, sizeof text, "%.2f s", ms / 1000); else std::snprintf(text, sizeof text, "%.1f ms", ms);
    wg_text_small(&c, R.x + 3, R.y + 8, text, t.dim);
    std::snprintf(text, sizeof text, "x%.*f", gain < 10 ? 1 : 0, static_cast<double>(gain));
    wg_text_small(&c, R.x + R.w - 3 - wg_text_w(&c, text, true), R.y + 8, text, t.dim);
}

// Held: both pictures stay as they are, on a copy of the ring.
void set_hold(bool on, int rate) {
    if (on == v.hold) return;
    if (on) {
        v.copy_end = g_end.load(std::memory_order_acquire);
        v.copy.resize(kFrames);
        for (int i = 0; i < kFrames; i++) v.copy[static_cast<size_t>(i)] = g_ring[i].load(std::memory_order_relaxed);
        v.wave_start = static_cast<double>(v.copy_end) - v.wave_s * rate;
    } else {
        v.wave_s = std::max(kWaveMin, std::min(kWaveMax, v.wave_s));
        v.prev_span = 0;
    }
    v.hold = on;
}

// A picture's start kept inside what was recorded (with less recorded than its width: its end at the end).
void keep_in(double &start, double span, const Src &s) {
    start = std::min(static_cast<double>(s.end) - span, std::max(static_cast<double>(s.first()), start));
}

void wave_input(wg_ctx_t &c, gui_rect_t R, int rate) {
    const wg_input_t &in = *c.in;
    const int id = WG_ID(F_RM_SCOPE, 11);
    const bool down = wg_behavior(&c, id, R, false), over = c.hot == id;
    if (down && !v.hold) set_hold(true, rate);
    if (over && in.wheel) {
        if (v.hold && (in.mods & WG_MOD_SHIFT)) v.wave_start += in.wheel * v.wave_s * rate / 8;
        else {
            const double at = std::max(0.0, std::min(1.0, static_cast<double>(in.x - R.x) / R.w)), old = v.wave_s;
            v.wave_s = std::max(v.hold ? kZoomMin : kWaveMin, std::min(kWaveMax, old * std::pow(0.8, in.wheel)));
            v.wave_start += at * (old - v.wave_s) * rate;                   // (held: what is under the pointer stays there)
        }
    }
    if (v.hold) {
        keep_in(v.wave_start, v.wave_s * rate, source());
        if (down) v.start = v.wave_start + v.wave_s * rate * std::max(0, std::min(R.w, in.x - R.x)) / R.w;
    }
    if (over) wg_set_hint(&c, v.hold ? "Click, drag: the scope shows that place. Wheel: zoom, Shift+wheel: along. Hold: run again" :
                                       "The output's last seconds (blue left, behind it right). Wheel: how long. A click holds it");
}

}  // namespace

void push(const int16_t *stereo, int frames) {
    int64_t e = g_end.load(std::memory_order_relaxed);
    for (int i = 0; i < frames; i++, e++) {
        const uint32_t l = static_cast<uint16_t>(stereo[2 * i]), r = static_cast<uint16_t>(stereo[2 * i + 1]);
        g_ring[e & kMask].store(l | r << 16, std::memory_order_relaxed);
    }
    g_end.store(e, std::memory_order_release);
}

int height(int column_h, int room) {
    const int want = std::max(56, std::min(180, column_h / 6)), body = std::min(want, room - kHeadH - 2);
    return kHeadH + ((v.scope || v.wave) && body >= 28 ? body + 2 : 0);
}

void draw(wg_ctx_t &c, gui_rect_t R, int rate, int note) {
    const wg_theme_t &t = c.theme;
    for (gui_rect_t &r : v.r) r = gui_rect(0, 0, 0, 0);
    wg_fill(&c, R, t.panel);

    // the row of buttons, at the very bottom: it stays where it is when the pictures come and go
    int x = R.x + 4;
    const int y = R.y + R.h - kHeadH + 1, h = kHeadH - 2;
    auto place = [&](int w) { const gui_rect_t r = gui_rect(x, y, w, h); x += w + 4; return r; };
    v.r[2] = place(42);
    if (wg_button(&c, WG_ID(F_RM_SCOPE, 0), v.r[2], "Scope", v.scope)) v.scope = !v.scope;
    if (c.hot == WG_ID(F_RM_SCOPE, 0)) wg_set_hint(&c, "The oscilloscope: the output now, a repeating sound held still (no room: a taller window)");
    v.r[3] = place(36);
    if (wg_button(&c, WG_ID(F_RM_SCOPE, 1), v.r[3], "Wave", v.wave)) v.wave = !v.wave;
    if (c.hot == WG_ID(F_RM_SCOPE, 1)) wg_set_hint(&c, "The waveform viewer: the output's last seconds, to hold and zoom into");
    v.r[4] = place(36);
    if (wg_button(&c, WG_ID(F_RM_SCOPE, 2), v.r[4], "Hold", v.hold)) set_hold(!v.hold, rate);
    if (c.hot == WG_ID(F_RM_SCOPE, 2)) wg_set_hint(&c, "Hold: both pictures stop, the sound goes on. A click in the wave: the scope shows that place");
    char text[48];
    auto choice = [&](int index, int &at, int n, const char *hint) {
        const int s = wg_stepper(&c, WG_ID(F_RM_SCOPE, index), place(86), text);
        if (s) at = std::max(0, std::min(n - 1, at + s));
        if (c.hot == WG_ID(F_RM_SCOPE, index)) wg_set_hint(&c, "%s", hint);
    };
    if (v.time) std::snprintf(text, sizeof text, "Time %d ms", kTimes[v.time]); else std::snprintf(text, sizeof text, "Time Auto");
    choice(3, v.time, kNTimes, "The scope's width. Auto: four cycles of the last note played");
    if (v.level) std::snprintf(text, sizeof text, "Level x%d", kLevels[v.level]); else std::snprintf(text, sizeof text, "Level Fit");
    choice(4, v.level, kNLevels, "The pictures' height. Fit: as tall as the box. x1: the box is the output's full scale");
    const Src s = source();
    const double secs = v.hold ? v.wave_s : 0.5;
    const int pk = peak_of(s, v.hold ? v.wave_start : static_cast<double>(s.end) - secs * rate, secs * rate);
    if (pk >= 32767) std::snprintf(text, sizeof text, "peak 0 dB CLIP");
    else if (pk > 0) std::snprintf(text, sizeof text, "peak %.1f dB", 20.0 * std::log10(pk / 32768.0));
    else std::snprintf(text, sizeof text, "silent");
    const int tw = wg_text_w(&c, text, true);
    if (x + tw < R.x + R.w - 4) wg_text_small(&c, R.x + R.w - 5 - tw, y + 9, text, pk >= 32767 ? t.warn : t.dim);

    // the pictures
    const int body = R.h - kHeadH - 2;
    const double hz = 440.0 * std::pow(2.0, (note - 69) / 12.0);
    v.span = std::max(16.0, std::min(0.25 * rate, v.time ? kTimes[v.time] * 0.001 * rate : 4.0 * rate / hz));
    if (body < 28 || !(v.scope || v.wave)) return;
    const int W = R.w - 8, sw = v.scope && v.wave ? W * 2 / 5 : W;
    if (v.scope) v.r[0] = gui_rect(R.x + 4, R.y + 2, sw, body);
    if (v.wave) v.r[1] = v.scope ? gui_rect(R.x + 8 + sw, R.y + 2, W - sw - 4, body) : gui_rect(R.x + 4, R.y + 2, W, body);

    if (v.wave) wave_input(c, v.r[1], rate);                                // (first: a click there moves the scope's picture too)
    const Src now = source();                                               // (that click may just have held it)
    if (v.hold) keep_in(v.start, v.span, now); else v.start = trigger(now, v.span);
    if (v.scope) {
        const int id = WG_ID(F_RM_SCOPE, 10);
        wg_behavior(&c, id, v.r[0], false);
        if (c.hot == id) {
            if (c.in->wheel) v.time = std::max(0, std::min(kNTimes - 1, v.time - c.in->wheel));
            wg_set_hint(&c, "The output %s (blue left, behind it right, before the volume). Wheel: its width", v.hold ? "held" : "now");
        }
        draw_box(c, v.r[0], now, v.start, v.span, rate, 0);
    }
    if (v.wave) {
        const gui_rect_t B = v.r[1];
        const double span = v.wave_s * rate, step = span / B.w;
        // running: its columns stay on the same frames as it moves (else the peaks flicker)
        const double start = v.hold ? v.wave_start : std::floor((static_cast<double>(now.end) - span) / step) * step;
        draw_box(c, B, now, start, span, rate, 1);
        if (v.hold && v.scope) {                                            // what the scope shows, marked
            const double a = (v.start - start) / step, b = (v.start + v.span - start) / step;
            if (a >= 0 && a < B.w) wg_fill(&c, gui_rect(B.x + static_cast<int>(a), B.y, 1, B.h), t.text);
            if (b >= a + 2 && b >= 0 && b < B.w) wg_fill(&c, gui_rect(B.x + static_cast<int>(b), B.y, 1, B.h), t.dim);
        }
    }
}

gui_rect_t rect(int what) { return what >= 0 && what < 5 ? v.r[what] : gui_rect(0, 0, 0, 0); }
double trace_start() { return v.start; }
double trace_span() { return v.span; }
double wave_seconds() { return v.wave_s; }
bool held() { return v.hold; }

}  // namespace studio::scope
