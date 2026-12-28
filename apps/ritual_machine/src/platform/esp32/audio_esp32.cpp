// The Ritual Machine's engine on the first prototype: its memory (modules and plans in internal RAM, delay lines and the reverb
// pre-delay in PSRAM), the function the board's audio output calls for sound (hal/hal_audio_out.h; the output itself, the I2S task on
// core 1, is the library's boards/hwv1/audio_out_esp32.cpp), and core/audio.h forwarded to the bridge (platform/engine/engine_synth.h).
// The UI runs in loop() on core 0 and talks to the engine only through its command queue.
#if defined(ARDUINO_ARCH_ESP32)
#include <Arduino.h>
#include <esp_heap_caps.h>
#include "core/audio.h"
#include "hal/hal_midi.h"
#include "hal/hal_audio_in.h"
#include "hal/hal_audio_out.h"
#include "hal/hal_mem.h"
#include "platform/engine/engine_synth.h"
#include "engine/modules/fx_modules.h"
#include "engine/modules/mi_osc.h"
#include "engine/modules/osc_engines.h"
#include "engine/dsp/config.h"
#include "boards/esp32/bench_esp32.h"
#include "platform/esp32/samples_esp32.h"
#include "boards/esp32/perf_stream_esp32.h"
#include "boards/esp32/board_esp32.h"
#include <atomic>

