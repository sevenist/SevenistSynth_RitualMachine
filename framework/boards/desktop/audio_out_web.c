#ifdef __EMSCRIPTEN__
// Web page, the audio output (hal/hal_audio_out.h), in place of audio_out_sim.c. The app renders on the page's one thread, a little
// ahead, and the blocks go by message to an AudioWorklet (audio_out_web.js), which plays them on the browser's audio thread and asks for
// more. No shared memory: that needs headers many hosts, GitHub Pages among them, do not send.
//
// How far ahead (`target`): enough for the longest time the page is busy with something else. It starts at START_FRAMES and grows by
// GROW_FRAMES each time the queue ran dry, up to MAX_FRAMES. A page can set the start: Module.audioBuffer, in frames.
// While no sound can play (the browser has not allowed it yet, or stopped it) blocks are rendered by the clock and dropped: the engine's
// time is the app's (audio_millis), and the machine must not freeze.
#include "boards/desktop/audio_out_web.h"
#include <emscripten.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hal/hal_audio_in.h"
#include "hal/hal_audio_out.h"
#include "hal/hal_mem.h"

#define CHUNK 128                       // frames a render: the browser's own block
#define START_FRAMES 1536               // 32 ms at 48 kHz
#define GROW_FRAMES 384
#define MAX_FRAMES 6144
#define MAX_CHUNKS (MAX_FRAMES / CHUNK)

// audio_out_web.js
extern int  web_audio_open(int rate);
extern void web_audio_close(void);
extern int  web_audio_queued(void);     // frames sent and not played yet; -1: no sound can play now
extern int  web_audio_dry(void);        // how many times the queue ran dry since the start
extern int  web_audio_start_frames(void);
extern void web_audio_send(const int16_t *stereo, int frames);

static audio_render_fn g_render;
static void (*g_on_pump)(void);
static int g_rate, g_target, g_dry, g_peak;
static double g_clock;                  // ms: up to when the dropped blocks were rendered
static int16_t g_buf[MAX_CHUNKS * CHUNK * 2];

static void render(int16_t *out, int frames) {
    g_render(out, frames);
    for (int i = 0; i < frames * 2; i++) {
        const int v = out[i] < 0 ? -(int)out[i] : out[i];
        if (v > g_peak) g_peak = v;
    }
}

void audio_out_web_on_pump(void (*fn)(void)) { g_on_pump = fn; }

EMSCRIPTEN_KEEPALIVE void audio_out_web_pump(void) {
    if (!g_render) return;
    if (g_on_pump) g_on_pump();
    const double now = emscripten_get_now();
    const int queued = web_audio_queued();
    if (queued < 0) {                                        // by the clock, dropped; after a long pause (a hidden tab) not all of it
        if (now - g_clock > 100) g_clock = now - 100;
        const double step = CHUNK * 1000.0 / g_rate;
        while (g_clock + step <= now) { render(g_buf, CHUNK); g_clock += step; }
        return;
    }
    g_clock = now;
    const int dry = web_audio_dry();
    if (dry != g_dry) {
        g_dry = dry;
        g_target = g_target + GROW_FRAMES > MAX_FRAMES ? MAX_FRAMES : g_target + GROW_FRAMES;
    }
    int n = (g_target - queued + CHUNK - 1) / CHUNK;
    if (n > MAX_CHUNKS) n = MAX_CHUNKS;
    if (n <= 0) return;
    for (int i = 0; i < n; i++) render(g_buf + i * CHUNK * 2, CHUNK);
    web_audio_send(g_buf, n * CHUNK);
}

void audio_out_web_block(void) {
    static int16_t block[CHUNK * 2];                         // (not g_buf: the pump may be filling it)
    if (!g_render) return;
    render(block, CHUNK);
    if (web_audio_queued() >= 0) web_audio_send(block, CHUNK);
}

// For the page's status line.
EMSCRIPTEN_KEEPALIVE int audio_out_web_target(void) { return g_target; }
EMSCRIPTEN_KEEPALIVE int audio_out_web_gaps(void) { return g_dry; }

bool audio_out_start(audio_render_fn fn, int sample_rate) {
    if (!fn || g_render) return false;
    g_rate = sample_rate;
    g_target = web_audio_start_frames();
    if (g_target <= 0) g_target = START_FRAMES;
    if (g_target > MAX_FRAMES) g_target = MAX_FRAMES;
    g_dry = 0;
    g_clock = emscripten_get_now();
    g_render = fn;
    if (!web_audio_open(sample_rate)) fprintf(stderr, "audio: this browser gives the page no sound\n");
    return true;                                             // (without sound too: the engine runs by the clock)
}

void audio_out_stop(void) {
    g_render = NULL;
    web_audio_close();
}

int audio_out_sim_peak(void) { const int p = g_peak; g_peak = 0; return p; }     // (panel_sim.h: the VU meter)
void audio_out_set_report(audio_report_fn report) { (void)report; }

// The input (hal/hal_audio_in.h): no microphone in the page yet.
bool audio_in_set(bool on, int jack, int gain_db) { (void)jack; (void)gain_db; return !on; }
void audio_in_read(int16_t *stereo, int frames) { memset(stereo, 0, (size_t)frames * 4); }

void *mem_bulk_alloc(size_t bytes) { return calloc(1, bytes); }
#endif // __EMSCRIPTEN__
