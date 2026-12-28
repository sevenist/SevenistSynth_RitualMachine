#ifdef PLATFORM_SIM
// The Ritual Machine's engine on the desktop: its memory, the function the desktop's audio output calls for sound (hal/hal_audio_out.h:
// SDL's audio thread; blocks of ENGINE_BLOCK frames inside), and core/audio.h forwarded to the bridge. Everything else in the
// application runs on the main thread and talks to the engine through its command queue (see engine_synth.h).
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include "core/audio.h"
#include "hal/hal_audio_in.h"
#include "hal/hal_audio_out.h"
#include "platform/engine/engine_synth.h"

#include "boards/desktop/sim_card.h"
#include "boards/desktop/audio_out_web.h"
int sim_samples_init(void);        // sample_sim.cpp
void sim_samples_shutdown(void);
void sim_samples_step(void);
int sim_samples_prepare(int index);

#define FAST_BYTES (6u << 20)
#define BULK_BYTES (6u << 20)

static bool dev;                    // the output runs
static void *fast_mem, *bulk_mem;

static void render(int16_t *out, int frames) { engine_synth_render(out, frames); }

void audio_init(void) {
    fast_mem = malloc(FAST_BYTES);
    bulk_mem = malloc(BULK_BYTES);
    if (!fast_mem || !bulk_mem || engine_synth_init(fast_mem, FAST_BYTES, bulk_mem, BULK_BYTES) != 0) {
        fprintf(stderr, "audio: out of memory for the synth engine\n");
        return;
    }
    engine_synth_set_input(audio_in_read);                   // the Input type's source: the PC's microphone, opened while that type plays
    sim_samples_init();                                      // the samples/ folder: library, import of .wav / .mp3, loader thread
#ifdef __EMSCRIPTEN__                                        // one thread: the loader's work goes between the renders, a wait renders
    audio_out_web_on_pump(sim_samples_step);
    engine_synth_set_wait(audio_out_web_block);
#endif
    dev = audio_out_start(render, engine_synth_sample_rate());
}

void audio_shutdown(void) {
    audio_out_stop();                                        // stops the callback before the engine goes away
    dev = false;
    sim_samples_shutdown();
    engine_synth_shutdown();
    free(fast_mem); free(bulk_mem);
    fast_mem = bulk_mem = NULL;
}

// The Input type (ADR-053) opens the microphone; any other sound, and the Pads section, close it.
static void input_follow(const rack_t *r, const synth_params_t *p) {
    const bool on = synth_type_is_input(r->cfg.type);
    if (!audio_in_set(on, p->in.jack, in_gain_db(&p->in)) && on) {
        static bool told = false;
        if (!told) { fprintf(stderr, "audio: no microphone for the Input type\n"); told = true; }
    }
}

