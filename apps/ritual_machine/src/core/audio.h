#pragma once
// HAL: audio output + synth engine. Implemented once per platform.

#include "control/midi.h"
#include <stdbool.h>
#include <stdint.h>
#include "core/pad_seq.h"
#include "core/pads.h"
#include "core/rack.h"
#include "core/seq.h"
#include "core/synth_params.h"

#ifdef __cplusplus
extern "C" {
#endif

void audio_init(void);
void audio_shutdown(void);

// (Re)builds the synth structure from the rack (module chain, LFO/ENV routes) and applies params.
// Call at startup and when the user finishes editing the rack.
void audio_build(const rack_t *rack, const synth_params_t *params);
// A sound loaded whole (a preset, the card's sound at the start): the engine builds it in its fast memory, the old one freed first (a
// moment of silence instead of the old sound playing on; engine_synth_build_patch).
void audio_build_patch(const rack_t *rack, const synth_params_t *params);

// Applies the full sound definition (oscillator, envelopes, filter) to the synth.
void audio_set_params(const rack_t *rack, const synth_params_t *params);
// The VOICES tab: what the sound would cost with every voice sounding (builds its graph: not for every frame), and what it takes now.
void audio_cpu_estimate(const rack_t *rack, const synth_params_t *params, audio_cpu_t *out);   // ok, rough, voices, fit, all_pct
void audio_cpu_live(audio_cpu_t *out);                                                         // now_pct, cap
// The backtrack (ADR-067): the song's sample (catalog index, -1 = none), what it lasts in 1/96 beats, its level in % (0:
// muted). The synth plays it on its clock, beside the sound and past the recorder, at the speed that makes it fit (ADR-093). It takes
// effect at the next audio_set_params / audio_build. start, end: the part of the file that is the loop, in frames (end 0: the file's).
void audio_track(int index, int ticks, int level, uint32_t start, uint32_t end);
// ... and what plays on, at its level, until that sample takes over (-1: nothing): with at_start at the loop's next start (an overdub's new
// layer), else as soon as it is loaded. Set before audio_track.
void audio_track_from(int index, int level, int at_start, uint32_t start, uint32_t end);
// Only rack->cfg's master volume changed (the volume knob): the master output's values alone, the rack's graph not built again
// (measured on HWV2, 2026-11-19: a volume step through audio_set_params cost the audio core +5.3k cycles a block, this one +0.7k).
void audio_set_master(const rack_t *rack);

// The synth's step sequencer (core/seq.h) plays in the engine, on the machine clock (apps/ritual_machine/docs/DESIGN.md ADR-042): its timing does not
// depend on the UI. audio_seq_set: the pattern and its settings as they are now (cheap: call it at every step, only what changed is
// sent), BEFORE audio_set_clock, so that a sequencer started with the clock plays its first step on the first beat. It plays while
// `seq->running` and the clock runs; the motion sequencers follow it. audio_seq_pos: the step that plays, -1 while none does.
void audio_seq_set(const seq_t *seq);
// The Pads section's sample sequencer (seq_t with samples = 1; ADR-060 stage 3): the same pattern model, its notes are pads (the first pad
// plus the sample) pushed as one shots. audio_sseq_set at every step like audio_seq_set; it plays while `seq->running` and the clock runs.
void audio_sseq_set(const seq_t *seq);
int  audio_sseq_pos(void);
uint32_t audio_sseq_nodes(void);
bool audio_sseq_where(int *step, int *frac, uint32_t *count);       // as audio_seq_where
int  audio_seq_pos(void);
uint32_t audio_seq_nodes(void);                              // the Tree (core/seq.h): the nodes that play, a bit each
// Several patterns (core/seq.h seq_bank_t): audio_seq_queue hands over the pattern to go on to when the playing one has played all
// its steps (NULL: none after all; false: not taken, call again). audio_seq_taken answers its `id` once, when the engine has gone on
// to it (-1 otherwise): call it BEFORE audio_seq_set, and make that pattern the one handed to audio_seq_set from then on.
bool audio_seq_queue(const seq_pattern_t *p, int id);
int  audio_seq_taken(void);
// The same for recording into it: true while a step plays, with how far into the step it is (0..255) and how many steps played
// before it since the run started (the count starts again when the rate changes).
bool audio_seq_where(int *step, int *frac, uint32_t *count);
// A pass of the pattern to record (the audio capture of the synth's pattern): after `skip` whole passes, the next one; with `stop`
// the sequencer stops where it ends and audio_seq_halts (a count) moves: then set seq->running off. skip < 0: none. false: call again.
bool audio_seq_record(int skip, bool stop);
uint32_t audio_seq_halts(void);
// The machine clock (ADR-041 decision 24) runs at `bpm` while `running`: a start is bar 1, beat 1. The metronome click,
// and where the clock is (true while it runs; bar from 1, beat 1..4, frac 0..255 of the beat).
void audio_set_clock(int bpm, int running);
void audio_set_metronome(bool on);
bool audio_transport(int *bar, int *beat, int *frac);

// The Pads section's sequencer (core/pad_seq.h; ADR-042 stage 3), the same way: audio_pseq_set hands over the pattern that plays as
// it is now (only what changed is sent; BEFORE audio_set_clock) and whether it runs (with the clock); a hit pushes its pad whatever
// the pad's own grid setting says, at the hit's level, and lets a Gate / Toggle pad go after the hit's length. pos / where / queue /
// taken: as the synth sequencer's.
void audio_pseq_set(const pseq_pattern_t *p, uint64_t mutes, bool run);
int  audio_pseq_pos(void);
bool audio_pseq_where(int *step, int *frac, uint32_t *count);
bool audio_pseq_queue(const pseq_pattern_t *p, uint64_t mutes, int id);   // p NULL: id PSEQ_END an empty one, -1 none
int  audio_pseq_taken(void);

// Polyphonic notes: every audio_note_on() must be followed by an audio_note_off().
void audio_note_on(int midi_note);
void audio_note_off(int midi_note);

// The Pads section (core/pads.h, ADR-041): audio_pads_build loads the pads player in place of the synth (audio_build brings the synth
// back); while it plays, audio_set_params only follows the master volume. audio_pad_set: one pad's settings changed. Push / release are the
// pad keys (gate pads stop on the release, the engine decides one-shot / gate / toggle); stop = every pad fades out.
void     audio_pads_build(const pads_t *pads, const rack_t *rack);
void     audio_pad_set(int pad, const pad_t *p);
void     audio_pads_fx(const pads_t *pads, const rack_t *rack);   // the FX chains (pads->fx) changed: a value, a module, the routing
// The punch keys (ADR-067): bit row * RACK_FX_SLOTS + place = that module of the FX chains is switched out (its input passes on); it stays
// so over changes of the chains until the next call. Live: no reload.
void     audio_pads_punch(uint16_t off);
void     audio_pad_push(int pad);

// MIDI, the wired IN and OUT (ADR-070; control/midi.h). The engine sends the clock and what the sequencers and the pads play; the app
// sends the keys' notes and takes what comes in.
void audio_midi_send(int status, int d1, int d2);       // a message out (status with its channel)
bool audio_midi_take(midi_msg_t *m);                    // one received: notes, controllers, bend; Start / Continue / Stop on the outside clock
void audio_midi_clock_ext(bool on);                     // the tempo and the place come from the received clock
int  audio_midi_mbpm(void);                             // that clock's tempo in thousandths of a BPM, 0: none
void audio_note_on_vel(int note, int velocity);         // as audio_note_on, at a velocity 1..127
void audio_bend(int pitch);                             // the synth's pitch bend, 1/256 semitone
void audio_pad_hit(int pad, int level, bool on);        // a pad from MIDI: its level 0..15, on false lets it go; not sent back out
void audio_midi_quiet(int pad);                         // the next start of this pad came in by MIDI: not sent back out
void     audio_pad_release(int pad);
// The pad played as a note (chromatic mode): `semitones` over its tune; on false lets that note go (a one-shot plays on).
void     audio_pad_note(int pad, int semitones, bool on);
void     audio_pads_stop(void);
void     audio_pads_flip(uint64_t flips); // pads whose mute the hand turned round while the song plays (bit i = pad i)
uint64_t audio_pads_playing(void);       // bit i = pad i sounds now
uint32_t audio_looper_state(void);       // the Looper: 0 none, 1 idle, 2 armed (waits for the bar line), 3 rec, 4 play, 5 dub; its place in the loop in % << 8
int32_t  audio_pad_position(int pad);    // where a pad's sound is in its file (frames), -1 when it does not sound
// The attacks of a library file (frame, strength = log10 of the energy rise x 1000) for the transient chop: the first call starts a scan
// of the file; -1 while it runs (call again), else how many were copied (0: none / not there).
int audio_sample_onsets(int index, uint32_t *frames, uint16_t *strength, int max);
// The zero crossing nearest to `frame` (dir 0), or the next after (+1) / before (-1) it; -1 where the sample is not in memory.
int64_t audio_sample_zero(int index, uint32_t frame, int dir);

// Sample processing to the card (the pads' EDIT page, engine_synth.h render_*): `src` through `op` (0 Normalize, 1 Gain, 2 Fade in,
// 3 Fade out, 4 Trim silence, 5 Reverse, 6 Remove DC, 7 Pad to (frames), 8 Stretch / 9 Resample (the new length in ppm), 10 Pitch
// (cents), 11 Crop (frames amount..amount2), 12 Decimate (Hz), 13 Bits, 14 Drive (0.1 dB), 15 Low-pass / 16 High-pass (Hz), 17 Tonal stretch (ppm), 18 Tonal pitch (cents), 19 Paulstretch (ppm):
// engine/offline/process.h ProcOp, core/pads.h PROC_*) with `amount` into a new library file `dst` (names without extension). poll: 0 idle,
// 1 running, 2 done, 3 failed, and 0..100; after done the app takes the new file into the catalog (audio_sample_use) and calls audio_render_done.
enum { RENDER_STATE_IDLE, RENDER_STATE_RUNNING, RENDER_STATE_DONE, RENDER_STATE_FAILED };
bool audio_render_start(const char *src, const char *dst, int op, int amount, int amount2);
// ... on frames [from, to) of the source alone, as if they were the file (to 0: to its end).
bool audio_render_part(const char *src, const char *dst, int op, int amount, int amount2, uint32_t from, uint32_t to);
int  audio_render_poll(int *percent);
void audio_render_done(void);
// The card's import folder (engine_synth.h import_*): .wav / .mp3 files put in import/ become samples of the library, in the background.
// look counts the files that import/converted.txt does not list yet (found, and a hash of their names; no sound file is opened) and drops
// the list's lines whose file has gone; start converts the files it does not list (done, failed: so far), each then listed;
// both end in DONE, taken with done. stop: after the current file; cancel: at once (the card went). why: how a run ended. folder: the library
// folder the samples went to, "" = several. look and start: false when something runs already or there is no memory.
enum { IMPORT_IDLE, IMPORT_LOOKING, IMPORT_RUNNING, IMPORT_DONE };
enum { IMPORT_OK, IMPORT_STOPPED, IMPORT_CARD, IMPORT_MEMORY };     // CARD: full, or it cannot be written; MEMORY: none for a decoder
typedef struct {
    int      found;
    uint32_t hash;
    int      done, failed;
    int      why;
    char     folder[PAD_NAME_MAX];
} audio_import_t;
bool audio_import_look(void);
bool audio_import_start(void);
void audio_import_stop(void);
void audio_import_cancel(void);
int  audio_import_poll(audio_import_t *out);
void audio_import_done(void);
// Capture / resampling (engine_synth.h capture_*): what plays, before the volume, mono, into a new library file `name`. It begins at the
// next bar line (`at_bar`, the clock running) or at the first sound over `threshold` (q15; 0 = at once; `at_bar` CAPTURE_AT_CLOCK:
// armed before a run is started, it begins with the run's first bar), ends at stop or after
// `limit_frames` (0 = none). poll: 0 idle, 1 armed, 2 recording, 3 finishing, 4 done, 5 failed, 6 empty (no sound came: no file), with
// the frames recorded and those lost to a slow card; after done / failed / empty call audio_capture_done (done: rescan the library first).
enum { CAPTURE_ST_IDLE, CAPTURE_ST_ARMED, CAPTURE_ST_RECORDING, CAPTURE_ST_FINISHING, CAPTURE_ST_DONE, CAPTURE_ST_FAILED, CAPTURE_ST_EMPTY };
#define CAPTURE_AT_CLOCK 2
bool audio_capture_start(const char *name, int threshold, int at_bar, uint32_t limit_frames);
// ... or of the synth's step sequencer: one pass of the pattern from its first step (audio_seq_record), then with `tail` until the
// sound has died away. listening: it waits for that pass (ask for the pass only then).
bool audio_capture_start_seq(const char *name, int tail);
// ... or one pass of the backtrack's loop of `ticks` (1/96 beats), from its next start, with the backtrack in it (an overdub). The clock
// stopping ends it: it is then shorter than the loop.
bool audio_capture_start_loop(const char *name, int ticks);
bool audio_capture_listening(void);
void audio_capture_stop(void);
int  audio_capture_poll(uint32_t *frames, uint32_t *dropped);
void audio_capture_done(void);
int  audio_rate(void);                    // the engine's sample rate (what a recording is made at)
// The Input type (ADR-053): the input's highest sample since the last call, 0..32768, as it comes in (before its Lvl): the INPUT
// page's meter. 0 when no Input sound plays.
int  audio_input_peak(void);
// Takes an entry out of the catalog (a version whose file was deleted, or a file nothing uses any more when the catalog is full): its
// name goes, its sample is unloaded as soon as nothing plays it, and a later file may take its index. The application first makes sure
// no pad and no rack sampler refers to it.
void audio_sample_hide(int index);

// The sample library: the .smp files below the samples folder of the TF card (the simulator: sdcard/system/samples; .wav and .mp3 are
// listed there too and converted on first use), in folders of any depth. A file's NAME is its path below that folder without the
// extension, at most AUDIO_NAME_MAX - 1 characters. Nothing is scanned at start: the CATALOG holds the files in use (at most
// AUDIO_SAMPLES_MAX), each added when it is asked for by name (audio_sample_use: a pad's file, the browser's highlighted file, a new
// recording). An entry keeps its index while it is in the catalog; the rack refers to a file by index + 1 (0 = none).
#define AUDIO_NAME_MAX PAD_NAME_MAX
#define AUDIO_PEAKS 64
typedef struct {
    char     name[AUDIO_NAME_MAX]; // the file's path below the samples folder, without extension ("Drums/Kicks/808 long")
    uint32_t frames, rate;
    uint8_t  root, slices, loop_mode;
    uint32_t loop_start, loop_end;
    uint32_t slice[16];          // slice start frames
    uint8_t  peaks[AUDIO_PEAKS]; // 0..255 amplitude overview of the whole sample
    uint8_t  pending;            // 1 = a .wav / .mp3 that has not been converted yet (length, slices and peaks unknown until prepared)
    uint8_t  kind;               // 0 = .smp, 1 = .wav, 2 = .mp3
} audio_sample_info_t;
#define AUDIO_SAMPLES_MAX 32
int  audio_sample_count(void);
bool audio_sample_info(int index, audio_sample_info_t *out);
// Renders an oscillator model for the UI's preview (the Mutable Instruments models, generator number >= OC_FIRST_MI; model = number - OC_FIRST_MI):
// `n` samples of the model at a pitch whose period is `period` samples (after its start-up; a struck model: its first 4n samples from the strike,
// the peak of every 4); timbre,
// morph, harm 0..1. Returns 1 for a periodic model, 2 for a struck one (its decay was rendered), 0 when the platform has no engine (the UI then
// shows the model's name).
int  audio_osc_preview(int model, float timbre, float morph, float harm, int period, int16_t *out, int n);
// The same for the engines (generator numbers OC_FIRST_ENGINE.., engine = number - OC_FIRST_ENGINE; framework osc_engines.h): the
// engine alone from a new note, the same picture for the same values. Returns 1 for a wave (once it has settled; one that changes as
// it plays, later in the note), its picture repeating every *periods periods; 2 for a decay (its first 4n samples, the peak of every 4);
// 3 for noise, pulses or a slow pattern (4n samples, the peak of every 4: draw each column's span); 0 without an engine.
int  audio_engine_preview(int engine, float timbre, float morph, int period, int16_t *out, int n, int *periods);
// The oscillator page's live picture: the engine's scope tap on rack module `rack_id` (an oscillator; the voice started last), -1: off
// (it costs the audio about 0.2 % while on). Copies its last n (<= 1024) samples into out, oldest first, and returns how many samples it
// tapped so far: the same number again means nothing played meanwhile. 0 without an engine.
uint32_t audio_osc_scope(int rack_id, int16_t *out, int n);
bool audio_sample_prepare(int index);    // converts a pending .wav / .mp3 now (called when it is assigned); true when the file is ready to play
void audio_preview(int index);           // the sample browser's preview: library sample `index` once, on its own, at its pitch (-1: stop)
// The catalog by name: find = the index of the entry called `name`, -1 when it is not in the catalog. use = the same, and a file that
// is not there yet is read from the card (its header: a few ms on the board) and added; -1 when there is no such file or it is not a
// sample, -2 when the catalog is full (the application then takes out an entry nothing uses, audio_sample_hide, and asks again).
// request = use without waiting for the card: -3 while the file's header is being read (ask again at a later step; asking for another
// name meanwhile drops that answer). What follows the highlight of a list, or runs at every step, uses it: a header takes 20 ms to
// 0.4 s on the board (a file's place in its folder), and the UI must not wait for it.
int  audio_sample_find(const char *name);
int  audio_sample_use(const char *name);
int  audio_sample_request(const char *name);
// A folder of the library, for the browser. open reads the folder `dir` ("" = the samples folder itself, else a path below it) and
// returns how many entries it has (-1: no card, no such folder): its sub-folders first, then its samples, each group by name (case
// ignored); versions (name~n) are left out. read copies up to `max` of them from rank `first` (no card access) and returns how many.
// An entry's name is the folder's or the file's own name (no path, no extension).
// The platform keeps the list until another folder is opened or audio_dir_close: opening the same folder again then costs no card
// read (a folder of several hundred files takes most of a second on the board). close gives the list's memory back (the board:
// 34 KB of PSRAM, which the sample jobs want) and must follow anything that adds a listed sample (a recording).
// A `dir` that starts with ':' is a folder of the PRESETS instead (":" = the presets folder itself, ":Bass" = presets/Bass): its
// sub-folders and its *.preset files (core/patch.h), listed the same way. "+" is the songs' folder (system/songs, app/app_songs.c).
// For Clean up (app/app_clean.c): "~sub" lists the versions (name~n) of a library folder and its sub-folders; "^path" every file and
// folder of a folder of the card ("^" the root), names whole; a leading "!" answers -1 when anything had to be left out of the list.
typedef struct { char name[AUDIO_NAME_MAX]; uint8_t dir; } audio_dir_entry_t;
int  audio_dir_open(const char *dir);
int  audio_dir_read(int first, audio_dir_entry_t *out, int max);
void audio_dir_close(void);

// The TF card. SD_SLOW = a card is in but its reads are too slow to stream samples from (the synth then runs as if there were no card, and the
// application shows an error screen). The generation changes on every insertion, removal and finished scan, so the application knows when to
// re-resolve the sample files of the rack.
typedef enum { SD_NONE = 0, SD_OK, SD_SLOW } sd_state_t;
sd_state_t audio_sd_state(void);
uint32_t   audio_sd_read_us(void);        // SD_SLOW: the measured time of one sector read, in microseconds
uint32_t   audio_sd_generation(void);

// Monotonic millisecond clock (the sequencer's time base).
uint32_t audio_millis(void);

// Call regularly (once per frame): platform housekeeping. Both current platforms render on their own audio thread / task, so it is empty.
void audio_update(void);

#ifdef __cplusplus
}
#endif