namespace {
// Internal RAM kept free in the largest block for what is created after audio_init (tasks, DMA, display buffer). 40 KB made the fast heap fall
// into PSRAM on HWV1 (2026-10-06: 134 KB free in two blocks, the largest 90 KB -> 50 KB < kFastMinBytes); the other block (~44 KB) takes those:
// the boot log's "running" line shows the largest block untouched after them.
constexpr size_t kFastMarginBytes = 16 * 1024;
constexpr size_t kFastMaxBytes = 256 * 1024;       // no point in taking more than this
// Below this the internal block is not worth it: the fast heap goes to PSRAM. 16 KB (was 64): on HWV2 the largest block at the start is
// ~43 KB, and even a small internal fast heap (what does not fit spills into the bulk one) keeps the first modules' state out of the PSRAM
// that the screen's redraws load (2026-11-19, the user's choice: the fast heap in internal RAM).
// 12 KB since 2026-12-26: the largest block at the start had come to 31 732 bytes, 15 348 after the margin, and the fast heap had
// gone to PSRAM again by 1 KB.
constexpr size_t kFastMinBytes = 12 * 1024;
constexpr size_t kFastSpiramBytes = 400 * 1024;    // the fast heap when it has to live in PSRAM
// PSRAM left for the rest of the firmware (sample cache, SD buffers, display, the browser's folder list 34 KB and the recording ring 32 KB,
// each one block). 128 KB until 2026-12-01: HWV2 then had 21 KB free after the start (largest block 18 KB) and could neither list a folder
// nor record (the user's choice: a bigger headroom, the engine's bulk heap 1.87 -> 1.80 MB). 214 KB from 2026-12-20: the Pads patterns
// (16 of 1 KB), the song, their Undo and clipboard took 21 KB more of it.
constexpr size_t kBulkHeadroomBytes = 214 * 1024;
constexpr size_t kBulkMaxBytes = 1600 * 1024;      // PSRAM: delay lines, the pre-delay, the spill of the fast heap

// The built-in loudspeaker's level (GENERAL "Spk"): the board applies it to the speaker's channel (board_speaker_level).
void apply_speaker(const rack_t *r) { board_speaker_level(synth_config_speaker_pct(&r->cfg)); }

#ifdef DEV_SERIAL_CMD
// Dev capture (serial "dump N"): the next N left-channel samples of the engine output, before the dev gain, for offline analysis on the PC.
int16_t *g_cap = nullptr;
std::atomic<int> g_cap_want{0}, g_cap_n{0};
void capture(const int16_t *stereo, int frames) {
    const int want = g_cap_want.load(std::memory_order_acquire);
    if (!want) return;
    int n = g_cap_n.load(std::memory_order_relaxed);
    for (int i = 0; i < frames && n < want; i++) g_cap[n++] = stereo[2 * i];
    g_cap_n.store(n, std::memory_order_release);
    if (n >= want) g_cap_want.store(0, std::memory_order_release);
}

// Dev MIDI (serial "midi"): bytes as if they had come in on MIDI IN, a clock of the board's own at a given tempo, and what went out
// (the clock's ticks counted, the last other messages kept), with or without anything wired to the port.
uint8_t g_midi_in[64];
std::atomic<int> g_midi_in_n{0}, g_midi_clock_bpm{0};
uint32_t g_midi_clock_acc = 0;
uint8_t g_midi_out[16][3];
std::atomic<uint32_t> g_midi_outs{0}, g_midi_ticks{0};
void midi_write(const uint8_t *b, int n) {
    if (b[0] == MIDI_CLOCK) g_midi_ticks.fetch_add(1, std::memory_order_relaxed);
    else {
        uint8_t *m = g_midi_out[g_midi_outs.load(std::memory_order_relaxed) % 16];
        for (int i = 0; i < 3; i++) m[i] = i < n ? b[i] : 0;
        g_midi_outs.fetch_add(1, std::memory_order_release);
    }
    midi_port_write(b, n);
}
void midi_dev_in(int frames) {
    if (const int n = g_midi_in_n.load(std::memory_order_acquire)) {
        for (int i = 0; i < n; i++) engine_synth_midi_byte(g_midi_in[i]);
        g_midi_in_n.store(0, std::memory_order_release);
    }
    if (const int bpm = g_midi_clock_bpm.load(std::memory_order_relaxed)) {       // 24 ticks a beat
        const uint32_t per = static_cast<uint32_t>(engine_synth_sample_rate()) * 60u;
        g_midi_clock_acc += static_cast<uint32_t>(frames) * static_cast<uint32_t>(bpm) * 24u;
        while (g_midi_clock_acc >= per) { g_midi_clock_acc -= per; engine_synth_midi_byte(MIDI_CLOCK); }
    }
}
#endif

std::atomic<bool> g_limiter_on{true};                        // dev: `limiter 0` switches the voice limiter off

// What the board's audio task calls for every buffer.
void render(int16_t *buf, int frames) {
    uint8_t midi[32];                                        // what came in since the last block (ADR-070)
    for (int n; (n = midi_port_read(midi, sizeof midi)) > 0;) {
        for (int i = 0; i < n; i++) engine_synth_midi_byte(midi[i]);
        if (n < static_cast<int>(sizeof midi)) break;
    }
#ifdef DEV_SERIAL_CMD
    midi_dev_in(frames);
#endif
    const uint32_t t0 = ESP.getCycleCount();
#ifdef DEV_PERF_STREAM
    perf_render_begin();
    engine_synth_render(buf, frames);
    perf_render_end(frames);
#else
    engine_synth_render(buf, frames);
#endif
    {   // the voice limiter (ADR-078): what this render took of the time the buffer plays
        static uint32_t budget = 0;
        if (!budget) budget = static_cast<uint32_t>(static_cast<uint64_t>(ESP.getCpuFreqMHz()) * 1000000u * static_cast<uint32_t>(frames) / static_cast<uint32_t>(engine_synth_sample_rate()));
        engine_synth_feed_load(ESP.getCycleCount() - t0, g_limiter_on.load(std::memory_order_relaxed) ? budget : 0);
    }
#ifdef DEV_SERIAL_CMD
    capture(buf, frames);
#endif
}

#ifdef HWV1_DEBUG_AUDIO
// Once a second, from the audio task (hal_audio_out.h audio_out_set_report): the output's numbers, then the engine's.
void report(const audio_out_stats_t *s) {
    {
        {
            Serial.printf("[AUDIO] render avg %u us, worst %u us, budget %u us per %d frames, %u blocks over budget of %u, graph builds %u (last: %s)\n", (unsigned)s->avg_us,
                          (unsigned)s->worst_us, (unsigned)s->budget_us, (int)s->frames, (unsigned)s->late, (unsigned)s->blocks, engine_synth_build_count(), engine_synth_build_reason());
            Serial.printf("[AUDIO] DMA underruns %u in the last second, voice limit %d, voices ended by it %u\n", (unsigned)s->underruns, engine_synth_voice_limit(), engine_synth_limit_sheds());
#if defined(ENGINE_PROFILE) && !defined(DEV_PERF_STREAM)     // (the perf stream takes the profile itself: both would get half of it)
            {   // CPU cycles per rendered block, per module type; the block budget is cpu_hz * block / sample_rate
                struct Row { const char *name; uint32_t cyc, calls; };
                struct Acc { Row row[40]; int n; uint32_t sum; } acc = {{}, 0, 0};
                uint32_t nblocks = 0;
                engine_synth_profile([](const char *name, uint32_t cyc, uint32_t calls, void *u) {
                    Acc *a = static_cast<Acc *>(u);
                    a->sum += cyc;
                    if (a->n < 40) a->row[a->n++] = Row{name, cyc, calls};
                }, &acc, &nblocks);
                for (int i = 1; i < acc.n; i++)                                       // insertion sort, biggest first
                    for (int j = i; j > 0 && acc.row[j].cyc > acc.row[j - 1].cyc; j--) { const Row t = acc.row[j]; acc.row[j] = acc.row[j - 1]; acc.row[j - 1] = t; }
                static char line[900];                                                     // (static: the audio task's stack is small)
                int len = 0;
                for (int i = 0; i < acc.n && i < 24 && len < (int)sizeof line - 40; i++)
                    len += snprintf(line + len, sizeof line - len, " %s=%u(x%u)", acc.row[i].name, (unsigned)acc.row[i].cyc, (unsigned)acc.row[i].calls);
                Serial.printf("[PROF] cycles per block (budget %u), total %u:%s\n", (unsigned)(ESP.getCpuFreqMHz() * 1000000ull * ENGINE_BLOCK / ENGINE_SR), (unsigned)acc.sum, line);
                if (nblocks) {                                                              // inside the reverb (0..5) and the delay (8..11), per engine block
                    Serial.printf("[SEC] reverb: in %u, mod %u, left %u, right %u, taps %u, mix %u | delay: time %u, reads %u, lp+write %u, mix %u\n",
                                  (unsigned)(g_sec_prof[0] / nblocks), (unsigned)(g_sec_prof[1] / nblocks), (unsigned)(g_sec_prof[2] / nblocks), (unsigned)(g_sec_prof[3] / nblocks),
                                  (unsigned)(g_sec_prof[4] / nblocks), (unsigned)(g_sec_prof[5] / nblocks), (unsigned)(g_sec_prof[8] / nblocks), (unsigned)(g_sec_prof[9] / nblocks),
                                  (unsigned)(g_sec_prof[10] / nblocks), (unsigned)(g_sec_prof[11] / nblocks));
                    if (g_sec_prof[14])                                                     // SpectralFx (stereo, the FX rack): 12..14
                        Serial.printf("[SEC] spectral: stft + frame work %u, analysis %u, resynthesis %u\n", (unsigned)(g_sec_prof[14] / nblocks),
                                      (unsigned)(g_sec_prof[12] / nblocks), (unsigned)(g_sec_prof[13] / nblocks));
                    if (g_sec_prof[16] || g_sec_prof[17])                                   // the Pads player: 16..19
                        Serial.printf("[SEC] pads: grid waits %u, samplers %u, filter+mix %u, block end %u\n", (unsigned)(g_sec_prof[16] / nblocks),
                                      (unsigned)(g_sec_prof[17] / nblocks), (unsigned)(g_sec_prof[18] / nblocks), (unsigned)(g_sec_prof[19] / nblocks));
                    if (g_sec_prof[21])                                                     // the Hadamard reverb: 20..23 (22 is inside 21)
                        Serial.printf("[SEC] hadamard: in + diffusion %u, line reads %u, matrix + writes %u, out + mix %u\n", (unsigned)(g_sec_prof[20] / nblocks),
                                      (unsigned)(g_sec_prof[22] / nblocks), (unsigned)((g_sec_prof[21] - g_sec_prof[22]) / nblocks), (unsigned)(g_sec_prof[23] / nblocks));
                    for (auto &v : g_sec_prof) v = 0;
                    static const char *const names[sc::OSCX_ENGINES] = {"karp", "modal", "fm2", "fold", "ssaw", "vowel", "add", "dust", "str", "gendy", "rossl", "ca", "pulsar", "tonew", "fof", "terra", "scan", "wind", "foley", "byte", "subh"};
                    {
                        size_t fu = 0, fc = 0, fh = 0, bu = 0, sp = 0;
                        engine_synth_heap_stats(&fu, &fc, &fh, &bu, &sp);
                        Serial.printf("[HEAP] fast heap (internal RAM) %u of %u bytes used, high water %u; bulk heap (PSRAM) %u used, %u bytes of module data spilled there\n", (unsigned)fu, (unsigned)fc, (unsigned)fh, (unsigned)bu, (unsigned)sp);
                    }
                    char oline[160];
                    int ol = 0;
                    for (int e = 0; e < sc::OSCX_ENGINES; e++) {
                        if (sc::g_osc_prof[e]) ol += snprintf(oline + ol, sizeof oline - ol, " %s=%u", names[e], (unsigned)(sc::g_osc_prof[e] / nblocks));
                        sc::g_osc_prof[e] = 0;
                    }
                    if (ol) Serial.printf("[OSC] cycles per block, summed over voices:%s\n", oline);
                    char mline[200];
                    int ml = 0;
                    for (int m = 0; m < sc::MI_MODELS; m++) {                                  // the Mutable Instruments models (ADR-039)
                        if (sc::g_mi_prof[m] && ml < (int)sizeof mline - 24) ml += snprintf(mline + ml, sizeof mline - ml, " %s=%u", sc::mi_model_name(m), (unsigned)(sc::g_mi_prof[m] / nblocks));
                        sc::g_mi_prof[m] = 0;
                    }
                    if (ml) Serial.printf("[MI] cycles per block, summed over voices:%s\n", mline);
                }
            }
#endif
        }
    }
}
#endif
}  // namespace

