// The RITUAL tab: the Ritual Machine's synth, built and played with the mouse and the keyboard by the board's own engine, saved as the
// board's presets (rm_host.h). The synth's rack is a graph of modules and cables (ADR-054): the tab draws it as the board's map lays it
// out (core/nav_graph.h), the signal running down to OUT, the modulators beside what they modulate.
//
//   left     the modules (drag one onto a module: after it, a modulator on it; onto OUT: at the end of the signal; onto the ground: no
//            cables yet; or double click / Enter: after the selection), then the preset's file block
//   centre   the general settings (the sound's type first), the rack (the graph; FM, Strings and Input: their voice on top, as the board's
//            boxes: the six operators, a key's voices with their lowpass and envelope), the selection's values and cables
//   right    the 12 sound macros (3 layers of 4: none held, Shift, Mod on the board; 13..16 are the board's own, not a sound's) and the selected one's destinations
//
// The pointer: a click selects (Ctrl: adds or takes away, Shift: a range), a drag on the rack's empty ground selects a zone, the small
// square on a module's right edge drags a cable (onto another module or OUT: a menu of what it can drive), a right click opens a menu
// (a module's: Insert before / after it; OUT's: Insert before it, the voice's: Insert after it),
// the wheel scrolls (on a knob: turns it). The keys (nothing focused): the arrows walk the nodes, Delete, Ctrl+C / X / V / D / A, Ctrl+R
// randomize (Ctrl+Shift+R: a variation), Esc.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <utility>
#include <vector>
#include "file_block.h"
#include "board_link.h"
#include "rm_host.h"
#include "scope.h"
#include "studio.h"
#include "control/curve.h"
#include "core/nav_graph.h"
#include "engine/modules/motion_seq.h"
#include "platform/engine/engine_synth.h"
#include "platform/engine/rack_cost.h"
#include "platform/engine/rack_costs_table.h"

