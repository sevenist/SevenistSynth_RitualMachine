#pragma once
// Rack -> engine graph (ADR-026, ADR-054). Translates the application's data (rack_t with its general settings; synth_params_t for the
// FM, Strings and Input voices) into a GraphDesc for the engine. The audio is the rack's audio cables; each module runs per voice or once
// (rack_slot_is_shared). Where per-voice audio enters something that runs once (a module's input, or OUT) the voices are summed on a
// voice bus: VoiceOut input b -> BusIn b (RN_BUSIN0 + b); a per-voice source with no amplitude envelope on its way goes in through a
// Para gate (an envelope that runs once follows: paraphony) or a short release fade. FM / Strings: NoteIn -> their voice -> VoiceOut
// input 0 -> BusIn 0, then into the part that runs once where rack_voice_into says; Input: the AudioIn there. -> MasterOut.
// Node ids are stable (derived from the rack module ids), so a rebuild keeps the state of untouched modules.
#include "core/rack.h"
#include "core/synth_params.h"
#include "engine/core/graph.h"
#include "engine/modules/builtin.h"
#include "engine/modules/dx7_voice.h"
#include "engine/modules/motion_seq.h"
#include "engine/modules/strings_modules.h"

namespace sc {

// The output's limiter (MasterOut's Limit, dB): the MACHINE tab's Limit (cfg.limit_db). Every sound is raised by that much and a peak
// limiter keeps it under -0.5 dBFS, so the headroom a voice keeps for chords (VoiceOut at 0.5) is not lost when one note plays, and
// chords no longer clip (the line out of HWV2's ES8388 was about 18 dB under other synths, 2026-12-07). Both graphs (the synth's, the
// Pads') use it. The engine tests build with RM_TESTS_LIMIT_OFF (tools/host/build_engine_tests.ps1): they measure levels and timing to
// the sample, so there it stays off whatever the setting.
inline int32_t master_limit_db(const synth_config_t &cfg) {
#ifdef RM_TESTS_LIMIT_OFF
    (void)cfg;
    return 0;
#else
    return cfg.limit_db;
#endif
}

struct RackGraph {
    GraphDesc g;
    bool fm = false;
    Dx7Patch fm_patch{};        // sent to the Dx7 node with set_blob (it does not fit in the parameter list)
    int dx7_node = 0;
    int ms_count = 0;                           // motion sequencers in the graph: node id and lane data (sent with set_blob) of each
    int ms_node[MS_POOL] = {};
    MotionBlob ms_blob[MS_POOL] = {};
    static constexpr int kMaxConv = 4;          // Convolver nodes and the IR each one plays (sent as taps with set_blob, see fx2_modules.h)
    int conv_count = 0;
    int conv_node[kMaxConv] = {}, conv_ir[kMaxConv] = {}, conv_len[kMaxConv] = {};
    bool str = false;                           // the Strings type: a key's voices: their offsets and levels (sent to RN_STR with set_blob), copies.n the voices a key starts
    StrCopies copies{};
    VoicePans pans{};                           // ... and where each one sits (sent to RN_VOICE_OUT)
};

enum RackNode : int {
    RN_NOTE = 1, RN_VOICE_OUT, RN_MASTER, RN_DX7,
    RN_STR,                                 // the Strings type: its voice module
    RN_GATE_IN,                             // the keyboard gate of the envelopes that run once
    RN_AUDIO_IN,                            // the Input type: the live input, its voice (ADR-053)
    RN_BUSIN0, RN_FADE_ENV = RN_BUSIN0 + RACK_VOICE_BUSES,   // the voice buses' BusIn; the release fade's envelope (per voice)
    RN_FADE_VCA0, RN_PGATE0 = RN_FADE_VCA0 + RACK_VOICE_BUSES,   // per voice bus: its release fade's VCA, its Para gate
    RN_TRACK = RN_PGATE0 + RACK_VOICE_BUSES,   // the backtrack's player (into the output's monitor input)
    RN_IDS_END,
    RN_MODULES = 32,         // module nodes: RN_MODULES + 2 * (rack id % 100) (+1 for the helper node of the same module, or the right channel of a pair)
    RN_EXTRA = 232           // RN_EXTRA + slot: a third node of a module (the envelope of a filter that is a pair), up to 255
};
inline int rack_module_node(int rack_id) { return RN_MODULES + 2 * (rack_id % 100); }   // a rack module's node (its first)
static_assert(RN_IDS_END <= RN_MODULES && RN_MODULES + 2 * RACK_MAX <= RN_EXTRA && RN_EXTRA + RACK_MAX <= 256, "the rack's node ids do not overlap");

// The Pads section's graph (ADR-041 decisions 23, 47-49): the Pads player's four stereo buses (Dry, A, B, C), the three FX chains and
// the output. `fx` is the pads' FX rack (core/rack.h: rack_t.fx, its rows are the chains FXA / FXB / FXC, its fx_route how they follow
// each other); `cfg` gives the master's volume and Mono. An empty chain passes its input on.
// Module nodes: RP_MODULES + 2 * (rack id % 100) (+1: the right channel of a pair). Behind each of a chain's first RACK_FX_SLOTS modules a
// punch switch, RP_PUNCH + row * RACK_FX_SLOTS + its place in the row; `punch_off`: bit row * RACK_FX_SLOTS + place = switched out.
enum PadsNode : int { RP_PADS = 1, RP_MASTER = 2, RP_PUNCH = 100, RP_MODULES = 300 };
bool pads_graph_build(const rack_t &fx, const synth_config_t &cfg, const Registry &reg, RackGraph &out, uint16_t punch_off = 0);

// The backtrack (ADR-067): the song's sample, which follows the clock. file: its catalog index (-1 = none); ticks: what it (start .. end, in
// frames; end 0: the file's) lasts, 1/96 beats, at any tempo (its speed follows, ADR-093); level: 0..100 %, 0 = muted. It goes to the output's monitor input: heard,
// never recorded.
// from: another file that plays on, at its level, until this one takes over (-1 = none): at the loop's next start, or as soon as it is loaded.
struct RackTrack {
    int file = -1, ticks = 0, level = 0, from = -1, from_level = 0;
    bool at_start = false;
    uint32_t start = 0, end = 0, from_start = 0, from_end = 0;
};

// `reg` supplies the default parameters of each module type. Returns false if the graph does not fit the limits.
// `slot_of_file[i]` is the sample-bank slot of catalog file i (-1 = not loaded), `n_files` its length (may be null / 0).
bool rack_graph_build(const rack_t &rack, const synth_params_t &params, const Registry &reg, RackGraph &out,
                      const int16_t *slot_of_file = nullptr, int n_files = 0, const RackTrack *track = nullptr);

}  // namespace sc