extern "C" void audio_init(void) {
#ifdef DEV_BENCH
    bench_run();
#endif
    // "fast" = internal RAM (module state, short delay lines), sized from what is really free: the largest block minus a margin for the tasks,
    // DMA descriptors and display buffer created after this point. "bulk" = PSRAM (long delay lines, samples) and also where a full fast heap
    // spills over (Heap::set_spill), so a rack that needs more than fits in internal RAM still builds, just slower.
    const size_t internal_block = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    const size_t psram_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    Serial.printf("[AUDIO] internal free %u (largest block %u), PSRAM free %u of %u\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                  (unsigned)internal_block, (unsigned)psram_free, (unsigned)heap_caps_get_total_size(MALLOC_CAP_SPIRAM));
    size_t fast_bytes = internal_block > kFastMarginBytes ? internal_block - kFastMarginBytes : 0;
    if (fast_bytes > kFastMaxBytes) fast_bytes = kFastMaxBytes;
    bool fast_internal = fast_bytes >= kFastMinBytes;
    void *fast = fast_internal ? heap_caps_malloc(fast_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) : nullptr;
    void *bulk = nullptr;
    size_t bulk_bytes = 0;
    if (fast) {
        bulk_bytes = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
        // Exactly as much as the one PSRAM heap below has, so the internal fast heap is on top of it. Rounded down to the allocator's
        // 32 KB steps (until 2026-12-26) it was 10 KB less, and after the Pads section the synth's Looper then found no room (its
        // two 265 KB buffers: measured with tools/board/switch_test.py, the synth silent).
        bulk_bytes = bulk_bytes > kBulkHeadroomBytes ? bulk_bytes - kBulkHeadroomBytes : 0;
        if (bulk_bytes > kBulkMaxBytes + kFastSpiramBytes) bulk_bytes = kBulkMaxBytes + kFastSpiramBytes;
        bulk = heap_caps_malloc(bulk_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    } else {
        // Not enough internal RAM: the fast heap is PSRAM too, so ONE heap for both (the engine's host shares it: the same block twice).
        // Two PSRAM heaps split the memory for nothing: on HWV1 (2 MB of PSRAM, 2026-11-16) the 400 KB fast one stayed nearly empty while
        // the bulk one ran out, and the Pads section's graph did not load after a switch from the synth (its samples kept in memory).
        fast_internal = false;
        bulk_bytes = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
        bulk_bytes = bulk_bytes > kBulkHeadroomBytes ? bulk_bytes - kBulkHeadroomBytes : 0;
        if (bulk_bytes > kBulkMaxBytes + kFastSpiramBytes) bulk_bytes = kBulkMaxBytes + kFastSpiramBytes;
        bulk = heap_caps_malloc(bulk_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        fast = bulk;
        fast_bytes = bulk_bytes;
    }
    Serial.printf("[AUDIO] fast heap %u bytes (%s), bulk heap %u bytes (PSRAM)%s\n", (unsigned)fast_bytes, fast_internal ? "internal RAM" : "PSRAM",
                  (unsigned)bulk_bytes, fast == bulk ? ": one heap" : "");
    if (!fast || !bulk) { Serial.printf("[AUDIO] allocation failed: fast %p, bulk %p\n", fast, bulk); return; }
    if (engine_synth_init(fast, fast_bytes, bulk, bulk_bytes) != 0) { Serial.println("[AUDIO] engine_synth_init failed"); return; }
    engine_synth_set_input(audio_in_read);             // the Input type's source (the board reads it only while that type plays)
#ifdef HWV1_DEBUG_AUDIO
    audio_out_set_report(report);
#endif
#ifdef DEV_SERIAL_CMD
    midi_port_open();
    engine_synth_midi_port(midi_write);
#else
    if (midi_port_open()) engine_synth_midi_port(midi_port_write);
#endif
    if (!audio_out_start(render, engine_synth_sample_rate())) { Serial.println("[AUDIO] the output did not start"); return; }
#ifdef DEV_PERF_STREAM
    PerfSource perf;
    perf.host = engine_synth_host();
    perf.builds = [] { return engine_synth_build_count(); };
    perf.tap = engine_synth_tap_osc;                   // "perf tap N": the sound's N-th oscillator
    perf_stream_init(perf);
#endif
    samples_esp32_start();                             // TF card library + the sample loader (its own task on core 0)
}

#ifdef DEV_SERIAL_CMD
// Serial "midi" (UI loop, core 0).
extern "C" void audio_dev_midi_in(const uint8_t *b, int n) {
    const uint32_t t0 = millis();
    while (g_midi_in_n.load(std::memory_order_acquire) && millis() - t0 < 100) delay(1);      // (the last ones not taken yet)
    if (n > static_cast<int>(sizeof g_midi_in)) n = sizeof g_midi_in;
    memcpy(g_midi_in, b, n);
    g_midi_in_n.store(n, std::memory_order_release);
}
extern "C" void audio_dev_limiter(int on) { g_limiter_on.store(on != 0); }
extern "C" void audio_dev_midi_clock(int bpm) { g_midi_clock_bpm.store(bpm < 0 ? 0 : bpm > 400 ? 400 : bpm); }
extern "C" void audio_dev_midi_report(void) {
    const uint32_t outs = g_midi_outs.load(std::memory_order_acquire);
    Serial.printf("[CMD] midi: clock out %u ticks, %u messages, received clock %.1f BPM, last:", (unsigned)g_midi_ticks.load(), (unsigned)outs,
                  engine_synth_midi_mbpm() / 1000.0);
    for (uint32_t i = outs > 12 ? outs - 12 : 0; i < outs; i++) Serial.printf(" %02X %02X %02X,", g_midi_out[i % 16][0], g_midi_out[i % 16][1], g_midi_out[i % 16][2]);
    Serial.println();
}

// Serial "dump N" (UI loop, core 0): waits for the audio task to capture N samples (at most 16384, PSRAM) and prints them, 32 per "[DUMP]" line.
extern "C" void audio_dev_dump(int n) {
    if (n < 1) n = 1;
    if (n > 16384) n = 16384;
    if (!g_cap) g_cap = static_cast<int16_t *>(heap_caps_malloc(16384 * sizeof(int16_t), MALLOC_CAP_SPIRAM));
    if (!g_cap) { Serial.println("[DUMP] no memory"); return; }
    g_cap_n.store(0, std::memory_order_relaxed);
    g_cap_want.store(n, std::memory_order_release);
    const uint32_t t0 = millis();
    while (g_cap_want.load(std::memory_order_acquire) && millis() - t0 < 3000) delay(5);
    const int got = g_cap_n.load(std::memory_order_acquire);
    Serial.printf("[DUMP] begin %d samples at %d Hz\n", got, engine_synth_sample_rate());
    for (int i = 0; i < got; i += 32) {
        char line[300];
        int len = snprintf(line, sizeof line, "[DUMP] @%d", i);         // the index lets the reader detect a lost or mangled line
        for (int k = i; k < got && k < i + 32; k++) len += snprintf(line + len, sizeof line - len, " %d", g_cap[k]);
        while (Serial.availableForWrite() < len + 2) delay(1);
        Serial.println(line);
    }
    Serial.println("[DUMP] end");
}
#endif

extern "C" void audio_shutdown(void) {
    audio_out_stop();
    engine_synth_shutdown();
}

// The Input type (ADR-053) turns the board's input on, at its jack and gain; any other sound, and the Pads section, turn it off. The
// board sets its codec up only when something changed (audio_in_set: I2C, here on the UI's core).
static void input_follow(const rack_t *r, const synth_params_t *p) {
    const bool on = synth_type_is_input(r->cfg.type);
    if (!audio_in_set(on, p->in.jack, in_gain_db(&p->in)) && on) {
        static bool told = false;
        if (!told) { Serial.println("[AUDIO] the Input type: this board has no audio input, or it did not start"); told = true; }
    }
}

#ifdef HWV1_DEBUG_UI
uint32_t g_ui_params_n = 0, g_ui_params_max_us = 0;     // dev only: audio_set_params calls and the slowest, printed by main_esp32.cpp
#endif
extern "C" void audio_set_params(const rack_t *r, const synth_params_t *p) {
#ifdef HWV1_DEBUG_UI
    const uint32_t t0 = micros();
#endif
    apply_speaker(r);
    input_follow(r, p);
    engine_synth_set_params(r, p);
#ifdef HWV1_DEBUG_UI
    const uint32_t dt = micros() - t0;
    g_ui_params_n++;
    if (dt > g_ui_params_max_us) g_ui_params_max_us = dt;
#endif
}
extern "C" void audio_set_master(const rack_t *r)                          { engine_synth_set_master(r); }
extern "C" int audio_input_peak(void)                                       { return engine_synth_input_peak(); }
extern "C" void audio_build(const rack_t *r, const synth_params_t *p)      { apply_speaker(r); input_follow(r, p); engine_synth_build(r, p); }
extern "C" void audio_build_patch(const rack_t *r, const synth_params_t *p) { apply_speaker(r); input_follow(r, p); engine_synth_build_patch(r, p); }
extern "C" int audio_sample_count(void)                                     { return engine_synth_sample_count(); }   // the files in use (samples_esp32.cpp reads each when asked)
extern "C" bool audio_sample_info(int i, audio_sample_info_t *out)         { return engine_synth_sample_info(i, out); }
extern "C" int audio_osc_preview(int m, float t, float mo, float h, int period, int16_t *out, int n) { return engine_synth_osc_preview(m, t, mo, h, period, out, n); }
extern "C" int audio_engine_preview(int e, float t, float mo, int period, int16_t *out, int n, int *per) { return engine_synth_engine_preview(e, t, mo, period, out, n, per); }
extern "C" uint32_t audio_osc_scope(int rack_id, int16_t *out, int n)                  { return engine_synth_scope(rack_id, out, n); }
extern "C" bool audio_sample_prepare(int i)                                { return samples_esp32_ready(i); }     // only cooked .smp files on the card: nothing to convert
extern "C" int audio_sample_find(const char *name)                         { return samples_esp32_find(name); }
extern "C" int audio_sample_use(const char *name)                          { return samples_esp32_use(name); }    // the I/O task reads the file's header
extern "C" int audio_sample_request(const char *name)                      { return samples_esp32_request(name); }
extern "C" int audio_dir_open(const char *dir)                             { return samples_esp32_dir_open(dir); }
extern "C" int audio_dir_read(int first, audio_dir_entry_t *out, int max)  { return samples_esp32_dir_read(first, out, max); }
extern "C" void audio_dir_close(void)                                      { samples_esp32_dir_close(); }
extern "C" sd_state_t audio_sd_state(void)                                  { return samples_esp32_sd_state(); }
extern "C" uint32_t audio_sd_read_us(void)                                  { return samples_esp32_sd_read_us(); }
extern "C" uint32_t audio_sd_generation(void)                               { return samples_esp32_sd_generation(); }
extern "C" void audio_seq_set(const seq_t *seq)                            { engine_synth_seq_set(seq); }
extern "C" void audio_sseq_set(const seq_t *seq)                           { engine_synth_sseq_set(seq); }
extern "C" int  audio_sseq_pos(void)                                       { return engine_synth_sseq_pos(); }
extern "C" uint32_t audio_sseq_nodes(void)                                 { return engine_synth_sseq_nodes(); }
extern "C" bool audio_sseq_where(int *step, int *frac, uint32_t *count)    { return engine_synth_sseq_where(step, frac, count) != 0; }
extern "C" int  audio_seq_pos(void)                                        { return engine_synth_seq_pos(); }
extern "C" uint32_t audio_seq_nodes(void)                                  { return engine_synth_seq_nodes(); }
extern "C" bool audio_seq_where(int *step, int *frac, uint32_t *count)     { return engine_synth_seq_where(step, frac, count) != 0; }
extern "C" bool audio_seq_queue(const seq_pattern_t *p, int id)            { return engine_synth_seq_queue(p, id) != 0; }
extern "C" int  audio_seq_taken(void)                                      { return engine_synth_seq_taken(); }
extern "C" bool audio_seq_record(int skip, bool stop)                      { return engine_synth_seq_record(skip, stop) != 0; }
extern "C" uint32_t audio_seq_halts(void)                                  { return engine_synth_seq_halts(); }
extern "C" void audio_pseq_set(const pseq_pattern_t *p, uint64_t mutes, bool run)          { engine_synth_pseq_set(p, mutes, run); }
extern "C" int  audio_pseq_pos(void)                                       { return engine_synth_pseq_pos(); }
extern "C" bool audio_pseq_where(int *step, int *frac, uint32_t *count)    { return engine_synth_pseq_where(step, frac, count) != 0; }
extern "C" bool audio_pseq_queue(const pseq_pattern_t *p, uint64_t mutes, int id)          { return engine_synth_pseq_queue(p, mutes, id) != 0; }
extern "C" int  audio_pseq_taken(void)                                     { return engine_synth_pseq_taken(); }
extern "C" void audio_track_from(int i, int level, int at_start, uint32_t start, uint32_t end) { engine_synth_track_from(i, level, at_start, start, end); }
extern "C" void audio_track(int i, int ticks, int level, uint32_t start, uint32_t end)          { engine_synth_track(i, ticks, level, start, end); }
extern "C" void audio_pads_flip(uint64_t flips)                                       { engine_synth_pads_flip(flips); }
extern "C" void audio_set_clock(int bpm, int running)                      { engine_synth_set_clock(bpm, running); }
extern "C" void audio_set_metronome(bool on)                                { engine_synth_set_metronome(on); }
extern "C" bool audio_transport(int *bar, int *beat, int *frac)             { return engine_synth_transport(bar, beat, frac) != 0; }
extern "C" void audio_note_on(int midi_note)                               { engine_synth_note_on(midi_note); }
extern "C" void audio_cpu_estimate(const rack_t *r, const synth_params_t *p, audio_cpu_t *out) { engine_synth_cpu_estimate(r, p, out); }
extern "C" void audio_cpu_live(audio_cpu_t *out) { engine_synth_cpu_live(out); }
extern "C" void audio_note_off(int midi_note)                              { engine_synth_note_off(midi_note); }
extern "C" void audio_pads_build(const pads_t *p, const rack_t *r)          { apply_speaker(r); audio_in_set(false, 0, 0); engine_synth_pads_build(p, r); }
extern "C" void audio_pad_set(int pad, const pad_t *p)                      { engine_synth_pad_set(pad, p); }
extern "C" void audio_pads_fx(const pads_t *p, const rack_t *r)             { engine_synth_pads_fx(p, r); }
extern "C" void audio_pads_punch(uint16_t off)                              { engine_synth_pads_punch(off); }
extern "C" void audio_midi_send(int status, int d1, int d2)  { engine_synth_midi_send(status, d1, d2); }
extern "C" bool audio_midi_take(midi_msg_t *m)               { return engine_synth_midi_take(m); }
extern "C" void audio_midi_clock_ext(bool on)                { engine_synth_midi_clock_ext(on); }
extern "C" int  audio_midi_mbpm(void)                        { return engine_synth_midi_mbpm(); }
extern "C" void audio_note_on_vel(int note, int velocity)    { engine_synth_note_vel(note, velocity); }
extern "C" void audio_bend(int pitch)                        { engine_synth_bend(pitch); }
extern "C" void audio_pad_hit(int pad, int level, bool on)   { engine_synth_pad_hit(pad, level, on); }
extern "C" void audio_midi_quiet(int pad)                    { engine_synth_midi_quiet(pad); }
extern "C" bool audio_capture_start(const char *n, int th, int bar, uint32_t lim) { return engine_synth_capture_start(n, th, bar, lim); }
extern "C" void audio_capture_stop(void)                                    { engine_synth_capture_stop(); }
extern "C" int  audio_capture_poll(uint32_t *f, uint32_t *d)                { return (int)engine_synth_capture_poll(f, d); }
extern "C" void audio_capture_done(void)                                    { engine_synth_capture_done(); }
extern "C" bool audio_capture_start_seq(const char *n, int tail)            { return engine_synth_capture_start_seq(n, tail); }
extern "C" bool audio_capture_start_loop(const char *n, int ticks)          { return engine_synth_capture_start_loop(n, ticks); }
extern "C" bool audio_capture_listening(void)                               { return engine_synth_capture_listening() != 0; }
extern "C" int  audio_rate(void)                                            { return engine_synth_sample_rate(); }
extern "C" void audio_pad_push(int pad)                                     { engine_synth_pad_push(pad); }
extern "C" void audio_pad_release(int pad)                                  { engine_synth_pad_release(pad); }
extern "C" void audio_pad_note(int pad, int semitones, bool on)             { engine_synth_pad_note(pad, semitones, on); }
extern "C" void audio_pads_stop(void)                                       { engine_synth_pads_stop(); }
extern "C" void audio_preview(int i)                                        { engine_synth_preview(i); }
extern "C" uint64_t audio_pads_playing(void)                                { return engine_synth_pads_playing(); }
extern "C" uint32_t audio_looper_state(void)                                { return engine_synth_looper_state(); }
extern "C" int32_t audio_pad_position(int pad)                              { return engine_synth_pad_position(pad); }
extern "C" int audio_sample_onsets(int i, uint32_t *f, uint16_t *s, int max) { return engine_synth_sample_onsets(i, f, s, max); }
extern "C" int64_t audio_sample_zero(int i, uint32_t frame, int dir)        { return engine_synth_sample_zero(i, frame, dir); }
extern "C" bool audio_import_look(void)                                     { return engine_synth_import_look(); }
extern "C" bool audio_import_start(void)                                    { return engine_synth_import_start(); }
extern "C" void audio_import_stop(void)                                     { engine_synth_import_stop(); }
extern "C" void audio_import_cancel(void)                                   { engine_synth_import_cancel(); }
extern "C" int  audio_import_poll(audio_import_t *out)                      { return engine_synth_import_poll(out); }
extern "C" void audio_import_done(void)                                     { engine_synth_import_done(); }
extern "C" bool audio_render_start(const char *s, const char *d, int op, int a, int a2) { return engine_synth_render_start(s, d, op, a, a2); }
extern "C" bool audio_render_part(const char *s, const char *d, int op, int a, int a2, uint32_t from, uint32_t to) { return engine_synth_render_part(s, d, op, a, a2, from, to); }
extern "C" int audio_render_poll(int *percent)                              { return static_cast<int>(engine_synth_render_poll(percent)); }
extern "C" void audio_render_done(void)                                     { engine_synth_render_done(); }
extern "C" void audio_sample_hide(int index)                                { samples_esp32_hide(index); }
extern "C" uint32_t audio_millis(void)                                     { return engine_synth_millis(); }
extern "C" void audio_update(void) {
    engine_synth_housekeeping();                                             // frees an old graph once the audio task runs the new one
    static unsigned fails_seen = 0;                                          // a graph that did not load (its section stays silent): said once
    unsigned fails = 0;
    const char *err = engine_synth_load_error(&fails);
    if (fails != fails_seen) { fails_seen = fails; Serial.printf("[AUDIO] a graph did not load (%u so far): %s\n", fails, err); }
}
#endif // ARDUINO_ARCH_ESP32