namespace studio {

namespace {
using rm::Sound;

constexpr int kLeftW = 152, kMacW = 190;
constexpr int kGenH = 18, kTileW = 54, kTileH = 38, kGapX = 12, kGapY = 18, kPad = 6;
constexpr int kCellW = 46, kCellH = 58;
constexpr int kVoice = 1000, kOut = 1001;                   // the voice (FM, Strings, Input) and OUT as nodes (module ids are 1..253)
constexpr int kVoiceBox = 1002;                             // ... and the voice's boxes (nav_graph.h NAV_OP0 + k): FM's operators, Strings' voices, STR_BOX_LP, STR_BOX_ENV
constexpr int kBoxH = 28;                                   // their tiles' height (kTileW wide, less when a row has many)
std::string g_board_port;                                   // the board's COM port for Send ("" none)
constexpr int kFileRows = 7;
constexpr int kFileH = file_block_h(kFileRows, true);
constexpr int kPalRow = 11;

// The menus (wg_menu_*): one id each.
enum Menu { M_TILE = 1, M_GROUND, M_KNOB, M_CONNECT, M_MACRO, M_INSERT, M_LANE, M_LANE_VALUE, M_VOICE };
// A lane's widgets (a motion sequencer's, in the inspector).
enum VoicePart { kVoiceMute, kVoiceAdd, kVoiceStack, kVoicePatch };      // the voice inspector's buttons (Add: Remove, when the voice plays; Mute: the lowpass's On)
enum LanePart { kLaneSteps, kLaneTarget, kLaneDepth, kLaneSmooth, kLaneBipolar, kLaneParts };
int menu_id(int m) { return WG_ID(F_RM_MENU, m); }

Sound &S() { return rm::sound(); }
rack_t &RK() { return rm::sound().rack; }

struct Tile { int id; gui_rect_t r; };

struct Ritual {
    std::vector<int> sel;                       // module ids (or kVoice or one of its boxes, alone)
    int primary = 0, anchor = 0;                // the one the inspector shows; the start of a Shift range
    int scroll = 0, pal_scroll = 0, insp_scroll = 0;
    int macro_sel = 0, dest_sel = 0;
    unsigned turned = 0;                        // ritual_macros_turned()
    int file_sel = 0, drive_sel = 0;
    bool band = false, band_add = false;        // a zone being drawn on the rack's ground
    int bx = 0, by = 0;
    int menu_target = 0;                        // the node a tile menu or the Insert menu is about (a module's id, kVoice, kOut)
    bool insert_after = true;                   // the Insert menu: after the node, or before it
    ctl_target_t menu_knob{};                   // the knob menu's value
    int link_from = 0, link_to = 0;             // the connect menu: module ids (or kVoice / kOut)
    int lane = 0, lane_step = 0;                // a motion sequencer: the lane the menus are about; the step the keys edit, or the last one drawn
    uint32_t seed = 1;
    nav_graph_t graph{};                        // the rack's graph as laid out (nav_place), kept while the rack's shape is the same
    uint32_t layout_key = 0;
    int box_w[NAV_OPS] = {};                    // ... its voice boxes' widths
    int scrolled_for = 0;                       // the selection the view last followed
    // this frame's layout
    gui_rect_t rack{}, insp{};
    int insp_need = 120;                        // the height the inspector's content took last frame (the rack gets the rest)
    std::vector<Tile> tiles;                   // the nodes on show: modules, the voice, OUT
    bool over_knob = false;                     // the pointer is on a value's knob (Ctrl+C / V copy a value, not modules)
    std::vector<gui_rect_t> knob_r;             // the inspector's knobs, the macros' handles, the list's entries (the self-test's)
    gui_rect_t handle_r[SYNTH_UI_SOUND_MACROS]{};
    gui_rect_t env_trig_r{};                    // the inspector's Env trig (a Para module; else empty)
    gui_rect_t lane_r[MS_LANES][kLaneParts]{};  // the lanes' widgets (LanePart; a motion sequencer, else empty)
    gui_rect_t pal_r[MOD_TYPE_COUNT]{};
    gui_rect_t type_r[3]{};                     // the sound type's tabs: Modular, FM, Strings
    gui_rect_t voice_r[4]{};                    // the voice inspector's buttons (VoicePart; else empty)
} g;

bool inside(gui_rect_t r, int x, int y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }
int slot_of(int id) { return id > 0 && id < kVoice ? rack_find(&RK(), id) : RACK_NONE; }
bool has_voice() { return synth_type_has_voice(RK().cfg.type) != 0; }
bool is_fm() { return synth_type_is_fm(RK().cfg.type); }
bool is_str() { return synth_type_is_strings(RK().cfg.type); }
bool has_boxes() { return is_fm() || is_str(); }                // the voice is shown as boxes (the Input's is one tile)
int box_of(int id) { return id >= kVoiceBox && id < kVoiceBox + NAV_OPS && has_boxes() ? id - kVoiceBox : -1; }    // a node's box, -1: not one
bool is_voice(int id) { return (id == kVoice && has_voice()) || box_of(id) >= 0; }
str_params_t &STR() { return rm::sound().params.str; }
dx7_patch_t &FM() { return RK().cfg.fm; }
int str_voice_of(int id) { const int b = box_of(id); return is_str() && b < STR_VOX ? b : -1; }      // a box that is a key's voice k (0..3), -1: not one
// A cable's end in the rack's terms: a slot, RACK_VOICE, RACK_OUT (RACK_NONE: nothing).
int end_of(int id) { return is_voice(id) ? RACK_VOICE : id == kOut ? RACK_OUT : slot_of(id); }
// What a modulation goes to (a target's id in the rack): a slot, RACK_VOICE (a voice that takes modulation: FM's, Strings'), RACK_NONE.
int target_of(int id) { return id ? rack_target(&RK(), id) : RACK_NONE; }
// The name of value `param` of a target, as its menus say it: "Cutoff"; the voice's with its part: "OP3 Lvl".
std::string value_name(int to, int param) {
    const rack_t &r = RK();
    if (to >= 0) return rack_param_long(static_cast<module_type_t>(r.slot[to].type), param);
    char part[16];
    rack_target_name(&r, to, param, part, sizeof part);
    return std::string(part) + " " + rack_target_param(&r, to, param);
}
// The voice's values a modulation can go to (none: it takes no modulation). `node`: kVoice, all of them; a box, its own (one of Strings'
// voices or its envelope has none of its own: the oscillators', which move every voice).
std::vector<int> voice_values(int node = kVoice) {
    std::vector<int> all, own, whole;
    if (rack_target_takes(&RK(), RACK_VOICE))
        for (int p = 0; std::strcmp(rack_target_param(&RK(), RACK_VOICE, p), "?"); p++) {                   // ("?": past the last)
            all.push_back(p);
            const int b = rack_voice_box(&RK(), p);
            if (b < 0) whole.push_back(p); else if (b == box_of(node)) own.push_back(p);
        }
    return box_of(node) < 0 ? all : own.empty() ? whole : own;
}
bool is_sel(int id) { return std::find(g.sel.begin(), g.sel.end(), id) != g.sel.end(); }
void changed() { rm::preset_dirty = true; }

void select_only(int id) { g.sel.assign(1, id); g.primary = g.anchor = id; g.insp_scroll = 0; }
void select_none() { g.sel.clear(); g.primary = g.anchor = 0; }
void toggle_sel(int id) {
    auto it = std::find(g.sel.begin(), g.sel.end(), id);
    if (it != g.sel.end()) { g.sel.erase(it); if (g.primary == id) g.primary = g.sel.empty() ? 0 : g.sel.back(); }
    else { if (id >= kVoice || (!g.sel.empty() && g.sel[0] >= kVoice)) g.sel.clear(); g.sel.push_back(id); g.primary = g.anchor = id; }
}
void tidy_sel() {                               // ids of modules that went (and the voice of a type that has none, its boxes)
    std::vector<int> keep;
    for (int id : g.sel) if (is_voice(id) || slot_of(id) != RACK_NONE) keep.push_back(id);
    g.sel = keep;
    if (!is_sel(g.primary)) g.primary = g.sel.empty() ? 0 : g.sel.back();
}

// The selection's modules in slot order.
std::vector<int> sel_slots() {
    std::vector<int> s;
    for (int id : g.sel) { const int k = slot_of(id); if (k != RACK_NONE) s.push_back(k); }
    std::sort(s.begin(), s.end());
    return s;
}

// A node's name: a module's ("5 FL"), the voice's ("FM", "STR", "IN"), "OUT".
void end_name(int end, char *out, int n) {
    const rack_t &r = RK();
    if (end == RACK_OUT) std::snprintf(out, static_cast<size_t>(n), "OUT");
    else if (end == RACK_VOICE) std::snprintf(out, static_cast<size_t>(n), "%s", synth_type_is_fm(r.cfg.type) ? "FM" : synth_type_is_input(r.cfg.type) ? "IN" : "STR");
    else if (end >= 0 && end < r.count) rack_slot_name(&r, end, out, n);
    else if (n > 0) out[0] = 0;
}

// A voice node's name: "FM", "OP3", "STR", "V2", "LP", "ENV".
std::string voice_name(int id) {
    const int b = box_of(id);
    char nm[16];
    if (b < 0) { end_name(RACK_VOICE, nm, sizeof nm); return nm; }
    if (is_fm()) return "OP" + std::to_string(b + 1);
    return b == STR_BOX_LP ? "LP" : b == STR_BOX_ENV ? "ENV" : "V" + std::to_string(b + 1);
}

// Why the rack would refuse `type`.
void say_refused(module_type_t type) {
    const rack_t &r = RK();
    if (r.count >= RACK_MAX) { message("The rack is full: %d modules at most", RACK_MAX); return; }
    if (type == MOD_MSEQ) for (int i = 0, n = 0; i < r.count; i++) if (r.slot[i].type == MOD_MSEQ && ++n >= MS_POOL) { message("%d motion sequencers at most", MS_POOL); return; }
    if (rack_type_voice_only(type) && has_voice()) { message("%s runs per voice: %s plays its own voice", rack_type_name(type), synth_type_name(static_cast<synth_type_t>(r.cfg.type))); return; }
    message("%s cannot go there (the graph's rules: a resonator after what runs once, the 4 voice buses)", rack_type_name(type));
}

// What a module added says.
void say_added(int m, module_type_t type) {
    const rack_t &r = RK();
    char nm[16];
    rack_slot_name(&r, m, nm, sizeof nm);
    if (type == MOD_MSEQ) { message("%s %s added: say below what its lanes drive", nm, rack_type_name(type)); return; }
    const bool cabled = rack_audio_ins(&r, m) + rack_audio_outs(&r, m) + rack_mod_targets(&r, m) > 0;
    message(cabled ? "%s %s added" : "%s %s added: cable it (drag the square on its edge)", nm, rack_type_name(type));
}

// What a motion sequencer's lane can drive: the values the engine moves (the Morph: of an engine's oscillator only).
bool lane_can(const rack_slot_t &t, int param) {
    if (t.type == MOD_OSC && param == 3 && rack_wave_id(static_cast<int>(t.v[MP_OC_WAVE])) < OC_FIRST_ENGINE) return false;
    return rack_ms_target_ok(static_cast<module_type_t>(t.type), param);
}

// The values of a target (a slot, RACK_VOICE: those of its node `node`) a lane can drive.
std::vector<int> lane_values(int to, int node = kVoice) {
    if (to == RACK_VOICE) return voice_values(node);
    std::vector<int> v;
    if (to < 0) return v;
    const rack_slot_t &s = RK().slot[to];
    for (int p = 0; p < rack_param_count(static_cast<module_type_t>(s.type)); p++) if (lane_can(s, p)) v.push_back(p);
    return v;
}

// A target's id: a module's, the voice's, 0 (nothing).
uint8_t id_of_target(int to) { return static_cast<uint8_t>(to == RACK_VOICE ? RACK_ID_VOICE : to >= 0 ? RK().slot[to].id : 0); }

// A lane onto a target's value (`to` RACK_NONE: onto nothing), its depth that unit's default.
void lane_onto(ms_lane_t &l, int to, int param) {
    l.tgt_id = id_of_target(to);
    l.tgt_param = static_cast<uint8_t>(l.tgt_id ? param : 0);
    if (l.tgt_id) l.depth = rack_target_unit(&RK(), l.tgt_id, param)->def;
}

// Insert: a module before or after a node (`at`: a module's id, kVoice, kOut; rack_insert_by).
void insert_new(module_type_t type, int at, bool after) {
    rack_t &r = RK();
    const int m = rack_insert_by(&r, end_of(at), after, type);
    if (m == RACK_NONE) { say_refused(type); return; }
    select_only(r.slot[m].id);
    changed();
    say_added(m, type);
}

// A new module put by a node (`at`: a module's id, kVoice or a box of it, kOut; 0: none). Onto an audio module or the voice, a processor goes after it
// (between it and all it goes to; with nothing, cabled from it into OUT); onto OUT, at the end of the signal (rack_append); a modulator onto
// a module (or a voice that takes modulation, the box it falls on) modulates its first value; a source onto a module that takes audio feeds it; anywhere else it has no cables yet.
void place_new(module_type_t type, int at) {
    rack_t &r = RK();
    static rack_t old;
    old = r;
    const int a = end_of(at);
    const bool proc = rack_is_processor(type), source = type == MOD_OSC || type == MOD_SAMPLER;
    int m = RACK_NONE;
    if (a == RACK_OUT && proc) m = rack_append(&r, type);
    else if (proc && rack_insert_place(&r, a, true)) m = rack_insert_by(&r, a, true, type);
    else if (rack_can_target(type) && rack_is_modulator(type) && rack_target_takes(&r, a)) {
        if ((m = rack_add(&r, type)) != RACK_NONE) rack_set_target(&r, m, a, a == RACK_VOICE ? voice_values(at)[0] : 0);   // (refused: no target yet)
    } else if (type == MOD_MSEQ && rack_target_takes(&r, a)) {                     // (its first lane on that target's first value)
        if ((m = rack_add(&r, type)) != RACK_NONE) if (const std::vector<int> v = lane_values(a, at); !v.empty()) lane_onto(rack_ms(&r, m)->lane[0], a, v[0]);
    } else if (source && a >= 0 && rack_takes_audio(static_cast<module_type_t>(r.slot[a].type))) {
        if ((m = rack_add(&r, type)) != RACK_NONE) rack_audio_connect(&r, m, a, 0);
    } else m = rack_add(&r, type);
    if (m == RACK_NONE) { r = old; say_refused(type); return; }
    select_only(r.slot[m].id);
    changed();
    say_added(m, type);
}

// Where a new module goes when it is not dropped: by the selection (as a drop on it), else a processor at the end of the signal.
void add_here(module_type_t type) {
    const int at = end_of(g.primary) != RACK_NONE ? g.primary : (rack_is_processor(type) ? kOut : 0);
    place_new(type, at);
}

/* ---------------- the clipboard of modules ---------------- */

struct Clip {
    std::vector<rack_slot_t> slots;
    std::vector<ms_pattern_t> ms;               // a motion sequencer's pattern (the others: unused)
    std::vector<rack_cable_t> cables;           // the cables out of the copied modules
    std::vector<std::pair<int, int>> outside;   // the modules outside the copy it points at: id, type
    int sound_type = 0;                         // the sound's type: a voice it modulates is the same one only in that type
};
Clip g_clip;

// The clipboard of a voice's box: an operator's values, or one of Strings' voices'.
struct BoxClip { int type = -1; dx7_op_t op{}; float voice[STV_COUNT] = {}; } g_box_clip;      // type: the sound's it comes from, -1 empty
bool box_copies(int id) { return is_fm() ? box_of(id) >= 0 : str_voice_of(id) >= 0; }           // a box whose values are copied as one
bool box_pastes(int id) { return box_copies(id) && g_box_clip.type == RK().cfg.type; }
void box_copy(int id) {
    g_box_clip.type = RK().cfg.type;
    if (is_fm()) g_box_clip.op = FM().op[box_of(id)];
    else for (int j = 0; j < STV_COUNT; j++) g_box_clip.voice[j] = param_norm(&S().params, str_voice_param(str_voice_of(id), static_cast<str_vox_t>(j)));
    message("%s copied", voice_name(id).c_str());
}
void box_paste(int id) {
    if (is_fm()) FM().op[box_of(id)] = g_box_clip.op;
    else for (int j = 0; j < STV_COUNT; j++) param_set_norm(&S().params, str_voice_param(str_voice_of(id), static_cast<str_vox_t>(j)), g_box_clip.voice[j]);
    changed();
    message("Pasted on %s", voice_name(id).c_str());
}
bool box_muted(int id) { return is_fm() ? FM().mute >> box_of(id) & 1 : str_voice_of(id) >= 0 && STR().mute >> str_voice_of(id) & 1; }
void box_mute(int id) {
    const uint8_t bit = static_cast<uint8_t>(1u << box_of(id));
    if (is_fm()) FM().mute ^= bit; else STR().mute ^= bit;
    changed();
}
// Strings: a key plays up to voice k; voice k (not the first) taken out.
void voice_add(int k) { STR().voices = static_cast<float>(k + 1); select_only(kVoiceBox + k); changed(); }
void voice_remove(int k) { str_voice_remove(&STR(), k); select_only(kVoiceBox + std::min(k, str_voices(&STR()) - 1)); changed(); }

void copy_sel() {
    if (box_copies(g.primary)) { box_copy(g.primary); return; }
    const std::vector<int> ks = sel_slots();
    if (ks.empty()) return;
    Clip c;
    c.sound_type = RK().cfg.type;
    std::vector<int> ids;
    for (int k : ks) ids.push_back(RK().slot[k].id);
    auto in_copy = [&](int id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); };
    auto note = [&](int id) {
        const int k = slot_of(id);
        if (id && !in_copy(id) && k != RACK_NONE) c.outside.push_back({id, RK().slot[k].type});
    };
    for (int k : ks) {
        const rack_slot_t &s = RK().slot[k];
        c.slots.push_back(s);
        const ms_pattern_t *p = s.type == MOD_MSEQ ? rack_ms_const(&RK(), k) : nullptr;
        c.ms.push_back(p ? *p : ms_pattern_t{});
        note(s.tgt_id);
        if (p) for (const ms_lane_t &l : p->lane) note(l.tgt_id);
    }
    for (int i = 0; i < RK().n_cables; i++)
        if (in_copy(RK().cable[i].from)) { c.cables.push_back(RK().cable[i]); note(RK().cable[i].to); }
    g_clip = c;
    message("%d module(s) copied", static_cast<int>(c.slots.size()));
}

// Pastes the clipboard: new modules with the copy's values. Their targets and cables follow them: between the copies, to OUT, to the voice
// (in a sound of the same type), and to a
// module outside the copy when one of that number and type is here; each cable through the rack's rules (refused: left out). The pasted
// modules become the selection.
void paste() {
    if (box_pastes(g.primary)) { box_paste(g.primary); return; }
    if (g_clip.slots.empty()) { message("Nothing to paste: copy modules first (Ctrl+C)"); return; }
    rack_t &r = RK();
    std::vector<std::pair<int, int>> map;       // old id -> new id
    std::vector<int> made;
    int refused = 0;
    for (size_t i = 0; i < g_clip.slots.size(); i++) {
        const rack_slot_t s = g_clip.slots[i];
        const int at = rack_insert_slot(&r, r.count, &s, s.type == MOD_MSEQ ? &g_clip.ms[i] : nullptr);
        if (at == RACK_NONE) { refused++; continue; }
        map.push_back({g_clip.slots[i].id, r.slot[at].id});
        made.push_back(r.slot[at].id);
    }
    auto remap = [&](int id) -> int {
        if (!id) return 0;
        if (id == RACK_ID_OUT) return id;
        if (id == RACK_ID_VOICE) return r.cfg.type == g_clip.sound_type && target_of(id) != RACK_NONE ? id : 0;
        for (auto &m : map) if (m.first == id) return m.second;
        for (auto &o : g_clip.outside) {
            if (o.first != id) continue;
            const int k = rack_find(&r, id);
            return k != RACK_NONE && r.slot[k].type == o.second && std::find(made.begin(), made.end(), id) == made.end() ? id : 0;
        }
        return 0;
    };
    for (int id : made) {
        rack_slot_t &s = r.slot[rack_find(&r, id)];
        const int t = remap(s.tgt_id);
        if (!t) s.tgt_param = 0;
        s.tgt_id = static_cast<uint8_t>(t);
        if (ms_pattern_t *p = s.type == MOD_MSEQ ? rack_ms(&r, rack_find(&r, id)) : nullptr)
            for (ms_lane_t &l : p->lane) { const int lt = remap(l.tgt_id); if (!lt) l.tgt_param = 0; l.tgt_id = static_cast<uint8_t>(lt); }
    }
    for (const rack_cable_t &cb : g_clip.cables) {
        const int from = remap(cb.from), to = remap(cb.to);
        if (!from || !to || std::find(made.begin(), made.end(), from) == made.end()) continue;
        const int a = rack_find(&r, from), b = rack_find_end(&r, to);
        const bool ok = cb.kind == CABLE_AUDIO ? rack_audio_connect(&r, a, b, cb.param) : rack_mod_connect(&r, a, b, cb.param);
        if (ok && r.n_cables > 0 && cb.kind == CABLE_AUDIO) r.cable[r.n_cables - 1].amt = cb.amt;
        else if (ok && cb.kind == CABLE_MOD) {                  // (a first target, or a cable: its depth as copied)
            const int k = r.n_cables - 1;
            if (k >= 0 && r.cable[k].kind == CABLE_MOD && r.cable[k].from == from && r.cable[k].to == to) r.cable[k].amt = cb.amt;
        }
    }
    if (made.empty()) { message("The rack refused the paste (%s)", r.count >= RACK_MAX ? "full" : "its rules"); return; }
    g.sel = made;
    g.primary = g.anchor = made.back();
    changed();
    if (refused) message("%d module(s) pasted, %d refused (full, or the rules)", static_cast<int>(made.size()), refused);
    else message("%d module(s) pasted", static_cast<int>(made.size()));
}


void delete_sel() {
    if (const int k = str_voice_of(g.primary); k > 0 && k < str_voices(&STR())) { voice_remove(k); return; }
    std::vector<int> ks = sel_slots();
    if (ks.empty()) return;
    for (auto it = ks.rbegin(); it != ks.rend(); ++it) rack_delete(&RK(), *it);
    message("%d module(s) deleted", static_cast<int>(ks.size()));
    select_none();
    changed();
}

void select_all() {
    g.sel.clear();
    for (int i = 0; i < RK().count; i++) g.sel.push_back(RK().slot[i].id);
    g.primary = g.anchor = g.sel.empty() ? 0 : g.sel.back();
}

/* ---------------- the values' knobs ---------------- */

// A value shown as a knob: what it drives (a macro's target key), its name, its text, its position and default.
struct KnobSpec {
    ctl_target_t t{};
    const char *label = "";
    char value[24] = {};
    float v = 0, def = 0;
    int steps = 0;
};

uint16_t macro_color(int k) {                   // the board's palette, as RGB565 (core/led_palette.c's colours, approximately)
    static const uint16_t c[8] = {CANVAS_HEX(0x4C8DFF), CANVAS_HEX(0x2EC4B6), CANVAS_HEX(0xA06CFF), CANVAS_HEX(0xFFD23F),
                                  CANVAS_HEX(0xFF6FB5), CANVAS_HEX(0x9BE15D), CANVAS_HEX(0x6CC3FF), CANVAS_HEX(0xFF9F43)};
    return c[k % 8];
}

// The modulation target of a module's value i (rack_param_name's list), -1: none drives that value.
int mod_param_of(const rack_t &r, int slot, int i) {
    const module_type_t t = static_cast<module_type_t>(r.slot[slot].type);
    const char *lab = rack_mparam_label(t, i);
    for (int p = 0; p < rack_param_count(t); p++) {
        const char *pn = rack_param_name(t, p);
        if (!std::strcmp(pn, lab) || (!std::strcmp(pn, "Pit") && !std::strcmp(lab, "Crs"))) return p;
    }
    return -1;
}

void open_knob_menu(wg_ctx_t &c, const KnobSpec &k) {
    g.menu_knob = k.t;
    wg_menu_open(&c, menu_id(M_KNOB));
}

// What modulates a value: its target (a slot, RACK_VOICE; RACK_NONE: nothing can) and the target's parameter.
std::pair<int, int> modulated_by(const ctl_target_t &t) {
    const std::pair<int, int> none{RACK_NONE, 0};
    if (t.kind == MACRO_MODULE) {
        const int s = slot_of(t.id), p = s == RACK_NONE ? -1 : mod_param_of(RK(), s, t.prm);
        return p < 0 ? none : std::pair<int, int>{s, p};
    }
    if (t.kind == MACRO_FM && is_fm()) {
        if (t.id == DX7_GLOBAL_OP) return t.prm == DXG_FB ? std::pair<int, int>{RACK_VOICE, VP_FB} : none;
        return t.prm == DXV_LEVEL ? std::pair<int, int>{RACK_VOICE, VP_LEVEL1 + t.id} : t.prm == DXV_COARSE ? std::pair<int, int>{RACK_VOICE, VP_RATIO1 + t.id} : none;
    }
    if (t.kind != MACRO_GLOBAL || !is_str()) return none;
    const int p = t.prm == P_STR_DETUNE ? VS_DETUNE : t.prm == P_STR_PW ? VS_PW : t.prm == P_STR_LEVEL ? VS_LEVEL : t.prm == P_STR_LPCUT ? VS_CUT : -1;
    return p < 0 ? none : std::pair<int, int>{RACK_VOICE, p};
}

// False: it stays where it was (a value is kept to the digits it shows).
bool set_knob(const KnobSpec &k, float v) { rm::set_target_norm(S(), k.t, v); return rm::target_norm(S(), k.t) != k.v; }

void assign_macro(int m, const ctl_target_t &t, bool toggle) {
    mac_t &mc = S().ui.macro[m];
    const int at = mac_find(&mc, &t);
    char nm[32];
    rm::target_name(S(), t, nm, sizeof nm);
    if (at >= 0 && toggle) { mac_remove(&mc, at); message("M%d no longer drives %s", m + 1, nm); changed(); return; }
    if (at >= 0) { g.macro_sel = m; g.dest_sel = at; return; }
    const float now = rm::target_norm(S(), t);
    ctl_map_t map = ctl_map_plain(t);
    if (now >= 0) { map.min = std::max(0.f, now - 0.15f); map.max = std::min(1.f, now + 0.15f); }   // (around where it is: nothing jumps)
    const int d = mac_add(S().ui.macro, m, map);
    if (d < 0) { message(mc.n >= MAC_DESTS ? "M%d drives %d destinations already (the most)" : "M%d cannot drive that (a loop)", m + 1, MAC_DESTS); return; }
    if (S().ui.macro[m].pos < 0) S().ui.macro[m].pos = 0.5f;
    g.macro_sel = m;
    g.dest_sel = d;
    changed();
    message("M%d drives %s: drag the ring around its knob to set how far", m + 1, nm);
}

// One knob: the value, the selected macro's ring on it, the macros that drive it (dots), its menu (a right click), a macro dropped on
// it, Ctrl+C / Ctrl+V over it.
void draw_knob(wg_ctx_t &c, int id, gui_rect_t cell, KnobSpec &k) {
    const wg_input_t &in = *c.in;
    mac_t *set = S().ui.macro;
    const bool macroable = k.t.kind != MACRO_NONE;
    mac_t &sel = set[g.macro_sel];
    const int di = macroable ? mac_find(&sel, &k.t) : -1;
    uint16_t dots[8];
    int nd = 0;
    if (macroable) for (int m = 0; m < SYNTH_UI_SOUND_MACROS && nd < 8; m++) if (mac_find(&set[m], &k.t) >= 0) dots[nd++] = macro_color(m);
    wg_knob_t kd{};
    kd.label = k.label;
    kd.value = k.value;
    kd.def = k.def;
    kd.steps = k.steps;
    if (di >= 0) { kd.ring = true; kd.ring_a = &sel.d[di].min; kd.ring_b = &sel.d[di].max; kd.ring_color = macro_color(g.macro_sel); }
    kd.dots = dots;
    kd.ndots = nd;
    float v = k.v;
    const int res = wg_knob(&c, id, cell, &v, &kd);
    if (res & WG_CHANGED) {
        bool moved = set_knob(k, v);                // (a detent or a key smaller than the digits shown: as many as move it)
        for (int n = 2; !moved && c.active != id && n <= 64; n *= 2) moved = set_knob(k, k.v + (v - k.v) * static_cast<float>(n));
        if (moved) changed();
    }
    if (res & WG_RING_CHANGED) { g.dest_sel = di; rm::macro_turn(S(), g.macro_sel, sel.pos); changed(); }
    const bool over = inside(cell, in.x, in.y);
    if (over) g.over_knob = true;
    if (c.hot == id) {
        if (di >= 0) wg_set_hint(&c, "%s %s   M%d: %d%%..%d%% (drag the ring; Shift: its start)   right click: menu", k.label, k.value, g.macro_sel + 1, ctl_pct(sel.d[di].min), ctl_pct(sel.d[di].max));
        else wg_set_hint(&c, "%s %s   drag, wheel (Shift fine, Ctrl coarse), double / Ctrl click: default; Ctrl+C / V: copy / paste; right click: menu", k.label, k.value);
    }
    if (over && (in.pressed & WG_BTN_RIGHT)) open_knob_menu(c, k);
    if (over && (in.mods & WG_MOD_CTRL) && !(in.mods & WG_MOD_SHIFT)) {
        if (wg_key_pressed(&in, 'c')) copy_value(k.label, k.value, k.v);
        float pv;
        if (wg_key_pressed(&in, 'v') && paste_value(pv) && set_knob(k, pv)) { changed(); message("%s pasted", k.label); }
    }
    int m;
    if (macroable && wg_drop_target(&c, cell, kDndRmMacro, &m)) assign_macro(m, k.t, false);
}

// The knob of a value, by its target key: a module's, the Strings voice's, FM's. An FM value's default is the blank patch's.
KnobSpec value_knob(const ctl_target_t &t) {
    KnobSpec k;
    k.t = t;
    k.label = rm::target_label(S(), t);
    rm::target_format(S(), t, k.value, sizeof k.value);
    k.v = rm::target_norm(S(), t);
    k.steps = rm::target_steps(S(), t);
    if (t.kind == MACRO_MODULE) k.def = rm::module_default_norm(RK(), slot_of(t.id), t.prm);
    else {
        static rm::Sound defs;
        static bool have = false;
        if (!have) { synth_params_default(&defs.params); dx7_init(&defs.rack.cfg.fm); have = true; }
        k.def = rm::target_norm(defs, t);
    }
    return k;
}
KnobSpec module_knob(int slot, int i) { return value_knob(ctl_target(MACRO_MODULE, RK().slot[slot].id, i)); }

// The knobs of a voice node (kVoice, a box): what the inspector shows, and what Random and Init values move.
std::vector<KnobSpec> voice_knobs(int id) {
    std::vector<KnobSpec> ks;
    auto par = [&](std::initializer_list<param_id_t> ps) { for (param_id_t p : ps) ks.push_back(value_knob(ctl_target(MACRO_GLOBAL, 0, p))); };
    auto fm = [&](int op, std::initializer_list<int> vs) { for (int v : vs) ks.push_back(value_knob(ctl_target(MACRO_FM, op, v))); };
    const int b = box_of(id);
    if (is_fm()) {
        if (b < 0) fm(DX7_GLOBAL_OP, {DXG_ALGO, DXG_FB, DXG_BRIGHT, DXG_TIME});
        else fm(b, {DXV_LEVEL, DXV_COARSE, DXV_FINE, DXV_FIXED, DXV_VEL, DXV_KEY, DXV_EG_T1, DXV_EG_L1, DXV_EG_T2, DXV_EG_L2, DXV_EG_T3, DXV_EG_L3, DXV_EG_T4, DXV_EG_L4});
    } else if (is_str()) {
        if (b < 0) par({P_STR_WAVE, P_STR_OSC, P_STR_DETUNE, P_STR_MIX, P_STR_PW, P_STR_LEVEL, P_STR_VOX});
        else if (b == STR_BOX_LP) par({P_STR_LPCUT, P_STR_LPENV, P_STR_LPKEY, P_STR_LPVEL});
        else if (b == STR_BOX_ENV) par({P_AMP_A, P_AMP_D, P_AMP_S, P_AMP_R});
        else if (b < str_voices(&STR())) for (int j = 0; j < STV_COUNT; j++) par({str_voice_param(b, static_cast<str_vox_t>(j))});
    }
    return ks;
}

// Random values for the selection (nothing selected: every module), or a variation of what it has; its values back to their defaults.
// (A fixed frequency is left alone: an operator that stops following the keys is no sound to try.)
std::string sel_name(const char *none) { return is_voice(g.primary) ? voice_name(g.primary) : sel_slots().empty() ? none : "the selection"; }
void random_sel(bool vary) {
    const uint32_t seed = g.seed++ * 2654435761u;
    const float amount = vary ? 0.15f : 1.f;
    if (is_voice(g.primary)) {
        std::mt19937 rng(seed);
        std::uniform_real_distribution<float> u(0.f, 1.f);
        for (const KnobSpec &k : voice_knobs(g.primary))
            if (k.t.kind != MACRO_FM || k.t.id == DX7_GLOBAL_OP || k.t.prm != DXV_FIXED) set_knob(k, vary ? k.v + (u(rng) * 2.f - 1.f) * amount : u(rng));
    } else rm::randomize(RK(), sel_slots(), amount, seed);
    changed();
    message(vary ? "A variation of %s (Ctrl+Z: back)" : "Random values for %s (Ctrl+Z: back)", sel_name("every module").c_str());
}
void fm_blank() { RK().cfg.fm_patch = DX7_INIT; dx7_load_factory(&FM(), DX7_INIT); changed(); message("A blank patch: operator 1 alone, a sine"); }
void init_sel() {
    if (is_voice(g.primary)) for (const KnobSpec &k : voice_knobs(g.primary)) set_knob(k, k.def);
    else {
        std::vector<int> ks = sel_slots();
        if (ks.empty()) for (int i = 0; i < RK().count; i++) ks.push_back(i);
        for (int k : ks) rack_slot_reset(&RK(), k);
    }
    changed();
    message("Values back to their defaults (%s)", sel_name("every module").c_str());
}

/* ---------------- drawing pieces ---------------- */

uint16_t tile_color(const wg_theme_t &t, module_type_t type) {
    if (rack_is_modulator(type)) return CANVAS_HEX(0xC79BFF);
    if (type == MOD_OSC || type == MOD_SAMPLER) return CANVAS_HEX(0x7BD88F);
    if (rack_is_fx(type)) return CANVAS_HEX(0xFFB86C);
    return t.accent;
}

gui_rect_t tile_of(int id) {
    for (const Tile &t : g.tiles) if (t.id == id) return t.r;
    return gui_rect(0, 0, 0, 0);
}

/* ---------------- the left panel: modules, then the preset ---------------- */

struct PalEntry { const char *head; module_type_t type; };
const std::vector<PalEntry> &palette() {
    static std::vector<PalEntry> p;
    if (!p.empty()) return p;
    p.push_back({"SOURCES", MOD_TYPE_COUNT}); for (auto t : {MOD_OSC, MOD_SAMPLER}) p.push_back({nullptr, t});
    p.push_back({"SHAPE", MOD_TYPE_COUNT}); for (auto t : {MOD_FILTER, MOD_SAT, MOD_COMB, MOD_EQ, MOD_RING, MOD_GAIN, MOD_MIXER, MOD_COMP, MOD_LIMIT, MOD_TRANSIENT, MOD_SCOPE}) p.push_back({nullptr, t});
    p.push_back({"MOTION FX", MOD_TYPE_COUNT}); for (auto t : {MOD_TREM, MOD_PHASER, MOD_FLANGER, MOD_CHORUS, MOD_ENSEMBLE}) p.push_back({nullptr, t});
    p.push_back({"SPACE / TIME", MOD_TYPE_COUNT}); for (auto t : {MOD_DELAY, MOD_REVERB, MOD_HADAMARD, MOD_SPECTRAL, MOD_CAB, MOD_GLITCH, MOD_LOOPER}) p.push_back({nullptr, t});
    p.push_back({"MODULATORS", MOD_TYPE_COUNT}); for (auto t : {MOD_LFO, MOD_ENV, MOD_EG, MOD_MSEQ, MOD_VEL, MOD_FOLLOW, MOD_NOTEFOL, MOD_RANDOM, MOD_SLEW, MOD_MATH, MOD_FUNC, MOD_RANGE, MOD_QUANT}) p.push_back({nullptr, t});
    return p;
}

void draw_palette(wg_ctx_t &c, gui_rect_t R) {
    const wg_theme_t &t = c.theme;
    const wg_input_t &in = *c.in;
    wg_text(&c, R.x + 6, R.y + 12, "MODULES", t.dim);
    const gui_rect_t list = gui_rect(R.x + 2, R.y + 16, R.w - 4, R.h - 18);
    const auto &p = palette();
    const int total = static_cast<int>(p.size()) * kPalRow;
    const int max_scroll = std::max(0, total - list.h);
    if (in.wheel && inside(list, in.x, in.y)) g.pal_scroll -= in.wheel * kPalRow * 2;
    g.pal_scroll = std::max(0, std::min(max_scroll, g.pal_scroll));
    for (size_t i = 0; i < p.size(); i++) {
        const int y = list.y + static_cast<int>(i) * kPalRow - g.pal_scroll;
        if (y < list.y || y + kPalRow > list.y + list.h) {
            if (!p[i].head) wg_focusable(&c, WG_ID(F_RM_PAL, static_cast<int>(i)));
            continue;
        }
        if (p[i].head) { wg_text_small(&c, list.x + 2, y + 9, p[i].head, t.accent); continue; }
        const module_type_t type = p[i].type;
        const int id = WG_ID(F_RM_PAL, static_cast<int>(i));
        const gui_rect_t r = gui_rect(list.x, y, list.w, kPalRow - 1);
        g.pal_r[type] = r;
        wg_behavior(&c, id, r, true);
        const bool hot = c.hot == id;
        wg_fill(&c, r, hot ? t.line : (wg_has_focus(&c, id) ? t.panel2 : t.panel));
        wg_fill(&c, gui_rect(r.x + 2, r.y + 3, 3, 4), tile_color(t, type));
        char line[40];
        std::snprintf(line, sizeof line, "%s  %s", rack_type_code(type), rack_type_name(type));
        wg_text_small(&c, r.x + 8, r.y + 8, line, t.text);
        if (wg_has_focus(&c, id)) wg_focus_ring(&c, r);
        if ((c.active == id && in.double_click) || wg_focus_keys(&c, id).enter) { add_here(type); if (in.double_click) wg_set_focus(&c, 0); }
        if (hot)
            wg_set_hint(&c, "%s: drag it onto a module (after it; a modulator: on it), OUT (the end of the signal) or the ground (no cables); double click / Enter: by the selection%s",
                        rack_type_name(type), rack_type_voice_only(type) ? "; per voice only" : rack_type_shared_only(type) ? "; runs once on the voices' sum" : "");
        wg_drag_source(&c, id, kDndRmType, type, rack_type_code(type));
    }
    if (max_scroll > 0) {
        const int bh = std::max(12, list.h * list.h / total), by = list.y + (list.h - bh) * g.pal_scroll / max_scroll;
        wg_fill(&c, gui_rect(list.x + list.w - 3, by, 2, bh), t.line);
    }
}

void draw_file(wg_ctx_t &c, gui_rect_t R) {
    const wg_theme_t &t = c.theme;
    FileBlock fb{c, R.x + 4, R.w - 8, R.y + R.h - kFileH + 4};
    char shown[PRESET_NAME_MAX + 2];
    std::snprintf(shown, sizeof shown, "%s%s", rm::preset_name, rm::preset_dirty ? "*" : "");
    fb.title("PRESET", shown, st.edit_what == kEditPresetAs ? kEditPresetAs : kEditPreset);
    if (fb.rename(WG_ID(F_RM_FILE, 0), rm::preset_name, sizeof rm::preset_name, kEditPreset)) changed();
    if (fb.button(WG_ID(F_RM_FILE, 1), "New", 1)) ritual_new();
    if (c.hot == WG_ID(F_RM_FILE, 1)) wg_set_hint(&c, "Ctrl+N: a new sound of this type, no macro (Ctrl+Z brings back what was there)");
    fb.next();
    if (fb.button(WG_ID(F_RM_FILE, 2), "Save", 0)) ritual_save();
    if (c.hot == WG_ID(F_RM_FILE, 2)) wg_set_hint(&c, "Ctrl+S: presets/%s.preset on the simulator's card%s", rm::preset_name, rm::card_drive.empty() ? "" : " and on the board's");
    if (fb.button(WG_ID(F_RM_FILE, 3), "Save as", 1)) ritual_save_as();
    if (c.hot == WG_ID(F_RM_FILE, 3)) wg_set_hint(&c, "Ctrl+Shift+S: type its name (a/b: in the folder a), Enter saves it");
    fb.next();
    const std::vector<rm::PresetName> names = rm::preset_names();
    std::vector<std::string> shown_names;
    for (const auto &n : names) shown_names.push_back(n.on_card_only ? n.name + " (card)" : n.name);
    static std::string shown_for;                                    // the list follows the preset loaded or saved (not the one only typed)
    if (!rm::preset_dirty && shown_for != rm::preset_name) {
        for (size_t i = 0; i < names.size(); i++) if (names[i].name == rm::preset_name) g.file_sel = static_cast<int>(i);
        shown_for = rm::preset_name;
    }
    if (fb.files(WG_ID(F_RM_FILE, 4), shown_names, g.file_sel)) {
        std::string where;
        const std::string &nm = names[static_cast<size_t>(g.file_sel)].name;
        if (rm::load(nm.c_str(), where)) { select_none(); message("Loaded %s", where.c_str()); }
        else message("Could not read the preset %s", where.c_str());
    }
    if (c.hot == WG_ID(F_RM_FILE, 4)) wg_set_hint(&c, "The presets on the cards (wheel / arrows to pick, Load: Ctrl+Z goes back to the sound before)");
    fb.next();
    const std::vector<std::string> drives = rm::card_drives();
    g.drive_sel = std::max(0, std::min(static_cast<int>(drives.size()), g.drive_sel));
    char dl[48];
    std::snprintf(dl, sizeof dl, "Card: %s", rm::card_drive.empty() ? "none" : rm::card_drive.c_str());
    const int step = wg_stepper(&c, WG_ID(F_RM_FILE, 6), gui_rect(fb.x, fb.y, fb.w, 14), dl);
    if (step) {
        const int n = static_cast<int>(drives.size()) + 1;
        int at = 0;
        for (size_t i = 0; i < drives.size(); i++) if (drives[i] == rm::card_drive) at = static_cast<int>(i) + 1;
        at = ((at + step) % n + n) % n;
        rm::card_drive = at ? drives[static_cast<size_t>(at - 1)] : "";
    }
    if (!rm::card_drive.empty() && std::find(drives.begin(), drives.end(), rm::card_drive) == drives.end()) rm::card_drive.clear();   // (taken out)
    if (c.hot == WG_ID(F_RM_FILE, 6))
        wg_set_hint(&c, drives.empty() ? "No board card found (a drive with system/config): Save writes on the simulator's card only"
                                       : "The board's card in a card reader: Save writes the preset there too");
    fb.next();
    // The board on a COM port: its serial ports (listed again every 2 s), Send: the sound as it is here, onto the board (board_link.h)
    static std::vector<board::Port> ports;
    static auto listed = std::chrono::steady_clock::time_point{};
    if (std::chrono::steady_clock::now() - listed > std::chrono::seconds(2)) {
        ports = board::ports();
        listed = std::chrono::steady_clock::now();
        if (g_board_port.empty() || std::none_of(ports.begin(), ports.end(), [](const board::Port &p) { return p.name == g_board_port; }))
            g_board_port = !ports.empty() && ports[0].esp ? ports[0].name : "";     // (the ESP32's own USB by itself)
    }
    char bl[40];
    std::snprintf(bl, sizeof bl, "Board: %s", g_board_port.empty() ? "none" : g_board_port.c_str());
    if (const int bs = wg_stepper(&c, WG_ID(F_RM_FILE, 9), gui_rect(fb.x, fb.y, fb.w / 2 - 2, 14), bl)) {
        const int n = static_cast<int>(ports.size()) + 1;
        int at = 0;
        for (size_t i = 0; i < ports.size(); i++) if (ports[i].name == g_board_port) at = static_cast<int>(i) + 1;
        at = ((at + bs) % n + n) % n;
        g_board_port = at ? ports[static_cast<size_t>(at - 1)].name : "";
    }
    if (c.hot == WG_ID(F_RM_FILE, 9)) {
        const board::Port *p = nullptr;
        for (const board::Port &q : ports) if (q.name == g_board_port) p = &q;
        wg_set_hint(&c, "The board's serial port (its USB cable; a serial monitor must let it go): %s", p ? p->desc.c_str() : ports.empty() ? "no serial port" : "none picked");
    }
    if (fb.button(WG_ID(F_RM_FILE, 10), board::busy() ? "Sending" : "Send", 1)) ritual_send();
    if (c.hot == WG_ID(F_RM_FILE, 10))
        wg_set_hint(&c, "Ctrl+B: the sound as it is here onto the board over its port: presets/%s.preset on its card, and it plays it (a firmware with pput)", rm::preset_name);
    {
        bool ok;
        std::string msg;
        if (board::poll(ok, msg)) message("%s%s", ok ? "" : "Not sent: ", msg.c_str());
    }
    fb.next();
    fb.heading("SOUND DESIGN");
    if (fb.button(WG_ID(F_RM_FILE, 7), "Random", 0)) random_sel((c.in->mods & WG_MOD_SHIFT) != 0);
    if (c.hot == WG_ID(F_RM_FILE, 7)) wg_set_hint(&c, "Ctrl+R: random values for the selection (none: every module); Shift / Ctrl+Shift+R: a variation (15 %%)");
    if (fb.button(WG_ID(F_RM_FILE, 8), "Init values", 1)) init_sel();
    if (c.hot == WG_ID(F_RM_FILE, 8)) wg_set_hint(&c, "The values of the selection (none: every module) back to a new module's");
    (void)t;
}

/* ---------------- the rack ---------------- */

// Opens the Insert menu by a node (`at`: a module's id, kVoice, kOut); from another menu's item, where that menu was.
void open_insert(wg_ctx_t &c, int at, bool after, bool from_menu) {
    const gui_rect_t was = c.menu_r;
    g.menu_target = at;
    g.insert_after = after;
    wg_menu_open(&c, menu_id(M_INSERT));
    if (from_menu) c.menu_r = gui_rect(was.x + 12, was.y + 12, 0, 0);
}

// Insert: the types of the kind that place takes (processors into the audio; before a source or a modulator: modulators), in the
// list's order and groups, each where the rack takes it (a probe copy says).
void insert_menu(wg_ctx_t &c) {
    const int m = menu_id(M_INSERT);
    if (!wg_menu_is_open(&c, m)) return;
    rack_t &r = RK();
    const int a = end_of(g.menu_target);
    if (a == RACK_NONE || !rack_insert_place(&r, a, g.insert_after)) { wg_menu_close(&c); return; }
    char nm[16], title[48];
    end_name(a, nm, sizeof nm);
    std::snprintf(title, sizeof title, "INSERT %s %s", g.insert_after ? "AFTER" : "BEFORE", nm);
    wg_menu_title(&c, m, title);
    if (r.count >= RACK_MAX) { wg_menu_item(&c, m, "The rack is full", "", false); return; }
    static rack_t probe;
    const char *head = nullptr;
    for (const PalEntry &e : palette()) {
        if (e.head) { head = e.head; continue; }
        if (!rack_insert_fits(&r, a, g.insert_after, e.type)) continue;
        if (head) { wg_menu_separator(&c, m); head = nullptr; }
        probe = r;
        const bool ok = rack_insert_by(&probe, a, g.insert_after, e.type) != RACK_NONE;
        if (wg_menu_item(&c, m, rack_type_name(e.type), rack_type_code(e.type), ok)) { insert_new(e.type, g.menu_target, g.insert_after); return; }
    }
}

// The items of a node's menu that move its values.
void value_items(wg_ctx_t &c, int m) {
    if (wg_menu_item(&c, m, "Random values", "Ctrl+R", true)) random_sel(false);
    if (wg_menu_item(&c, m, "Vary values", "Ctrl+Shift+R", true)) random_sel(true);
    if (wg_menu_item(&c, m, "Init values", "", true)) init_sel();
}

// FM's or Strings' voice, a right click on one of its boxes.
void voice_menu(wg_ctx_t &c) {
    const int m = menu_id(M_VOICE);
    if (!wg_menu_is_open(&c, m)) return;
    const int id = g.menu_target, b = box_of(id), k = str_voice_of(id);
    if (!is_voice(id) || !has_boxes()) { wg_menu_close(&c); return; }
    wg_menu_title(&c, m, (voice_name(id) + (b >= 0 ? "" : is_fm() ? "  the voice" : "  the oscillators")).c_str());
    if (k >= str_voices(&STR())) {                                  // (a free voice)
        if (wg_menu_item(&c, m, "Add it", "double click", true)) voice_add(k);
        return;
    }
    if (b < 0 && is_fm() && wg_menu_item(&c, m, "Blank patch", "", true)) fm_blank();
    if (b < 0 && is_str()) for (int i = 0; i < STR_STACKS; i++) {
        char lab[32];
        std::snprintf(lab, sizeof lab, "Stack: %s", str_stack_name(i));
        if (wg_menu_check(&c, m, lab, "", true, str_stack_now(&STR()) == i)) { str_stack_set(&STR(), i); changed(); }
    }
    if (is_str() && b == STR_BOX_LP && wg_menu_check(&c, m, "Lowpass on", "", true, STR().lp_on)) { STR().lp_on ^= 1; changed(); }
    if (box_copies(id)) {
        if (wg_menu_check(&c, m, "Mute", "", true, box_muted(id))) box_mute(id);
        if (wg_menu_item(&c, m, "Copy", "Ctrl+C", true)) box_copy(id);
        if (wg_menu_item(&c, m, "Paste", "Ctrl+V", box_pastes(id))) box_paste(id);
        if (k >= 0 && wg_menu_item(&c, m, "Remove", "Del", k > 0)) voice_remove(k);
    }
    wg_menu_separator(&c, m);
    value_items(c, m);
    if (b >= 0 && !(is_str() && b == STR_BOX_LP)) return;
    wg_menu_separator(&c, m);                                       // (where the voice's audio leaves it)
    if (wg_menu_item(&c, m, "Insert after...", "", true)) open_insert(c, kVoice, true, true);
}

// The sound's type, as tabs: a sound of that type takes this one's place (the one last left in it here, else a new one). Gives the x after them.
int draw_types(wg_ctx_t &c, gui_rect_t R) {
    static constexpr int kTypes[] = {SYNTH_MODULAR, SYNTH_FM, SYNTH_STRINGS};
    int x = R.x;
    for (int i = 0; i < 3; i++) {
        const int type = kTypes[i], id = WG_ID(F_RM_GEN, 10 + i);
        const char *name = synth_type_name(static_cast<synth_type_t>(type));
        const bool now = RK().cfg.type == type;
        g.type_r[i] = gui_rect(x, R.y, wg_text_w(&c, name, false) + 18, R.h);
        x += g.type_r[i].w + 2;
        if (wg_tab(&c, id, g.type_r[i], name, now) && !now) {
            rm::set_type(type);
            select_none();
            if (has_voice()) select_only(kVoice);
            message("%s: %s (Ctrl+Z: back)", name, rm::preset_dirty && !std::strcmp(rm::preset_name, "Init") ? "a new sound" : rm::preset_name);
        }
        if (c.hot == id) wg_set_hint(&c, "%s: the sound's type. Each type keeps the sound you leave in it", name);
    }
    return x;
}

void tile_menu(wg_ctx_t &c) {
    const int m = menu_id(M_TILE);
    if (!wg_menu_is_open(&c, m)) return;
    rack_t &r = RK();
    const int k = slot_of(g.menu_target);
    if (k == RACK_NONE) { wg_menu_close(&c); return; }
    char nm[16], title[48];
    rack_slot_name(&r, k, nm, sizeof nm);
    std::snprintf(title, sizeof title, "%s %s%s", nm, rack_type_name(static_cast<module_type_t>(r.slot[k].type)), g.sel.size() > 1 ? " (+ selection)" : "");
    wg_menu_title(&c, m, title);
    if (wg_menu_item(&c, m, "Insert before...", "", rack_insert_place(&r, k, false))) open_insert(c, g.menu_target, false, true);
    if (wg_menu_item(&c, m, "Insert after...", "", rack_insert_place(&r, k, true))) open_insert(c, g.menu_target, true, true);
    wg_menu_separator(&c, m);
    if (wg_menu_item(&c, m, "Cut", "Ctrl+X", true)) { copy_sel(); delete_sel(); }
    if (wg_menu_item(&c, m, "Copy", "Ctrl+C", true)) copy_sel();
    if (wg_menu_item(&c, m, "Paste", "Ctrl+V", !g_clip.slots.empty())) paste();
    if (wg_menu_item(&c, m, "Duplicate", "Ctrl+D", true)) { copy_sel(); paste(); }
    if (wg_menu_item(&c, m, "Delete (keeps the path)", "Del", true)) delete_sel();
    wg_menu_separator(&c, m);
    value_items(c, m);
    wg_menu_separator(&c, m);
    if (rack_can_para(&r, k) && wg_menu_check(&c, m, "Para (once on the voices' sum)", "", true, r.slot[k].para)) {
        if (rack_set_para(&r, k, !r.slot[k].para)) changed(); else message("Para refused: a module after it runs per voice only (a resonator), or no voice bus is left");
    }
    if (rack_can_para(&r, k) && r.slot[k].para && wg_menu_check(&c, m, "Env trig: Retrig (every key)", "", true, r.slot[k].penv == PARA_ENV_RETRIG)) {
        r.slot[k].penv = r.slot[k].penv == PARA_ENV_RETRIG ? PARA_ENV_LEGATO : PARA_ENV_RETRIG;
        changed();
    }
    if (wg_menu_item(&c, m, "Remove its cables", "", rack_audio_ins(&r, k) + rack_audio_outs(&r, k) + rack_mod_targets(&r, k) > 0))
        if (rack_unlink(&r, k)) changed();
}

// The items of a menu that put lane `lane` of a motion sequencer on one of `to`'s values.
void lane_value_items(wg_ctx_t &c, int m, int slot, int lane, int to, int node = kVoice) {
    ms_lane_t &l = rack_ms(&RK(), slot)->lane[lane];
    const char *of = to >= 0 ? rack_type_name(static_cast<module_type_t>(RK().slot[to].type)) : "the voice:";
    for (int p : lane_values(to, node)) {
        const std::string name = value_name(to, p);
        if (wg_menu_check(&c, m, name.c_str(), "", true, l.tgt_id == id_of_target(to) && l.tgt_param == p)) {
            lane_onto(l, to, p);
            changed();
            message("Lane %d drives %s %s", lane + 1, of, name.c_str());
        }
    }
}

// A lane's target, picked: nothing, a module or a voice that takes modulation; then (M_LANE_VALUE) which of its values, when it has several.
void lane_menu(wg_ctx_t &c) {
    const bool values = wg_menu_is_open(&c, menu_id(M_LANE_VALUE));
    const int m = menu_id(values ? M_LANE_VALUE : M_LANE);
    if (!wg_menu_is_open(&c, m)) return;
    rack_t &r = RK();
    const int k = slot_of(g.menu_target), to = end_of(g.link_to);
    if (k == RACK_NONE || r.slot[k].type != MOD_MSEQ || (values && !rack_target_takes(&r, to))) { wg_menu_close(&c); return; }
    char nm[16], lab[48];
    if (values) {
        end_name(to, nm, sizeof nm);
        std::snprintf(lab, sizeof lab, "LANE %d DRIVES %s", g.lane + 1, nm);
        wg_menu_title(&c, m, lab);
        lane_value_items(c, m, k, g.lane, to);
        return;
    }
    std::snprintf(lab, sizeof lab, "LANE %d DRIVES", g.lane + 1);
    wg_menu_title(&c, m, lab);
    ms_lane_t &l = rack_ms(&r, k)->lane[g.lane];
    if (wg_menu_check(&c, m, "Nothing", "", true, !l.tgt_id)) { lane_onto(l, RACK_NONE, 0); changed(); }
    wg_menu_separator(&c, m);
    bool part[RACK_MAX];
    rack_voice_part(&r, part);                                     // (FM, Strings, Input: the modules that do not play)
    auto pick_value = [&](int id) {                                // the second menu, over this one
        const gui_rect_t was = c.menu_r;
        g.link_to = id;
        wg_menu_open(&c, menu_id(M_LANE_VALUE));
        c.menu_r = gui_rect(was.x + 12, was.y + 12, 0, 0);
    };
    if (rack_target_takes(&r, RACK_VOICE)) {
        end_name(RACK_VOICE, nm, sizeof nm);
        std::snprintf(lab, sizeof lab, "%s, the voice...", nm);
        if (wg_menu_check(&c, m, lab, "", true, l.tgt_id == RACK_ID_VOICE)) { pick_value(kVoice); return; }
    }
    for (int i = 0; i < r.count; i++) {
        const std::vector<int> v = lane_values(i);
        if (v.empty() || part[i]) continue;
        const module_type_t tt = static_cast<module_type_t>(r.slot[i].type);
        rack_slot_name(&r, i, nm, sizeof nm);
        if (v.size() == 1) std::snprintf(lab, sizeof lab, "%s %s", nm, rack_param_long(tt, v[0]));
        else std::snprintf(lab, sizeof lab, "%s %s...", nm, rack_type_name(tt));
        if (!wg_menu_check(&c, m, lab, "", true, l.tgt_id == r.slot[i].id)) continue;
        if (v.size() == 1) { lane_onto(l, i, v[0]); changed(); continue; }
        pick_value(r.slot[i].id);
        return;
    }
}

// A cable's menu: what `from` (a module or the voice) can drive in `to` (a module, OUT, or a voice that takes modulation): its audio into an input (a Mixer: one of
// four), a modulation of one of its values (a drop of its handle on it).
void connect_menu(wg_ctx_t &c) {
    const int m = menu_id(M_CONNECT);
    if (!wg_menu_is_open(&c, m)) return;
    rack_t &r = RK();
    const int a = end_of(g.link_from), b = end_of(g.link_to);
    if (a == RACK_NONE || a == RACK_OUT || b == RACK_NONE || (b == RACK_VOICE && !rack_target_takes(&r, b))) { wg_menu_close(&c); return; }
    char na[16], nb[16], title[48], why[48];
    end_name(a, na, sizeof na);
    end_name(b, nb, sizeof nb);
    std::snprintf(title, sizeof title, "%s into %s", na, nb);
    wg_menu_title(&c, m, title);
    if (b != RACK_VOICE && (a == RACK_VOICE || rack_slot_is_audio(&r, a))) {
        static rack_t probe;                                       // (the voice: as when its routes are its own cables)
        probe = r;
        if (a == RACK_VOICE) rack_voice_own(&probe);
        const int ports = b == RACK_OUT ? 1 : std::max(1, rack_audio_inputs(static_cast<module_type_t>(r.slot[b].type)));
        for (int p = 0; p < ports; p++) {
            const bool ok = rack_audio_can(&probe, a, b, p, why, sizeof why);
            char lab[48];
            if (ports > 1) std::snprintf(lab, sizeof lab, "Audio into input %d", p + 1);
            else std::snprintf(lab, sizeof lab, "Audio");
            if (wg_menu_item(&c, m, ok ? lab : why, "", ok)) {
                if (a == RACK_VOICE) rack_voice_own(&r);
                if (rack_audio_connect(&r, a, b, p)) { changed(); message("%s's audio into %s: its level in the inspector", na, nb); }
            }
            if (!ok) break;                                        // (one reason is enough)
        }
    }
    if (a >= 0 && b != RACK_OUT && r.slot[a].type == MOD_MSEQ) {    // a motion sequencer: its first free lane
        const ms_lane_t *l = rack_ms(&r, a)->lane;
        int free = 0;
        while (free < MS_LANES && l[free].tgt_id) free++;
        if (free == MS_LANES) wg_menu_item(&c, m, "Its 4 lanes are taken", "", false);
        else if (lane_values(b).empty()) wg_menu_item(&c, m, "It has no value a lane can drive", "", false);
        else lane_value_items(c, m, a, free, b, g.link_to);
    }
    else if (a >= 0 && (b == RACK_VOICE || (b >= 0 && rack_can_target(static_cast<module_type_t>(r.slot[a].type))))) {
        const bool ok = rack_mod_can(&r, a, b, why, sizeof why);
        if (!ok) wg_menu_item(&c, m, why, "", false);
        std::vector<int> params = voice_values(g.link_to);
        if (b >= 0) { params.clear(); for (int p = 0; p < rack_param_count(static_cast<module_type_t>(r.slot[b].type)); p++) params.push_back(p); }
        if (ok) for (int p : params) {
            const std::string name = value_name(b, p), lab = "Modulate " + name;
            const bool takes = b == RACK_VOICE || rack_depth_unit(static_cast<module_type_t>(r.slot[b].type), p) != nullptr;
            if (wg_menu_item(&c, m, lab.c_str(), b == RACK_VOICE ? "" : rack_target_param(&r, b, p), takes) && rack_mod_connect(&r, a, b, p)) {
                changed();
                message("%s modulates %s: its depth on %s's values", na, (b == RACK_VOICE ? name : nb + (" " + name)).c_str(), na);
            }
        }
    }
}

// A right click on the rack's ground: paste, select all, a module with no cables yet.
void ground_menu(wg_ctx_t &c) {
    const int m = menu_id(M_GROUND);
    if (!wg_menu_is_open(&c, m)) return;
    wg_menu_title(&c, m, "The rack");
    if (wg_menu_item(&c, m, "Paste", "Ctrl+V", !g_clip.slots.empty())) paste();
    if (wg_menu_item(&c, m, "Select all", "Ctrl+A", RK().count > 0)) select_all();
    wg_menu_separator(&c, m);
    static const module_type_t quick[] = {MOD_OSC, MOD_SAMPLER, MOD_FILTER, MOD_SAT, MOD_GAIN, MOD_MIXER, MOD_LFO, MOD_ENV, MOD_DELAY, MOD_REVERB, MOD_CHORUS, MOD_EQ};
    for (module_type_t t : quick) {
        char lab[40];
        std::snprintf(lab, sizeof lab, "Add %s", rack_type_name(t));
        if (wg_menu_item(&c, m, lab, rack_type_code(t), rack_can_insert(&RK(), RK().count, 0, t))) place_new(t, 0);
    }
}

// The CPU bar: what the sound costs the board's audio core with every voice sounding (rack_cost.h: the graph the rack builds, priced
// node by node from cycles measured on HWV2 by tools/board/module_costs.py). The preset's designer sets the voice count from it, as in
// the PATCH tab's wallet. The bar: the engine, a slice per voice, then what runs once; over 75 % amber, over 90 % red.
void draw_cpu(wg_ctx_t &c, gui_rect_t bar) {
    const wg_theme_t &t = c.theme;
    const wg_input_t &in = *c.in;
    rm::Sound &s = rm::sound();
    static RackCost cost;
    static uint32_t key = 0;
    static bool ok = false;
    const uint32_t h = patch_hash(&s.rack, &s.params, &s.ui) * 2654435761u + static_cast<uint32_t>(synth_config_voices(&s.rack.cfg));
    if (h != key || !key) { key = h ? h : 1; ok = rack_cost(s.rack, s.params, cost); }   // (built again only when the sound changes)
    wg_fill(&c, bar, t.bg);
    if (!ok || !cost.measured) {
        wg_frame(&c, bar, t.line);
        wg_text_small(&c, bar.x + 4, bar.y + 9, !ok ? "CPU: the graph does not fit" : "CPU: not measured", t.text);
        if (inside(bar, in.x, in.y))
            wg_set_hint(&c, !ok ? "The sound's graph is over the engine's limits (64 nodes, 160 cables): the board would not play it"
                                : "No cost table yet: measure the modules on the board (tools/board/module_costs.py, then --write)");
        return;
    }
    const float budget = static_cast<float>(cost.budget ? cost.budget : 1);
    const float used = static_cast<float>(cost.total) / budget;
    const uint16_t col = used > 0.9f ? t.warn : (used > 0.75f ? CANVAS_HEX(0xF5C542) : t.accent);
    auto x_of = [&](uint32_t cyc) { return bar.x + static_cast<int>(std::min(1.f, static_cast<float>(cyc) / budget) * static_cast<float>(bar.w)); };
    uint32_t at = 0;
    auto slice = [&](uint32_t cyc, uint16_t color) {
        const int x0 = x_of(at), x1 = x_of(at + cyc);
        if (x1 > x0) wg_fill(&c, gui_rect(x0, bar.y, x1 - x0, bar.h), color);
        if (x1 > x0 + 1) wg_fill(&c, gui_rect(x1 - 1, bar.y, 1, bar.h), t.bg);
        at += cyc;
    };
    slice(cost.fixed, t.line);
    for (int v = 0; v < cost.voices; v++) slice(cost.voice, wg_mix(t.panel2, col, v % 2 ? 70 : 100));
    if (cost.once) slice(cost.once, wg_mix(t.panel2, CANVAS_HEX(0xC79BFF), 80));
    wg_frame(&c, bar, used > 1.f ? t.warn : t.line);
    char text[96];
    const int pct = static_cast<int>(used * 100.f + 0.5f);
    std::snprintf(text, sizeof text, "CPU %d %%%s at %d voice%s   %uk of %uk", pct, used > 1.f ? " OVER" : "", cost.voices, cost.voices == 1 ? "" : "s",
                  static_cast<unsigned>((cost.total + 500) / 1000), static_cast<unsigned>((cost.budget + 500) / 1000));
    if (wg_text_w(&c, text, true) > bar.w - 8) std::snprintf(text, sizeof text, "CPU %d %%%s", pct, used > 1.f ? " OVER" : "");
    const int tw = wg_text_w(&c, text, true);
    wg_fill(&c, gui_rect(bar.x + bar.w - 6 - tw, bar.y + 1, tw + 4, bar.h - 2), t.bg);
    wg_text_small(&c, bar.x + bar.w - 4 - tw, bar.y + 9, text, used > 1.f ? t.warn : t.text);
    if (!inside(bar, in.x, in.y)) return;
    // the hint: the sum, then the costliest node types (one node's cycles x how many run)
    int order[48];
    for (int k = 0; k < cost.n_rows; k++) order[k] = k;
    auto cyc_of = [&](int k) { const RackCostRow &r = cost.row[k]; return r.each * static_cast<uint32_t>(r.nodes) * static_cast<uint32_t>(r.per_voice ? cost.voices : 1); };
    std::sort(order, order + cost.n_rows, [&](int a, int b) { return cyc_of(a) > cyc_of(b); });
    char top[256];
    int len = 0;
    for (int i = 0; i < cost.n_rows && i < 5 && len < static_cast<int>(sizeof top) - 40; i++) {
        const RackCostRow &r = cost.row[order[i]];
        len += std::snprintf(top + len, sizeof top - len, "%s%s %.1fk%s%s", i ? ", " : "", r.name, static_cast<double>(r.each) / 1000.0,
                             r.per_voice ? " x voices" : "", r.measured ? "" : "?");
    }
    wg_set_hint(&c, "On the board (%s): engine %u + %d x voice %u + once %u = %u of %u cycles a block, every voice sounding; %d voice(s) fit in 90 %%. "
                    "Costliest: %s%s", kCostSource, static_cast<unsigned>(cost.fixed), cost.voices, static_cast<unsigned>(cost.voice),
                static_cast<unsigned>(cost.once), static_cast<unsigned>(cost.total), static_cast<unsigned>(cost.budget), rack_cost_voices_fit(cost, 0.9f),
                top, cost.unmeasured ? " (?: not measured, its type's mean or 0)" : "");
}

void draw_general(wg_ctx_t &c, gui_rect_t R) {
    const wg_theme_t &t = c.theme;
    rack_t &r = RK();
    wg_fill(&c, R, t.panel);
    int x = draw_types(c, gui_rect(R.x + 4, R.y + 2, 0, R.h - 4)) + 6;
    static const cfg_param_id_t ids[] = {CFGP_VOICES, CFGP_GLIDE, CFGP_LEGATO};
    const int shown = R.w >= 580 || synth_config_is_mono(&r.cfg) ? 3 : 1;   // (a narrow window: the CPU bar before Glide and Legato, which do nothing in poly)
    for (int i = 0; i < shown; i++) {
        char v[24], text[40];
        synth_config_format(&r.cfg, ids[i], v, sizeof v);
        std::snprintf(text, sizeof text, "%s %s", synth_config_label(ids[i]), v);
        const int w = std::max(76, wg_text_w(&c, text, false) + 20);
        const int s = wg_stepper(&c, WG_ID(F_RM_GEN, i), gui_rect(x, R.y + 2, w, R.h - 4), text);
        if (s) { for (int k = 0; k < std::abs(s); k++) synth_config_adjust(&r.cfg, ids[i], s > 0 ? 1 : -1); changed(); }
        if (c.hot == WG_ID(F_RM_GEN, i)) wg_set_hint(&c, "%s (wheel, click a side, arrows when focused)%s", synth_config_label(ids[i]), ids[i] != CFGP_VOICES ? ": with Voices 1 (mono)" : "");
        x += w + 4;
    }
    const int cpu_w = std::min(330, R.x + R.w - x - 8);           // the CPU bar at the right end
    if (cpu_w >= 120) draw_cpu(c, gui_rect(R.x + R.w - cpu_w - 4, R.y + 3, cpu_w, R.h - 6));
}

// The layout's key: the graph's shape and the width (the same shape keeps its picture: nav_place is not redone each frame).
uint32_t layout_key(const nav_graph_t &gr, int w) {
    uint32_t h = 2166136261u;
    auto mix = [&](uint32_t v) { h = (h ^ v) * 16777619u; };
    mix(static_cast<uint32_t>(w));
    for (const nav_node_t &n : gr.node) mix(static_cast<uint32_t>(n.kind) | static_cast<uint32_t>(n.col & 0xFF) << 8 | static_cast<uint32_t>(n.depth & 0xFF) << 16);
    for (int e = 0; e < gr.n_edges; e++) mix(static_cast<uint32_t>(gr.edge[e].from & 0xFF) | static_cast<uint32_t>(gr.edge[e].to & 0xFF) << 8 | gr.edge[e].kind << 16 | static_cast<uint32_t>(gr.edge[e].op) << 24);
    mix(has_boxes() ? static_cast<uint32_t>(RK().cfg.type) << 8 | static_cast<uint32_t>(is_fm() ? FM().algorithm : str_voices(&STR())) : 0u);
    return h ? h : 1;
}

// FM's operators, Strings' voices: the voice's tile (nav_place put it on top) becomes the block of its boxes (nav_add_ops). What was beside
// it, the modulators, stands in columns at the block's right; the rest goes down under it.
void place_voice(nav_graph_t &gr, int w) {
    nav_ops_t o;
    auto block = [&](int room) {                                   // (room 0: as wide as it needs)
        if (is_fm()) nav_ops_place(&o, FM().algorithm, room, kTileW, kBoxH, 8, 14); else nav_str_place(&o, room, kTileW, kBoxH, 8, 14);
    };
    block(0);
    std::vector<int> beside;
    for (int i = 0; i < RACK_MAX; i++) if (gr.node[i].kind && gr.node[i].y == 0) beside.push_back(i);
    std::sort(beside.begin(), beside.end(), [&](int a, int b) { return gr.node[a].x < gr.node[b].x; });
    const int high = o.up + kBoxH / 2, per = std::max(1, (high + kGapY) / (kTileH + kGapY));
    const int side = (static_cast<int>(beside.size()) + per - 1) / per * (kTileW + kGapX);
    if (2 * o.half + side > w) block(std::max(STR_VOX * 24, w - side));
    const int cx = std::max<int>(o.half, std::min(gr.node[NAV_VOICE].x + kTileW / 2, w - side - o.half));
    for (nav_node_t &n : gr.node) if (n.kind && n.y > 0) n.y = static_cast<int16_t>(n.y + high - kTileH);
    for (size_t k = 0; k < beside.size(); k++) {
        nav_node_t &n = gr.node[beside[k]];
        n.x = static_cast<int16_t>(cx + o.half + kGapX + static_cast<int>(k) / per * (kTileW + kGapX));
        n.y = static_cast<int16_t>(static_cast<int>(k) % per * (kTileH + kGapY));
    }
    nav_add_ops(&gr, &RK(), &o, is_str() ? str_voices(&STR()) : 0, static_cast<float>(cx), static_cast<float>(o.up), kTileW, kBoxH);
    gr.height += high - kTileH;
    for (int k = 0; k < NAV_OPS; k++) g.box_w[k] = o.wide[k];
}

// A node's selection id: a module's id, kVoice or a box of it, kOut.
int node_id(const rack_t &r, int node) {
    if (node < RACK_MAX) return node < r.count ? r.slot[node].id : 0;
    return node == NAV_VOICE ? kVoice : node == NAV_OUT ? kOut : node >= NAV_OP0 && node < NAV_OP0 + NAV_OPS ? kVoiceBox + node - NAV_OP0 : 0;
}

constexpr uint16_t kGreen = CANVAS_HEX(0x7BD88F), kViolet = CANVAS_HEX(0xC79BFF);

// A voice node's colour: green what is heard, violet what modulates (an FM operator, an envelope), grey what does not play.
uint16_t voice_color(const wg_theme_t &t, int id) {
    const int b = box_of(id);
    if (b < 0) return kGreen;
    if (box_muted(id)) return t.dim;
    if (is_fm()) return dx7_is_carrier(&FM(), b) ? kGreen : kViolet;
    return b == STR_BOX_ENV ? kViolet : b == STR_BOX_LP ? (STR().lp_on ? t.accent : t.dim) : b < str_voices(&STR()) ? kGreen : t.line;
}

// A voice node's line under its name: what it is set to.
std::string voice_line(int id) {
    const int b = box_of(id);
    char a[24], s[48];
    if (is_fm()) {
        if (b < 0) std::snprintf(s, sizeof s, "algo %d", FM().algorithm);
        else if (FM().mute >> b & 1) std::snprintf(s, sizeof s, "muted");
        else { dx7_value_format(&FM(), b, FM().op[b].fixed_hz > 0 ? DXV_FIXED : DXV_COARSE, a, sizeof a); std::snprintf(s, sizeof s, "%d %s%s", FM().op[b].level, FM().op[b].fixed_hz > 0 ? "" : "x", a); }
    } else if (is_str()) {
        const synth_params_t &p = S().params;
        if (b < 0) { param_format(&p, P_STR_WAVE, s, sizeof s); }
        else if (b == STR_BOX_LP) { param_format(&p, P_STR_LPCUT, a, sizeof a); std::snprintf(s, sizeof s, "%s", STR().lp_on ? a : "off"); }
        else if (b == STR_BOX_ENV) param_format(&p, P_AMP_A, s, sizeof s);
        else if (b >= str_voices(&STR())) std::snprintf(s, sizeof s, "+");
        else if (box_muted(id)) std::snprintf(s, sizeof s, "muted");
        else std::snprintf(s, sizeof s, "%+.0f %.0f%%", static_cast<double>(STR().cp_pit[b]), static_cast<double>(STR().cp_lvl[b]));
    } else std::snprintf(s, sizeof s, "the input");
    return s;
}

void draw_rack(wg_ctx_t &c, gui_rect_t R) {
    const wg_theme_t &t = c.theme;
    const wg_input_t &in = *c.in;
    rack_t &r = RK();
    g.rack = R;
    wg_fill(&c, R, t.bg);

    // the layout: the board's map (nav_graph.h), without its "+" places (the list adds), worked out again when the shape changed
    nav_graph_t gr;
    nav_build(&gr, &r);
    gr.node[NAV_PLUSM].kind = gr.node[NAV_PLUS_MOD].kind = NODE_NONE;
    const uint32_t key = layout_key(gr, R.w);
    if (key != g.layout_key) {
        const nav_metrics_t mt{R.w - 2 * kPad, kTileW, kTileH, kGapX, kGapY};
        nav_place(&gr, &mt);
        if (has_boxes()) place_voice(gr, mt.w);
        g.graph = gr;
        g.layout_key = key;
    }
    const nav_graph_t &G = g.graph;
    const int total = G.height + 2 * kPad, max_scroll = std::max(0, total - R.h);
    const bool on_rack = inside(R, in.x, in.y);
    if (in.wheel && on_rack && c.hot == 0) g.scroll -= in.wheel * (kTileH + kGapY) / 2;
    if (g.primary != g.scrolled_for) {                             // a new selection: the view follows it (the arrows, a click, a new module)
        for (int i = 0; i < NAV_NODES; i++) {
            if (!G.node[i].kind || node_id(r, i) != g.primary) continue;
            const int top = kPad + G.node[i].y;
            if (top - kPad < g.scroll) g.scroll = top - kPad;
            if (top + kTileH + kPad > g.scroll + R.h) g.scroll = top + kTileH + kPad - R.h;
        }
        g.scrolled_for = g.primary;
    }
    g.scroll = std::max(0, std::min(max_scroll, g.scroll));
    gui_rect_t node_r[NAV_NODES]{};
    g.tiles.clear();
    for (int i = 0; i < NAV_NODES; i++) {
        if (G.node[i].kind == NODE_NONE || G.node[i].kind == NODE_PLUS) continue;
        const int id = node_id(r, i);
        if (!id) continue;
        const bool box = has_boxes() && is_voice(id);
        const int tw = i >= NAV_OP0 ? g.box_w[i - NAV_OP0] : kTileW;
        node_r[i] = gui_rect(R.x + kPad + G.node[i].x + (kTileW - tw) / 2, R.y + kPad + G.node[i].y - g.scroll, tw, box ? kBoxH : kTileH);
        g.tiles.push_back({id, node_r[i]});
    }
    auto shown = [&](gui_rect_t a) { return a.w > 0 && a.y >= R.y && a.y + a.h <= R.y + R.h; };

    // the ground: a press on it starts a zone (or drops the selection), a right click its menu
    bool on_tile = false;
    for (const Tile &tl : g.tiles) on_tile |= inside(tl.r, in.x, in.y);
    if (on_rack && !on_tile && c.active == 0) {
        if (in.pressed & WG_BTN_LEFT) {
            g.band = true;
            g.band_add = (in.mods & (WG_MOD_CTRL | WG_MOD_SHIFT)) != 0;
            g.bx = in.x;
            g.by = in.y;
            if (!g.band_add) select_none();
        }
        if (in.pressed & WG_BTN_RIGHT) wg_menu_open(&c, menu_id(M_GROUND));
    }

    // the cables (under the tiles): audio from a node's bottom to the top of the one it feeds, modulation dotted from the modulator's side;
    // bright when one end is selected
    auto clip_line = [&](int x0, int y0, int x1, int y1, uint16_t col) {
        if (gui_clip_line(&x0, &y0, &x1, &y1, R.x, R.y, R.x + R.w - 1, R.y + R.h - 1)) wg_line(&c, x0, y0, x1, y1, col);
    };
    for (int e = 0; e < G.n_edges; e++) {
        const nav_edge_t &ed = G.edge[e];
        const gui_rect_t a = node_r[ed.from], b = node_r[ed.to];
        if (!a.w || !b.w || !nav_edge_shown(&G, &ed)) continue;
        const bool lit = is_sel(node_id(r, ed.from)) || is_sel(node_id(r, ed.to));
        if (ed.from == ed.to) {                                    // (an operator's feedback: a loop at its right)
            const uint16_t col = lit ? t.text : t.line;
            const int x0 = a.x + a.w, x1 = x0 + 4, y0 = a.y + 5, y1 = a.y + a.h - 6;
            clip_line(x0, y0, x1, y0, col); clip_line(x1, y0, x1, y1, col); clip_line(x1, y1, x0, y1, col);
        } else if (ed.kind == EDGE_AUDIO) {
            const uint16_t col = lit ? t.text : t.line;
            const int x0 = a.x + a.w / 2, y0 = a.y + a.h, x1 = b.x + b.w / 2, y1 = b.y > a.y ? b.y - 1 : b.y + b.h;
            clip_line(x0, y0, x1, y1, col);
            if (inside(R, x1, y1)) wg_fill(&c, gui_rect(x1 - 1, y1 - 2, 3, 3), col);
        } else {
            const uint16_t col = lit ? CANVAS_HEX(0xC79BFF) : wg_mix(t.bg, CANVAS_HEX(0xC79BFF), 110);
            const bool left = b.x + b.w / 2 < a.x + a.w / 2;
            const int x0 = left ? a.x : a.x + a.w, y0 = a.y + a.h / 2, x1 = left ? b.x + b.w : b.x, y1 = b.y + b.h / 2;
            const int n = std::max(std::abs(x1 - x0), std::abs(y1 - y0)) / 2;
            for (int i = 0; i <= n; i += 2) {
                const int x = x0 + (x1 - x0) * i / std::max(1, n), y = y0 + (y1 - y0) * i / std::max(1, n);
                if (inside(R, x, y)) wg_fill(&c, gui_rect(x, y, 1, 1), col);
            }
            if (inside(R, x1, y1)) wg_fill(&c, gui_rect(x1 - 1, y1 - 1, 3, 3), col);
        }
    }

    // the nodes
    const bool type_drag = wg_dragging(&c, kDndRmType), cable_drag = wg_dragging(&c, kDndRmOut);
    bool dropped = false;
    for (int i = 0; i < NAV_NODES; i++) {
        const gui_rect_t tr = node_r[i];
        if (!tr.w) continue;
        const int nid = node_id(r, i);
        const int id = WG_ID(F_RM_TILE, nid);
        if (!shown(tr)) { if (nid != kOut) wg_focusable(&c, id); continue; }
        const bool is_out = nid == kOut, voice = is_voice(nid);
        const int k = is_out || voice ? RACK_NONE : slot_of(nid);
        const module_type_t type = k != RACK_NONE ? static_cast<module_type_t>(r.slot[k].type) : MOD_TYPE_COUNT;
        const uint16_t col = is_out ? t.dim : voice ? voice_color(t, nid) : tile_color(t, type);
        const bool was = c.active == id;
        const int box = box_of(nid), vox = str_voice_of(nid);
        const bool free_voice = vox >= str_voices(&STR());
        const bool handle = !is_out && (box < 0 || (is_fm() ? dx7_is_carrier(&FM(), box) : box == STR_BOX_LP));      // (a box: where the voice's audio leaves it)
        const gui_rect_t h = gui_rect(tr.x + tr.w - 7, tr.y + tr.h - 9, 6, 6);  // its cable handle (it takes the press first)
        const int hid = WG_ID(F_RM_OUT, nid);
        if (handle) wg_behavior(&c, hid, h, false);
        const bool hhot = handle && c.hot == hid;
        wg_behavior(&c, id, tr, false);
        if (c.active == id && (in.pressed & WG_BTN_LEFT)) wg_set_focus(&c, 0);          // (the arrows walk the nodes again)
        const bool hot = c.hot == id && !hhot, sel = is_sel(nid);
        const bool drop_here = (type_drag || cable_drag) && inside(tr, in.x, in.y);
        wg_fill(&c, tr, sel ? wg_mix(t.panel2, free_voice ? t.dim : col, 70) : (hot || drop_here ? t.line : free_voice ? t.bg : (is_out ? t.panel : t.panel2)));
        wg_frame(&c, tr, drop_here ? t.accent : sel ? col : (k != RACK_NONE && rack_slot_is_shared(&r, k) ? wg_mix(t.line, col, 90) : t.line));
        if (nid == g.primary) wg_frame(&c, gui_inset(tr, -1), col);
        char nm[16], sub[24] = "";
        if (voice && has_boxes()) {
            std::snprintf(nm, sizeof nm, "%s", voice_name(nid).c_str());
            wg_text(&c, tr.x + 4, tr.y + 12, nm, free_voice ? t.dim : col);
            std::string s = voice_line(nid);
            while (s.size() > 1 && wg_text_w(&c, s.c_str(), true) > tr.w - 6) s.pop_back();
            wg_text_small(&c, tr.x + 4, tr.y + 22, s.c_str(), free_voice || col == t.dim ? t.dim : t.text);
        } else if (k != RACK_NONE) {
            const rack_slot_t &s = r.slot[k];
            rack_slot_name(&r, k, nm, sizeof nm);
            const param_desc_t *d0 = rack_mparam_desc(type, 0);        // its main choice when it has one (a wave, a filter type), else its kind
            if (d0 && d0->curve == PARAM_ENUM && rm::module_value_shown(r, k, 0)) rm::module_format(r, k, 0, sub, sizeof sub);
            else std::snprintf(sub, sizeof sub, "%s", rack_type_name(type));
            sub[9] = 0;
            wg_text(&c, tr.x + 4, tr.y + 12, nm, col);
            wg_text_small(&c, tr.x + 4, tr.y + 22, sub, t.text);
            if (s.tgt_id && rack_can_target(type)) {
                const int tk = target_of(s.tgt_id);
                char tn[16];
                if (tk != RACK_NONE) { rack_target_name(&r, tk, s.tgt_param, tn, sizeof tn); std::snprintf(sub, sizeof sub, ">%s %s", tn, rack_target_param(&r, tk, s.tgt_param)); }
                else std::snprintf(sub, sizeof sub, "> --");
                wg_text_small(&c, tr.x + 4, tr.y + 32, sub, t.dim);
            } else if (rack_slot_is_audio(&r, k) && rack_slot_is_shared(&r, k)) {
                wg_text_small(&c, tr.x + 4, tr.y + 32, s.para ? "Para" : "once", t.dim);
            }
        } else {
            end_name(is_out ? RACK_OUT : RACK_VOICE, nm, sizeof nm);
            wg_text(&c, tr.x + 4, tr.y + 12, nm, col);
            wg_text_small(&c, tr.x + 4, tr.y + 22, is_out ? "master" : "the input", t.text);
        }
        if (handle) {
            wg_fill(&c, h, hhot ? t.text : col);
            if (hhot) wg_set_hint(&c, "%s: drag onto another module or OUT to cable it (audio in, or a modulation: a menu says what)", nm);
            wg_drag_source(&c, hid, kDndRmOut, nid, nm);
        }
        // the pointer on the node
        if (!is_out) {
            if (was && (in.released & WG_BTN_LEFT) && inside(tr, in.x, in.y) && c.dnd_kind == WG_DND_NONE) {
                if (voice) select_only(nid);
                else if (in.mods & WG_MOD_CTRL) toggle_sel(nid);
                else if (in.mods & WG_MOD_SHIFT) {                      // a range, in slot order, from the anchor
                    const int a = slot_of(g.anchor);
                    if (a == RACK_NONE) select_only(nid);
                    else {
                        g.sel.clear();
                        for (int s = std::min(a, k); s <= std::max(a, k); s++) g.sel.push_back(r.slot[s].id);
                        g.primary = nid;
                    }
                } else select_only(nid);
            }
            if (c.active == id && (in.pressed & WG_BTN_LEFT) && !is_sel(nid) && !(in.mods & (WG_MOD_CTRL | WG_MOD_SHIFT))) select_only(nid);
            if (c.active == id && in.double_click && free_voice) voice_add(vox);
        }
        if (inside(tr, in.x, in.y) && (in.pressed & WG_BTN_RIGHT)) {
            if (k != RACK_NONE) {
                if (!is_sel(nid)) select_only(nid);
                g.menu_target = nid;
                wg_menu_open(&c, menu_id(M_TILE));
            } else if (voice && has_boxes()) {
                select_only(nid);
                g.menu_target = nid;
                wg_menu_open(&c, menu_id(M_VOICE));
            } else open_insert(c, nid, voice, false);                         // OUT: Insert before it; the input: after it
        }
        if (hot) {
            char d[64];
            if (k != RACK_NONE) {
                rack_describe(&r, k, d, sizeof d);
                wg_set_hint(&c, "%s  click: select (Ctrl adds, Shift a range), right click: menu; a module dropped on it goes after it", d);
            } else if (free_voice) wg_set_hint(&c, "Voice %d: not played. Double click: a key plays %d voices", vox + 1, vox + 1);
            else if (is_out) wg_set_hint(&c, "OUT, the master: a module dropped here goes at the end of the signal; right click: Insert before it");
            else if (has_boxes()) wg_set_hint(&c, "%s: click for its values, right click: menu; a module dropped on it goes after the voice, a modulator modulates it", voice_name(nid).c_str());
            else wg_set_hint(&c, "The input: click for its cables; a module dropped on it goes after it; right click: Insert after it");
        }
        int v;
        if ((!voice || rack_target_takes(&r, RACK_VOICE)) && wg_drop_target(&c, tr, kDndRmOut, &v) && v != nid) {
            g.link_from = v;
            g.link_to = nid;
            wg_menu_open(&c, menu_id(M_CONNECT));
        }
        if (wg_drop_target(&c, tr, kDndRmType, &v)) { place_new(static_cast<module_type_t>(v), nid); wg_set_focus(&c, 0); dropped = true; }
    }

    // a module dragged from the list: where it would go
    if (type_drag && on_rack) {
        const char *where = "no cables yet";
        for (const Tile &tl : g.tiles) if (inside(tl.r, in.x, in.y)) where = tl.id == kOut ? "at the end of the signal" : "by this one";
        wg_text_small(&c, R.x + 4, R.y + R.h - 4, where, t.accent);
    }
    int v;
    if (!dropped && wg_drop_target(&c, R, kDndRmType, &v)) { place_new(static_cast<module_type_t>(v), 0); wg_set_focus(&c, 0); }

    // the zone being drawn
    if (g.band) {
        const int x0 = std::min(g.bx, in.x), y0 = std::min(g.by, in.y), x1 = std::max(g.bx, in.x), y1 = std::max(g.by, in.y);
        const gui_rect_t z = gui_rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
        wg_frame(&c, z, t.accent);
        if (!(in.buttons & WG_BTN_LEFT)) {
            g.band = false;
            if (z.w > 3 || z.h > 3)
                for (const Tile &tl : g.tiles) {
                    if (tl.id >= kVoice) continue;
                    const bool hit = tl.r.x < z.x + z.w && z.x < tl.r.x + tl.r.w && tl.r.y < z.y + z.h && z.y < tl.r.y + tl.r.h;
                    if (hit && !is_sel(tl.id)) { if (!g.sel.empty() && g.sel[0] >= kVoice) g.sel.clear(); g.sel.push_back(tl.id); g.primary = tl.id; }
                }
        }
    }
    if (max_scroll > 0) {
        const int bh = std::max(20, R.h * R.h / (total + 1)), by = R.y + (R.h - bh) * g.scroll / max_scroll;
        wg_fill(&c, gui_rect(R.x + R.w - 3, by, 2, bh), t.line);
    }
}


/* ---------------- the inspector ---------------- */

// A row of knobs from (x, y) in R: returns the y under them.
int knob_rows(wg_ctx_t &c, gui_rect_t R, int y, std::vector<KnobSpec> &ks, int family_base) {
    const int cols = std::max(1, (R.w - 8) / kCellW);
    for (size_t i = 0; i < ks.size(); i++) {
        const gui_rect_t cell = gui_rect(R.x + 4 + static_cast<int>(i) % cols * kCellW, y + static_cast<int>(i) / cols * kCellH, kCellW, kCellH);
        const int id = WG_ID(F_RM_KNOB, family_base + static_cast<int>(i));
        g.knob_r.push_back(cell);
        if (cell.y + cell.h > R.y + R.h) { wg_focusable(&c, id); continue; }
        draw_knob(c, id, cell, ks[i]);
    }
    return y + (static_cast<int>(ks.size()) + cols - 1) / cols * kCellH;
}

void knob_menu(wg_ctx_t &c) {
    const int m = menu_id(M_KNOB);
    if (!wg_menu_is_open(&c, m)) return;
    rack_t &r = RK();
    if (rm::target_norm(S(), g.menu_knob) < 0) { wg_menu_close(&c); return; }
    const KnobSpec k = value_knob(g.menu_knob);
    char title[48];
    std::snprintf(title, sizeof title, "%s  %s", k.label, k.value);
    wg_menu_title(&c, m, title);
    if (wg_menu_item(&c, m, "Default", "Ctrl+click", true) && set_knob(k, k.def)) changed();
    if (wg_menu_item(&c, m, "Copy value", "Ctrl+C", true)) copy_value(k.label, k.value, k.v);
    float pv;
    if (wg_menu_item(&c, m, "Paste value", "Ctrl+V", true) && paste_value(pv) && set_knob(k, pv)) changed();
    wg_menu_separator(&c, m);
    char lab[48];
    const mac_t &mc = S().ui.macro[g.macro_sel];
    const bool has = mac_find(&mc, &k.t) >= 0;
    std::snprintf(lab, sizeof lab, has ? "Remove from M%d" : "Drive with M%d (the selected macro)", g.macro_sel + 1);
    if (wg_menu_item(&c, m, lab, "", true)) assign_macro(g.macro_sel, k.t, has);
    for (int q = 0; q < SYNTH_UI_SOUND_MACROS; q++) {
        if (q == g.macro_sel || mac_find(&S().ui.macro[q], &k.t) < 0) continue;
        std::snprintf(lab, sizeof lab, "Remove from M%d", q + 1);
        if (wg_menu_item(&c, m, lab, "", true)) assign_macro(q, k.t, true);
    }
    const auto [to, p] = modulated_by(k.t);
    if (to == RACK_NONE) return;
    const std::string what = value_name(to, p);
    wg_menu_separator(&c, m);
    std::snprintf(lab, sizeof lab, "MODULATE %s WITH", what.c_str());
    wg_menu_title(&c, m, lab);
    const int target_id = id_of_target(to);
    for (int i = 0; i < r.count; i++) {
        if (i == to || !rack_can_target(static_cast<module_type_t>(r.slot[i].type)) || !rack_is_modulator(static_cast<module_type_t>(r.slot[i].type))) continue;
        char nm[16];
        rack_slot_name(&r, i, nm, sizeof nm);
        std::snprintf(lab, sizeof lab, "%s %s", nm, rack_type_name(static_cast<module_type_t>(r.slot[i].type)));
        if (wg_menu_item(&c, m, lab, "", rack_mod_can(&r, i, to, nullptr, 0)) && rack_mod_connect(&r, i, to, p)) changed();
    }
    for (module_type_t nt : {MOD_LFO, MOD_ENV}) {
        std::snprintf(lab, sizeof lab, "A new %s", rack_type_name(nt));
        if (wg_menu_item(&c, m, lab, "", rack_can_insert(&r, r.count, 0, nt))) {
            const int mk = rack_add(&r, nt), tk = target_of(target_id);
            if (mk != RACK_NONE) {
                rack_mod_connect(&r, mk, tk, p);
                select_only(r.slot[mk].id);
                changed();
                message("A new %s modulates %s: its values below", rack_type_name(nt), what.c_str());
            }
        }
    }
}

// A line of text, with the y advanced.
void line(wg_ctx_t &c, gui_rect_t R, int &y, const char *s, uint16_t col) {
    if (y + 10 <= R.y + R.h) wg_text_small(&c, R.x + 6, y + 8, s, col);
    y += 10;
}

// An audio cable's row: its label, its level (a slider), x removes it. Returns true when it went (the list changed: stop drawing it).
bool audio_row(wg_ctx_t &c, gui_rect_t R, int &y, int &row_i, int k, const char *lab) {
    const wg_theme_t &t = c.theme;
    rack_t &r = RK();
    if (y + 13 > R.y + R.h) { y += 14; return false; }
    wg_text_small(&c, R.x + 6, y + 9, lab, t.text);
    char val[24];
    rack_cable_format(&r, k, val, sizeof val);
    float v = r.cable[k].amt;
    if (wg_slider(&c, WG_ID(F_RM_INSP, 10 + row_i), gui_rect(R.x + 110, y, R.w - 140, 12), &v, 1.f, val, 0)) { r.cable[k].amt = std::round(v * 100.f) / 100.f; changed(); }
    const bool gone = wg_button(&c, WG_ID(F_RM_INSP, 50 + row_i), gui_rect(R.x + R.w - 26, y, 18, 12), "x", false);
    if (gone) { rack_cable_remove(&r, k); changed(); }
    row_i++;
    y += 14;
    return gone;
}

// A modulation's depth onto value `param` of the target `to` (its id): a slider over that unit's range, in its steps. True when it moved.
bool depth_slider(wg_ctx_t &c, int id, gui_rect_t r, float &amt, int to, int param, const char *val) {
    const depth_unit_t *u = rack_target_unit(&RK(), to, param);
    float v = (amt - u->min) / (u->max - u->min);
    if (!wg_slider(&c, id, r, &v, (u->def - u->min) / (u->max - u->min), val, 0)) return false;
    amt = u->min + std::round(v * (u->max - u->min) / u->step) * u->step;
    changed();
    return true;
}

void draw_cables_of(wg_ctx_t &c, gui_rect_t R, int &y, int slot) {
    const wg_theme_t &t = c.theme;
    rack_t &r = RK();
    const int id = r.slot[slot].id;
    const module_type_t type = static_cast<module_type_t>(r.slot[slot].type);
    int row_i = 0;
    if (rack_can_target(type)) {                                // its first target: two steppers
        const int tk = target_of(r.slot[slot].tgt_id), tp = r.slot[slot].tgt_param;
        char tn[24] = "none", pn[24] = "--";
        if (tk != RACK_NONE) {
            rack_target_name(&r, tk, tp, tn, sizeof tn);
            std::snprintf(pn, sizeof pn, "%s", tk >= 0 ? rack_param_long(static_cast<module_type_t>(r.slot[tk].type), tp) : rack_target_param(&r, tk, tp));
        }
        if (y + 14 <= R.y + R.h) {
            wg_text_small(&c, R.x + 6, y + 9, "Target", t.dim);
            char a[32];
            std::snprintf(a, sizeof a, "> %s", tn);
            const int s1 = wg_stepper(&c, WG_ID(F_RM_INSP, 0), gui_rect(R.x + 40, y, 90, 13), a);
            if (s1) { rack_cycle_target(&r, slot, s1 > 0 ? 1 : -1); changed(); }
            if (tk != RACK_NONE) {
                const int s2 = wg_stepper(&c, WG_ID(F_RM_INSP, 1), gui_rect(R.x + 134, y, 100, 13), pn);
                if (s2) { rack_cycle_param(&r, slot, s2 > 0 ? 1 : -1); changed(); }
            }
            if (c.hot == WG_ID(F_RM_INSP, 0)) wg_set_hint(&c, "What it modulates first (or drag its handle onto a module: a menu)");
        }
        y += 16;
    }
    for (int k = 0; k < r.n_cables; k++) {                      // its audio cables in (a Mixer: which input)
        const rack_cable_t &cb = r.cable[k];
        if (cb.kind != CABLE_AUDIO || cb.to != id) continue;
        char fn[16], lab[40];
        end_name(rack_find_end(&r, cb.from), fn, sizeof fn);
        if (rack_audio_inputs(type) > 1) std::snprintf(lab, sizeof lab, "audio < %s  in%d", fn, cb.param + 1);
        else std::snprintf(lab, sizeof lab, "audio < %s", fn);
        if (audio_row(c, R, y, row_i, k, lab)) return;
    }
    for (int k = 0; k < r.n_cables; k++) {                      // its cables out: a level or a depth each, x removes
        const rack_cable_t &cb = r.cable[k];
        if (cb.from != id) continue;
        const int te = rack_find_end(&r, cb.to);
        if (te == RACK_NONE) continue;
        char tn[16], lab[40], val[24];
        end_name(te, tn, sizeof tn);
        if (cb.kind == CABLE_AUDIO) {
            if (te >= 0 && rack_audio_inputs(static_cast<module_type_t>(r.slot[te].type)) > 1) std::snprintf(lab, sizeof lab, "audio > %s  in%d", tn, cb.param + 1);
            else std::snprintf(lab, sizeof lab, "audio > %s", tn);
            if (audio_row(c, R, y, row_i, k, lab)) return;
            continue;
        }
        if (!rack_target_takes(&r, te)) continue;
        if (y + 13 > R.y + R.h) { y += 14; continue; }
        rack_target_name(&r, te, cb.param, tn, sizeof tn);
        std::snprintf(lab, sizeof lab, "mod > %s %s", tn, rack_target_param(&r, te, cb.param));
        wg_text_small(&c, R.x + 6, y + 9, lab, CANVAS_HEX(0xC79BFF));
        rack_cable_format(&r, k, val, sizeof val);
        depth_slider(c, WG_ID(F_RM_INSP, 10 + row_i), gui_rect(R.x + 110, y, R.w - 140, 12), r.cable[k].amt, cb.to, cb.param, val);
        if (wg_button(&c, WG_ID(F_RM_INSP, 50 + row_i), gui_rect(R.x + R.w - 26, y, 18, 12), "x", false)) { rack_cable_remove(&r, k); changed(); return; }
        row_i++;
        y += 14;
    }
    if (rack_slot_is_audio(&r, slot) && rack_audio_outs(&r, slot) == 0 && rack_mod_targets(&r, slot) == 0)
        line(c, R, y, "its audio goes nowhere yet: drag the square on its edge onto a module or OUT", t.warn);
}

// FM's or Strings' voice, the node selected: its name, its buttons, its values; for the whole voice and where it leaves, the routes.
void draw_routes(wg_ctx_t &c, gui_rect_t R, int &y);
void draw_voice(wg_ctx_t &c, gui_rect_t R, int &y) {
    const wg_theme_t &t = c.theme;
    rack_t &r = RK();
    const int id = g.primary, b = box_of(id), vox = str_voice_of(id), played = str_voices(&STR());
    const bool lp = is_str() && b == STR_BOX_LP;
    std::string head = voice_name(id) + "  " + (is_fm() ? (b < 0 ? "FM, the voice" : dx7_is_carrier(&FM(), b) ? "operator, heard" : "operator, modulates") :
                       b < 0 ? "Strings, the oscillators" : lp ? "the voices' lowpass" : b == STR_BOX_ENV ? "the voices' envelope" : "a voice of every key");
    wg_text(&c, R.x + 6, y + 9, head.c_str(), vox >= played ? t.dim : voice_color(t, id));
    int x = R.x + 12 + wg_text_w(&c, head.c_str(), false);
    auto button = [&](VoicePart part, int w, const char *label, bool on) {
        g.voice_r[part] = gui_rect(x, y, w, 12);
        x += w + 4;
        return wg_button(&c, WG_ID(F_RM_INSP, 120 + part), g.voice_r[part], label, on);
    };
    auto stepper = [&](VoicePart part, int w, const char *label) {
        g.voice_r[part] = gui_rect(x, y, w, 12);
        x += w + 4;
        return wg_stepper(&c, WG_ID(F_RM_INSP, 120 + part), g.voice_r[part], label);
    };
    auto hint = [&](VoicePart part, const char *s) { if (c.hot == WG_ID(F_RM_INSP, 120 + part)) wg_set_hint(&c, "%s", s); };
    if (is_fm() && b < 0) {
        char lab[40], nr[16];
        synth_config_format(&r.cfg, CFGP_PATCH, nr, sizeof nr);
        std::snprintf(lab, sizeof lab, "%s  %.*s", nr, DX7_NAME_LEN, FM().name);
        if (const int s = stepper(kVoicePatch, 150, lab)) {
            bool moved = false;
            for (int k = 0; k < std::abs(s); k++) moved |= synth_config_adjust(&r.cfg, CFGP_PATCH, s > 0 ? 1 : -1) != CFG_UNCHANGED;
            if (moved) changed();
        }
        hint(kVoicePatch, "The 128 DX7 patches, then a blank one (wheel, click a side): another one takes the place of the six operators' values");
    }
    if (is_str() && b < 0) {
        char lab[40];
        const int now = str_stack_now(&STR());
        std::snprintf(lab, sizeof lab, "Stack %s", str_stack_name(now));
        if (const int s = stepper(kVoiceStack, 110, lab)) { str_stack_set(&STR(), now < 0 ? (s > 0 ? 0 : STR_STACKS - 1) : ((now + s) % STR_STACKS + STR_STACKS) % STR_STACKS); changed(); }
        hint(kVoiceStack, "The voices of a key set in one go: how many, their pitch, detune, lowpass, level and pan");
        std::snprintf(lab, sizeof lab, "a key plays %d: %d keys at once", played, std::max(1, synth_config_voices(&r.cfg) / played));
        wg_text_small(&c, x + 2, y + 9, lab, t.dim);
    }
    if (lp && button(kVoiceMute, 30, STR().lp_on ? "On" : "Off", STR().lp_on)) { STR().lp_on ^= 1; changed(); }
    if (box_copies(id) && vox < played && button(kVoiceMute, 36, "Mute", box_muted(id))) box_mute(id);
    if (vox > 0 && vox < played && button(kVoiceAdd, 48, "Remove", false)) { voice_remove(vox); return; }
    if (vox >= played && button(kVoiceAdd, 48, "Add it", false)) { voice_add(vox); return; }
    y += 16;
    if (vox >= played) { line(c, R, y, "A key does not play it. Add it here, or with a double click on its box.", t.dim); return; }
    std::vector<KnobSpec> ks = voice_knobs(id), eg;
    if (is_fm() && b >= 0) { eg.assign(ks.begin() + (DXV_FIXED + 3), ks.end()); ks.resize(DXV_FIXED + 3); }      // (an operator's envelope: a row of its own)
    y = knob_rows(c, R, y, ks, 0);
    y = knob_rows(c, R, y, eg, static_cast<int>(ks.size())) + 2;
    if (b < 0 || lp) draw_routes(c, R, y);
}

// The voice (FM, Strings, Input): its routes, a level each; until one is edited they are where the per-voice part met what runs once
// (or OUT), then its own cables (rack_voice_own). The last one stays: the voice always goes somewhere.
void draw_routes(wg_ctx_t &c, gui_rect_t R, int &y) {
    const wg_theme_t &t = c.theme;
    rack_t &r = RK();
    int to[RACK_VOICE_BUSES], port[RACK_VOICE_BUSES];
    float lvl[RACK_VOICE_BUSES];
    const int n = rack_voice_into(&r, to, port, lvl);
    const bool own = rack_audio_outs(&r, RACK_VOICE) > 0;
    for (int i = 0; i < n; i++) {
        if (y + 13 > R.y + R.h) break;
        char tn[16], lab[40], val[16];
        end_name(to[i], tn, sizeof tn);
        if (to[i] >= 0 && rack_audio_inputs(static_cast<module_type_t>(r.slot[to[i]].type)) > 1) std::snprintf(lab, sizeof lab, "audio > %s  in%d", tn, port[i] + 1);
        else std::snprintf(lab, sizeof lab, "audio > %s", tn);
        wg_text_small(&c, R.x + 6, y + 9, lab, t.text);
        std::snprintf(val, sizeof val, "%.2f", static_cast<double>(lvl[i]));
        float v = lvl[i];
        const bool moved = wg_slider(&c, WG_ID(F_RM_INSP, 10 + i), gui_rect(R.x + 110, y, R.w - 140, 12), &v, 1.f, val, 0);
        const bool gone = wg_button(&c, WG_ID(F_RM_INSP, 50 + i), gui_rect(R.x + R.w - 26, y, 18, 12), "x", false);
        if (gone && n <= 1) message("The voice needs a cable: it always goes somewhere");
        if (moved || (gone && n > 1)) {
            if (!own) rack_voice_own(&r);
            const int k = rack_audio_cable(&r, RACK_VOICE, to[i], port[i]);
            if (k >= 0) {
                if (gone) rack_cable_remove(&r, k); else r.cable[k].amt = std::round(v * 100.f) / 100.f;
                changed();
            }
            return;
        }
        y += 14;
    }
    if (!own) line(c, R, y, "(where the per-voice part went, or OUT: an edit makes them its own cables)", t.dim);
}

/* ---------------- a motion sequencer's lanes ---------------- */

constexpr int kLaneW = 176;                                        // the widgets left of a lane's steps

// The step the song (a plugin's: the DAW's) is on, -1: it is stopped.
int song_step() {
    int bar, beat, frac;
    return engine_synth_transport(&bar, &beat, &frac) ? (beat - 1) * 4 + frac / 64 : -1;
}

// A lane's 16 steps. A click turns one on or off; a drag draws their values (and turns them on), 5 % at a time as on the board (Shift:
// 1 %); the wheel too. The keys: left / right the step, up / down its value, Enter on or off. The line is what the lane gives the engine.
void lane_steps(wg_ctx_t &c, int id, gui_rect_t r, ms_lane_t &l, int lane, int now) {
    const wg_theme_t &t = c.theme;
    const wg_input_t &in = *c.in;
    const int cw = r.w / MS_STEPS, fine = in.mods & WG_MOD_SHIFT ? 1 : 5;
    const int at = std::clamp((in.x - r.x) / cw, 0, MS_STEPS - 1);
    auto put = [&](int step, int v) {
        v = std::clamp(v, 0, 100);
        const uint16_t on = static_cast<uint16_t>(l.active | 1u << step);
        if (l.val[step] == v && l.active == on) return;
        l.val[step] = static_cast<uint8_t>(v);
        l.active = on;
        changed();
    };
    const bool was = c.active == id, active = wg_behavior(&c, id, r, true);
    if (active && !was) g.lane_step = at;
    if (active && !c.press_part && std::abs(in.x - c.press_x) + std::abs(in.y - c.press_y) >= 3) c.press_part = 1;      // (from here on it draws)
    if (active && c.press_part && (in.buttons & WG_BTN_LEFT)) {
        const float y = std::clamp(static_cast<float>(r.y + r.h - 2 - in.y) / static_cast<float>(r.h - 3), 0.f, 1.f);
        const int v = static_cast<int>(std::lround(y * 100.f / static_cast<float>(fine))) * fine;
        const int from = g.lane_step, v0 = l.val[from], n = std::abs(at - from);
        for (int i = 1; i < n; i++) put(from + (at > from ? i : -i), v0 + (v - v0) * i / n);                              // (the steps a quick move jumped)
        put(at, v);
        g.lane_step = at;
    }
    if (was && !c.press_part && (in.released & WG_BTN_LEFT)) { rack_ms_toggle_step(&l, g.lane_step); changed(); }
    const bool over = c.hot == id;
    if (over && in.wheel && c.active == 0) { g.lane_step = at; put(at, l.val[at] + in.wheel * fine); }
    if (wg_has_focus(&c, id)) {
        const int dx = wg_key_pressed(&in, WG_KEY_RIGHT) - wg_key_pressed(&in, WG_KEY_LEFT), dy = wg_key_pressed(&in, WG_KEY_UP) - wg_key_pressed(&in, WG_KEY_DOWN);
        if (dx) g.lane_step = (g.lane_step + dx + MS_STEPS) % MS_STEPS;
        if (dy) put(g.lane_step, l.val[g.lane_step] + dy * fine);
        if (wg_key_pressed(&in, WG_KEY_ENTER)) { rack_ms_toggle_step(&l, g.lane_step); changed(); }
    }

    const uint16_t col = CANVAS_HEX(0xC79BFF);
    auto y_of = [&](int v) { return r.y + r.h - 2 - v * (r.h - 3) / 100; };
    const int zero = y_of(l.bipolar ? 50 : 0);
    wg_fill(&c, gui_rect(r.x, r.y, cw * MS_STEPS, r.h), t.bg);
    for (int i = 0; i < MS_STEPS; i++) {
        const gui_rect_t s = gui_rect(r.x + i * cw, r.y, cw - 1, r.h);
        const bool on = l.active >> i & 1;
        const int y = y_of(l.val[i]);
        wg_fill(&c, s, i == now ? t.line : i % 4 ? t.panel2 : wg_mix(t.panel2, t.line, 128));
        if (on) wg_fill(&c, gui_rect(s.x + 1, std::min(y, zero), s.w - 2, std::abs(y - zero) + 1), wg_mix(t.panel2, col, l.tgt_id ? 150 : 70));
        else wg_fill(&c, gui_rect(s.x + 1, y, s.w - 2, 1), t.dim);
        if (wg_has_focus(&c, id) && i == g.lane_step) wg_frame(&c, s, t.accent);
    }
    if (l.bipolar) wg_fill(&c, gui_rect(r.x, zero, cw * MS_STEPS, 1), t.dim);
    sc::MotionBlob b{};
    std::copy(std::begin(l.val), std::end(l.val), b.val[0]);
    b.active[0] = l.active;
    b.linear[0] = l.linear;
    for (int x = 0, last = -1; x < cw * MS_STEPS; x++) {
        const int64_t v = sc::motion_lane_value_q16(b, 0, MS_STEPS, static_cast<uint32_t>((static_cast<int64_t>(x) << 16) / cw));
        if (v < 0) break;                                          // (no step is on: the lane gives nothing)
        const int y = y_of(static_cast<int>(v >> 16));
        wg_line(&c, r.x + x, last < 0 ? y : last, r.x + x, y, l.tgt_id ? col : t.dim);
        last = y;
    }
    if (wg_has_focus(&c, id)) wg_focus_ring(&c, gui_inset(gui_rect(r.x, r.y, cw * MS_STEPS, r.h), -1));
    if (over) wg_set_hint(&c, "Lane %d step %d: %d%% %s   click: on / off, drag: draw (Shift: fine), wheel", lane + 1, at + 1, l.val[at], l.active >> at & 1 ? "on" : "off");
}

void draw_lanes(wg_ctx_t &c, gui_rect_t R, int &y, int slot) {
    const wg_theme_t &t = c.theme;
    rack_t &r = RK();
    const int h = std::clamp(g_h / 14, 34, 64), now = song_step();
    for (int i = 0; i < MS_LANES; i++, y += h + 3) {
        if (y + h > R.y + R.h) { for (int p = 0; p < kLaneParts; p++) wg_focusable(&c, WG_ID(F_RM_LANE, i * kLaneParts + p)); continue; }
        ms_lane_t &l = rack_ms(&r, slot)->lane[i];
        auto id = [&](int part) { return WG_ID(F_RM_LANE, i * kLaneParts + part); };
        gui_rect_t *a = g.lane_r[i];
        char text[32];
        const int x = R.x + 18, y2 = y + 17;
        std::snprintf(text, sizeof text, "%d", i + 1);
        wg_text(&c, R.x + 6, y + 11, text, l.tgt_id ? CANVAS_HEX(0xC79BFF) : t.dim);
        a[kLaneTarget] = gui_rect(x, y, kLaneW - 24, 14);
        a[kLaneDepth] = gui_rect(x, y2, 62, 14);
        a[kLaneSmooth] = gui_rect(x + 65, y2, 46, 14);
        a[kLaneBipolar] = gui_rect(x + 114, y2, 38, 14);
        a[kLaneSteps] = gui_rect(R.x + kLaneW, y, R.w - kLaneW - 6, h);
        const int to = target_of(l.tgt_id);
        rack_ms_target_name(&r, &l, text, sizeof text);
        if (wg_button(&c, id(kLaneTarget), a[kLaneTarget], to == RACK_NONE ? "drives nothing" : text, false)) {
            g.menu_target = r.slot[slot].id;
            g.lane = i;
            wg_menu_open(&c, menu_id(M_LANE));
        }
        if (c.hot == id(kLaneTarget)) wg_set_hint(&c, "What lane %d drives (or drag the square on the module's edge onto another module)", i + 1);
        if (to != RACK_NONE) {
            rack_ms_depth_format(&r, &l, text, sizeof text);
            depth_slider(c, id(kLaneDepth), a[kLaneDepth], l.depth, l.tgt_id, l.tgt_param, text);
            if (c.hot == id(kLaneDepth)) wg_set_hint(&c, "Lane %d's depth: how far a step at 100%% moves the value", i + 1);
        }
        if (wg_button(&c, id(kLaneSmooth), a[kLaneSmooth], l.linear ? "Smooth" : "Steps", false)) { l.linear ^= 1; changed(); }
        if (c.hot == id(kLaneSmooth)) wg_set_hint(&c, "Steps: each value is held until the next step that is on; Smooth: it glides there");
        if (wg_button(&c, id(kLaneBipolar), a[kLaneBipolar], l.bipolar ? "+ / -" : "+", false)) { l.bipolar ^= 1; changed(); }
        if (c.hot == id(kLaneBipolar)) wg_set_hint(&c, "+ / -: 50%% changes nothing, a step moves the value up or down; +: 0%% changes nothing");
        lane_steps(c, id(kLaneSteps), a[kLaneSteps], l, i, now);
    }
}

void draw_inspector(wg_ctx_t &c, gui_rect_t R) {
    const wg_theme_t &t = c.theme;
    rack_t &r = RK();
    g.insp = R;
    wg_fill(&c, R, t.panel);
    int y = R.y + 4;
    std::vector<KnobSpec> ks;
    if (is_voice(g.primary)) {
        if (has_boxes()) draw_voice(c, R, y);
        else {
            wg_text(&c, R.x + 6, y + 9, "Input  the input", kGreen);
            y += 14;
            line(c, R, y, "Its own values are edited on the board (its page). Its cables: drag the square on its edge onto a module or OUT.", t.dim);
            y += 2;
            draw_routes(c, R, y);
        }
        g.insp_need = y - R.y + 6;
        return;
    }
    const int k = slot_of(g.primary);
    if (k == RACK_NONE) {
        const std::string help[] = {              // (paragraphs, wrapped to the panel's width: a wide window takes few lines)
            "Nothing selected. Drag a module from the list onto a module (after it), OUT (the end of the signal) or the ground (no "
            "cables yet), then click it: its values and cables show here.",
            "MOUSE  click: select (Ctrl adds, Shift a range); the square on a module's edge: drag a cable onto another module or OUT; "
            "right click: a menu (modules, the ground, knobs, macros); wheel: turn a knob, scroll.",
            std::string("KEYS  arrows: walk the nodes; Delete (the path is kept); Ctrl+C / X / V / D / A; Ctrl+Z / Y: undo / redo; Ctrl+R: random "
                        "values (Ctrl+Shift+R: a variation); ") + (st.plugin ? "Ctrl+Shift+S: save as" : "Ctrl+S / Ctrl+Shift+S: save / save as") +
                "; Ctrl+N: new; Ctrl+B: send to the board; Esc: nothing selected.",
            "MACROS  drag the handle under a macro onto a value's knob, then the ring.",
        };
        for (const std::string &text : help) {
            const char *h = text.c_str();
            std::string cur, word;
            auto flush = [&] { if (!cur.empty()) line(c, R, y, cur.c_str(), t.dim); cur.clear(); };
            for (const char *p = h;; p++) {
                if (*p && *p != ' ') { word += *p; continue; }
                const std::string next = cur.empty() ? word : cur + " " + word;
                if (!cur.empty() && wg_text_w(&c, next.c_str(), true) > R.w - 12) { flush(); cur = word; } else cur = next;
                word.clear();
                if (!*p) break;
            }
            flush();
        }
        char info[96];
        std::snprintf(info, sizeof info, "%d of %d modules, %d of %d cables; the engine plays %d voice(s) now.", r.count, RACK_MAX, r.n_cables, RACK_CABLES, rm::active_voices());
        y += 4;
        line(c, R, y, info, t.text);
        g.insp_need = y - R.y + 6;
        return;
    }
    const rack_slot_t &s = r.slot[k];
    const module_type_t type = static_cast<module_type_t>(s.type);
    char nm[16], head[64];
    rack_slot_name(&r, k, nm, sizeof nm);
    std::snprintf(head, sizeof head, "%s  %s", nm, rack_type_name(type));
    wg_text(&c, R.x + 6, y + 9, head, tile_color(t, type));
    int x = R.x + 12 + wg_text_w(&c, head, false);
    if (rack_can_para(&r, k)) {
        if (wg_button(&c, WG_ID(F_RM_INSP, 110), gui_rect(x, y, 36, 12), "Para", s.para)) {
            if (rack_set_para(&r, k, !s.para)) changed(); else message("Para refused: a module after it runs per voice only (a resonator), or no voice bus is left");
        }
        if (c.hot == WG_ID(F_RM_INSP, 110)) wg_set_hint(&c, "Para: it and what it feeds run once, on the sum of the voices that reach it (paraphonic)");
        x += 40;
        if (s.para) {                                         // how the envelopes that run once from here on follow the keys
            char et[32];
            std::snprintf(et, sizeof et, "Env trig: %s", rack_penv_name(s.penv));
            g.env_trig_r = gui_rect(x, y, 124, 12);
            if (wg_stepper(&c, WG_ID(F_RM_INSP, 111), g.env_trig_r, et)) {      // (two choices: either way is the other one)
                r.slot[k].penv = s.penv == PARA_ENV_RETRIG ? PARA_ENV_LEGATO : PARA_ENV_RETRIG;
                changed();
            }
            if (c.hot == WG_ID(F_RM_INSP, 111))
                wg_set_hint(&c, "A new key while others are held: the shared envelopes go on (Legato) or restart (Retrig)");
            x += 128;
        }
    }
    if (type == MOD_MSEQ) {
        wg_text_small(&c, x + 2, y + 9, !st.plugin ? "16 steps of a 16th, at 110 BPM here" : song_step() < 0 ? "16 steps of a 16th, a bar of the song: it is stopped, so are they" : "16 steps of a 16th, a bar of the song", t.dim);
        y += 16;
        draw_lanes(c, R, y, k);
        g.insp_need = y - R.y + 6;
        return;
    }
    wg_text_small(&c, x + 2, y + 9, rack_slot_is_shared(&r, k) ? "runs once" : "runs per voice", t.dim);
    y += 16;
    for (int i = 0; i < rack_mparam_count(type); i++) if (rm::module_value_shown(r, k, i)) ks.push_back(module_knob(k, i));
    y = knob_rows(c, R, y, ks, 0);
    y += 2;
    draw_cables_of(c, R, y, k);
    g.insp_need = y - R.y + 6;
}


/* ---------------- the macros ---------------- */

const char *layer_name(int l) { static const char *const n[4] = {"KNOBS", "SHIFT", "MOD", "SHIFT+MOD"}; return n[l & 3]; }

void macro_menu(wg_ctx_t &c) {
    const int m = menu_id(M_MACRO);
    if (!wg_menu_is_open(&c, m)) return;
    mac_t &mc = S().ui.macro[g.macro_sel];
    char title[32];
    std::snprintf(title, sizeof title, "M%d (%s K%d)", g.macro_sel + 1, layer_name(g.macro_sel / 4), g.macro_sel % 4 + 1);
    wg_menu_title(&c, m, title);
    if (wg_menu_item(&c, m, "Clear its destinations", "", mc.n > 0)) { mc.n = 0; changed(); }
    if (wg_menu_item(&c, m, "To 50 %", "", true)) { rm::macro_turn(S(), g.macro_sel, 0.5f); g.turned |= 1u << g.macro_sel; changed(); }
    for (int j = 0; j < SYNTH_UI_SOUND_MACROS; j++) {
        if (j == g.macro_sel || !mac_can_link(S().ui.macro, g.macro_sel, j)) continue;
        if (j > g.macro_sel + 4 && j != 0) continue;            // (the next few: the menu stays short; any other by its handle)
        char lab[32];
        std::snprintf(lab, sizeof lab, "Drive M%d", j + 1);
        if (wg_menu_item(&c, m, lab, "", true)) assign_macro(g.macro_sel, mac_target(j), false);
    }
}

void draw_macros(wg_ctx_t &c, gui_rect_t R) {
    const wg_theme_t &t = c.theme;
    const wg_input_t &in = *c.in;
    mac_t *set = S().ui.macro;
    wg_fill(&c, R, t.panel);
    wg_text(&c, R.x + 6, R.y + 12, "MACROS", t.dim);
    const int cw = (R.w - 8) / 4;
    for (int m = 0; m < SYNTH_UI_SOUND_MACROS; m++) {
        const int l = m / 4;
        const gui_rect_t cell = gui_rect(R.x + 4 + (m % 4) * cw, R.y + 26 + l * 64, cw, 56);
        if (m % 4 == 0) {
            wg_fill(&c, gui_rect(R.x + 4, cell.y - 5, R.w - 8, 1), t.line);
            const int lw = wg_text_w(&c, layer_name(l), true);
            wg_fill(&c, gui_rect(R.x + 8, cell.y - 9, lw + 4, 8), t.panel);
            wg_text_small(&c, R.x + 10, cell.y - 2, layer_name(l), t.dim);
        }
        mac_t &mc = set[m];
        if (m == g.macro_sel) wg_frame(&c, gui_inset(cell, -1), macro_color(m));
        char label[8], val[8];
        std::snprintf(label, sizeof label, "M%d", m + 1);
        std::snprintf(val, sizeof val, mc.n ? "%d%%" : "--", ctl_pct(mc.pos < 0 ? 0.5f : mc.pos));
        wg_knob_t kd{};
        kd.label = label;
        kd.value = val;
        kd.def = 0.5f;
        kd.color = mc.n ? macro_color(m) : t.line;
        const int id = WG_ID(F_RM_MACRO, m);
        mac_t &sel = set[g.macro_sel];
        const ctl_target_t me = mac_target(m);
        const int li = m != g.macro_sel ? mac_find(&sel, &me) : -1;
        if (li >= 0) { kd.ring = true; kd.ring_a = &sel.d[li].min; kd.ring_b = &sel.d[li].max; kd.ring_color = macro_color(g.macro_sel); }
        float pos = mc.pos < 0 ? 0.5f : mc.pos;
        const int res = wg_knob(&c, id, gui_rect(cell.x, cell.y, cell.w, 48), &pos, &kd);
        if (res & WG_CHANGED) { rm::macro_turn(S(), m, pos); g.turned |= 1u << m; changed(); }
        if (res & WG_RING_CHANGED) { g.dest_sel = li; rm::macro_turn(S(), g.macro_sel, sel.pos); changed(); }
        if (c.active == id && c.press_part == 1) wg_set_focus(&c, WG_ID(F_RM_MACRO, g.macro_sel));
        else if (c.active == id || wg_has_focus(&c, id)) { if (g.macro_sel != m) { g.macro_sel = m; g.dest_sel = 0; } }
        if (c.hot == id)
            wg_set_hint(&c, "M%d (%s, knob %d on the board): %d destination(s). Drag the handle under it onto a knob; right click: menu", m + 1, layer_name(l), m % 4 + 1, mc.n);
        if (inside(cell, in.x, in.y) && (in.pressed & WG_BTN_RIGHT)) { g.macro_sel = m; wg_menu_open(&c, menu_id(M_MACRO)); }
        int from;
        if (wg_drop_target(&c, cell, kDndRmMacro, &from) && from != m) assign_macro(from, me, false);
        const int hid = WG_ID(F_RM_HANDLE, m);
        const gui_rect_t h = gui_rect(cell.x + 6, cell.y + 49, cell.w - 12, 6);
        g.handle_r[m] = h;
        const bool was = c.active == hid;
        wg_behavior(&c, hid, h, false);
        if (was && (in.released & WG_BTN_LEFT)) { g.macro_sel = m; g.dest_sel = 0; }
        wg_fill(&c, h, c.hot == hid ? t.line : t.panel2);
        for (int x = h.x + 3; x < h.x + h.w - 3; x += 4) wg_fill(&c, gui_rect(x, h.y + 2, 2, 2), macro_color(m));
        wg_drag_source(&c, hid, kDndRmMacro, m, label);
        if (c.hot == hid) wg_set_hint(&c, "Drag onto a value's knob (or another macro's): M%d drives it", m + 1);
    }

    // the selected macro's destinations, the selected one's range and curve
    mac_t &mc = set[g.macro_sel];
    int y = R.y + 26 + SYNTH_UI_SOUND_MACROS / 4 * 64 - 6;
    char head[40];
    std::snprintf(head, sizeof head, "M%d  %s knob %d", g.macro_sel + 1, layer_name(g.macro_sel / 4), g.macro_sel % 4 + 1);
    wg_text(&c, R.x + 6, y + 9, head, macro_color(g.macro_sel));
    y += 14;
    if (mc.n == 0) {
        static const char *const help[] = {"No destination yet: drag the", "handle under a macro onto a", "value's knob (or right click a", "knob: Drive with M..).", "Its ring there: how far."};
        for (const char *h : help) { if (y + 9 < R.y + R.h) wg_text_small(&c, R.x + 6, y + 8, h, t.dim); y += 9; }
        return;
    }
    if (g.dest_sel >= mc.n) g.dest_sel = mc.n - 1;
    for (int j = 0; j < mc.n && j < MAC_DESTS; j++) {
        const gui_rect_t r = gui_rect(R.x + 4, y, R.w - 26, 11);
        if (r.y + r.h > R.y + R.h) break;
        const int id = WG_ID(F_RM_DEST, j);
        const bool was = c.active == id;
        wg_behavior(&c, id, r, true);
        if ((was && (in.released & WG_BTN_LEFT)) || wg_has_focus(&c, id)) g.dest_sel = j;
        wg_fill(&c, r, j == g.dest_sel ? t.panel2 : (c.hot == id ? t.line : t.panel));
        char nm[32];
        rm::target_name(S(), mc.d[j].t, nm, sizeof nm);
        wg_text_small(&c, r.x + 3, r.y + 8, nm, j == g.dest_sel ? t.text : t.dim);
        if (wg_has_focus(&c, id)) wg_focus_ring(&c, r);
        bool remove = wg_focus_keys(&c, id).reset;
        if (wg_button(&c, WG_ID(F_RM_DEST, 20 + j), gui_rect(r.x + r.w + 2, r.y, 16, 11), "x", false)) remove = true;
        if (remove) { mac_remove(&mc, j); changed(); return; }
        y += 12;
    }
    y += 4;
    ctl_map_t &d = mc.d[g.dest_sel];
    const char *labels[2] = {"Min", "Max"};
    float *vals[2] = {&d.min, &d.max};
    for (int i = 0; i < 2; i++) {
        if (y + 12 > R.y + R.h) return;
        char text[16];
        std::snprintf(text, sizeof text, "%d%%", ctl_pct(*vals[i]));
        wg_text_small(&c, R.x + 6, y + 9, labels[i], t.dim);
        if (wg_slider(&c, WG_ID(F_RM_DEST, 40 + i), gui_rect(R.x + 28, y, R.w - 34, 12), vals[i], i ? 1.f : 0.f, text, macro_color(g.macro_sel))) {
            rm::macro_turn(S(), g.macro_sel, mc.pos < 0 ? 0.5f : mc.pos);
            changed();
        }
        y += 14;
    }
    if (y + 14 > R.y + R.h) return;
    wg_text_small(&c, R.x + 6, y + 10, "Curve", t.dim);
    const int cs = wg_stepper(&c, WG_ID(F_RM_DEST, 42), gui_rect(R.x + 34, y, R.w - 40, 14), crv_name(d.curve));
    if (cs) { d.curve = ((d.curve + cs) % CRV_BUILTIN + CRV_BUILTIN) % CRV_BUILTIN; rm::macro_turn(S(), g.macro_sel, mc.pos < 0 ? 0.5f : mc.pos); changed(); }
}

/* ---------------- the keys ---------------- */

// The arrows: to the nearest node that way on the graph, as the board's joystick (nav_move); OUT is passed over.
void walk(int dx, int dy) {
    const rack_t &r = RK();
    int cur = -1;
    for (int i = 0; i < NAV_NODES; i++) if (g.graph.node[i].kind && node_id(r, i) == g.primary && g.primary) cur = i;
    if (cur < 0) {                                          // nothing: the voice, else the first module
        if (has_voice()) { select_only(kVoice); return; }
        if (r.count) select_only(r.slot[0].id);
        return;
    }
    const char dir = dx > 0 ? 'r' : dx < 0 ? 'l' : dy > 0 ? 'd' : 'u';
    int n = nav_move(&g.graph, cur, dir);
    if (n >= 0 && node_id(r, n) == kOut) n = nav_move(&g.graph, n, dir);
    if (n < 0 || n == cur) return;
    const int id = node_id(r, n);
    if (id && id != kOut) select_only(id);
}

void keys(wg_ctx_t &c) {
    const wg_input_t &in = *c.in;
    if (st.editing || c.focus != 0) return;
    const bool ctrl = in.mods & WG_MOD_CTRL, shift = in.mods & WG_MOD_SHIFT;
    if (ctrl && !g.over_knob) {
        if (wg_key_pressed(&in, 'c')) copy_sel();
        if (wg_key_pressed(&in, 'x')) { copy_sel(); delete_sel(); }
        if (wg_key_pressed(&in, 'v')) paste();
        if (wg_key_pressed(&in, 'd')) { copy_sel(); paste(); }
    }
    if (ctrl && wg_key_pressed(&in, 'a')) select_all();
    if (ctrl && wg_key_pressed(&in, 'r')) random_sel(shift);
    if (wg_key_pressed(&in, WG_KEY_DELETE) || wg_key_pressed(&in, WG_KEY_BACKSPACE)) delete_sel();
    if (wg_key_pressed(&in, WG_KEY_ESC)) select_none();
    const int dx = wg_key_pressed(&in, WG_KEY_RIGHT) - wg_key_pressed(&in, WG_KEY_LEFT);
    const int dy = wg_key_pressed(&in, WG_KEY_DOWN) - wg_key_pressed(&in, WG_KEY_UP);
    if (dx || dy) walk(dx, dy);
    if (wg_key_pressed(&in, WG_KEY_HOME)) { g.scroll = 0; }
}
}  // namespace

