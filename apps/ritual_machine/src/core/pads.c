#include "core/pads.h"
#include "core/fine_step.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void pad_default(pad_t *p) {
    memset(p, 0, sizeof *p);
    p->mode = PAD_ONESHOT;
    p->tail_ms = 20;
    p->level = 80;
    p->cut = 100;
}

const char *pad_file_base(const char *name) {
    const char *s = strrchr(name, '/');
    return s ? s + 1 : name;
}

void pads_init(pads_t *ps) { for (int i = 0; i < PAD_COUNT; i++) pad_default(&ps->pad[i]); rack_init_fx(&ps->fx); }

void pad_label(int pad, char *out, int n) {
    if (pad < 0 || pad >= PAD_COUNT) { snprintf(out, (size_t)n, "--"); return; }
    snprintf(out, (size_t)n, "%c%d", 'A' + pad / PADS_PER_BANK, pad % PADS_PER_BANK + 1);
}

static const char *const labels[PADP_COUNT] = {"Smp", "Mode", "Strt", "End", "Loop", "Tail", "Tune", "Fine", "Lvl", "Pan", "Cut", "Res", "Chok", "Mute", "Grid", "LStr", "XFad", "XPos", "From", "Next", "Sync", "Snap", "Bus", "Poly", "Rpt"};
static const char *const bus_names[PAD_BUSES] = {"Dry", "FXA", "FXB", "FXC"};
static const char *const bus_toks[PAD_BUSES]  = {"dry", "a", "b", "c"};
static const char *const mode_names[PAD_MODE_COUNT] = {"One", "Gate", "Togl"};
static const char *const mode_toks[PAD_MODE_COUNT]  = {"one", "gate", "toggle"};
static const char *const loop_names[PAD_LOOP_COUNT] = {"Off", "Trim", "File"};
static const char *const grid_names[PAD_GRID_COUNT] = {"Off", "Beat", "2Bt", "Bar", "2Bar", "3Bar", "4Bar", "5Bar", "6Bar", "7Bar", "8Bar"};
static const char *const grid_toks[PAD_GRID_COUNT]  = {"off", "beat", "2beat", "bar", "2bar", "3bar", "4bar", "5bar", "6bar", "7bar", "8bar"};
static const char *const snap_names[PAD_SNAP_COUNT] = {"Off", "Beat", "1/16", "Atk", "Zero"};
static const char *const snap_toks[PAD_SNAP_COUNT]  = {"off", "beat", "16th", "attack", "zero"};

static const char *const repeat_names[PAD_REP_COUNT] = {"Off", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
static const char *const repeat_toks[PAD_REP_COUNT]  = {"off", "4", "8", "8t", "16", "16t", "32"};
int pad_repeat_div(int repeat) { static const uint8_t d[PAD_REP_COUNT] = {0, 1, 2, 3, 4, 6, 8}; return repeat > 0 && repeat < PAD_REP_COUNT ? d[repeat] : 0; }
int pad_grid_beats(int grid) { return grid <= PAD_GRID_OFF || grid >= PAD_GRID_COUNT ? 0 : grid == PAD_GRID_BEAT ? 1 : grid == PAD_GRID_2BEAT ? 2 : 4 * (grid - PAD_GRID_BAR + 1); }
static const char *const next_names[PAD_NEXT_COUNT] = {"Off", "Up", "Down", "Left", "Right"};
static const char *const next_toks[PAD_NEXT_COUNT]  = {"off", "up", "down", "left", "right"};

uint32_t pad_end(const pad_t *p, uint32_t frames) {
    uint32_t e = p->end && p->end < frames ? p->end : frames;
    return e > p->start + 1 ? e : p->start + 2;
}

uint32_t pad_lstart(const pad_t *p, uint32_t frames) {
    const uint32_t e = pad_end(p, frames);
    const uint32_t l = p->lstart > p->start ? p->lstart : p->start;
    return l + 1 < e ? l : e - 2;
}

uint32_t pad_fit_region(const pad_t *p, uint32_t frames, uint32_t file_ls, uint32_t file_le) {
    if (p->loop == PAD_LOOP_FILE && file_le > file_ls && file_le <= frames) return file_le - file_ls;
    const uint32_t e = pad_end(p, frames), s = p->loop == PAD_LOOP_TRIM ? pad_lstart(p, frames) : p->start;
    return e > s ? e - s : 0;
}

uint32_t pad_fit_ppm(uint32_t region, uint32_t rate, int beats, int bpm) {
    if (!region || !rate || beats < 1 || bpm < 1) return 0;
    const uint64_t target = ((uint64_t)beats * 60u * rate + (uint32_t)bpm / 2) / (uint32_t)bpm;   // frames, at the file's rate
    const uint64_t ppm = (target * 1000000u + region / 2) / region;
    return ppm > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)ppm;
}

