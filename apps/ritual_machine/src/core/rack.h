#pragma once
// The synth "rack": the modules the user builds on screen and the cables between them (ADR-054: a free graph).
// Pure data + rules (no drawing, no audio). The engine bridge (platform/engine/rack_graph.cpp) builds the engine's graph from it.
//
// The synth's audio (ADR-054):
//  - Audio goes only where an audio cable takes it (rack_cable_t, CABLE_AUDIO): from an audio module (a source: OC, SM; a processor:
//    FL, SA, RS, the effects, GN, MX) into a module that takes audio (a processor, the follower EF) or into OUT (RACK_OUT, the output:
//    stereo, the master volume). An input sums what comes in, each cable at its level; the Mixer (MX) has four inputs (the cable's
//    port), each with its level and pan. FM, Strings and Input have one more end: RACK_VOICE, their voices summed (or the input),
//    which feeds the free part of the graph (the old row M). No loops.
//  - The amp is modules: a Gain (GN) with an envelope (EN) on its Lvl. A voice ends when it falls silent after its key is released.
//  - Scope, inferred per module (rack_slot_is_shared): the sources and the resonator (rack_type_voice_only) run per voice; the heavy
//    FX (rack_type_shared_only) run once on the sum of the voices; a processor with slot.para on runs once; a module fed by one that
//    runs once (or by RACK_VOICE) runs once too; OUT runs once. One way only: a per-voice-only module never takes the audio of one
//    that runs once. Where per-voice audio enters something that runs once, the voices are summed on one of RACK_VOICE_BUSES buses.
//    The Para module's slot.penv says how the envelopes that run once follow the keys (para_env_t).
//  - Modulators (LF, MS, EN, EG, VL, EF) are not in the audio: each has a first target (tgt_id / tgt_param: a parameter of another
//    module) and more through modulation cables; it runs where its target runs. An OSC with a target also modulates it (FM, AM...)
//    with its own output; its Mute switch silences its audio while the modulation stays.
//  - slot.row: for the synth only where the map draws a module (0, 1, ROW_M), until the map lays the graph out by itself (ADR-054
//    step 3); it means nothing for the sound. The slot array's order means nothing either.
//
// The pads' FX rack (ADR-041 decisions 23, 47-49): a rack_t with `fx` set is the Pads section's three FX chains. Its rows are FXA, FXB,
// FXC, each a chain of up to RACK_FX_SLOTS effect modules in slot order (no cables: the effects, the filter, the saturator; no sources,
// no modulators, no Para); `fx_route` says how the chains follow each other. The pads enter at Dry / A / B / C (pad_t.bus).
#include <stdbool.h>
#include <stdint.h>
#include "control/param.h"
#include "core/synth_config.h"