/* ---------------- the commands ---------------- */

void ritual_new() {
    rm::init_sound(rm::sound(), has_boxes() ? RK().cfg.type : static_cast<int>(SYNTH_MODULAR));
    std::snprintf(rm::preset_name, sizeof rm::preset_name, "Init");
    rm::preset_dirty = true;
    select_none();
    rm::reload();
    message("A new %s sound (Ctrl+Z: back)", synth_type_name(static_cast<synth_type_t>(RK().cfg.type)));
}

void ritual_save() {
    std::string where;
    message(rm::save(rm::preset_name, where) ? "Saved %s" : "Could not save: %s", where.c_str());
}

void ritual_send() {
    const std::string text = rm::to_text(rm::sound());
    const std::string name = rm::preset_name[0] ? rm::preset_name : "Studio";
    if (text.empty()) { message("The sound does not fit in a preset file"); return; }
    if (g_board_port.empty()) { message("No board port: plug the board in (its USB port), then pick it under the presets (Board:)"); return; }
    if (!board::send(g_board_port, name, text)) { message("A send is still on its way"); return; }
    message("Sending %s to the board on %s...", name.c_str(), g_board_port.c_str());
}

void ritual_save_as() {
    st.editing = true;
    st.edit_what = kEditPresetAs;
    st.edit_text = rm::preset_name;
}

