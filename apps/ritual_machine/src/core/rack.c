#include "core/rack.h"
#include "core/synth_params.h"
#include "core/fine_step.h"
#include "control/param.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

// A module's own parameter: its descriptor (framework/control/param.h, the Ritual Machine's text style; def: what a new module
// starts with).
typedef param_desc_t mp_t;

// The Wav list, simple to complex (the user's order, 2026-11-16): a Wav value is the position in this list. A generator keeps its own number (OC_FIRST_ENGINE /
// OC_FIRST_MI below: 0..5 the classic waves, 6..26 the OscEngines engines, 27.. the MiModel order of engine/modules/mi_osc.h): wave_id[Wav] is that number,
// rack_wave_id() / rack_wave_pos() convert. wave_class gives each entry its type, for a menu to pick from later:
//   A  one fixed shape               B  blends and simple stacks of basic waves        C  shaped, filtered or table-based, still harmonic
//   D  formant, physical, percussive E  noise with structure, chaos, stochastic
static const char *const wave_names[] = {"Sine", "Tri", "SawDn", "SawUp", "Pulse", "Noise", "Tonew", "SinTri", "SawSq", "Morph", "SqSub", "SawSub", "SubH", "Buzz", "CSaw", "3Sine", "3Tri", "3Sq", "3Saw", "Pulsar", "Chip", "SqSync", "SwSync", "3Ring", "Strng", "SSaw", "ZLP", "ZHP", "ZBP", "ZPk", "Add", "PhDist", "VA", "VAVcf", "Fold", "FM2", "CA", "WTbl", "WLine", "WMap", "Terra", "Terrn", "Toy", "Vowel", "Vosim", "FOF", "Karp", "Kick", "Modal", "Scan", "Wind", "PBass", "PBassS", "BSnare", "PSnare", "PSnrS", "PHat", "PHat2", "Cymbal", "Dust", "FNoise", "Clock", "Twin", "PNoise", "Foley", "Morse", "DigMod", "Byte", "FbFM", "Rossl", "Chaos", "Gendy", "Grain", "Cloud"};
static const uint8_t wave_id[] = {0, 4, 2, 3, 1, 5, 19, 30, 29, 28, 32, 33, 26, 31, 27, 53, 52, 51, 50, 18, 62, 34, 35, 54, 14, 10, 37, 40, 39, 38, 12, 63, 64, 65, 9, 8, 17, 55, 57, 56, 21, 67, 36, 11, 41, 20, 6, 44, 7, 22, 23, 68, 69, 60, 70, 71, 72, 73, 59, 13, 45, 47, 46, 61, 24, 49, 48, 25, 42, 16, 43, 15, 66, 58};
static const char wave_class[] = "AAAAAAABBBBBBBBBBBBBBBBBBBCCCCCCCCCCCCCCCCCDDDDDDDDDDDDDDDDEEEEEEEEEEEEEEE";
static const char *const qual_names[]   = {"Blep", "Mip", "Naive"};
static const char *const filter_names[] = {"Off", "LP", "BP", "HP", "LP24", "Notch", "LP6", "Ladr", "ChLP", "AP"};
static const char *const sat_names[]    = {"Tanh", "Clip", "Fold", "Lofi", "Tube", "Tape", "Diode", "Cheb", "Rect", "Soft", "Fuzz", "Tri", "Cross", "Wrap"};   // Lofi: no curve, only Bits / Rate
static const char *const loop_names[]   = {"File", "Off", "Fwd", "Ping"};
static const char *const dir_names[]    = {"Fwd", "Rev"};
static const char *const track_names[]  = {"Key", "Drum"};
static const char *const trig_names[]   = {"Gate", "Shot"};
static const char *const smode_names[]  = {"On", "Stop"};
static const char *const out_names[]    = {"On", "Mute"};
static const char *const lfo_names[]    = {"Sine", "Tri", "SawDn", "Pulse"};
static const char *const rn_modes[]     = {"Step", "Smth", "Note", "Nois"};
static const char *const rn_pols[]      = {"Bi", "Uni"};
static const char *const sl_modes[]     = {"Exp", "Lin"};
static const char *const ma_ops[]       = {"A+B", "A-B", "AxB", "Min", "Max", "Mean", "|A-B|", "A>B"};
static const char *const fu_fns[]       = {"Abs", "Neg", "1-x", "x^2", "x^3", "Sqrt", "Sign", "Rect+", "Rect-", "Quant", "Floor", "Wrap"};
static const char *const ra_clamps[]    = {"Off", "On"};
static const char *const cp_khps[]      = {"Off", "60Hz", "100Hz", "150Hz", "250Hz", "400Hz"};
static const char *const cp_keys[]      = {"Own", "Dry", "A", "B", "C"};
int rack_comp_keyhp(int choice) { static const int hz[CP_KEYHPS] = {0, 60, 100, 150, 250, 400}; return hz[choice >= 0 && choice < CP_KEYHPS ? choice : 0]; }
static const char *const qn_scales[]    = {"Chrom", "Major", "Minor", "Dorian", "Phryg", "Lydia", "Mixol", "Locr", "HarmM", "MelM", "MajP", "MinP", "Blues", "Whole"};   // = scl_scale (control/scale.h), Off first as Chrom
static const char *const qn_roots[]     = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const qn_modes[]     = {"Near", "Down", "Up"};
static const char *const qn_spans[]     = {"Auto", "12st", "24st", "36st", "48st", "96st"};
int rack_quant_span(int choice) { static const int s[QN_SPANS] = {0, 12, 24, 36, 48, 96}; return s[choice >= 0 && choice < QN_SPANS ? choice : 0]; }
static const char *const nf_ctrs[]      = {"C1", "C2", "C3", "C4", "C5", "C6", "C7"};
static const char *const hml_names[]    = {"Hi", "Mid", "Lo"};
static const char *const clip_names[]   = {"Hard", "Soft", "Room"};
static const char *const psnap_names[] = {"Off", "Semi"};
static const char *const hl_names[]     = {"Hi", "Lo"};
static const char *const mst_names[]    = {"Mono", "Stereo"};

static const char *const off_on[]     = {"Off", "On"};
// Sync: the note lengths, from the longest (engine/core/tempo_sync.h's order: number k is its k; the delay's list starts at 1/2). D: dotted, T: triplet.
#define SYNCS 18
#define DL_SYNCS 13
static const char *const sync_names[SYNCS + 1]       = {"Off", "8 bars", "4 bars", "2 bars", "1 bar", "1/2D", "1/2", "1/4D", "1/2T", "1/4", "1/8D", "1/4T", "1/8", "1/16D", "1/8T", "1/16", "1/16T", "1/32", "1/32T"};
static const char *const dl_sync_names[DL_SYNCS + 1] = {"Off", "1/2", "1/4D", "1/2T", "1/4", "1/8D", "1/4T", "1/8", "1/16D", "1/8T", "1/16", "1/16T", "1/32", "1/32T"};
#define SYNC_MP {"Sync", 0, SYNCS, 0, "", PARAM_ENUM, sync_names, 1, 0, PARAM_TEXT_FIXED}

static const mp_t osc_mp[] = {
    [MP_OC_WAVE]   = {"Wav", 0, OC_WAVE_COUNT - 1, 2, "", PARAM_ENUM, wave_names, 1, 0, PARAM_TEXT_FIXED},
    [MP_OC_PW]     = {"PW", 0, 1, 0.5f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_OC_LEVEL]  = {"Lvl", 0, 1, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_OC_COARSE] = {"Crs", -24, 24, 0, "st", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},
    [MP_OC_FINE]   = {"Fine", -50, 50, 0, "ct", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},
    [MP_OC_MUTE]   = {"Out", 0, 1, 0, "", PARAM_ENUM, out_names, 1, 0, PARAM_TEXT_FIXED},       // with a target: Mute silences the chain output, not the modulation
    [MP_OC_DEPTH]  = {"Dpth", 0, 2, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},            // with a target: modulation depth (in the target's unit, see rack_depth_*)
    [MP_OC_MORPH]  = {"Mrph", 0, 1, 0.5f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},         // engines only
    [MP_OC_QUAL]   = {"Q", 0, 2, 0, "", PARAM_ENUM, qual_names, 1, 0, PARAM_TEXT_FIXED},     // Saw / Pulse / Tri and Strng: PolyBLEP, mipmap table, naive
    [MP_OC_HARM]   = {"Harm", 0, 1, 0.5f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},         // MI models: Plaits' harmonics (Braids ignores it)
    [MP_OC_PSNAP]  = {"Qnt", 0, 1, 0, "", PARAM_ENUM, psnap_names, 1, 0, PARAM_TEXT_FIXED},         // a modulator on Pit: Off = between the semitones, Semi = in whole semitones         // MI models: Plaits' harmonics (Braids ignores it)
};
_Static_assert(sizeof wave_names / sizeof wave_names[0] == OC_WAVE_COUNT, "wave_names: one name per Wav value (rack.h OC_WAVE_COUNT)");
_Static_assert(sizeof wave_id / sizeof wave_id[0] == OC_WAVE_COUNT && sizeof wave_class == OC_WAVE_COUNT + 1, "wave_id, wave_class: one each per Wav value");

int rack_wave_id(int wav) { return wave_id[wav < 0 ? 0 : (wav >= OC_WAVE_COUNT ? OC_WAVE_COUNT - 1 : wav)]; }
// Timbre (PW) and Morph run 0 .. 1; a few generators are silent, or nearly, at an end of that. `lo` / `hi`: what 0 and 1 give there, the values
// between the knees untouched (so a sound of before keeps its own). Measured over C2 / C4 / C6 (tests/engine/test_osc_ends.cpp).
typedef struct { uint8_t gen, morph; float lo, lo_knee, hi_knee, hi; } osc_ends_t;
static const osc_ends_t osc_ends[] = {
    {1, 0, 1 / 32.0f, 0.05f, 0.95f, 31 / 32.0f},      // Pulse: no width, no wave
    {47, 0, 0, 0, 0.8f, 0.9f},                         // Clock: drops out near the top
    {21, 0, 0.03f, 0.05f, 1, 1},                       // Terra: the orbit's radius, a point at 0
    {23, 0, 0.58f, 1, 1, 1},                           // Wind: the breath, the reed does not speak below this (its whole range moves)
    {23, 1, 0.25f, 1, 1, 1},                           // Wind: the bore's brightness, too dull for the high notes
    {66, 1, 0.1f, 0.2f, 0.8f, 0.9f},                   // Grain: the formants leave what is heard at both ends
    {61, 0, 0.04f, 0.05f, 1, 1},                       // PNoise: its clock slows until the high notes fade
};
static float osc_end_map(int gen, int morph, float v) {
    v = v < 0 ? 0 : v > 1 ? 1 : v;
    for (size_t i = 0; i < sizeof osc_ends / sizeof osc_ends[0]; i++) {
        const osc_ends_t *e = &osc_ends[i];
        if (e->gen != gen || e->morph != morph) continue;
        if (v < e->lo_knee) return e->lo + v * (e->lo_knee - e->lo) / e->lo_knee;
        if (v > e->hi_knee) return e->hi_knee + (v - e->hi_knee) * (e->hi - e->hi_knee) / (1 - e->hi_knee);
        return v;
    }
    return v;
}
float rack_pulse_width(float pw) { return osc_end_map(1, 0, pw); }
float rack_osc_timbre(const rack_slot_t *s) { return osc_end_map(rack_wave_id((int)s->v[MP_OC_WAVE]), 0, s->v[MP_OC_PW]); }
float rack_osc_morph(const rack_slot_t *s) { return osc_end_map(rack_wave_id((int)s->v[MP_OC_WAVE]), 1, s->v[MP_OC_MORPH]); }