const char *pad_param_label(pad_param_t k) { return k >= 0 && k < PADP_COUNT ? labels[k] : "?"; }

float pad_cut_hz(const pad_t *p) { return p->cut >= 100 ? 0.0f : 20.0f * powf(1000.0f, p->cut / 100.0f); }

// A trim point (frames) as a time when the sample is known.
static void fmt_trim(uint32_t at, uint32_t frames, uint32_t rate, char *out, int n) {
    if (!frames || !rate) { snprintf(out, (size_t)n, "--"); return; }
    const double s = (double)at / rate;
    if (s < 1.0) snprintf(out, (size_t)n, "%dms", (int)(s * 1000.0 + 0.5));
    else         snprintf(out, (size_t)n, "%.2fs", s);
}

void pad_param_format(const pad_t *p, pad_param_t k, uint32_t frames, uint32_t rate, char *out, int n) {
    switch (k) {
        case PADP_FILE:  snprintf(out, (size_t)n, "%s", p->file[0] ? pad_file_base(p->file) : "--"); break;
        case PADP_MODE:  snprintf(out, (size_t)n, "%s", mode_names[p->mode % PAD_MODE_COUNT]); break;
        case PADP_START: fmt_trim(p->start, frames, rate, out, n); break;
        case PADP_END:   fmt_trim(pad_end(p, frames), frames, rate, out, n); break;
        case PADP_LSTART: fmt_trim(pad_lstart(p, frames), frames, rate, out, n); break;
        case PADP_XFADE: if (p->xfade_ms) snprintf(out, (size_t)n, "%dms", p->xfade_ms); else snprintf(out, (size_t)n, "Off"); break;
        case PADP_XPOS:  snprintf(out, (size_t)n, "%s", p->xpost ? "Post" : "Pre"); break;
        case PADP_FROM:  snprintf(out, (size_t)n, "%s", p->from ? "Loop" : "Start"); break;
        case PADP_NEXT:  snprintf(out, (size_t)n, "%s", next_names[p->next % PAD_NEXT_COUNT]); break;
        case PADP_BUS:   snprintf(out, (size_t)n, "%s", bus_names[p->bus % PAD_BUSES]); break;
        case PADP_SYNC:  snprintf(out, (size_t)n, "%s", p->sync ? "Loop" : "Off"); break;
        case PADP_POLY:  snprintf(out, (size_t)n, "%s", p->poly ? "On" : "Off"); break;
        case PADP_REPEAT: snprintf(out, (size_t)n, "%s", repeat_names[p->repeat % PAD_REP_COUNT]); break;
        case PADP_SNAP:  snprintf(out, (size_t)n, "%s", snap_names[p->snap % PAD_SNAP_COUNT]); break;
        case PADP_LOOP:  snprintf(out, (size_t)n, "%s", loop_names[p->loop % PAD_LOOP_COUNT]); break;
        case PADP_TAIL:  snprintf(out, (size_t)n, "%dms", p->tail_ms); break;
        case PADP_TUNE:  snprintf(out, (size_t)n, "%+dst", p->tune); break;
        case PADP_FINE:  snprintf(out, (size_t)n, "%+dc", p->fine); break;
        case PADP_LEVEL: snprintf(out, (size_t)n, "%d%%", p->level); break;
        case PADP_PAN:   if (p->pan) snprintf(out, (size_t)n, "%c%d", p->pan < 0 ? 'L' : 'R', abs(p->pan)); else snprintf(out, (size_t)n, "C"); break;
        case PADP_CUT: {
            const float hz = pad_cut_hz(p);
            if (hz <= 0.0f) snprintf(out, (size_t)n, "Off");
            else if (hz < 1000.0f) snprintf(out, (size_t)n, "%dHz", (int)(hz + 0.5f));
            else snprintf(out, (size_t)n, "%.1fk", hz / 1000.0f);
        } break;
        case PADP_RES:   snprintf(out, (size_t)n, "%d%%", p->res); break;
        case PADP_CHOKE: if (p->choke) snprintf(out, (size_t)n, "%d", p->choke); else snprintf(out, (size_t)n, "--"); break;
        case PADP_MUTE:  snprintf(out, (size_t)n, "%s", p->mute ? "On" : "Off"); break;
        case PADP_GRID:  snprintf(out, (size_t)n, "%s", grid_names[p->grid % PAD_GRID_COUNT]); break;
        default:         snprintf(out, (size_t)n, "?"); break;
    }
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// The tail steps by 5 ms up to 50, 10 up to 200, then 50 (up to 2 s).
static int tail_step(int ms, int dir) {
    const int st = dir > 0 ? (ms < 50 ? 5 : ms < 200 ? 10 : 50) : (ms <= 50 ? 5 : ms <= 200 ? 10 : 50);
    return clampi(ms + dir * fine_int_step(st), 0, 2000);
}

static int64_t clampl(int64_t v, int64_t lo, int64_t hi) { return v < lo ? lo : v > hi ? hi : v; }

// A trim point moved to `v` (frames), kept in order: start < loop start < end - 1 <= the file.
void pad_set_trim(pad_t *p, pad_param_t k, int64_t v, uint32_t frames) {
    if (frames < 4) return;
    const uint32_t e = pad_end(p, frames);
    switch (k) {
        case PADP_START:  p->start = (uint32_t)clampl(v, 0, (int64_t)e - 2); break;
        case PADP_END: {
            const uint32_t ne = (uint32_t)clampl(v, (int64_t)p->start + 2, frames);
            p->end = ne >= frames ? 0 : ne;                                  // the file's end follows the file
        } break;
        case PADP_LSTART: p->lstart = (uint32_t)clampl(v, p->start, (int64_t)e - 2); break;
        default: break;
    }
}

bool pad_param_adjust(pad_t *p, pad_param_t k, int dir, uint32_t frames) {
    const pad_t old = *p;
    const int d = dir > 0 ? 1 : -1;
    const int64_t tstep = g_fine_step ? (frames / 1000 ? frames / 1000 : 1) : (frames / 200 ? frames / 200 : 1);
    switch (k) {
        case PADP_MODE:  p->mode = (uint8_t)((p->mode + PAD_MODE_COUNT + d) % PAD_MODE_COUNT); break;
        case PADP_START: pad_set_trim(p, k, (int64_t)p->start + d * tstep, frames); break;
        case PADP_END:   pad_set_trim(p, k, (int64_t)pad_end(p, frames) + d * tstep, frames); break;
        case PADP_LSTART: pad_set_trim(p, k, (int64_t)pad_lstart(p, frames) + d * tstep, frames); break;
        case PADP_XFADE: p->xfade_ms = (uint16_t)tail_step(p->xfade_ms, d); break;
        case PADP_XPOS:  p->xpost = !p->xpost; break;
        case PADP_FROM:  p->from = !p->from; break;
        case PADP_NEXT:  p->next = (uint8_t)((p->next + PAD_NEXT_COUNT + d) % PAD_NEXT_COUNT); break;
        case PADP_BUS:   p->bus = (uint8_t)((p->bus + PAD_BUSES + d) % PAD_BUSES); break;
        case PADP_SYNC:  p->sync = !p->sync; break;
        case PADP_POLY:  p->poly = !p->poly; break;
        case PADP_REPEAT: p->repeat = (uint8_t)((p->repeat + PAD_REP_COUNT + d) % PAD_REP_COUNT); break;
        case PADP_SNAP:  p->snap = (uint8_t)((p->snap + PAD_SNAP_COUNT + d) % PAD_SNAP_COUNT); break;
        case PADP_LOOP:  p->loop = (uint8_t)((p->loop + PAD_LOOP_COUNT + d) % PAD_LOOP_COUNT); break;
        case PADP_TAIL:  p->tail_ms = (uint16_t)tail_step(p->tail_ms, d); break;
        case PADP_TUNE:  p->tune = (int8_t)clampi(p->tune + d, -24, 24); break;
        case PADP_FINE:  p->fine = (int8_t)clampi(p->fine + d, -50, 50); break;
        case PADP_LEVEL: p->level = (uint8_t)clampi(p->level + d * fine_int_step(5), 0, 100); break;
        case PADP_PAN:   p->pan = (int8_t)clampi(p->pan + d * fine_int_step(5), -50, 50); break;
        case PADP_CUT:   p->cut = (uint8_t)clampi(p->cut + d * fine_int_step(2), 0, 100); break;
        case PADP_RES:   p->res = (uint8_t)clampi(p->res + d * fine_int_step(5), 0, 100); break;
        case PADP_CHOKE: p->choke = (uint8_t)((p->choke + PAD_CHOKES + 1 + d) % (PAD_CHOKES + 1)); break;
        case PADP_MUTE:  p->mute = !p->mute; break;
        case PADP_GRID:  p->grid = (uint8_t)clampi(p->grid + d, 0, PAD_GRID_COUNT - 1); break;
        default: break;
    }
    return memcmp(&old, p, sizeof old) != 0;
}

bool pad_param_set_norm(pad_t *p, pad_param_t k, float x, uint32_t frames) {
    const pad_t old = *p;
    x = x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
    const int v100 = (int)(x * 100.0f + 0.5f);
    const int64_t at = (int64_t)((double)x * frames + 0.5);
    switch (k) {
        case PADP_MODE:  p->mode = (uint8_t)clampi((int)(x * PAD_MODE_COUNT), 0, PAD_MODE_COUNT - 1); break;
        case PADP_START: case PADP_END: case PADP_LSTART: pad_set_trim(p, k, at, frames); break;
        case PADP_XFADE: p->xfade_ms = (uint16_t)(x * x * 2000.0f + 0.5f); break;
        case PADP_XPOS:  p->xpost = x >= 0.5f; break;
        case PADP_FROM:  p->from = x >= 0.5f; break;
        case PADP_NEXT:  p->next = (uint8_t)clampi((int)(x * PAD_NEXT_COUNT), 0, PAD_NEXT_COUNT - 1); break;
        case PADP_BUS:   p->bus = (uint8_t)clampi((int)(x * PAD_BUSES), 0, PAD_BUSES - 1); break;
        case PADP_SYNC:  p->sync = x >= 0.5f; break;
        case PADP_POLY:  p->poly = x >= 0.5f; break;
        case PADP_REPEAT: p->repeat = (uint8_t)clampi((int)(x * PAD_REP_COUNT), 0, PAD_REP_COUNT - 1); break;
        case PADP_SNAP:  p->snap = (uint8_t)clampi((int)(x * PAD_SNAP_COUNT), 0, PAD_SNAP_COUNT - 1); break;
        case PADP_LOOP:  p->loop = (uint8_t)clampi((int)(x * PAD_LOOP_COUNT), 0, PAD_LOOP_COUNT - 1); break;
        case PADP_TAIL:  p->tail_ms = (uint16_t)(x * x * 2000.0f + 0.5f); break;
        case PADP_TUNE:  p->tune = (int8_t)clampi((int)lroundf(x * 48.0f) - 24, -24, 24); break;
        case PADP_FINE:  p->fine = (int8_t)clampi((int)lroundf(x * 100.0f) - 50, -50, 50); break;
        case PADP_LEVEL: p->level = (uint8_t)v100; break;
        case PADP_PAN:   p->pan = (int8_t)(v100 - 50); break;
        case PADP_CUT:   p->cut = (uint8_t)v100; break;
        case PADP_RES:   p->res = (uint8_t)v100; break;
        case PADP_CHOKE: p->choke = (uint8_t)clampi((int)(x * (PAD_CHOKES + 1)), 0, PAD_CHOKES); break;
        case PADP_MUTE:  p->mute = x >= 0.5f; break;
        case PADP_GRID:  p->grid = (uint8_t)clampi((int)(x * PAD_GRID_COUNT), 0, PAD_GRID_COUNT - 1); break;
        default: break;
    }
    return memcmp(&old, p, sizeof old) != 0;
}

float pad_param_norm(const pad_t *p, pad_param_t k, uint32_t frames) {
    switch (k) {
        case PADP_START:  return frames ? (float)p->start / (float)frames : -1.0f;
        case PADP_END:    return frames ? (p->end ? (float)p->end / (float)frames : 1.0f) : -1.0f;      // (0: the file's end)
        case PADP_LSTART: return frames ? (float)p->lstart / (float)frames : -1.0f;
        case PADP_XFADE:  return sqrtf((float)p->xfade_ms / 2000.0f);
        case PADP_TAIL:   return sqrtf((float)p->tail_ms / 2000.0f);
        case PADP_TUNE:   return (float)(p->tune + 24) / 48.0f;
        case PADP_FINE:   return (float)(p->fine + 50) / 100.0f;
        case PADP_LEVEL:  return (float)p->level / 100.0f;
        case PADP_PAN:    return (float)(p->pan + 50) / 100.0f;
        case PADP_CUT:    return (float)p->cut / 100.0f;
        case PADP_RES:    return (float)p->res / 100.0f;
        default:          return -1.0f;
    }
}

/* ---------------- snap ---------------- */

uint32_t pad_snap_origin(const pad_t *p, pad_param_t k, uint32_t frames) {
    if (k == PADP_START) return 0;
    if (k == PADP_END && p->loop == PAD_LOOP_TRIM) return pad_lstart(p, frames);
    return p->start;
}

int64_t pad_snap_grid(const pad_t *p, pad_param_t k, uint32_t v, int dir, uint32_t frames, uint32_t rate, int bpm) {
    if ((p->snap != PAD_SNAP_BEAT && p->snap != PAD_SNAP_16TH) || !rate || bpm <= 0) return -1;
    // a beat as it is heard, in the file's frames: the pad plays 2^(tune / 12) file frames per frame of the file's rate (engine_synth.cpp,
    // pad_blob). Kept as a fraction: the points are q x unit rounded, so a long loop does not drift by the rounding of one beat.
    double unit = (double)rate * 60.0 / (double)bpm * pow(2.0, (p->tune * 100 + p->fine) / 1200.0);
    if (p->snap == PAD_SNAP_16TH) unit /= 4.0;
    if (unit < 2.0) return -1;
    const int64_t o = pad_snap_origin(p, k, frames);
    const double rel = (double)((int64_t)v - o);            // half a frame of slack: `v` is itself a rounded point
    const double q = dir > 0 ? floor((rel + 0.5) / unit) + 1.0 : dir < 0 ? ceil((rel - 0.5) / unit) - 1.0 : floor(rel / unit + 0.5);
    return o + (int64_t)llround(q * unit);
}

/* ---------------- chopping ---------------- */

#define CHOP_GAP 64                                         // the shortest slice, in frames

static const char *const chop_names[CHOP_MODE_COUNT] = {"Equal", "Trans", "Grid", "Manual"};
static const char *const div_names[CHOP_DIVS] = {"1/16", "1/8", "1/4", "1/2", "Bar"};
static const uint8_t div_quarters_x4[CHOP_DIVS] = {1, 2, 4, 8, 16};    // in 1/16 notes

const char *pad_chop_mode_name(int mode) { return mode >= 0 && mode < CHOP_MODE_COUNT ? chop_names[mode] : "?"; }
const char *pad_chop_div_name(int div) { return div >= 0 && div < CHOP_DIVS ? div_names[div] : "?"; }

void pad_chop_init(pad_chop_t *c, int pad) {
    memset(c, 0, sizeof *c);
    c->mode = CHOP_EQUAL;
    c->n = 4;
    c->sens = 50;
    c->div = 2;
    c->to = (uint8_t)(pad + 1 < PAD_COUNT ? pad + 1 : pad);
}

uint32_t pad_chop_unit(int div, uint32_t rate, int bpm) {
    if (bpm <= 0 || !rate) return 0;
    return (uint32_t)((uint64_t)rate * 60u * div_quarters_x4[div % CHOP_DIVS] / 4u / (uint64_t)bpm);
}

void pad_chop_compute(pad_chop_t *c, uint32_t start, uint32_t end, uint32_t rate, int bpm, const uint32_t *on, const uint16_t *str, int n_on) {
    if (c->mode == CHOP_MANUAL) return;
    c->n_cuts = 0;
    c->sel = 0;
    c->pending = false;
    if (end <= start + 2 * CHOP_GAP) return;
    const uint32_t len = end - start;
    if (c->mode == CHOP_EQUAL) {
        const int n = c->n < 2 ? 2 : c->n > PAD_CHOP_MAX ? PAD_CHOP_MAX : c->n;
        for (int k = 1; k < n; k++) {
            const uint32_t at = start + (uint32_t)((uint64_t)len * (uint64_t)k / (uint64_t)n);
            if (at - (c->n_cuts ? c->cut[c->n_cuts - 1] : start) >= CHOP_GAP && end - at >= CHOP_GAP) c->cut[c->n_cuts++] = at;
        }
    } else if (c->mode == CHOP_GRID) {
        if (bpm <= 0 || !rate) return;
        const uint64_t step = (uint64_t)rate * 60u * div_quarters_x4[c->div % CHOP_DIVS] / 4u / (uint64_t)bpm;   // frames per slice
        if (step < CHOP_GAP) return;
        for (uint64_t at = start + step; at + CHOP_GAP <= end && c->n_cuts < PAD_CHOP_MAX - 1; at += step) c->cut[c->n_cuts++] = (uint32_t)at;
    } else if (c->mode == CHOP_TRANSIENT) {
        if (n_on < 0) { c->pending = true; return; }
        const int thr = 3000 - c->sens * 27;                                    // sensitivity 0: rises of 30 dB only; 100: 3 dB
        uint32_t f[PAD_CHOP_MAX - 1];
        uint16_t sv[PAD_CHOP_MAX - 1];
        int k = 0;
        for (int i = 0; i < n_on; i++) {
            if (str[i] < thr || on[i] < start + CHOP_GAP || on[i] + CHOP_GAP > end) continue;
            if (k < PAD_CHOP_MAX - 1) { f[k] = on[i]; sv[k] = str[i]; k++; continue; }
            int weakest = 0;                                                    // too many: keep the strongest
            for (int j = 1; j < k; j++) if (sv[j] < sv[weakest]) weakest = j;
            if (str[i] > sv[weakest]) { f[weakest] = on[i]; sv[weakest] = str[i]; }
        }
        for (int i = 1; i < k; i++)                                             // by frame
            for (int j = i; j > 0 && f[j] < f[j - 1]; j--) { const uint32_t t = f[j]; f[j] = f[j - 1]; f[j - 1] = t; }
        for (int i = 0; i < k; i++)
            if (f[i] - (c->n_cuts ? c->cut[c->n_cuts - 1] : start) >= CHOP_GAP) c->cut[c->n_cuts++] = f[i];
    }
}

bool pad_chop_add(pad_chop_t *c, uint32_t at, uint32_t start, uint32_t end) {
    if (c->n_cuts >= PAD_CHOP_MAX - 1 || at < start + CHOP_GAP || at + CHOP_GAP > end) return false;
    int i = 0;
    while (i < c->n_cuts && c->cut[i] < at) i++;
    if ((i > 0 && at - c->cut[i - 1] < CHOP_GAP) || (i < c->n_cuts && c->cut[i] - at < CHOP_GAP)) return false;
    for (int k = c->n_cuts; k > i; k--) c->cut[k] = c->cut[k - 1];
    c->cut[i] = at;
    c->n_cuts++;
    c->sel = (uint8_t)i;
    return true;
}

bool pad_chop_del(pad_chop_t *c) {
    if (!c->n_cuts) return false;
    const int i = c->sel < c->n_cuts ? c->sel : c->n_cuts - 1;
    for (int k = i; k + 1 < c->n_cuts; k++) c->cut[k] = c->cut[k + 1];
    c->n_cuts--;
    if (c->sel && c->sel >= c->n_cuts) c->sel = (uint8_t)(c->n_cuts ? c->n_cuts - 1 : 0);
    return true;
}

bool pad_chop_move(pad_chop_t *c, int64_t delta, uint32_t start, uint32_t end) {
    if (!c->n_cuts) return false;
    const int i = c->sel < c->n_cuts ? c->sel : c->n_cuts - 1;
    const int64_t lo = (int64_t)(i ? c->cut[i - 1] : start) + CHOP_GAP, hi = (int64_t)(i + 1 < c->n_cuts ? c->cut[i + 1] : end) - CHOP_GAP;
    int64_t v = (int64_t)c->cut[i] + delta;
    v = v < lo ? lo : v > hi ? hi : v;
    if ((uint32_t)v == c->cut[i]) return false;
    c->cut[i] = (uint32_t)v;
    return true;
}

int pad_chop_apply(pads_t *ps, int src, const pad_chop_t *c, uint32_t frames) {
    if (src < 0 || src >= PAD_COUNT || frames < 4) return 0;
    const pad_t base = ps->pad[src];                                            // (the source may be among the targets)
    const uint32_t start = base.start, end = pad_end(&base, frames);
    int written = 0;
    for (int k = 0; k <= c->n_cuts && c->to + k < PAD_COUNT; k++) {
        pad_t *d = &ps->pad[c->to + k];
        *d = base;
        d->start = k ? c->cut[k - 1] : start;
        const uint32_t e = k < c->n_cuts ? c->cut[k] : end;
        d->end = e >= frames ? 0 : e;
        d->loop = PAD_LOOP_OFF;
        d->lstart = 0;
        d->xfade_ms = 0;
        d->next = PAD_NEXT_OFF;
        written++;
    }
    return written;
}

/* ---------------- pads.cfg ---------------- */

int pads_to_text(const pads_t *ps, char *buf, int cap) {
    pad_t d;
    pad_default(&d);
    int n = snprintf(buf, (size_t)cap, "# SevenCore pads (pads.cfg): one line per pad that differs from the defaults, the file name last\npads\n");
    for (int i = 0; i < PAD_COUNT && n < cap; i++) {
        const pad_t *p = &ps->pad[i];
        if (!memcmp(p, &d, sizeof d)) continue;
        char l[8], line[256];                                       // every setting changed + a 23-character name: about 200
        pad_label(i, l, sizeof l);
        int k = snprintf(line, sizeof line, "pad %s", l);
#define FIELD(cond, ...) if ((cond) && k < (int)sizeof line) k += snprintf(line + k, sizeof line - (size_t)k, __VA_ARGS__)
        FIELD(p->mode != d.mode, " mode %s", mode_toks[p->mode % PAD_MODE_COUNT]);
        FIELD(p->loop != d.loop, " loop %d", p->loop);
        FIELD(p->start != d.start, " start %lu", (unsigned long)p->start);
        FIELD(p->end != d.end, " end %lu", (unsigned long)p->end);
        FIELD(p->lstart != d.lstart, " lstart %lu", (unsigned long)p->lstart);
        FIELD(p->xfade_ms != d.xfade_ms, " xfade %d", p->xfade_ms);
        FIELD(p->xpost != d.xpost, " xpos %s", p->xpost ? "post" : "pre");
        FIELD(p->from != d.from, " from %s", p->from ? "loop" : "start");
        FIELD(p->next != d.next, " next %s", next_toks[p->next % PAD_NEXT_COUNT]);
        FIELD(p->bus != d.bus, " bus %s", bus_toks[p->bus % PAD_BUSES]);
        FIELD(p->sync != d.sync, " sync %d", p->sync);
        FIELD(p->snap != d.snap, " snap %s", snap_toks[p->snap % PAD_SNAP_COUNT]);
        FIELD(p->tail_ms != d.tail_ms, " tail %d", p->tail_ms);
        FIELD(p->tune != d.tune, " tune %d", p->tune);
        FIELD(p->fine != d.fine, " fine %d", p->fine);
        FIELD(p->level != d.level, " level %d", p->level);
        FIELD(p->pan != d.pan, " pan %d", p->pan);
        FIELD(p->cut != d.cut, " cut %d", p->cut);
        FIELD(p->res != d.res, " res %d", p->res);
        FIELD(p->choke != d.choke, " choke %d", p->choke);
        FIELD(p->mute != d.mute, " mute %d", p->mute);
        FIELD(p->grid != d.grid, " grid %s", grid_toks[p->grid % PAD_GRID_COUNT]);
        FIELD(p->poly != d.poly, " poly %d", p->poly);
        FIELD(p->repeat != d.repeat, " repeat %s", repeat_toks[p->repeat % PAD_REP_COUNT]);
        FIELD(p->file[0], " file %s", p->file);
#undef FIELD
        n += snprintf(buf + n, (size_t)(cap - n), "%s\n", line);
    }
    return n < cap ? n : cap - 1;
}

// "A1" .. "D16" -> 0..63, -1 when it is not a pad.
static int parse_label(const char *w) {
    const int bank = w[0] - 'A';
    const int num = atoi(w + 1);
    if (bank < 0 || bank >= PAD_BANKS || num < 1 || num > PADS_PER_BANK) return -1;
    return bank * PADS_PER_BANK + num - 1;
}

static void parse_pad(pad_t *p, const char *s) {
    pad_default(p);
    for (;;) {
        char key[16];
        int used = 0;
        while (*s == ' ' || *s == '\t') s++;
        if (!*s || *s == '\n' || *s == '\r' || sscanf(s, "%15s%n", key, &used) != 1) return;    // the line's end (%s would read on into the next one)
        s += used;
        while (*s == ' ' || *s == '\t') s++;
        if (!strcmp(key, "file")) {                                  // the rest of the line
            int len = 0;
            while (s[len] && s[len] != '\n' && s[len] != '\r') len++;
            while (len > 0 && s[len - 1] == '\t') len--;                 // (a name may end with a space: "1 - KICK .smp")
            if (len >= PAD_NAME_MAX) len = PAD_NAME_MAX - 1;
            memcpy(p->file, s, (size_t)len);
            p->file[len] = 0;
            return;
        }
        char val[16];
        if (!*s || *s == '\n' || *s == '\r' || sscanf(s, "%15s%n", val, &used) != 1) return;
        s += used;
        const int v = atoi(val);
        if (!strcmp(key, "mode")) { for (int m = 0; m < PAD_MODE_COUNT; m++) if (!strcmp(val, mode_toks[m])) p->mode = (uint8_t)m; }
        else if (!strcmp(key, "loop"))  p->loop = (uint8_t)clampi(v, 0, PAD_LOOP_COUNT - 1);
        else if (!strcmp(key, "start")) p->start = (uint32_t)strtoul(val, NULL, 10);
        else if (!strcmp(key, "end"))   p->end = (uint32_t)strtoul(val, NULL, 10);
        else if (!strcmp(key, "lstart")) p->lstart = (uint32_t)strtoul(val, NULL, 10);
        else if (!strcmp(key, "xfade")) p->xfade_ms = (uint16_t)clampi(v, 0, 2000);
        else if (!strcmp(key, "xpos"))  p->xpost = !strcmp(val, "post");
        else if (!strcmp(key, "from"))  p->from = !strcmp(val, "loop");
        else if (!strcmp(key, "next")) { for (int k = 0; k < PAD_NEXT_COUNT; k++) if (!strcmp(val, next_toks[k])) p->next = (uint8_t)k; }
        else if (!strcmp(key, "bus"))  { for (int k = 0; k < PAD_BUSES; k++) if (!strcmp(val, bus_toks[k])) p->bus = (uint8_t)k; }
        else if (!strcmp(key, "sync"))  p->sync = v != 0;
        else if (!strcmp(key, "snap")) { for (int k = 0; k < PAD_SNAP_COUNT; k++) if (!strcmp(val, snap_toks[k])) p->snap = (uint8_t)k; }
        else if (!strcmp(key, "tail"))  p->tail_ms = (uint16_t)clampi(v, 0, 2000);
        else if (!strcmp(key, "tune"))  p->tune = (int8_t)clampi(v, -24, 24);
        else if (!strcmp(key, "fine"))  p->fine = (int8_t)clampi(v, -50, 50);
        else if (!strcmp(key, "level")) p->level = (uint8_t)clampi(v, 0, 100);
        else if (!strcmp(key, "pan"))   p->pan = (int8_t)clampi(v, -50, 50);
        else if (!strcmp(key, "cut"))   p->cut = (uint8_t)clampi(v, 0, 100);
        else if (!strcmp(key, "res"))   p->res = (uint8_t)clampi(v, 0, 100);
        else if (!strcmp(key, "choke")) p->choke = (uint8_t)clampi(v, 0, PAD_CHOKES);
        else if (!strcmp(key, "mute"))  p->mute = v != 0;
        else if (!strcmp(key, "poly"))  p->poly = v != 0;
        else if (!strcmp(key, "repeat")) { for (int k = 0; k < PAD_REP_COUNT; k++) if (!strcmp(val, repeat_toks[k])) p->repeat = (uint8_t)k; }
        else if (!strcmp(key, "grid")) { for (int g = 0; g < PAD_GRID_COUNT; g++) if (!strcmp(val, grid_toks[g])) p->grid = (uint8_t)g; }
    }
}

void pad_parse(pad_t *p, const char *words) { parse_pad(p, words); }

// A line "pads" makes it a pads file; then every pad starts from its defaults and takes its line. (Two passes over the text: no copy
// of the 64 pads is needed to keep them when the file is something else.)
bool pads_from_text(pads_t *ps, const char *txt) {
    bool is_pads = false;
    for (const char *line = txt; line && *line && !is_pads; line = strchr(line, 10), line = line ? line + 1 : NULL) {
        char w1[16];
        is_pads = sscanf(line, "%15s", w1) == 1 && !strcmp(w1, "pads");
    }
    if (!is_pads) return false;
    for (int i = 0; i < PAD_COUNT; i++) pad_default(&ps->pad[i]);              // (the FX chains have their own file: untouched)
    for (const char *line = txt; line && *line; line = strchr(line, 10), line = line ? line + 1 : NULL) {
        char w1[16], w2[16];
        int used = 0;
        if (sscanf(line, "%15s %15s %n", w1, w2, &used) == 2 && !strcmp(w1, "pad") && used > 0) {
            const int i = parse_label(w2);
            if (i >= 0) parse_pad(&ps->pad[i], line + used);
        }
    }
    return true;
}

/* ---------------- padsfx.cfg: the FX chains ---------------- */

int pads_fx_to_text(const rack_t *fx, char *buf, int cap) {
    int n = snprintf(buf, (size_t)cap, "# SevenCore pads FX: route, then per module: fx <chain> <code> <its values>\npadsfx\nroute %d \n", fx->fx_route);
    for (int i = 0; i < fx->count && n < cap; i++) {
        const rack_slot_t *s = &fx->slot[i];
        n += snprintf(buf + n, (size_t)(cap - n), "fx %c %s", 'A' + (s->row < RACK_ROWS ? s->row : 0), rack_type_code((module_type_t)s->type));
        for (int k = 0; k < rack_mparam_count((module_type_t)s->type) && n < cap; k++) n += snprintf(buf + n, (size_t)(cap - n), " %g", (double)s->v[k]);
        if (n < cap) n += snprintf(buf + n, (size_t)(cap - n), "\n");
    }
    return n < cap ? n : cap - 1;
}

bool pads_fx_from_text(rack_t *fx, const char *txt) {
    bool ok = false;
    for (const char *line = txt; line && *line && !ok; line = strchr(line, 10), line = line ? line + 1 : NULL) ok = !strncmp(line, "padsfx", 6);
    if (!ok) return false;
    rack_init_fx(fx);
    for (const char *line = txt; line && *line; line = strchr(line, 10), line = line ? line + 1 : NULL) {
        int route = 0, used = 0;
        char chain = 0, code[8];
        if (sscanf(line, "route %d", &route) == 1) { fx->fx_route = (uint8_t)(route >= 0 && route < RACK_ROUTE_COUNT ? route : 0); continue; }
        if (sscanf(line, "fx %c %7s%n", &chain, code, &used) < 2 || chain < 'A' || chain >= 'A' + RACK_ROWS) continue;
        int type = MOD_TYPE_COUNT;
        for (int t = 0; t < MOD_TYPE_COUNT; t++) if (!strcmp(code, rack_type_code((module_type_t)t))) type = t;
        if (type == MOD_TYPE_COUNT || !rack_insert_row(fx, fx->count, chain - 'A', (module_type_t)type)) continue;
        rack_slot_t *s = &fx->slot[fx->count - 1];
        const char *p = line + used;
        for (int k = 0; k < rack_mparam_count((module_type_t)type); k++) {
            char *end = NULL;
            const float v = strtof(p, &end);
            if (end == p) break;
            s->v[k] = v;
            p = end;
        }
    }
    return true;
}