void ritual_named(const std::string &name, bool save) {
    std::string n;
    for (char ch : name) if (!std::strchr("\\:*?\"<>|", ch)) n += ch;
    while (!n.empty() && (n.back() == '/' || n.back() == ' ')) n.pop_back();
    while (!n.empty() && (n.front() == '/' || n.front() == ' ')) n.erase(n.begin());
    if (n.empty()) { message("A preset needs a name"); return; }
    std::snprintf(rm::preset_name, sizeof rm::preset_name, "%s", n.c_str());
    rm::preset_dirty = true;
    if (save) ritual_save();
}

void ritual_revert() {
    std::string where;
    if (rm::load(rm::preset_name, where)) { select_none(); message("Back to %s", where.c_str()); }
    else message("%s is on no card yet (Save first)", rm::preset_name);
}

gui_rect_t ritual_rect(int what, int index) {
    switch (what) {
    case 0: return tile_of(index);
    case 1: return index >= 0 && index < static_cast<int>(g.knob_r.size()) ? g.knob_r[static_cast<size_t>(index)] : gui_rect(0, 0, 0, 0);
    case 2: return index >= 0 && index < SYNTH_UI_SOUND_MACROS ? g.handle_r[index] : gui_rect(0, 0, 0, 0);
    case 3: return index >= 0 && index < MOD_TYPE_COUNT ? g.pal_r[index] : gui_rect(0, 0, 0, 0);
    case 4: return g.rack;
    case 5: return tile_of(index == 0 ? kOut : kVoice);
    case 6: return g.env_trig_r;
    case 8: return tile_of(kVoiceBox + index);
    case 9: return index >= 1 && index <= 4 ? g.voice_r[index - 1] : gui_rect(0, 0, 0, 0);
    case 10: return index >= 0 && index < 3 ? g.type_r[index] : gui_rect(0, 0, 0, 0);
    case 7: return index >= 0 && index < MS_LANES * kLaneParts ? g.lane_r[index / kLaneParts][index % kLaneParts] : gui_rect(0, 0, 0, 0);
    default: return gui_rect(0, 0, 0, 0);
    }
}
const std::vector<int> &ritual_selection() { return g.sel; }
int ritual_macro_selected() { return g.macro_sel; }
unsigned ritual_macros_turned() { return std::exchange(g.turned, 0u); }

