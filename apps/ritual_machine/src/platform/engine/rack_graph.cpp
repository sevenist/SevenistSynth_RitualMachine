#include "platform/engine/rack_graph.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include "control/scale.h"
#include "engine/core/engine.h"
#include "engine/modules/builtin.h"
#include "engine/modules/fx_modules.h"
#include "engine/modules/fx2_modules.h"
#include "engine/modules/motion_seq.h"
#include "engine/modules/mi_osc.h"
#include "engine/modules/osc_engines.h"
#include "engine/modules/para_modules.h"
#include "engine/modules/sampler_modules.h"
#include "engine/modules/strings_modules.h"
#include "engine/modules/synth_modules.h"
#include "platform/engine/dx7_convert.h"
#include "platform/engine/fm_patch_gain.h"

namespace sc {
namespace {

constexpr int kSemi = 256;
constexpr int kFadeMs = 20;     // the release fade of a voice path with no amplitude envelope of its own (ADR-054; 8 ms ticked on a bass note, 2026-12-24)

q15 q(double x) { return static_cast<q15>(std::lround(std::fmax(-1.0, std::fmin(1.0, x)) * 32767.0)); }
// A modulation cable's depth. Full scale is nudged to 32766: an exactly unity cable is wired straight through with no gain stage, so moving the
// depth knob onto or off the maximum would need a full graph rebuild (an audible stall) instead of a live gain change.
q15 qd(double x) { const q15 v = q(x); return v == kUnity ? static_cast<q15>(kUnity - 1) : v; }
int32_t hz_pitch(double hz) { return static_cast<int32_t>(std::lround(69.0 * kSemi + 12.0 * kSemi * std::log2(hz / 440.0))); }

// A rack filter type (FILT_*) as Filter parameters: the SVF types set mode / slope / a Q boost; the light ones (LP6, Ladr, ChLP) set the
// algorithm and pass the rack's Res (Q 0.5..10) as 0..1. Every type is a parameter change of the same node (switching type never rebuilds).
void filter_params(NodeDesc *f, int type, double cut_hz, double res_q) {
    static const int mode[FILT_COUNT] = {FLTM_LP, FLTM_LP, FLTM_BP, FLTM_HP, FLTM_LP, FLTM_NOTCH, FLTM_LP, FLTM_LP, FLTM_LP, FLTM_AP};
    static const int algo[FILT_COUNT] = {FLTA_SVF, FLTA_SVF, FLTA_SVF, FLTA_SVF, FLTA_SVF, FLTA_SVF, FLTA_LP6, FLTA_LADDER, FLTA_CHAM, FLTA_SVF};
    const int sections = type == FILT_LP24 ? 2 : 1;
    f->param[FLT_MODE] = mode[type];
    f->param[FLT_SECTIONS] = sections;
    f->param[FLT_ALGO] = algo[type];
    f->param[FLT_CUTOFF] = hz_pitch(cut_hz);
    if (algo[type] != FLTA_SVF) {
        f->param[FLT_RES] = q((res_q - 0.5) / 9.5);
    } else {
        const double q_last = sections == 2 ? 1.30656 : 0.70711;
        const double boost = (res_q / q_last - 1.0) / 15.0;           // Q of the last section = Butterworth Q x (1 + 15 res)
        f->param[FLT_RES] = q(boost > 0.0 ? boost : 0.0);
    }
}
int32_t filter_fmq(const rack_slot_t &s) { const int q = static_cast<int>(s.v[MP_FL_FMQ]); return q < FLTQ_EXACT ? FLTQ_EXACT : (q > FLTQ_EVERY4 ? FLTQ_EVERY4 : q); }   // Hi Mid Lo = the engine's order
int32_t filter_clip(const rack_slot_t &s) { return std::max<int32_t>(FLTC_HARD, std::min<int32_t>(FLTC_ROOM, static_cast<int32_t>(s.v[MP_FL_CLIP]))); }      // Hard Soft Room = the engine's order
int32_t ms_i(double ms) { return static_cast<int32_t>(std::lround(ms < 1 ? 1 : ms)); }

struct B {
    GraphDesc &g;
    const Registry &reg;
    bool ok = true;
    NodeDesc *add(int id, int type) {
        NodeDesc *n = g.add_node(reg, id, type);
        if (!n) ok = false;
        return n;
    }
    void cable(int src, int sp, int dst, Dst kind, int dp, q15 depth = kUnity, bool delayed = false) { if (!g.connect(src, sp, dst, kind, dp, depth, delayed)) ok = false; }
};

int node_of(int rack_id) { return rack_module_node(rack_id); }

int osc_wave(int w) {
    static const int map[6] = {WAVE_SINE_, WAVE_PULSE_, WAVE_SAW_DOWN_, WAVE_SAW_, WAVE_TRI_, WAVE_NOISE_};   // Sine Pulse SawDn SawUp Tri Noise
    return map[w < 0 ? 0 : (w > 5 ? 5 : w)];
}
int lfo_shape(int s) {
    static const int map[4] = {LFOS_SINE, LFOS_TRI, LFOS_SAW_DOWN, LFOS_SQUARE};
    return map[s < 0 ? 0 : (s > 3 ? 3 : s)];
}

struct Target { int node; int param; bool supported; int node2 = 0; };   // node2: the right channel's node of a pair (0 = none)

// Where a modulator's cable lands and how many of the rack's depth units (st / oct / %) a full-scale signal means there. The engine modules'
// own modulation ranges are set to match when their nodes are built (OSC_PITCH_MOD 96 st, FLT_CUT_MOD 8 oct, SHP_DRIVE_MOD 4 oct).
struct DepthTarget { int dst; double range; };
int mix_dst(int type) {                                                       // the engine node's Mix parameter
    switch (type) {
        case MOD_SAT: return SHP_MIX;       case MOD_COMB: return CMB_MIX;      case MOD_RING: return SFT_MIX;
        case MOD_PHASER: return PHS_MIX;    case MOD_FLANGER: return FLG_MIX;   case MOD_DELAY: return DLY_MIX;
        case MOD_REVERB: return RVB_MIX;    case MOD_CHORUS: return CHR_MIX;    case MOD_SPECTRAL: return SPX_MIX;
        case MOD_CAB: return CNV_MIX;       case MOD_ENSEMBLE: return ENS_MIX;  case MOD_HADAMARD: return HDM_MIX;
        case MOD_GLITCH: return GLT_MIX;
        default: return -1;
    }
}
bool depth_target(const rack_slot_t &t, int param, bool supported, DepthTarget &out) {
    if (!supported) return false;
    if (param == rack_mix_param(static_cast<module_type_t>(t.type)) && mix_dst(t.type) >= 0) {   // a Mix: full scale = its whole range (ModLine)
        out = DepthTarget{mix_dst(t.type), 100.0};
        return true;
    }
    switch (t.type) {
        case MOD_OSC:
            if (param == 4) {                                                                      // Fine: cents (a full cable = 100)
                const int w = rack_wave_id(static_cast<int>(t.v[MP_OC_WAVE]));
                out = DepthTarget{w >= OC_FIRST_MI ? static_cast<int>(MI_FINE) : (w >= OC_FIRST_ENGINE ? static_cast<int>(OSCX_FINE) : static_cast<int>(OSC_FINE)), 100.0};
                return true;
            }
            if (rack_wave_id(static_cast<int>(t.v[MP_OC_WAVE])) >= OC_FIRST_MI) {                  // a Mutable Instruments model: the same four
                static const int dst[4] = {MI_PITCH, MI_LEVEL, MI_TIMBRE, MI_MORPH_P};
                out = DepthTarget{dst[param & 3], param == 0 ? 96.0 : 100.0};
                return param < 4;
            }
            if (rack_wave_id(static_cast<int>(t.v[MP_OC_WAVE])) >= OC_FIRST_ENGINE) {              // an engine: pitch, level, timbre, morph
                static const int dst[4] = {OSCX_PITCH, OSCX_LEVEL, OSCX_TIMBRE, OSCX_MORPH};
                out = DepthTarget{dst[param & 3], param == 0 ? 96.0 : 100.0};
                return param < 4;
            }
            out = param == 0 ? DepthTarget{OSC_PITCH, 96.0} : (param == 1 ? DepthTarget{OSC_LEVEL, 100.0} : DepthTarget{OSC_PW, 100.0});
            return param < 3;
        case MOD_SAMPLER: out = DepthTarget{SMPR_TUNE, 96.0}; return param == 0;
        case MOD_FILTER:  out = DepthTarget{FLT_CUTOFF, 8.0}; return param == 0;
        case MOD_SAT:     out = DepthTarget{SHP_DRIVE, 4.0}; return param == 0;
        case MOD_GAIN:    out = DepthTarget{GAIN_LEVEL, 100.0}; return param == 0;
        case MOD_GLITCH:  out = DepthTarget{GLT_ACT, 100.0}; return param == 0;
        case MOD_LIMIT:   out = DepthTarget{LIM_DRIVE, static_cast<double>(kLimiterModDb)}; return param == 0;   // Drv: dB (a full cable 24 dB)
        case MOD_TRANSIENT: out = DepthTarget{param == 0 ? static_cast<int>(TSH_ATTACK) : static_cast<int>(TSH_SUSTAIN), 100.0}; return param < 2;   // % (a full cable 100 %)
        case MOD_CHORUS:  out = param == 1 ? DepthTarget{CHR_RATE, 4.0} : DepthTarget{CHR_DEPTH, 100.0}; return param == 1 || param == 2;   // Rate: octaves, Dpth: % of the mode's
        case MOD_MIXER:   out = DepthTarget{param, 100.0}; return param >= 0 && param < MX_INPUTS;   // an input's level (Mix4 lvl1..4)
        // The processors' inputs (a value: its base plus the cables): a full cable is 2.0 (the node's convention), so a Dpth of 1 passes the source
        case MOD_SLEW:    out = DepthTarget{SLW_IN, 2.0}; return param == 0;
        case MOD_MATH:    out = DepthTarget{param == 0 ? static_cast<int>(MTH_A) : static_cast<int>(MTH_B), 2.0}; return param == 0 || param == 1;
        case MOD_FUNC:    out = DepthTarget{FNC_IN, 2.0}; return param == 0;
        case MOD_RANGE:   out = DepthTarget{RNG_IN, 2.0}; return param == 0;
        case MOD_QUANT:   out = DepthTarget{QNT_IN, 2.0}; return param == 0;
        default:          return false;
    }
}

// The voice's parameters: FM's (VP_*; ADR-058) on the Dx7 node, Strings' (VS_*; ADR-059) on its module (a full cable on the detune: 100 cents).
DepthTarget voice_target(bool str, int param) {
    if (str) {
        static const DepthTarget vs[VS_COUNT] = {{STR_PITCH, 96.0}, {STR_DETUNE, 100.0}, {STR_PW, 100.0}, {STR_LEVEL, 100.0}, {STR_LP_CUT, 8.0}};
        return vs[param];
    }
    return param == VP_PITCH ? DepthTarget{DX7_PITCH, 96.0} : param == VP_FB ? DepthTarget{DX7_FB, 100.0}
           : param < VP_RATIO1 ? DepthTarget{DX7_LEVEL1 + (param - VP_LEVEL1), 100.0} : DepthTarget{DX7_RATIO1 + (param - VP_RATIO1), 96.0};
}
constexpr int kVoiceT = RACK_MAX;       // its place among the targets, after the slots'

// A cable from a node's output port at a gain (the pads' chains).
struct Src { int node, port; q15 g; };

int32_t fx_rate(double hz) { return static_cast<int32_t>(std::lround(12.0 * kSemi * std::log2(hz))); }   // the FX nodes' rate unit

void sat_params(NodeDesc *n, const rack_slot_t &s) {
    n->param[SHP_MODE] = static_cast<int>(s.v[MP_SA_MODE]) % SHPM_N;        // the rack's list is the engine's order
    const auto oct_q8 = [](float db) { return static_cast<int32_t>(std::lround(db / 6.0205999 * 256.0)); };   // dB -> 1/256 octave of gain
    n->param[SHP_DRIVE] = oct_q8(s.v[MP_SA_DRIVE]);
    n->param[SHP_OUT] = oct_q8(s.v[MP_SA_OUT]);
    n->param[SHP_MIX] = q(s.v[MP_SA_MIX]);
    n->param[SHP_AUTO] = s.v[MP_SA_AUTO] >= 0.5f ? 1 : 0;
    n->param[SHP_BITS] = static_cast<int32_t>(std::lround(s.v[MP_SA_BITS]));
    n->param[SHP_RATE] = s.v[MP_SA_RATE] >= 48000 ? 17 * 12 * kSemi : fx_rate(s.v[MP_SA_RATE]);   // the knob's top: off at any sample rate
    n->param[SHP_DRIVE_MOD] = 4 * 256;                                       // cable depth = octaves / 4
}

void filter_env_params(NodeDesc *e, const rack_slot_t &s) {
    e->param[ENV_ATTACK] = ms_i(s.v[MP_FL_A]); e->param[ENV_DECAY] = ms_i(s.v[MP_FL_D]);
    e->param[ENV_SUSTAIN] = q(s.v[MP_FL_S]); e->param[ENV_RELEASE] = ms_i(s.v[MP_FL_R]);
    e->param[ENV_A_CURVE] = q(s.v[MP_FL_ACV] / 100.0); e->param[ENV_D_CURVE] = q(s.v[MP_FL_DCV] / 100.0); e->param[ENV_R_CURVE] = q(s.v[MP_FL_RCV] / 100.0);
}

// The engine node of an FX module: the stereo global one, or the mono per-voice one of a cheap effect (-1: none, a heavy effect per voice).
int fx_type(int mod, bool voice) {
    switch (mod) {
        case MOD_TREM:     return voice ? T_TREMOLO_V : T_TREMOLO;
        case MOD_EQ:       return voice ? T_EQ3_V : T_EQ3;
        case MOD_RING:     return voice ? T_SHIFTER_V : T_SHIFTER;
        case MOD_PHASER:   return voice ? T_PHASER_V : T_PHASER;
        case MOD_FLANGER:  return voice ? T_FLANGER_V : T_FLANGER;
        case MOD_COMP:     return voice ? T_COMP_V : T_COMP;
        case MOD_DELAY:    return voice ? -1 : T_DELAY;
        case MOD_REVERB:   return voice ? -1 : T_REVERB;
        case MOD_CHORUS:   return voice ? -1 : T_CHORUS;
        case MOD_SPECTRAL: return voice ? -1 : T_SPECTRAL;
        case MOD_CAB:      return voice ? -1 : T_CONV;
        case MOD_ENSEMBLE: return voice ? -1 : T_ENSEMBLE;
        case MOD_HADAMARD: return voice ? -1 : T_HADAMARD;
        case MOD_GAIN:     return voice ? T_GAIN_V : T_GAIN;
        case MOD_GLITCH:   return voice ? -1 : T_GLITCH;
        case MOD_LIMIT:    return voice ? T_LIMITER_V : T_LIMITER;
        case MOD_TRANSIENT: return voice ? T_TRANSIENT_V : T_TRANSIENT;
        case MOD_SCOPE:    return voice ? T_SCOPE_V : T_SCOPE;
        case MOD_LOOPER:   return voice ? -1 : T_LOOPER;
        default:           return -1;
    }
}

// An FX module's values (the rack's units, rack.c) as its engine node's parameters (the same for the stereo and the per-voice version).
void fx_params(NodeDesc *n, const rack_slot_t &s) {
    const float *v = s.v;
    switch (s.type) {
        case MOD_CHORUS:
            n->param[CHR_MODE] = static_cast<int32_t>(v[MP_CH_MODE]); n->param[CHR_MIX] = q(v[MP_CH_MIX]);
            n->param[CHR_RATE] = static_cast<int32_t>(std::lround(3072.0 * std::log2(std::max(0.1f, v[MP_CH_RATE]))));
            n->param[CHR_DEPTH] = static_cast<int32_t>(std::lround(v[MP_CH_DEPTH] * 40.96));
            break;
        case MOD_PHASER:
            n->param[PHS_RATE] = fx_rate(v[MP_PH_RATE]); n->param[PHS_DEPTH] = q(v[MP_PH_DEPTH]); n->param[PHS_FEEDBACK] = q(v[MP_PH_FB] / 100.0); n->param[PHS_MIX] = q(v[MP_PH_MIX]);
            n->param[PHS_SYNC] = rack_sync_len(&s);
            break;
        case MOD_FLANGER:
            n->param[FLG_RATE] = fx_rate(v[MP_PH_RATE]); n->param[FLG_DEPTH] = q(v[MP_PH_DEPTH]); n->param[FLG_FEEDBACK] = q(v[MP_PH_FB] / 100.0); n->param[FLG_MIX] = q(v[MP_PH_MIX]);
            n->param[FLG_SYNC] = rack_sync_len(&s);
            break;
        case MOD_TREM:
            n->param[TRM_RATE] = fx_rate(v[MP_TR_RATE]); n->param[TRM_DEPTH] = q(v[MP_TR_DEPTH]);
            n->param[TRM_SHAPE] = static_cast<int32_t>(v[MP_TR_SHAPE]); n->param[TRM_MODE] = static_cast<int32_t>(v[MP_TR_MODE]);
            n->param[TRM_SYNC] = rack_sync_len(&s);
            break;
        case MOD_COMP:
            n->param[CMP_THRESH] = static_cast<int32_t>(std::lround(v[MP_CP_THR])); n->param[CMP_RATIO] = static_cast<int32_t>(std::lround(v[MP_CP_RATIO] * 10.0));
            n->param[CMP_ATTACK] = 5; n->param[CMP_RELEASE] = static_cast<int32_t>(std::lround(v[MP_CP_REL]));
            n->param[CMP_MAKEUP] = static_cast<int32_t>(std::lround(v[MP_CP_GAIN]));
            n->param[CMP_KEYHP] = rack_comp_keyhp(static_cast<int>(v[MP_CP_KHP]));
            break;
        case MOD_EQ:
            n->param[EQ_LOW] = static_cast<int32_t>(std::lround(v[MP_EQ_LOW] * 10.0)); n->param[EQ_MID] = static_cast<int32_t>(std::lround(v[MP_EQ_MID] * 10.0));
            n->param[EQ_MIDF] = hz_pitch(v[MP_EQ_MIDF]); n->param[EQ_HIGH] = static_cast<int32_t>(std::lround(v[MP_EQ_HIGH] * 10.0));
            break;
        case MOD_RING:
            n->param[SFT_MODE] = static_cast<int32_t>(v[MP_RG_MODE]); n->param[SFT_FREQ] = fx_rate(v[MP_RG_FREQ]); n->param[SFT_MIX] = q(v[MP_RG_MIX]);
            break;
        case MOD_DELAY:
            n->param[DLY_TIME] = static_cast<int32_t>(std::lround(v[MP_DL_TIME])) * 16;
            n->param[DLY_FEEDBACK] = std::min<int32_t>(q(v[MP_DL_FB]), 31000);
            n->param[DLY_MIX] = q(v[MP_DL_MIX]);
            n->param[DLY_PINGPONG] = static_cast<int32_t>(v[MP_DL_PONG]);
            n->param[DLY_SYNC] = rack_sync_len(&s);
            break;
        case MOD_REVERB:
            n->param[RVB_MIX] = q(v[MP_RV_MIX]);
            n->param[RVB_DECAY] = std::min<int32_t>(q(v[MP_RV_DEC]), 32400);
            n->param[RVB_SIZE] = q(v[MP_RV_SIZE]);
            n->param[RVB_DAMP] = 130 * kSemi - static_cast<int32_t>(std::lround(v[MP_RV_DAMP] * 75.0 * kSemi));
            n->param[RVB_PREDELAY] = 20;
            n->param[RVB_QUALITY] = v[MP_RV_QUAL] > 0.5f ? 1 : 0;
            n->param[RVB_STEREO] = v[MP_RV_OUT] > 0.5f ? 1 : 0;
            break;
        case MOD_HADAMARD:
            n->param[HDM_MIX] = q(v[MP_HD_MIX]);
            n->param[HDM_DECAY] = static_cast<int32_t>(std::lround(v[MP_HD_DEC] * 1000.0));              // ms of T60
            n->param[HDM_SIZE] = q(v[MP_HD_SIZE]); n->param[HDM_DAMP] = q(v[MP_HD_DAMP]);
            n->param[HDM_DIFF] = q(v[MP_HD_DIFF]); n->param[HDM_MOD] = q(v[MP_HD_MOD]);
            break;
        case MOD_GAIN:
            n->param[GAIN_LEVEL] = q(v[MP_GN_LVL]); n->param[GAIN_TRIM] = static_cast<int32_t>(std::lround(v[MP_GN_GAIN] * 10.0));
            break;
        case MOD_LIMIT:
            n->param[LIM_DRIVE] = static_cast<int32_t>(std::lround(v[MP_LM_DRIVE] * 10.0)); n->param[LIM_CEIL] = static_cast<int32_t>(std::lround(v[MP_LM_CEIL] * 10.0));
            n->param[LIM_RELEASE] = static_cast<int32_t>(std::lround(v[MP_LM_REL]));
            break;
        case MOD_TRANSIENT:
            n->param[TSH_ATTACK] = static_cast<int32_t>(std::lround(v[MP_TS_ATK])); n->param[TSH_SUSTAIN] = static_cast<int32_t>(std::lround(v[MP_TS_SUS]));
            n->param[TSH_SPEED] = static_cast<int32_t>(v[MP_TS_SPD]); n->param[TSH_OUT] = static_cast<int32_t>(std::lround(v[MP_TS_OUT] * 10.0));
            break;
        case MOD_LOOPER:
            n->param[LPR_MODE] = static_cast<int32_t>(v[MP_LP_MODE]); n->param[LPR_LENGTH] = static_cast<int32_t>(v[MP_LP_LEN]);
            n->param[LPR_LEVEL] = q(v[MP_LP_LVL]); n->param[LPR_FEEDBACK] = q(v[MP_LP_FB]);
            break;
        case MOD_GLITCH:
            n->param[GLT_MODE] = static_cast<int32_t>(v[MP_GL_MODE]); n->param[GLT_ACT] = q(v[MP_GL_ACT]);
            n->param[GLT_DIV] = static_cast<int32_t>(v[MP_GL_DIV]); n->param[GLT_MIX] = q(v[MP_GL_MIX]); n->param[GLT_DECAY] = q(v[MP_GL_DEC]);
            break;
        case MOD_ENSEMBLE:
            n->param[ENS_RATE] = static_cast<int32_t>(std::lround(v[MP_ES_RATE] * 100.0));   // hundredths of Hz
            n->param[ENS_DEPTH] = q(v[MP_ES_DEPTH]); n->param[ENS_SHIMMER] = q(v[MP_ES_SHIM]); n->param[ENS_MIX] = q(v[MP_ES_MIX]);
            break;
        case MOD_SPECTRAL: {                                              // mono STFT on (L + R) / 2, each channel keeps its dry
            auto note = [](double hz) { return std::max<int32_t>(0, std::min<int32_t>(135 * kSemi, hz_pitch(hz))); };
            n->param[SPX_MODE] = static_cast<int32_t>(v[MP_SP_MODE]); n->param[SPX_SHIFT] = static_cast<int32_t>(std::lround(v[MP_SP_SHIFT])) * kSemi;
            n->param[SPX_AMOUNT] = q(v[MP_SP_AMT]); n->param[SPX_MIX] = q(v[MP_SP_MIX]); n->param[SPX_FREEZE] = static_cast<int32_t>(v[MP_SP_HOLD]);
            n->param[SPX_LO] = note(v[MP_SP_LO]); n->param[SPX_HI] = note(v[MP_SP_HI]); n->param[SPX_STEREO] = 1;
        } break;
        case MOD_CAB:
            n->param[CNV_IR] = static_cast<int32_t>(v[MP_CB_IR]); n->param[CNV_LENGTH] = static_cast<int32_t>(std::lround(v[MP_CB_LEN]));
            n->param[CNV_MIX] = q(v[MP_CB_MIX]); n->param[CNV_LEVEL] = q(v[MP_CB_LEVEL]);
            break;
        default: break;
    }
}

}  // namespace

// The Pads section: Pads (buses Dry / A / B / C) -> the chains in the routing's order -> MasterOut. A chain is the rack's shared
// builder without its envelopes: a filter or a saturator is a node per channel, an effect its stereo node.
bool pads_graph_build(const rack_t &fx, const synth_config_t &cfg, const Registry &reg, RackGraph &out, uint16_t punch_off) {
    out.g = GraphDesc{};
    out.fm = false;
    out.ms_count = 0;
    out.conv_count = 0;
    B b{out.g, reg};
    if (!b.add(RP_PADS, T_PADS)) return false;
    NodeDesc *ma = b.add(RP_MASTER, T_MASTER_OUT);
    if (!ma) return false;
    const bool boost = cfg.volume > 1.0f;                                    // (as the synth's master)
    ma->param[0] = q(boost ? cfg.volume * 0.5f : cfg.volume);
    ma->param[1] = boost ? 1 : 0;
    ma->param[2] = cfg.mono;
    ma->param[MO_LIMIT] = master_limit_db(cfg);
    struct Sig { Src L[kMaxFanIn], R[kMaxFanIn]; int n = 0; };              // a stereo signal as cables
    auto add = [](Sig &to, const Sig &from) { for (int k = 0; k < from.n && to.n < kMaxFanIn; k++) { to.L[to.n] = from.L[k]; to.R[to.n] = from.R[k]; to.n++; } };
    auto bus = [](int k) { Sig s; s.L[0] = Src{RP_PADS, 2 * k, kUnity}; s.R[0] = Src{RP_PADS, 2 * k + 1, kUnity}; s.n = 1; return s; };
    auto take = [&](const Src *src, int n, int dst, int port) { for (int k = 0; k < n; k++) b.cable(src[k].node, src[k].port, dst, Dst::In, port, src[k].g); };
    auto punch = [&](int row, int place, const Sig &dry, Sig &wet) {         // a module's punch switch: `wet` becomes its output
        if (place >= RACK_FX_SLOTS) return;
        const int bit = row * RACK_FX_SLOTS + place, id = RP_PUNCH + bit;
        NodeDesc *n = b.add(id, T_PUNCH);
        if (!n) return;
        n->param[PUNCH_ON] = punch_off >> bit & 1 ? 0 : 1;
        take(dry.L, dry.n, id, 0);
        take(dry.R, dry.n, id, 1);
        take(wet.L, wet.n, id, 2);
        take(wet.R, wet.n, id, 3);
        wet.L[0] = Src{id, 0, kUnity}; wet.R[0] = Src{id, 1, kUnity}; wet.n = 1;
    };
    auto chain = [&](int row, Sig in) {                                      // the chain's modules on `in`: what comes out
        int next = 0;                                                        // the module's place in the row
        for (int i = 0; i < fx.count; i++) {
            const rack_slot_t &s = fx.slot[i];
            if (s.row != row) continue;
            const int place = next++;
            if (!in.n) continue;
            const int id = RP_MODULES + 2 * (s.id % 100);
            const Sig dry = in;
            if (s.type == MOD_FILTER || s.type == MOD_SAT) {
                const bool flt = s.type == MOD_FILTER;
                const int type = flt ? static_cast<int>(s.v[MP_FL_TYPE]) : 0;
                if (flt && type == FILT_OFF) continue;
                const int nt = flt ? T_FILTER_G : T_SHAPER_G;
                NodeDesc *l = b.add(id, nt), *r = b.add(id + 1, nt);
                if (!l || !r) continue;
                for (NodeDesc *n : {l, r}) {
                    if (flt) { filter_params(n, type < FILT_COUNT ? type : FILT_LP, s.v[MP_FL_CUT], s.v[MP_FL_RES]); n->param[FLT_CLIP] = filter_clip(s); }
                    else sat_params(n, s);
                }
                take(in.L, in.n, id, 0);
                take(in.R, in.n, id + 1, 0);
                in.L[0] = Src{id, 0, kUnity}; in.R[0] = Src{id + 1, 0, kUnity}; in.n = 1;
                punch(row, place, dry, in);
                continue;
            }
            const int t = fx_type(s.type, false);
            NodeDesc *n = t >= 0 ? b.add(id, t) : nullptr;
            if (!n) continue;
            fx_params(n, s);
            if (s.type == MOD_CAB && out.conv_count < RackGraph::kMaxConv) {
                out.conv_node[out.conv_count] = id; out.conv_ir[out.conv_count] = n->param[CNV_IR]; out.conv_len[out.conv_count] = n->param[CNV_LENGTH];
                out.conv_count++;
            }
            take(in.L, in.n, id, 0);
            take(in.R, in.n, id, 1);
            if (s.type == MOD_COMP && s.v[MP_CP_KEY] > 0.5f) {                 // a sidechain: the Dry / A / B / C bus the pads send to is the key
                const Sig k = bus(static_cast<int>(s.v[MP_CP_KEY]) - 1);
                take(k.L, k.n, id, 2);
                take(k.R, k.n, id, 3);
            }
            in.L[0] = Src{id, 0, kUnity}; in.R[0] = Src{id, 1, kUnity}; in.n = 1;
            punch(row, place, dry, in);
        }
        return in;
    };
    Sig mix = bus(0);                                                        // the output: Dry and what the chains leave
    const Sig a = chain(0, bus(1));
    Sig in_b = bus(2), in_c = bus(3);
    switch (fx.fx_route) {
        default:                                                             // A / B / C: side by side
            add(mix, a); add(mix, chain(1, in_b)); add(mix, chain(2, in_c));
            break;
        case RACK_ROUTE_AB_C:                                                // A into B; C beside them
            add(in_b, a);
            add(mix, chain(1, in_b)); add(mix, chain(2, in_c));
            break;
        case RACK_ROUTE_ABC: {                                               // A into B into C
            add(in_b, a);
            add(in_c, chain(1, in_b));
            add(mix, chain(2, in_c));
        } break;
        case RACK_ROUTE_AC_AB:                                               // A, then C and B side by side
            add(in_b, a); add(in_c, a);
            add(mix, chain(1, in_b)); add(mix, chain(2, in_c));
            break;
    }
    take(mix.L, mix.n, RP_MASTER, 0);
    take(mix.R, mix.n, RP_MASTER, 1);
    return b.ok;
}

// The synth (ADR-054): the rack's graph as the engine's. The audio is the rack's audio cables: each module is built after what feeds it,
// per voice or once (rack_slot_is_shared); where per-voice audio enters something that runs once (a module's input, or OUT) the voices
// are summed on a voice bus (VoiceOut input b -> BusIn b, 4 of them). A module that runs once is mono until a stereo input reaches it,
// then a filter, a saturator or a mixer is a node per channel and an effect its stereo node. FM, Strings and Input: only the part that
// runs once is built, fed by their voice where rack_voice_into says. Then the followers, the modulators (each where its target runs) and
// the motion sequencers.
bool rack_graph_build(const rack_t &rack, const synth_params_t &params, const Registry &reg, RackGraph &out,
                      const int16_t *slot_of_file, int n_files, const RackTrack *track) {
    out.g = GraphDesc{};
    out.fm = synth_type_is_fm(rack.cfg.type);
    out.ms_count = 0;
    out.conv_count = 0;
    out.str = false;
    out.copies = StrCopies{};
    out.pans = VoicePans{};
    B b{out.g, reg};
    const synth_config_t &cfg = rack.cfg;
    const bool modular = synth_type_is_rack(cfg.type);
    const int count = std::min(rack.count, RACK_MAX);
    Target tgt[RACK_MAX + 1];                                        // where a modulator aimed at slot i lands
    for (auto &t : tgt) t = Target{0, 0, false};
    bool mod_osc[RACK_MAX] = {};                                     // oscillators that modulate a target (built, so their cables can be made)
    bool tgt_global[RACK_MAX + 1] = {};                                // the slot's node runs once (a modulator aimed at it must be global too)
    int gate_of[RACK_MAX] = {};                                      // GateIn output that gates an envelope that runs once, aimed at the slot
    bool shared[RACK_MAX] = {};
    for (int i = 0; i < count; i++) shared[i] = rack_slot_is_shared(&rack, i);
    bool have_gate_in = false;
    auto ensure_gate_in = [&]() { if (!have_gate_in) { b.add(RN_GATE_IN, T_GATE_IN); have_gate_in = true; } };
    auto env_replaced = [&](int rack_id) {                           // an ENV module aimed at a filter's cutoff replaces the filter's own envelope
        for (int j = 0; j < count; j++) if (rack.slot[j].type == MOD_ENV && rack.slot[j].tgt_id == rack_id && rack.slot[j].tgt_param == 0) return true;
        return false;
    };

    // A module's output: mono (one node and port) or stereo (one per channel).
    struct Sig { bool built = false, stereo = false; int l = 0, pl = 0, r = 0, pr = 0; };
    auto mono = [](int node, int port) { Sig s; s.built = true; s.l = s.r = node; s.pl = s.pr = port; return s; };
    auto stereo = [](int l, int pl, int r, int pr) { Sig s; s.built = s.stereo = true; s.l = l; s.pl = pl; s.r = r; s.pr = pr; return s; };
    Sig outp[RACK_MAX];
    // `src` into an input: one node (dl, rn < 0: a stereo source halved on each channel) or one per channel (dl, dr: a mono source on both).
    auto feed = [&](const Sig &src, q15 g, int dl, int pl, int dr, int pr) {
        if (dr < 0) {
            if (!src.stereo) b.cable(src.l, src.pl, dl, Dst::In, pl, g);
            else { const q15 h = static_cast<q15>(g / 2); b.cable(src.l, src.pl, dl, Dst::In, pl, h); b.cable(src.r, src.pr, dl, Dst::In, pl, h); }
        } else {
            b.cable(src.l, src.pl, dl, Dst::In, pl, g);
            b.cable(src.stereo ? src.r : src.l, src.stereo ? src.pr : src.pl, dr, Dst::In, pr, g);
        }
    };
    auto gain = [](double x) -> q15 { return x >= 1.0 ? kUnity : qd(x); };   // (never exactly unity below: a level change stays a live write)
    double src_lvl[RACK_MAX];                                        // what an audio cable out of the slot carries on top of its own level
    for (auto &v : src_lvl) v = 1.0;
    // A source with one audio cable out carries that cable's level in its own (the node's level, a live value): the cable is then a plain
    // wire, as the rows' sources were (no gain stage in the plan's mix).
    double folded[RACK_MAX];
    for (int i = 0; i < count; i++) {
        folded[i] = -1.0;
        const int t = rack.slot[i].type;
        if ((t != MOD_OSC && t != MOD_SAMPLER) || rack_audio_outs(&rack, i) != 1 || (t == MOD_OSC && rack_mod_targets(&rack, i) > 0)) continue;
        for (int k = 0; k < rack.n_cables; k++)
            if (rack.cable[k].kind == CABLE_AUDIO && rack.cable[k].from == rack.slot[i].id) folded[i] = rack.cable[k].amt;
    }

    /* ---- the voice, the output ---- */
    b.add(RN_NOTE, T_NOTE_IN);
    NodeDesc *vo = b.add(RN_VOICE_OUT, T_VOICE_OUT);
    if (!vo) return false;
    vo->param[VO_LEVEL] = q(0.5);                                    // fixed: the master volume is applied by MasterOut, after the effects
    NodeDesc *ma = b.add(RN_MASTER, T_MASTER_OUT);
    if (!ma) return false;
    ma->param[MO_TAP] = synth_type_is_input(cfg.type) && params.in.rec == IN_REC_DRY ? 0 : 1;   // (a dry recording: the AudioIn feeds the tap)
    // volume 0..2 = the gain: up to 1 the level itself, above 1 half of it doubled by the boost (min(vol, 1) here made every volume above 1 a gain of 2)
    const bool boost = cfg.volume > 1.0f;
    ma->param[0] = q(boost ? cfg.volume * 0.5f : cfg.volume);
    ma->param[1] = boost ? 1 : 0;
    ma->param[2] = cfg.mono;
    ma->param[MO_LIMIT] = master_limit_db(cfg);
    double tail_ms = 0;                                              // a released voice lives at most this long (VO_TAIL_MS, + 400 ms)

    // ---- FM, Strings, Input: their voice, which feeds the part that runs once (the modules a Modular patch leaves them do not play)
    Sig voice;
    if (out.fm) {
        out.dx7_node = RN_DX7;
        NodeDesc *d = b.add(RN_DX7, T_DX7);
        if (!d) return false;
        d->param[DX7_GAIN] = static_cast<int32_t>(std::lround((cfg.fm_patch < DX7_FACTORY_COUNT ? fm_patch_gain[cfg.fm_patch] : 0.78) * 8192.0));
        out.fm_patch = dx7_convert(cfg.fm);
        tail_ms = out.fm_patch.release_ms + 100.0;
        b.cable(RN_NOTE, 0, RN_DX7, Dst::In, 0);
        b.cable(RN_NOTE, 1, RN_DX7, Dst::In, 1);
        b.cable(RN_DX7, 0, RN_VOICE_OUT, Dst::In, 0);
        tgt[kVoiceT] = Target{RN_DX7, 0, true};
    } else if (synth_type_is_input(cfg.type)) {
        // ---- Input (ADR-053): no sound per voice (a key plays nothing); the live input is the voice
        NodeDesc *in = b.add(RN_AUDIO_IN, T_AUDIO_IN);
        if (!in) return false;
        const in_params_t &ip = params.in;
        in->param[AIN_CHAN] = ip.chan < IN_CH_COUNT ? static_cast<int32_t>(ip.chan) : static_cast<int32_t>(IN_CH_L);
        in->param[AIN_LEVEL] = static_cast<int32_t>(std::lround(std::fmax(0.0, std::fmin(4.0, ip.level)) * kAudioInUnity));
        in->param[AIN_TAP] = ip.rec == IN_REC_DRY ? 1 : 0;
        voice = ip.chan == IN_CH_STEREO ? stereo(RN_AUDIO_IN, 0, RN_AUDIO_IN, 1) : mono(RN_AUDIO_IN, 0);
    } else if (synth_type_is_strings(cfg.type)) {
        // ---- Strings (ADR-037): one module per voice; its envelope is the ENVELOPE page (linear: the curves are not used)
        const str_params_t &sp = params.str;
        NodeDesc *s = b.add(RN_STR, T_STRINGS);
        if (!s) return false;
        s->param[STR_WAVE] = sp.wave;
        s->param[STR_OSC] = sp.osc;
        s->param[STR_DETUNE] = static_cast<int32_t>(std::lround(sp.detune * kSemi / 100.0));
        s->param[STR_MIX] = q(sp.mix);
        s->param[STR_PW] = q(rack_pulse_width(sp.pw));
        s->param[STR_ATTACK] = ms_i(params.amp_env.attack_ms);
        s->param[STR_DECAY] = ms_i(params.amp_env.decay_ms);
        s->param[STR_SUSTAIN] = q(params.amp_env.sustain);
        s->param[STR_RELEASE] = ms_i(params.amp_env.release_ms);
        s->param[STR_LP_ON] = sp.lp_on;
        s->param[STR_LP_CUT] = std::max<int32_t>(24 * kSemi, std::min<int32_t>(135 * kSemi, hz_pitch(sp.lp_cut)));
        s->param[STR_LP_ENV] = static_cast<int32_t>(std::lround(sp.lp_env * 12.0 * kSemi));
        s->param[STR_LP_KEY] = q(sp.lp_key);
        s->param[STR_LEVEL] = q(sp.level);
        s->param[STR_LP_VEL] = static_cast<int32_t>(std::lround(sp.lp_vel * 4.0 * 12.0 * kSemi));
        out.str = true;                                              // the voices a key plays, each one's offsets, level and place
        out.copies.n = static_cast<uint8_t>(std::max(1, std::min(kMaxCopies, static_cast<int>(std::lround(sp.voices)))));
        for (int k = 0; k < STR_VOX; k++) {
            out.copies.pitch[k] = static_cast<int16_t>(std::lround(sp.cp_pit[k]) * kSemi);
            out.copies.detune[k] = static_cast<int16_t>(std::lround(sp.cp_det[k] * kSemi / 100.0));
            out.copies.lp[k] = static_cast<int16_t>(std::lround(sp.cp_lp[k] * 12.0 * kSemi));
            out.copies.level[k] = (sp.mute >> k & 1) ? q15{0} : q(sp.cp_lvl[k] / 100.0);
            out.pans.pan[k] = q(sp.cp_pan[k] / 100.0);
        }
        b.cable(RN_NOTE, 0, RN_STR, Dst::In, 0);
        b.cable(RN_NOTE, 1, RN_STR, Dst::In, 1);
        b.cable(RN_STR, 0, RN_VOICE_OUT, Dst::In, 0);
        tgt[kVoiceT] = Target{RN_STR, 0, true};
        tail_ms = params.amp_env.release_ms;
    }
    if (out.fm || synth_type_is_strings(cfg.type)) {                 // their voices summed (voice bus 0), in stereo
        NodeDesc *bi = b.add(RN_BUSIN0, T_BUS_IN);
        if (!bi) return false;
        bi->param[BUS_SEL] = 0;
        voice = stereo(RN_BUSIN0, 0, RN_BUSIN0, 1);
    }

    // ---- what a module plays: built when it runs here (the Modular type: every module; the others: what runs once)
    auto plays = [&](int i) { return modular || shared[i]; };
    // How the envelopes that run once after slot i follow the keys: its own Para setting or the nearest one up its audio cables (legato).
    auto gate_port = [&](int i) {
        int stack[RACK_MAX], n = 0;
        uint32_t mark = 0;
        stack[n++] = i;
        while (n) {
            const int at = stack[--n];
            if (mark & (1u << at)) continue;
            mark |= 1u << at;
            if (rack.slot[at].para && rack_can_para(&rack, at)) return rack.slot[at].penv == PARA_ENV_RETRIG ? 1 : 0;
            for (int k = 0; k < rack.n_cables && n < RACK_MAX; k++) {
                const int a = rack.cable[k].kind == CABLE_AUDIO && rack.cable[k].to == rack.slot[at].id ? rack_find(&rack, rack.cable[k].from) : RACK_NONE;
                if (a != RACK_NONE && a < RACK_MAX) stack[n++] = a;
            }
        }
        return 0;
    };
    // An envelope (EN, EG) on a level of slot j (a Gain's Lvl, an oscillator's Lvl, a mixer's input): slot j shapes its own amplitude.
    auto level_enveloped = [&](int j) {
        const int t = rack.slot[j].type;
        auto is_level = [&](int p) { return (t == MOD_GAIN && p == 0) || (t == MOD_OSC && p == 1) || (t == MOD_MIXER && p < MX_INPUTS); };
        for (int m = 0; m < count; m++) {
            const rack_slot_t &e = rack.slot[m];
            if (e.type != MOD_ENV && e.type != MOD_EG) continue;
            if (e.tgt_id == rack.slot[j].id && is_level(e.tgt_param)) return true;
            for (int k = 0; k < rack.n_cables; k++)
                if (rack.cable[k].kind == CABLE_MOD && rack.cable[k].from == e.id && rack.cable[k].to == rack.slot[j].id && is_level(rack.cable[k].param)) return true;
        }
        return false;
    };
    // A per-voice module whose audio has an amplitude envelope on its way (itself or a per-voice module that feeds it): its voice goes
    // quiet by itself after the key (memo: 0 unknown, 1 no, 2 yes).
    uint8_t env_memo[RACK_MAX] = {};
    std::function<bool(int)> voice_enveloped = [&](int j) -> bool {
        if (env_memo[j]) return env_memo[j] == 2;
        env_memo[j] = 1;
        bool yes = level_enveloped(j);
        for (int k = 0; k < rack.n_cables && !yes; k++) {
            const int a = rack.cable[k].kind == CABLE_AUDIO && rack.cable[k].to == rack.slot[j].id ? rack_find(&rack, rack.cable[k].from) : RACK_NONE;
            if (a != RACK_NONE && a < RACK_MAX && !shared[a]) yes = voice_enveloped(a);
        }
        env_memo[j] = yes ? 2 : 1;
        return yes;
    };
    // Something that runs once from slot j on (j or what it feeds) has an amplitude envelope: the paraphonic case.
    auto shared_enveloped = [&](int j) {
        if (j < 0) return false;
        for (int k = 0; k < count; k++) if (shared[k] && rack_audio_reaches(&rack, j, k) && level_enveloped(k)) return true;
        return false;
    };

    // ---- the voice buses: where per-voice audio enters something that runs once (a module's input, or OUT: `dest` its id, RACK_ID_OUT).
    //      Each per-voice source goes in as it is when its path has an amplitude envelope; else, when an envelope that runs once follows,
    //      through a Para gate (a released key stops while others play, the last chord sounds through that envelope: paraphony), else
    //      through the release fade (a short envelope per voice, so a voice with no amp of its own does not drone).
    struct Bus { int dest = -1, port = 0; bool fade = false, pgate = false; };
    Bus bus[RACK_VOICE_BUSES];
    bool have_fade_env = false;
    auto bus_of = [&](int dest, int port) -> int {
        for (int k = 0; k < RACK_VOICE_BUSES; k++) if (bus[k].dest == dest && bus[k].port == port) return k;
        for (int k = 0; k < RACK_VOICE_BUSES; k++) {
            if (bus[k].dest >= 0 || (k == 0 && (out.fm || synth_type_is_strings(cfg.type)))) continue;   // (bus 0 carries their voice)
            NodeDesc *bi = b.add(RN_BUSIN0 + k, T_BUS_IN);
            if (!bi) return -1;
            bi->param[BUS_SEL] = k;
            if (k == 1) vo->param[VO_IN2] = 1;
            else if (k >= 2) vo->param[VO_IN3 + (k - 2)] = 1;
            bus[k].dest = dest; bus[k].port = port;
            return k;
        }
        return -1;
    };
    // Per-voice slot a into voice bus k at gain g (into VoiceOut input k, or through the bus's gate / fade).
    auto into_bus = [&](int a, int k, q15 g, int dest_slot) {
        if (voice_enveloped(a)) { b.cable(outp[a].l, outp[a].pl, RN_VOICE_OUT, Dst::In, k, g); return; }
        const bool para = shared_enveloped(dest_slot);
        Bus &u = bus[k];
        if (para) {
            if (!u.pgate) {
                if (!b.add(RN_PGATE0 + k, T_PARA_GATE)) return;
                b.cable(RN_PGATE0 + k, 0, RN_VOICE_OUT, Dst::In, k);
                u.pgate = true;
            }
            b.cable(outp[a].l, outp[a].pl, RN_PGATE0 + k, Dst::In, 0, g);
            return;
        }
        if (!u.fade) {
            if (!have_fade_env) {
                NodeDesc *e = b.add(RN_FADE_ENV, T_ENV);
                if (!e) return;
                e->param[ENV_ATTACK] = 1; e->param[ENV_DECAY] = 1; e->param[ENV_SUSTAIN] = kUnity; e->param[ENV_RELEASE] = kFadeMs;
                e->param[ENV_HOLD] = 0; e->param[ENV_START] = 0; e->param[ENV_A_CURVE] = 0; e->param[ENV_D_CURVE] = 0; e->param[ENV_R_CURVE] = 0;
                b.cable(RN_NOTE, 1, RN_FADE_ENV, Dst::In, 0);
                have_fade_env = true;
            }
            NodeDesc *v = b.add(RN_FADE_VCA0 + k, T_VCA_V);
            if (!v) return;
            v->param[VCA_LEVEL] = 0;
            b.cable(RN_FADE_ENV, 0, RN_FADE_VCA0 + k, Dst::Param, VCA_LEVEL);
            b.cable(RN_FADE_VCA0 + k, 0, RN_VOICE_OUT, Dst::In, k);
            u.fade = true;
        }
        b.cable(outp[a].l, outp[a].pl, RN_FADE_VCA0 + k, Dst::In, 0, g);
    };

    // The inputs of something (slot i, or OUT: i = -1) on input `port`: each built source with its cable's level; per-voice audio into
    // something that runs once arrives summed on its voice bus. Also the voice of FM / Strings / Input, where rack_voice_into says.
    struct In { Sig s; q15 g; };
    int vin_to[RACK_VOICE_BUSES], vin_port[RACK_VOICE_BUSES];
    float vin_lvl[RACK_VOICE_BUSES];
    const int n_vin = rack_voice_into(&rack, vin_to, vin_port, vin_lvl);   // (none after the voice: OUT)
    auto inputs = [&](int i, int port, bool once, In *list) -> int {
        int n = 0;
        const uint8_t me = i < 0 ? static_cast<uint8_t>(RACK_ID_OUT) : rack.slot[i].id;
        int k_bus = -1;
        for (int k = 0; k < rack.n_cables && n < kMaxFanIn; k++) {
            const rack_cable_t &c = rack.cable[k];
            if (c.kind != CABLE_AUDIO || c.to != me || (i >= 0 && c.param != port) || c.from == RACK_ID_VOICE) continue;
            const int a = rack_find(&rack, c.from);
            if (a == RACK_NONE || a >= RACK_MAX || !outp[a].built) continue;
            const q15 g = folded[a] >= 0.0 ? kUnity : gain(c.amt * src_lvl[a]);
            if (shared[a]) { if (once) list[n++] = In{outp[a], g}; continue; }   // (once into per voice: the rules keep it out)
            if (!once) { list[n++] = In{outp[a], g}; continue; }
            if (k_bus < 0 && (k_bus = bus_of(me, port)) < 0) continue;            // (more places than buses: rack_audio_can refuses them)
            into_bus(a, k_bus, g, i);
        }
        if (k_bus >= 0 && n < kMaxFanIn) list[n++] = In{i < 0 ? stereo(RN_BUSIN0 + k_bus, 0, RN_BUSIN0 + k_bus, 1) : mono(RN_BUSIN0 + k_bus, 0), kUnity};
        if (voice.built)
            for (int v = 0; v < n_vin && n < kMaxFanIn; v++)
                if ((vin_to[v] == RACK_OUT ? i < 0 : vin_to[v] == i) && vin_port[v] == port) list[n++] = In{voice, gain(vin_lvl[v])};
        return n;
    };

    // ---- the backtrack (ADR-093): the song's sample on the clock, into the output's monitor input: heard, never in a recording
    const bool tracked = track && track->file >= 0 && track->file < n_files && slot_of_file && slot_of_file[track->file] >= 0 && track->ticks > 0;
    if (NodeDesc *t = tracked ? b.add(RN_TRACK, T_TRACK) : nullptr) {
        t->param[TRKM_SAMPLE] = slot_of_file[track->file];
        t->param[TRKM_TICKS] = track->ticks;
        const auto pct = [](int v) { return kUnity * (v < 0 ? 0 : v > 100 ? 100 : v) / 100; };
        t->param[TRKM_GAIN] = pct(track->level);
        t->param[TRKM_FROM] = track->from >= 0 && track->from < n_files ? slot_of_file[track->from] : -1;
        t->param[TRKM_FROM_GAIN] = pct(track->from_level);
        t->param[TRKM_AT_START] = track->at_start;
        t->param[TRKM_START] = static_cast<int32_t>(track->start);
        t->param[TRKM_END] = static_cast<int32_t>(track->end);
        t->param[TRKM_FROM_START] = static_cast<int32_t>(track->from_start);
        t->param[TRKM_FROM_END] = static_cast<int32_t>(track->from_end);
        b.cable(RN_TRACK, 0, RN_MASTER, Dst::In, MO_IN_MONITOR);
    }

    // ---- the audio modules, each after what feeds it (a depth-first walk up the audio cables)
    int order[RACK_MAX], n_order = 0;
    uint8_t visit[RACK_MAX] = {};
    std::function<void(int)> walk = [&](int i) {
        if (visit[i]) return;
        visit[i] = 1;
        for (int k = 0; k < rack.n_cables; k++) {
            const int a = rack.cable[k].kind == CABLE_AUDIO && rack.cable[k].to == rack.slot[i].id ? rack_find(&rack, rack.cable[k].from) : RACK_NONE;
            if (a != RACK_NONE && a < RACK_MAX) walk(a);
        }
        order[n_order++] = i;
    };
    for (int i = 0; i < count; i++) if (rack_slot_is_audio(&rack, i)) walk(i);

    for (int oi = 0; oi < n_order; oi++) {
        const int i = order[oi];
        const rack_slot_t &s = rack.slot[i];
        if (!rack_slot_is_audio(&rack, i) || !plays(i)) continue;
        const bool once = shared[i];
        const int id = node_of(s.id), aux = id + 1;
        const int ports = rack_audio_inputs(static_cast<module_type_t>(s.type));
        In in[MX_INPUTS][kMaxFanIn];
        int n_in[MX_INPUTS] = {};
        bool any = false, st_in = false;
        for (int p = 0; p < ports; p++) {
            n_in[p] = inputs(i, p, once, in[p]);
            any |= n_in[p] > 0;
            for (int k = 0; k < n_in[p]; k++) st_in |= in[p][k].s.stereo;
        }
        auto feed_all = [&](int p, int dl, int pl, int dr, int pr) { for (int k = 0; k < n_in[p]; k++) feed(in[p][k].s, in[p][k].g, dl, pl, dr, pr); };
        tgt_global[i] = once;
        gate_of[i] = once ? gate_port(i) : 0;
        if ((s.type == MOD_OSC || s.type == MOD_SAMPLER) && rack_audio_outs(&rack, i) == 0 && rack_mod_targets(&rack, i) == 0) continue;   // (it feeds nothing: no CPU)
        if (s.type == MOD_OSC) {
            const int wave = rack_wave_id(static_cast<int>(s.v[MP_OC_WAVE]));      // the generator's number
            const bool mi = wave >= OC_FIRST_MI, eng = !mi && wave >= OC_FIRST_ENGINE;
            NodeDesc *o = b.add(id, mi ? T_MIOSC : (eng ? T_OSCX : T_OSC));
            if (!o) break;
            const int32_t tune = 60 * kSemi + static_cast<int32_t>(std::lround((s.v[MP_OC_COARSE] + s.v[MP_OC_FINE] / 100.0) * kSemi));
            int lvl_idx;
            if (mi) {
                o->param[MI_MODEL] = wave - OC_FIRST_MI;
                o->param[MI_PITCH] = tune;
                o->param[MI_TIMBRE] = q(rack_osc_timbre(&s));
                o->param[MI_MORPH_P] = q(rack_osc_morph(&s));
                o->param[MI_HARM] = q(s.v[MP_OC_HARM]);
                o->param[MI_PITCH_MOD] = 96 * kSemi;
                o->param[MI_PSNAP] = s.v[MP_OC_PSNAP] > 0.5f ? 1 : 0;
                lvl_idx = MI_LEVEL;
                b.cable(RN_NOTE, 1, id, Dst::In, 1);                 // the gate strikes the percussive models
            } else if (eng) {
                o->param[OSCX_ENGINE] = wave - OC_FIRST_ENGINE;
                o->param[OSCX_PITCH] = tune;
                o->param[OSCX_TIMBRE] = q(rack_osc_timbre(&s));
                o->param[OSCX_MORPH] = q(rack_osc_morph(&s));
                o->param[OSCX_PITCH_MOD] = 96 * kSemi;
                o->param[OSCX_PSNAP] = s.v[MP_OC_PSNAP] > 0.5f ? 1 : 0;
                o->param[OSCX_QUAL] = static_cast<int32_t>(s.v[MP_OC_QUAL]);
                lvl_idx = OSCX_LEVEL;
                b.cable(RN_NOTE, 1, id, Dst::In, 1);                 // the gate strikes the string / modes
            } else {
                o->param[OSC_WAVE] = osc_wave(wave);
                o->param[OSC_PITCH] = tune;
                o->param[OSC_PW] = q(rack_osc_timbre(&s));
                o->param[OSC_PITCH_MOD] = 96 * kSemi;                // cable depth = semitones / 96
                o->param[OSC_PSNAP] = s.v[MP_OC_PSNAP] > 0.5f ? 1 : 0;
                o->param[OSC_QUAL] = static_cast<int32_t>(s.v[MP_OC_QUAL]);
                lvl_idx = OSC_LEVEL;
            }
            b.cable(RN_NOTE, 0, id, Dst::In, 0);
            tgt[i] = Target{id, mi ? static_cast<int>(MI_PITCH) : (eng ? static_cast<int>(OSCX_PITCH) : static_cast<int>(OSC_PITCH)), true};
            const bool muted = s.v[MP_OC_MUTE] > 0.5f;
            mod_osc[i] = rack_mod_targets(&rack, i) > 0;
            if (mod_osc[i]) {
                // it runs at full level so the modulation does not depend on Lvl or Mute; its audio cables carry Lvl (Mute: 0)
                o->param[lvl_idx] = kUnity;
                src_lvl[i] = muted ? 0.0 : s.v[MP_OC_LEVEL];
            } else {
                o->param[lvl_idx] = muted ? 0 : q(s.v[MP_OC_LEVEL] * (folded[i] >= 0.0 ? folded[i] : 1.0));
            }
            outp[i] = mono(id, 0);
        } else if (s.type == MOD_SAMPLER) {
            // a sample player: a source like an oscillator. No file (or a file the bank could not take) = not built.
            const int f = static_cast<int>(s.v[MP_SM_FILE]) - 1;
            if (f < 0 || f >= n_files || !slot_of_file || slot_of_file[f] < 0) continue;
            NodeDesc *sp = b.add(id, T_SAMPLER);
            if (!sp) break;
            sp->param[SMPR_SAMPLE] = slot_of_file[f];
            sp->param[SMPR_INSTRUMENT] = -1;
            sp->param[SMPR_TUNE] = static_cast<int32_t>(std::lround((s.v[MP_SM_COARSE] + s.v[MP_SM_FINE] / 100.0) * kSemi));
            sp->param[SMPR_ROOT] = -1;
            sp->param[SMPR_LOOP] = static_cast<int32_t>(s.v[MP_SM_LOOP]) - 1;        // File (-1) / Off / Fwd / Ping
            sp->param[SMPR_REVERSE] = s.v[MP_SM_REV] > 0.5f ? 1 : 0;
            sp->param[SMPR_START] = static_cast<int32_t>(std::lround(s.v[MP_SM_START] * 16.0));
            sp->param[SMPR_SLICE] = static_cast<int32_t>(s.v[MP_SM_SLICE]) - 1;      // 0 = whole sample -> -1
            sp->param[SMPR_SLICE_MODE] = s.v[MP_SM_SMODE] > 0.5f ? 1 : 0;
            sp->param[SMPR_GAIN] = q(s.v[MP_SM_LEVEL] * (folded[i] >= 0.0 ? folded[i] : 1.0));
            sp->param[SMPR_INTERP] = 1;
            sp->param[SMPR_TRACK] = s.v[MP_SM_TRACK] > 0.5f ? 0 : 1;
            b.cable(RN_NOTE, 0, id, Dst::In, 0);
            tgt[i] = Target{id, SMPR_TUNE, true};
            outp[i] = mono(id, 0);
        } else if (!any) {
            continue;                                                // a processor with nothing into it does nothing: not built
        } else if (s.type == MOD_FILTER || s.type == MOD_SAT) {
            const bool flt = s.type == MOD_FILTER;
            const int type = flt ? static_cast<int>(s.v[MP_FL_TYPE]) : 0;
            const bool pair = once && st_in;                         // once, after a stereo input: a node per channel
            if (flt && type == FILT_OFF) {                           // switched off: what comes in goes on (one cable at unity: as it is; else summed)
                if (n_in[0] == 1 && in[0][0].g == kUnity) { outp[i] = in[0][0].s; continue; }
                NodeDesc *l = b.add(id, once ? T_MIX4_G : T_MIX4_V), *r = pair ? b.add(id + 1, T_MIX4_G) : l;
                if (!l || !r) break;
                for (NodeDesc *nd : {l, r}) { nd->param[0] = kUnity; nd->param[1] = nd->param[2] = nd->param[3] = 0; }
                feed_all(0, id, 0, pair ? id + 1 : -1, 0);
                outp[i] = pair ? stereo(id, 0, id + 1, 0) : mono(id, 0);
                continue;
            }
            const int nt = flt ? (once ? T_FILTER_G : T_FILTER_V) : (once ? T_SHAPER_G : T_SHAPER_V);
            NodeDesc *l = b.add(id, nt), *r = pair ? b.add(id + 1, nt) : l;
            if (!l || !r) break;
            for (NodeDesc *nd : {l, r}) {
                if (flt) { filter_params(nd, type < FILT_COUNT ? type : FILT_LP, s.v[MP_FL_CUT], s.v[MP_FL_RES]); nd->param[FLT_CUT_MOD] = 96 * kSemi; nd->param[FLT_FM_Q] = filter_fmq(s); nd->param[FLT_CLIP] = filter_clip(s); }
                else sat_params(nd, s);
            }
            feed_all(0, id, 0, pair ? id + 1 : -1, 0);
            tgt[i] = Target{id, flt ? static_cast<int>(FLT_CUTOFF) : static_cast<int>(SHP_DRIVE), true, pair ? id + 1 : 0};
            // The filter's own envelope (an ENV module aimed at the cutoff replaces it). Always present (amount 0 = a cable with gain 0):
            // creating it only above 0 made the amount knob change the graph's shape at 0.00, a full rebuild (a stall of 100+ ms).
            if (flt && !env_replaced(s.id)) {
                const int env = pair ? RN_EXTRA + i : aux;
                NodeDesc *e = b.add(env, once ? T_ENV_G : T_ENV);
                if (e) {
                    filter_env_params(e, s);
                    if (once) { ensure_gate_in(); b.cable(RN_GATE_IN, gate_of[i], env, Dst::In, 0); }
                    else b.cable(RN_NOTE, 1, env, Dst::In, 0);
                    const q15 amt = qd(std::fmax(0.0, s.v[MP_FL_ENVAMT]) / 8.0);
                    b.cable(env, 0, id, Dst::Param, FLT_CUTOFF, amt);
                    if (pair) b.cable(env, 0, id + 1, Dst::Param, FLT_CUTOFF, amt);
                }
            }
            outp[i] = pair ? stereo(id, 0, id + 1, 0) : mono(id, 0);
        } else if (s.type == MOD_COMB) {                             // (per voice only: the rules keep it there)
            NodeDesc *c = b.add(id, T_COMB);
            if (!c) break;
            c->param[CMB_TUNE] = 60 * kSemi + static_cast<int32_t>(std::lround(s.v[MP_RS_TUNE] * kSemi));
            c->param[CMB_FEEDBACK] = std::max<int32_t>(-31000, std::min<int32_t>(31000, q(s.v[MP_RS_FB] / 100.0)));
            c->param[CMB_DAMP] = hz_pitch(s.v[MP_RS_DAMP]);
            c->param[CMB_INTERVAL] = static_cast<int32_t>(s.v[MP_RS_INT]);
            c->param[CMB_MIX] = q(s.v[MP_RS_MIX]);
            feed_all(0, id, 0, -1, 0);
            b.cable(RN_NOTE, 0, id, Dst::In, 1);                     // the pitch CV: the resonator follows the key
            tgt[i] = Target{id, CMB_MIX, true};
            outp[i] = mono(id, 0);
        } else if (s.type == MOD_MIXER) {
            // per voice one Mix4 (mono: the pans do nothing); once, a node per channel when a pan or a stereo input asks for it
            bool panned = false;
            for (int k = 0; k < MX_INPUTS; k++) panned |= std::fabs(s.v[MP_MX_P1 + k]) > 0.5f;
            const bool pair = once && (st_in || panned);
            NodeDesc *l = b.add(id, once ? T_MIX4_G : T_MIX4_V), *r = pair ? b.add(id + 1, T_MIX4_G) : l;
            if (!l || !r) break;
            for (int k = 0; k < MX_INPUTS; k++) {
                const double lv = s.v[MP_MX_L1 + k], pan = pair ? s.v[MP_MX_P1 + k] / 100.0 : 0.0;   // linear pan: the louder side stays at the level
                l->param[k] = gain(lv * (pan > 0 ? 1.0 - pan : 1.0));
                r->param[k] = gain(lv * (pan < 0 ? 1.0 + pan : 1.0));
                feed_all(k, id, k, pair ? id + 1 : -1, k);
            }
            tgt[i] = Target{id, 0, true, pair ? id + 1 : 0};
            outp[i] = pair ? stereo(id, 0, id + 1, 0) : mono(id, 0);
        } else if (rack_is_fx(static_cast<module_type_t>(s.type))) {
            // an effect: once, its stereo node (both inputs); per voice, the mono version of a cheap one
            const int t = fx_type(s.type, !once);
            if (t < 0) continue;
            NodeDesc *nd = b.add(id, t);
            if (!nd) break;
            fx_params(nd, s);
            if (s.type == MOD_CAB && out.conv_count < RackGraph::kMaxConv) {                  // its taps go with set_blob (engine_synth.cpp)
                out.conv_node[out.conv_count] = id; out.conv_ir[out.conv_count] = nd->param[CNV_IR]; out.conv_len[out.conv_count] = nd->param[CNV_LENGTH];
                out.conv_count++;
            }
            if (once) feed_all(0, id, 0, id, 1); else feed_all(0, id, 0, -1, 0);
            if (s.type == MOD_COMP && n_in[1] > 0) { if (once) feed_all(1, id, 2, id, 3); else feed_all(1, id, 1, -1, 0); }   // the sidechain key (port 1)
            tgt[i] = Target{id, 0, true};                                // (its Mix: depth_target; one node)
            outp[i] = once ? stereo(id, 0, id, 1) : mono(id, 0);
        }
    }

    // ---- the output: what goes into OUT (per-voice audio summed on its voice bus; FM / Strings / Input: their voice where it goes)
    {
        In in[kMaxFanIn];
        const int n = inputs(-1, 0, true, in);
        for (int k = 0; k < n; k++) feed(in[k].s, in[k].g, RN_MASTER, 0, RN_MASTER, 1);
    }

    // ---- a modulator's targets that can be realised: its first (tgt_id, tgt_param, its Dpth) and its cables (each its parameter and depth)
    struct ModT { int ti; DepthTarget dt; double depth; };
    const int voice_params = out.str ? static_cast<int>(VS_COUNT) : static_cast<int>(VP_COUNT);
    auto mod_targets = [&](int i, ModT *tg) {
        const rack_slot_t &s = rack.slot[i];
        int nt = 0;
        auto want = [&](int ti, int param, double depth) {
            if (nt >= RACK_MOD_MAX || ti == RACK_NONE || ti == i || ti >= RACK_MAX) return;
            if (ti == RACK_VOICE) {
                if (tgt[kVoiceT].supported && param < voice_params) tg[nt++] = ModT{kVoiceT, voice_target(out.str, param), depth};
                return;
            }
            DepthTarget dt;
            if (!depth_target(rack.slot[ti], param, tgt[ti].supported, dt)) return;   // not realised (resonance, a modulator, not built, ...)
            tg[nt++] = ModT{ti, dt, depth};
        };
        const int di = rack_depth_index(static_cast<module_type_t>(s.type));
        if (s.tgt_id) want(rack_target(&rack, s.tgt_id), s.tgt_param, di >= 0 ? s.v[di] : 1.0);
        for (int k = 0; k < rack.n_cables; k++)
            if (rack.cable[k].kind == CABLE_MOD && rack.cable[k].from == s.id) want(rack_target(&rack, rack.cable[k].to), rack.cable[k].param, rack.cable[k].amt);
        return nt;
    };

    // ---- the processors (Slew, Math, Func, Range): modulators with an input (the others aim at it: a value that adds the cables up). A processor
    //      runs once when a target of it does (a chain of them, to the end), else per voice; one with nothing to send to is not built (and nothing
    //      may be aimed at it); a cable that closes a loop between them is one block late. Their nodes come first: a source's cable lands on them.
    auto is_proc = [&](int i) { const int t = rack.slot[i].type; return t == MOD_SLEW || t == MOD_MATH || t == MOD_FUNC || t == MOD_RANGE || t == MOD_QUANT; };
    bool proc_late[RACK_MAX][RACK_MAX] = {};                         // [from][to]: that cable of a processor to another is a delayed one
    {
        for (int i = 0; i < count; i++) if (is_proc(i)) tgt[i] = Target{node_of(rack.slot[i].id), 0, true};
        ModT tg[RACK_MOD_MAX];
        bool changed = true;
        for (int pass = 0; changed && pass < RACK_MAX; pass++) {          // alive: it reaches a target that is realised
            changed = false;
            for (int i = 0; i < count; i++)
                if (is_proc(i) && tgt[i].supported && mod_targets(i, tg) == 0) { tgt[i].supported = false; changed = true; }
        }
        changed = true;
        for (int pass = 0; changed && pass < RACK_MAX; pass++) {          // once: a target that runs once makes it run once
            changed = false;
            for (int i = 0; i < count; i++) {
                if (!is_proc(i) || !tgt[i].supported || tgt_global[i]) continue;
                const int nt = mod_targets(i, tg);
                for (int k = 0; k < nt; k++) if (tg[k].ti != kVoiceT && tgt_global[tg[k].ti]) { tgt_global[i] = changed = true; break; }
            }
        }
        bool reach[RACK_MAX][RACK_MAX] = {};
        for (int i = 0; i < count; i++) {
            if (!is_proc(i) || !tgt[i].supported) continue;
            const int nt = mod_targets(i, tg);
            for (int k = 0; k < nt; k++) if (tg[k].ti != kVoiceT && is_proc(tg[k].ti)) reach[i][tg[k].ti] = true;
        }
        for (int m = 0; m < count; m++) for (int a = 0; a < count; a++) if (reach[a][m]) for (int c = 0; c < count; c++) if (reach[m][c]) reach[a][c] = true;
        for (int a = 0; a < count; a++) for (int c = 0; c < count; c++) proc_late[a][c] = reach[c][a];      // c leads back to a: this edge closes a loop
        for (int i = 0; i < count; i++) {
            if (!is_proc(i) || !tgt[i].supported) continue;
            const rack_slot_t &s = rack.slot[i];
            const bool g = tgt_global[i];
            const int id = node_of(s.id);
            NodeDesc *n = nullptr;
            const auto q12 = [](double v) { return static_cast<int32_t>(std::lround(v * 4096.0)); };
            if (s.type == MOD_SLEW) {
                n = b.add(id, g ? T_SLEW_G : T_SLEW_V);
                if (!n) break;
                n->param[SLW_RISE] = static_cast<int32_t>(std::lround(s.v[MP_SL_RISE] * 10.0)); n->param[SLW_FALL] = static_cast<int32_t>(std::lround(s.v[MP_SL_FALL] * 10.0));
                n->param[SLW_MODE] = s.v[MP_SL_MODE] > 0.5f ? 1 : 0;
            } else if (s.type == MOD_MATH) {
                n = b.add(id, g ? T_MATH_G : T_MATH_V);
                if (!n) break;
                n->param[MTH_OP] = static_cast<int32_t>(s.v[MP_MA_OP]); n->param[MTH_A] = q12(s.v[MP_MA_A]); n->param[MTH_B] = q12(s.v[MP_MA_B]);
            } else if (s.type == MOD_FUNC) {
                n = b.add(id, g ? T_FUNC_G : T_FUNC_V);
                if (!n) break;
                n->param[FNC_FN] = static_cast<int32_t>(s.v[MP_FU_FN]); n->param[FNC_STEPS] = static_cast<int32_t>(s.v[MP_FU_STEPS]);
            } else if (s.type == MOD_QUANT) {
                n = b.add(id, g ? T_QUANT_G : T_QUANT_V);
                if (!n) break;
                // Span Auto: the semitones the cable to its first target makes of a full +-1 (st; octaves x 12; any other unit: an octave), so the
                // target's own pitch lands on the scale's notes. A set Span: that many.
                double span = rack_quant_span(static_cast<int>(s.v[MP_QN_SPAN]));
                if (span <= 0.0) {
                    span = 12.0;
                    ModT tq[RACK_MOD_MAX];
                    if (mod_targets(i, tq) > 0) {
                        const double d = std::fabs(tq[0].depth);
                        if (tq[0].dt.range == 96.0 && d >= 1.0) span = d;
                        else if (tq[0].dt.range == 8.0 && d > 0.0) span = d * 12.0;
                    }
                }
                n->param[QNT_SCALE] = scl_scale(static_cast<int>(s.v[MP_QN_SCALE]))->notes;      // (the pitch classes of the library's scales; Off: every one)
                n->param[QNT_ROOT] = static_cast<int32_t>(s.v[MP_QN_ROOT]); n->param[QNT_MODE] = static_cast<int32_t>(s.v[MP_QN_MODE]);
                n->param[QNT_SPAN] = static_cast<int32_t>(std::lround(std::min(96.0, std::max(1.0, span)) * 4096.0));
            } else {
                n = b.add(id, g ? T_RANGE_G : T_RANGE_V);
                if (!n) break;
                n->param[RNG_INLO] = q12(s.v[MP_RA_INLO]); n->param[RNG_INHI] = q12(s.v[MP_RA_INHI]);
                n->param[RNG_OUTLO] = q12(s.v[MP_RA_OUTLO]); n->param[RNG_OUTHI] = q12(s.v[MP_RA_OUTHI]);
                n->param[RNG_CURVE] = static_cast<int32_t>(std::lround(s.v[MP_RA_CURVE])); n->param[RNG_CLAMP] = s.v[MP_RA_CLAMP] > 0.5f ? 1 : 0;
            }
        }
    }

    // ---- the envelope followers (EF): one runs once (global) when a source or a target of it runs once (its per-voice sources then come
    //      summed on a voice bus), else per voice. Not built without a cable in or a target that can be realised.
    bool ef_global[RACK_MAX] = {};
    for (int i = 0; i < count; i++) {
        const rack_slot_t &s = rack.slot[i];
        if (s.type != MOD_FOLLOW || !plays(i)) continue;
        ModT tg[RACK_MOD_MAX];
        if (!mod_targets(i, tg)) continue;
        const bool global = shared[i];
        In in[kMaxFanIn];
        const int n = inputs(i, 0, global, in);
        if (!n) continue;
        const int id = node_of(s.id);
        NodeDesc *f = b.add(id, global ? T_FOLLOW_G : T_FOLLOW_V);
        if (!f) break;
        f->param[FOL_ATTACK] = ms_i(s.v[MP_EF_ATK]);
        f->param[FOL_RELEASE] = ms_i(s.v[MP_EF_REL]);
        f->param[FOL_GAIN] = static_cast<int32_t>(std::lround(s.v[MP_EF_GAIN] * 256.0));
        f->param[FOL_MODE] = s.v[MP_EF_MODE] >= 0.5f ? 1 : 0;
        f->param[FOL_THRESH] = static_cast<int32_t>(std::lround(std::min(std::max(s.v[MP_EF_THR], 0.0f), 1.0f) * 32767.0));
        for (int k = 0; k < n; k++) feed(in[k].s, in[k].g, id, 0, -1, 0);
        ef_global[i] = global;
        outp[i] = mono(id, 0);
    }

    // ---- modulators, each with all its targets: its first (tgt_id, tgt_param, its Dpth) and its cables (each its parameter and depth). A
    //      target that runs once makes the modulator global, if it can be (an LFO, an envelope); a node that runs per voice cannot reach a
    //      target that runs once (skipped); a target that is a pair (a channel each) gets the cable twice.
    for (int i = 0; i < count; i++) {
        const rack_slot_t &s = rack.slot[i];
        if (!rack_slot_is_mod(&rack, i)) continue;
        if (s.type == MOD_OSC && !mod_osc[i]) continue;              // (not built here, or its targets are gone)
        ModT tg[RACK_MOD_MAX];
        const int nt = mod_targets(i, tg);
        if (!nt) continue;
        int first_global = -1;                                       // a target that runs once: the modulator runs once too (its gate: that target's)
        for (int k = 0; k < nt && first_global < 0; k++) if (tgt_global[tg[k].ti]) first_global = tg[k].ti;
        // (an LFO on the Strings voice runs once, so a key's voices move together, as an ensemble: the user, 2026-12-13)
        const bool to_global = first_global >= 0 || (out.str && s.type == MOD_LFO);
        const int id = node_of(s.id);
        bool per_voice = !to_global;                                 // the node runs per voice: no target that runs once
        if (s.type == MOD_VEL) {                                     // the note's velocity: no node of its own, a cable from the note per target
            for (int k = 0; k < nt; k++) {                           // (a target that runs once: from the newest key, GateIn's "vel")
                const Target &tt = tgt[tg[k].ti];
                const bool g = tgt_global[tg[k].ti];
                const q15 dv = qd(tg[k].depth / tg[k].dt.range);
                if (g) ensure_gate_in();
                const int from = g ? RN_GATE_IN : RN_NOTE, port = g ? 3 : 2;
                b.cable(from, port, tt.node, Dst::Param, tg[k].dt.dst, dv);
                if (tt.node2) b.cable(from, port, tt.node2, Dst::Param, tg[k].dt.dst, dv);
            }
            continue;
        }
        bool reach = false;                                          // (a node only when some target can be reached from it)
        for (int k = 0; k < nt; k++) reach |= !tgt_global[tg[k].ti] || (s.type == MOD_LFO || s.type == MOD_ENV || s.type == MOD_FOLLOW || s.type == MOD_NOTEFOL || s.type == MOD_RANDOM || is_proc(i));
        if (!reach) continue;
        if (s.type == MOD_LFO) {
            NodeDesc *l = b.add(id, to_global ? T_LFO_G : T_LFO_V);
            if (!l) break;
            l->param[LFO_SHAPE] = lfo_shape(static_cast<int>(s.v[MP_LF_SHAPE]));
            l->param[LFO_RATE] = static_cast<int32_t>(std::lround(12.0 * kSemi * std::log2(s.v[MP_LF_RATE])));
            l->param[LFO_SYNC] = rack_sync_len(&s);
        } else if (s.type == MOD_NOTEFOL) {                          // the key's pitch: the voice's, or the newest key's where a target runs once
            NodeDesc *k = b.add(id, to_global ? T_KEYMAP_G : T_KEYMAP_V);
            if (!k) break;
            k->param[KEY_CENTRE] = 12 * (static_cast<int32_t>(s.v[MP_NF_CTR]) + 1);          // C1 .. C7 = notes 24 .. 96
            k->param[KEY_SPAN] = 12 * static_cast<int32_t>(s.v[MP_NF_SPAN]);
            if (to_global) { ensure_gate_in(); b.cable(RN_GATE_IN, 2, id, Dst::In, 0); } else b.cable(RN_NOTE, 0, id, Dst::In, 0);
        } else if (s.type == MOD_RANDOM) {
            NodeDesc *r = b.add(id, to_global ? T_RANDOM_G : T_RANDOM_V);
            if (!r) break;
            r->param[RND_MODE] = static_cast<int32_t>(s.v[MP_RN_MODE]);
            r->param[RND_RATE] = static_cast<int32_t>(std::lround(12.0 * kSemi * std::log2(s.v[MP_RN_RATE])));
            r->param[RND_SYNC] = rack_sync_len(&s);
            r->param[RND_SLEW] = static_cast<int32_t>(std::lround(s.v[MP_RN_SLEW]));
            r->param[RND_UNIPOLAR] = s.v[MP_RN_POL] > 0.5f ? 1 : 0;
            if (static_cast<int>(s.v[MP_RN_MODE]) == RNDM_NOTE) {                           // a new value on each key: the voice's gate, or GateIn's retrigger
                if (to_global) { ensure_gate_in(); b.cable(RN_GATE_IN, 1, id, Dst::In, 0); } else b.cable(RN_NOTE, 1, id, Dst::In, 0);
            }
        } else if (is_proc(i)) {
            if (!tgt[i].supported) continue;                         // (nothing to send to: no node)
        } else if (s.type == MOD_OSC) {
            per_voice = true;                                        // the node already exists: it is the oscillator (a voice cannot reach what runs once)
        } else if (s.type == MOD_ENV) {
            NodeDesc *e = b.add(id, to_global ? T_ENV_G : T_ENV);
            if (!e) break;
            e->param[ENV_ATTACK] = ms_i(s.v[MP_EN_A]); e->param[ENV_DECAY] = ms_i(s.v[MP_EN_D]);
            e->param[ENV_SUSTAIN] = q(s.v[MP_EN_S]); e->param[ENV_RELEASE] = ms_i(s.v[MP_EN_R]);
            e->param[ENV_HOLD] = static_cast<int32_t>(s.v[MP_EN_HOLD]); e->param[ENV_START] = q(s.v[MP_EN_START]);
            e->param[ENV_A_CURVE] = q(s.v[MP_EN_ACV] / 100.0); e->param[ENV_D_CURVE] = q(s.v[MP_EN_DCV] / 100.0); e->param[ENV_R_CURVE] = q(s.v[MP_EN_RCV] / 100.0);
            if (to_global) { ensure_gate_in(); b.cable(RN_GATE_IN, gate_of[first_global], id, Dst::In, 0); } else b.cable(RN_NOTE, 1, id, Dst::In, 0);
            tail_ms = std::max(tail_ms, static_cast<double>(s.v[MP_EN_R]) + s.v[MP_EN_HOLD]);   // (a voice lives through its release)
        } else if (s.type == MOD_EG) {
            per_voice = true;                                        // (no global EG yet: a target that runs once is not realised)
            NodeDesc *e = b.add(id, T_EG);
            if (!e) break;
            for (int pt = 0; pt < 4; pt++) {
                e->param[EG_T1 + 3 * pt] = static_cast<int32_t>(s.v[3 * pt]);
                e->param[EG_L1 + 3 * pt] = q(s.v[3 * pt + 1] / 100.0);
                e->param[EG_C1 + 3 * pt] = q(s.v[3 * pt + 2] / 100.0);
            }
            e->param[EG_SUSTAIN] = static_cast<int32_t>(s.v[MP_EG_SUS]); e->param[EG_RELEASE] = ms_i(s.v[MP_EG_REL]);
            e->param[EG_RCURVE] = q(s.v[MP_EG_RCV] / 100.0); e->param[EG_ONESHOT] = s.v[MP_EG_ONE] > 0.5f ? 1 : 0;
            b.cable(RN_NOTE, 1, id, Dst::In, 0);
            tail_ms = std::max(tail_ms, static_cast<double>(s.v[MP_EG_REL]));
        } else if (s.type == MOD_FOLLOW) {
            if (!outp[i].built) continue;                            // (built above, with its inputs; nothing into it: no node)
            per_voice = !ef_global[i];
        } else {
            continue;                                                // MS: its lanes, below
        }
        // A follower's cable is one block late (a delayed cable) where it closes a loop: a target whose audio reaches what the follower
        // listens to (it follows itself: a compressor, an auto-wah on its own filter), or a voice target of a follower that runs once
        // (which reads the voices' sum). Elsewhere it is direct, so a slow target keeps its once-a-block reading.
        auto ef_late = [&](int ti) {
            if (s.type != MOD_FOLLOW) return false;
            if (ef_global[i] && !tgt_global[ti]) return true;
            if (ti == kVoiceT) return false;
            for (int k = 0; k < rack.n_cables; k++) {
                const int a = rack.cable[k].kind == CABLE_AUDIO && rack.cable[k].to == s.id ? rack_find(&rack, rack.cable[k].from) : RACK_NONE;
                if (a != RACK_NONE && (a == ti || rack_audio_reaches(&rack, ti, a))) return true;
            }
            return false;
        };
        for (int k = 0; k < nt; k++) {
            if (per_voice && tgt_global[tg[k].ti]) continue;
            const Target &tt = tgt[tg[k].ti];
            const q15 d = qd(tg[k].depth / tg[k].dt.range);          // Dpth is in the target's unit
            const bool late = ef_late(tg[k].ti) || (is_proc(i) && tg[k].ti != kVoiceT && is_proc(tg[k].ti) && proc_late[i][tg[k].ti]);
            b.cable(id, 0, tt.node, Dst::Param, tg[k].dt.dst, d, late);
            if (tt.node2) b.cable(id, 0, tt.node2, Dst::Param, tg[k].dt.dst, d, late);
        }
    }

    // ---- motion sequencers: one engine node per MS module, one cable per lane that has a realisable target
    for (int i = 0; i < count && out.ms_count < MS_POOL; i++) {
        if (rack.slot[i].type != MOD_MSEQ) continue;                 // (FM, Strings, Input: only its lanes on the voice of FM or Strings play, per voice)
        const ms_pattern_t &pat = *rack_ms_const(&rack, i);
        int wired[MS_LANES] = {};
        bool any = false;
        for (int l = 0; l < MS_LANES; l++) {
            const ms_lane_t &ln = pat.lane[l];
            int ti = ln.tgt_id ? rack_target(&rack, ln.tgt_id) : RACK_NONE;
            if (ti == RACK_VOICE) {
                if (!tgt[kVoiceT].supported || ln.tgt_param >= voice_params) continue;
                wired[l] = kVoiceT + 1;
                any = true;
                continue;
            }
            if (!plays(i) || ti == RACK_NONE || ti == i || ti >= RACK_MAX || !tgt[ti].supported || !rack_ms_target_ok(static_cast<module_type_t>(rack.slot[ti].type), ln.tgt_param)) continue;
            wired[l] = ti + 1;
            any = true;
        }
        if (!any) continue;
        const int id = node_of(rack.slot[i].id);
        if (!b.add(id, T_MSEQ)) break;
        for (int l = 0; l < MS_LANES; l++) {
            if (!wired[l]) continue;
            const ms_lane_t &ln = pat.lane[l];
            const int ti = wired[l] - 1;
            DepthTarget dt;
            if (ti == kVoiceT) dt = voice_target(out.str, ln.tgt_param);
            else if (!depth_target(rack.slot[ti], ln.tgt_param, true, dt)) continue;
            b.cable(id, l, tgt[ti].node, Dst::Param, dt.dst, qd(ln.depth / dt.range));
            if (tgt[ti].node2) b.cable(id, l, tgt[ti].node2, Dst::Param, dt.dst, qd(ln.depth / dt.range));
        }
        MotionBlob &mb = out.ms_blob[out.ms_count];
        for (int l = 0; l < MS_LANES; l++) {
            for (int k = 0; k < MS_STEPS; k++) mb.val[l][k] = pat.lane[l].val[k];
            mb.active[l] = pat.lane[l].active;
            mb.linear[l] = pat.lane[l].linear;
            mb.bipolar[l] = pat.lane[l].bipolar;
        }
        out.ms_node[out.ms_count++] = id;
    }

    // ---- the voice's end (ADR-054): when it falls silent after its key, at the latest after the longest release of the envelopes (or the
    //      release fade, the synth's own release) and 400 ms more
    vo->param[VO_TAIL_MS] = ms_i(std::max(tail_ms, static_cast<double>(kFadeMs)) + 400.0);
    return b.ok;
}

}  // namespace sc