void audio_set_params(const rack_t *r, const synth_params_t *p) { input_follow(r, p); engine_synth_set_params(r, p); }
void audio_set_master(const rack_t *r)                           { engine_synth_set_master(r); }
void audio_build(const rack_t *r, const synth_params_t *p)      { input_follow(r, p); engine_synth_build(r, p); }
int audio_input_peak(void)                                       { return engine_synth_input_peak(); }
void audio_build_patch(const rack_t *r, const synth_params_t *p) { input_follow(r, p); engine_synth_build_patch(r, p); }
int audio_sample_count(void)                                     { return engine_synth_sample_count(); }
bool audio_sample_info(int i, audio_sample_info_t *out)         { return engine_synth_sample_info(i, out); }
int audio_osc_preview(int m, float t, float mo, float h, int period, int16_t *out, int n) { return engine_synth_osc_preview(m, t, mo, h, period, out, n); }
int audio_engine_preview(int e, float t, float mo, int period, int16_t *out, int n, int *per) { return engine_synth_engine_preview(e, t, mo, period, out, n, per); }
uint32_t audio_osc_scope(int rack_id, int16_t *out, int n) { return engine_synth_scope(rack_id, out, n); }
int sim_samples_find(const char *name);
int sim_samples_use(const char *name);
int sim_samples_dir_open(const char *dir);
int sim_samples_dir_read(int first, audio_dir_entry_t *out, int max);
int audio_sample_find(const char *name)                         { return sim_samples_find(name); }
int audio_sample_use(const char *name)                          { return sim_samples_use(name); }
int audio_sample_request(const char *name)                      { return sim_samples_use(name); }   // (the desktop's disk answers at once)
int audio_dir_open(const char *dir)                             { return sim_card_present() ? sim_samples_dir_open(dir) : -1; }
int audio_dir_read(int first, audio_dir_entry_t *out, int max)  { return sim_samples_dir_read(first, out, max); }
void sim_samples_dir_close(void);
void audio_dir_close(void)                                      { sim_samples_dir_close(); }
sd_state_t audio_sd_state(void)                                 { return sim_card_present() ? SD_OK : SD_NONE; }   // the sdcard/ folder (F12: out / in)
uint32_t audio_sd_read_us(void)                                 { return 0; }
uint32_t audio_sd_generation(void)                              { return sim_card_generation(); }
bool audio_sample_prepare(int i)                                { return sim_samples_prepare(i) != 0; }
void audio_seq_set(const seq_t *seq)                            { engine_synth_seq_set(seq); }
void audio_sseq_set(const seq_t *seq)                           { engine_synth_sseq_set(seq); }
int  audio_sseq_pos(void)                                       { return engine_synth_sseq_pos(); }
uint32_t audio_sseq_nodes(void)                                 { return engine_synth_sseq_nodes(); }
bool audio_sseq_where(int *step, int *frac, uint32_t *count)    { return engine_synth_sseq_where(step, frac, count) != 0; }
int  audio_seq_pos(void)                                        { return engine_synth_seq_pos(); }
uint32_t audio_seq_nodes(void)                                  { return engine_synth_seq_nodes(); }
bool audio_seq_where(int *step, int *frac, uint32_t *count)     { return engine_synth_seq_where(step, frac, count) != 0; }
bool audio_seq_queue(const seq_pattern_t *p, int id)            { return engine_synth_seq_queue(p, id) != 0; }
int  audio_seq_taken(void)                                      { return engine_synth_seq_taken(); }
bool audio_seq_record(int skip, bool stop)                      { return engine_synth_seq_record(skip, stop) != 0; }
uint32_t audio_seq_halts(void)                                  { return engine_synth_seq_halts(); }
void audio_pseq_set(const pseq_pattern_t *p, uint64_t mutes, bool run)          { engine_synth_pseq_set(p, mutes, run); }
int  audio_pseq_pos(void)                                       { return engine_synth_pseq_pos(); }
bool audio_pseq_where(int *step, int *frac, uint32_t *count)    { return engine_synth_pseq_where(step, frac, count) != 0; }
bool audio_pseq_queue(const pseq_pattern_t *p, uint64_t mutes, int id)          { return engine_synth_pseq_queue(p, mutes, id) != 0; }
int  audio_pseq_taken(void)                                     { return engine_synth_pseq_taken(); }
void audio_track_from(int i, int level, int at_start, uint32_t start, uint32_t end) { engine_synth_track_from(i, level, at_start, start, end); }
void audio_track(int i, int ticks, int level, uint32_t start, uint32_t end) { engine_synth_track(i, ticks, level, start, end); }
void audio_pads_flip(uint64_t flips)                                       { engine_synth_pads_flip(flips); }
void audio_set_clock(int bpm, int running)                      { engine_synth_set_clock(bpm, running); }
void audio_set_metronome(bool on)                                { engine_synth_set_metronome(on); }
bool audio_transport(int *bar, int *beat, int *frac)             { return engine_synth_transport(bar, beat, frac) != 0; }
void audio_note_on(int midi_note)                               { engine_synth_note_on(midi_note); }
void audio_cpu_estimate(const rack_t *r, const synth_params_t *p, audio_cpu_t *out) { engine_synth_cpu_estimate(r, p, out); }
void audio_cpu_live(audio_cpu_t *out) { engine_synth_cpu_live(out); }
void audio_note_off(int midi_note)                              { engine_synth_note_off(midi_note); }
void audio_pads_build(const pads_t *p, const rack_t *r)          { audio_in_set(false, 0, 0); engine_synth_pads_build(p, r); }
void audio_pad_set(int pad, const pad_t *p)                      { engine_synth_pad_set(pad, p); }
void audio_pads_fx(const pads_t *p, const rack_t *r)             { engine_synth_pads_fx(p, r); }
void audio_pads_punch(uint16_t off)                              { engine_synth_pads_punch(off); }
void audio_midi_send(int status, int d1, int d2)  { engine_synth_midi_send(status, d1, d2); }
bool audio_midi_take(midi_msg_t *m)               { return engine_synth_midi_take(m); }
void audio_midi_clock_ext(bool on)                { engine_synth_midi_clock_ext(on); }
int  audio_midi_mbpm(void)                        { return engine_synth_midi_mbpm(); }
void audio_note_on_vel(int note, int velocity)    { engine_synth_note_vel(note, velocity); }
void audio_bend(int pitch)                        { engine_synth_bend(pitch); }
void audio_pad_hit(int pad, int level, bool on)   { engine_synth_pad_hit(pad, level, on); }
void audio_midi_quiet(int pad)                    { engine_synth_midi_quiet(pad); }
bool audio_capture_start(const char *n, int th, int bar, uint32_t lim) { return engine_synth_capture_start(n, th, bar, lim); }
void audio_capture_stop(void)                                    { engine_synth_capture_stop(); }
int  audio_capture_poll(uint32_t *f, uint32_t *d)                { return (int)engine_synth_capture_poll(f, d); }
void audio_capture_done(void)                                    { engine_synth_capture_done(); }
bool audio_capture_start_seq(const char *n, int tail)            { return engine_synth_capture_start_seq(n, tail); }
bool audio_capture_start_loop(const char *n, int ticks)          { return engine_synth_capture_start_loop(n, ticks); }
bool audio_capture_listening(void)                               { return engine_synth_capture_listening() != 0; }
int  audio_rate(void)                                            { return engine_synth_sample_rate(); }
void audio_pad_push(int pad)                                     { engine_synth_pad_push(pad); }
void audio_pad_release(int pad)                                  { engine_synth_pad_release(pad); }
void audio_pad_note(int pad, int semitones, bool on)              { engine_synth_pad_note(pad, semitones, on); }
void audio_pads_stop(void)                                       { engine_synth_pads_stop(); }
void audio_preview(int i)                                        { engine_synth_preview(i); }
uint64_t audio_pads_playing(void)                                { return engine_synth_pads_playing(); }
uint32_t audio_looper_state(void)                                { return engine_synth_looper_state(); }
int32_t audio_pad_position(int pad)                              { return engine_synth_pad_position(pad); }
int audio_sample_onsets(int i, uint32_t *f, uint16_t *s, int max) { return engine_synth_sample_onsets(i, f, s, max); }
int64_t audio_sample_zero(int i, uint32_t frame, int dir)        { return engine_synth_sample_zero(i, frame, dir); }
bool audio_render_start(const char *s, const char *d, int op, int a, int a2) { return engine_synth_render_start(s, d, op, a, a2); }
bool audio_render_part(const char *s, const char *d, int op, int a, int a2, uint32_t from, uint32_t to) { return engine_synth_render_part(s, d, op, a, a2, from, to); }
int audio_render_poll(int *percent)                              { return (int)engine_synth_render_poll(percent); }
void audio_render_done(void)                                     { engine_synth_render_done(); }
bool audio_import_look(void)                                     { return engine_synth_import_look(); }
bool audio_import_start(void)                                    { return engine_synth_import_start(); }
void audio_import_stop(void)                                     { engine_synth_import_stop(); }
void audio_import_cancel(void)                                   { engine_synth_import_cancel(); }
int audio_import_poll(audio_import_t *out)                       { return engine_synth_import_poll(out); }
void audio_import_done(void)                                     { engine_synth_import_done(); }
void sim_samples_hide(int index);
void audio_sample_hide(int index)                                { sim_samples_hide(index); }
uint32_t audio_millis(void)                                     { return dev ? engine_synth_millis() : SDL_GetTicks(); }   // no audio device: the sequencer still runs
void audio_update(void)                                         { engine_synth_housekeeping(); }
#endif // PLATFORM_SIM
