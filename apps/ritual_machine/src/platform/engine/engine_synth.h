#pragma once
// The engine as seen by the HAL (C API). One synth per process; the platform supplies the memory and the audio
// output and calls engine_synth_render() from its audio thread / DMA task. Everything else is called from the
// UI thread. See framework/docs/DESIGN.md (ADR-024) for the threading rules.
#include "control/midi.h"
#include <stddef.h>
#include <stdint.h>
#include "core/pad_seq.h"
#include "core/pads.h"
#include "core/rack.h"
#include "core/seq.h"
#include "core/synth_params.h"
#include "core/audio.h"

#ifdef __cplusplus
extern "C" {
#endif

// fast: internal RAM (modules, plans); bulk: large and slower RAM (delay lines, pre-delay; may be the same block).
// Roughly 400 KB fast + 400 KB bulk are needed for the full rack with all effects at 48 kHz, 8 voices.
int  engine_synth_init(void *fast, size_t fast_bytes, void *bulk, size_t bulk_bytes);   // returns 0 on success
void engine_synth_shutdown(void);
// What a control call does while it waits for the audio thread to take a new graph, up to 200 times (NULL, the default: sleeps 1 ms). A
// platform whose sound is rendered on the thread that waits (the simulator in a web page) renders a block here.
void engine_synth_set_wait(void (*fn)(void));
// The live input the Input type plays (engine/modules/builtin.h set_audio_in): the platform's reader, hal/hal_audio_in.h audio_in_read
// (NULL: silence, the tests' and the Studio's default). Called on the audio thread, inside engine_synth_render.
void engine_synth_set_input(void (*reader)(int16_t *stereo, int frames));
int  engine_synth_input_peak(void);           // the input's highest sample since the last call (core/audio.h audio_input_peak)

const char *engine_synth_build_reason(void);
// The last graph load that failed ("" = none): what ("synth", "pads", "pads fx", "empty"), the engine's error and the heaps then. A failed
// load leaves the previous graph playing: after a section switch, the empty one (the new section is silent). `fails`: how many so far.
const char *engine_synth_load_error(unsigned *fails);
// [CONTROL] call often (the platforms: audio_update): once the audio thread runs the graph of the last build, the old graph's modules are
// freed (a build can only free what the running plan no longer uses: before, they stayed until the next build, so a Synth <-> Pads switch
// kept both graphs in memory).
void engine_synth_housekeeping(void);                                      // why the last set_params had to rebuild ("first" = an explicit build)
int  engine_synth_switching(void);                                         // 1 while a built graph waits for the audio thread to take it
void engine_synth_set_osc_engine(int index, int engine);                          // dev: switch the index-th oscillator engine of the loaded graph (the next rack edit may undo it)
// The scope's tap (engine/core/engine.h set_tap): the index-th oscillator of the loaded graph (OscEngines, Osc, the MI models; the voice
// started last), -1: off. Returns the node id tapped, -1 for none. A rebuild may give the node another id: tap again after one.
int engine_synth_tap_osc(int index);
// [CONTROL] the oscillator page's live picture (core/audio.h audio_osc_scope): the tap on rack module `rack_id` (-1: off), its last n
// samples; returns how many samples it tapped so far.
uint32_t engine_synth_scope(int rack_id, int16_t *out, int n);
void engine_synth_heap_stats(size_t *fast_used, size_t *fast_cap, size_t *fast_high, size_t *bulk_used, size_t *spilled);   // dev: how full the two heaps are
unsigned engine_synth_build_count(void);                                           // how many full graph (re)loads happened (a rebuild is slow: tests and diagnostics watch it)
int engine_synth_voice_notes(uint8_t *note, int max);                            // the notes of the voices whose gate is open: how many (diagnostics, tests)
int engine_synth_active_voices(void);                                              // the voices sounding now (diagnostics, tests: a key with copies holds several)
void engine_synth_build(const rack_t *rack, const synth_params_t *params);        // structure changed: (re)load the voice graph
// A sound loaded whole (a preset, the card's sound at the start): as engine_synth_build, but with the fast heap apart from the bulk one
// the old graph is freed first, so the new one is built in the fast heap (silence while it is built; a rack edit keeps playing).
void engine_synth_build_patch(const rack_t *rack, const synth_params_t *params);
void engine_synth_set_params(const rack_t *rack, const synth_params_t *params);   // a value changed: update live, rebuild only if needed
void engine_synth_set_master(const rack_t *rack);                                  // only rack->cfg's volume / mono changed: MasterOut's values, no graph built
// The synth's step sequencer (core/seq.h; ADR-042): seq_set hands the pattern and its settings to the engine's sequencer, which plays
// them on the machine clock while seq->running (call it often: only the steps and settings that changed are sent, and before set_clock
// when both start together). The motion sequencers follow it. seq_pos: the step that plays, -1 while none does.
void engine_synth_seq_set(const seq_t *seq);
int  engine_synth_seq_pos(void);
void engine_synth_sseq_set(const seq_t *seq);               // the sample sequencer (core/seq.h, samples = 1)
int  engine_synth_sseq_pos(void);
uint32_t engine_synth_sseq_nodes(void);
int  engine_synth_sseq_where(int *step, int *frac, uint32_t *count);
uint32_t engine_synth_seq_nodes(void);
// Several patterns: seq_queue hands over the pattern the sequencer goes on to when the playing one has played all its steps (NULL:
// none after all); 0 when the command queue was full (call again). seq_taken answers `id` once, when the audio thread has gone on to
// it (-1 otherwise): the application then makes that pattern the one it edits and hands to seq_set, which sends it whole again.
int  engine_synth_seq_queue(const seq_pattern_t *p, int id);
int  engine_synth_seq_taken(void);
int  engine_synth_seq_where(int *step, int *frac, uint32_t *count);
// A pass of the pattern to record (engine/core/sequencer.h record_pass): after `skip` whole passes, the next one; with `stop` the
// sequencer stops where it ends and seq_halts (a count) moves: the application then sets seq->running off. skip < 0: none. 0: the
// command queue was full (call again).
int  engine_synth_seq_record(int skip, int stop);
uint32_t engine_synth_seq_halts(void);
// The Pads section's sequencer (core/pad_seq.h), the same five: pseq_set hands over the pattern that plays and whether it runs (it is
// sent whole when it changed), its hits push the pads of the loaded pads player.
void engine_synth_pseq_set(const pseq_pattern_t *p, uint64_t mutes, int run);
int  engine_synth_pseq_pos(void);
int  engine_synth_pseq_where(int *step, int *frac, uint32_t *count);
int  engine_synth_pseq_queue(const pseq_pattern_t *p, uint64_t mutes, int id);
void engine_synth_track(int file, int ticks, int level, uint32_t start, uint32_t end);
void engine_synth_track_from(int file, int level, int at_start, uint32_t start, uint32_t end);   // ... what plays until it takes over (RackTrack from; -1: nothing); before engine_synth_track   // the backtrack (rack_graph.h RackTrack); takes effect at the next set_params / build
void engine_synth_pads_flip(uint64_t flips);   // pads whose mute the hand turned round while the song plays
int  engine_synth_pseq_taken(void);   // 1 while a step plays: it, how far into it (0..255), the steps before it
// The machine clock (ADR-041 decision 24): its tempo, and whether it runs (a start is bar 1 beat 1). The metronome click on / off, and
// where the clock is: returns 1 while it runs; bar from 1, beat 1..4, frac = 0..255 of the beat.
void engine_synth_set_clock(int bpm, int running);
void engine_synth_set_metronome(int on);
int  engine_synth_transport(int *bar, int *beat, int *frac);
void engine_synth_note_on(int midi_note);
void engine_synth_note_off(int midi_note);

// The Pads section (core/pads.h, ADR-041): pads_build replaces the synth's graph with the pads player (the Pads module into the master
// output, at the rack's master volume) and sends every pad; the next engine_synth_build brings the synth back. While the pads play,
// engine_synth_set_params only follows the master volume. pad_set: one pad changed (its sample is loaded when needed).
void engine_synth_pads_build(const pads_t *pads, const rack_t *rack);
void engine_synth_pad_set(int pad, const pad_t *p);
void engine_synth_pads_fx(const pads_t *pads, const rack_t *rack);   // the pads' FX chains changed (pads->fx): values live, a new shape reloads the graph
void engine_synth_pads_punch(uint16_t off);                          // the FX modules switched out (audio_pads_punch)

// MIDI (ADR-070; control/midi.h). The platform owns the port: on the audio thread it gives every received byte to engine_synth_midi_byte
// before it renders, and takes what goes out through the writer (also called on the audio thread, from engine_synth_render).
void engine_synth_midi_port(void (*write)(const uint8_t *bytes, int n));
void engine_synth_midi_byte(uint8_t byte);                          // [audio]
void engine_synth_midi_send(uint8_t status, uint8_t d1, uint8_t d2); // [control] a message out (the keys' notes)
bool engine_synth_midi_take(midi_msg_t *m);                          // [control] received: notes, controllers, bend; Start / Stop on the outside clock
void engine_synth_midi_clock_ext(bool on);                           // [control] the tempo and place come from the received clock
int  engine_synth_midi_mbpm(void);                                   // [control] its tempo in thousandths of a BPM, 0: none
void engine_synth_midi_quiet(int pad);                               // [control] the next start of this pad came in by MIDI: not sent out
void engine_synth_note_vel(int note, int velocity127);
void engine_synth_bend(int pitch);                                   // 1/256 semitone
void engine_synth_pad_hit(int pad, int level, bool on);              // a pad with a level 0..15 (and let go)
void engine_synth_pad_push(int pad);
void engine_synth_pad_release(int pad);
void engine_synth_pads_stop(void);
void engine_synth_pad_note(int pad, int semitones, bool on);
void engine_synth_preview(int index);    // audio_preview
uint64_t engine_synth_pads_playing(void);           // bit i = pad i sounds
uint32_t engine_synth_looper_state(void);           // the Looper (fx2_modules.h looper_state): its LPRS_* state, and its place in the loop in % << 8
int32_t  engine_synth_pad_position(int pad);         // where a pad's sound is in its file (frames), -1 when it does not sound
// The attacks of a library file (the transient chop): asks the loader to scan it (once) and returns how many onsets it copied (frame,
// strength = log10 of the energy rise x 1000), -1 while the scan is not done (call again), 0 for none / a file that is not there.
int engine_synth_sample_onsets(int index, uint32_t *frames, uint16_t *strength, int max);
// The zero crossing nearest to `frame` of a library file (dir 0), or the next one after (+1) / before (-1) it; only where the sample is in
// memory (a resident pad sample, the start of a streamed one): -1 elsewhere.
int64_t engine_synth_sample_zero(int index, uint32_t frame, int dir);

// [AUDIO THREAD] renders `frames` stereo frames of interleaved signed 16-bit samples (any frame count).
void engine_synth_render(int16_t *stereo, int frames);
// The voice limiter (ADR-078): the board says what a render took of its budget (any one unit), the engine keeps the voices it can afford.
// budget 0: the limiter is off. Audio thread, after engine_synth_render. The two others are for the dev report.
void engine_synth_feed_load(uint32_t used, uint32_t budget);
int  engine_synth_voice_limit(void);
// The VOICES tab (audio.h): the estimate (rack_cost.h) and the live load and cap.
void engine_synth_cpu_estimate(const rack_t *rack, const synth_params_t *params, audio_cpu_t *out);
void engine_synth_cpu_live(audio_cpu_t *out);
unsigned engine_synth_limit_sheds(void);

// Sample library (see core/audio.h). The platform attaches a storage device and the catalog (sample_catalog.h).
int  engine_synth_sample_count(void);
bool engine_synth_sample_info(int index, audio_sample_info_t *out);
int  engine_synth_osc_preview(int model, float timbre, float morph, float harm, int period, int16_t *out, int n);   // core/audio.h audio_osc_preview
int  engine_synth_engine_preview(int engine, float timbre, float morph, int period, int16_t *out, int n, int *periods);   // core/audio.h audio_engine_preview
// [I/O THREAD or test loop] runs the sample loader; call it every millisecond or so (the desktop starts a thread for it).
// Returns true while reads are still in flight (call again at once); false when the streams are filled (sleep a tick).
bool engine_synth_io_pump(void);
// The card was replaced: forgets the catalog and which samples are loaded (loaded slots stay in memory until reboot: a playing voice may still read them).
void engine_synth_catalog_reset(void);
// Streaming health since boot: playheads that found a block missing (audible), and stream blocks read from the card.
void engine_synth_sampler_stats(uint32_t *underruns, uint32_t *block_reads);

// Sample processing to the card (the pads' sample tools, ADR-041 decisions 36-38; platform/engine/render_job.cpp): library file `src`
// through operation `op` (engine/offline/process.h ProcOp: 0 Normalize, 1 Gain, 2 Fade in, 3 Fade out, 4 Trim silence, 5 Reverse, 6
// Remove DC, 7 Pad to (amount = frames), 8 Stretch, 9 Resample (ppm of the length), 10 Pitch (cents), 11 Crop (frames amount..amount2),
// 12 Decimate (Hz), 13 Bits, 14 Drive (0.1 dB), 15 Low-pass, 16 High-pass (Hz), 17 Tonal stretch (ppm), 18 Tonal pitch (cents),
// 19 Paulstretch (ppm)) with `amount` into a new file `dst` (names without extension, in the samples folder). One job at a time; the thread that
// owns the card runs it (render_step, a few chunks per call: true while there is more). poll: the state and 0..100; DONE / FAILED stay
// until render_done (the UI then rescans the library). set_card_root: where the card is on this platform ("/sdcard", the desktop folder).
typedef enum { RENDER_IDLE, RENDER_RUNNING, RENDER_DONE, RENDER_FAILED } render_state_t;
void engine_synth_set_card_root(const char *root);
bool engine_synth_render_start(const char *src, const char *dst, int op, int amount, int amount2);
// The same on frames [from, to) of the source alone, as if they were the file (to 0: to its end): its loop points and slices are left out.
bool engine_synth_render_part(const char *src, const char *dst, int op, int amount, int amount2, uint32_t from, uint32_t to);
render_state_t engine_synth_render_poll(int *percent);
void engine_synth_render_done(void);
bool engine_synth_render_step(void);
const char *engine_synth_card_root(void);

// The card's import folder (core/audio.h audio_import_*; platform/engine/import_job.cpp). The thread that owns the card runs it
// (import_step: true while there is more), not while a recording or a processing job is on. abort, on that thread: the card is gone.
bool engine_synth_import_look(void);
bool engine_synth_import_start(void);
void engine_synth_import_stop(void);
void engine_synth_import_cancel(void);
int  engine_synth_import_poll(audio_import_t *out);
void engine_synth_import_done(void);
void engine_synth_import_abort(void);
bool engine_synth_import_step(void);

// Capture / resampling (ADR-041; platform/engine/capture_job.cpp, engine/sampler/capture.h): what the master output receives (before
// the volume, mono) is recorded into a new library file `name` on the card. start arms it: it begins at the next bar line when `at_bar`
// and the clock runs, else at the first block louder than `threshold` (q15, 0 = at once), and ends at stop or after `limit_frames`
// (0 = none). The thread that owns the card writes it (capture_step: true while it has more to do at once). poll: the state, the frames
// recorded and the frames lost because the card was too slow; DONE / FAILED / EMPTY (stopped before any sound: no file) stay until
// capture_done. Not while a processing job runs (they share the card and the spare memory).
typedef enum { CAPTURE_IDLE, CAPTURE_ARMED, CAPTURE_RECORDING, CAPTURE_FINISHING, CAPTURE_DONE, CAPTURE_FAILED, CAPTURE_EMPTY } capture_state_t;
bool engine_synth_capture_start(const char *name, int threshold, int at_bar, uint32_t limit_frames);
// The same for the step sequencer's pass (engine_synth_seq_record): it begins with the pass's first step and lasts its steps, then
// (tail) goes on until the sound has died away (under -60 dB for 0.25 s; 30 s at most). listening: the file is open and the tap
// waits, so the pass may be asked for now (asked before, its start could pass unrecorded).
bool engine_synth_capture_start_seq(const char *name, int tail);
// One pass of the backtrack's loop (`ticks`, 1/96 beats) with the backtrack in it: from the loop's next start to the one after (an overdub).
bool engine_synth_capture_start_loop(const char *name, int ticks);
int  engine_synth_capture_listening(void);
void engine_synth_capture_stop(void);
capture_state_t engine_synth_capture_poll(uint32_t *frames, uint32_t *dropped);
void engine_synth_capture_done(void);
// A block of the engine's big heap for a while (a recording's buffers): NULL when it would leave less than `spare` bytes free in one piece.
void *engine_synth_borrow(size_t bytes, size_t spare);
void engine_synth_give_back(void *block);
bool engine_synth_capture_step(void);

#ifdef ENGINE_PROFILE
// [AUDIO THREAD] per-module CPU cost since the previous call: `cb` gets the module name, its cycles per rendered block (all voices summed) and its
// calls per block; `blocks` is the number of blocks the figures cover. Only exists when built with -DENGINE_PROFILE.
void engine_synth_profile(void (*cb)(const char *name, uint32_t cycles_per_block, uint32_t calls_per_block, void *user), void *user, uint32_t *blocks);
#endif

int      engine_synth_sample_rate(void);
uint32_t engine_synth_millis(void);        // time of the audio clock (advances by one block per block rendered)

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
namespace sc { class EngineHost; }
sc::EngineHost *engine_synth_host();       // the engine's host (the dev perf stream reads its profile and heaps: boards/esp32/perf_stream_esp32.h)
#endif
