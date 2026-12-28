// Stand-ins for the platform (no audio, no SDL, no card) so the application core runs on its own: used by tools/host/ui_dump.c and
// the UI tests (tests/ui). Environment switches: UI_DUMP_SD_SLOW, UI_DUMP_CARD=new|slow|part, UI_DUMP_BOARD=hwv1 (see below).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app/app.h"
#include "core/audio.h"
#include "hal/hal_display.h"
#include "hal/hal_leds.h"
#include "hal/hal_mem.h"
#include "hal/hal_power.h"
#include "core/card_layout.h"

// no audio in this tool
void audio_init(void) {}
void audio_shutdown(void) {}
int ui_stub_builds;                                                  // audio_build calls (the UI tests check the section switch)
void audio_build(const rack_t *r, const synth_params_t *p) { (void)r; (void)p; ui_stub_builds++; }
void audio_cpu_estimate(const rack_t *r, const synth_params_t *p, audio_cpu_t *out) {
    (void)p;
    out->ok = true; out->rough = false;
    out->voices = (uint8_t)synth_config_voices(&r->cfg);
    out->fit = 6; out->all_pct = (uint16_t)(out->voices * 12 + 8);
}
void audio_cpu_live(audio_cpu_t *out) { out->now_pct = 35; out->cap = out->voices; }
void audio_set_params(const rack_t *r, const synth_params_t *p) { (void)r; (void)p; }
void audio_set_master(const rack_t *r) { (void)r; }
void audio_build_patch(const rack_t *r, const synth_params_t *p) { (void)r; (void)p; ui_stub_builds++; }
// The library: demo0..2, then the files the processing "wrote" (stub_extra: their names and lengths; a hidden one has no name).
#define STUB_EXTRA 24
static char stub_extra[STUB_EXTRA][AUDIO_NAME_MAX];
static uint32_t stub_extra_frames[STUB_EXTRA];
static int stub_n_extra, stub_listed;                                 // written / listed by the last rescan
int audio_sample_count(void) { return 3 + stub_listed; }
int audio_osc_preview(int m, float t, float mo, float h, int period, int16_t *out, int n) {   // no engine here: the UI shows the model name
    (void)m; (void)t; (void)mo; (void)h; (void)period; (void)out; (void)n;
    return 0;
}
int audio_engine_preview(int e, float t, float mo, int period, int16_t *out, int n, int *per) {   // (the same: the engine's name)
    (void)e; (void)t; (void)mo; (void)period; (void)out; (void)n; (void)per;
    return 0;
}
uint32_t audio_osc_scope(int rack_id, int16_t *out, int n) { (void)rack_id; (void)out; (void)n; return 0; }   // (nothing plays: the rendered picture)
bool audio_sample_info(int i, audio_sample_info_t *o) {
    if (i < 0 || i >= 3 + stub_listed) return false;
    memset(o, 0, sizeof *o);
    if (i < 3) snprintf(o->name, sizeof o->name, "demo%d", i); else snprintf(o->name, sizeof o->name, "%s", stub_extra[i - 3]);
    o->frames = i < 3 ? 96000 : stub_extra_frames[i - 3]; o->rate = 48000; o->root = 60; o->slices = i == 2 ? 8 : 0;
    for (int k = 0; k < 8; k++) o->slice[k] = k * 12000;
    for (int k = 0; k < 64; k++) o->peaks[k] = 255 - k * 3;
    o->loop_start = 20000; o->loop_end = 70000; o->loop_mode = i == 1 ? 1 : 0;     // demo1 has loop points, demo0 / demo2 only the numbers
    return true;
}
int audio_sample_find(const char *name) {
    audio_sample_info_t in;
    for (int i = 0; name && name[0] && i < 3 + stub_listed; i++) if (audio_sample_info(i, &in) && !strcmp(in.name, name)) return i;
    return -1;
}
// The card for the browser: its root holds the folder "kit", demo0..2 and what was recorded or processed; "kit" holds hat, snare and tom.
// A file enters the catalog when it is asked for (a written one: with everything written before it).
int audio_sample_use(const char *name) {
    const int have = audio_sample_find(name);
    if (have >= 0 || !name || !name[0]) return have;
    for (int i = stub_listed; i < stub_n_extra; i++) if (!strcmp(stub_extra[i], name)) { stub_listed = stub_n_extra; return 3 + i; }
    if (strcmp(name, "kit/hat") && strcmp(name, "kit/snare") && strcmp(name, "kit/tom")) return -1;
    if (stub_n_extra >= STUB_EXTRA) return -2;
    snprintf(stub_extra[stub_n_extra], sizeof stub_extra[0], "%s", name);
    stub_extra_frames[stub_n_extra] = 48000;
    stub_listed = ++stub_n_extra;
    return 3 + stub_listed - 1;
}
// The same without waiting: a file that is not in the catalog yet takes ui_stub_request_steps calls to arrive (the board's card).
int ui_stub_request_steps;
static char stub_asked[AUDIO_NAME_MAX];
static int stub_asked_left;
int audio_sample_request(const char *name) {
    const int have = audio_sample_find(name);
    if (have >= 0 || !name || !name[0]) return have;
    if (strcmp(stub_asked, name)) { snprintf(stub_asked, sizeof stub_asked, "%s", name); stub_asked_left = ui_stub_request_steps; }
    if (ui_stub_request_steps && stub_asked_left > 0) { stub_asked_left--; return -3; }
    stub_asked[0] = 0;
    return audio_sample_use(name);
}
static audio_dir_entry_t stub_dir[128];
static int stub_dir_n;
static void stub_dir_add(const char *name, int dir) {
    snprintf(stub_dir[stub_dir_n].name, sizeof stub_dir[0].name, "%s", name);
    stub_dir[stub_dir_n++].dir = (uint8_t)dir;
}
static int stub_presets_open(const char *dir);                         // (below, with the RAM card)
static int stub_below(const char *dir, bool folders_only, const char *versions);
int audio_dir_open(const char *dir) {
    stub_dir_n = 0;
    if (dir && dir[0] == '!') dir++;                                       // (nothing is ever left out here)
    if (dir && dir[0] == ':') return stub_presets_open(dir + 1);
    if (dir && dir[0] == '+') return stub_below("system/songs", true, NULL);
    if (dir && dir[0] == '^') return stub_below(dir + 1, false, NULL);
    if (dir && dir[0] == '~') {
        char lib[96];
        snprintf(lib, sizeof lib, dir[1] ? "system/samples/%s" : "system/samples", dir + 1);
        return stub_below(lib, false, "~");
    }
    if (dir && !strcmp(dir, "kit")) { stub_dir_add("hat", 0); stub_dir_add("snare", 0); stub_dir_add("tom", 0); return stub_dir_n; }
    if (dir && dir[0]) return -1;
    stub_dir_add("kit", 1); stub_dir_add("demo0", 0); stub_dir_add("demo1", 0); stub_dir_add("demo2", 0);
    for (int i = 0; i < stub_n_extra; i++) if (stub_extra[i][0] && !strchr(stub_extra[i], '~') && !strchr(stub_extra[i], '/')) stub_dir_add(stub_extra[i], 0);
    return stub_dir_n;
}
int ui_stub_dir_closes;
void audio_dir_close(void) { ui_stub_dir_closes++; }
int audio_dir_read(int first, audio_dir_entry_t *out, int max) {
    int n = 0;
    for (; n < max && first >= 0 && first + n < stub_dir_n; n++) out[n] = stub_dir[first + n];
    return n;
}
// The processing: done at once, a new library entry of the source's length (Pad to: the amount) once the app rescans.
int ui_stub_renders, ui_stub_render_op, ui_stub_render_amount, ui_stub_render_amount2, ui_stub_removed;
char ui_stub_render_src[AUDIO_NAME_MAX], ui_stub_removed_last[96];
static int stub_render_state;
uint32_t ui_stub_render_from, ui_stub_render_to;
bool audio_render_start(const char *src, const char *dst, int op, int amount, int amount2) { return audio_render_part(src, dst, op, amount, amount2, 0, 0); }
bool audio_render_part(const char *src, const char *dst, int op, int amount, int amount2, uint32_t from, uint32_t to) {
    if (stub_render_state == 1 || stub_n_extra >= STUB_EXTRA) return false;
    audio_sample_info_t in;
    uint32_t frames = 96000;
    for (int i = 0; i < 3 + stub_listed; i++) if (audio_sample_info(i, &in) && !strcmp(in.name, src)) frames = in.frames;
    if (from || to) frames = (to ? to : frames) - from;
    ui_stub_render_from = from; ui_stub_render_to = to;
    snprintf(stub_extra[stub_n_extra], sizeof stub_extra[0], "%s", dst);
    stub_extra_frames[stub_n_extra] = op == 7 && (uint32_t)amount > frames ? (uint32_t)amount : frames;
    if (op == 8 || op == 9 || op == 17 || op == 19) stub_extra_frames[stub_n_extra] = (uint32_t)(((uint64_t)frames * (uint32_t)amount + 500000u) / 1000000u);   // Stretch / Resample
    if (op == 11) stub_extra_frames[stub_n_extra] = (uint32_t)(amount2 - amount);                    // Crop
    stub_n_extra++;
    snprintf(ui_stub_render_src, sizeof ui_stub_render_src, "%s", src);
    ui_stub_renders++; ui_stub_render_op = op; ui_stub_render_amount = amount; ui_stub_render_amount2 = amount2;
    stub_render_state = 2;
    return true;
}
int audio_render_poll(int *percent) { if (percent) *percent = stub_render_state == 2 ? 100 : 0; return stub_render_state; }
void audio_render_done(void) { stub_render_state = 0; }
void audio_sample_hide(int index) { if (index >= 3 && index < 3 + stub_listed) stub_extra[index - 3][0] = 0; }
// Capture: armed by the app, the test says how much sound came (ui_stub_capture_sound); a stop or the length's end makes the file.
// The synth's pattern (audio_capture_start_seq): the test says when the file is open (ui_stub_cap_listening); the pass asked for
// (audio_seq_record: its skip, -2 = never asked, and stop) and the sequencer's halts (ui_stub_seq_halts) are the test's too.
int ui_stub_cap_seq, ui_stub_cap_tail, ui_stub_cap_listening = 1, ui_stub_seq_rec_skip = -2, ui_stub_seq_rec_stop;
uint32_t ui_stub_seq_halts;
int ui_stub_cap_state, ui_stub_cap_bar, ui_stub_cap_threshold;
uint32_t ui_stub_cap_limit, ui_stub_cap_frames;
char ui_stub_cap_name[AUDIO_NAME_MAX];
static void stub_cap_finish(void) {
    if (!ui_stub_cap_frames || stub_n_extra >= STUB_EXTRA) { ui_stub_cap_state = CAPTURE_ST_EMPTY; return; }
    snprintf(stub_extra[stub_n_extra], sizeof stub_extra[0], "%s", ui_stub_cap_name);
    stub_extra_frames[stub_n_extra++] = ui_stub_cap_frames;
    ui_stub_cap_state = CAPTURE_ST_DONE;
}
bool audio_capture_start(const char *name, int threshold, int at_bar, uint32_t limit_frames) {
    if (ui_stub_cap_state != CAPTURE_ST_IDLE) return false;
    ui_stub_cap_threshold = threshold;
    snprintf(ui_stub_cap_name, sizeof ui_stub_cap_name, "%s", name);
    ui_stub_cap_bar = at_bar; ui_stub_cap_limit = limit_frames; ui_stub_cap_frames = 0;
    ui_stub_cap_state = CAPTURE_ST_ARMED;
    return true;
}
bool audio_capture_start_seq(const char *name, int tail) {
    if (!audio_capture_start(name, 0, 0, 0)) return false;
    ui_stub_cap_seq = 1; ui_stub_cap_tail = tail;
    return true;
}
int ui_stub_cap_loop;                       // a pass of the backtrack's loop: its ticks (the test ends it with audio_capture_stop)
bool audio_capture_start_loop(const char *name, int ticks) {
    if (!audio_capture_start(name, 0, 0, 0)) return false;
    ui_stub_cap_loop = ticks;
    return true;
}
bool audio_capture_listening(void) { return ui_stub_cap_state == CAPTURE_ST_ARMED && ui_stub_cap_listening; }
bool audio_seq_record(int skip, bool stop) { ui_stub_seq_rec_skip = skip; ui_stub_seq_rec_stop = stop; return true; }
uint32_t audio_seq_halts(void) { return ui_stub_seq_halts; }
void ui_stub_capture_sound(uint32_t frames) {
    if (ui_stub_cap_state != CAPTURE_ST_ARMED && ui_stub_cap_state != CAPTURE_ST_RECORDING) return;
    ui_stub_cap_state = CAPTURE_ST_RECORDING;
    ui_stub_cap_frames += frames;
    if (ui_stub_cap_limit && ui_stub_cap_frames >= ui_stub_cap_limit) { ui_stub_cap_frames = ui_stub_cap_limit; stub_cap_finish(); }
}
void audio_capture_stop(void) { if (ui_stub_cap_state == CAPTURE_ST_ARMED || ui_stub_cap_state == CAPTURE_ST_RECORDING) stub_cap_finish(); }
int  audio_capture_poll(uint32_t *frames, uint32_t *dropped) { if (frames) *frames = ui_stub_cap_frames; if (dropped) *dropped = 0; return ui_stub_cap_state; }
void audio_capture_done(void) { ui_stub_cap_state = CAPTURE_ST_IDLE; ui_stub_cap_seq = 0; }
int  audio_rate(void) { return 48000; }
int  audio_input_peak(void) { return 0; }
void ui_stub_library_reset(void) { stub_n_extra = stub_listed = 0; stub_render_state = 0; ui_stub_cap_state = CAPTURE_ST_IDLE; ui_stub_cap_seq = 0; ui_stub_cap_listening = 1; ui_stub_seq_rec_skip = -2; ui_stub_seq_halts = 0; stub_asked[0] = 0; ui_stub_request_steps = 0; }
// The import folder: the test says what is in it (ui_stub_import_found, _hash), how a run goes (ui_stub_import) and when it ends (state).
int ui_stub_import_found, ui_stub_import_state, ui_stub_import_looks, ui_stub_import_starts, ui_stub_import_stops, ui_stub_import_cancels;
uint32_t ui_stub_import_hash;
audio_import_t ui_stub_import;
bool audio_import_look(void) { if (ui_stub_import_state != IMPORT_IDLE) return false; ui_stub_import_looks++; ui_stub_import_state = IMPORT_DONE; return true; }
bool audio_import_start(void) {
    if (ui_stub_import_state != IMPORT_IDLE) return false;
    ui_stub_import_starts++;
    memset(&ui_stub_import, 0, sizeof ui_stub_import);
    ui_stub_import_state = IMPORT_RUNNING;
    return true;
}
void audio_import_stop(void) { ui_stub_import_stops++; }
void audio_import_cancel(void) { ui_stub_import_cancels++; ui_stub_import_state = IMPORT_IDLE; }
int  audio_import_poll(audio_import_t *out) {
    if (out) { *out = ui_stub_import; out->found = ui_stub_import_found; out->hash = ui_stub_import_hash; }
    return ui_stub_import_state;
}
void audio_import_done(void) { if (ui_stub_import_state == IMPORT_DONE) ui_stub_import_state = IMPORT_IDLE; }
int ui_stub_sd = -1;                                                   // the card's state the tests set (-1: a card that is fine)
sd_state_t audio_sd_state(void) { return ui_stub_sd >= 0 ? (sd_state_t)ui_stub_sd : getenv("UI_DUMP_SD_SLOW") ? SD_SLOW : SD_OK; }
uint32_t audio_sd_read_us(void) { return 81000; }
uint32_t ui_stub_sd_gen;                                             // the tests: raised = the card was put in again
uint32_t audio_sd_generation(void) { static int calls; return ui_stub_sd_gen ? ui_stub_sd_gen : getenv("UI_DUMP_SD_SLOW") && calls++ > 0 ? 1 : 0; }   // slow card: the first call (app_init) sees 0, the card "arrives" afterwards
bool audio_sample_prepare(int i) { (void)i; return true; }
// The machine clock: what the app last asked for (the UI tests read it); audio_transport reports bar 1 beat 1 while it "runs".
int ui_stub_clock_bpm, ui_stub_clock_run, ui_stub_metronome;
void audio_set_clock(int b, int r) { ui_stub_clock_bpm = b; ui_stub_clock_run = r; }
// The step sequencer: the pattern the app handed over last (the UI tests read it), the step it "plays" (the tests set it).
seq_t ui_stub_seq;
int ui_stub_seq_sets, ui_stub_seq_pos = -1;
void audio_seq_set(const seq_t *q) { ui_stub_seq = *q; ui_stub_seq_sets++; }
seq_t ui_stub_sseq;                                    // the sample sequencer as the engine was last given it
int ui_stub_sseq_sets, ui_stub_sseq_pos = -1;
void audio_sseq_set(const seq_t *q) { ui_stub_sseq = *q; ui_stub_sseq_sets++; }
int  audio_sseq_pos(void) { return ui_stub_sseq.running && ui_stub_clock_run ? ui_stub_sseq_pos : -1; }
uint32_t audio_sseq_nodes(void) { return 0; }
int ui_stub_sseq_frac;
uint32_t ui_stub_sseq_count;
bool audio_sseq_where(int *step, int *frac, uint32_t *count) {
    if (audio_sseq_pos() < 0) return false;
    *step = ui_stub_sseq_pos; *frac = ui_stub_sseq_frac; *count = ui_stub_sseq_count;
    return true;
}
int  audio_seq_pos(void) { return ui_stub_seq.running && ui_stub_clock_run ? ui_stub_seq_pos : -1; }
uint32_t ui_stub_seq_nodes;                  // the Tree's nodes that "play"
uint32_t audio_seq_nodes(void) { return ui_stub_seq_nodes; }
// The queued pattern: its id as the app handed it over (-1: none), how often; ui_stub_seq_take() = the "engine" goes on to it.
int ui_stub_seq_queued = -1, ui_stub_seq_queues, ui_stub_seq_taken = -1;
seq_pattern_t ui_stub_seq_next;
bool audio_seq_queue(const seq_pattern_t *p, int id) { ui_stub_seq_queues++; ui_stub_seq_queued = p ? id : -1; if (p) ui_stub_seq_next = *p; return true; }
void ui_stub_seq_take(void) { ui_stub_seq_taken = ui_stub_seq_queued; ui_stub_seq_queued = -1; }
int  audio_seq_taken(void) { const int t = ui_stub_seq_taken; ui_stub_seq_taken = -1; return t; }
// The Pads section's sequencer: the same stand-ins (ui_stub_pseq, _run, _pos, _frac, _count, _queued, ui_stub_pseq_take()).
pseq_pattern_t ui_stub_pseq, ui_stub_pseq_next;
int ui_stub_pseq_run, ui_stub_pseq_pos = -1, ui_stub_pseq_frac, ui_stub_pseq_queued = -1, ui_stub_pseq_taken = -1;
uint32_t ui_stub_pseq_count;
uint64_t ui_stub_pseq_mutes, ui_stub_pseq_next_mutes, ui_stub_pads_flip;
void audio_pseq_set(const pseq_pattern_t *p, uint64_t mutes, bool run) { ui_stub_pseq = *p; ui_stub_pseq_mutes = mutes; ui_stub_pseq_run = run; }
void audio_pads_flip(uint64_t flips) { ui_stub_pads_flip = flips; }
int ui_stub_track_index = -1, ui_stub_track_ticks, ui_stub_track_level;
int ui_stub_track_from = -1, ui_stub_track_from_level, ui_stub_track_from_start;
uint32_t ui_stub_track_start, ui_stub_track_end;
void audio_track_from(int index, int level, int at_start, uint32_t start, uint32_t end) { (void)start; (void)end; ui_stub_track_from = index; ui_stub_track_from_level = level; ui_stub_track_from_start = at_start; }
void audio_track(int index, int ticks, int level, uint32_t start, uint32_t end) { ui_stub_track_start = start; ui_stub_track_end = end; ui_stub_track_index = index; ui_stub_track_ticks = ticks; ui_stub_track_level = level; }
int  audio_pseq_pos(void) { return ui_stub_pseq_run && ui_stub_clock_run ? ui_stub_pseq_pos : -1; }
bool audio_pseq_where(int *step, int *frac, uint32_t *count) {
    if (audio_pseq_pos() < 0) return false;
    *step = ui_stub_pseq_pos; *frac = ui_stub_pseq_frac; *count = ui_stub_pseq_count;
    return true;
}
bool audio_pseq_queue(const pseq_pattern_t *p, uint64_t mutes, int id) {
    ui_stub_pseq_queued = id;
    ui_stub_pseq_next_mutes = mutes;
    if (p) ui_stub_pseq_next = *p; else memset(&ui_stub_pseq_next, 0, sizeof ui_stub_pseq_next);
    return true;
}
void ui_stub_pseq_take(void) { ui_stub_pseq_taken = ui_stub_pseq_queued; ui_stub_pseq_queued = -1; }
int  audio_pseq_taken(void) { const int t = ui_stub_pseq_taken; ui_stub_pseq_taken = -1; return t; }
void *mem_bulk_alloc(size_t bytes) { return calloc(1, bytes); }
int ui_stub_seq_frac;                        // ... how far into that step (0..255), and the steps played before it
uint32_t ui_stub_seq_count;
bool audio_seq_where(int *step, int *frac, uint32_t *count) {
    if (audio_seq_pos() < 0) return false;
    *step = ui_stub_seq_pos; *frac = ui_stub_seq_frac; *count = ui_stub_seq_count;
    return true;
}
void audio_set_metronome(bool on) { ui_stub_metronome = on; }
bool audio_transport(int *bar, int *beat, int *frac) { *bar = 1; *beat = 1; *frac = 0; return ui_stub_clock_run != 0; }
int ui_stub_note = -1, ui_stub_note_ons, ui_stub_note_off_last = -1;
void audio_note_on(int n) { ui_stub_note = n; ui_stub_note_ons++; }
void audio_note_off(int n) { ui_stub_note_off_last = n; }
// The Pads section: what the app asked for, for the UI tests (pushes / releases / stops counted; a pushed pad "plays" until released or
// stopped, so the grid and the LEDs have something to show).
int ui_stub_pads_builds, ui_stub_pad_sets, ui_stub_pad_pushes, ui_stub_pad_releases, ui_stub_pads_stops, ui_stub_last_pad = -1;
static uint64_t stub_playing;
void audio_pads_build(const pads_t *p, const rack_t *r) { (void)p; (void)r; ui_stub_pads_builds++; stub_playing = 0; }
void audio_pad_set(int pad, const pad_t *p) { (void)pad; (void)p; ui_stub_pad_sets++; }
int ui_stub_pads_fx, ui_stub_punch;
// MIDI: what a test puts in the queue comes to the app; what the app sends is kept.
static midi_msg_t stub_midi_in[64];
static int stub_midi_n, stub_midi_at;
void ui_stub_midi_in(int status, int d1, int d2) {
    if (stub_midi_n < 64) stub_midi_in[stub_midi_n++] = (midi_msg_t){(uint8_t)(status >= 0xF0 ? status : status & 0xF0), (uint8_t)(status & 0x0F), (uint8_t)d1, (uint8_t)d2};
}
uint8_t ui_stub_midi_out[64][3];
int ui_stub_midi_outs, ui_stub_midi_ext, ui_stub_midi_mbpm, ui_stub_bend, ui_stub_vel, ui_stub_hit_pad = -1, ui_stub_hit_level, ui_stub_hits, ui_stub_quiet = -1;
void audio_midi_send(int status, int d1, int d2) {
    uint8_t *m = ui_stub_midi_out[ui_stub_midi_outs++ % 64];
    m[0] = (uint8_t)status; m[1] = (uint8_t)d1; m[2] = (uint8_t)d2;
}
bool audio_midi_take(midi_msg_t *m) {
    if (stub_midi_at >= stub_midi_n) { stub_midi_at = stub_midi_n = 0; return false; }
    *m = stub_midi_in[stub_midi_at++];
    return true;
}
void audio_midi_clock_ext(bool on) { ui_stub_midi_ext = on; }
int  audio_midi_mbpm(void) { return ui_stub_midi_ext ? ui_stub_midi_mbpm : 0; }
void audio_note_on_vel(int note, int velocity) { audio_note_on(note); ui_stub_vel = velocity; }
void audio_bend(int pitch) { ui_stub_bend = pitch; }
void audio_pad_hit(int pad, int level, bool on) { if (on) { ui_stub_hit_pad = pad; ui_stub_hit_level = level; ui_stub_hits++; } }
void audio_midi_quiet(int pad) { ui_stub_quiet = pad; }
void audio_pads_punch(uint16_t off) { ui_stub_punch = off; }
void audio_pads_fx(const pads_t *p, const rack_t *r) { (void)p; (void)r; ui_stub_pads_fx++; }
void audio_pad_push(int pad) { ui_stub_pad_pushes++; ui_stub_last_pad = pad; if (pad >= 0 && pad < 64) stub_playing |= 1ull << pad; }
void audio_pad_release(int pad) { ui_stub_pad_releases++; if (pad >= 0 && pad < 64) stub_playing &= ~(1ull << pad); }
int ui_stub_pad_notes, ui_stub_note_offs, ui_stub_last_semis;
void audio_pad_note(int pad, int semitones, bool on) {
    ui_stub_last_pad = pad; ui_stub_last_semis = semitones;
    if (on) ui_stub_pad_notes++; else ui_stub_note_offs++;
}
void audio_pads_stop(void) { ui_stub_pads_stops++; stub_playing = 0; }
int ui_stub_preview = -1, ui_stub_previews = 0;   // the last audio_preview, how many
void audio_preview(int i) { ui_stub_preview = i; ui_stub_previews++; }
uint64_t audio_pads_playing(void) { return stub_playing; }
uint32_t stub_looper = 0;
uint32_t audio_looper_state(void) { return stub_looper; }
int32_t audio_pad_position(int pad) { (void)pad; return -1; }
// zero crossings of the demo files: every 1000 frames
int64_t audio_sample_zero(int index, uint32_t frame, int dir) {
    if (index < 0 || index > 2) return -1;
    if (dir > 0) return (frame / 1000 + 1) * 1000;
    if (dir < 0) return frame % 1000 ? frame / 1000 * 1000 : (int64_t)frame - 1000;
    return (frame + 500) / 1000 * 1000;
}
// the transient scan of a demo file: 4 attacks, two strong (60 % of the way at sensitivity 50) and two faint
int audio_sample_onsets(int index, uint32_t *frames, uint16_t *strength, int max) {
    static const uint32_t f[4] = {12000, 30000, 48000, 72000};
    static const uint16_t s[4] = {2500, 400, 2000, 600};
    if (index < 0 || index > 2) return 0;
    int n = 0;
    for (; n < 4 && n < max; n++) { frames[n] = f[n]; strength[n] = s[n]; }
    return n;
}
uint32_t audio_millis(void) { static uint32_t t; return t += 10; }
void audio_update(void) {}
int ui_stub_key_cols = KEY_COLS;                                      // the board's key columns the tests set (4: the panel)
bool controls_key_present(int row, int col) { return col < ui_stub_key_cols && (row > 0 || col < 4); }   // the first prototype: 4 function keys, 4 x 8 note keys
// UI_DUMP_BOARD=hwv1 in the environment: the controls of the prototype (no R1..R3, no B1..B3 / Play, no encoder pushes)
bool controls_present(control_id_t c) {
    const char *b = getenv("UI_DUMP_BOARD");
    if (!b || !*b) return true;
    return !((c >= CTL_KNOB_R1 && c <= CTL_KNOB_R3) || (c >= CTL_BTN_1 && c <= CTL_BTN_3) || c == CTL_PLAY || c == CTL_ENC_A_SW || c == CTL_ENC_B_SW);
}
bool input_boot_reset(void) { return false; }
int ui_stub_battery = -1;                                             // the battery's charge the tests set (-1: none, as the simulator)
int power_battery_percent(void) { return ui_stub_battery; }
bool ui_stub_audio_asleep;          // power_audio_sleep: the last call's argument ...
int ui_stub_sleep_calls;             // ... and how many calls there were (tests/ui/test_sleep.c)
void power_audio_sleep(bool sleep) { ui_stub_audio_asleep = sleep; ui_stub_sleep_calls++; }
int power_battery_mv(void) { return ui_stub_battery < 0 ? 0 : 6000 + 24 * ui_stub_battery; }
// No card by default (the dump starts from the built-in layout). ui_stub_ramcard(true): a card in RAM that keeps what is written (the UI
// tests save and load ui.cfg / keys.cfg with it); false empties it and takes it out.
#define RAMCARD_FILES 96
static struct { char name[64]; char data[STORAGE_FILE_MAX]; int len; } ramcard[RAMCARD_FILES];
static bool ramcard_on;
void ui_stub_ramcard(bool on) { ramcard_on = on; if (!on) memset(ramcard, 0, sizeof ramcard); }
// What the RAM card holds right below `dir` ("" = its root): folders, and files with their whole names. versions: the library's
// version files alone ("x~1.smp", listed as "x~1"). -1: no card, or nothing there.
static int stub_below(const char *dir, bool folders_only, const char *versions) {
    char pre[96];
    if (!ramcard_on) return -1;
    const int pl = snprintf(pre, sizeof pre, dir[0] ? "%s/" : "%s", dir);
    for (int i = 0; i < RAMCARD_FILES && stub_dir_n < (int)(sizeof stub_dir / sizeof stub_dir[0]); i++) {
        const char *rest = ramcard[i].name + pl, *slash;
        char e[AUDIO_NAME_MAX];
        if (!ramcard[i].name[0] || strncmp(ramcard[i].name, pre, (size_t)pl)) continue;
        slash = strchr(rest, '/');
        if (!slash && folders_only) continue;
        snprintf(e, sizeof e, "%.*s", slash ? (int)(slash - rest) : (int)strlen(rest), rest);
        if (!slash && versions) {
            char *dot = strrchr(e, '.');
            if (!dot || strcmp(dot, ".smp") || !strchr(e, '~')) continue;
            *dot = 0;
        }
        bool seen = false;
        for (int k = 0; k < stub_dir_n; k++) seen |= !strcmp(stub_dir[k].name, e);
        if (!seen) stub_dir_add(e, slash != NULL);
    }
    return stub_dir_n || (versions && ramcard_on) ? stub_dir_n : -1;
}
// A folder of the presets (audio_dir_open with a ':'): the sub-folders and *.preset files the RAM card holds below presets/<dir>,
// folders first, in the order they were written.
static int stub_presets_open(const char *dir) {
    char pre[96];
    if (!ramcard_on) return -1;
    const int pl = snprintf(pre, sizeof pre, dir[0] ? "presets/%s/" : "presets/%s", dir);
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < RAMCARD_FILES && stub_dir_n < (int)(sizeof stub_dir / sizeof stub_dir[0]); i++) {
            const char *rest = ramcard[i].name + pl, *slash;
            char e[AUDIO_NAME_MAX];
            if (!ramcard[i].name[0] || strncmp(ramcard[i].name, pre, (size_t)pl)) continue;
            slash = strchr(rest, '/');
            const size_t len = strlen(rest);
            if (pass == 0 && slash) {
                bool seen = false;
                snprintf(e, sizeof e, "%.*s", (int)(slash - rest), rest);
                for (int k = 0; k < stub_dir_n; k++) seen |= stub_dir[k].dir && !strcmp(stub_dir[k].name, e);
                if (!seen) stub_dir_add(e, 1);
            } else if (pass == 1 && !slash && len > 7 && !strcmp(rest + len - 7, ".preset")) {
                snprintf(e, sizeof e, "%.*s", (int)(len - 7), rest);
                stub_dir_add(e, 0);
            }
        }
    if (dir[0] && !stub_dir_n) return -1;                                 // (no such folder)
    return stub_dir_n;
}
int storage_read(const char *name, char *buf, int cap) {
    if (!ramcard_on || cap <= 0) return -1;
    for (int i = 0; i < RAMCARD_FILES; i++)
        if (ramcard[i].name[0] && !strcmp(ramcard[i].name, name)) {
            const int n = ramcard[i].len < cap - 1 ? ramcard[i].len : cap - 1;
            memcpy(buf, ramcard[i].data, (size_t)n);
            buf[n] = 0;
            return n;
        }
    return -1;
}
bool storage_remove(const char *name) {
    ui_stub_removed++;
    snprintf(ui_stub_removed_last, sizeof ui_stub_removed_last, "%s", name);
    for (int i = 0; i < RAMCARD_FILES; i++) if (ramcard[i].name[0] && !strcmp(ramcard[i].name, name)) { memset(&ramcard[i], 0, sizeof ramcard[i]); return true; }
    return ramcard_on;
}
bool storage_write(const char *name, const char *data, int len) {
    if (!ramcard_on || len < 0 || len >= STORAGE_FILE_MAX) return false;
    int at = -1;
    for (int i = 0; i < RAMCARD_FILES && at < 0; i++) if (!strcmp(ramcard[i].name, name)) at = i;
    for (int i = 0; i < RAMCARD_FILES && at < 0; i++) if (!ramcard[i].name[0]) at = i;
    if (at < 0) return false;
    snprintf(ramcard[at].name, sizeof ramcard[at].name, "%s", name);
    memcpy(ramcard[at].data, data, (size_t)len);
    ramcard[at].len = len;
    return true;
}
// UI_DUMP_CARD=new|slow|part in the environment: one card event at the start (a card without folders, a slow one, one missing presets/)
storage_event_t ui_stub_card_event;                 // the next event, set by the tests (kind STORAGE_EV_NONE: none)
bool storage_poll_event(storage_event_t *e) {
    if (ui_stub_card_event.kind != STORAGE_EV_NONE) { *e = ui_stub_card_event; ui_stub_card_event.kind = STORAGE_EV_NONE; return true; }
    static bool sent;
    const char *c = getenv("UI_DUMP_CARD");
    if (sent || !c) return false;
    sent = true;
    memset(e, 0, sizeof *e);
    e->kind = STORAGE_EV_INSERTED;
    e->read_limit_us = 15000;
    e->read_us = !strcmp(c, "slow") ? 81000 : 900;
    e->slow = !strcmp(c, "slow");
    e->missing = !strcmp(c, "part") ? 1u << 4 : !strcmp(c, "new") ? 0x1f : 0;
    return true;
}
int ui_stub_made_folders;                           // storage_make_folders calls
void storage_make_folders(void) { ui_stub_made_folders++; printf("(storage_make_folders)\n"); }
int ui_stub_card_reader;                            // storage_card_reader calls (the tests' platform has none)
bool storage_card_reader(void) { ui_stub_card_reader++; return false; }
void storage_set_folders(const char *const *folders, int count) { (void)folders; (void)count; }
void storage_set_moves(const storage_move_t *moves, int count) { (void)moves; (void)count; }
// A display of the size the program is built for (DISPLAY_WIDTH x DISPLAY_HEIGHT, hal_display.h), with the buffer layout of the boards'.
static const u8x8_display_info_t ui_stub_display_info = {
    0, 1, 0, 0, 0, 0, 0, 0, 4000000UL, 1, 0, 0, 0, DISPLAY_WIDTH / 8, DISPLAY_HEIGHT / 8, 0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT
};
static uint8_t ui_stub_display_cb(u8x8_t *u8x8, uint8_t msg, uint8_t arg, void *ptr) {
    (void)arg; (void)ptr;
    if (msg == U8X8_MSG_DISPLAY_SETUP_MEMORY) u8x8_d_helper_display_setup_memory(u8x8, &ui_stub_display_info);
    return 1;
}
void ui_stub_display_setup(u8g2_t *g) {
    static uint8_t buf[DISPLAY_WIDTH * (DISPLAY_HEIGHT / 8)];
    u8g2_SetupDisplay(g, ui_stub_display_cb, u8x8_cad_empty, u8x8_byte_empty, u8x8_dummy_cb);
    u8g2_SetupBuffer(g, buf, DISPLAY_HEIGHT / 8, u8g2_ll_hvline_vertical_top_lsb, &u8g2_cb_r0);
}