int rack_wave_pos(int id) { for (int i = 0; i < OC_WAVE_COUNT; i++) if (wave_id[i] == id) return i; return 0; }
char rack_wave_class(int wav) { return wave_class[wav < 0 ? 0 : (wav >= OC_WAVE_COUNT ? OC_WAVE_COUNT - 1 : wav)]; }
static const mp_t flt_mp[] = {
    [MP_FL_TYPE]   = {"Typ", 0, FILT_COUNT - 1, 1, "", PARAM_ENUM, filter_names, 1, 0, PARAM_TEXT_FIXED},
    [MP_FL_CUT]    = {"Cut", 20, 18000, 4000, "Hz", PARAM_LOG, NULL, 1.12f, 0, PARAM_TEXT_FIXED},
    [MP_FL_RES]    = {"Res", 0.5f, 10, 0.7f, "", PARAM_LIN, NULL, 0.1f, 1, PARAM_TEXT_FIXED},
    [MP_FL_ENVAMT] = {"Env", 0, 8, 0, "", PARAM_LIN, NULL, 0.25f, 2, PARAM_TEXT_FIXED},
    [MP_FL_A]      = {"Atk", 1, 5000, 5, "ms", PARAM_LOG, NULL, 1.2f, 0, PARAM_TEXT_FIXED},
    [MP_FL_D]      = {"Dec", 1, 5000, 300, "ms", PARAM_LOG, NULL, 1.2f, 0, PARAM_TEXT_FIXED},
    [MP_FL_S]      = {"Sus", 0, 1, 0, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_FL_R]      = {"Rel", 1, 5000, 200, "ms", PARAM_LOG, NULL, 1.2f, 0, PARAM_TEXT_FIXED},
    [MP_FL_ACV]    = {"ACv", -100, 100, 55, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
    [MP_FL_DCV]    = {"DCv", -100, 100, 60, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
    [MP_FL_RCV]    = {"RCv", -100, 100, 60, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
    [MP_FL_FMQ]    = {"FMq", 0, 2, 0, "", PARAM_ENUM, hml_names, 1, 0, PARAM_TEXT_FIXED},     // audio-rate cutoff FM: exact, or cheaper (a quality trade)
    [MP_FL_CLIP]   = {"Clip", 0, 2, 0, "", PARAM_ENUM, clip_names, 1, 0, PARAM_TEXT_FIXED},   // above full scale: cut off, a soft knee, or the input turned down as Res goes up
};
static const mp_t sat_mp[] = {
    [MP_SA_MODE]  = {"Mod", 0, 13, 1, "", PARAM_ENUM, sat_names, 1, 0, PARAM_TEXT_FIXED},
    [MP_SA_DRIVE] = {"Drv", -12, 36, 12, "dB", PARAM_LIN, NULL, 1, 1, PARAM_TEXT_FIXED, 0.1f},     // the gain in
    [MP_SA_MIX]   = {"Mix", 0, 1, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_SA_OUT]   = {"Out", -24, 12, 0, "dB", PARAM_LIN, NULL, 1, 1, PARAM_TEXT_FIXED, 0.1f},      // the gain on the wet signal
    [MP_SA_BITS]  = {"Bits", 1, 16, 16, "", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED},             // 16: off
    [MP_SA_RATE]  = {"Rate", 100, 48000, 48000, "Hz", PARAM_LOG, NULL, 1.12f, 0, PARAM_TEXT_FIXED},  // the sample-and-hold's rate; 48 kHz: off
    [MP_SA_AUTO]  = {"Auto", 0, 1, 0, "", PARAM_ENUM, off_on, 1, 0, PARAM_TEXT_FIXED},           // the wet level brought back to the input's, by the curve and Drv
};
static const mp_t lfo_mp[] = {
    [MP_LF_SHAPE] = {"Shp", 0, 3, 0, "", PARAM_ENUM, lfo_names, 1, 0, PARAM_TEXT_FIXED},
    [MP_LF_RATE]  = {"Rate", 0.05f, 30, 4, "Hz", PARAM_LOG, NULL, 1.2f, 2, PARAM_TEXT_FIXED},
    [MP_LF_DEPTH] = {"Dpth", 0, 2, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_LF_SYNC]  = SYNC_MP,
};
static const mp_t rs_mp[] = {
    [MP_RS_TUNE] = {"Crs", -24, 24, 0, "st", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},
    [MP_RS_FB]   = {"Fb", -95, 95, 80, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
    [MP_RS_DAMP] = {"Dmp", 200, 18000, 8000, "Hz", PARAM_LOG, NULL, 1.25f, 0, PARAM_TEXT_FIXED},
    [MP_RS_INT]  = {"Int", 0, 24, 0, "st", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},
    [MP_RS_MIX]  = {"Mix", 0, 1, 0.5f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
};
static const mp_t env_mp[] = {
    [MP_EN_A]     = {"Atk", 1, 5000, 5, "ms", PARAM_LOG, NULL, 1.2f, 0, PARAM_TEXT_FIXED},
    [MP_EN_D]     = {"Dec", 1, 5000, 300, "ms", PARAM_LOG, NULL, 1.2f, 0, PARAM_TEXT_FIXED},
    [MP_EN_S]     = {"Sus", 0, 1, 0, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_EN_DEPTH] = {"Dpth", 0, 2, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_EN_R]     = {"Rel", 1, 5000, 200, "ms", PARAM_LOG, NULL, 1.2f, 0, PARAM_TEXT_FIXED},
    [MP_EN_HOLD]  = {"Hld", 0, 2000, 0, "ms", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
    [MP_EN_START] = {"Str", 0, 1, 0, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_EN_ACV]   = {"ACv", -100, 100, 55, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
    [MP_EN_DCV]   = {"DCv", -100, 100, 60, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
    [MP_EN_RCV]   = {"RCv", -100, 100, 60, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
};
static const mp_t eg_mp[] = {            // labels are generic: the EG pages show the selected point (see ui_pages.c / ui_input.c)
    [0]  = {"T1", 0, 2000, 1, "ms", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},   [1]  = {"L1", 0, 100, 100, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED}, [2]  = {"C1", -100, 100, 0, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
    [3]  = {"T2", 0, 2000, 100, "ms", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED}, [4]  = {"L2", 0, 100, 20, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},  [5]  = {"C2", -100, 100, 60, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
    [6]  = {"T3", 0, 2000, 0, "ms", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},   [7]  = {"L3", 0, 100, 0, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},   [8]  = {"C3", -100, 100, 60, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
    [9]  = {"T4", 0, 2000, 0, "ms", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},   [10] = {"L4", 0, 100, 0, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},   [11] = {"C4", -100, 100, 60, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
    [MP_EG_SUS]   = {"Sus", 1, 4, 2, "", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},
    [MP_EG_REL]   = {"Rel", 1, 5000, 200, "ms", PARAM_LOG, NULL, 1.2f, 0, PARAM_TEXT_FIXED},
    [MP_EG_RCV]   = {"RCv", -100, 100, 60, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
    [MP_EG_ONE]   = {"Trig", 0, 1, 0, "", PARAM_ENUM, trig_names, 1, 0, PARAM_TEXT_FIXED},
    [MP_EG_DEPTH] = {"Dpth", 0, 2, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
};

static const mp_t sm_mp[] = {
    [MP_SM_FILE]   = {"File", 0, 32, 0, "", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},                  // shown by name (ui_draw.c); 0 = none
    [MP_SM_LEVEL]  = {"Lvl", 0, 1, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_SM_COARSE] = {"Crs", -24, 24, 0, "st", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},
    [MP_SM_FINE]   = {"Fine", -50, 50, 0, "ct", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},
    [MP_SM_LOOP]   = {"Loop", 0, 3, 0, "", PARAM_ENUM, loop_names, 1, 0, PARAM_TEXT_FIXED},
    [MP_SM_REV]    = {"Dir", 0, 1, 0, "", PARAM_ENUM, dir_names, 1, 0, PARAM_TEXT_FIXED},
    [MP_SM_START]  = {"Start", 0, 5000, 0, "ms", PARAM_LIN, NULL, 10, 0, PARAM_TEXT_FIXED},
    [MP_SM_TRACK]  = {"Trk", 0, 1, 0, "", PARAM_ENUM, track_names, 1, 0, PARAM_TEXT_FIXED},
    [MP_SM_SLICE]  = {"Slc", 0, 16, 0, "", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},                  // 0 = all
    [MP_SM_SMODE]  = {"Mode", 0, 1, 0, "", PARAM_ENUM, smode_names, 1, 0, PARAM_TEXT_FIXED},
};

// FX modules (ADR-040 / 041): the ranges of the former FX rack, in the rack's units (0..1 for %, Hz, ms, dB).
static const char *const tr_shapes[]  = {"Sine", "Tri", "Square"};
static const char *const tr_modes[]   = {"Trem", "Pan"};
static const char *const rg_modes[]   = {"Ring", "Up", "Down"};
static const char *const ch_modes[]   = {"Off", "I", "II", "I+II"};
static const char *const sp_modes[]   = {"Thru", "Freeze", "Gate", "Robot", "Whisp", "Pitch"};
static const char *const cb_names[]   = {"1x12", "4x12", "Bright", "Dark", "Acoust", "Violin", "Drum", "Phone"};
static const char *const gl_modes[]   = {"Rept", "Rev", "Stop"};
static const char *const lp_modes[]   = {"Clear", "Rec", "Play", "Dub"};
static const char *const lp_lens[]    = {"1/2 bar", "1 bar", "2 bars", "4 bars"};
static const char *const gl_divs[]    = {"1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T", "1/64"};   // (engine GLITCH_DIVS)

static const mp_t tr_mp[] = {
    [MP_TR_RATE]  = {"Rate", 0.05f, 20, 4, "Hz", PARAM_LOG, NULL, 1.2f, 2, PARAM_TEXT_FIXED},
    [MP_TR_DEPTH] = {"Dpth", 0, 1, 0.6f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_TR_SHAPE] = {"Shp", 0, 2, 0, "", PARAM_ENUM, tr_shapes, 1, 0, PARAM_TEXT_FIXED},
    [MP_TR_MODE]  = {"Mode", 0, 1, 0, "", PARAM_ENUM, tr_modes, 1, 0, PARAM_TEXT_FIXED},
    [MP_TR_SYNC]  = SYNC_MP,
};
static const mp_t eq_mp[] = {
    [MP_EQ_LOW]  = {"Low", -15, 15, 0, "dB", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},
    [MP_EQ_MID]  = {"Mid", -15, 15, 0, "dB", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},
    [MP_EQ_MIDF] = {"MidF", 65, 8400, 1000, "Hz", PARAM_LOG, NULL, 1.12f, 0, PARAM_TEXT_FIXED},
    [MP_EQ_HIGH] = {"High", -15, 15, 0, "dB", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},
};
static const mp_t rg_mp[] = {
    [MP_RG_MODE] = {"Mode", 0, 2, 0, "", PARAM_ENUM, rg_modes, 1, 0, PARAM_TEXT_FIXED},
    [MP_RG_FREQ] = {"Freq", 1, 5000, 440, "Hz", PARAM_LOG, NULL, 1.12f, 0, PARAM_TEXT_FIXED},
    [MP_RG_MIX]  = {"Mix", 0, 1, 0.5f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
};
static const mp_t ph_mp[] = {
    [MP_PH_RATE]  = {"Rate", 0.05f, 20, 0.4f, "Hz", PARAM_LOG, NULL, 1.2f, 2, PARAM_TEXT_FIXED},
    [MP_PH_DEPTH] = {"Dpth", 0, 1, 0.6f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_PH_FB]    = {"Fb", -95, 95, 40, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
    [MP_PH_MIX]   = {"Mix", 0, 1, 0.5f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_PH_SYNC]  = SYNC_MP,
};
static const mp_t fg_mp[] = {
    [MP_PH_RATE]  = {"Rate", 0.05f, 20, 0.3f, "Hz", PARAM_LOG, NULL, 1.2f, 2, PARAM_TEXT_FIXED},
    [MP_PH_DEPTH] = {"Dpth", 0, 1, 0.6f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_PH_FB]    = {"Fb", -95, 95, 40, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
    [MP_PH_MIX]   = {"Mix", 0, 1, 0.6f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_PH_SYNC]  = SYNC_MP,
};
static const mp_t cp_mp[] = {
    [MP_CP_THR]   = {"Thr", -60, 0, -18, "dB", PARAM_LIN, NULL, 2, 0, PARAM_TEXT_FIXED},
    [MP_CP_RATIO] = {"Rat", 1, 20, 4, "", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},
    [MP_CP_REL]   = {"Rel", 10, 1000, 150, "ms", PARAM_LOG, NULL, 1.2f, 0, PARAM_TEXT_FIXED},
    [MP_CP_GAIN]  = {"Gain", 0, 24, 0, "dB", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},
    [MP_CP_KHP]   = {"KeyHP", 0, CP_KEYHPS - 1, 0, "", PARAM_ENUM, cp_khps, 1, 0, PARAM_TEXT_FIXED},                 // behind the cog: the key's high-pass
    [MP_CP_KEY]   = {"Key", 0, CP_KEYS - 1, 0, "", PARAM_ENUM, cp_keys, 1, 0, PARAM_TEXT_FIXED},                      // Pads FX chains only: where the key comes from
};
static const mp_t sc_mp[] = {
    [MP_SC_CYC] = {"Cyc", 1, 4, 2, "", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},     // (the picture only: the sound passes untouched)
};
static const mp_t lp_mp[] = {
    [MP_LP_MODE] = {"Mode", 0, 3, 0, "", PARAM_ENUM, lp_modes, 1, 0, PARAM_TEXT_FIXED},
    [MP_LP_LEN]  = {"Len", 0, 3, 1, "", PARAM_ENUM, lp_lens, 1, 0, PARAM_TEXT_FIXED},
    [MP_LP_LVL]  = {"Lvl", 0, 1, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_LP_FB]   = {"Fb", 0, 1, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
};
static const char *const ts_speeds[]    = {"Fast", "Mid", "Slow"};
static const mp_t ts_mp[] = {
    [MP_TS_ATK] = {"Atk", -100, 100, 0, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
    [MP_TS_SUS] = {"Sus", -100, 100, 0, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
    [MP_TS_SPD] = {"Spd", 0, 2, 1, "", PARAM_ENUM, ts_speeds, 1, 0, PARAM_TEXT_FIXED},
    [MP_TS_OUT] = {"Out", -12, 12, 0, "dB", PARAM_LIN, NULL, 0.5f, 1, PARAM_TEXT_FIXED},
};
static const mp_t lm_mp[] = {
    [MP_LM_DRIVE] = {"Drv", 0, 24, 6, "dB", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},
    [MP_LM_CEIL]  = {"Ceil", -12, 0, -1, "dB", PARAM_LIN, NULL, 0.5f, 1, PARAM_TEXT_FIXED},
    [MP_LM_REL]   = {"Rel", 10, 1000, 100, "ms", PARAM_LOG, NULL, 1.2f, 0, PARAM_TEXT_FIXED},
};
static const mp_t dl_mp[] = {
    [MP_DL_TIME] = {"Time", 20, 1000, 350, "ms", PARAM_LIN, NULL, 10, 0, PARAM_TEXT_FIXED},
    [MP_DL_FB]   = {"Fb", 0, 0.95f, 0.4f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_DL_MIX]  = {"Mix", 0, 1, 0.3f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_DL_PONG] = {"Pong", 0, 1, 0, "", PARAM_ENUM, off_on, 1, 0, PARAM_TEXT_FIXED},
    [MP_DL_SYNC] = {"Sync", 0, DL_SYNCS, 0, "", PARAM_ENUM, dl_sync_names, 1, 0, PARAM_TEXT_FIXED},     // (the line is 1 s: from 1/2, and a length too long for it at a slow tempo is halved)
};
static const mp_t rv_mp[] = {
    [MP_RV_MIX]  = {"Mix", 0, 1, 0.3f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_RV_DEC]  = {"Dec", 0, 0.98f, 0.6f, "", PARAM_LIN, NULL, 0.02f, 2, PARAM_TEXT_FIXED},
    [MP_RV_SIZE] = {"Size", 0, 1, 0.6f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_RV_DAMP] = {"Damp", 0, 1, 0.5f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_RV_QUAL] = {"Qual", 0, 1, 0, "", PARAM_ENUM, hl_names, 1, 0, PARAM_TEXT_FIXED},       // Lo: the tank at half the rate, about half the cost
    [MP_RV_OUT]  = {"Out", 0, 1, 0, "", PARAM_ENUM, mst_names, 1, 0, PARAM_TEXT_FIXED},       // Stereo: both sides' taps, about half again of the tank's output cost
};
static const mp_t ch_mp[] = {
    [MP_CH_MODE] = {"Mode", 0, 3, 1, "", PARAM_ENUM, ch_modes, 1, 0, PARAM_TEXT_FIXED},
    [MP_CH_MIX]  = {"Mix", 0, 1, 0.75f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_CH_RATE] = {"Rate", 0.1f, 10, 1, "", PARAM_LOG, NULL, 1.12f, 2, PARAM_TEXT_FIXED},          // x the mode's speed (shown in Hz too: rack_mparam_format)
    [MP_CH_DEPTH] = {"Dpth", 0, 165, 100, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},            // of the mode's depth
};
static const mp_t sp_mp[] = {
    [MP_SP_MODE]  = {"Mode", 0, 5, 0, "", PARAM_ENUM, sp_modes, 1, 0, PARAM_TEXT_FIXED},
    [MP_SP_SHIFT] = {"Shft", -24, 24, 0, "st", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},
    [MP_SP_AMT]   = {"Amt", 0, 1, 0.12f, "", PARAM_LIN, NULL, 0.01f, 2, PARAM_TEXT_FIXED},
    [MP_SP_MIX]   = {"Mix", 0, 1, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_SP_HOLD]  = {"Hold", 0, 1, 0, "", PARAM_ENUM, off_on, 1, 0, PARAM_TEXT_FIXED},
    [MP_SP_LO]    = {"Lo", 20, 20000, 20, "Hz", PARAM_LOG, NULL, 1.12f, 0, PARAM_TEXT_FIXED},
    [MP_SP_HI]    = {"Hi", 20, 20000, 20000, "Hz", PARAM_LOG, NULL, 1.12f, 0, PARAM_TEXT_FIXED},
};
static const mp_t cb_mp[] = {
    [MP_CB_IR]    = {"IR", 0, 7, 0, "", PARAM_ENUM, cb_names, 1, 0, PARAM_TEXT_FIXED},
    [MP_CB_LEN]   = {"Len", 64, 512, 256, "", PARAM_LIN, NULL, 32, 0, PARAM_TEXT_FIXED},
    [MP_CB_MIX]   = {"Mix", 0, 1, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_CB_LEVEL] = {"Lvl", 0, 1, 0.5f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
};
static const mp_t es_mp[] = {
    [MP_ES_RATE]  = {"Rate", 0.05f, 5, 0.6f, "Hz", PARAM_LOG, NULL, 1.2f, 2, PARAM_TEXT_FIXED},
    [MP_ES_DEPTH] = {"Dpth", 0, 1, 0.7f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_ES_SHIM]  = {"Shim", 0, 1, 0.35f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_ES_MIX]   = {"Mix", 0, 1, 0.7f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
};
static const mp_t hd_mp[] = {
    [MP_HD_MIX]  = {"Mix", 0, 1, 0.3f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_HD_DEC]  = {"Dec", 0.1f, 30, 2.5f, "s", PARAM_LOG, NULL, 1.12f, 1, PARAM_TEXT_FIXED},
    [MP_HD_SIZE] = {"Size", 0, 1, 0.7f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_HD_DAMP] = {"Damp", 0, 1, 0.4f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_HD_DIFF] = {"Diff", 0, 1, 0.8f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_HD_MOD]  = {"Mod", 0, 1, 0.3f, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
};
static const char *const ef_modes[] = {"Env", "Gate"};      // Gate: a comparator, the level after Gain against Thr (a hysteresis of 30 %)
static const mp_t ef_mp[] = {
    [MP_EF_ATK]   = {"Atk", 1, 500, 5, "ms", PARAM_LOG, NULL, 1.2f, 0, PARAM_TEXT_FIXED},
    [MP_EF_REL]   = {"Rel", 10, 5000, 150, "ms", PARAM_LOG, NULL, 1.2f, 0, PARAM_TEXT_FIXED},
    [MP_EF_GAIN]  = {"Gain", 0.25f, 8, 1, "x", PARAM_LOG, NULL, 1.12f, 2, PARAM_TEXT_FIXED},
    [MP_EF_DEPTH] = {"Dpth", 0, 2, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_EF_MODE]  = {"Mode", 0, 1, 0, "", PARAM_ENUM, ef_modes, 1, 0, PARAM_TEXT_FIXED},
    [MP_EF_THR]   = {"Thr", 0.02f, 1, 0.25f, "", PARAM_LIN, NULL, 0.02f, 2, PARAM_TEXT_FIXED},
};
static const mp_t gn_mp[] = {
    [MP_GN_LVL]  = {"Lvl", 0, 1, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_GN_GAIN] = {"Gain", -24, 24, 0, "dB", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},
};
static const mp_t gl_mp[] = {
    [MP_GL_MODE] = {"Mode", 0, 2, 0, "", PARAM_ENUM, gl_modes, 1, 0, PARAM_TEXT_FIXED},
    [MP_GL_ACT]  = {"Act", 0, 1, 0, "", PARAM_LIN, NULL, 1, 0, PARAM_TEXT_FIXED},          // a bar (a macro, Learn, the map's knobs): on from 0.5
    [MP_GL_DIV]  = {"Div", 0, 9, 5, "", PARAM_ENUM, gl_divs, 1, 0, PARAM_TEXT_FIXED},
    [MP_GL_MIX]  = {"Mix", 0, 1, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_GL_DEC]  = {"Dec", 0, 1, 0, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
};
static const mp_t vel_mp[] = {
    [MP_VL_DEPTH] = {"Dpth", 0, 2, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
};
static const mp_t nf_mp[] = {
    [MP_NF_CTR]   = {"Ctr", 1, 7, 4, "", PARAM_INT, nf_ctrs, 1, 0, PARAM_TEXT_FIXED},                // the key where it is 0 (C4 = middle C; labels from C1)
    [MP_NF_SPAN]  = {"Span", 1, 8, 4, "oct", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED},              // the octaves over which Dpth is reached
    [MP_NF_DEPTH] = {"Dpth", 0, 2, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
};
static const mp_t rn_mp[] = {
    [MP_RN_MODE]  = {"Mode", 0, 3, 0, "", PARAM_ENUM, rn_modes, 1, 0, PARAM_TEXT_FIXED},
    [MP_RN_RATE]  = {"Rate", 0.05f, 30, 4, "Hz", PARAM_LOG, NULL, 1.2f, 2, PARAM_TEXT_FIXED},
    [MP_RN_SLEW]  = {"Slew", 0, 1000, 0, "ms", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},           // 0: off
    [MP_RN_POL]   = {"Pol", 0, 1, 0, "", PARAM_ENUM, rn_pols, 1, 0, PARAM_TEXT_FIXED},
    [MP_RN_DEPTH] = {"Dpth", 0, 2, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_RN_SYNC]  = SYNC_MP,
};
static const mp_t sl_mp[] = {
    [MP_SL_RISE]  = {"Rise", 0.1f, 10000, 50, "ms", PARAM_LOG, NULL, 1.2f, 1, PARAM_TEXT_FIXED},
    [MP_SL_FALL]  = {"Fall", 0.1f, 10000, 50, "ms", PARAM_LOG, NULL, 1.2f, 1, PARAM_TEXT_FIXED},
    [MP_SL_MODE]  = {"Mode", 0, 1, 0, "", PARAM_ENUM, sl_modes, 1, 0, PARAM_TEXT_FIXED},
    [MP_SL_DEPTH] = {"Dpth", 0, 2, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
};
static const mp_t ma_mp[] = {
    [MP_MA_OP]    = {"Op", 0, 7, 0, "", PARAM_ENUM, ma_ops, 1, 0, PARAM_TEXT_FIXED},
    [MP_MA_A]     = {"A", -2, 2, 0, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},         // the input's base: what it is with nothing aimed at it
    [MP_MA_B]     = {"B", -2, 2, 0, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_MA_DEPTH] = {"Dpth", 0, 2, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
};
static const mp_t fu_mp[] = {
    [MP_FU_FN]    = {"Fn", 0, 11, 0, "", PARAM_ENUM, fu_fns, 1, 0, PARAM_TEXT_FIXED},
    [MP_FU_STEPS] = {"Stp", 1, 48, 12, "", PARAM_INT, NULL, 1, 0, PARAM_TEXT_FIXED},          // Quant / Floor: the divisions of a unit (12: semitones of an octave)
    [MP_FU_DEPTH] = {"Dpth", 0, 2, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
};
static const mp_t ra_mp[] = {
    [MP_RA_INLO]  = {"InLo", -2, 2, -1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_RA_INHI]  = {"InHi", -2, 2, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_RA_OUTLO] = {"OutLo", -1, 1, 0, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_RA_OUTHI] = {"OutHi", -1, 1, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_RA_CURVE] = {"Crv", -100, 100, 0, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
    [MP_RA_CLAMP] = {"Clmp", 0, 1, 1, "", PARAM_ENUM, ra_clamps, 1, 0, PARAM_TEXT_FIXED},
    [MP_RA_DEPTH] = {"Dpth", 0, 2, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
};
static const mp_t qn_mp[] = {
    [MP_QN_SCALE] = {"Scl", 0, 13, 1, "", PARAM_ENUM, qn_scales, 1, 0, PARAM_TEXT_FIXED},          // scl_scale (control/scale.h) 0..13; the default: Major
    [MP_QN_ROOT]  = {"Root", 0, 11, 0, "", PARAM_ENUM, qn_roots, 1, 0, PARAM_TEXT_FIXED},
    [MP_QN_MODE]  = {"Mode", 0, 2, 0, "", PARAM_ENUM, qn_modes, 1, 0, PARAM_TEXT_FIXED},
    [MP_QN_SPAN]  = {"Span", 0, QN_SPANS - 1, 0, "", PARAM_ENUM, qn_spans, 1, 0, PARAM_TEXT_FIXED},
    [MP_QN_DEPTH] = {"Dpth", 0, 2, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
};
static const mp_t mx_mp[] = {
    [MP_MX_L1] = {"L1", 0, 1, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED}, [MP_MX_L2] = {"L2", 0, 1, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_MX_L3] = {"L3", 0, 1, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED}, [MP_MX_L4] = {"L4", 0, 1, 1, "", PARAM_LIN, NULL, 0.05f, 2, PARAM_TEXT_FIXED},
    [MP_MX_P1] = {"P1", -100, 100, 0, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED}, [MP_MX_P2] = {"P2", -100, 100, 0, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
    [MP_MX_P3] = {"P3", -100, 100, 0, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED}, [MP_MX_P4] = {"P4", -100, 100, 0, "%", PARAM_LIN, NULL, 5, 0, PARAM_TEXT_FIXED},
};
#define NMP(a) ((int)(sizeof a / sizeof a[0]))

typedef struct {
    const char *code, *name;
    bool audio, modulator;
    int nparams;
    const char *pshort[5], *plong[5];   // modulation targets (see rack_param_name)
    const mp_t *mp; int nmp;            // module's own parameters
} type_info_t;

static const type_info_t info[MOD_TYPE_COUNT] = {
    [MOD_OSC]    = {"OC", "Oscillator", true,  false, 5, {"Pit", "Lvl", "PW", "Mrph", "Fine"},   {"Pitch", "Level", "Pulse width", "Morph", "Fine tune"}, osc_mp, (int)(sizeof osc_mp / sizeof osc_mp[0])},
    [MOD_FILTER] = {"FL", "Filter",     true,  false, 2, {"Cut", "Res"},         {"Cutoff", "Resonance"}, flt_mp, NMP(flt_mp)},
    [MOD_SAT]    = {"SA", "Saturation", true,  false, 2, {"Drv", "Mix"},         {"Drive", "Mix"}, sat_mp, NMP(sat_mp)},
    [MOD_LFO]    = {"LF", "LFO",        false, true,  2, {"Rate", "Dpth"},       {"Rate", "Depth"}, lfo_mp, NMP(lfo_mp)},
    [MOD_MSEQ]   = {"MS", "Motion Seq", false, true,  1, {"Dpth"},              {"Depth"}, NULL, 0},
    [MOD_ENV]    = {"EN", "Envelope",   false, true,  1, {"Dpth"},              {"Depth"}, env_mp, 10},
    [MOD_SAMPLER]= {"SM", "Sampler",    true,  false, 1, {"Pit"},               {"Pitch"}, sm_mp, 10},
    [MOD_COMB]   = {"RS", "Resonator",  true,  false, 1, {"Mix"},               {"Mix"}, rs_mp, 5},
    [MOD_EG]     = {"EG", "Multi Env",  false, true,  1, {"Dpth"},              {"Depth"}, eg_mp, 17},
    // ADR-040 / 041. Codes differ from the old FX rack's where those mean another rack module (FL, RS, EN): FG, RG, ES.
    [MOD_TREM]     = {"TR", "Trem / Pan",  true, false, 1, {"Dpth"},        {"Depth"}, tr_mp, NMP(tr_mp)},
    [MOD_EQ]       = {"EQ", "EQ 3-band",   true, false, 1, {"Mid"},         {"Mid gain"}, eq_mp, NMP(eq_mp)},
    [MOD_RING]     = {"RG", "Ring / Shift", true, false, 2, {"Freq", "Mix"}, {"Frequency", "Mix"}, rg_mp, NMP(rg_mp)},
    [MOD_PHASER]   = {"PH", "Phaser",      true, false, 1, {"Mix"},         {"Mix"}, ph_mp, NMP(ph_mp)},
    [MOD_FLANGER]  = {"FG", "Flanger",     true, false, 1, {"Mix"},         {"Mix"}, fg_mp, NMP(fg_mp)},
    [MOD_COMP]     = {"CP", "Compressor",  true, false, 1, {"Thr"},         {"Threshold"}, cp_mp, NMP(cp_mp)},
    [MOD_DELAY]    = {"DL", "Delay",       true, false, 1, {"Mix"},         {"Mix"}, dl_mp, NMP(dl_mp)},
    [MOD_REVERB]   = {"RV", "Reverb",      true, false, 1, {"Mix"},         {"Mix"}, rv_mp, NMP(rv_mp)},
    [MOD_CHORUS]   = {"CH", "Chorus",      true, false, 3, {"Mix", "Rate", "Dpth"}, {"Mix", "Rate", "Depth"}, ch_mp, NMP(ch_mp)},
    [MOD_SPECTRAL] = {"SP", "Spectral",    true, false, 1, {"Mix"},         {"Mix"}, sp_mp, NMP(sp_mp)},
    [MOD_CAB]      = {"CB", "Cab / Body",  true, false, 1, {"Mix"},         {"Mix"}, cb_mp, NMP(cb_mp)},
    [MOD_ENSEMBLE] = {"ES", "Ensemble",    true, false, 1, {"Mix"},         {"Mix"}, es_mp, NMP(es_mp)},
    // The note's velocity as a source (0 .. 1 = velocity 0 .. 127; the keys play 100, the sequencer its steps' Vel): Tgt / Prm / Dpth
    // like an LFO or an envelope. A target after a Para point or in row M follows the newest key.
    [MOD_VEL]      = {"VL", "Velocity",    false, true, 1, {"Dpth"},        {"Depth"}, vel_mp, NMP(vel_mp)},
    // The 8-line FDN reverb (engine Hadamard, fx_hadamard.cpp): stereo in and out, about a quarter of the plate's cost (2026-11-18)
    [MOD_HADAMARD] = {"HD", "Hadamard",    true, false, 1, {"Mix"},         {"Mix"}, hd_mp, NMP(hd_mp)},
    // The envelope follower (engine Follower): audio cables into it, Tgt / Prm / Dpth like an LFO (the user, 2026-11-29: fed by an audio cable)
    [MOD_FOLLOW]   = {"EF", "Follower",    false, true, 1, {"Dpth"},        {"Depth"}, ef_mp, NMP(ef_mp)},
    // A level and a trim (engine Gain: about 3 cycles a sample, 5 modulated): per voice, shared, or in a pads FX chain (the user, 2026-11-29)
    [MOD_GAIN]     = {"GN", "Gain",        true, false, 1, {"Lvl"},         {"Level"}, gn_mp, NMP(gn_mp)},
    // Repeat / Reverse / Stop on the last second (engine Glitch, 192 KB of buffer at 48 kHz): always shared, Act its switch
    [MOD_GLITCH]   = {"GL", "Glitch",      true, false, 2, {"Act", "Mix"},  {"Act", "Mix"}, gl_mp, NMP(gl_mp)},
    // Four inputs (an audio cable's port), each its level and pan (ADR-054: it takes over the old MIX cell)
    [MOD_MIXER]    = {"MX", "Mixer",       true, false, 4, {"L1", "L2", "L3", "L4"}, {"Level 1", "Level 2", "Level 3", "Level 4"}, mx_mp, NMP(mx_mp)},
    // Drive, then the peaks held under a ceiling, no latency (engine Limiter): per voice, shared, or in a pads FX chain (2026-12-08)
    [MOD_LIMIT]    = {"LM", "Limiter",     true, false, 1, {"Drv"},         {"Drive"}, lm_mp, NMP(lm_mp)},
    // The key's pitch as a source, and random values as a source (engine KeyMap, Random): Tgt / Prm / Dpth like an LFO (2026-12-23)
    [MOD_NOTEFOL]  = {"NF", "Note Follow", false, true, 1, {"Dpth"},        {"Depth"}, nf_mp, NMP(nf_mp)},
    [MOD_RANDOM]   = {"RN", "Random",      false, true, 1, {"Dpth"},        {"Depth"}, rn_mp, NMP(rn_mp)},
    // Modulators with an input: the target's Prm is what the others aim at (their values add up), Tgt / Prm / Dpth send the result on (2026-12-23)
    [MOD_SLEW]     = {"SL", "Slew",        false, true, 1, {"In"},          {"Input"}, sl_mp, NMP(sl_mp)},
    [MOD_MATH]     = {"MA", "Math",        false, true, 2, {"A", "B"},      {"Input A", "Input B"}, ma_mp, NMP(ma_mp)},
    [MOD_FUNC]     = {"FU", "Func",        false, true, 1, {"In"},          {"Input"}, fu_mp, NMP(fu_mp)},
    [MOD_RANGE]    = {"RA", "Range",       false, true, 1, {"In"},          {"Input"}, ra_mp, NMP(ra_mp)},
    [MOD_QUANT]    = {"QN", "Pitch Quant", false, true, 1, {"In"},          {"Input"}, qn_mp, NMP(qn_mp)},
    // Attack and sustain of a hit, apart (ADR-089): FX like the Compressor, cheap, per voice or shared; Atk and Sus are the targets of a modulator
    [MOD_TRANSIENT] = {"TS", "Transient", true, false, 2, {"Atk", "Sus"}, {"Attack", "Sustain"}, ts_mp, NMP(ts_mp)},
    // A live view of the signal that passes through it (the engine's scope tap, as the oscillator's page): FX, free, no targets (2026-12-26)
    [MOD_SCOPE]    = {"SC", "Scope",       true, false, 0, {NULL},          {NULL},    sc_mp, NMP(sc_mp)},
    [MOD_LOOPER]   = {"LP", "Looper",      true, false, 0, {NULL},          {NULL},    lp_mp, NMP(lp_mp)},    // a live loop on the machine clock: always shared (engine Looper, 576 KB of PSRAM)
};

static void depth_reset(rack_t *r, int slot);

const char *rack_type_code(module_type_t t) { return info[t].code; }
const char *rack_type_name(module_type_t t) { return info[t].name; }
bool rack_is_audio(module_type_t t)         { return info[t].audio; }
bool rack_is_modulator(module_type_t t)     { return info[t].modulator; }
bool rack_can_target(module_type_t t)       { return (info[t].modulator && t != MOD_MSEQ) || t == MOD_OSC; }
int  rack_param_count(module_type_t t)      { return info[t].nparams; }
// (an index past the type's parameters, a stale one: "?", never NULL, which a "%s" crashed on the board, 2026-11-19)
const char *rack_param_name(module_type_t t, int p) { return (unsigned)t < MOD_TYPE_COUNT && p >= 0 && p < info[t].nparams && info[t].pshort[p] ? info[t].pshort[p] : "?"; }
const char *rack_param_long(module_type_t t, int p) { return (unsigned)t < MOD_TYPE_COUNT && p >= 0 && p < info[t].nparams && info[t].plong[p] ? info[t].plong[p] : "?"; }

void rack_clear(rack_t *r) {
    memset(r, 0, sizeof *r);
    synth_config_init(&r->cfg);
}

void rack_init_fx(rack_t *r) {
    rack_clear(r);
    r->fx = 1;
    r->fx_route = RACK_ROUTE_A_B_C;
}

const char *rack_route_name(int route) {
    static const char *const n[RACK_ROUTE_COUNT] = {"A/B/C", "A+B/C", "A+B+C", "A+C/A+B"};
    return n[route >= 0 && route < RACK_ROUTE_COUNT ? route : 0];
}

// Cycles per 32-frame engine block of each module in a chain (stereo), measured on the prototype 2026-10-11 (tools/board/padsfx_test.py,
// ESP32-S3 at 240 MHz, 48 kHz); the 8 pad voices and the output; the block's budget as the firmware reports it.
int rack_fx_load_pct(const rack_t *fx) {
    static const uint16_t cost[MOD_TYPE_COUNT] = {
        [MOD_FILTER] = 8300, [MOD_SAT] = 3700, [MOD_TREM] = 4500, [MOD_EQ] = 5900, [MOD_RING] = 5000, [MOD_PHASER] = 19500,
        [MOD_FLANGER] = 15900, [MOD_COMP] = 8700, [MOD_DELAY] = 8800, [MOD_REVERB] = 26000, [MOD_CHORUS] = 12900, [MOD_SPECTRAL] = 19300,
        [MOD_CAB] = 15600, [MOD_ENSEMBLE] = 17800,
        [MOD_HADAMARD] = 6000,                                   // (an estimate from its instruction count: not measured on the board yet)
        [MOD_GAIN] = 700, [MOD_GLITCH] = 2500, [MOD_LIMIT] = 2500, [MOD_TRANSIENT] = 3500, [MOD_SCOPE] = 500, [MOD_LOOPER] = 1500,   // (estimates, not measured on the board yet)
    };
    uint32_t sum = 45000 + 1400;
    for (int i = 0; i < fx->count; i++) sum += cost[fx->slot[i].type < MOD_TYPE_COUNT ? fx->slot[i].type : 0];
    return (int)((sum * 100 + 87000) / 174000);
}

int rack_fx_param_count(module_type_t t) { return t == MOD_FILTER ? MP_FL_RES + 1 : rack_mparam_count(t); }

// The amp of the default patches (ADR-054): a Gain at Lvl 0 that an envelope opens fully, at the end of the signal, with the old
// AMP page's default envelope (A 5 ms, D 200 ms, S 70 %, R 200 ms).
int rack_append_amp(rack_t *r) {
    const int g = rack_append(r, MOD_GAIN), e = g != RACK_NONE ? rack_add(r, MOD_ENV) : RACK_NONE;
    if (e == RACK_NONE) return g;
    r->slot[g].v[MP_GN_LVL] = 0;
    rack_set_target(r, e, g, 0);
    r->slot[e].v[MP_EN_D] = 200;
    r->slot[e].v[MP_EN_S] = 0.7f;
    r->slot[e].v[MP_EN_DEPTH] = 100;                                 // (% of the Lvl: 0 -> 1)
    return g;
}

// The end of the demo and startup patches: delay 1000 ms at 40 % mix, reverb at 40 % mix.
static void add_delay_reverb(rack_t *r) {
    int k = rack_append(r, MOD_DELAY);
    if (k != RACK_NONE) { r->slot[k].v[MP_DL_TIME] = 1000; r->slot[k].v[MP_DL_MIX] = 0.4f; }
    k = rack_append(r, MOD_REVERB);
    if (k != RACK_NONE) r->slot[k].v[MP_RV_MIX] = 0.4f;
}

void rack_init(rack_t *r) {
    rack_clear(r);
    rack_insert(r, 0, MOD_OSC);
    rack_insert(r, 1, MOD_FILTER);
    rack_insert(r, 2, MOD_SAT);
    rack_insert(r, 3, MOD_LFO);
    r->slot[3].tgt_id = r->slot[1].id;      // LFO -> filter cutoff
    r->slot[3].tgt_param = 0;
    r->slot[3].v[MP_LF_DEPTH] = 1.5f;       // octaves of cutoff
    rack_cables_from_rows(r);               // OC -> FL -> SA -> OUT
    rack_append_amp(r);                             // (slots 4 and 5: the tests know the first four)
    add_delay_reverb(r);
}

// The startup patch: four oscillators, each a different engine (Karplus string, Modal, Supersaw, Additive), into one filter; the delay and the
// reverb are on. Eight voices of this is the heaviest thing the default synth does, which is the point: it is the load the engines are tuned for.
void rack_init_startup(rack_t *r) {
    rack_clear(r);
    static const int engine[4] = {0, 1, 4, 6};                       // OSCX_KARP, OSCX_MODAL, OSCX_SSAW, OSCX_ADD
    static const int coarse[4] = {0, 0, 0, 12};
    for (int i = 0; i < 4; i++) {
        rack_insert(r, i, MOD_OSC);
        r->slot[i].v[MP_OC_WAVE] = (float)rack_wave_pos(OC_FIRST_ENGINE + engine[i]);
        r->slot[i].v[MP_OC_COARSE] = (float)coarse[i];
    }
    rack_insert(r, 4, MOD_FILTER);
    rack_cables_from_rows(r);
    rack_append_amp(r);
    add_delay_reverb(r);
}

// A new Modular sound (Init, or the first time Modular is chosen; the user, 2026-12-24): a simple 303. One saw, a resonant ladder low-pass that a short
// decaying envelope opens (the filter's own), the amp, played mono with a short glide and legato: a note held while another is played slides.
// (rack_init_startup stays what the device starts with, and what the load tests use.)
void rack_init_303(rack_t *r) {
    rack_clear(r);
    rack_insert(r, 0, MOD_OSC);                                      // (its default wave is the descending saw)
    r->slot[0].v[MP_OC_COARSE] = -12;
    rack_insert(r, 1, MOD_FILTER);
    rack_slot_t *f = &r->slot[1];
    f->v[MP_FL_TYPE] = 7;                                            // Ladr
    f->v[MP_FL_CUT] = 500;
    f->v[MP_FL_RES] = 4.5f;
    f->v[MP_FL_ENVAMT] = 3.2f;                                       // octaves
    f->v[MP_FL_A] = 1;
    f->v[MP_FL_D] = 220;
    f->v[MP_FL_S] = 0;
    rack_cables_from_rows(r);
    const int g = rack_append_amp(r);
    if (g != RACK_NONE) {
        rack_slot_t *e = &r->slot[r->count - 1];                     // (the amp's envelope: the one just after the Gain)
        if (e->type == MOD_ENV) { e->v[MP_EN_A] = 1; e->v[MP_EN_D] = 300; e->v[MP_EN_S] = 0.8f; e->v[MP_EN_R] = 60; }
    }
    r->cfg.voices = 1;
    r->cfg.legato = 1;
    r->cfg.glide = 2;                                                // 50 ms
}

// One Sampler on `file` (a catalog index) through a filter (wide open) and an amp (a Gain and its envelope) to the output: the pad's "Edit in rack"
// (the user, 2026-12-24; the filter and the amp the same day). Whatever else it needs is added by hand.
void rack_init_sample(rack_t *r, int file) {
    rack_clear(r);
    rack_insert(r, 0, MOD_SAMPLER);
    r->slot[0].v[MP_SM_FILE] = (float)(file + 1);
    rack_insert(r, 1, MOD_FILTER);
    rack_cables_from_rows(r);
    if (rack_append_amp(r) != RACK_NONE) {
        rack_slot_t *e = &r->slot[r->count - 1];                     // (the amp's envelope: the one just after the Gain)
        if (e->type == MOD_ENV) { e->v[MP_EN_A] = 1; e->v[MP_EN_D] = 300; e->v[MP_EN_S] = 1.0f; e->v[MP_EN_R] = 150; }
    }
}

void rack_init_engine(rack_t *r, synth_type_t type) {
    if (type == SYNTH_MODULAR) { rack_init_303(r); return; }
    rack_clear(r);
    r->cfg.type = (uint8_t)type;
    if (type == SYNTH_STRINGS) r->slot[rack_append(r, MOD_FILTER)].v[MP_FL_CUT] = 6000;
    add_delay_reverb(r);
}

// Measurement patch for the sampler: nothing but a sampler and one filter (wide open), no effects, no amp (the voice fades at the
// release), so what is measured or heard is the sampler path.
void rack_init_sampler(rack_t *r, int file, int loop) {
    rack_clear(r);
    rack_insert(r, 0, MOD_SAMPLER);
    r->slot[0].v[MP_SM_FILE] = (float)(file + 1);
    r->slot[0].v[MP_SM_LOOP] = (float)loop;
    rack_insert(r, 1, MOD_FILTER);
    rack_cables_from_rows(r);
}

static void ms_pattern_default(ms_pattern_t *p) {
    memset(p, 0, sizeof *p);
    for (int l = 0; l < MS_LANES; l++) {
        for (int i = 0; i < MS_STEPS; i++) p->lane[l].val[i] = 50;
        p->lane[l].bipolar = 1;
        p->lane[l].depth = 1.0f;                                 // (replaced by the unit's default once a target is chosen)
    }
    static const uint8_t demo[4] = {100, 30, 70, 0};            // lane 1: a rising and falling shape on every 4th step
    for (int i = 0; i < 4; i++) { p->lane[0].val[i * 4] = demo[i]; p->lane[0].active |= (uint16_t)(1u << (i * 4)); }
}

static int ms_pool_free(const rack_t *r) {
    for (int p = 0; p < MS_POOL; p++) {
        bool used = false;
        for (int i = 0; i < r->count; i++) if (r->slot[i].type == MOD_MSEQ && (int)r->slot[i].v[MP_MS_POOL] == p) used = true;
        if (!used) return p;
    }
    return -1;
}

bool rack_delete(rack_t *r, int pos) {
    if (pos < 0 || pos >= r->count) return false;
    uint8_t id = r->slot[pos].id;
    // The synth: what came into it goes on where it went (an audio cable in x one out, at both levels, into that cable's input), so a
    // module taken out of a path leaves the path whole. What the rules refuse (a loop, a full input) is left out.
    rack_cable_t in[RACK_CABLES], out[RACK_CABLES];
    int n_in = 0, n_out = 0;
    if (!r->fx)
        for (int k = 0; k < r->n_cables; k++) {
            if (r->cable[k].kind != CABLE_AUDIO) continue;
            if (r->cable[k].to == id) in[n_in++] = r->cable[k];
            else if (r->cable[k].from == id) out[n_out++] = r->cable[k];
        }
    for (int i = pos; i < r->count - 1; i++) r->slot[i] = r->slot[i + 1];
    r->count--;
    for (int i = 0; i < r->count; i++)
        if (r->slot[i].tgt_id == id) { r->slot[i].tgt_id = 0; r->slot[i].tgt_param = 0; }
    for (int p = 0; p < MS_POOL; p++)
        for (int l = 0; l < MS_LANES; l++)
            if (r->ms[p].lane[l].tgt_id == id) { r->ms[p].lane[l].tgt_id = 0; r->ms[p].lane[l].tgt_param = 0; }
    for (int k = r->n_cables - 1; k >= 0; k--) if (r->cable[k].from == id || r->cable[k].to == id) rack_cable_remove(r, k);   // its cables
    for (int a = 0; a < n_in; a++)
        for (int b = 0; b < n_out; b++) {
            const int from = rack_find_end(r, in[a].from), to = rack_find_end(r, out[b].to);
            if (from == RACK_NONE || to == RACK_NONE || !rack_audio_connect(r, from, to, out[b].param)) continue;
            r->cable[r->n_cables - 1].amt = in[a].amt * out[b].amt;
        }
    return true;
}

int rack_find(const rack_t *r, int id) {
    for (int i = 0; i < r->count; i++) if (r->slot[i].id == id) return i;
    return RACK_NONE;
}

// A cable's end: a slot, or the graph's fixed ends (RACK_OUT, RACK_VOICE); and back.
int rack_find_end(const rack_t *r, int id) { return id == RACK_ID_OUT ? RACK_OUT : id == RACK_ID_VOICE ? RACK_VOICE : rack_find(r, id); }
static int id_of(const rack_t *r, int end) { return end == RACK_OUT ? RACK_ID_OUT : end == RACK_VOICE ? RACK_ID_VOICE : r->slot[end].id; }

// A modulation's target (rack.h VP_*): the voice's parameters, in the units of depth of the modules'.
int rack_target(const rack_t *r, int id) { return id == RACK_ID_VOICE ? (!r->fx && (synth_type_is_fm(r->cfg.type) || synth_type_is_strings(r->cfg.type)) ? RACK_VOICE : RACK_NONE) : rack_find(r, id); }
static bool strings(const rack_t *r) { return synth_type_is_strings(r->cfg.type); }
int rack_voice_box(const rack_t *r, int p) { return strings(r) ? (p == VS_CUT ? STR_BOX_LP : -1) : p < VP_LEVEL1 || p >= VP_COUNT ? -1 : (p - VP_LEVEL1) % DX7_OPS; }
int rack_voice_param(const rack_t *r, int box) { return strings(r) ? (box < 0 ? VS_PITCH : box == STR_BOX_LP ? VS_CUT : -1) : box < 0 ? VP_PITCH : VP_LEVEL1 + box; }
static int target_params(const rack_t *r, int to) { return to == RACK_VOICE ? (strings(r) ? VS_COUNT : VP_COUNT) : to >= 0 ? info[r->slot[to].type].nparams : 0; }
bool rack_target_takes(const rack_t *r, int to) { return to == RACK_VOICE ? rack_target(r, RACK_ID_VOICE) == RACK_VOICE : to >= 0 && to < r->count && target_params(r, to) > 0; }
const char *rack_target_param(const rack_t *r, int to, int param) {
    if (to != RACK_VOICE) return to >= 0 ? rack_param_name((module_type_t)r->slot[to].type, param) : "?";
    static const char *const vs[VS_COUNT] = {"Pit", "Det", "PW", "Lvl", "Cut"};
    if (strings(r)) return param < VS_COUNT ? vs[param] : "?";
    return param == VP_PITCH ? "Pit" : param == VP_FB ? "Fb" : param < VP_RATIO1 ? "Lvl" : param < VP_COUNT ? "Ratio" : "?";
}
void rack_target_name(const rack_t *r, int to, int param, char *buf, int n) {
    if (to >= 0) rack_slot_name(r, to, buf, n);
    else if (to != RACK_VOICE) snprintf(buf, (size_t)n, "--");
    else if (strings(r)) snprintf(buf, (size_t)n, rack_voice_box(r, param) < 0 ? "STR" : "LP");
    else if (rack_voice_box(r, param) < 0) snprintf(buf, (size_t)n, "FM");
    else snprintf(buf, (size_t)n, "OP%d", rack_voice_box(r, param) + 1);
}
// The next parameter of a target: a module's, around; of the voice, the other one of FM (pitch, feedback) or of that operator (level, ratio);
// Strings': its oscillators' four, around (the lowpass has one).
static int next_param(const rack_t *r, int to, int param, int dir) {
    if (to != RACK_VOICE) { const int n = target_params(r, to); return n > 0 ? ((param + dir) % n + n) % n : 0; }
    if (strings(r)) return param >= VS_CUT ? VS_CUT : (param + dir + VS_CUT) % VS_CUT;
    return rack_voice_box(r, param) < 0 ? (param == VP_PITCH ? VP_FB : VP_PITCH) : param < VP_RATIO1 ? param + DX7_OPS : param - DX7_OPS;
}

int rack_mods(const rack_t *r, rack_mod_t *out, int max) {
    int n = 0;
    for (int i = 0; i < r->count; i++) {
        const rack_slot_t *s = &r->slot[i];
        if (s->type == MOD_MSEQ) {
            const ms_pattern_t *p = rack_ms_const(r, i);
            for (int l = 0; l < MS_LANES && n < max; l++) {
                const int to = p->lane[l].tgt_id ? rack_target(r, p->lane[l].tgt_id) : RACK_NONE;
                if (to != RACK_NONE) out[n++] = (rack_mod_t){(int8_t)i, (int8_t)to, p->lane[l].tgt_param, -1, (int8_t)l};
            }
            continue;
        }
        const int to = rack_can_target((module_type_t)s->type) && s->tgt_id ? rack_target(r, s->tgt_id) : RACK_NONE;
        if (to != RACK_NONE && n < max) out[n++] = (rack_mod_t){(int8_t)i, (int8_t)to, s->tgt_param, -1, -1};
    }
    for (int k = 0; k < r->n_cables && n < max; k++) {
        if (r->cable[k].kind != CABLE_MOD) continue;
        const int from = rack_find(r, r->cable[k].from), to = rack_target(r, r->cable[k].to);
        if (from != RACK_NONE && to != RACK_NONE) out[n++] = (rack_mod_t){(int8_t)from, (int8_t)to, r->cable[k].param, (int8_t)k, -1};
    }
    return n;
}

static bool end_ok(const rack_t *r, int end) { return (end >= 0 && end < r->count) || end == RACK_OUT || end == RACK_VOICE; }

bool rack_slot_is_mod(const rack_t *r, int slot) {
    const rack_slot_t *s = &r->slot[slot];
    return info[s->type].modulator || (s->type == MOD_OSC && s->tgt_id != 0);
}

bool rack_slot_is_audio(const rack_t *r, int slot) {
    return info[r->slot[slot].type].audio;                       // an OSC with a target stays in the chain (it can be muted there)
}

/* ---------------- scope and Para (ADR-054) ---------------- */

static bool is_source(module_type_t t)        { return t == MOD_OSC || t == MOD_SAMPLER; }
bool rack_is_fx(module_type_t t)              { return (t >= MOD_TREM && t <= MOD_ENSEMBLE) || t == MOD_HADAMARD || t == MOD_GAIN || t == MOD_GLITCH || t == MOD_LIMIT || t == MOD_TRANSIENT || t == MOD_SCOPE || t == MOD_LOOPER; }
bool rack_type_shared_only(module_type_t t)   { return (t >= MOD_DELAY && t <= MOD_ENSEMBLE) || t == MOD_HADAMARD || t == MOD_GLITCH || t == MOD_LOOPER; }
bool rack_type_voice_only(module_type_t t)    { return is_source(t) || t == MOD_COMB; }
bool rack_is_processor(module_type_t t)       { return t < MOD_TYPE_COUNT && info[t].audio && !is_source(t); }
bool rack_takes_audio(module_type_t t)        { return rack_is_processor(t) || t == MOD_FOLLOW; }
int  rack_audio_inputs(module_type_t t)       { return t == MOD_MIXER ? MX_INPUTS : t == MOD_COMP ? 2 : rack_takes_audio(t) ? 1 : 0; }   // (a compressor's second: its sidechain key)
const char *rack_audio_input_name(module_type_t t, int port, char *buf, int n) {
    if (t == MOD_COMP) snprintf(buf, (size_t)n, "%s", port == 1 ? "key" : "in");
    else snprintf(buf, (size_t)n, "in%d", port + 1);
    return buf;
}


// Where each module runs (ADR-054). An audio module (not the follower) runs once when its type always does, when its Para is on, or
// when audio comes into it from one that runs once or from the voice (FM, Strings, Input: their voices summed); a per-voice-only
// module never does (an input that runs once into it is against the rules: graph_ok). A depth-first walk up the audio cables, each
// module once: `memo` 0 unknown, 1 per voice, 2 once, 3 on the walk (a loop, which the rules keep out: read as per voice).
static bool scope_of(const rack_t *r, int i, uint8_t *memo) {
    if (memo[i]) return memo[i] == 2;
    const rack_slot_t *s = &r->slot[i];
    const module_type_t t = (module_type_t)s->type;
    if (rack_type_voice_only(t)) { memo[i] = 1; return false; }
    if (rack_type_shared_only(t) || (s->para && rack_is_processor(t))) { memo[i] = 2; return true; }
    memo[i] = 3;
    bool once = false;
    for (int k = 0; k < r->n_cables && !once; k++) {
        const rack_cable_t *c = &r->cable[k];
        if (c->kind != CABLE_AUDIO || c->to != s->id) continue;
        if (c->from == RACK_ID_VOICE) { once = true; break; }
        const int a = rack_find(r, c->from);
        if (a == RACK_NONE || !info[r->slot[a].type].audio || r->slot[a].type == MOD_FOLLOW) continue;
        once = memo[a] == 3 ? false : scope_of(r, a, memo);
    }
    memo[i] = once ? 2 : 1;
    return once;
}

static bool audio_shared(const rack_t *r, int i) {
    uint8_t memo[RACK_MAX] = {0};
    return scope_of(r, i, memo);
}

// The follower runs once when what it listens to runs once (an audio cable from a module that runs once, or from the voice; or `extra`:
// one about to be made), or when one of its targets does (its first, its cables); else per voice. (Its sources and targets are audio
// modules: no recursion through followers.)
static bool follower_shared(const rack_t *r, int slot, int extra) {
    const rack_slot_t *s = &r->slot[slot];
    if (extra == RACK_VOICE || (extra >= 0 && rack_slot_is_shared(r, extra))) return true;
    for (int k = 0; k < r->n_cables; k++) {
        const rack_cable_t *c = &r->cable[k];
        const bool in = c->kind == CABLE_AUDIO;                                  // an audio cable into it, or a modulation cable out of it
        if ((in ? c->to : c->from) != s->id) continue;
        if (in && c->from == RACK_ID_VOICE) return true;
        const int o = rack_find(r, in ? c->from : c->to);
        if (o == RACK_NONE || o == slot || !info[r->slot[o].type].audio) continue;
        if (rack_slot_is_shared(r, o)) return true;
    }
    const int ti = s->tgt_id ? rack_find(r, s->tgt_id) : RACK_NONE;
    return ti != RACK_NONE && ti != slot && info[r->slot[ti].type].audio && rack_slot_is_shared(r, ti);
}

bool rack_slot_is_shared(const rack_t *r, int slot) {
    if (slot == RACK_OUT || slot == RACK_VOICE) return true;
    const rack_slot_t *s = &r->slot[slot];
    if (r->fx) return true;
    if (s->type == MOD_FOLLOW) return follower_shared(r, slot, RACK_NONE);
    if (!info[s->type].audio) {                                                 // a modulator runs where its target runs
        const int ti = s->tgt_id ? rack_find(r, s->tgt_id) : RACK_NONE;
        return ti != RACK_NONE && ti != slot && info[r->slot[ti].type].audio && rack_slot_is_shared(r, ti);
    }
    return audio_shared(r, slot);
}

bool rack_can_para(const rack_t *r, int slot) {
    if (slot < 0 || slot >= r->count || r->fx) return false;
    const module_type_t t = (module_type_t)r->slot[slot].type;
    return rack_is_processor(t) && !rack_type_voice_only(t) && !rack_type_shared_only(t);
}

// The places where per-voice audio enters something that runs once (OUT, a module's input, a follower): the voices are summed there,
// one engine voice bus each (a bus feeds one input: a Mixer that runs once with voices on two inputs takes two).
int rack_voice_buses(const rack_t *r) {
    if (r->fx) return 0;
    uint16_t seen[RACK_CABLES];
    int n = 0;
    for (int k = 0; k < r->n_cables; k++) {
        const rack_cable_t *c = &r->cable[k];
        if (c->kind != CABLE_AUDIO || c->from == RACK_ID_VOICE) continue;
        const int a = rack_find(r, c->from), b = rack_find_end(r, c->to);
        if (a == RACK_NONE || b == RACK_NONE || rack_slot_is_shared(r, a) || !rack_slot_is_shared(r, b)) continue;
        const uint16_t key = (uint16_t)(c->to << 4 | (c->param & 15));
        bool dup = false;
        for (int i = 0; i < n; i++) dup |= seen[i] == key;
        if (!dup) seen[n++] = key;
    }
    return n;
}

int rack_voice_into(const rack_t *r, int *to, int *port, float *lvl) {
    if (r->fx || !synth_type_has_voice(r->cfg.type)) return 0;
    int n = 0;
    for (int k = 0; k < r->n_cables && n < RACK_VOICE_BUSES; k++) {         // its own cables
        const rack_cable_t *c = &r->cable[k];
        if (c->kind != CABLE_AUDIO || c->from != RACK_ID_VOICE) continue;
        const int e = rack_find_end(r, c->to);
        if (e == RACK_NONE) continue;
        to[n] = e; port[n] = c->param;
        if (lvl) lvl[n] = c->amt;
        n++;
    }
    if (n) return n;
    for (int k = 0; k < r->n_cables && n < RACK_VOICE_BUSES; k++) {         // none: where per-voice audio enters something that runs once
        const rack_cable_t *c = &r->cable[k];
        if (c->kind != CABLE_AUDIO || c->from == RACK_ID_VOICE) continue;
        const int a = rack_find(r, c->from), b = rack_find_end(r, c->to);
        if (a == RACK_NONE || b == RACK_NONE || rack_slot_is_shared(r, a) || !rack_slot_is_shared(r, b)) continue;
        bool dup = false;
        for (int i = 0; i < n; i++) dup |= to[i] == b && port[i] == c->param;
        if (dup) continue;
        to[n] = b; port[n] = c->param;
        if (lvl) lvl[n] = 1.0f;
        n++;
    }
    if (n) return n;
    to[0] = RACK_OUT; port[0] = 0;                                           // none either: OUT
    if (lvl) lvl[0] = 1.0f;
    return 1;
}

bool rack_voice_own(rack_t *r) {
    if (r->fx || !synth_type_has_voice(r->cfg.type) || rack_audio_outs(r, RACK_VOICE) > 0) return false;
    int to[RACK_VOICE_BUSES], port[RACK_VOICE_BUSES];
    const int n = rack_voice_into(r, to, port, NULL);
    bool any = false;
    for (int k = 0; k < n; k++) any |= rack_audio_connect(r, RACK_VOICE, to[k], port[k]);   // (level 1, as they played)
    return any;
}

void rack_voice_part(const rack_t *r, bool part[RACK_MAX]) {
    for (int i = 0; i < RACK_MAX; i++) part[i] = false;
    if (r->fx || !synth_type_has_voice(r->cfg.type)) return;
    const int count = r->count < RACK_MAX ? r->count : RACK_MAX;
    bool shared[RACK_MAX];
    for (int i = 0; i < count; i++) shared[i] = rack_slot_is_shared(r, i);
    for (int i = 0; i < count; i++) part[i] = !shared[i] && rack_type_voice_only((module_type_t)r->slot[i].type);
    bool changed = true;
    for (int pass = 0; pass < RACK_MAX && changed; pass++) {                // (each pass reaches one module further)
        changed = false;
        for (int k = 0; k < r->n_cables; k++) {                              // what they feed per voice
            const rack_cable_t *c = &r->cable[k];
            const int a = c->kind == CABLE_AUDIO ? rack_find(r, c->from) : RACK_NONE, b = a != RACK_NONE ? rack_find(r, c->to) : RACK_NONE;
            if (b == RACK_NONE || b >= count || !part[a] || part[b] || shared[b]) continue;
            part[b] = changed = true;
        }
        for (int i = 0; i < count; i++) {                                    // what modulates those first (a modulator, a follower)
            const rack_slot_t *s = &r->slot[i];
            if (part[i] || shared[i] || (info[s->type].audio && s->type != MOD_FOLLOW) || !s->tgt_id) continue;
            const int ti = rack_find(r, s->tgt_id);
            if (ti != RACK_NONE && ti < count && part[ti]) part[i] = changed = true;
        }
    }
}

// The graph's rules that a cable, a Para switch or a copy can break: a per-voice-only module (the resonator) takes no audio from
// something that runs once, and the voice buses are enough. `why` (may be NULL) says which, about `name`.
static bool graph_ok(const rack_t *r, char *why, int n, const char *name) {
    if (r->fx) return true;
    for (int k = 0; k < r->n_cables; k++) {
        const rack_cable_t *c = &r->cable[k];
        const int b = c->kind == CABLE_AUDIO ? rack_find(r, c->to) : RACK_NONE;
        if (b == RACK_NONE || !rack_type_voice_only((module_type_t)r->slot[b].type)) continue;
        const int a = rack_find_end(r, c->from);
        if (a != RACK_NONE && rack_slot_is_shared(r, a)) {
            if (why && n > 0) snprintf(why, (size_t)n, "%s runs per voice: before it", name);
            return false;
        }
    }
    if (rack_voice_buses(r) > RACK_VOICE_BUSES) {
        if (why && n > 0) snprintf(why, (size_t)n, "%d places take voice audio at most", RACK_VOICE_BUSES);
        return false;
    }
    return true;
}

bool rack_set_para(rack_t *r, int slot, bool on) {
    if (!rack_can_para(r, slot)) return false;
    const uint8_t old = r->slot[slot].para;
    r->slot[slot].para = on ? 1 : 0;
    if (graph_ok(r, NULL, 0, "")) return true;
    r->slot[slot].para = old;                                                // a resonator would take its audio, or no voice bus is left
    return false;
}

const char *rack_penv_name(int penv) { return penv == PARA_ENV_RETRIG ? "Retrig" : "Legato"; }

// The drawing row of a new synth module (until the map lays the graph out by itself): the heavy effects with the old row M.
static int draw_row(module_type_t t) { return rack_type_shared_only(t) ? ROW_M : 0; }

// The modules on `row`, not counting slot `except` (the pads' chains hold RACK_FX_SLOTS each).
static int slot_row_count(const rack_t *r, int row, int except) {
    int n = 0;
    for (int i = 0; i < r->count; i++) n += i != except && r->slot[i].row == row;
    return n;
}

bool rack_can_insert(const rack_t *r, int pos, int row, module_type_t t) {
    if (r->count >= RACK_MAX || pos < 0 || pos > r->count || t >= MOD_TYPE_COUNT || row < 0 || row >= RACK_ROWS) return false;
    if (t == MOD_MSEQ && ms_pool_free(r) < 0) return false;
    if (r->fx) {                                                             // a chain of the pads: effects only, RACK_FX_SLOTS of them
        int n = 0;
        for (int i = 0; i < r->count; i++) n += r->slot[i].row == row;
        return rack_is_processor(t) && !rack_type_voice_only(t) && t != MOD_MIXER && n < RACK_FX_SLOTS;
    }
    if (synth_type_has_voice(r->cfg.type) && rack_type_voice_only(t)) return false;   // FM / Strings / Input: nothing per voice only (it would not play)
    return true;
}

static bool insert_raw(rack_t *r, int pos, int row, module_type_t type) {
    if (r->count >= RACK_MAX || pos < 0 || pos > r->count || type >= MOD_TYPE_COUNT) return false;
    int pool = -1;
    if (type == MOD_MSEQ && (pool = ms_pool_free(r)) < 0) return false;      // both motion sequencers are in use
    int id = 1;                                                                // the lowest number no module has (as the Studio numbers them)
    while (rack_find(r, id) != RACK_NONE) id++;
    for (int i = r->count; i > pos; i--) r->slot[i] = r->slot[i - 1];
    r->slot[pos] = (rack_slot_t){.type = (uint8_t)type, .id = (uint8_t)id, .row = (uint8_t)row, .penv = PARA_ENV_LEGATO};
    for (int i = 0; i < info[type].nmp; i++) r->slot[pos].v[i] = info[type].mp[i].def;
    if (pool >= 0) { r->slot[pos].v[MP_MS_POOL] = (float)pool; ms_pattern_default(&r->ms[pool]); }
    r->count++;
    return true;
}

bool rack_insert(rack_t *r, int pos, module_type_t type) { return insert_raw(r, pos, 0, type); }

bool rack_insert_row(rack_t *r, int pos, int row, module_type_t type) {
    return rack_can_insert(r, pos, row, type) && insert_raw(r, pos, row, type);
}

// A copy of a module (the Studio's paste, duplicate): `src` with a new id at `pos`, on src->row, its values, Para and target as they
// are, no cables (the caller makes its target and cables point where they should); a motion sequencer takes a free pattern, a copy of
// `ms`. Its slot, RACK_NONE when the rack refuses it there.
int rack_insert_slot(rack_t *r, int pos, const rack_slot_t *src, const ms_pattern_t *ms) {
    if (!src || src->type >= MOD_TYPE_COUNT || !rack_can_insert(r, pos, src->row, (module_type_t)src->type)) return RACK_NONE;
    int pool = -1;
    if (src->type == MOD_MSEQ && (pool = ms_pool_free(r)) < 0) return RACK_NONE;
    int id = 1;
    while (rack_find(r, id) != RACK_NONE) id++;
    for (int i = r->count; i > pos; i--) r->slot[i] = r->slot[i - 1];
    r->slot[pos] = *src;
    r->slot[pos].id = (uint8_t)id;
    if (pool >= 0) {
        r->slot[pos].v[MP_MS_POOL] = (float)pool;
        if (ms) r->ms[pool] = *ms; else ms_pattern_default(&r->ms[pool]);
    }
    r->count++;
    return pos;                                                              // (no cables yet: nothing the graph's rules could refuse)
}

int rack_add(rack_t *r, module_type_t type) {
    if (type >= MOD_TYPE_COUNT) return RACK_NONE;
    return rack_insert_row(r, r->count, r->fx ? 0 : draw_row(type), type) ? r->count - 1 : RACK_NONE;
}

int rack_append(rack_t *r, module_type_t type) {
    if (r->fx || !rack_is_processor(type)) return RACK_NONE;
    const rack_t old = *r;
    const int m = rack_add(r, type);
    if (m == RACK_NONE) return RACK_NONE;
    bool any = false;
    const bool voice = synth_type_has_voice(r->cfg.type);                    // (their per-voice part does not play: only what runs once counts)
    for (int k = 0; k < r->n_cables; k++) {
        rack_cable_t *c = &r->cable[k];
        if (c->kind != CABLE_AUDIO || c->to != RACK_ID_OUT) continue;
        const int a = rack_find_end(r, c->from);
        if (voice && a != RACK_VOICE && (a == RACK_NONE || !rack_slot_is_shared(r, a))) continue;
        c->to = r->slot[m].id; c->param = 0; any = true;
    }
    if (!any && synth_type_is_rack(r->cfg.type))                            // nothing into OUT yet: what goes nowhere goes into it
        for (int i = 0; i < r->count; i++)
            if (i != m && rack_slot_is_audio(r, i) && rack_audio_outs(r, i) == 0) any |= rack_audio_connect(r, i, m, 0);
    bool ok = graph_ok(r, NULL, 0, "");
    if (ok && !any && synth_type_has_voice(r->cfg.type)) ok = rack_audio_connect(r, RACK_VOICE, m, 0);
    if (ok) ok = rack_audio_connect(r, m, RACK_OUT, 0);
    if (!ok) { *r = old; return RACK_NONE; }
    return m;
}

int rack_insert_on_cable(rack_t *r, int k, module_type_t type) {
    if (r->fx || k < 0 || k >= r->n_cables || r->cable[k].kind != CABLE_AUDIO || !rack_is_processor(type)) return RACK_NONE;
    const rack_t old = *r;
    const rack_cable_t c = r->cable[k];
    const int m = rack_add(r, type);
    if (m == RACK_NONE) return RACK_NONE;
    rack_cable_remove(r, k);
    const int from = rack_find_end(r, c.from), to = rack_find_end(r, c.to);
    bool ok = rack_audio_connect(r, from, m, 0);
    if (ok) r->cable[r->n_cables - 1].amt = c.amt;                           // (the cable's level stays on its first half)
    if (ok) ok = rack_audio_connect(r, m, to, c.param);
    if (!ok) { *r = old; return RACK_NONE; }
    return m;
}

/* ---------------- Insert by a node (ADR-054) ---------------- */

// The first audio cable into (`in`) or out of an end (a slot, RACK_VOICE, RACK_OUT); -1: none.
static int first_audio(const rack_t *r, int end, bool in) {
    const int id = end == RACK_OUT ? RACK_ID_OUT : end == RACK_VOICE ? RACK_ID_VOICE : end >= 0 && end < r->count ? r->slot[end].id : -1;
    for (int k = 0; k < r->n_cables; k++)
        if (r->cable[k].kind == CABLE_AUDIO && (in ? r->cable[k].to : r->cable[k].from) == id) return k;
    return -1;
}

// How many audio cables go where cable k does (`in`: into the same input; else out of the same module or the voice).
static int beside(const rack_t *r, int k, bool in) {
    int n = 0;
    for (int i = 0; i < r->n_cables; i++)
        n += r->cable[i].kind == CABLE_AUDIO && (in ? r->cable[i].to == r->cable[k].to && r->cable[i].param == r->cable[k].param : r->cable[i].from == r->cable[k].from);
    return n;
}

// A new module between an end and everything on that side of it: the cables into the input cable k takes (`in`), or all those out of it,
// turned to the module at their levels. Its slot; RACK_NONE: refused (the caller puts the rack back).
static int insert_on_all(rack_t *r, int k, bool in, module_type_t t) {
    const rack_cable_t c = r->cable[k];
    const int m = rack_add(r, t);
    if (m == RACK_NONE) return RACK_NONE;
    for (int i = 0; i < r->n_cables; i++) {
        rack_cable_t *x = &r->cable[i];
        if (x->kind != CABLE_AUDIO) continue;
        if (in && x->to == c.to && x->param == c.param) { x->to = r->slot[m].id; x->param = 0; }
        else if (!in && x->from == c.from) x->from = r->slot[m].id;
    }
    const int from = in ? m : rack_find_end(r, c.from), to = in ? rack_find_end(r, c.to) : m;
    return rack_audio_connect(r, from, to, in ? c.param : 0) ? m : RACK_NONE;       // (with the graph's rules)
}

// What feeds an end: audio into what takes it (OUT too), else (a source, a modulator) a modulation of its values.
static bool fed_by_audio(const rack_t *r, int end) { return end == RACK_OUT || (end >= 0 && rack_takes_audio((module_type_t)r->slot[end].type)); }

bool rack_insert_place(const rack_t *r, int end, bool after) {
    if (r->fx) return false;
    const bool slot = end >= 0 && end < r->count;
    if (after) return (end == RACK_VOICE && synth_type_has_voice(r->cfg.type)) || (slot && rack_slot_is_audio(r, end));
    return end == RACK_OUT || (slot && (fed_by_audio(r, end) || rack_param_count((module_type_t)r->slot[end].type) > 0));
}

bool rack_insert_fits(const rack_t *r, int end, bool after, module_type_t t) {
    if (t >= MOD_TYPE_COUNT || !rack_insert_place(r, end, after) || !rack_can_insert(r, r->count, 0, t)) return false;
    if (after || fed_by_audio(r, end)) return rack_is_processor(t);
    return rack_is_modulator(t) && rack_can_target(t);
}

int rack_insert_by(rack_t *r, int end, bool after, module_type_t t) {
    if (!rack_insert_fits(r, end, after, t)) return RACK_NONE;
    if (!after && end == RACK_OUT) return rack_append(r, t);
    const rack_t old = *r;
    if (synth_type_has_voice(r->cfg.type)) rack_voice_own(r);                // (the sound unchanged: the voice's routes become cables to insert on)
    const int id = end >= 0 ? r->slot[end].id : 0;
    const int k = fed_by_audio(r, end) || after ? first_audio(r, end, !after) : -1;
    int m = k < 0 ? rack_add(r, t) : beside(r, k, !after) > 1 ? insert_on_all(r, k, !after, t) : rack_insert_on_cable(r, k, t);
    if (m != RACK_NONE && k < 0) {
        const int e = end >= 0 ? rack_find(r, id) : end;
        const bool ok = after ? rack_audio_connect(r, e, m, 0) && rack_audio_connect(r, m, RACK_OUT, 0)
                      : fed_by_audio(r, e) ? rack_audio_connect(r, m, e, 0) : rack_set_target(r, m, e, 0);
        if (!ok) m = RACK_NONE;
    }
    if (m == RACK_NONE) *r = old;
    return m;
}

void rack_cables_from_rows(rack_t *r) {
    if (r->fx) return;
    uint8_t end[2 * RACK_MAX];                                               // the rows' ends: what goes on into row M
    int n_end = 0;
    if (synth_type_is_rack(r->cfg.type))
        for (int row = 0; row < ROW_M; row++) {
            uint8_t run[RACK_MAX];                                           // the running signal: the sources so far, or the last processor
            int n = 0;
            for (int i = 0; i < r->count; i++) {
                const rack_slot_t *s = &r->slot[i];
                if (s->row != row || !info[s->type].audio) continue;
                if (is_source((module_type_t)s->type)) { run[n++] = s->id; continue; }
                if (!n) continue;                                            // nothing to its left: it did nothing (no cables)
                for (int j = 0; j < n; j++)                                  // n sources summed at 1 / sqrt(n) each, as the rows did
                    if (rack_audio_connect(r, rack_find(r, run[j]), i, 0) && n > 1) r->cable[r->n_cables - 1].amt = 1.0f / sqrtf((float)n);
                run[0] = s->id;
                n = 1;
            }
            for (int j = 0; j < n; j++) end[n_end++] = run[j];
        }
    else if (synth_type_has_voice(r->cfg.type)) end[n_end++] = RACK_ID_VOICE;
    for (int i = 0; i < r->count; i++) {                                     // row M, in order
        const rack_slot_t *s = &r->slot[i];
        if (s->row != ROW_M || !rack_is_processor((module_type_t)s->type)) continue;
        for (int j = 0; j < n_end; j++) rack_audio_connect(r, rack_find_end(r, end[j]), i, 0);
        end[0] = s->id;
        n_end = 1;
    }
    for (int j = 0; j < n_end; j++) rack_audio_connect(r, rack_find_end(r, end[j]), RACK_OUT, 0);
}

void rack_remove_effects(rack_t *r) {
    if (r->fx) return;
    uint8_t para[RACK_MAX];
    bool once[RACK_MAX] = {false};
    for (int i = 0; i < r->count; i++) { para[i] = r->slot[i].para; r->slot[i].para = 0; }
    for (int i = 0; i < r->count; i++) once[i] = rack_slot_is_audio(r, i) && rack_slot_is_shared(r, i);
    for (int i = 0; i < r->count; i++) r->slot[i].para = para[i];
    for (int i = r->count - 1; i >= 0; i--) if (once[i]) rack_delete(r, i);
}

bool rack_set_row(rack_t *r, int slot, int row) {
    if (slot < 0 || slot >= r->count || row < 0 || row >= RACK_ROWS) return false;
    rack_slot_t *s = &r->slot[slot];
    if (s->row == row) return true;
    if (r->fx && slot_row_count(r, row, slot) >= RACK_FX_SLOTS) return false;   // the pads: to another chain, while it has room
    s->row = (uint8_t)row;                                                   // (the synth: where the map draws it)
    return true;
}

bool rack_has_signal(const rack_t *r, int slot) {
    if (r->fx) return true;                                                  // the pads feed every chain
    if (synth_type_has_voice(r->cfg.type)) {                                 // the voice (its own cables, or in the per-voice part's place),
        int to[RACK_VOICE_BUSES], port[RACK_VOICE_BUSES];                    // not the per-voice part: it does not play in these types
        const int n = rack_voice_into(r, to, port, NULL);
        for (int k = 0; k < n; k++) if (rack_audio_reaches(r, to[k], slot)) return true;
        return false;
    }
    for (int i = 0; i < r->count; i++) {
        const rack_slot_t *s = &r->slot[i];
        const bool sounds = (s->type == MOD_OSC && !(s->tgt_id && s->v[MP_OC_MUTE] > 0.5f)) || (s->type == MOD_SAMPLER && s->v[MP_SM_FILE] > 0.5f);
        if (sounds && rack_audio_reaches(r, i, slot)) return true;
    }
    return false;
}

void rack_cycle_target(rack_t *r, int slot, int dir) {
    rack_slot_t *s = &r->slot[slot];
    if (!rack_can_target((module_type_t)s->type)) return;
    // candidates: 0 = none, then every other module that takes modulation, in slot order (what the map's Connect offers: rack_mod_can)
    const int cur = s->tgt_id ? rack_target(r, s->tgt_id) : RACK_NONE;
    const bool voice = rack_target(r, RACK_ID_VOICE) == RACK_VOICE;
    const int last = r->count, n = last + (voice ? 1 + DX7_OPS : 0);
    int pos = cur == RACK_VOICE ? last + 2 + rack_voice_box(r, s->tgt_param) : cur + 1;   // 0 = none, 1..last = slot + 1, then the voice, its boxes
    for (int k = 0; k <= n; k++) {
        pos = (pos + dir + n + 1) % (n + 1);
        if (pos == 0) { s->tgt_id = 0; s->tgt_param = 0; depth_reset(r, slot); return; }
        if (pos > last) {
            const int p = rack_voice_param(r, pos - last - 2);
            if (p < 0) continue;
            s->tgt_id = RACK_ID_VOICE;
            s->tgt_param = (uint8_t)p;
            depth_reset(r, slot);
            return;
        }
        if (pos - 1 != slot && rack_param_count((module_type_t)r->slot[pos - 1].type) > 0) { s->tgt_id = r->slot[pos - 1].id; s->tgt_param = 0; depth_reset(r, slot); return; }
    }
}

bool rack_set_target(rack_t *r, int slot, int target, int param) {
    if (slot < 0 || slot >= r->count || !rack_target_takes(r, target) || slot == target) return false;
    rack_slot_t *s = &r->slot[slot];
    if (!rack_can_target((module_type_t)s->type) || param < 0 || param >= target_params(r, target)) return false;
    s->tgt_id = (uint8_t)id_of(r, target);
    s->tgt_param = (uint8_t)param;
    depth_reset(r, slot);
    return true;
}

bool rack_unlink(rack_t *r, int slot) {
    if (slot < 0 || slot >= r->count) return false;
    const uint8_t id = r->slot[slot].id;
    bool any = false;
    for (int k = r->n_cables - 1; k >= 0; k--)
        if (r->cable[k].from == id || r->cable[k].to == id) { rack_cable_remove(r, k); any = true; }
    for (int i = 0; i < r->count; i++) {
        rack_slot_t *s = &r->slot[i];
        if ((i == slot && s->tgt_id) || (i != slot && s->tgt_id == id)) { s->tgt_id = 0; s->tgt_param = 0; any = true; }
    }
    const int own = r->slot[slot].type == MOD_MSEQ ? (int)r->slot[slot].v[MP_MS_POOL] : -1;   // a motion sequencer: its lanes' targets too
    for (int p = 0; p < MS_POOL; p++)
        for (int l = 0; l < MS_LANES; l++) {
            ms_lane_t *ln = &r->ms[p].lane[l];
            if (ln->tgt_id && (p == own || ln->tgt_id == id)) { ln->tgt_id = 0; ln->tgt_param = 0; any = true; }
        }
    return any;
}

void rack_cycle_param(rack_t *r, int slot, int dir) {
    rack_slot_t *s = &r->slot[slot];
    const int ti = s->tgt_id ? rack_target(r, s->tgt_id) : RACK_NONE;
    if (!rack_can_target((module_type_t)s->type) || ti == RACK_NONE) return;
    s->tgt_param = (uint8_t)next_param(r, ti, s->tgt_param, dir);
    depth_reset(r, slot);
}

void rack_slot_name(const rack_t *r, int slot, char *buf, int n) {
    snprintf(buf, n, "%d %s", r->slot[slot].id, info[r->slot[slot].type].code);
}

void rack_describe(const rack_t *r, int slot, char *buf, int n) {
    const rack_slot_t *s = &r->slot[slot];
    char me[8];
    rack_slot_name(r, slot, me, sizeof me);
    if (!rack_can_target((module_type_t)s->type)) { snprintf(buf, n, "%s %s", me, info[s->type].name); return; }
    if (s->type == MOD_OSC && !s->tgt_id) { snprintf(buf, n, "%s %s", me, info[s->type].name); return; }
    int ti = s->tgt_id ? rack_target(r, s->tgt_id) : RACK_NONE;
    if (ti == RACK_NONE) { snprintf(buf, n, "%s > (no target)", me); return; }
    char tg[8];
    rack_target_name(r, ti, s->tgt_param, tg, sizeof tg);
    snprintf(buf, n, "%s > %s %s", me, tg, ti == RACK_VOICE ? rack_target_param(r, ti, s->tgt_param) : info[r->slot[ti].type].plong[s->tgt_param]);
}

/* ---------------- modulation depth units ---------------- */

static const depth_unit_t du_pitch = {"st",  -96, 96, 1,    12, 0};
static const depth_unit_t du_pct   = {"%",  -100, 100, 5,   50, 0};
static const depth_unit_t du_cents = {"c",  -100, 100, 5,   20, 0};
static const depth_unit_t du_oct   = {"oct",  -8, 8, 0.25f, 2,  2};
static const depth_unit_t du_drive = {"oct",  -4, 4, 0.25f, 1,  2};
static const depth_unit_t du_db    = {"dB",  -24, 24, 1,    6,  0};      // the limiter's drive (a full cable: 24 dB, kLimiterModDb)
static const depth_unit_t du_plain = {"",     -2, 2, 0.05f, 1,  2};      // a target the mapper does not realise

int rack_mix_param(module_type_t t) {
    switch (t) {
        case MOD_SAT: case MOD_RING: case MOD_GLITCH: return 1;
        case MOD_COMB: case MOD_PHASER: case MOD_FLANGER: case MOD_DELAY: case MOD_REVERB: case MOD_CHORUS:
        case MOD_SPECTRAL: case MOD_CAB: case MOD_ENSEMBLE: case MOD_HADAMARD: return 0;
        default: return -1;
    }
}

const depth_unit_t *rack_depth_unit(module_type_t t, int param) {
    if (param == rack_mix_param(t)) return &du_pct;                       // a Mix: % of its whole range
    switch (t) {
        case MOD_OSC:     return param == 0 ? &du_pitch : param == 4 ? &du_cents : &du_pct;     // (Mrph only exists on the engines: the mapper checks)
        case MOD_SAMPLER: return param == 0 ? &du_pitch : NULL;
        case MOD_FILTER:  return param == 0 ? &du_oct : NULL;
        case MOD_SAT:     return param == 0 ? &du_drive : NULL;
        case MOD_GAIN:    return param == 0 ? &du_pct : NULL;         // Lvl: % of 0 .. 1
        case MOD_GLITCH:  return param == 0 ? &du_pct : NULL;         // Act: on while the value and the cable reach 50 %
        case MOD_MIXER:   return param < MX_INPUTS ? &du_pct : NULL;  // an input's level: % of 0 .. 1
        case MOD_LIMIT:   return param == 0 ? &du_db : NULL;           // Drv: dB
        case MOD_TRANSIENT: return param < 2 ? &du_pct : NULL;        // Atk / Sus: % (full cable = 100 %)
        case MOD_CHORUS:  return param == 1 ? &du_drive : param == 2 ? &du_pct : NULL;   // Rate: octaves (a full cable 4), Dpth: % of the mode's
        default:          return NULL;
    }
}

int rack_depth_index(module_type_t t) {
    switch (t) {
        case MOD_LFO: return MP_LF_DEPTH;
        case MOD_ENV: return MP_EN_DEPTH;
        case MOD_OSC: return MP_OC_DEPTH;
        case MOD_EG:  return MP_EG_DEPTH;
        case MOD_VEL: return MP_VL_DEPTH;
        case MOD_FOLLOW: return MP_EF_DEPTH;
        case MOD_NOTEFOL: return MP_NF_DEPTH;
        case MOD_RANDOM: return MP_RN_DEPTH;
        case MOD_SLEW: return MP_SL_DEPTH;
        case MOD_MATH: return MP_MA_DEPTH;
        case MOD_FUNC: return MP_FU_DEPTH;
        case MOD_RANGE: return MP_RA_DEPTH;
        case MOD_QUANT: return MP_QN_DEPTH;
        default:      return -1;
    }
}

// (the voice's: its pitch and an operator's ratio in semitones, its feedback and a level in % of the whole range; Strings' detune in cents, its cutoff in octaves)
const depth_unit_t *rack_target_unit(const rack_t *r, int id, int param) {
    const int to = id ? rack_target(r, id) : RACK_NONE;
    const depth_unit_t *u = to == RACK_NONE ? NULL : to != RACK_VOICE ? rack_depth_unit((module_type_t)r->slot[to].type, param)
                            : strings(r) ? (param == VS_PITCH ? &du_pitch : param == VS_DETUNE ? &du_cents : param == VS_CUT ? &du_oct : &du_pct)
                            : param == VP_PITCH || param >= VP_RATIO1 ? &du_pitch : &du_pct;
    return u ? u : &du_plain;
}
static const depth_unit_t *unit_of(const rack_t *r, int slot) { return rack_target_unit(r, r->slot[slot].tgt_id, r->slot[slot].tgt_param); }

static bool adjust_in(float *v, const depth_unit_t *u, int dir) {
    float nv = *v + (float)dir * fine_lin_step(u->step, u->decimals);
    if (nv < u->min) nv = u->min;
    if (nv > u->max) nv = u->max;
    if (nv > -u->step * 0.5f && nv < u->step * 0.5f) nv = 0;           // no float drift around zero
    if (nv == *v) return false;
    *v = nv;
    return true;
}

static void format_in(float v, const depth_unit_t *u, char *out, int n) { snprintf(out, n, "%+.*f%s", u->decimals, (double)v, u->unit); }

/* ---------------- the cables beyond the chains and the first targets ---------------- */

static bool says(char *why, int n, const char *fmt, const char *name) {
    if (why && n > 0) snprintf(why, (size_t)n, fmt, name);
    return false;
}

static int audio_ins_port(const rack_t *r, int slot, int port) {           // (port -1: every input)
    const int id = id_of(r, slot);
    int n = 0;
    for (int k = 0; k < r->n_cables; k++) n += r->cable[k].kind == CABLE_AUDIO && r->cable[k].to == id && (port < 0 || r->cable[k].param == port);
    return n;
}

int rack_audio_ins(const rack_t *r, int slot) { return end_ok(r, slot) ? audio_ins_port(r, slot, -1) : 0; }

int rack_audio_outs(const rack_t *r, int slot) {
    if (!end_ok(r, slot)) return 0;
    const int id = id_of(r, slot);
    int n = 0;
    for (int k = 0; k < r->n_cables; k++) n += r->cable[k].kind == CABLE_AUDIO && r->cable[k].from == id;
    return n;
}

int rack_audio_cable(const rack_t *r, int from, int to, int port) {
    if (!end_ok(r, from) || !end_ok(r, to)) return -1;
    const int a = id_of(r, from), b = id_of(r, to);
    for (int k = 0; k < r->n_cables; k++)
        if (r->cable[k].kind == CABLE_AUDIO && r->cable[k].from == a && r->cable[k].to == b && r->cable[k].param == port) return k;
    return -1;
}

int rack_mod_targets(const rack_t *r, int slot) {
    const rack_slot_t *s = &r->slot[slot];
    int n = s->tgt_id && rack_target(r, s->tgt_id) != RACK_NONE;
    for (int k = 0; k < r->n_cables; k++) n += r->cable[k].kind == CABLE_MOD && r->cable[k].from == s->id;
    return n;
}

// The audio of `from` reaching `to` through the cables (slots, RACK_VOICE, RACK_OUT; a module reaches itself). A search over ids.
bool rack_audio_reaches(const rack_t *r, int from, int to) {
    if (!end_ok(r, from) || !end_ok(r, to)) return false;
    const int goal = id_of(r, to);
    bool seen[256] = {false};
    uint8_t stack[RACK_CABLES + 1];
    int n = 0;
    stack[n++] = (uint8_t)id_of(r, from);
    while (n) {
        const uint8_t at = stack[--n];
        if (at == goal) return true;
        if (seen[at]) continue;
        seen[at] = true;
        for (int k = 0; k < r->n_cables && n <= RACK_CABLES; k++)
            if (r->cable[k].kind == CABLE_AUDIO && r->cable[k].from == at && !seen[r->cable[k].to]) stack[n++] = r->cable[k].to;
    }
    return false;
}

static void end_name(const rack_t *r, int end, char *out, int n) {
    if (end == RACK_OUT) snprintf(out, (size_t)n, "OUT");
    else if (end == RACK_VOICE) snprintf(out, (size_t)n, "%s", synth_type_is_input(r->cfg.type) ? "IN" : "VOICE");
    else if (end >= 0 && end < r->count) rack_slot_name(r, end, out, n);
    else if (n > 0) out[0] = 0;
}

bool rack_audio_can(const rack_t *r, int from, int to, int port, char *why, int n) {
    char name[8] = "";
    end_name(r, to, name, sizeof name);
    if (r->fx) return says(why, n, "The FX chains are fixed", name);
    const bool from_voice = from == RACK_VOICE && synth_type_has_voice(r->cfg.type);
    if (!from_voice && (from < 0 || from >= r->count || !rack_slot_is_audio(r, from))) return says(why, n, "No audio there", name);
    if (to != RACK_OUT && (to < 0 || to >= r->count)) return says(why, n, "No module there", name);
    if (from == to) return says(why, n, "Pick another module", name);
    const int inputs = to == RACK_OUT ? 1 : rack_audio_inputs((module_type_t)r->slot[to].type);
    if (inputs == 0) return says(why, n, "%s takes no audio", name);
    if (port < 0 || port >= inputs) return says(why, n, "%s has no such input", name);
    if (rack_audio_cable(r, from, to, port) >= 0) return says(why, n, "Already cabled to %s", name);
    if (rack_audio_outs(r, from) >= RACK_AUDIO_MAX) return says(why, n, "4 audio cables out at most", name);
    if (audio_ins_port(r, to, port) >= RACK_IN_MAX) return says(why, n, "%s: 8 audio cables in at most", name);
    if (r->n_cables >= RACK_CABLES) return says(why, n, "No room for more cables", name);
    if (rack_audio_reaches(r, to, from)) return says(why, n, "%s is before it: a loop", name);
    // the graph's rules with the cable in: a resonator fed by something that runs once, the voice buses
    rack_t *t = (rack_t *)r;                                                     // (added and taken out again: r is unchanged)
    t->cable[t->n_cables++] = (rack_cable_t){CABLE_AUDIO, (uint8_t)id_of(r, from), (uint8_t)id_of(r, to), (uint8_t)port, 1.0f};
    const bool ok = graph_ok(t, why, n, name);
    t->n_cables--;
    return ok;
}

bool rack_audio_connect(rack_t *r, int from, int to, int port) {
    if (!rack_audio_can(r, from, to, port, NULL, 0)) return false;
    r->cable[r->n_cables++] = (rack_cable_t){CABLE_AUDIO, (uint8_t)id_of(r, from), (uint8_t)id_of(r, to), (uint8_t)port, 1.0f};
    return true;
}

int rack_audio_port(const rack_t *r, int from, int to) {
    if (to != RACK_OUT && (to < 0 || to >= r->count)) return -1;
    const int inputs = to == RACK_OUT ? 1 : rack_audio_inputs((module_type_t)r->slot[to].type);
    for (int p = 0; p < inputs; p++) if (audio_ins_port(r, to, p) == 0 && rack_audio_can(r, from, to, p, NULL, 0)) return p;
    for (int p = 0; p < inputs; p++) if (rack_audio_can(r, from, to, p, NULL, 0)) return p;
    return -1;
}

bool rack_cable_cycle_port(rack_t *r, int k, int dir) {
    if (k < 0 || k >= r->n_cables || r->cable[k].kind != CABLE_AUDIO || dir == 0) return false;
    const rack_cable_t c = r->cable[k];
    const int from = rack_find_end(r, c.from), to = rack_find_end(r, c.to);
    const int inputs = to >= 0 && to < r->count ? rack_audio_inputs((module_type_t)r->slot[to].type) : 1;
    if (inputs < 2) return false;
    for (int i = k; i < r->n_cables - 1; i++) r->cable[i] = r->cable[i + 1];  // (out while the others are tried: rack_audio_can)
    r->n_cables--;
    int port = c.param;
    for (int step = 1; step < inputs; step++) {
        const int p = ((c.param + (dir > 0 ? step : -step)) % inputs + inputs) % inputs;
        if (rack_audio_can(r, from, to, p, NULL, 0)) { port = p; break; }
    }
    for (int i = r->n_cables; i > k; i--) r->cable[i] = r->cable[i - 1];     // back in its place (the menu holds its index)
    r->n_cables++;
    r->cable[k] = c;
    r->cable[k].param = (uint8_t)port;
    return port != c.param;
}

bool rack_mod_can(const rack_t *r, int from, int to, char *why, int n) {
    char name[8] = "";
    if (to >= 0 && to < r->count) rack_slot_name(r, to, name, sizeof name);
    if (from < 0 || from >= r->count || ((to < 0 || to >= r->count) && !(to == RACK_VOICE && rack_target_takes(r, to)))) return says(why, n, "No module there", name);
    if (from == to) return says(why, n, "Pick another module", name);
    if (!rack_can_target((module_type_t)r->slot[from].type)) return says(why, n, "It modulates nothing", name);
    if (!rack_target_takes(r, to)) return says(why, n, "%s takes no modulation", name);
    if (rack_mod_targets(r, from) >= RACK_MOD_MAX) return says(why, n, "6 targets at most", name);
    if (r->slot[from].tgt_id && r->n_cables >= RACK_CABLES) return says(why, n, "No room for more cables", name);
    if (to >= 0 && r->slot[from].type == MOD_FOLLOW && info[r->slot[to].type].audio && rack_slot_is_shared(r, to) && !rack_slot_is_shared(r, from)) {
        // a target that runs once makes the follower run once: its per-voice sources then need a voice bus
        rack_t *t = (rack_t *)r;                                                 // (added and taken out again: r is unchanged)
        if (t->n_cables >= RACK_CABLES) return says(why, n, "No room for more cables", name);
        t->cable[t->n_cables++] = (rack_cable_t){CABLE_MOD, r->slot[from].id, r->slot[to].id, 0, 0};
        const bool ok = graph_ok(t, why, n, name);
        t->n_cables--;
        if (!ok) return false;
    }
    return true;
}

bool rack_mod_connect(rack_t *r, int from, int to, int param) {
    if (!rack_mod_can(r, from, to, NULL, 0)) return false;
    rack_slot_t *s = &r->slot[from];
    if (!s->tgt_id || rack_target(r, s->tgt_id) == RACK_NONE) return rack_set_target(r, from, to, param);   // its first target
    if (param < 0 || param >= target_params(r, to)) return false;
    r->cable[r->n_cables++] = (rack_cable_t){CABLE_MOD, s->id, (uint8_t)id_of(r, to), (uint8_t)param, rack_target_unit(r, id_of(r, to), param)->def};
    return true;
}

void rack_cable_remove(rack_t *r, int k) {
    if (k < 0 || k >= r->n_cables) return;
    for (int i = k; i < r->n_cables - 1; i++) r->cable[i] = r->cable[i + 1];
    r->n_cables--;
}

void rack_cable_cycle_param(rack_t *r, int k, int dir) {
    if (k < 0 || k >= r->n_cables || r->cable[k].kind != CABLE_MOD) return;
    rack_cable_t *c = &r->cable[k];
    const int ti = rack_target(r, c->to);
    if (ti == RACK_NONE || !rack_target_takes(r, ti)) return;
    c->param = (uint8_t)next_param(r, ti, c->param, dir);
    c->amt = rack_target_unit(r, c->to, c->param)->def;
}

void rack_target_remove(rack_t *r, int slot) {
    rack_slot_t *s = &r->slot[slot];
    s->tgt_id = 0;
    s->tgt_param = 0;
    for (int k = 0; k < r->n_cables; k++) {
        if (r->cable[k].kind != CABLE_MOD || r->cable[k].from != s->id) continue;
        s->tgt_id = r->cable[k].to;                                             // its next cable becomes its first target
        s->tgt_param = r->cable[k].param;
        const int di = rack_depth_index((module_type_t)s->type);
        if (di >= 0) s->v[di] = r->cable[k].amt;
        rack_cable_remove(r, k);
        return;
    }
}

static const depth_unit_t du_level = {"", 0, 1, 0.05f, 1, 2};

static const depth_unit_t *cable_unit(const rack_t *r, const rack_cable_t *c) {
    return c->kind == CABLE_AUDIO ? &du_level : rack_target_unit(r, c->to, c->param);
}

bool rack_cable_adjust(rack_t *r, int k, int dir) {
    if (k < 0 || k >= r->n_cables) return false;
    return adjust_in(&r->cable[k].amt, cable_unit(r, &r->cable[k]), dir);
}

void rack_cable_format(const rack_t *r, int k, char *out, int n) {
    if (k < 0 || k >= r->n_cables) { snprintf(out, (size_t)n, "--"); return; }
    const rack_cable_t *c = &r->cable[k];
    if (c->kind == CABLE_AUDIO) snprintf(out, (size_t)n, "%.2f", (double)c->amt);
    else format_in(c->amt, cable_unit(r, c), out, n);
}

bool rack_depth_adjust(rack_t *r, int slot, int dir) {
    const int i = rack_depth_index((module_type_t)r->slot[slot].type);
    return i >= 0 && adjust_in(&r->slot[slot].v[i], unit_of(r, slot), dir);
}

void rack_depth_format(const rack_t *r, int slot, char *out, int n) {
    const int i = rack_depth_index((module_type_t)r->slot[slot].type);
    format_in(i >= 0 ? r->slot[slot].v[i] : 0, unit_of(r, slot), out, n);
}

float rack_depth_norm(const rack_t *r, int slot) {
    const int i = rack_depth_index((module_type_t)r->slot[slot].type);
    const depth_unit_t *u = unit_of(r, slot);
    const float v = i >= 0 ? r->slot[slot].v[i] : 0, f = (v - u->min) / (u->max - u->min);
    return f < 0 ? 0 : (f > 1 ? 1 : f);
}

static void depth_reset(rack_t *r, int slot) {
    const int i = rack_depth_index((module_type_t)r->slot[slot].type);
    if (i >= 0) r->slot[slot].v[i] = unit_of(r, slot)->def;
}

bool rack_ms_depth_adjust(const rack_t *r, int slot, ms_lane_t *l, int dir) {
    (void)slot;
    return adjust_in(&l->depth, rack_target_unit(r, l->tgt_id, l->tgt_param), dir);
}

void rack_ms_depth_format(const rack_t *r, ms_lane_t *l, char *out, int n) {
    format_in(l->depth, rack_target_unit(r, l->tgt_id, l->tgt_param), out, n);
}

/* ---------------- motion sequencer lanes ---------------- */

ms_pattern_t *rack_ms(rack_t *r, int slot) { return &r->ms[(int)r->slot[slot].v[MP_MS_POOL] % MS_POOL]; }
const ms_pattern_t *rack_ms_const(const rack_t *r, int slot) { return &r->ms[(int)r->slot[slot].v[MP_MS_POOL] % MS_POOL]; }

// What the engine mapper can realise (keep in step with rack_graph.cpp): oscillator pitch / level / PW, filter cutoff, saturation drive.
bool rack_ms_target_ok(module_type_t t, int param) {
    switch (t) {
        case MOD_OSC:    return param < 4;
        case MOD_SAMPLER: return param == 0;
        case MOD_FILTER: return param == 0;
        case MOD_SAT:    return param <= 1;
        case MOD_GAIN:   return param == 0;
        case MOD_GLITCH: return param <= 1;
        case MOD_MIXER:  return param < MX_INPUTS;
        case MOD_LIMIT:  return param == 0;
        case MOD_TRANSIENT: return param < 2;
        case MOD_CHORUS: return param < 3;
        default:         return param == rack_mix_param(t);
    }
}

void rack_ms_cycle_target(rack_t *r, int slot, int lane, int dir) {
    ms_lane_t *l = &rack_ms(r, slot)->lane[lane];
    // candidates: 0 = none, then (module, parameter) pairs in slot order
    int cand[1 + RACK_MAX * 4 + VP_COUNT][2], n = 1, cur = 0;
    cand[0][0] = 0; cand[0][1] = 0;
    for (int i = 0; i < r->count; i++) {
        if (i == slot) continue;
        for (int p = 0; p < info[r->slot[i].type].nparams; p++) {
            if (!rack_ms_target_ok((module_type_t)r->slot[i].type, p)) continue;
            cand[n][0] = r->slot[i].id; cand[n][1] = p;
            if (l->tgt_id == r->slot[i].id && l->tgt_param == p) cur = n;
            n++;
        }
    }
    for (int k = 0; rack_target(r, RACK_ID_VOICE) == RACK_VOICE && k < target_params(r, RACK_VOICE); k++) {
        const int p = strings(r) || k < VP_LEVEL1 ? k : VP_LEVEL1 + (k - VP_LEVEL1) / 2 + (k & 1) * DX7_OPS;   // (FM: its own two, then each operator's)
        cand[n][0] = RACK_ID_VOICE; cand[n][1] = p;
        if (l->tgt_id == RACK_ID_VOICE && l->tgt_param == p) cur = n;
        n++;
    }
    cur = (cur + dir + n) % n;
    l->tgt_id = (uint8_t)cand[cur][0];
    l->tgt_param = (uint8_t)cand[cur][1];
    l->depth = rack_target_unit(r, l->tgt_id, l->tgt_param)->def;
}

void rack_ms_target_name(const rack_t *r, const ms_lane_t *l, char *buf, int n) {
    int ti = l->tgt_id ? rack_target(r, l->tgt_id) : RACK_NONE;
    if (ti == RACK_NONE) { snprintf(buf, n, "--"); return; }
    char nm[8];
    rack_target_name(r, ti, l->tgt_param, nm, sizeof nm);
    snprintf(buf, n, "%s %s", nm, rack_target_param(r, ti, l->tgt_param));
}

bool rack_ms_adjust_step(ms_lane_t *l, int step, int dir) {
    int v = l->val[step] + dir * 5;
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    bool changed = v != l->val[step];
    l->val[step] = (uint8_t)v;
    return changed;
}

void rack_ms_toggle_step(ms_lane_t *l, int step) { l->active ^= (uint16_t)(1u << step); }

/* ---------------- module parameters ---------------- */

int rack_mparam_count(module_type_t t) { return info[t].nmp; }
const char *rack_mparam_label(module_type_t t, int i) { return info[t].mp[i].name; }

const char *rack_slot_mparam_label(const rack_slot_t *s, int i) {
    if (s->type == MOD_OSC && i == MP_OC_PW && rack_wave_id((int)s->v[MP_OC_WAVE]) >= OC_FIRST_ENGINE) return "Timb";
    return rack_mparam_label((module_type_t)s->type, i);
}

/* Sync: a Rate (or the delay's Time) in note lengths. The value keeps its Hz / ms; while Sync is on, what moves or shows it works on the length. */

int rack_sync_index(module_type_t t, int i) {
    switch (t) {
        case MOD_LFO:    return i == MP_LF_RATE ? MP_LF_SYNC : -1;
        case MOD_RANDOM: return i == MP_RN_RATE ? MP_RN_SYNC : -1;
        case MOD_TREM:   return i == MP_TR_RATE ? MP_TR_SYNC : -1;
        case MOD_PHASER: case MOD_FLANGER: return i == MP_PH_RATE ? MP_PH_SYNC : -1;
        case MOD_DELAY:  return i == MP_DL_TIME ? MP_DL_SYNC : -1;
        default:         return -1;
    }
}

// The Sync value that rules value i now (-1: none, or it is Off).
static int synced(const rack_slot_t *s, int i) {
    const int k = rack_sync_index((module_type_t)s->type, i);
    return k >= 0 && s->v[k] >= 0.5f ? k : -1;
}
static int sync_max(const rack_slot_t *s) { return s->type == MOD_DELAY ? DL_SYNCS : SYNCS; }
static bool sync_up_is_longer(const rack_slot_t *s) { return s->type == MOD_DELAY; }      // (a Time turned up is longer, a Rate turned up faster)
static bool sync_put(rack_slot_t *s, int k, int v) {
    const int most = sync_max(s);
    v = v < 1 ? 1 : v > most ? most : v;                                // (never to Off: that is the Sync value's own)
    if (v == (int)s->v[k]) return false;
    s->v[k] = (float)v;
    return true;
}

int rack_sync_len(const rack_slot_t *s) {
    for (int i = 0; i < info[s->type].nmp; i++) {
        const int k = synced(s, i);
        if (k >= 0) return (int)s->v[k] + (s->type == MOD_DELAY ? SYNCS - DL_SYNCS : 0);
    }
    return 0;
}

float rack_sync_beats(const rack_slot_t *s) {
    static const uint16_t u[SYNCS + 1] = {0, 1536, 768, 384, 192, 144, 96, 72, 64, 48, 36, 32, 24, 18, 16, 12, 8, 6, 4};      // (tempo_sync.h's, 1/48 beat)
    const int n = rack_sync_len(s);
    return n > SYNCS ? 0.0f : (float)u[n] / 48.0f;
}

float rack_chorus_hz(const rack_slot_t *s) {
    static const float hz[4] = {0, 0.513f, 0.863f, 9.75f};             // (the engine's: fx_modules.cpp Chorus)
    return hz[(int)s->v[MP_CH_MODE] & 3] * s->v[MP_CH_RATE];
}

bool rack_mparam_adjust(rack_slot_t *s, int i, int dir) {
    const int sy = synced(s, i);
    if (sy >= 0) return sync_put(s, sy, (int)s->v[sy] + (sync_up_is_longer(s) ? -dir : dir));
    const float nv = pdesc_step(&info[s->type].mp[i], s->v[i], dir, g_fine_step);    // (an enumeration keeps its steps)
    if (nv == s->v[i]) return false;
    s->v[i] = nv;
    return true;
}

const param_desc_t *rack_mparam_desc(module_type_t t, int i) { return t < MOD_TYPE_COUNT && i >= 0 && i < info[t].nmp ? &info[t].mp[i] : NULL; }

bool rack_mparam_is_continuous(module_type_t t, int i) { return i >= 0 && i < info[t].nmp && pdesc_is_continuous(&info[t].mp[i]); }

float rack_mparam_norm(const rack_slot_t *s, int i) {
    const int sy = synced(s, i);
    if (sy >= 0) {
        const float n = (s->v[sy] - 1.0f) / (float)(sync_max(s) - 1);
        return sync_up_is_longer(s) ? 1.0f - n : n;
    }
    const mp_t *d = &info[s->type].mp[i];
    return pdesc_is_continuous(d) ? pdesc_to_norm(d, s->v[i]) : 0.0f;
}

// Back to the value a new module starts with (insert_raw). Not the sampler's File nor the motion sequencer's pool: they are not values.
static bool keeps_value(const rack_slot_t *s, int i) { return (s->type == MOD_SAMPLER && i == MP_SM_FILE) || (s->type == MOD_MSEQ && i == MP_MS_POOL); }

bool rack_mparam_reset(rack_slot_t *s, int i) {
    if (s->type >= MOD_TYPE_COUNT || i < 0 || i >= info[s->type].nmp || keeps_value(s, i)) return false;
    const int sy = synced(s, i);                               // (a synced Rate back to its value as new: free, too)
    if (sy >= 0) s->v[sy] = 0;
    const float d = info[s->type].mp[i].def;
    if (s->v[i] == d) return sy >= 0;
    s->v[i] = d;
    return true;
}

bool rack_slot_reset(rack_t *r, int slot) {
    if (slot < 0 || slot >= r->count) return false;
    bool any = false;
    for (int i = 0; i < MOD_PARAM_MAX; i++) any |= rack_mparam_reset(&r->slot[slot], i);
    return any;
}

bool rack_mparam_set_norm(rack_slot_t *s, int i, float n) {
    const mp_t *d = &info[s->type].mp[i];
    if (!pdesc_is_continuous(d)) return false;
    const int sy = synced(s, i);
    if (sy >= 0) {
        n = n < 0 ? 0 : n > 1 ? 1 : n;
        return sync_put(s, sy, 1 + (int)((sync_up_is_longer(s) ? 1.0f - n : n) * (float)(sync_max(s) - 1) + 0.5f));
    }
    const float nv = pdesc_from_norm(d, n);                    // to the precision shown: semitones, cents, counts stay whole
    if (nv == s->v[i]) return false;
    s->v[i] = nv;
    return true;
}

void rack_mparam_format(const rack_slot_t *s, int i, char *out, int n) {
    const mp_t *d = &info[s->type].mp[i];
    const float v = s->v[i];
    if (d->curve != PARAM_ENUM && s->type == MOD_SAMPLER && i == MP_SM_SLICE && v < 0.5f) { snprintf(out, n, "All"); return; }
    const int sy = synced(s, i);
    if (sy >= 0) { pdesc_format(&info[s->type].mp[sy], s->v[sy], out, (size_t)n); return; }
    if (s->type == MOD_CHORUS && i == MP_CH_RATE) {             // "x1.0 0.51Hz"
        const float hz = rack_chorus_hz(s);
        if (hz > 0) snprintf(out, n, "x%.*f %.*fHz", v < 1 ? 2 : 1, v, hz < 10 ? 2 : 1, hz);
        else snprintf(out, n, "x%.*f", v < 1 ? 2 : 1, v);
        return;
    }
    pdesc_format(d, v, out, (size_t)n);
}