void draw_ritual(wg_ctx_t &c, gui_rect_t area) {
    tidy_sel();
    g.over_knob = false;
    g.knob_r.clear();
    g.env_trig_r = gui_rect(0, 0, 0, 0);
    for (gui_rect_t &r : g.voice_r) r = gui_rect(0, 0, 0, 0);
    for (auto &lane : g.lane_r) for (gui_rect_t &r : lane) r = gui_rect(0, 0, 0, 0);
    for (gui_rect_t &r : g.pal_r) r = gui_rect(0, 0, 0, 0);
    const gui_rect_t left = gui_rect(area.x, area.y, kLeftW, area.h);
    const gui_rect_t right = gui_rect(area.x + area.w - kMacW, area.y, kMacW, area.h);
    const gui_rect_t mid = gui_rect(left.x + left.w + 2, area.y, area.w - kLeftW - kMacW - 4, area.h);
    // The inspector as tall as its content was last frame (a selection that changes it settles in one frame), the scope and the wave at
    // the bottom (what can be spared, scope::height), the rack the rest; the rack keeps 150 at least.
    const int above = mid.h - kGenH - 4 - std::max(40, g.insp_need);
    const int scope_h = scope::height(mid.h, above - 150);
    const int rack_h = std::max(150, above - scope_h);
    wg_fill(&c, left, c.theme.panel);
    draw_general(c, gui_rect(mid.x, mid.y, mid.w, kGenH));
    draw_rack(c, gui_rect(mid.x, mid.y + kGenH + 2, mid.w, rack_h));
    const int iy = mid.y + kGenH + 4 + rack_h;
    draw_inspector(c, gui_rect(mid.x, iy, mid.w, mid.y + mid.h - scope_h - iy));
    scope::draw(c, gui_rect(mid.x, mid.y + mid.h - scope_h, mid.w, scope_h), engine_synth_sample_rate(), st.last_note);
    draw_palette(c, gui_rect(left.x, left.y, left.w, left.h - kFileH));
    draw_file(c, left);
    draw_macros(c, right);
    keys(c);
    tile_menu(c);
    voice_menu(c);
    insert_menu(c);
    ground_menu(c);
    connect_menu(c);
    lane_menu(c);
    knob_menu(c);
    macro_menu(c);
}

}  // namespace studio
