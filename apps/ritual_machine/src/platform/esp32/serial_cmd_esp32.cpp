// Dev serial commands (DEV_SERIAL_CMD). Every command, its options and examples: apps/ritual_machine/docs/SERIAL_COMMANDS.md (keep it in step when adding one).
#if defined(ARDUINO_ARCH_ESP32) && defined(DEV_SERIAL_CMD)
#include <Arduino.h>
#include <stdlib.h>
#include <string.h>
#include "core/audio.h"
#include "core/card_layout.h"
#include "platform/engine/engine_synth.h"
#include "engine/modules/mi_osc.h"
#include "engine/dsp/fft.h"
#include "engine/sampler/capture.h"
#include <esp_cpu.h>
#include <esp_heap_caps.h>
#include "core/ui_settings.h"
#include "core/keyboard.h"
#include "core/patch.h"
#include "core/nav_force.h"
#include "core/pads.h"
#include "core/controls.h"
#include "core/ui_theme.h"
#include "hal/hal_input.h"
#include "platform/esp32/serial_cmd_esp32.h"
#include "boards/esp32/perf_stream_esp32.h"
#include "boards/esp32/sd_card.h"
#include "boards/esp32/board_esp32.h"
#include "boards/esp32/card_task.h"
#include "hal/hal_power.h"
#include "engine/offline/process.h"
#include "hal/hal_storage.h"

extern "C" {                                              // (app/app_internal.h: the PRESETS page's load, for pput)
bool app_preset_browse_begin(app_t *app);
bool app_preset_try(app_t *app, const char *name);
void app_preset_browse_end(app_t *app, const char *chosen);
}
#if defined(HWV1) || defined(HWV2)
#include "boards/esp32/leds_esp32.h"
#endif
#ifdef HWV2
#include <esp_system.h>
#include "boards/hwv2/codec_es8388.h"
#include "boards/esp32/power_esp32.h"
void display_esp32_diag(void);                                     // display_esp32.cpp (dev)
void display_esp32_setup_again(bool reset);
#endif

extern "C" void audio_dev_dump(int n);
extern "C" void audio_dev_midi_in(const uint8_t *b, int n);
extern "C" void audio_dev_midi_clock(int bpm);
extern "C" void audio_dev_limiter(int on);
extern "C" void audio_dev_midi_report(void);
#ifdef DEV_PERF_STREAM
extern "C" uint64_t g_draw_cycles[4];                              // app.c: the parts of the frames drawn since the last report
extern "C" uint32_t g_draw_frames;
#endif

