#if defined(PLATFORM_SIM) && !defined(__EMSCRIPTEN__)     // (in a web page: audio_out_web.c)
// Desktop, the audio output (hal/hal_audio_out.h): the app's render function is called on SDL's audio thread; everything else in an
// app runs on the main thread. Also the desktop's large memory (hal/hal_mem.h): the heap. And the audio input (hal/hal_audio_in.h): the
// system's default microphone, an SDL capture device opened while the input is on, its own thread filling a ring the render empties.
// The output's peak feeds the VU meter of the drawn board (audio_out_sim_peak, panel_sim.c).
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hal/hal_audio_in.h"
#include "hal/hal_audio_out.h"
#include "hal/hal_mem.h"

static SDL_AudioDeviceID dev;
static audio_render_fn g_render;
static int g_rate;
static SDL_atomic_t g_peak;                                  // the highest sample since the panel last read it (audio_out_sim_peak)

// ---- the input: one writer (the capture device's thread), one reader (the output's thread, through audio_in_read) ----
#define IN_RING 8192                                         // frames (a power of two): a capture buffer arrives every ~11 ms
#define IN_LATENCY 1024                                      // frames: what may wait beyond the asked ones (more is dropped, oldest first)
static SDL_AudioDeviceID in_dev;
static int16_t in_ring[IN_RING * 2];
static SDL_atomic_t in_w, in_r;                              // frames written / read since the device opened
static SDL_atomic_t in_open;

static void capture_callback(void *userdata, Uint8 *stream, int len) {
    (void)userdata;
    const int16_t *x = (const int16_t *)stream;
    const int n = len / 4;
    unsigned w = (unsigned)SDL_AtomicGet(&in_w);              // (unsigned: the counts wrap)
    for (int i = 0; i < n; i++, w++) {
        const unsigned k = (w & (IN_RING - 1)) * 2;
        in_ring[k] = x[2 * i];
        in_ring[k + 1] = x[2 * i + 1];
    }
    SDL_AtomicSet(&in_w, (int)w);
}

void audio_in_read(int16_t *stereo, int frames) {
    const unsigned w = (unsigned)SDL_AtomicGet(&in_w), n = (unsigned)frames;
    unsigned r = (unsigned)SDL_AtomicGet(&in_r);
    if (SDL_AtomicGet(&in_open) && w - r >= n) {
        if (w - r > n + IN_LATENCY) r = w - n - IN_LATENCY;   // (behind, or the writer lapped the ring: the newest frames)
        for (unsigned i = 0; i < n; i++, r++) {
            const unsigned k = (r & (IN_RING - 1)) * 2;
            stereo[2 * i] = in_ring[k];
            stereo[2 * i + 1] = in_ring[k + 1];
        }
        SDL_AtomicSet(&in_r, (int)r);
        return;
    }
    memset(stereo, 0, (size_t)frames * 4);
}

bool audio_in_set(bool on, int jack, int gain_db) {
    (void)jack; (void)gain_db;                               // (the system's microphone, at the system's level)
    if (!on) {
        if (in_dev) { SDL_AtomicSet(&in_open, 0); SDL_CloseAudioDevice(in_dev); in_dev = 0; }
        return true;
    }
    if (in_dev) return true;
    if (!g_rate) return false;                               // (the output first: its rate)
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = g_rate;
    want.format = AUDIO_S16SYS;
    want.channels = 2;                                       // (a mono microphone comes on both)
    want.samples = 512;
    want.callback = capture_callback;
    SDL_AtomicSet(&in_w, 0);
    SDL_AtomicSet(&in_r, 0);
    in_dev = SDL_OpenAudioDevice(NULL, 1, &want, &have, 0);  // SDL converts if the device cannot do exactly this
    if (!in_dev) { fprintf(stderr, "audio input: %s\n", SDL_GetError()); return false; }
    SDL_AtomicSet(&in_open, 1);
    SDL_PauseAudioDevice(in_dev, 0);
    return true;
}

#if defined(__SSE__) || defined(__x86_64__)
#include <xmmintrin.h>
#endif

static void audio_callback(void *userdata, Uint8 *stream, int len) {
    (void)userdata;
#if defined(__SSE__) || defined(__x86_64__)
    // Flush denormal floats to zero on the audio thread: a decaying float state (filters, the Plaits drums' pulses) reaches denormals in a few
    // ms, and each operation on one costs ~100 cycles on x86 (the Plaits analog bass drum ran 8x slower). Inaudible (below -700 dB).
    _mm_setcsr(_mm_getcsr() | 0x8040);
#endif
    g_render((int16_t *)stream, len / 4);                    // 2 channels x 16 bit
    const int16_t *s = (const int16_t *)stream;              // the VU meter's level, as the board measures it: what the engine makes
    int peak = 0;
    for (int i = 0; i < len / 2; i++) {
        const int v = s[i] < 0 ? -(int)s[i] : s[i];
        if (v > peak) peak = v;
    }
    int was;
    do { was = SDL_AtomicGet(&g_peak); } while (peak > was && !SDL_AtomicCAS(&g_peak, was, peak));
}

int audio_out_sim_peak(void) { return SDL_AtomicSet(&g_peak, 0); }

bool audio_out_start(audio_render_fn render, int sample_rate) {
    if (!render || dev) return false;
    g_render = render;
    g_rate = sample_rate;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) { fprintf(stderr, "audio: %s\n", SDL_GetError()); return false; }
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = sample_rate;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 256;                                      // about 5 ms per callback
    want.callback = audio_callback;
    dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);     // SDL converts if the device cannot do exactly this
    if (!dev) { fprintf(stderr, "audio: %s\n", SDL_GetError()); return false; }
    SDL_PauseAudioDevice(dev, 0);
    return true;
}

void audio_out_stop(void) {
    audio_in_set(false, 0, 0);
    if (dev) { SDL_CloseAudioDevice(dev); dev = 0; }         // the callback has ended when this returns
}

void audio_out_set_report(audio_report_fn report) { (void)report; }   // nothing is measured here

void *mem_bulk_alloc(size_t bytes) { return calloc(1, bytes); }
#endif // PLATFORM_SIM