int ui_stub_frames;                                                     // frames sent to the display (the UI tests read it)
void display_send(u8g2_t *g) { (void)g; ui_stub_frames++; }
void display_send_rgb565(const uint16_t *frame) { (void)frame; ui_stub_frames++; }   // (the colour canvas of the library, ui/canvas.c: core/ui_theme.h)
void display_send_indexed(const uint8_t *frame, const uint16_t *palette) { (void)frame; (void)palette; ui_stub_frames++; }
uint8_t *display_swap_indexed(uint8_t *frame, const uint16_t *palette) { (void)palette; ui_stub_frames++; return frame; }
int ui_stub_boot_ends;                       // the application said its start is over (hal_display.h)
void display_boot_end(void) { ui_stub_boot_ends++; }
int ui_stub_boot_progress = -1, ui_stub_boot_progress_back;   // the last progress reported, and how often it went back
void display_boot_progress(int percent) { if (percent < ui_stub_boot_progress) ui_stub_boot_progress_back++; ui_stub_boot_progress = percent; }
bool ui_stub_input_pending;
bool input_pending(void) { return ui_stub_input_pending; }
led_color_t ui_stub_led[CTL_COUNT];                                  // the last colour each role's LED was given (the UI tests read it)
void controls_led(control_id_t ctl, led_color_t color) { if (ctl > CTL_NONE && ctl < CTL_COUNT) ui_stub_led[ctl] = color; }
int ui_stub_led_pct = -1;                                            // the brightness last set
void leds_set_brightness(uint8_t percent) { ui_stub_led_pct = percent; }
void leds_show(void) {}