namespace {
constexpr int kMaxTest = 8;
const int kChord[kMaxTest] = {48, 52, 55, 59, 62, 65, 69, 72};     // C E G B D F A C: eight distinct notes, so no voice retriggers another
constexpr int kMaxChord = 48;                                      // chord 9..48 adds chromatic notes above C5 (73, 74, ...): voice-count tests (Strings, 32 voices)
int chord_note(int i) { return i < kMaxTest ? kChord[i] : kChord[kMaxTest - 1] + 1 + (i - kMaxTest); }
bool held[128];                                                    // notes started by these commands
int chord_held = 0;
app_t *g_app = nullptr;

void note_on(int n) { if (n < 0 || n > 127) return; if (held[n]) audio_note_off(n); audio_note_on(n); held[n] = true; }
void note_off(int n) { if (n < 0 || n > 127 || !held[n]) return; audio_note_off(n); held[n] = false; }
void release_all() { for (int n = 0; n < 128; n++) note_off(n); chord_held = 0; }

// A new rack in the running application: the UI forgets its cursor, the synth is rebuilt (what leaving the menu does).
void use_rack() {
    release_all();
    synth_ui_init(&g_app->ui, &g_app->rack);
    ui_settings_load(&g_app->ui, &g_app->rack);         // the Shift targets stay (the autosave would write the reset ones)
    audio_build_patch(&g_app->rack, &g_app->params);
    g_app->dirty = true;
}

// volsweep: the master volume walked 0 -> 2 -> 0 in its 5 % steps, one step every `period` ms, for the perf stream to see what a volume
// knob costs the audio core. The modes split the UI's work: ui = a knob event through app_step (the whole path: the parameter push and the
// redraw), params = the parameter push alone (audio_set_params: the rack's graph built again, then the changed values sent), draw = the
// redraw alone (the volume does not change), direct = engine_synth_set_master (MasterOut's values, no graph built). Timed on this core:
// the slowest and the mean step.
struct VolSweep {
    int mode = 0;                                                  // 0 off, 1 ui, 2 params, 3 draw, 4 direct, 5 screen
    uint32_t until = 0, next = 0, period = 20;
    int dir = 1;
    unsigned steps = 0;
    uint32_t max_us = 0;
    uint64_t sum_us = 0;
    float start_volume = 1.0f;                                     // put back at the end (the walk goes up to 2.0)
} g_vs;
const char *const kVolModes[] = {"off", "ui", "params", "draw", "direct", "screen"};

void vol_sweep_report() {
    Serial.printf("[CMD] volsweep %s: %u steps, step on core 0 mean %u us, slowest %u us, graph builds %u\n", kVolModes[g_vs.mode], g_vs.steps,
                  g_vs.steps ? (unsigned)(g_vs.sum_us / g_vs.steps) : 0u, (unsigned)g_vs.max_us, engine_synth_build_count());
#ifdef DEV_PERF_STREAM
    const uint32_t f = g_draw_frames ? g_draw_frames : 1;
    const uint32_t mhz = ESP.getCpuFreqMHz();
    Serial.printf("[CMD] frames %u, us a frame: screen %u, legend %u, popups %u, send %u (in_rack %d, page %d, menu_tab %d, map_zoom %d)\n",
                  (unsigned)g_draw_frames, (unsigned)(g_draw_cycles[0] / f / mhz), (unsigned)(g_draw_cycles[1] / f / mhz),
                  (unsigned)(g_draw_cycles[2] / f / mhz), (unsigned)(g_draw_cycles[3] / f / mhz), g_app->ui.in_rack ? 1 : 0,
                  g_app->ui.page, g_app->ui.menu_tab, (int)g_app->ui.map_zoom);
    for (auto &c : g_draw_cycles) c = 0;
    g_draw_frames = 0;
#endif
}

void vol_sweep_tick() {
    if (!g_vs.mode || !g_app) return;
    const uint32_t now = millis();
    if ((int32_t)(now - g_vs.until) >= 0) {
        vol_sweep_report();
        g_vs.mode = 0;
        g_app->rack.cfg.volume = g_vs.start_volume;                // the volume as it was
        audio_set_params(&g_app->rack, &g_app->params);
        g_app->dirty = true;
        return;
    }
    if ((int32_t)(now - g_vs.next) < 0) return;
    g_vs.next = now + g_vs.period;
    const float vol = g_app->rack.cfg.volume;
    if (vol >= 1.99f) g_vs.dir = -1;
    else if (vol <= 0.01f) g_vs.dir = 1;
    const uint32_t t0 = micros();
    if (g_vs.mode == 1) {
        input_event_t e = {};
        e.ctl = CTL_VOLUME; e.kind = IN_DELTA; e.value = g_vs.dir;
        app_step(g_app, e);
    } else if (g_vs.mode == 2) {
        synth_config_adjust(&g_app->rack.cfg, CFGP_VOLUME, g_vs.dir);
        audio_set_params(&g_app->rack, &g_app->params);
    } else if (g_vs.mode == 4) {
        synth_config_adjust(&g_app->rack.cfg, CFGP_VOLUME, g_vs.dir);
        engine_synth_set_master(&g_app->rack);
    } else if (g_vs.mode == 5) {                                   // the screen changes (the status text), the sound does not
        snprintf(g_app->status, sizeof g_app->status, "Sweep %u", g_vs.steps);
        g_app->redraw_owed = true;                                 // (app_step clears `dirty` on entry: an owed redraw survives it)
        input_event_t e = {};
        e.ctl = INPUT_NO_CONTROL; e.kind = IN_NONE;
        app_step(g_app, e);
    } else {
        g_app->redraw_owed = true;
        input_event_t e = {};
        e.ctl = INPUT_NO_CONTROL; e.kind = IN_NONE;
        app_step(g_app, e);
    }
    const uint32_t dt = micros() - t0;
    g_vs.steps++; g_vs.sum_us += dt;
    if (dt > g_vs.max_us) g_vs.max_us = dt;
}

void clear_row_m() { rack_remove_effects(&g_app->rack); }          // the effects after the voices go (the old row M, ADR-054: what runs once)

// pput: a preset sent as text, line by line (`pput begin`, `pput <line>` ..., `pput end NAME`): written to the card as
// presets/NAME.preset, then loaded the way the PRESETS page loads one (tools/board/preset_check.py; the Studio's RITUAL presets).
struct PresetPut { char *text; int len; bool over; };
PresetPut g_pput = {nullptr, 0, false};

void preset_put(const char *arg) {
    if (!g_pput.text) g_pput.text = static_cast<char *>(heap_caps_malloc(STORAGE_FILE_MAX + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!g_pput.text) { Serial.println("[CMD] pput: no memory"); return; }
    if (!strcmp(arg, "begin")) { g_pput.len = 0; g_pput.over = false; Serial.println("[CMD] pput begin"); return; }
    if (strncmp(arg, "end ", 4) != 0) {                        // a line of the preset
        const int n = static_cast<int>(strlen(arg));
        if (g_pput.len + n + 1 > STORAGE_FILE_MAX) { g_pput.over = true; return; }
        memcpy(g_pput.text + g_pput.len, arg, n);
        g_pput.len += n;
        g_pput.text[g_pput.len++] = '\n';
        return;
    }
    const char *name = arg + 4;
    char file[PRESET_NAME_MAX + 24];
    if (g_pput.over) { Serial.printf("[CMD] pput %s: more than %d bytes\n", name, STORAGE_FILE_MAX); return; }
    if (!name[0] || !preset_file(name, file, sizeof file)) { Serial.println("[CMD] pput: no name"); return; }
    g_pput.text[g_pput.len] = 0;
    if (!storage_write(file, g_pput.text, g_pput.len)) { Serial.printf("[CMD] pput %s: not written (no card?)\n", name); return; }
    release_all();
    app_preset_browse_begin(g_app);                            // as the PRESETS page: the browser opens, the preset is tried, then chosen
    const bool ok = app_preset_try(g_app, name);
    app_preset_browse_end(g_app, ok ? name : nullptr);
    Serial.printf("[CMD] pput %s: %d bytes, %s\n", name, g_pput.len, ok ? "loaded" : "NOT loaded");
}

// ev tap|down|up NAME, ev turn|set N NAME, ev list: a control of the board (by its name in the board's table) as if it had been
// used, through the same path as the real one. For tests that drive the screens (tools/board/drive.py).
void dev_event(int ctl, input_kind_t kind, int value) {
    input_event_t e = {};
    e.ctl = ctl;
    e.kind = kind;
    e.value = value;
    app_step(g_app, controls_event(e));
}

void dev_ev(char *arg) {
    int count = 0;
    const input_control_t *table = input_controls(&count);
    if (arg && !strcmp(arg, "list")) {
        for (int i = 0; i < count; i++) Serial.printf("[CMD] ev %d %s\n", i, table[i].name);
        return;
    }
    char *what = arg, *name = arg ? strchr(arg, ' ') : nullptr;
    if (!name) { Serial.println("[CMD] ev tap|down|up NAME | ev turn|set N NAME | ev list"); return; }
    *name++ = 0;
    int value = 0;
    if (!strcmp(what, "turn") || !strcmp(what, "set")) value = static_cast<int>(strtol(name, &name, 10));
    while (*name == ' ') name++;
    int ctl = 0;
    while (ctl < count && strcmp(table[ctl].name, name)) ctl++;
    if (ctl == count) { Serial.printf("[CMD] ev: no control '%s'\n", name); return; }
    if (!strcmp(what, "tap")) { dev_event(ctl, IN_PRESS, 0); dev_event(ctl, IN_RELEASE, 0); }
    else if (!strcmp(what, "down")) dev_event(ctl, IN_PRESS, 0);
    else if (!strcmp(what, "up")) dev_event(ctl, IN_RELEASE, 0);
    else if (!strcmp(what, "turn")) dev_event(ctl, IN_DELTA, value);
    else if (!strcmp(what, "set")) dev_event(ctl, IN_VALUE, value);
    else { Serial.printf("[CMD] ev: no action '%s'\n", what); return; }
    Serial.printf("[CMD] ev %s %d %s\n", what, value, name);
}

// screen: the last frame sent to the display, "[SCREEN] begin W H", "[SCREEN] pal RRRR ...", one "[SCREEN] y <2 hex a pixel>" a row,
// "[SCREEN] end". Palette mode only.
// (A dump may wait for the port: the console's writes do not, setup().)
struct DevDump {
    DevDump() { Serial.setTxTimeoutMs(100); }
    ~DevDump() { Serial.setTxTimeoutMs(0); }
};

void dev_screen() {
    int w = 0, h = 0;
    const uint8_t *px = ui_frame_sent(&w, &h);
    if (!px || w > 160) { Serial.println("[CMD] screen: no palette frame"); return; }
    static char line[16 + 2 * 160 + 8];
    const DevDump dump;
    Serial.printf("[SCREEN] begin %d %d\n", w, h);
    int len = snprintf(line, sizeof line, "[SCREEN] pal");
    for (int i = 0; i < UI_PALETTE_N && len < static_cast<int>(sizeof line) - 6; i++) len += snprintf(line + len, sizeof line - len, " %04x", ui_palette()[i]);
    Serial.println(line);
    for (int y = 0; y < h; y++) {
        len = snprintf(line, sizeof line, "[SCREEN] %d ", y);
        for (int x = 0; x < w; x++) len += snprintf(line + len, sizeof line - len, "%02x", px[y * w + x]);
        Serial.println(line);
    }
    Serial.println("[SCREEN] end");
}

// cat PATH: a file of the card as "[CAT] " lines (the settings files: up to STORAGE_FILE_MAX). rm PATH: deletes a test's scratch file,
// a name that starts with "zz" in the samples folder, nothing else.
void dev_cat(const char *path) {
    char *const text = g_storage_buf;                    // (the settings files' buffer: this runs on the UI core, as they do)
    const int n = storage_read(path, text, STORAGE_FILE_MAX);
    if (n < 0) { Serial.printf("[CMD] cat %s: no file\n", path); return; }
    const DevDump dump;
    for (char *p = text; *p;) {
        char *end = strchr(p, '\n');
        if (end) *end = 0;
        Serial.printf("[CAT] %s\n", p);
        if (!end) break;
        p = end + 1;
    }
    Serial.printf("[CMD] cat %s: %d bytes\n", path, n);
}

void dev_rm(const char *path) {                          // what a test made: a scratch sample, a captured backtrack, a song (its files, then its folder)
    static const char dir[] = STORAGE_DIR_SAMPLES "/zz", track[] = STORAGE_DIR_SAMPLES "/track";
    bool take = !strncmp(path, track, sizeof track - 1);                  // track<N>.smp, as "Capture song" names it
    if (take) { const char *c = path + sizeof track - 1; const char *d = c; while (*d >= '0' && *d <= '9') d++; take = d > c && !strcmp(d, ".smp"); }
    const bool ok = !strncmp(path, dir, sizeof dir - 1) || !strncmp(path, STORAGE_DIR_SONGS, sizeof STORAGE_DIR_SONGS - 1)
                    || !strcmp(path, STORAGE_DIR_CONFIG "/song.cfg") || !strcmp(path, STORAGE_DIR_CONFIG "/tempo.cfg")
                    || !strcmp(path, STORAGE_DIR_CONFIG "/track.cfg") || take;
    if (!ok || strstr(path, "..")) { Serial.printf("[CMD] rm: only %s*, %sN.smp, %s..., song.cfg, tempo.cfg, track.cfg\n", dir, track, STORAGE_DIR_SONGS); return; }
    Serial.printf("[CMD] rm %s: %s\n", path, storage_remove(path) ? "removed" : "not removed");
}

void run(char *line) {
    char *arg = strchr(line, ' ');
    if (arg) { *arg++ = 0; while (*arg == ' ') arg++; }
    const int v = arg ? atoi(arg) : 0;
    if (!strcmp(line, "looper")) { const unsigned s = audio_looper_state(); Serial.printf("[CMD] looper state %u (0 none 1 idle 2 armed 3 rec 4 play 5 dub), at %u %%\n", s & 0xFF, s >> 8); return; }
    if (!strcmp(line, "ping")) { Serial.println("[CMD] pong"); return; }
    if (!strcmp(line, "ev") && g_app) { dev_ev(arg); return; }
    if (!strcmp(line, "screen")) { dev_screen(); return; }
    if (!strcmp(line, "cat") && arg) { dev_cat(arg); return; }
    if (!strcmp(line, "rm") && arg) { dev_rm(arg); return; }
    if (!strcmp(line, "pput") && g_app) { preset_put(arg ? arg : ""); return; }
    if (!strcmp(line, "force")) {                         // force: the map's layout numbers (core/nav_force.h); force NAME VALUE: one changed, the map settles again
        if (arg) {                                        // from where it is; force spawn: laid out from scratch; force defaults
            char name[16] = {0};
            float x = 0;
            const int n = sscanf(arg, "%15s %f", name, &x);
            const bool bare = !strcmp(name, "spawn") || !strcmp(name, "defaults");
            if (n < 1 || (n < 2 && !bare) || !nav_tune_set(name, x)) Serial.printf("[CMD] force: no %s, or out of its range\n", name);
            if (g_app) g_app->redraw_owed = true;          // (not `dirty`: app_step clears that before it looks)
        }
        char buf[256];
        nav_tune_format(buf, sizeof buf);
        Serial.printf("[CMD] force %s\n", buf);
        return;
    }
    if (!strcmp(line, "volume") && g_app) {               // volume [X]: the master volume (0..2, a machine setting: not in a preset), live
        if (arg) {
            const float x = static_cast<float>(atof(arg));
            g_app->rack.cfg.volume = x < 0 ? 0 : (x > 2 ? 2 : x);
            engine_synth_set_master(&g_app->rack);
        }
        Serial.printf("[CMD] volume %.2f\n", g_app->rack.cfg.volume);
        return;
    }
    if (!strcmp(line, "nosave")) {                        // nosave 1|0: the settings files are not written to the card (a test's pads and sounds stay in RAM; a restart reads the card's back)
        if (arg) card_task_dev_readonly(v != 0);
        Serial.printf("[CMD] nosave %d\n", card_task_dev_is_readonly() ? 1 : 0);
        return;
    }
    if (!strcmp(line, "limiter")) {                       // limiter 1|0: the voice limiter (ADR-078); alone: its cap now and the voices it has ended
        if (arg) audio_dev_limiter(v != 0);
        Serial.printf("[CMD] limiter cap %d, ended %u\n", engine_synth_voice_limit(), engine_synth_limit_sheds());
        return;
    }
    if (!strcmp(line, "midi")) {                          // midi HH HH ..: bytes as from MIDI IN; midi clock N: a received clock at N BPM (0 stops); alone: what went out
        if (arg && !strncmp(arg, "clock ", 6)) audio_dev_midi_clock(atoi(arg + 6));
        else if (arg) {
            uint8_t b[64];
            int n = 0;
            for (char *p = arg, *end; n < 64; p = end) {
                const long x = strtol(p, &end, 16);
                if (end == p) break;
                b[n++] = static_cast<uint8_t>(x);
            }
            audio_dev_midi_in(b, n);
        }
        delay(30);
        audio_dev_midi_report();
        return;
    }
    if (!strcmp(line, "on")) { note_on(v); Serial.printf("[CMD] on %d\n", v); return; }
    if (!strcmp(line, "off")) { note_off(v); Serial.printf("[CMD] off %d\n", v); return; }
    if (!strcmp(line, "release")) { release_all(); Serial.println("[CMD] released"); return; }
    if (!strcmp(line, "chord")) {
        const int k = v < 0 ? 0 : (v > kMaxChord ? kMaxChord : v);
        release_all();
        for (int i = 0; i < k; i++) note_on(chord_note(i));
        chord_held = k;
        Serial.printf("[CMD] chord %d\n", k);
        return;
    }
    if (!strcmp(line, "eng")) {                       // eng a b c d: the oscillator engines (0 karp 1 modal 2 fm2 3 fold 4 ssaw 5 vowel 6 add 7 dust) of the first oscillators
        int idx = 0;
        const char *q = arg;
        while (q && *q && idx < 4) {
            engine_synth_set_osc_engine(idx++, atoi(q));
            q = strchr(q, ' ');
            if (q) while (*q == ' ') q++;
        }
        Serial.printf("[CMD] eng set for %d oscillators\n", idx);
        return;
    }
    if (!strcmp(line, "pieconv")) {                       // pieconv: the Convolver's PIE dot products (pie_conv2_s16) against the C sums, and their cost
        int16_t *xl = static_cast<int16_t *>(heap_caps_aligned_alloc(16, 3 * 520 * sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
        if (!xl) { Serial.println("[CMD] pieconv: no memory"); return; }
        int16_t *xr = xl + 520, *t = xr + 520;
        uint32_t seed = 12345;
        auto rnd = [&seed]() { seed = seed * 1664525u + 1013904223u; return static_cast<int16_t>(seed >> 16); };
        int bad = 0, cases = 0;
        uint32_t cyc = UINT32_MAX;
        for (int rep = 0; rep < 6; rep++) {
            for (int i = 0; i < 520; i++) {                   // full scale both ways first (taps never -32768: the module clamps them), then random
                xl[i] = rep == 0 ? -32768 : rep == 1 ? 32767 : rnd();
                xr[i] = rep == 0 ? 32767 : rep == 1 ? -32768 : rnd();
                t[i] = rep == 0 ? 32767 : rep == 1 ? -32767 : rnd();
                if (t[i] == -32768) t[i] = -32767;
            }
            for (int nv = 1; nv <= 64; nv++) {                // up to the module's 512 taps (a full-scale sum of more would pass 40 bits)
                alignas(16) int32_t acc[4];
                const uint32_t t0 = esp_cpu_get_cycle_count();
                pie_conv2_s16(xl, xr, t, nv, acc);
                const uint32_t dt = esp_cpu_get_cycle_count() - t0;
                if (nv == 16 && dt < cyc) cyc = dt;
                int64_t cl = 0, cr = 0;
                for (int j = 0; j < 8 * nv; j++) { cl += static_cast<int32_t>(t[j]) * xl[j]; cr += static_cast<int32_t>(t[j]) * xr[j]; }
                const int64_t pl = static_cast<int64_t>(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int8_t>(acc[1] & 0xff))) << 32 | static_cast<uint32_t>(acc[0]));
                const int64_t pr = static_cast<int64_t>(static_cast<uint64_t>(static_cast<int64_t>(static_cast<int8_t>(acc[3] & 0xff))) << 32 | static_cast<uint32_t>(acc[2]));
                bad += (pl != cl) + (pr != cr);
                cases += 2;
            }
        }
        heap_caps_free(xl);
        Serial.printf("[CMD] pieconv: %d of %d sums differ from C (full scale, 1..64 vectors); 128 taps x 2 channels: %u cycles\n", bad, cases, (unsigned)cyc);
        return;
    }
    if (!strcmp(line, "samples")) {                       // the samples of the library's root folder join the catalog (the test tools pick from it), then the catalog
        const int total = audio_dir_open("");
        for (int k = 0; k < total; k++) {
            audio_dir_entry_t e;
            if (audio_dir_read(k, &e, 1) == 1 && !e.dir && audio_sample_use(e.name) == -2) break;   // the catalog is full
        }
        audio_sample_info_t in;
        const int n = audio_sample_count();
        for (int i = 0; i < n; i++) if (audio_sample_info(i, &in)) Serial.printf("[CMD] sample %d %s %u frames %u Hz root %d loop %u..%u mode %d\n", i, in.name, (unsigned)in.frames, (unsigned)in.rate, in.root, (unsigned)in.loop_start, (unsigned)in.loop_end, in.loop_mode);
        Serial.printf("[CMD] %d sample(s)\n", n);
        return;
    }
    if (!strcmp(line, "dir")) {                           // dir [PATH] | dir #N: reads a folder of the library as the browser does ("" = the samples folder), timed; its first entries
        const char *path = arg ? arg : "";
        if (!strcmp(path, "-")) { audio_dir_close(); Serial.println("[CMD] dir closed"); return; }   // dir -: forgets the list (the next dir reads the card)
        if (path[0] == '#') {                             // dir #N: entry N of the folder listed last (nothing is read, nothing joins the catalog)
            audio_dir_entry_t e;
            if (audio_dir_read(atoi(path + 1), &e, 1) == 1) Serial.printf("[CMD] entry %d \"%s\"%s\n", atoi(path + 1), e.name, e.dir ? " (a folder)" : "");
            else Serial.printf("[CMD] entry %d: none\n", atoi(path + 1));
            return;
        }
        const uint32_t t0 = micros();
        const int n = audio_dir_open(path);
        const uint32_t us = micros() - t0;
        Serial.printf("[CMD] dir \"%s\": %d entries in %u us\n", path, n, (unsigned)us);
        for (int k = 0; k < n && k < 6; k++) {
            audio_dir_entry_t e;
            if (audio_dir_read(k, &e, 1) == 1) Serial.printf("[CMD]   %d %s%s\n", k, e.name, e.dir ? "/" : "");
        }
        return;
    }
    if (!strcmp(line, "use")) {                           // use NAME | use #N: a sample into the catalog by name (its path below the samples folder), timed; use alone: the catalog
        if (!arg || !*arg) {
            audio_sample_info_t in;
            int used = 0;
            const int n = audio_sample_count();
            for (int i = 0; i < n; i++) if (audio_sample_info(i, &in)) { Serial.printf("[CMD] cat %d \"%s\"\n", i, in.name); used += in.name[0] != 0; }
            Serial.printf("[CMD] catalog: %d in use of %d entries (max %d)\n", used, n, AUDIO_SAMPLES_MAX);
            return;
        }
        audio_dir_entry_t e;
        const char *name = arg;
        if (arg[0] == '#') {                              // use #N: entry N of the folder `dir` listed last (a root-folder sample)
            if (audio_dir_read(atoi(arg + 1), &e, 1) != 1 || e.dir) { Serial.printf("[CMD] use %s: no such sample in the list\n", arg); return; }
            name = e.name;
        }
        const uint32_t t0 = micros();
        const int index = audio_sample_use(name);
        const uint32_t us = micros() - t0;
        Serial.printf("[CMD] use \"%s\": index %d in %u us\n", name, index, (unsigned)us);   // -1 no such sample, -2 the catalog is full
        return;
    }
    if (!strcmp(line, "browse") && g_app) {               // browse N [REST_MS] [FIRST]: the browser on the selected pad (the root folder), FIRST rows down at once, then N rows one by one, REST_MS on each: how long the UI was held, and the stream underruns meanwhile
        int n = 8, rest = 400, first = 0;
        sscanf(arg ? arg : "", "%d %d %d", &n, &rest, &first);
        synth_ui_t *ui = &g_app->ui;
        const int pad = pads_ui_pad(ui);
        const input_event_t none = {CTL_NONE, IN_NONE, 0, false};
        const uint32_t t0 = micros();
        if (!browse_ui_open(ui, BROWSE_PAD, "", audio_millis())) { Serial.println("[CMD] browse: no card or no samples folder"); return; }
        ui->br_target = (int8_t)pad;
        ui->br_pad = g_app->pads.pad[pad];
        Serial.printf("[CMD] browse: %d entries, opened in %u us\n", ui->br_total, (unsigned)(micros() - t0));
        uint32_t under0 = 0, under1 = 0, blocks = 0;
        engine_synth_sampler_stats(&under0, &blocks);
        for (int last = -1; ui->br_cur < first && ui->br_cur != last;) { last = ui->br_cur; browse_ui_event(ui, UI_PAGE_NEXT, audio_millis()); }
        for (int k = 0; k < n; k++) {
            browse_ui_event(ui, UI_DOWN, audio_millis());
            g_app->dirty = true;
            uint32_t worst = 0, held = 0, shown_ms = 0;
            const uint32_t r0 = millis();
            while (millis() - r0 < (uint32_t)rest) {
                const uint32_t a = micros();
                app_step(g_app, none);
                const uint32_t us = micros() - a;
                if (us > worst) worst = us;
                if (us > 30000) held += us;                // (a step with a redraw takes 4 .. 16 ms)
                if (!shown_ms && ui->br_state != BR_FRESH && ui->br_state != BR_READING) shown_ms = millis() - r0;
                delay(1);
            }
            char name[PAD_NAME_MAX] = "";
            browse_ui_file(ui, name, sizeof name);
            Serial.printf("[CMD] browse row %d \"%s\": slowest step %u us, held %u us, shown after %u ms, state %d\n", ui->br_cur, name, (unsigned)worst, (unsigned)held, (unsigned)shown_ms, ui->br_state);
        }
        ui->br_done = 2;                                  // Back: the pad as it was
        app_step(g_app, none);
        engine_synth_sampler_stats(&under1, &blocks);
        Serial.printf("[CMD] browse done, stream underruns +%u\n", (unsigned)(under1 - under0));
        return;
    }
    if (!strcmp(line, "patch") && g_app) {
        char name[16] = {};
        int a = 0, b = 0;
        sscanf(arg ? arg : "", "%15s %d %d", name, &a, &b);
        if (!strcmp(name, "print")) {                     // patch print: the working sound as its patch text (changes nothing)
            // (the text's buffer from PSRAM while the command runs: a static one took 12 KB of internal RAM from the fast heap)
            constexpr int kCap = 12288;
            char *text = static_cast<char *>(heap_caps_malloc(kCap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
            if (!text) { Serial.println("[CMD] patch print: no memory"); return; }
            const int n = patch_to_text(&g_app->rack, &g_app->params, &g_app->ui, false, nullptr, false, text, kCap);
            if (n < 0) { heap_caps_free(text); Serial.println("[CMD] patch print: does not fit"); return; }
            Serial.println("[CMD] patch print begin");
            for (char *s = text; *s;) {                   // line by line (the USB console drops long writes)
                char *e = strchr(s, '\n');
                if (e) *e = 0;
                // (a fast run of lines lost whole lines on the USB console, 2026-12-02; Serial.flush() lost more: wait for room instead)
                const int need = static_cast<int>(strlen(s)) + 12;
                for (const uint32_t t0 = millis(); Serial.availableForWrite() < need && millis() - t0 < 100;) delay(1);
                Serial.printf("[PATCH] %s\n", s);
                if (!e) break;
                s = e + 1;
            }
            Serial.println("[CMD] patch print end");
            heap_caps_free(text);
            return;
        }
        if (!strcmp(name, "startup")) rack_init_startup(&g_app->rack);
        else if (!strcmp(name, "sampler")) rack_init_sampler(&g_app->rack, a, b);
        else if (!strcmp(name, "strings")) g_app->rack.cfg.type = SYNTH_STRINGS;          // the Strings type, current pages and effects (ADR-037)
        else if (!strcmp(name, "input")) g_app->rack.cfg.type = SYNTH_INPUT;              // the Input type: the board's input through row M (ADR-053)
        else if (!strcmp(name, "looper")) {               // patch looper MODE LEN: one oscillator into a Looper (mode 0 Clear 1 Rec 2 Play 3 Dub, length 0..3), one voice
            rack_t &rk = g_app->rack;
            rack_clear(&rk);
            const int o = rack_add(&rk, MOD_OSC), lp = rack_add(&rk, MOD_LOOPER);
            if (o == RACK_NONE || lp == RACK_NONE) { Serial.println("[CMD] patch looper: no room"); return; }
            rk.slot[o].v[MP_OC_LEVEL] = 0.4f;
            rk.slot[lp].v[MP_LP_MODE] = (float)(a < 0 || a > 3 ? 0 : a);
            rk.slot[lp].v[MP_LP_LEN] = (float)(b < 0 || b > 3 ? 1 : b);
            rack_audio_connect(&rk, o, lp, 0);
            rack_audio_connect(&rk, lp, RACK_OUT, 0);
            rk.cfg.voices = 1;
        }
        else if (!strcmp(name, "para")) {                 // patch para N V: N Strng oscillators (spread in detune / octave) into one filter with Para on, V voices
            const int n = a < 1 ? 4 : (a > 8 ? 8 : a);
            rack_clear(&g_app->rack);
            for (int i = 0; i < n; i++) {
                rack_insert(&g_app->rack, i, MOD_OSC);
                rack_slot_t &s = g_app->rack.slot[i];
                s.v[MP_OC_WAVE] = (float)rack_wave_pos(OC_FIRST_ENGINE + 8);
                s.v[MP_OC_PW] = 0.3f + 0.1f * (float)(i % 4);                // detune 15 .. 30 cents
                s.v[MP_OC_MORPH] = 0;                                        // saw
                s.v[MP_OC_COARSE] = (float)((i % 3 == 2) ? 12 : 0);
                s.v[MP_OC_QUAL] = 1;                                         // Mip
            }
            rack_insert(&g_app->rack, n, MOD_FILTER);
            rack_cables_from_rows(&g_app->rack);                         // (the oscillators into the filter, it into OUT: ADR-054)
            rack_set_para(&g_app->rack, n, true);
            g_app->rack.cfg.voices = (uint8_t)(b < 1 ? 4 : (b > SYNTH_MAX_VOICES ? SYNTH_MAX_VOICES : b));
        }
        else { Serial.printf("[CMD] unknown patch '%s'\n", name); return; }
        use_rack();
        Serial.printf("[CMD] patch %s %d %d\n", name, a, b);
        return;
    }
    if (!strcmp(line, "mode") && g_app) {                 // mode mono | poly [glide_index] [legato 0/1] | para [env]: Voices 1 / several (ADR-041), or Para on the first filter (a rebuild)
        char name[8] = {};
        int glide = g_app->rack.cfg.glide, legato = g_app->rack.cfg.legato;
        sscanf(arg ? arg : "", "%7s %d %d", name, &glide, &legato);
        rack_t &rk = g_app->rack;
        if (!strcmp(name, "mono")) rk.cfg.voices = 1;
        else if (!strcmp(name, "poly")) { if (rk.cfg.voices < 2) rk.cfg.voices = SYNTH_MAX_VOICES; }
        else if (!strcmp(name, "para")) {                 // mode para [env 0 legato / 1 retrig]
            int f = RACK_NONE;
            for (int i = 0; i < rk.count && f == RACK_NONE; i++) if (rk.slot[i].type == MOD_FILTER) f = i;
            if (f == RACK_NONE || !rack_set_para(&rk, f, true)) { Serial.println("[CMD] mode para: no filter that takes Para"); return; }
            rk.slot[f].penv = (uint8_t)(glide < 0 || glide >= PARA_ENV_COUNT ? 0 : glide);
            glide = rk.cfg.glide;
            if (rk.cfg.voices < 2) rk.cfg.voices = SYNTH_MAX_VOICES;
        }
        else { Serial.printf("[CMD] mode mono|poly [glide 0-6] [legato 0|1] | para [env 0-1]\n"); return; }
        g_app->rack.cfg.glide = (uint8_t)glide;
        g_app->rack.cfg.legato = (uint8_t)legato;
        use_rack();
        Serial.printf("[CMD] mode %s, %d voice(s)\n", name, synth_config_voices(&g_app->rack.cfg));
        return;
    }
    if (!strcmp(line, "voices") && g_app) {
        g_app->rack.cfg.voices = (uint8_t)(v < 1 ? 1 : (v > SYNTH_MAX_VOICES ? SYNTH_MAX_VOICES : v));
        use_rack();
        Serial.printf("[CMD] voices %d\n", g_app->rack.cfg.voices);
        return;
    }
    // play off | arp [order oct rate gate swing latch] | chord [type inv] | harm [add1 add2 unit] | echo [echoes decay rate gate] | snap N | seq 0|1 |
    // key SCALE ROOT: the play mode (ADR-075, live, no rebuild) and the keyboard's scale it reads. A value left out stays as it was.
    if (!strcmp(line, "play") && g_app) {
        play_cfg_t &p = g_app->rack.cfg.play;
        char what[8] = {};
        int a = 999, b = 999, c = 999, d = 999, e = 999, f = 999;      // (999: not given)
        sscanf(arg ? arg : "", "%7s %d %d %d %d %d %d", what, &a, &b, &c, &d, &e, &f);
        auto put = [](uint8_t &x, int v, int lo, int hi) { if (v >= lo && v <= hi) x = (uint8_t)v; };
        if (!strcmp(what, "off")) p.mode = PLAY_OFF;
        else if (!strcmp(what, "arp")) { p.mode = PLAY_ARP; put(p.order, a, 0, 5); put(p.octaves, b, 1, 4); put(p.rate, c, 0, PLAY_RATES - 1); put(p.gate, d, 5, 100); put(p.swing, e, 0, 75); put(p.latch, f, 0, 1); }
        else if (!strcmp(what, "chord")) { p.mode = PLAY_CHORD; put(p.chord, a, 0, PLAY_CHORDS - 1); put(p.inv, b, 0, 3); }
        else if (!strcmp(what, "harm")) {
            p.mode = PLAY_HARM; put(p.unit, c, 0, 1);
            if (a >= -24 && a <= 24) p.add1 = (int8_t)a;
            if (b >= -24 && b <= 24) p.add2 = (int8_t)b;
        }
        else if (!strcmp(what, "echo")) { p.mode = PLAY_DELAY; put(p.echoes, a, 1, 8); put(p.decay, b, 0, 90); put(p.rate, c, 0, PLAY_RATES - 1); put(p.gate, d, 5, 100); }
        else if (!strcmp(what, "snap")) put(p.snap, a, 0, 3);
        else if (!strcmp(what, "seq")) put(p.seq, a, 0, 1);
        else if (!strcmp(what, "key")) { scl_keys_t k = *keyboard(); if (a >= 0 && a < SCL_SCALES) k.scale = (uint8_t)a; if (b >= 0 && b < 12) k.root = (uint8_t)b; keyboard_set(k); }
        else { Serial.println("[CMD] play off | arp [order oct rate gate swing latch] | chord [type inv] | harm [add1 add2 unit] | echo [n decay rate gate] | snap 0-3 | seq 0|1 | key SCALE ROOT"); return; }
        audio_set_params(&g_app->rack, &g_app->params);
        g_app->dirty = true;
        Serial.printf("[CMD] play mode %d snap %d seq %d | arp order %d oct %d rate %d gate %d swing %d latch %d | chord %d inv %d | harm %d %d unit %d | echo %d decay %d | key %d root %d\n",
                      p.mode, p.snap, p.seq, p.order, p.octaves, p.rate, p.gate, p.swing, p.latch, p.chord, p.inv, p.add1, p.add2, p.unit, p.echoes, p.decay,
                      keyboard()->scale, keyboard()->root);
        return;
    }
    if (!strcmp(line, "popup") && g_app) {                // popup info | error | ask: raises a test popup (ui/popup.h); the answer is printed
        const char *k = arg ? arg : "";
        auto answer = [](void *, bool yes) { Serial.printf("[CMD] popup answer %s\n", yes ? "yes" : "no"); };
        if (!strcmp(k, "error")) popup_error(&g_app->popup, nullptr, "The card could not be read. Check that it is inserted.", answer, nullptr);
        else if (!strcmp(k, "ask")) popup_ask(&g_app->popup, "SD CARD", "The card is not formatted. Format it?", false, answer, nullptr);
        else popup_info(&g_app->popup, "SD CARD", "Card inserted", 0, millis(), 2000);
        g_app->redraw_owed = true;                         // not `dirty`: app_step clears that before it looks
        Serial.printf("[CMD] popup %s\n", k[0] ? k : "info");
        return;
    }
    if (!strcmp(line, "mi") && g_app) {                   // mi <name|number|next|prev|list> [timbre morph harm]: every rack OSC plays that MI model (ADR-039)
        char what[16] = {};
        float t = -1, m = -1, h = -1;
        sscanf(arg ? arg : "", "%15s %f %f %f", what, &t, &m, &h);
        if (!strcmp(what, "list")) {
            for (int i = 0; i < sc::MI_MODELS; i++) Serial.printf("[CMD] mi %d %s\n", i, sc::mi_model_name(i));
            return;
        }
        int cur = -1;
        for (int i = 0; i < g_app->rack.count && cur < 0; i++)
            if (g_app->rack.slot[i].type == MOD_OSC && rack_wave_id((int)g_app->rack.slot[i].v[MP_OC_WAVE]) >= OC_FIRST_MI) cur = rack_wave_id((int)g_app->rack.slot[i].v[MP_OC_WAVE]) - OC_FIRST_MI;
        int model = -1;
        if (!strcmp(what, "next")) model = (cur + 1) % sc::MI_MODELS;
        else if (!strcmp(what, "prev")) model = cur <= 0 ? sc::MI_MODELS - 1 : cur - 1;
        else if (what[0] >= '0' && what[0] <= '9') model = atoi(what);
        else for (int i = 0; i < sc::MI_MODELS; i++) if (!strcasecmp(what, sc::mi_model_name(i))) model = i;
        if (model < 0 || model >= sc::MI_MODELS) { Serial.printf("[CMD] mi: unknown model '%s' (mi list)\n", what); return; }
        int n = 0;
        for (int i = 0; i < g_app->rack.count; i++) {
            rack_slot_t &s = g_app->rack.slot[i];
            if (s.type != MOD_OSC) continue;
            s.v[MP_OC_WAVE] = (float)rack_wave_pos(OC_FIRST_MI + model);
            if (t >= 0) s.v[MP_OC_PW] = t < 0.05f ? 0.05f : (t > 0.95f ? 0.95f : t);        // Timb shares PW's range
            if (m >= 0) s.v[MP_OC_MORPH] = m > 1 ? 1 : m;
            if (h >= 0) s.v[MP_OC_HARM] = h > 1 ? 1 : h;
            n++;
        }
        use_rack();
        Serial.printf("[CMD] mi %d %s on %d oscillators\n", model, sc::mi_model_name(model), n);
        return;
    }
    if (!strcmp(line, "flt") && g_app) {                  // flt T: the type of every FL module (0 Off 1 LP 2 BP 3 HP 4 LP24 5 Notch 6 LP6 7 Ladr 8 ChLP 9 AP), a live change
        for (int i = 0; i < g_app->rack.count; i++)
            if (g_app->rack.slot[i].type == MOD_FILTER) g_app->rack.slot[i].v[MP_FL_TYPE] = (float)(v < 0 ? 0 : (v >= FILT_COUNT ? FILT_COUNT - 1 : v));
        audio_set_params(&g_app->rack, &g_app->params);
        Serial.printf("[CMD] flt %d\n", v);
        return;
    }
    if (!strcmp(line, "str") && g_app) {                  // str <field> <value>: Strings settings for tests (wave osc det mix lvl lp), "str fx 0" = every FX slot None
        char f[8] = {};
        float x = 0;
        sscanf(arg ? arg : "", "%7s %f", f, &x);
        str_params_t &s = g_app->params.str;
        if (!strcmp(f, "wave")) s.wave = (uint8_t)x;
        else if (!strcmp(f, "osc")) s.osc = (uint8_t)x;
        else if (!strcmp(f, "det")) s.detune = x;
        else if (!strcmp(f, "mix")) s.mix = x;
        else if (!strcmp(f, "lvl")) s.level = x;
        else if (!strcmp(f, "lp")) s.lp_on = (uint8_t)x;
        else if (!strcmp(f, "fx")) clear_row_m();
        else { Serial.println("[CMD] str wave|osc|det|mix|lvl|lp|fx <value>"); return; }
        audio_build(&g_app->rack, &g_app->params);
        Serial.printf("[CMD] str %s %g\n", f, (double)x);
        return;
    }
    if (!strcmp(line, "pad") && g_app) {                  // the Pads section for tests: pad on|off, fill F N, def <A1> <pads.cfg words>, push|rel K, stop, clock 0|1, mem
        char sub[8] = {};
        int used = 0;
        const char *s = arg ? arg : "";
        if (sscanf(s, "%7s%n", sub, &used) < 1) { Serial.println("[CMD] pad on|off|fill F N|def A1 ...|push K|rel K|stop|clock 0/1|mem|edit F OP AMOUNT"); return; }
        s += used;
        while (*s == ' ') s++;
        const int a = atoi(s);
        if (!strcmp(sub, "on") || !strcmp(sub, "off")) { app_set_section(g_app, !strcmp(sub, "on")); Serial.printf("[CMD] pad section %s\n", sub); return; }
        if (!strcmp(sub, "fill")) {                       // fill F N: catalog file F on pads 0..N-1 (one-shot, default settings)
            int f = 0, n = 0;
            sscanf(s, "%d %d", &f, &n);
            audio_sample_info_t in;
            if (!audio_sample_info(f, &in)) { Serial.printf("[CMD] pad fill: no sample %d\n", f); return; }
            for (int k = 0; k < n && k < PAD_COUNT; k++) {
                pad_default(&g_app->pads.pad[k]);
                snprintf(g_app->pads.pad[k].file, PAD_NAME_MAX, "%s", in.name);
                app_pad_changed(g_app, k);
            }
            Serial.printf("[CMD] pad fill %s x %d\n", in.name, n);
            return;
        }
        if (!strcmp(sub, "def")) {                        // def A1 <words>: that pad as a pads.cfg line ("loop 1 xfade 20 file name")
            int label = -1;
            if (s[0] >= 'A' && s[0] <= 'D') label = (s[0] - 'A') * PADS_PER_BANK + atoi(s + 1) - 1;
            const char *words = strchr(s, ' ');
            if (label < 0 || label >= PAD_COUNT || !words) { Serial.println("[CMD] pad def: A1..D16 then pads.cfg words"); return; }
            pad_default(&g_app->pads.pad[label]);
            pad_parse(&g_app->pads.pad[label], words + 1);
            app_pad_changed(g_app, label);
            Serial.printf("[CMD] pad def %s\n", s);
            return;
        }
        if (!strcmp(sub, "push")) { audio_pad_push(a); Serial.printf("[CMD] pad push %d\n", a); return; }
        if (!strcmp(sub, "rel"))  { audio_pad_release(a); Serial.printf("[CMD] pad rel %d\n", a); return; }
        if (!strcmp(sub, "stop")) { audio_pads_stop(); Serial.println("[CMD] pad stop"); return; }
        if (!strcmp(sub, "clock")) { g_app->pads_run = a != 0; Serial.printf("[CMD] pad clock %d\n", a); return; }
        if (!strcmp(sub, "mem")) {                        // the heaps: internal RAM and PSRAM free / largest block, the engine's two heaps
            size_t fu = 0, fc = 0, fh = 0, bu = 0, sp = 0;
            engine_synth_heap_stats(&fu, &fc, &fh, &bu, &sp);
            Serial.printf("[CMD] pad mem: internal free %u largest %u, PSRAM free %u largest %u, fast heap %u / %u (high %u), bulk used %u, spilled %u, playing %llx\n",
                          (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                          (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM),
                          (unsigned)fu, (unsigned)fc, (unsigned)fh, (unsigned)bu, (unsigned)sp, (unsigned long long)audio_pads_playing());
            return;
        }
        if (!strcmp(sub, "rec")) {                        // rec S [keep]: records what plays for S seconds into a scratch file, and how the card kept up (keep: zzrec.smp stays)
            const int secs = a > 0 && a <= 60 ? a : 5;
            uint32_t u0 = 0, u1 = 0, rd = 0, frames = 0, lost = 0;
            engine_synth_sampler_stats(&u0, &rd);
            const uint32_t t0 = millis();
            if (!audio_capture_start("zzrec", 0, 0, (uint32_t)secs * (uint32_t)audio_rate())) { Serial.println("[CMD] pad rec: refused (busy, no card or no memory)"); return; }
            int st = CAPTURE_ST_ARMED;
            while (millis() - t0 < (uint32_t)secs * 1000u + 8000u) {
                st = audio_capture_poll(&frames, &lost);
                if (st == CAPTURE_ST_DONE || st == CAPTURE_ST_FAILED || st == CAPTURE_ST_EMPTY) break;
                delay(20);
            }
            const uint32_t ms = millis() - t0;
            audio_capture_done();
            engine_synth_sampler_stats(&u1, &rd);
            if (!strstr(s, "keep")) storage_remove(STORAGE_DIR_SAMPLES "/zzrec.smp");
            Serial.printf("[CMD] pad rec %d s: %s, %u frames, %u lost, finished after %u ms, stream underruns +%u, ring peak %u of %u\n", secs,
                          st == CAPTURE_ST_DONE ? "done" : st == CAPTURE_ST_FAILED ? "FAILED" : st == CAPTURE_ST_EMPTY ? "EMPTY" : "TIMEOUT",
                          (unsigned)frames, (unsigned)lost, (unsigned)ms, (unsigned)(u1 - u0), (unsigned)sc::capture_tap().peak(), (unsigned)sc::capture_tap().size());
            return;
        }
        if (!strcmp(sub, "verify")) {                     // verify 0|1: the card driver reads every write back and compares (slow), and its counts
            uint32_t n = 0, bad = 0;
            sd_card_verify(a != 0, &n, &bad);
            Serial.printf("[CMD] pad verify %d: %u sectors read back, %u differed\n", a != 0, (unsigned)n, (unsigned)bad);
            return;
        }
        if (!strcmp(sub, "fx")) {                         // fx clear | fx route N | fx <A|B|C> <code> [values]: the Pads section's FX chains
            rack_t *fx = &g_app->pads.fx;
            char w[8] = {}, code[8] = {};
            int n = 0;
            if (sscanf(s, "%7s%n", w, &n) < 1) { Serial.println("[CMD] pad fx clear | route N | <A|B|C> <code> [values]"); return; }
            s += n;
            if (!strcmp(w, "clear")) rack_init_fx(fx);
            else if (!strcmp(w, "route")) fx->fx_route = (uint8_t)(atoi(s) >= 0 && atoi(s) < RACK_ROUTE_COUNT ? atoi(s) : 0);
            else {
                const int row = w[0] - 'A';
                int t = MOD_TYPE_COUNT;
                if (sscanf(s, "%7s%n", code, &n) == 1) for (int k = 0; k < MOD_TYPE_COUNT; k++) if (!strcasecmp(code, rack_type_code((module_type_t)k))) t = k;
                if (row < 0 || row >= RACK_ROWS || t == MOD_TYPE_COUNT || !rack_insert_row(fx, fx->count, row, (module_type_t)t)) {
                    Serial.printf("[CMD] pad fx: '%s %s' refused (a chain A..C, an effect's code, 4 a chain)\n", w, code);
                    return;
                }
                s += n;
                float x = 0;
                for (int i = 0; i < rack_mparam_count((module_type_t)t) && sscanf(s, "%f%n", &x, &n) == 1; i++, s += n) fx->slot[fx->count - 1].v[i] = x;
            }
            audio_pads_fx(&g_app->pads, &g_app->rack);
            Serial.printf("[CMD] pad fx: %d module(s), route %s\n", fx->count, rack_route_name(fx->fx_route));
            return;
        }
        if (!strcmp(sub, "edit")) {                       // edit F OP AMOUNT [AMOUNT2]: catalog file F through ProcOp OP (pads.h PROC_*) into a scratch file, timed
            int f = 0, op = 0, amt = 0, amt2 = 0;
            sscanf(s, "%d %d %d %d", &f, &op, &amt, &amt2);
            audio_sample_info_t in;
            if (!audio_sample_info(f, &in)) { Serial.printf("[CMD] pad edit: no sample %d\n", f); return; }
            uint32_t u0 = 0, u1 = 0, rd = 0;
            engine_synth_sampler_stats(&u0, &rd);
            const size_t free0 = heap_caps_get_free_size(MALLOC_CAP_SPIRAM), big0 = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
            const uint32_t t0 = millis();
            if (!audio_render_start(in.name, "zzedit", op, amt, amt2)) {
                Serial.printf("[CMD] pad edit %s op %d amount %d: refused, PSRAM free %u largest %u\n", in.name, op, amt, (unsigned)free0, (unsigned)big0);
                return;
            }
            const size_t free1 = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
            int pct = 0, state = RENDER_STATE_RUNNING;
            while ((state = audio_render_poll(&pct)) == RENDER_STATE_RUNNING && millis() - t0 < 600000) delay(20);
            const uint32_t ms = millis() - t0;
            audio_render_done();
            engine_synth_sampler_stats(&u1, &rd);
            storage_remove(STORAGE_DIR_SAMPLES "/zzedit.smp");
            Serial.printf("[CMD] pad edit %s frames %u rate %u op %d amount %d: %s in %u ms, memory %u (PSRAM free %u largest %u before), underruns +%u\n", in.name,
                          (unsigned)in.frames, (unsigned)in.rate, op, amt, state == RENDER_STATE_DONE ? "done" : state == RENDER_STATE_FAILED ? "FAILED" : "TIMEOUT", (unsigned)ms,
                          (unsigned)(free0 - free1), (unsigned)free0, (unsigned)big0, (unsigned)(u1 - u0));
            if (sc::g_proc_frames)                        // ENGINE_PROFILE: where a spectral frame's time went (ms of CPU per frame at 240 MHz)
                Serial.printf("[CMD] pad edit frames %u, ms each: load %.2f, fft %.2f, spectrum %.2f, ifft %.2f, overlap %.2f\n", (unsigned)sc::g_proc_frames,
                              sc::g_proc_prof[0] / 240000.0 / sc::g_proc_frames, sc::g_proc_prof[1] / 240000.0 / sc::g_proc_frames,
                              sc::g_proc_prof[2] / 240000.0 / sc::g_proc_frames, sc::g_proc_prof[3] / 240000.0 / sc::g_proc_frames,
                              sc::g_proc_prof[4] / 240000.0 / sc::g_proc_frames);
            return;
        }
        Serial.printf("[CMD] pad: unknown '%s'\n", sub);
        return;
    }
    if (!strcmp(line, "fx") && g_app) {                   // fx clear | fx <code> [v0 .. v7]: append an FX module at the end of the signal, run once (code as on the RACK tab: DL RV CH ...; values in the module's units, missing = default)
        char code[8] = {};
        int used = 0;
        const char *s = arg ? arg : "";
        if (sscanf(s, "%7s%n", code, &used) < 1) { Serial.println("[CMD] fx clear | fx <code> [values...]"); return; }
        if (!strcmp(code, "clear")) { clear_row_m(); audio_build(&g_app->rack, &g_app->params); Serial.println("[CMD] fx clear"); return; }
        int t = MOD_TYPE_COUNT;
        for (int k = 0; k < MOD_TYPE_COUNT; k++) if (!strcasecmp(code, rack_type_code((module_type_t)k)) && rack_is_processor((module_type_t)k)) t = k;
        const int slot = t < MOD_TYPE_COUNT ? rack_append(&g_app->rack, (module_type_t)t) : RACK_NONE;   // at the end of the signal
        if (slot == RACK_NONE) { Serial.printf("[CMD] fx: '%s' is not an effect, or the rack is full\n", code); return; }
        if (rack_can_para(&g_app->rack, slot)) rack_set_para(&g_app->rack, slot, true);   // (it runs once, as row M did)
        s += used;
        float x = 0;
        int n = 0;
        for (int i = 0; i < rack_mparam_count((module_type_t)t) && sscanf(s, "%f%n", &x, &n) == 1; i++, s += n) g_app->rack.slot[slot].v[i] = x;
        audio_build(&g_app->rack, &g_app->params);
        char desc[32];
        rack_describe(&g_app->rack, slot, desc, sizeof desc);
        Serial.printf("[CMD] fx %s at the end\n", desc);
        return;
    }
#if defined(HWV1) || defined(HWV2)
    if (!strcmp(line, "power")) {                         // power: the power button, the USB cable, the battery (raw count, pin, result) and the mux's spare input
        int raw = 0, pin = 0;
        board_battery_debug(&raw, &pin);
        Serial.printf("[CMD] power button %s, usb host %s, battery raw %d pin %d mV -> %d mV %d %%, aux raw %d %s\n", board_power_button_on() ? "down" : "up",
                      board_usb_host() ? "yes" : "no", raw, pin, power_battery_mv(), power_battery_percent(), input_esp32_aux_raw(), input_esp32_aux_pushed() ? "pushed" : "idle");
        return;
    }
    if (!strcmp(line, "storage")) {                       // storage: restarts into the USB card reader (its own firmware, card_reader_esp32.cpp), whatever the power button says
        Serial.println("[CMD] storage: restarting as the card reader (back: the joystick held 2 s, or the power button up then down)");
        if (g_app) app_save_now(g_app);
        delay(100);
        board_card_reader();
        Serial.println("[CMD] storage: no card reader firmware");
        return;
    }
    if (!strcmp(line, "leds")) {                          // leds N: only chain LED N lit (red) for 5 s, leds all: every LED white; to check the chain order
        if (arg && (!strcmp(arg, "off") || !strcmp(arg, "on"))) { leds_esp32_enable(!strcmp(arg, "on")); Serial.printf("[CMD] leds %s\n", arg); return; }
        const bool all = arg && !strcmp(arg, "all");
        leds_esp32_test(all ? -1 : v, 5000);
        Serial.printf("[CMD] leds %s\n", all ? "all" : arg ? arg : "0");
        return;
    }
#endif
    if (!strcmp(line, "volsweep") && g_app) {             // volsweep ui|params|draw|direct [SECONDS [PERIOD_MS]] | volsweep off: see VolSweep
        char *w = arg ? strtok(arg, " ") : nullptr;
        char *s1 = w ? strtok(nullptr, " ") : nullptr, *s2 = s1 ? strtok(nullptr, " ") : nullptr;
        int mode = 0;
        for (int k = 1; k < 6; k++) if (w && !strcmp(w, kVolModes[k])) mode = k;
        if (g_vs.mode) {                                  // one running: its report, the volume put back
            vol_sweep_report();
            g_app->rack.cfg.volume = g_vs.start_volume;
            audio_set_params(&g_app->rack, &g_app->params);
            g_app->dirty = true;
        }
        g_vs = VolSweep{};
        if (mode) {
            const int secs = s1 ? atoi(s1) : 5, per = s2 ? atoi(s2) : 20;
            g_vs.mode = mode;
            g_vs.start_volume = g_app->rack.cfg.volume;
            g_vs.period = (uint32_t)(per < 1 ? 1 : per);
            g_vs.next = millis();
            g_vs.until = g_vs.next + (uint32_t)(secs < 1 ? 1 : secs) * 1000u;
            Serial.printf("[CMD] volsweep %s for %d s, a step every %u ms\n", kVolModes[mode], secs < 1 ? 1 : secs, (unsigned)g_vs.period);
        }
        return;
    }
    if (!strcmp(line, "dump")) { audio_dev_dump(v); return; }       // dump N: the next N output samples as "[DUMP]" lines (audio_esp32.cpp)
#ifdef DEV_PERF_STREAM
    if (!strcmp(line, "perf")) { perf_stream_cmd(arg); return; }   // perf [on | off | rate N | pmu off|stalls|cache|insn]: the live stream of tools/perf_view
#endif
#ifdef HWV2
    if (!strcmp(line, "rec") && arg) {                    // rec start [S] [keep] | stat | stop: a recording that runs while other commands do
        static bool keep = false;
        static uint32_t t0 = 0;
        const char *a = arg;
        if (!strncmp(a, "start", 5)) {
            const int secs = atoi(a + 5) > 0 ? atoi(a + 5) : 10;
            keep = strstr(a, "keep") != nullptr;
            t0 = millis();
            const bool ok = audio_capture_start("zzrec", 0, 0, (uint32_t)secs * (uint32_t)audio_rate());
            Serial.printf("[CMD] rec start %d s: %s\n", secs, ok ? "ok" : "refused (busy, no card or no memory)");
            return;
        }
        if (!strcmp(a, "stop")) audio_capture_stop();
        uint32_t frames = 0, lost = 0;
        const int st = audio_capture_poll(&frames, &lost);
        const sc::CaptureTap &tap = sc::capture_tap();
        Serial.printf("[CMD] rec stat: state %d, %u frames, %u lost, ring peak %u of %u, %lu ms\n", st, (unsigned)frames, (unsigned)lost,
                      (unsigned)tap.peak(), (unsigned)tap.size(), (unsigned long)(millis() - t0));
        if (st == CAPTURE_ST_DONE || st == CAPTURE_ST_FAILED || st == CAPTURE_ST_EMPTY) {
            audio_capture_done();
            if (!keep) storage_remove(STORAGE_DIR_SAMPLES "/zzrec.smp");
        }
        return;
    }
    if (!strcmp(line, "diag")) {                          // diag: why the screen or the sound did not start (reset reason, loading screen, panel transfers, codec, I2C)
        static const char *const reasons[] = {"unknown", "power-on", "external pin", "software", "panic", "interrupt watchdog", "task watchdog",
                                              "other watchdog", "deep sleep", "brownout", "SDIO", "USB", "JTAG", "efuse", "power glitch", "CPU lockup"};
        const int r = (int)esp_reset_reason();
        Serial.printf("[CMD] diag: uptime %lu ms, last reset: %s (%d)\n", (unsigned long)millis(), r >= 0 && r < 16 ? reasons[r] : "?", r);
        display_esp32_diag();
        codec_es8388_diag();
        return;
    }
    if (!strcmp(line, "lcd") && arg && (!strcmp(arg, "init") || !strcmp(arg, "reset"))) {   // lcd init | reset: the panel's setup again (reset: SWRESET first)
        display_esp32_setup_again(!strcmp(arg, "reset"));
        Serial.printf("[CMD] lcd %s: asked of the display task\n", arg);
        return;
    }
    if (!strcmp(line, "codec") && arg && !strncmp(arg, "reg", 3)) {   // codec regs | codec reg R | codec reg R V: the ES8388's registers (R, V: decimal or 0x..)
        if (!strcmp(arg, "regs")) {
            for (int r = 0; r <= 0x34; r += 8) {
                char row[96];
                int n = snprintf(row, sizeof row, "[CMD] codec regs 0x%02X:", r);
                for (int k = r; k < r + 8 && k <= 0x34; k++) n += snprintf(row + n, sizeof row - n, " %02X", codec_es8388_dev_get(k) & 0xFF);
                Serial.println(row);
            }
            return;
        }
        int r = -1, val = -1;
        const int got = sscanf(arg + 3, "%i %i", &r, &val);
        if (got < 1 || r < 0 || r > 0x3F) { Serial.println("[CMD] codec reg R [V] | codec regs"); return; }
        if (got >= 2) Serial.printf("[CMD] codec reg 0x%02X <- 0x%02X: %s\n", r, val & 0xFF, codec_es8388_dev_put(r, val) ? "ok" : "no answer");
        Serial.printf("[CMD] codec reg 0x%02X = 0x%02X\n", r, codec_es8388_dev_get(r) & 0xFF);
        return;
    }
    if (!strcmp(line, "codec") && arg && !strcmp(arg, "start")) {   // codec start: the ES8388's setup again (then unmuted if the loading screen is over)
        const bool ok = codec_es8388_start_again();
        if (ok) power_audio_resume();
        Serial.printf("[CMD] codec start: %s\n", ok ? "set up" : "failed");
        codec_es8388_diag();
        return;
    }
#endif
    if (!strcmp(line, "sleep")) {                          // sleep: sleep mode at once (MACHINE > Sleep now); alone it also says the state. `wake` wakes it
        if (!g_app) return;
        if (!arg) g_app->ui.sleep_req = true;
        Serial.printf("[CMD] sleep: %s, idle time %d min\n", g_app->asleep ? "asleep" : "awake (going to sleep)", g_app->rack.cfg.sleep_min);
        return;
    }
    if (!strcmp(line, "wake")) {                           // wake: the same as a key (after the first 0.8 s of sleep)
        if (g_app) app_activity(g_app);
        Serial.printf("[CMD] wake: %s\n", g_app && g_app->asleep ? "still asleep (the first 0.8 s)" : "awake");
        return;
    }
    if (!strcmp(line, "status")) { Serial.printf("[CMD] status chord %d, uptime %lu ms, free heap %u\n", chord_held, (unsigned long)millis(), (unsigned)ESP.getFreeHeap()); return; }
    Serial.printf("[CMD] unknown '%s'\n", line);
}
}  // namespace

extern "C" void serial_cmd_attach(app_t *app) { g_app = app; }
#ifdef DEV_PERF_STREAM
extern "C" uint32_t dev_cycles(void) { return esp_cpu_get_cycle_count(); }   // (app.c's frame parts)
#endif

extern "C" void serial_cmd_poll(void) {
    static char buf[320];                                 // (a preset's line through pput: a module's values, a sequence's steps)
    static int n = 0;
    vol_sweep_tick();
    while (Serial.available() > 0) {
        const int ch = Serial.read();
        if (ch == '\n' || ch == '\r') {
            buf[n] = 0;
            if (n) run(buf);
            n = 0;
        } else if (n < static_cast<int>(sizeof buf) - 1) {
            buf[n++] = static_cast<char>(ch);
        }
    }
}
#endif