#ifdef __cplusplus
extern "C" {
#endif

#define RACK_MAX 24                 // modules (ADR-054; the rack strip of the UI scrolls sideways, see RACK_VIS in ui_internal.h)
#define RACK_ROWS 3                 // the pads' FX chains; for the synth, where the map draws a module (see slot.row)
#define RACK_SHOWN 3                // the values a module's wide tile shows on the RACK map (R1..R3 drive them there)
#define ROW_M 2                     // (the synth: drawn with the effects; the pads: chain FXC)
#define RACK_FX_SLOTS 4             // modules per chain of the pads' FX rack
typedef enum { RACK_ROUTE_A_B_C, RACK_ROUTE_AB_C, RACK_ROUTE_ABC, RACK_ROUTE_AC_AB, RACK_ROUTE_COUNT } rack_route_t;   // '/' side by side, '+' in a row
#define RACK_NONE (-1)
// The graph's two fixed ends, where a slot index is taken (rack_audio_can, rack_audio_reaches, rack_audio_ins / outs), and as the
// module ids an audio cable names (rack_cable_t.from / to).
#define RACK_OUT (-2)               // the output (a cable's `to`)
#define RACK_VOICE (-3)             // FM / Strings: their voices summed; Input: the input (a cable's `from`; not the Modular type)
#define RACK_ID_OUT 255
#define RACK_ID_VOICE 254

// Order must match MODULES in tools/gen/gen_module_sprites.py. New types are appended (the order is the meaning of slot.type).
typedef enum {
    MOD_OSC, MOD_FILTER, MOD_SAT, MOD_LFO, MOD_MSEQ, MOD_ENV, MOD_SAMPLER, MOD_EG, MOD_COMB,
    MOD_TREM, MOD_EQ, MOD_RING, MOD_PHASER, MOD_FLANGER, MOD_COMP,                            // FX: per voice, or shared after a Para point / in row M
    MOD_DELAY, MOD_REVERB, MOD_CHORUS, MOD_SPECTRAL, MOD_CAB, MOD_ENSEMBLE,                   // FX: always shared (rack_type_shared_only)
    MOD_VEL,                                                                                  // a modulator: the note's velocity (user, 2026-10-11)
    MOD_HADAMARD,                                                                             // FX, always shared: the 8-line FDN reverb (2026-11-18)
    MOD_FOLLOW,                                                                               // a modulator fed by audio cables: an envelope follower (2026-11-29)
    MOD_GAIN,                                                                                 // FX, cheap: a level a modulator moves (a VCA) and a trim (2026-11-29)
    MOD_GLITCH,                                                                               // FX, always shared: Repeat / Reverse / Stop while Act is on (2026-11-29)
    MOD_MIXER,                                                                                // four audio inputs, a level and a pan each (ADR-054)
    MOD_LIMIT,                                                                                // FX, cheap: drive, then peaks held under a ceiling (2026-12-08)
    MOD_NOTEFOL,                                                                              // a modulator: the key's pitch (key tracking, stretched scales; 2026-12-23)
    MOD_RANDOM,                                                                               // a modulator: stepped / smooth / per-note random and noise (2026-12-23)
    MOD_SLEW, MOD_MATH, MOD_FUNC, MOD_RANGE, MOD_QUANT, MOD_TRANSIENT, MOD_SCOPE, MOD_LOOPER,                                                  // modulators with a signal IN: other modulators are aimed at their In / A / B (2026-12-23)
    MOD_TYPE_COUNT
} module_type_t;

#define MOD_PARAM_MAX 20    // editable parameters per module (floats; enums store their index)

// Parameter indexes (slot.v[i]) per module type. See the descriptor tables in rack.c.
enum { MP_OC_WAVE, MP_OC_PW, MP_OC_LEVEL, MP_OC_COARSE, MP_OC_FINE, MP_OC_MUTE, MP_OC_DEPTH, MP_OC_MORPH, MP_OC_QUAL, MP_OC_HARM, MP_OC_PSNAP };
#define OC_FIRST_MI 27         // generator numbers 27.. are the Mutable Instruments models (engine MiOsc, ADR-039; their order is MiModel in mi_osc.h)
#define OC_WAVE_COUNT 74       // 6 classic waves + 21 engines + 47 models; MP_OC_HARM: the models' third control (Plaits' harmonics)
#define OC_FIRST_ENGINE 6      // generator numbers 0..5 are the classic waves, 6.. the engines (Karp Modal FM2 Fold SSaw Vowel Add Dust Strng Gendy Rossl CA Pulsar Tonew FOF Terra Scan Wind Foley Byte SubH); PW becomes Timbre, Mrph = morph
                               // MP_OC_QUAL: Blep / Mip / Naive for Saw, Pulse, Tri and the Strng engine (Blep = Mip there)
enum { MP_FL_TYPE, MP_FL_CUT, MP_FL_RES, MP_FL_ENVAMT, MP_FL_A, MP_FL_D, MP_FL_S, MP_FL_R, MP_FL_ACV, MP_FL_DCV, MP_FL_RCV, MP_FL_FMQ, MP_FL_CLIP };
                               // MP_FL_FMQ (its cog): Hi / Mid / Lo, the coefficients under audio-rate cutoff FM every 1 / 2 / 4 samples (engine FLT_FM_Q)
                               // MP_FL_CLIP (its cog): Hard / Soft / Room, what it does above full scale (engine FLT_CLIP)
enum { MP_SA_MODE, MP_SA_DRIVE, MP_SA_MIX, MP_SA_OUT, MP_SA_BITS, MP_SA_RATE, MP_SA_AUTO };   // Drv / Out in dB; Bits 16 and Rate 48 kHz: off; Auto: the level kept as Drv goes up
// Sync (ADR-092; LF RN TR PH FG DL): Off, or the Rate / Time is a note length at the tempo (8 bars .. 1/32T; the delay 1/2 .. 1/32T). The Rate / Time value then steps
// through the lengths instead of its Hz / ms, which it keeps for Off (rack_sync_index, and rack_mparam_adjust / _norm / _set_norm / _format).
enum { MP_LF_SHAPE, MP_LF_RATE, MP_LF_DEPTH, MP_LF_SYNC };
enum { MP_VL_DEPTH };
// NF (note follower): the key's pitch as a modulation: 0 at Ctr (C1 .. C7), the Dpth (in the target's unit) reached Span octaves above it,
// the same below it with the other sign. Dpth < 0: closing on high notes. Per voice, or the newest key where its target runs once.
enum { MP_NF_CTR, MP_NF_SPAN, MP_NF_DEPTH };
// RN (random): Mode Step / Smooth / Note / Noise, Rate (Step and Smooth), Slew (ms, rounds the steps or darkens the noise), Pol Bi / Uni.
enum { MP_RN_MODE, MP_RN_RATE, MP_RN_SLEW, MP_RN_POL, MP_RN_DEPTH, MP_RN_SYNC };
// SL / MA / FU / RA: modulators that take a modulation IN. Their inputs are values you aim other modulators at (the target's Prm: SL / FU / RA "In",
// MA "A" and "B"); the cables into one add up, and with none the input is the base value (MA's A and B; the others have none: 0). Their own
// Tgt / Prm / Dpth send the result on. SL: Rise / Fall in ms (Mode Exp: the time to 99 %, Lin: the time a whole 1.0 takes); MA: Op, A, B;
// FU: Fn, Stp (the divisions of Quant / Floor); RA: In Lo..Hi onto Out Lo..Hi, Crv (%), Clmp.
enum { MP_SL_RISE, MP_SL_FALL, MP_SL_MODE, MP_SL_DEPTH };
enum { MP_MA_OP, MP_MA_A, MP_MA_B, MP_MA_DEPTH };
enum { MP_FU_FN, MP_FU_STEPS, MP_FU_DEPTH };
enum { MP_RA_INLO, MP_RA_INHI, MP_RA_OUTLO, MP_RA_OUTHI, MP_RA_CURVE, MP_RA_CLAMP, MP_RA_DEPTH };
// QN (pitch quantizer; a modulator with an IN like the four above): the input, as semitones, snapped to the notes of Scl on Root, Near / Down / Up. Span:
// the semitones a full +-1 of the input stands for: Auto = the Dpth it sends on (semitones, or octaves x 12), or 12 / 24 / 36 / 48 / 96. The target is
// then in key as long as the cable is as wide as Span (Auto: always).
enum { MP_QN_SCALE, MP_QN_ROOT, MP_QN_MODE, MP_QN_SPAN, MP_QN_DEPTH };
#define QN_SPANS 6      // Auto, 12, 24, 36, 48, 96 st (rack_quant_span)
int rack_quant_span(int choice);       // the semitones of a Span choice; 0 = Auto
enum { MP_EN_A, MP_EN_D, MP_EN_S, MP_EN_DEPTH, MP_EN_R, MP_EN_HOLD, MP_EN_START, MP_EN_ACV, MP_EN_DCV, MP_EN_RCV };
// EG (four-point envelope): point i (0..3) = v[3 i] time ms (0 = unused), v[3 i + 1] level %, v[3 i + 2] curve %; then:
enum { MP_EG_SUS = 12, MP_EG_REL, MP_EG_RCV, MP_EG_ONE, MP_EG_DEPTH };
enum { MP_RS_TUNE, MP_RS_FB, MP_RS_DAMP, MP_RS_INT, MP_RS_MIX };    // RS (tuned resonator): Crs st, Fb %, Dmp Hz, Int st, Mix
enum { MP_MS_POOL };    // MS: index into rack_t.ms (not editable)
// FX modules: the parameters of the effect (the former FX rack's), in the rack's units
enum { MP_TR_RATE, MP_TR_DEPTH, MP_TR_SHAPE, MP_TR_MODE, MP_TR_SYNC };
enum { MP_EQ_LOW, MP_EQ_MID, MP_EQ_MIDF, MP_EQ_HIGH };
enum { MP_RG_MODE, MP_RG_FREQ, MP_RG_MIX };
enum { MP_PH_RATE, MP_PH_DEPTH, MP_PH_FB, MP_PH_MIX, MP_PH_SYNC };                     // also the flanger (MP_PH_* = MP_FG_*)
enum { MP_CP_THR, MP_CP_RATIO, MP_CP_REL, MP_CP_GAIN, MP_CP_KHP, MP_CP_KEY };
// CP's sidechain (ADR-088): the key is what the detector hears. In the synth rack the compressor's second audio input (an audio cable on port 1, "key") is the
// key; with none it listens to its own signal. In the Pads FX chains (no cables) Key says: Own, or the pads' Dry / A / B / C bus. KHP: a high-pass on the key
// (Off, 60, 100, 150, 250, 400 Hz; rack_comp_keyhp), so a bass does not drive the gain by itself. Both rows are behind the cog.
#define CP_KEYHPS 6
#define CP_KEYS 5
int rack_comp_keyhp(int choice);            // the Hz of a KHP choice; 0 = Off
enum { MP_DL_TIME, MP_DL_FB, MP_DL_MIX, MP_DL_PONG, MP_DL_SYNC };
enum { MP_RV_MIX, MP_RV_DEC, MP_RV_SIZE, MP_RV_DAMP, MP_RV_QUAL, MP_RV_OUT };   // its cog: Qual Hi / Lo (the tank at 24 / 12 kHz), Out Mono / Stereo
enum { MP_CH_MODE, MP_CH_MIX, MP_CH_RATE, MP_CH_DEPTH };    // Rate x0.1 .. x10 and Depth 0 .. 165 % of the mode's own
enum { MP_SP_MODE, MP_SP_SHIFT, MP_SP_AMT, MP_SP_MIX, MP_SP_HOLD, MP_SP_LO, MP_SP_HI };
enum { MP_CB_IR, MP_CB_LEN, MP_CB_MIX, MP_CB_LEVEL };
enum { MP_ES_RATE, MP_ES_DEPTH, MP_ES_SHIM, MP_ES_MIX };
enum { MP_HD_MIX, MP_HD_DEC, MP_HD_SIZE, MP_HD_DAMP, MP_HD_DIFF, MP_HD_MOD };   // Dec: T60 in seconds; Diff, Mod behind the cog
// EF (envelope follower): the level of the audio cabled into it (any audio module's, either scope), Atk / Rel in ms, Gain its sensitivity,
// Dpth like an LFO's. It runs once (shared) when a source or a target of it is shared, else per voice (rack_slot_is_shared).
enum { MP_EF_ATK, MP_EF_REL, MP_EF_GAIN, MP_EF_DEPTH, MP_EF_MODE, MP_EF_THR };    // Mode: Env / Gate (a comparator, 2026-12-26)
// GN (gain): Lvl 0 .. 1 (what a modulator moves: ducking, tremolo, a gate), Gain the trim after it in dB.
enum { MP_GN_LVL, MP_GN_GAIN };
// LM (limiter): Drv the gain in front in dB (what a modulator moves), Ceil the most that comes out in dB (0 = full scale), Rel in ms.
enum { MP_LM_DRIVE, MP_LM_CEIL, MP_LM_REL };
// TS (transient shaper, ADR-089): Atk and Sus in % (+: more, -: less; the cables of a modulator move them), Spd Fast / Mid / Slow (the followers' times), Out in dB
enum { MP_TS_ATK, MP_TS_SUS, MP_TS_SPD, MP_TS_OUT };
// LP (looper, 2026-12-26): Mode Clear / Rec / Play / Dub, Len half a bar .. 4 bars, Lvl the loop's share, Fb how much of the old loop a Dub pass keeps. Always shared (a stereo module).
enum { MP_LP_MODE, MP_LP_LEN, MP_LP_LVL, MP_LP_FB };
enum { MP_SC_CYC };                                                     // Scope: the cycles of the wave it draws (2026-12-26)
// GL (glitch): Mode Repeat / Reverse / Stop, Act 0 / 1 (on from one half: a macro, a key, any modulator), Div a note length at the
// tempo (1/2 .. 1/64, triplets), Mix; Dec behind the cog (each repeat quieter).
enum { MP_GL_MODE, MP_GL_ACT, MP_GL_DIV, MP_GL_MIX, MP_GL_DEC };
// MX (mixer): input k's level (0 .. 1) and pan (-100 .. 100 %). Per voice it is mono (the pans do nothing: a voice is panned as a whole).
#define MX_INPUTS 4
enum { MP_MX_L1, MP_MX_L2, MP_MX_L3, MP_MX_L4, MP_MX_P1, MP_MX_P2, MP_MX_P3, MP_MX_P4 };
// SM (sampler): File = catalog index + 1 (0 = none), Slc 0 = whole sample / n = slice n, Out values are indexes of the enums in rack.c
enum { MP_SM_FILE, MP_SM_LEVEL, MP_SM_COARSE, MP_SM_FINE, MP_SM_LOOP, MP_SM_REV, MP_SM_START, MP_SM_TRACK, MP_SM_SLICE, MP_SM_SMODE };    // MS: index into rack_t.ms (not editable)

/* ---- Motion sequencer data (MS modules). Too big for slot.v[], so it lives in a small pool in rack_t; the MS slot's v[MP_MS_POOL]
 *      holds its pool index. Meaning of the fields: see engine/modules/motion_seq.h. ---- */
#define MS_LANES 4
#define MS_STEPS 16         // = SEQ_MAX_STEPS
#define MS_POOL  2          // MS modules a rack can hold

typedef struct {
    uint8_t  val[MS_STEPS];     // 0..100 (%)
    uint16_t active;            // bit i: step i takes part
    uint8_t  tgt_id;            // module id of the target, 0 = none
    uint8_t  tgt_param;         // parameter index in that module (rack_param_name)
    uint8_t  linear;            // 0 = STEP, 1 = LINEAR (between active steps)
    uint8_t  bipolar;           // 1 = value 50 is "no change", 0 = value 0 is "no change"
    float    depth;             // like a modulator's Dpth
} ms_lane_t;

typedef struct { ms_lane_t lane[MS_LANES]; } ms_pattern_t;

typedef struct {
    uint8_t type;        // module_type_t
    uint8_t id;          // unique, stable while the module exists (slot index changes)
    uint8_t tgt_id;      // modulators: id of the targeted module, 0 = none
    uint8_t tgt_param;   // modulators: parameter index in the target (see rack_param_name)
    uint8_t row;         // the pads' FX rack: its chain (FXA, FXB, FXC); the synth: where the map draws it (0, 1, ROW_M), nothing else
    uint8_t para;        // a processor: 1 = it runs once on the sum of the voices that reach it, and so does what it feeds (rack_set_para)
    uint8_t penv;        // para_env_t: on a Para module, how the envelopes that run once after it follow the keys
    float   v[MOD_PARAM_MAX];   // the module's own parameter values (see rack_mparam_*)
    uint8_t shown[RACK_SHOWN];  // the values its wide tile on the RACK map shows, which R1..R3 drive there: parameter index + 1, 0 = free
                                // (chosen with Mod + Select on its page; the free places take the defaults: synth_ui_map_shown)
} rack_slot_t;

/* ---- The cables: the synth's whole audio (ADR-054) and a modulator's targets after its first.
 *      Audio: an audio module (or RACK_ID_VOICE) into a module that takes audio (or RACK_ID_OUT), at a level, into one of its inputs
 *      (`param`: 0, a Mixer's 0..3). Modulation: a modulator's targets after its first (tgt_id / tgt_param and its Dpth), each with its
 *      parameter and depth. At most RACK_AUDIO_MAX audio cables out of a module, RACK_IN_MAX into an input (OUT too: the engine's fan-in), RACK_MOD_MAX
 *      targets per modulator. A cable joins modules by id; deleting a module deletes its cables. ---- */
#define RACK_CABLES    48
#define RACK_AUDIO_MAX 4
#define RACK_IN_MAX    8
#define RACK_MOD_MAX   6
#define RACK_VOICE_BUSES 4     // places where per-voice audio enters something that runs once (OUT included): the engine's voice buses
typedef enum { CABLE_AUDIO, CABLE_MOD } rack_cable_kind_t;
typedef struct {
    uint8_t kind;        // rack_cable_kind_t
    uint8_t from, to;    // module ids (audio: also RACK_ID_VOICE, RACK_ID_OUT)
    uint8_t param;       // CABLE_MOD: the target's parameter (rack_param_name); CABLE_AUDIO: the target's input (rack_audio_inputs)
    float   amt;         // CABLE_AUDIO: its level 0..1; CABLE_MOD: its depth in the target's unit (rack_depth_unit)
} rack_cable_t;

typedef struct {
    rack_slot_t slot[RACK_MAX];
    int         count;
    uint8_t     fx;        // 1 = the pads' FX rack (rows = the chains FXA / FXB / FXC)
    uint8_t     fx_route;  // rack_route_t (an FX rack)
    synth_config_t cfg;    // general settings (synth type, voices, volume): the GENERAL tab
    ms_pattern_t ms[MS_POOL];   // motion sequencer patterns (see ms_lane_t)
    rack_cable_t cable[RACK_CABLES];   // the audio cables and the modulators' targets after their first (see rack_cable_t)
    int          n_cables;
} rack_t;

int  rack_append_amp(rack_t *r);   // that amp at the end of the signal (rack_append: a Gain, then an envelope on its Lvl); the Gain's slot or RACK_NONE
// The patches below have an amp of their own: a Gain whose Lvl an envelope (A 5 ms, D 200 ms, S 70 %, R 200 ms) opens fully.
void rack_init(rack_t *r);    // small demo patch (OC -> FL -> SA -> GN -> DL -> RV -> OUT, an LFO on the cutoff; the tests build on it)
void rack_init_sampler(rack_t *r, int file, int loop);   // dev / measurement patch: one sampler (catalog index `file`, loop mode 0 file / 1 off / 2 fwd / 3 ping-pong) into one filter, then OUT
void rack_init_engine(rack_t *r, synth_type_t type);   // a new sound of an engine: Modular the 303 patch, the others their voice into the delay and reverb
void rack_init_303(rack_t *r);   // a simple 303: a saw, a resonant ladder low-pass opened by its envelope, the amp; mono, glide, legato
void rack_init_sample(rack_t *r, int file);   // a Sampler on catalog index `file` into a filter and an amp (Gain + Env) to the output (a pad's "Edit in rack")
void rack_init_startup(rack_t *r);   // the patch the device starts with: four oscillator engines into a filter, the amp, delay and reverb
void rack_clear(rack_t *r);   // no modules, default general settings
void rack_init_fx(rack_t *r); // the pads' FX rack, empty, chains side by side
const char *rack_route_name(int route);          // "A/B/C", "A+B/C", "A+B+C", "A+C/A+B"
// The chains' CPU load on the prototype in percent, with all 8 pad voices sounding (measured costs per module, rack.c): over 100 the
// audio drops out. Shown on the FX page; nothing is refused (decision 47).
int  rack_fx_load_pct(const rack_t *fx);
int  rack_fx_param_count(module_type_t t);       // the parameters a chain uses of a module (a filter there has no envelope: Type, Cut, Res)

// Edits. Return false (or RACK_NONE) when impossible: full, or against the rules (ADR-054 for the synth, the chains' for the pads).
// A new module has no cables; `row` is the synth's drawing place (see slot.row), the pads' chain.
bool rack_insert(rack_t *r, int pos, module_type_t type);   // shifts slots >= pos to the right; row 0, no rule checks
bool rack_insert_row(rack_t *r, int pos, int row, module_type_t type);    // the same on `row`, with the rules (rack_can_insert)
bool rack_delete(rack_t *r, int pos);                       // its cables and the targets on it go; the synth: what fed it now feeds where it went
bool rack_set_row(rack_t *r, int slot, int row);            // the pads: to another chain; the synth: where the map draws it
int  rack_insert_slot(rack_t *r, int pos, const rack_slot_t *src, const ms_pattern_t *ms);   // a copy of a module, a new id (see rack.c); its slot or RACK_NONE
int  rack_add(rack_t *r, module_type_t type);               // a module at the end of the order, no cables (its drawing row from its type); its slot
int  rack_append(rack_t *r, module_type_t type);            // the synth: a module at the end of the signal (what went into OUT goes into it, it
                                                            // into OUT; nothing went into OUT: the audio modules whose audio goes nowhere, FM /
                                                            // Strings / Input: their voice); its slot
int  rack_insert_on_cable(rack_t *r, int k, module_type_t type);   // audio cable k (a -> b) becomes a -> new -> b; its slot, RACK_NONE: refused, unchanged
// Insert by a node (the map's menu, the studio's): a new module before or after `end` (a slot, RACK_VOICE, RACK_OUT), in what feeds it
// or what it feeds. Before what takes audio: a processor between it and all that goes into it (a Mixer: into the input its first
// cable takes; none: cabled into it); before OUT: at the end of the signal (rack_append); before a source or a modulator: a modulator on its
// first value. After an audio module or the voice: a processor between it and all it goes to (nothing: cabled from it into OUT). rack_insert_place: that place exists; rack_insert_fits: the
// type is of the kind it takes (and the rack has room for it); rack_insert_by: its slot, RACK_NONE refused (the graph's rules), the
// rack unchanged.
bool rack_insert_place(const rack_t *r, int end, bool after);
bool rack_insert_fits(const rack_t *r, int end, bool after, module_type_t t);
int  rack_insert_by(rack_t *r, int end, bool after, module_type_t t);
// The cables the rows of ADR-041 implied, for patches set up on rows (the tests, the serial `patch` builders): in each of rows 0 and 1
// (Modular) a source adds to the running signal (n sources into one processor at 1 / sqrt(n) each, as the rows summed) and a processor takes it; the rows' ends meet in row M's first processor (FM, Strings,
// Input: the voice), row M runs in order, its end into OUT. Audio modules only; the cables already there stay.
void rack_cables_from_rows(rack_t *r);
// The effects after the voices go (what the old row M held): the audio modules that run once whatever the Para switches say; each
// deleted with its path kept (rack_delete). A Para module stays.
void rack_remove_effects(rack_t *r);

// Scope, Para (ADR-054)
bool rack_is_fx(module_type_t t);                // an FX module
bool rack_type_shared_only(module_type_t t);     // the heavy FX: always run once
bool rack_type_voice_only(module_type_t t);      // follows the key, so per voice only: the sources and the resonator
bool rack_is_processor(module_type_t t);         // an audio module that processes what comes in (not a source)
bool rack_takes_audio(module_type_t t);          // audio cables may come into it: a processor, or the envelope follower
const char *rack_audio_input_name(module_type_t t, int port, char *buf, int n);   // an audio input's name for a screen: "in" / "key", or "in1" .. (more than one)
int  rack_audio_inputs(module_type_t t);         // its audio inputs (a cable's `param`): a Mixer 4, a module that takes audio 1, else 0
bool rack_can_para(const rack_t *r, int slot);   // a synth processor that may carry the Para switch (not a heavy FX: always once)
const char *rack_penv_name(int penv);               // a para_env_t's name ("Legato", "Retrig"): the Env trig setting of a Para module
bool rack_set_para(rack_t *r, int slot, bool on);   // false when refused (a per-voice-only module would take its audio, or no voice bus left)
bool rack_slot_is_shared(const rack_t *r, int slot);   // runs once (see the top of this file); a modulator: where its target runs
bool rack_can_insert(const rack_t *r, int pos, int row, module_type_t t);   // what rack_insert_row checks

// Module type info
const char *rack_type_code(module_type_t t);     // "OC"
const char *rack_type_name(module_type_t t);     // "Oscillator"
bool        rack_is_audio(module_type_t t);      // part of the audio chain
bool        rack_is_modulator(module_type_t t);  // pure modulator type (LFO, MSEQ, ENV)
bool        rack_can_target(module_type_t t);    // has a single target setting (LFO, ENV and OSC; MS has one per lane)
int         rack_param_count(module_type_t t);
const char *rack_param_name(module_type_t t, int p);       // short (<= 4 chars): "Cut"
const char *rack_param_long(module_type_t t, int p);       // "Cutoff"

// The module's own editable parameters (what its pages show), stored in slot.v[].
int         rack_mparam_count(module_type_t t);
const char *rack_mparam_label(module_type_t t, int i);
const char *rack_slot_mparam_label(const rack_slot_t *s, int i);   // the same, as this module shows it (an engine's PW is "Timb")
bool        rack_mparam_adjust(rack_slot_t *s, int i, int dir);                   // true if changed
// Continuous access for knobs (as param_norm in synth_params.h): 0..1 of the range, of the log range for a logarithmic one; not enumerations.
// set_norm rounds to the decimals the parameter shows.
bool        rack_mparam_is_continuous(module_type_t t, int i);
const param_desc_t *rack_mparam_desc(module_type_t t, int i);     // value i's descriptor (its range, default, choices); NULL: none
float       rack_mparam_norm(const rack_slot_t *s, int i);
bool        rack_mparam_set_norm(rack_slot_t *s, int i, float n);
int         rack_sync_index(module_type_t t, int i);             // the Sync value that rules value i (a Rate, a Time); -1: none
int         rack_sync_len(const rack_slot_t *s);                 // the note length its Sync says, as the engine counts them (tempo_sync.h: 1 = 8 bars .. 18 = 1/32T); 0: off
float       rack_sync_beats(const rack_slot_t *s);               // ... in beats (0: off)
float       rack_chorus_hz(const rack_slot_t *s);                // the chorus' speed: its mode's times Rate (0: mode Off)
// Defaults (ADR-046 phase 5): value i, or every value of a module, back to what a new module starts with (the sampler's File, the
// motion sequencer's pool stay). True if one changed.
bool        rack_mparam_reset(rack_slot_t *s, int i);
bool        rack_slot_reset(rack_t *r, int slot);
void        rack_mparam_format(const rack_slot_t *s, int i, char *out, int n);    // "4.0kHz", "Saw"
// The OSC's Wav is a position in a list ordered simple to complex; a generator's own number (the classic waves 0..5, the engines
// OC_FIRST_ENGINE.., the models OC_FIRST_MI..) is what the engine and the previews use. Each entry also has a type, 'A'..'E' (rack.c).
int         rack_wave_id(int wav);     // Wav (position) -> the generator's number
int         rack_wave_pos(int id);     // the generator's number -> Wav
char        rack_wave_class(int wav);  // A one shape, B blends / stacks, C shaped / table-based, D formant / physical / drums, E noise / chaos / stochastic
// What the generator gets for PW / Timbre and Morph (0 .. 1 on the knob): the same, but where it is silent at an end (rack.c osc_ends). For a pulse's width alone: rack_pulse_width.
float       rack_osc_timbre(const rack_slot_t *s);
float       rack_osc_morph(const rack_slot_t *s);
float       rack_pulse_width(float pw);

// Lookup / connections
int  rack_find(const rack_t *r, int id);                   // slot index or RACK_NONE (a module's id; the fixed ends too: RACK_NONE)
int  rack_find_end(const rack_t *r, int id);               // a cable's end: rack_find, or RACK_OUT / RACK_VOICE for RACK_ID_OUT / RACK_ID_VOICE
bool rack_has_signal(const rack_t *r, int slot);           // a sounding source (or the voice) reaches it through the cables (RACK_OUT too)
bool rack_slot_is_mod(const rack_t *r, int slot);          // modulator type, or an OSC that has a target (it is also an audio module)
bool rack_slot_is_audio(const rack_t *r, int slot);        // an audio module (it can have audio cables out)

// What a modulation goes to (a modulator's tgt_id, a CABLE_MOD's `to`, a lane's): a module, or the voice of FM or Strings (RACK_ID_VOICE; ADR-058,
// ADR-059). FM's parameters are VP_*: its pitch, its feedback, each operator's level and ratio; on screen it is seven targets: FM, OP1 ..
// OP6. Strings' are VS_*, for every voice: the oscillators' pitch, detune, pulse width and level, the lowpass's cutoff; two targets: STR, LP.
enum { VP_PITCH, VP_FB, VP_LEVEL1, VP_RATIO1 = VP_LEVEL1 + DX7_OPS, VP_COUNT = VP_RATIO1 + DX7_OPS };
enum { VS_PITCH, VS_DETUNE, VS_PW, VS_LEVEL, VS_CUT, VS_COUNT };
// The voice's boxes on the map (nav_graph.h NAV_OP0 + box): FM's operators; Strings' voices of a key (0..3), its lowpass, its envelope.
enum { STR_BOX_LP = 4, STR_BOX_ENV };
int  rack_voice_box(const rack_t *r, int param);                    // the box a parameter of the voice belongs to, -1: the voice's own
int  rack_voice_param(const rack_t *r, int box);                    // the first parameter of a box (-1: the voice's own), -1: it has none
int  rack_target(const rack_t *r, int id);                          // a slot, RACK_VOICE (FM, Strings), RACK_NONE
const char *rack_target_param(const rack_t *r, int to, int param);  // "Cut", "Lvl"
void rack_target_name(const rack_t *r, int to, int param, char *buf, int n);   // "2 FL", "FM", "OP3", "STR", "LP"
bool rack_target_takes(const rack_t *r, int to);                    // a modulation can go to it (a slot or RACK_VOICE)

// Every modulation of the rack: the first targets and the sequencers' lanes in slot order, then the cables. Their count (<= max).
typedef struct { int8_t from, to; uint8_t param; int8_t cable, lane; } rack_mod_t;   // from a slot to a slot or RACK_VOICE; its cable, its lane, -1
#define RACK_MODS_MAX (RACK_MAX + RACK_CABLES + MS_POOL * MS_LANES)
int  rack_mods(const rack_t *r, rack_mod_t *out, int max);

// Modulator target editing. dir = +1 / -1. Target cycles: none, each other module (FM: then FM, OP1 .. OP6; Strings: STR, LP), none...
void rack_cycle_target(rack_t *r, int slot, int dir);
void rack_cycle_param(rack_t *r, int slot, int dir);
bool rack_set_target(rack_t *r, int slot, int target, int param);   // modulator `slot` drives parameter `param` of slot `target` (or RACK_VOICE; its depth reset); false: refused
bool rack_unlink(rack_t *r, int slot);     // every cable of `slot` gone, both ways: modulation, audio (its chain cables in and out cut); false: none

// The cables (rack_cable_t). A refusal says why in `why` (may be NULL): "4 FL takes no audio", "a loop", ...
// Audio: `from` a slot or RACK_VOICE, `to` a slot or RACK_OUT, `port` the target's input (0, a Mixer's 0..3).
int   rack_audio_ins(const rack_t *r, int slot);                    // audio cables into it, every input (RACK_OUT: into the output)
int   rack_audio_outs(const rack_t *r, int slot);                   // ... out of it (RACK_VOICE: out of the voice)
int   rack_audio_cable(const rack_t *r, int from, int to, int port);   // the audio cable from -> to (that input), or -1
int   rack_mod_targets(const rack_t *r, int slot);                  // a modulator's targets (its first and the cables)
bool  rack_audio_can(const rack_t *r, int from, int to, int port, char *why, int n);
bool  rack_audio_connect(rack_t *r, int from, int to, int port);    // level 1; false: refused (rack_audio_can)
int   rack_audio_port(const rack_t *r, int from, int to);           // the input a new cable from -> to takes: the first with no cable in, else
                                                                    // the first rack_audio_can takes; -1: none (rack_audio_can(.., 0) says why)
bool  rack_cable_cycle_port(rack_t *r, int k, int dir);             // an audio cable moved to the target's next input it can take (a Mixer's
                                                                    // 1..4, wrapping; its level kept); false: no other
bool  rack_mod_can(const rack_t *r, int from, int to, char *why, int n);
bool  rack_mod_connect(rack_t *r, int from, int to, int param);     // its first target if it has none, else a cable (depth: the unit's default)
void  rack_cable_remove(rack_t *r, int k);
void  rack_cable_cycle_param(rack_t *r, int k, int dir);            // a modulation cable's parameter, the next one of its target (its depth reset)
void  rack_target_remove(rack_t *r, int slot);                      // a modulator's first target gone (its next cable, if any, becomes the first)
bool  rack_cable_adjust(rack_t *r, int k, int dir);                 // a level by 0.05, a depth by its unit's step; true if changed
void  rack_cable_format(const rack_t *r, int k, char *out, int n);  // "0.80", "+2.00oct"
bool  rack_audio_reaches(const rack_t *r, int from, int to);        // the audio of `from` gets to `to` through the cables (slots, RACK_VOICE, RACK_OUT)
int   rack_voice_buses(const rack_t *r);                            // the places per-voice audio enters something that runs once (<= RACK_VOICE_BUSES)
// FM, Strings, Input: where their voice goes in, `to` (a slot or RACK_OUT), `port` and `lvl` (the cable's level; may be NULL), up to
// RACK_VOICE_BUSES; their count (0: the Modular type, else at least 1). Its own cables (RACK_VOICE ->); without any, it takes the place
// of the per-voice part, which does not play in these types: where per-voice audio enters something that runs once (where the old row M
// began), so a Modular patch's effects play on it, at level 1; with none of those either, OUT (the voice always sounds).
int   rack_voice_into(const rack_t *r, int *to, int *port, float *lvl);
// The voice's routes made its own cables (when it has none: rack_voice_into's), so that an edit of one keeps the others (ADR-054 step
// 4: the map edits the voice's cables). The sound does not change. false: it had its own, not a voice type, or no room.
bool  rack_voice_own(rack_t *r);
// FM, Strings, Input: the modules of the per-voice part, which does not play there (`part[slot]`): the sources and the resonator that
// run per voice, what they feed per voice, what modulates those first. A module with no cables yet is not of it. All false otherwise.
void  rack_voice_part(const rack_t *r, bool part[RACK_MAX]);

// Motion sequencer lanes (slot must be an MS). A lane's target is a (module, parameter) pair the engine mapper can realise.
ms_pattern_t *rack_ms(rack_t *r, int slot);
const ms_pattern_t *rack_ms_const(const rack_t *r, int slot);
void rack_ms_cycle_target(rack_t *r, int slot, int lane, int dir);                  // none, then every realisable (module, parameter) pair
bool rack_ms_target_ok(module_type_t t, int param);                                 // can a lane drive this parameter?
void rack_ms_target_name(const rack_t *r, const ms_lane_t *l, char *buf, int n);    // "FL1 Cut" or "--"
bool rack_ms_adjust_step(ms_lane_t *l, int step, int dir);                          // value 0..100 in steps of 5 (true = changed)
void rack_ms_toggle_step(ms_lane_t *l, int step);

// Modulation depth in the target's own unit. A modulator's Dpth (and an MS lane's) is a signed value in st (pitch), oct (cutoff, drive) or %
// (level, PW), with a range that suits the target; changing the target resets it to a sensible default of the new unit.
typedef struct { const char *unit; float min, max, step, def; uint8_t decimals; } depth_unit_t;
const depth_unit_t *rack_depth_unit(module_type_t target, int param);      // NULL when the mapper cannot realise that target
const depth_unit_t *rack_target_unit(const rack_t *r, int id, int param);  // ... of a modulation's target (a module's id, RACK_ID_VOICE); never NULL
int rack_mix_param(module_type_t t);        // the target index of a module's Mix (a modulator moves it: the % unit), -1: it has none
int  rack_depth_index(module_type_t modulator);                            // slot.v[] index of the modulator's depth, -1 when it has none
bool rack_depth_adjust(rack_t *r, int slot, int dir);                      // true if changed
void rack_depth_format(const rack_t *r, int slot, char *out, int n);       // "+12st", "1.50oct", "40%"
float rack_depth_norm(const rack_t *r, int slot);                         // its place 0..1 in the unit's range (a bar)
bool rack_ms_depth_adjust(const rack_t *r, int slot, ms_lane_t *l, int dir);
void rack_ms_depth_format(const rack_t *r, ms_lane_t *l, char *out, int n);

// "7 FL" style short name (the module's number, then its type: the numbers of the Studio), and "4 LF > 7 FL Cutoff" description
// (modulators) / full name.
void rack_slot_name(const rack_t *r, int slot, char *buf, int n);
void rack_describe(const rack_t *r, int slot, char *buf, int n);

#ifdef __cplusplus
}
#endif
