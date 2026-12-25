#pragma once
// General synth settings (the GENERAL tab of the menu): which engine builds the sound, voice count, master volume.
// Stored inside rack_t so the audio layer receives it with the rack (the rack's modules and cables are the synth: ADR-054).
// Edited through the same adjust / label / format shape as the other parameter sets.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "core/dx7.h"

#ifdef __cplusplus
extern "C" {
#endif

// The engine that builds the sound (ADR-041). Every voice module is copied `voices` times; Voices = 1 is mono (Modular and FM): last-note
// priority, optional legato and glide, the whole budget for one patch. Paraphonic is the Para switch on a rack module (rack.h).
typedef enum {
    SYNTH_MODULAR,      // built from the rack: a graph of modules and cables (ADR-054)
    SYNTH_FM,           // DX7-style 6-operator FM with the patch editor; its voice feeds the rack's modules
    SYNTH_STRINGS,      // thin voices for pads and big chords, up to 32 (ADR-037); its pages are in synth_params (P_STR_*); its voice feeds the rack's modules
    SYNTH_INPUT,        // the audio input (ADR-053): no voices, the board's input is its voice, feeding the rack's modules; its page is in synth_params (P_IN_*)
    SYNTH_TYPE_COUNT
} synth_type_t;

#define FM_PATCH_COUNT 128      // the 128 DX7 factory patches
int synth_config_led_level(int pct);   // the LEDs' level nearest to a brightness in %: Eco 20, Low 40, Medium 60, High 100 (the user, 2026-12-04), as that %
#define SYNTH_MAX_VOICES 8      // Modular / FM
#define SYNTH_STR_MAX_VOICES 32 // Strings (the engine's ceiling, ENGINE_MAX_VOICES)
#define SYNTH_LIMIT_MAX_DB 12   // the output limiter's drive: Off, +3 .. +12 dB (MasterOut's Limit)
#define SYNTH_LIMIT_DEFAULT_DB 6
#define SYNTH_SLEEP_DEFAULT_MIN 10   // sleep mode's idle time until the user sets it (MACHINE > Sleep)
int synth_config_sleep_step(int minutes, int dir);   // the idle time `dir` steps on in Off, 1, 2, 5, 10, 15, 30, 60 min; the same if there is no such step

typedef enum {
    CFGP_TYPE, CFGP_PATCH, CFGP_VOICES, CFGP_GLIDE, CFGP_LEGATO, CFGP_VOLUME, CFGP_OUTPUT, CFGP_SPEAKER,    // GENERAL tab
    CFGP_KNOB_MODE,                                                                                        // GENERAL tab: column knobs catch the value or set it at once
    CFGP_LEDS,                                                                                             // MACHINE tab: the brightness of every LED
    CFGP_LIMIT,                                                                                            // MACHINE tab: the output limiter's drive
    CFGP_CLOCK,                                                                                            // MACHINE tab: the tempo from the machine or from MIDI IN
    CFGP_MENUS,                                                                                            // MACHINE tab: the action menus as pies or as lists
    // The play mode (ADR-075): how the notes played reach the voices. Their rows are the SOUND screen's last part (scr_sound.c).
    CFGP_PLAY, CFGP_SNAP, CFGP_PLAY_SEQ,                                                                   // mode, scale snap, the step sequencer's notes through it too
    CFGP_ARP_ORDER, CFGP_ARP_OCT, CFGP_PLAY_RATE, CFGP_PLAY_GATE, CFGP_ARP_SWING, CFGP_ARP_LATCH,          // Arp (Rate and Gate: the echoes' too)
    CFGP_CHORD, CFGP_CHORD_INV,                                                                            // Chord
    CFGP_HARM_UNIT, CFGP_HARM_1, CFGP_HARM_2,                                                              // Harm
    CFGP_ECHOES, CFGP_ECHO_DECAY,                                                                          // Delay
    CFGP_SLEEP,                                                                                            // MACHINE tab: minutes of idle before sleep mode (0 = never)
    CFGP_GENERAL_COUNT,
    CFGP_COUNT = CFGP_GENERAL_COUNT
} cfg_param_id_t;

// Para envelope policies (ADR-036 decision 3; set on a Para module, rack_slot_t.penv): LEGATO = the envelopes that run once after it
// start with the first key and keep running while keys are added; RETRIG = they restart their attack on every new key. (VOICE, every
// voice through the old AMP's envelope before the shared part, went with the AMP: ADR-054. A Gain + an envelope before it does that.)
typedef enum { PARA_ENV_LEGATO, PARA_ENV_RETRIG, PARA_ENV_COUNT } para_env_t;

// The play mode (ADR-075; engine/core/note_fx.h): between the notes played and the voices. Saved with the sound.
typedef enum { PLAY_OFF, PLAY_ARP, PLAY_CHORD, PLAY_HARM, PLAY_DELAY, PLAY_MODES } play_mode_t;     // = the engine's NfxMode
#define PLAY_RATES 9            // the Arp's and echoes' rate: the engine's SeqRate (a number saved in a sound): 0..4 an 8th .. a 32nd, 5..8 the slow ones
#define PLAY_CHORDS 16          // the step entry's 14 chords, then a triad and a seventh of the keyboard's scale
typedef struct {
    uint8_t mode;        // play_mode_t
    uint8_t snap;        // 0 Off, 1 Near, 2 Down, 3 Up: a note out of the keyboard's scale moves into it (SETUP > KEYBOARD)
    uint8_t seq;         // 1: the step sequencer's notes go through the mode too
    uint8_t order;       // Arp: Up, Down, Up / Down, Random, As played, Chords (engine NfxPattern)
    uint8_t octaves;     // Arp: 1..4
    uint8_t rate;        // Arp, Delay: SeqRate, 0..4
    uint8_t gate;        // Arp, Delay: a note's length in % of its step, 5..100
    uint8_t swing;       // Arp: 0..75 %
    uint8_t latch;       // Arp
    uint8_t chord;       // Chord: 0 .. PLAY_CHORDS - 1
    uint8_t inv;         // Chord: 0..3
    uint8_t unit;        // Harm: 0 = semitones, 1 = steps of the keyboard's scale
    int8_t  add1, add2;  // Harm: the two notes added (0 = none), -24..24 semitones or -7..7 steps
    uint8_t echoes;      // Delay: 1..8
    uint8_t decay;       // Delay: % of the velocity lost at each echo, 0..90
} play_cfg_t;

typedef struct {
    uint8_t type;        // synth_type_t
    uint8_t fm_patch;    // factory patch the edit copy `fm` was loaded from, 0..127 (shown as 1..128), DX7_INIT
    uint8_t voices;      // 1..SYNTH_MAX_VOICES (Modular, FM; 1 = mono)
    uint8_t str_voices;  // 1..SYNTH_STR_MAX_VOICES (Strings; kept apart so switching types keeps both counts)
    uint8_t glide;       // Mono: index into the glide times (0 = off)
    uint8_t legato;      // Mono: 1 = a new key while one is held changes the pitch only (envelopes keep running)
    uint8_t knob_mode;   // column knobs: 0 = Catch (ignored until they cross the value, no jumps), 1 = Direct (set the value at once)
    float   volume;      // master volume 0..2 (applied at the very end of the chain, after the master effects)
    uint8_t mono;        // 0 = stereo output, 1 = (L + R) / 2 on both channels
    uint8_t speaker;     // built-in loudspeaker level in 5 % steps: 0 = off (amplifier shut down), 1..20 = 5..100 % (the board scales the channel that feeds it)
    uint8_t led_pct;     // the LEDs' brightness in % of the board's limit, one of the four levels (synth_config_led_level; hal_leds.h leds_set_brightness)
    uint8_t limit_db;    // the output limiter: the sound raised by this many dB, its peaks held under -0.5 dBFS (0 = off; steps of 3 up to
                         // SYNTH_LIMIT_MAX_DB). The line out was ~18 dB under other synths, 6 of them the voices' headroom (2026-12-07)
    uint8_t clock_ext;   // the clock (ADR-070): 0 = the machine's own, 1 = the one received on MIDI IN (Start and Stop followed)
    uint8_t menu_list;   // the action menus (ADR-071): 0 = pies, 1 = lists
    uint8_t sleep_min;   // sleep mode (ADR-086): the minutes without a key, knob or note before it starts (SLEEP_MIN_* steps; 0 = never)
    play_cfg_t play;     // the play mode (ADR-075): a sound's, kept in its preset
    dx7_patch_t fm;      // the FM patch being played / edited (a copy: factory edits do not change the bank)
} synth_config_t;

// What a change requires from the audio layer.
typedef enum { CFG_UNCHANGED, CFG_LIVE, CFG_REBUILD } cfg_effect_t;

void synth_config_init(synth_config_t *c);
void synth_config_play_init(play_cfg_t *p);
// The mode makes notes of its own on the machine's clock (Arp, Delay): MIDI OUT then carries those, not the keys.
static inline bool synth_config_play_makes_notes(const synth_config_t *c) { return c->play.mode == PLAY_ARP || c->play.mode == PLAY_DELAY; }
// What the sound costs the audio core, for the VOICES tab (audio.h: audio_cpu_estimate / audio_cpu_live).
typedef struct {
    bool     ok;          // the estimate could be made
    bool     rough;       // a module of the sound has no measured cost of its own
    uint8_t  voices;      // the sound's voices
    uint8_t  fit;         // the most that stay under the limiter's threshold
    uint16_t all_pct;     // the estimate with every voice sounding, % of the core's time
    uint16_t now_pct;     // measured now (0: not known: no board)
    uint8_t  cap;         // the voice limiter's cap now (0: not known)
} audio_cpu_t;

const char *synth_config_play_hint(const synth_config_t *c, cfg_param_id_t id);   // a line about the row, for the info box
// The machine's settings (volume, output, speaker, knob mode, LEDs, limiter) copied into c: a sound replaced as a whole keeps them.
void synth_config_keep_machine(synth_config_t *c, const synth_config_t *from);

// dir = +1 / -1. Returns whether anything changed and whether the synth must be rebuilt.
cfg_effect_t synth_config_adjust(synth_config_t *c, cfg_param_id_t id, int dir);
const char  *synth_config_label(cfg_param_id_t id);
void         synth_config_format(const synth_config_t *c, cfg_param_id_t id, char *out, size_t n);
const char  *synth_type_name(synth_type_t t);
static inline bool synth_type_is_fm(uint8_t t)   { return t == SYNTH_FM; }
static inline bool synth_type_is_strings(uint8_t t) { return t == SYNTH_STRINGS; }
static inline bool synth_type_is_input(uint8_t t) { return t == SYNTH_INPUT; }
static inline bool synth_type_is_rack(uint8_t t) { return t == SYNTH_MODULAR; }   // built from the module rack (its sources too; the others play their own voice)
// The type has a voice node of its own (FM, Strings, Input: nav_graph.h NAV_VOICE, RACK_VOICE), and no sources in the rack.
static inline bool synth_type_has_voice(uint8_t t) { return t == SYNTH_FM || t == SYNTH_STRINGS || t == SYNTH_INPUT; }

// What the audio layer needs: how many voices the engine builds, whether they play mono (Voices = 1, Modular / FM), the glide time in ms (0 = off).
// Input: one voice that plays nothing (the keys sound no note), not mono.
int          synth_config_voices(const synth_config_t *c);
bool         synth_config_is_mono(const synth_config_t *c);
int          synth_config_glide_ms(const synth_config_t *c);
int          synth_config_speaker_pct(const synth_config_t *c);   // 0 (off) .. 100

#ifdef __cplusplus
}
#endif
