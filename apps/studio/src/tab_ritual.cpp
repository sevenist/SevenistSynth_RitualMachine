// The RITUAL tab: the Ritual Machine's synth (its Modular type), built and played with the mouse and the keyboard by the board's own
// engine, saved as the board's presets (rm_host.h).
//
//   left     the modules (drag one onto a row, or double click / Enter: after the selection), then the preset's file block
//   centre   the general settings, the rack (rows 1 and 2, the AMP that ends them, row M after the MIX), the selection's values
//   right    the 16 macros (4 layers of 4: none held, Shift, Mod, Shift + Mod on the board) and the selected one's destinations
//
// The pointer: a click selects (Ctrl: adds or takes away, Shift: a range in the row), a drag on the rack's empty ground selects a zone,
// a drag of a module moves it (Ctrl or Alt held at the drop: a copy), the small square on a module's right edge drags a cable (onto
// another module: a menu of what it can drive), a right click opens a menu, the wheel scrolls (on a knob: turns it). The keys (nothing
// focused): the arrows walk the modules, Alt + arrows move the selection, Delete, Ctrl+C / X / V / D / A, Ctrl+R randomize (Ctrl+Shift+R:
// a variation), Esc.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "file_block.h"
#include "rm_host.h"
#include "studio.h"
#include "control/curve.h"

namespace studio {

namespace {
using rm::Sound;

constexpr int kLeftW = 152, kMacW = 190;
constexpr int kGenH = 18, kLaneH = 50, kTileW = 54, kTileH = 38, kPitch = 64, kLabelW = 16, kMixW = 40, kAmpW = 40;
constexpr int kCellW = 46, kCellH = 58;
constexpr int kAmp = 1000, kMix = 1001;                     // the AMP and MIX nodes as selections (module ids are 1..255)
constexpr int kFileRows = 6;
constexpr int kFileH = file_block_h(kFileRows, true);
constexpr int kPalRow = 11;
constexpr uint8_t kPanKind = 0xF0;                          // a branch's pan as a knob's target (not a macro target on the board)

// The menus (wg_menu_*): one id each.
enum Menu { M_TILE = 1, M_LANE, M_KNOB, M_CONNECT, M_MACRO };
int menu_id(int m) { return WG_ID(F_RM_MENU, m); }

Sound &S() { return rm::sound(); }
rack_t &RK() { return rm::sound().rack; }

struct Tile { int id; gui_rect_t r; };

struct Ritual {
    std::vector<int> sel;                       // module ids (or kAmp / kMix alone)
    int primary = 0, anchor = 0;                // the one the inspector shows; the start of a Shift range
    int scroll = 0, pal_scroll = 0, insp_scroll = 0;
    int macro_sel = 0, dest_sel = 0;
    int file_sel = 0, drive_sel = 0;
    bool band = false, band_add = false;        // a zone being drawn on the rack's ground
    int bx = 0, by = 0;
    int menu_target = 0;                        // the module a tile menu is about
    int menu_row = 0, menu_pos = 0;             // the lane menu: where Paste / Add go
    ctl_target_t menu_knob{};                   // the knob menu's value
    int menu_knob_slot = -1, menu_knob_i = -1;
    int link_from = 0, link_to = 0;             // the connect menu: module ids
    uint32_t seed = 1;
    // this frame's layout
    gui_rect_t lanes{}, lane[RACK_ROWS]{}, amp{}, mix{}, insp{};
    std::vector<Tile> tiles[RACK_ROWS];
    bool over_knob = false;                     // the pointer is on a value's knob (Ctrl+C / V copy a value, not modules)
    std::vector<gui_rect_t> knob_r;             // the inspector's knobs, the macros' handles, the list's entries (the self-test's)
    gui_rect_t handle_r[SYNTH_UI_MACROS]{};
    gui_rect_t pal_r[MOD_TYPE_COUNT]{};
} g;

bool inside(gui_rect_t r, int x, int y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }
int slot_of(int id) { return id > 0 && id < kAmp ? rack_find(&RK(), id) : RACK_NONE; }
bool is_sel(int id) { return std::find(g.sel.begin(), g.sel.end(), id) != g.sel.end(); }
void changed() { rm::preset_dirty = true; }

void select_only(int id) { g.sel.assign(1, id); g.primary = g.anchor = id; g.insp_scroll = 0; }
void select_none() { g.sel.clear(); g.primary = g.anchor = 0; }
void toggle_sel(int id) {
    auto it = std::find(g.sel.begin(), g.sel.end(), id);
    if (it != g.sel.end()) { g.sel.erase(it); if (g.primary == id) g.primary = g.sel.empty() ? 0 : g.sel.back(); }
    else { if (id >= kAmp || (!g.sel.empty() && g.sel[0] >= kAmp)) g.sel.clear(); g.sel.push_back(id); g.primary = g.anchor = id; }
}
void tidy_sel() {                               // ids of modules that went
    std::vector<int> keep;
    for (int id : g.sel) if (id >= kAmp || slot_of(id) != RACK_NONE) keep.push_back(id);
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

// A row's modules as the rack shows them: its audio modules in chain order, then its modulators.
std::vector<int> row_ids(int row) {
    std::vector<int> a, m;
    for (int i = 0; i < RK().count; i++) {
        if (RK().slot[i].row != row) continue;
        (rack_is_audio(static_cast<module_type_t>(RK().slot[i].type)) ? a : m).push_back(RK().slot[i].id);
    }
    a.insert(a.end(), m.begin(), m.end());
    return a;
}
int n_audio(int row) {
    int n = 0;
    for (int i = 0; i < RK().count; i++) n += RK().slot[i].row == row && rack_is_audio(static_cast<module_type_t>(RK().slot[i].type));
    return n;
}

// Where a module dropped at x in `row` goes in the slot order (before that slot; count: the end).
int insert_pos(int row, int x, bool audio) {
    const rack_t &r = RK();
    int last = -1;
    for (int i = 0; i < r.count; i++) if (r.slot[i].row == row) last = i;
    if (!audio) return last >= 0 ? last + 1 : r.count;
    for (const Tile &t : g.tiles[row]) {
        const int k = slot_of(t.id);
        if (k == RACK_NONE || !rack_is_audio(static_cast<module_type_t>(r.slot[k].type))) continue;
        if (x < t.r.x + t.r.w / 2) return k;
    }
    int last_audio = -1;
    for (int i = 0; i < r.count; i++) if (r.slot[i].row == row && rack_is_audio(static_cast<module_type_t>(r.slot[i].type))) last_audio = i;
    return last_audio >= 0 ? last_audio + 1 : (last >= 0 ? last + 1 : r.count);
}

const char *row_name(int row) { return row == ROW_M ? "row M" : row == 0 ? "row 1" : "row 2"; }

// Why the rack would refuse `type` at `pos` of `row`.
void say_refused(module_type_t type, int row, int pos) {
    const rack_t &r = RK();
    if (r.count >= RACK_MAX) { message("The rack is full: %d modules at most", RACK_MAX); return; }
    if (type == MOD_MSEQ) for (int i = 0, n = 0; i < r.count; i++) if (r.slot[i].type == MOD_MSEQ && ++n >= MS_POOL) { message("%d motion sequencers at most", MS_POOL); return; }
    if (rack_type_voice_only(type) && row == ROW_M) { message("%s runs per voice: rows 1 and 2 only", rack_type_name(type)); return; }
    if (rack_type_voice_only(type)) { message("%s runs per voice: not after the shared part of %s (a Para point, a heavy effect)", rack_type_name(type), row_name(row)); return; }
    if (rack_type_shared_only(type)) { message("%s runs once on the sum: no per-voice module may follow it in %s", rack_type_name(type), row_name(row)); return; }
    (void)pos;
    message("%s cannot go there", rack_type_name(type));
}

bool add_module(module_type_t type, int row, int pos) {
    if (!rack_insert_row(&RK(), pos, row, type)) { say_refused(type, row, pos); return false; }
    select_only(RK().slot[pos].id);
    changed();
    char nm[16];
    rack_slot_name(&RK(), pos, nm, sizeof nm);
    message("%s %s added to %s", nm, rack_type_name(type), row_name(row));
    return true;
}

// Where a new module goes when it is not dropped: after the selection, in its row; else a source or a processor at the end of row 1, a
// heavy effect at the end of row M.
void add_here(module_type_t type) {
    int row = rack_type_shared_only(type) ? ROW_M : 0, pos = -1;
    const int k = slot_of(g.primary);
    if (k != RACK_NONE && !(rack_type_voice_only(type) && RK().slot[k].row == ROW_M)) { row = RK().slot[k].row; pos = k + 1; }
    if (pos < 0) pos = insert_pos(row, 1 << 20, rack_is_audio(type));
    if (!rack_can_insert(&RK(), pos, row, type) && row != ROW_M && rack_can_insert(&RK(), insert_pos(ROW_M, 1 << 20, true), ROW_M, type))
        row = ROW_M, pos = insert_pos(ROW_M, 1 << 20, true);
    add_module(type, row, pos);
}

/* ---------------- the clipboard of modules ---------------- */

struct Clip {
    std::vector<rack_slot_t> slots;
    std::vector<ms_pattern_t> ms;               // a motion sequencer's pattern (the others: unused)
    std::vector<rack_cable_t> cables;           // the cables out of the copied modules
    std::vector<std::pair<int, int>> outside;   // the modules outside the copy it points at: id, type
};
Clip g_clip;

void copy_sel() {
    const std::vector<int> ks = sel_slots();
    if (ks.empty()) return;
    Clip c;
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

// Pastes the clipboard at `pos` of `row` (row < 0: each in its own row). The copy's targets and cables follow it; one to a module outside
// it is kept when a module of that number and type is here. The pasted modules become the selection.
void paste(int row, int pos) {
    if (g_clip.slots.empty()) { message("Nothing to paste: copy modules first (Ctrl+C)"); return; }
    rack_t &r = RK();
    std::vector<std::pair<int, int>> map;       // old id -> new id
    std::vector<int> made;
    int refused = 0;
    for (size_t i = 0; i < g_clip.slots.size(); i++) {
        rack_slot_t s = g_clip.slots[i];
        if (row >= 0) s.row = static_cast<uint8_t>(row);
        const int at = rack_insert_slot(&r, std::min(pos, r.count), &s, s.type == MOD_MSEQ ? &g_clip.ms[i] : nullptr);
        if (at == RACK_NONE) { refused++; continue; }
        map.push_back({g_clip.slots[i].id, r.slot[at].id});
        made.push_back(r.slot[at].id);
        pos = at + 1;
    }
    auto remap = [&](int id) -> int {
        if (!id) return 0;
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
        if (!from || !to || r.n_cables >= RACK_CABLES || std::find(made.begin(), made.end(), from) == made.end()) continue;
        rack_cable_t n = cb;
        n.from = static_cast<uint8_t>(from);
        n.to = static_cast<uint8_t>(to);
        r.cable[r.n_cables++] = n;
    }
    if (made.empty()) { message("The rack refused the paste there (%s)", r.count >= RACK_MAX ? "full" : "the row's rules"); return; }
    g.sel = made;
    g.primary = g.anchor = made.back();
    changed();
    if (refused) message("%d module(s) pasted, %d refused there (full, or the row's rules)", static_cast<int>(made.size()), refused);
    else message("%d module(s) pasted", static_cast<int>(made.size()));
}

// Pastes after the selection (in its row), else at the end of the copy's own rows.
void paste_here() {
    const int k = slot_of(g.primary);
    if (k != RACK_NONE) paste(RK().slot[k].row, k + 1);
    else paste(-1, RK().count);
}

void delete_sel() {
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

// The selection moved before module `before` (0: the end) of `row`, in its order. False: the rack refused it, nothing moved.
bool move_sel(int row, int before) {
    rack_t &r = RK();
    const rack_t old = r;
    std::vector<int> ids;
    for (int k : sel_slots()) ids.push_back(r.slot[k].id);
    if (ids.empty()) return false;
    if (std::find(ids.begin(), ids.end(), before) != ids.end()) {     // onto itself: before the next module that does not move
        const std::vector<int> row_list = row_ids(row);
        auto it = std::find(row_list.begin(), row_list.end(), before);
        before = 0;
        for (; it != row_list.end(); ++it) if (std::find(ids.begin(), ids.end(), *it) == ids.end()) { before = *it; break; }
    }
    for (int id : ids) {
        const int s = rack_find(&r, id);
        int p = r.count - 1;
        if (before) { const int b = rack_find(&r, before); p = b > s ? b - 1 : b; }
        if (!rack_move(&r, s, p, row)) {
            r = old;
            char nm[16];
            rack_slot_name(&old, rack_find(&old, id), nm, sizeof nm);
            message("%s cannot go there (%s's rules: a per-voice module before the shared part, a source not in row M)", nm, row_name(row));
            return false;
        }
    }
    changed();
    return true;
}

/* ---------------- the values' knobs ---------------- */

// A value shown as a knob: what it drives (a macro's target key), its name, its text, its position and default.
struct KnobSpec {
    ctl_target_t t{};
    const char *label = "";
    char value[24] = {};
    float v = 0, def = 0;
    int steps = 0;
    int slot = -1, index = -1;                  // a module's value: its slot and index in slot.v[]
};

uint16_t macro_color(int k) {                   // the board's palette, as RGB565 (led_roles.c's colours, approximately)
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
    g.menu_knob_slot = k.slot;
    g.menu_knob_i = k.index;
    wg_menu_open(&c, menu_id(M_KNOB));
}

bool set_knob(const KnobSpec &k, float v) {
    if (k.t.kind == kPanKind) { RK().br_pan[k.t.id] = std::round(v * 200.f - 100.f); return true; }
    return rm::set_target_norm(S(), k.t, v);
}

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
    const bool macroable = k.t.kind != MACRO_NONE && k.t.kind != kPanKind;
    mac_t &sel = set[g.macro_sel];
    const int di = macroable ? mac_find(&sel, &k.t) : -1;
    uint16_t dots[8];
    int nd = 0;
    if (macroable) for (int m = 0; m < SYNTH_UI_MACROS && nd < 8; m++) if (mac_find(&set[m], &k.t) >= 0) dots[nd++] = macro_color(m);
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
    if ((res & WG_CHANGED) && set_knob(k, v)) changed();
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

KnobSpec module_knob(int slot, int i) {
    KnobSpec k;
    k.t = ctl_target(MACRO_MODULE, RK().slot[slot].id, i);
    k.label = rm::module_label(RK(), slot, i);
    rm::module_format(RK(), slot, i, k.value, sizeof k.value);
    k.v = rm::module_norm(RK(), slot, i);
    k.def = rm::module_default_norm(RK(), slot, i);
    k.steps = rm::module_steps(RK(), slot, i);
    k.slot = slot;
    k.index = i;
    return k;
}

KnobSpec global_knob(param_id_t p) {
    static synth_params_t defs;
    static bool have = false;
    if (!have) { synth_params_default(&defs); have = true; }
    KnobSpec k;
    k.t = ctl_target(MACRO_GLOBAL, 0, p);
    k.label = param_label(p);
    param_format(&S().params, p, k.value, sizeof k.value);
    k.v = param_norm(&S().params, p);
    k.def = param_norm(&defs, p);
    return k;
}

KnobSpec mix_knob(int branch, bool pan) {
    KnobSpec k;
    static char labels[4][8];
    std::snprintf(labels[branch * 2 + pan], sizeof labels[0], "%s %d", pan ? "Pan" : "Lvl", branch + 1);
    k.label = labels[branch * 2 + pan];
    if (pan) {
        const int p = static_cast<int>(std::lround(RK().br_pan[branch]));
        if (p == 0) std::snprintf(k.value, sizeof k.value, "C");
        else std::snprintf(k.value, sizeof k.value, "%c%d", p < 0 ? 'L' : 'R', std::abs(p));
        k.t = ctl_target(kPanKind, branch, 0);
        k.v = (RK().br_pan[branch] + 100.f) / 200.f;
        k.def = 0.5f;
        k.steps = 201;
    } else {
        std::snprintf(k.value, sizeof k.value, "%d%%", ctl_pct(RK().br_lvl[branch]));
        k.t = ctl_target(MACRO_MIX, branch, 0);
        k.v = RK().br_lvl[branch];
        k.def = 1.f;
        k.steps = 101;
    }
    return k;
}

/* ---------------- drawing pieces ---------------- */

uint16_t tile_color(const wg_theme_t &t, module_type_t type) {
    if (rack_is_modulator(type)) return CANVAS_HEX(0xC79BFF);
    if (type == MOD_OSC || type == MOD_SAMPLER) return CANVAS_HEX(0x7BD88F);
    if (rack_is_fx(type)) return CANVAS_HEX(0xFFB86C);
    return t.accent;
}

void draw_arrow(wg_ctx_t &c, int x0, int x1, int y, uint16_t col) {
    if (x1 - x0 < 4) return;
    wg_fill(&c, gui_rect(x0, y, x1 - x0, 1), col);
    wg_line(&c, x1 - 3, y - 2, x1, y, col);
    wg_line(&c, x1 - 3, y + 2, x1, y, col);
}

void dotted(wg_ctx_t &c, int x0, int y0, int x1, int y1, uint16_t col) {
    const int n = std::max(std::abs(x1 - x0), std::abs(y1 - y0)) / 2;
    for (int i = 0; i <= n; i += 2) {
        const int x = x0 + (x1 - x0) * i / std::max(1, n), y = y0 + (y1 - y0) * i / std::max(1, n);
        wg_fill(&c, gui_rect(x, y, 1, 1), col);
    }
}

gui_rect_t tile_of(int id) {
    for (int row = 0; row < RACK_ROWS; row++) for (const Tile &t : g.tiles[row]) if (t.id == id) return t.r;
    return gui_rect(0, 0, 0, 0);
}

/* ---------------- the left panel: modules, then the preset ---------------- */

struct PalEntry { const char *head; module_type_t type; };
const std::vector<PalEntry> &palette() {
    static std::vector<PalEntry> p;
    if (!p.empty()) return p;
    p.push_back({"SOURCES", MOD_TYPE_COUNT}); for (auto t : {MOD_OSC, MOD_SAMPLER}) p.push_back({nullptr, t});
    p.push_back({"SHAPE", MOD_TYPE_COUNT}); for (auto t : {MOD_FILTER, MOD_SAT, MOD_COMB, MOD_EQ, MOD_RING, MOD_GAIN, MOD_COMP}) p.push_back({nullptr, t});
    p.push_back({"MOTION FX", MOD_TYPE_COUNT}); for (auto t : {MOD_TREM, MOD_PHASER, MOD_FLANGER, MOD_CHORUS, MOD_ENSEMBLE}) p.push_back({nullptr, t});
    p.push_back({"SPACE / TIME", MOD_TYPE_COUNT}); for (auto t : {MOD_DELAY, MOD_REVERB, MOD_HADAMARD, MOD_SPECTRAL, MOD_CAB, MOD_GLITCH}) p.push_back({nullptr, t});
    p.push_back({"MODULATORS", MOD_TYPE_COUNT}); for (auto t : {MOD_LFO, MOD_ENV, MOD_EG, MOD_MSEQ, MOD_VEL, MOD_FOLLOW}) p.push_back({nullptr, t});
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
            wg_set_hint(&c, "%s: drag it onto a row (or double click / Enter: after the selection)%s", rack_type_name(type),
                        rack_type_voice_only(type) ? "; per voice: rows 1 and 2" : rack_type_shared_only(type) ? "; runs once on the voices' sum" : "");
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
    if (c.hot == WG_ID(F_RM_FILE, 1)) wg_set_hint(&c, "Ctrl+N: one oscillator into a filter, the default envelope, no macro (Ctrl+Z brings back what was there)");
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
    fb.heading("SOUND DESIGN");
    if (fb.button(WG_ID(F_RM_FILE, 7), "Random", 0)) {
        const std::vector<int> ks = sel_slots();
        rm::randomize(RK(), ks, (c.in->mods & WG_MOD_SHIFT) ? 0.15f : 1.f, g.seed++ * 2654435761u);
        changed();
        message((c.in->mods & WG_MOD_SHIFT) ? "A variation of %s" : "Random values for %s", ks.empty() ? "every module" : "the selection");
    }
    if (c.hot == WG_ID(F_RM_FILE, 7)) wg_set_hint(&c, "Ctrl+R: random values for the selection (none: every module); Shift / Ctrl+Shift+R: a variation (15 %%)");
    if (fb.button(WG_ID(F_RM_FILE, 8), "Init values", 1)) {
        std::vector<int> ks = sel_slots();
        if (ks.empty()) for (int i = 0; i < RK().count; i++) ks.push_back(i);
        for (int k : ks) rack_slot_reset(&RK(), k);
        changed();
        message("Values back to their defaults (%s)", sel_slots().empty() ? "every module" : "the selection");
    }
    if (c.hot == WG_ID(F_RM_FILE, 8)) wg_set_hint(&c, "The values of the selection (none: every module) back to a new module's");
    (void)t;
}

/* ---------------- the rack ---------------- */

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
    if (wg_menu_item(&c, m, "Cut", "Ctrl+X", true)) { copy_sel(); delete_sel(); }
    if (wg_menu_item(&c, m, "Copy", "Ctrl+C", true)) copy_sel();
    if (wg_menu_item(&c, m, "Paste after", "Ctrl+V", !g_clip.slots.empty())) paste(r.slot[k].row, k + 1);
    if (wg_menu_item(&c, m, "Duplicate", "Ctrl+D", true)) { copy_sel(); paste_here(); }
    if (wg_menu_item(&c, m, "Delete", "Del", true)) delete_sel();
    wg_menu_separator(&c, m);
    if (wg_menu_item(&c, m, "Random values", "Ctrl+R", true)) { rm::randomize(r, sel_slots(), 1.f, g.seed++ * 2654435761u); changed(); }
    if (wg_menu_item(&c, m, "Vary values", "Ctrl+Shift+R", true)) { rm::randomize(r, sel_slots(), 0.15f, g.seed++ * 2654435761u); changed(); }
    if (wg_menu_item(&c, m, "Init values", "", true)) { for (int s : sel_slots()) rack_slot_reset(&r, s); changed(); }
    wg_menu_separator(&c, m);
    const int row = r.slot[k].row;
    for (int to = 0; to < RACK_ROWS; to++) {
        char lab[24];
        std::snprintf(lab, sizeof lab, "Move to %s", row_name(to));
        if (wg_menu_check(&c, m, lab, to == 0 ? "Alt+Up/Dn" : "", to != row, to == row)) move_sel(to, 0);
    }
    if (rack_can_para(&r, k) && wg_menu_check(&c, m, "Para (once on the voices' sum)", "", true, r.slot[k].para)) {
        if (rack_set_para(&r, k, !r.slot[k].para)) changed(); else message("Para refused: a per-voice module follows it in %s", row_name(row));
    }
    if (wg_menu_item(&c, m, "Remove its cables", "", rack_audio_ins(&r, k) + rack_audio_outs(&r, k) + rack_mod_targets(&r, k) > 0 || r.slot[k].cut))
        if (rack_unlink(&r, k)) changed();
}

// A cable's menu: what module `from` can drive in module `to` (a drop of its handle on it).
void connect_menu(wg_ctx_t &c) {
    const int m = menu_id(M_CONNECT);
    if (!wg_menu_is_open(&c, m)) return;
    rack_t &r = RK();
    const int a = slot_of(g.link_from), b = slot_of(g.link_to);
    if (a == RACK_NONE || b == RACK_NONE) { wg_menu_close(&c); return; }
    char na[16], nb[16], title[48], why[48];
    rack_slot_name(&r, a, na, sizeof na);
    rack_slot_name(&r, b, nb, sizeof nb);
    std::snprintf(title, sizeof title, "%s into %s", na, nb);
    wg_menu_title(&c, m, title);
    if (rack_slot_is_audio(&r, a)) {
        const bool ok = rack_audio_can(&r, a, b, why, sizeof why);
        if (wg_menu_item(&c, m, ok ? "Audio" : why, "", ok) && rack_audio_connect(&r, a, b)) { changed(); message("%s's audio into %s", na, nb); }
    }
    if (rack_can_target(static_cast<module_type_t>(r.slot[a].type))) {
        const bool ok = rack_mod_can(&r, a, b, why, sizeof why);
        if (!ok) wg_menu_item(&c, m, why, "", false);
        const module_type_t tt = static_cast<module_type_t>(r.slot[b].type);
        for (int p = 0; ok && p < rack_param_count(tt); p++) {
            char lab[40];
            std::snprintf(lab, sizeof lab, "Modulate %s", rack_param_long(tt, p));
            if (wg_menu_item(&c, m, lab, rack_param_name(tt, p), rack_depth_unit(tt, p) != nullptr) && rack_mod_connect(&r, a, b, p)) {
                changed();
                message("%s modulates %s %s: its depth on %s's page", na, nb, rack_param_long(tt, p), na);
            }
        }
    }
}

void lane_menu(wg_ctx_t &c) {
    const int m = menu_id(M_LANE);
    if (!wg_menu_is_open(&c, m)) return;
    char title[32];
    std::snprintf(title, sizeof title, "%s", row_name(g.menu_row));
    wg_menu_title(&c, m, title);
    if (wg_menu_item(&c, m, "Paste here", "Ctrl+V", !g_clip.slots.empty())) paste(g.menu_row, g.menu_pos);
    if (wg_menu_item(&c, m, "Select all", "Ctrl+A", RK().count > 0)) select_all();
    wg_menu_separator(&c, m);
    static const module_type_t quick[] = {MOD_OSC, MOD_SAMPLER, MOD_FILTER, MOD_SAT, MOD_LFO, MOD_ENV, MOD_DELAY, MOD_REVERB, MOD_CHORUS, MOD_EQ};
    for (module_type_t t : quick) {
        const bool audio = rack_is_audio(t);
        const int pos = audio ? g.menu_pos : insert_pos(g.menu_row, 1 << 20, false);
        char lab[40];
        std::snprintf(lab, sizeof lab, "Add %s", rack_type_name(t));
        if (wg_menu_item(&c, m, lab, rack_type_code(t), rack_can_insert(&RK(), pos, g.menu_row, t))) add_module(t, g.menu_row, pos);
    }
}

void draw_general(wg_ctx_t &c, gui_rect_t R) {
    const wg_theme_t &t = c.theme;
    rack_t &r = RK();
    wg_fill(&c, R, t.panel);
    const char *type = synth_type_name(static_cast<synth_type_t>(r.cfg.type));
    wg_text(&c, R.x + 6, R.y + 13, type, synth_type_is_rack(r.cfg.type) ? t.accent : t.warn);
    int x = R.x + 12 + wg_text_w(&c, type, false);
    static const cfg_param_id_t ids[] = {CFGP_VOICES, CFGP_GLIDE, CFGP_LEGATO};
    for (int i = 0; i < 3; i++) {
        char v[24], text[40];
        synth_config_format(&r.cfg, ids[i], v, sizeof v);
        std::snprintf(text, sizeof text, "%s %s", synth_config_label(ids[i]), v);
        const int w = std::max(76, wg_text_w(&c, text, false) + 20);
        const int s = wg_stepper(&c, WG_ID(F_RM_GEN, i), gui_rect(x, R.y + 2, w, R.h - 4), text);
        if (s) { for (int k = 0; k < std::abs(s); k++) synth_config_adjust(&r.cfg, ids[i], s > 0 ? 1 : -1); changed(); }
        if (c.hot == WG_ID(F_RM_GEN, i)) wg_set_hint(&c, "%s (wheel, click a side, arrows when focused)%s", synth_config_label(ids[i]), ids[i] != CFGP_VOICES ? ": with Voices 1 (mono)" : "");
        x += w + 4;
    }
    if (!synth_type_is_rack(r.cfg.type))
        wg_text_small(&c, x + 4, R.y + 12, "this preset is not a Modular one: it plays; its FM / Strings values are edited on the board", t.warn);
}

void draw_rack(wg_ctx_t &c, gui_rect_t R) {
    const wg_theme_t &t = c.theme;
    const wg_input_t &in = *c.in;
    rack_t &r = RK();
    g.lanes = R;
    g.amp = gui_rect(R.x + R.w - kAmpW - 4, R.y + 6, kAmpW, 2 * kLaneH - 12);
    for (int row = 0; row < RACK_ROWS; row++) g.lane[row] = gui_rect(R.x, R.y + row * kLaneH, R.w, kLaneH);
    g.mix = gui_rect(R.x + kLabelW + 2, g.lane[ROW_M].y + 6, kMixW - 4, kTileH);

    // the layout: each row's tiles, scrolled
    int widest = 0;
    for (int row = 0; row < RACK_ROWS; row++) {
        g.tiles[row].clear();
        const std::vector<int> ids = row_ids(row);
        const int na = n_audio(row);
        int x = R.x + kLabelW + 4 + (row == ROW_M ? kMixW + 8 : 0) - g.scroll;
        for (size_t i = 0; i < ids.size(); i++) {
            if (static_cast<int>(i) == na && na > 0) x += 10;
            g.tiles[row].push_back({ids[i], gui_rect(x, g.lane[row].y + 6, kTileW, kTileH)});
            x += kPitch;
        }
        widest = std::max(widest, x + g.scroll - R.x);
    }
    const int view_w = R.w - kAmpW - 10;
    const int max_scroll = std::max(0, widest - view_w);
    if (in.wheel && inside(R, in.x, in.y) && c.hot == 0) g.scroll -= in.wheel * kPitch;
    if (g.scroll > max_scroll) g.scroll = max_scroll;
    if (g.scroll < 0) g.scroll = 0;
    const gui_rect_t view = gui_rect(R.x + kLabelW, R.y, view_w - kLabelW, R.h);

    // the ground: the lanes, a press on it starts a zone (or drops the selection), a right click its menu
    for (int row = 0; row < RACK_ROWS; row++) {
        const gui_rect_t L = g.lane[row];
        wg_fill(&c, gui_rect(L.x, L.y + 1, L.w, L.h - 2), row == ROW_M ? wg_mix(t.bg, t.panel, 160) : t.bg);
        wg_text(&c, L.x + 4, L.y + 28, row == ROW_M ? "M" : row == 0 ? "1" : "2", t.dim);
    }
    const bool on_ground = inside(view, in.x, in.y) && !inside(g.amp, in.x, in.y) && !inside(g.mix, in.x, in.y);
    bool on_tile = false;
    for (int row = 0; row < RACK_ROWS; row++) for (const Tile &tl : g.tiles[row]) on_tile |= inside(tl.r, in.x, in.y);
    if (on_ground && !on_tile && c.active == 0) {
        if (in.pressed & WG_BTN_LEFT) {
            g.band = true;
            g.band_add = (in.mods & (WG_MOD_CTRL | WG_MOD_SHIFT)) != 0;
            g.bx = in.x;
            g.by = in.y;
            if (!g.band_add) select_none();
        }
        if (in.pressed & WG_BTN_RIGHT) {
            for (int row = 0; row < RACK_ROWS; row++) if (inside(g.lane[row], in.x, in.y)) { g.menu_row = row; g.menu_pos = insert_pos(row, in.x, true); }
            wg_menu_open(&c, menu_id(M_LANE));
        }
    }

    // the chains: arrows between a row's audio modules (a cut cable: none), to the AMP / the output
    for (int row = 0; row < RACK_ROWS; row++) {
        const int y = g.lane[row].y + 6 + kTileH / 2;
        int prev_x = row == ROW_M ? g.mix.x + g.mix.w : -1;
        bool prev_cut = false;
        for (const Tile &tl : g.tiles[row]) {
            const int k = slot_of(tl.id);
            if (k == RACK_NONE || !rack_is_audio(static_cast<module_type_t>(r.slot[k].type)) || r.slot[k].loose) continue;
            if (prev_x >= 0 && !prev_cut && tl.r.x > view.x) draw_arrow(c, std::max(prev_x, view.x), tl.r.x - 1, y, t.dim);
            prev_x = tl.r.x + tl.r.w;
            prev_cut = r.slot[k].cut != 0;
        }
        const int end = row == ROW_M ? view.x + view.w - 2 : g.amp.x - 2;
        if (prev_x >= 0 && !prev_cut && prev_x < end) draw_arrow(c, prev_x, end, y, t.dim);
    }
    if (n_audio(ROW_M) == 0) draw_arrow(c, g.mix.x + g.mix.w, view.x + view.w - 2, g.lane[ROW_M].y + 6 + kTileH / 2, t.dim);
    wg_text_small(&c, view.x + view.w - 18, g.lane[ROW_M].y + 4 + kTileH / 2 - 4, "OUT", t.dim);

    // the tiles
    for (int row = 0; row < RACK_ROWS; row++) {
        for (const Tile &tl : g.tiles[row]) {
            const int k = slot_of(tl.id);
            if (k == RACK_NONE) continue;
            const rack_slot_t &s = r.slot[k];
            const module_type_t type = static_cast<module_type_t>(s.type);
            const int id = WG_ID(F_RM_TILE, tl.id);
            if (tl.r.x < view.x || tl.r.x + tl.r.w > view.x + view.w) { wg_focusable(&c, id); continue; }
            const bool was = c.active == id;
            const gui_rect_t h = gui_rect(tl.r.x + tl.r.w - 7, tl.r.y + tl.r.h - 9, 6, 6);   // its cable handle (it takes the press first)
            const int hid = WG_ID(F_RM_OUT, tl.id);
            wg_behavior(&c, hid, h, false);
            const bool hhot = c.hot == hid;
            wg_behavior(&c, id, tl.r, false);
            if (c.active == id && (in.pressed & WG_BTN_LEFT)) wg_set_focus(&c, 0);     // (the arrows walk the modules again)
            const bool hot = c.hot == id && !hhot, sel = is_sel(tl.id);
            const uint16_t col = tile_color(t, type);
            wg_fill(&c, tl.r, sel ? wg_mix(t.panel2, col, 70) : (hot ? t.line : t.panel2));
            wg_frame(&c, tl.r, sel ? col : (rack_slot_is_shared(&r, k) ? wg_mix(t.line, col, 90) : t.line));
            if (tl.id == g.primary) wg_frame(&c, gui_inset(tl.r, -1), col);
            char nm[16], sub[24];
            rack_slot_name(&r, k, nm, sizeof nm);
            wg_text(&c, tl.r.x + 4, tl.r.y + 12, nm, col);
            const param_desc_t *d0 = rack_mparam_desc(type, 0);           // its main choice when it has one (a wave, a filter type), else its kind
            if (d0 && d0->curve == PARAM_ENUM && rm::module_value_shown(r, k, 0)) rm::module_format(r, k, 0, sub, sizeof sub);
            else std::snprintf(sub, sizeof sub, "%s", rack_type_name(type));
            sub[9] = 0;
            wg_text_small(&c, tl.r.x + 4, tl.r.y + 22, sub, t.text);
            if (s.tgt_id && rack_can_target(type)) {
                const int tk = slot_of(s.tgt_id);
                char tn[16];
                if (tk != RACK_NONE) { rack_slot_name(&r, tk, tn, sizeof tn); std::snprintf(sub, sizeof sub, ">%s %s", tn, rack_param_name(static_cast<module_type_t>(r.slot[tk].type), s.tgt_param)); }
                else std::snprintf(sub, sizeof sub, "> --");
                wg_text_small(&c, tl.r.x + 4, tl.r.y + 32, sub, t.dim);
            } else if (rack_slot_is_shared(&r, k) && row != ROW_M) {
                wg_text_small(&c, tl.r.x + 4, tl.r.y + 32, s.para ? "Para" : "shared", t.dim);
            }
            wg_fill(&c, h, hhot ? t.text : col);
            if (hhot) wg_set_hint(&c, "%s: drag onto another module to cable it (audio in, or a modulation: a menu says what)", nm);
            wg_drag_source(&c, hid, kDndRmOut, tl.id, nm);
            // the pointer on the tile
            if (was && (in.released & WG_BTN_LEFT) && inside(tl.r, in.x, in.y) && c.dnd_kind == WG_DND_NONE) {
                if (in.mods & WG_MOD_CTRL) toggle_sel(tl.id);
                else if (in.mods & WG_MOD_SHIFT) {                      // a range in the row, from the anchor
                    const std::vector<int> ids = row_ids(row);
                    auto a = std::find(ids.begin(), ids.end(), g.anchor), b = std::find(ids.begin(), ids.end(), tl.id);
                    if (a == ids.end()) select_only(tl.id);
                    else {
                        if (a > b) std::swap(a, b);
                        g.sel.assign(a, b + 1);
                        g.primary = tl.id;
                    }
                } else select_only(tl.id);
            }
            if (c.active == id && (in.pressed & WG_BTN_LEFT) && !is_sel(tl.id) && !(in.mods & (WG_MOD_CTRL | WG_MOD_SHIFT))) select_only(tl.id);
            if (inside(tl.r, in.x, in.y) && (in.pressed & WG_BTN_RIGHT)) {
                if (!is_sel(tl.id)) select_only(tl.id);
                g.menu_target = tl.id;
                wg_menu_open(&c, menu_id(M_TILE));
            }
            if (hot) {
                char d[64];
                rack_describe(&r, k, d, sizeof d);
                wg_set_hint(&c, "%s  click: select (Ctrl adds, Shift a range), drag: move (Ctrl / Alt at the drop: copy), right click: menu", d);
            }
            wg_drag_source(&c, id, kDndRmTile, tl.id, nm);
            int from;
            if (wg_drop_target(&c, tl.r, kDndRmOut, &from) && from != tl.id) {
                g.link_from = from;
                g.link_to = tl.id;
                wg_menu_open(&c, menu_id(M_CONNECT));
            }
        }
    }

    // the modulation and the audio cables beyond the chains: dotted (modulation) or plain lines, bright for the selection
    auto link = [&](int from, int to, bool mod) {
        const gui_rect_t a = tile_of(from), b = tile_of(to);
        if (!a.w || !b.w) return;
        const bool lit = is_sel(from) || is_sel(to);
        const uint16_t col = mod ? (lit ? CANVAS_HEX(0xC79BFF) : wg_mix(t.bg, CANVAS_HEX(0xC79BFF), 110)) : (lit ? t.text : t.line);
        const int x0 = a.x + a.w / 2, y0 = a.y + a.h, x1 = b.x + b.w / 2, y1 = b.y + (b.y > a.y ? 0 : b.h);
        if (mod) dotted(c, x0, y0, x1, y1, col); else wg_line(&c, x0, y0, x1, y1, col);
        wg_fill(&c, gui_rect(x1 - 1, y1 - 1, 3, 3), col);
    };
    for (int i = 0; i < r.count; i++) if (r.slot[i].tgt_id && rack_can_target(static_cast<module_type_t>(r.slot[i].type))) link(r.slot[i].id, r.slot[i].tgt_id, true);
    for (int k = 0; k < r.n_cables; k++) link(r.cable[k].from, r.cable[k].to, r.cable[k].kind == CABLE_MOD);

    // the AMP (it ends rows 1 and 2) and the MIX (row M's start)
    auto node = [&](gui_rect_t nr, int sid, const char *name, const char *sub, const char *hint) {
        const int id = WG_ID(F_RM_TILE, sid);
        const bool was = c.active == id;
        wg_behavior(&c, id, nr, false);
        const bool sel = is_sel(sid);
        wg_fill(&c, nr, sel ? wg_mix(t.panel2, t.accent, 70) : (c.hot == id ? t.line : t.panel));
        wg_frame(&c, nr, sel ? t.accent : t.line);
        wg_text_center(&c, gui_rect(nr.x, nr.y + 4, nr.w, 10), name, t.accent, false);
        wg_text_center(&c, gui_rect(nr.x, nr.y + 16, nr.w, 8), sub, t.dim, true);
        if (was && (in.released & WG_BTN_LEFT) && inside(nr, in.x, in.y)) select_only(sid);
        if (c.hot == id) wg_set_hint(&c, "%s", hint);
    };
    node(g.amp, kAmp, "AMP", "env", "The amplitude envelope that ends rows 1 and 2 (per voice; shared after a Para point): click to edit");
    char mixsub[16];
    std::snprintf(mixsub, sizeof mixsub, "%d/%d", ctl_pct(r.br_lvl[0]), ctl_pct(r.br_lvl[1]));
    node(g.mix, kMix, "MIX", mixsub, "The branches' levels and pans into row M: click to edit");

    // a module dragged from the list, or a tile moved: where it would go
    const bool type_drag = wg_dragging(&c, kDndRmType), tile_drag = wg_dragging(&c, kDndRmTile);
    if ((type_drag || tile_drag) && inside(view, in.x, in.y)) {
        for (int row = 0; row < RACK_ROWS; row++) {
            if (!inside(g.lane[row], in.x, in.y)) continue;
            bool audio = true;
            if (type_drag) audio = rack_is_audio(static_cast<module_type_t>(c.dnd_value));
            else { const int k = slot_of(c.dnd_value); audio = k != RACK_NONE && rack_is_audio(static_cast<module_type_t>(r.slot[k].type)); }
            const int pos = insert_pos(row, in.x, audio);
            int mx = view.x + 6;
            for (const Tile &tl : g.tiles[row]) {
                const int k = slot_of(tl.id);
                if (k == pos) { mx = tl.r.x - 6; break; }
                mx = tl.r.x + tl.r.w + 4;
            }
            wg_fill(&c, gui_rect(mx, g.lane[row].y + 4, 2, kLaneH - 8), t.accent);
            int v;
            if (wg_drop_target(&c, g.lane[row], kDndRmType, &v)) { add_module(static_cast<module_type_t>(v), row, pos); wg_set_focus(&c, 0); }
            if (wg_drop_target(&c, g.lane[row], kDndRmTile, &v)) {
                if (!is_sel(v)) select_only(v);
                const int before = pos < r.count ? r.slot[pos].id : 0;
                if (in.mods & (WG_MOD_CTRL | WG_MOD_ALT)) { copy_sel(); paste(row, pos); }
                else if (move_sel(row, before)) message("Moved to %s", row_name(row));
            }
        }
    }

    // the zone being drawn
    if (g.band) {
        const int x0 = std::min(g.bx, in.x), y0 = std::min(g.by, in.y), x1 = std::max(g.bx, in.x), y1 = std::max(g.by, in.y);
        const gui_rect_t z = gui_rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
        wg_frame(&c, z, t.accent);
        if (!(in.buttons & WG_BTN_LEFT)) {
            g.band = false;
            if (z.w > 3 || z.h > 3)
                for (int row = 0; row < RACK_ROWS; row++)
                    for (const Tile &tl : g.tiles[row]) {
                        const bool hit = tl.r.x < z.x + z.w && z.x < tl.r.x + tl.r.w && tl.r.y < z.y + z.h && z.y < tl.r.y + tl.r.h;
                        if (hit && !is_sel(tl.id)) { if (!g.sel.empty() && g.sel[0] >= kAmp) g.sel.clear(); g.sel.push_back(tl.id); g.primary = tl.id; }
                    }
        }
    }
    if (max_scroll > 0) {
        const int bw = std::max(20, view.w * view.w / (widest + 1)), bx = view.x + (view.w - bw) * g.scroll / max_scroll;
        wg_fill(&c, gui_rect(bx, R.y + R.h - 3, bw, 2), t.line);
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
    KnobSpec k;
    if (g.menu_knob.kind == MACRO_MODULE) {
        const int s = slot_of(g.menu_knob.id);
        if (s == RACK_NONE) { wg_menu_close(&c); return; }
        k = module_knob(s, g.menu_knob.prm);
    } else if (g.menu_knob.kind == MACRO_GLOBAL) k = global_knob(static_cast<param_id_t>(g.menu_knob.prm));
    else if (g.menu_knob.kind == MACRO_MIX) k = mix_knob(g.menu_knob.id, false);
    else if (g.menu_knob.kind == kPanKind) k = mix_knob(g.menu_knob.id, true);
    else { wg_menu_close(&c); return; }
    char title[48];
    std::snprintf(title, sizeof title, "%s  %s", k.label, k.value);
    wg_menu_title(&c, m, title);
    if (wg_menu_item(&c, m, "Default", "Ctrl+click", true) && set_knob(k, k.def)) changed();
    if (wg_menu_item(&c, m, "Copy value", "Ctrl+C", true)) copy_value(k.label, k.value, k.v);
    float pv;
    if (wg_menu_item(&c, m, "Paste value", "Ctrl+V", true) && paste_value(pv) && set_knob(k, pv)) changed();
    if (k.t.kind == kPanKind) return;
    wg_menu_separator(&c, m);
    char lab[48];
    const mac_t &mc = S().ui.macro[g.macro_sel];
    const bool has = mac_find(&mc, &k.t) >= 0;
    std::snprintf(lab, sizeof lab, has ? "Remove from M%d" : "Drive with M%d (the selected macro)", g.macro_sel + 1);
    if (wg_menu_item(&c, m, lab, "", true)) assign_macro(g.macro_sel, k.t, has);
    for (int q = 0; q < SYNTH_UI_MACROS; q++) {
        if (q == g.macro_sel || mac_find(&S().ui.macro[q], &k.t) < 0) continue;
        std::snprintf(lab, sizeof lab, "Remove from M%d", q + 1);
        if (wg_menu_item(&c, m, lab, "", true)) assign_macro(q, k.t, true);
    }
    if (k.t.kind != MACRO_MODULE || k.slot < 0) return;
    const int p = mod_param_of(r, k.slot, k.index);
    if (p < 0) return;
    const module_type_t tt = static_cast<module_type_t>(r.slot[k.slot].type);
    wg_menu_separator(&c, m);
    std::snprintf(lab, sizeof lab, "MODULATE %s WITH", rack_param_long(tt, p));
    wg_menu_title(&c, m, lab);
    const int target_id = r.slot[k.slot].id;
    for (int i = 0; i < r.count; i++) {
        if (i == k.slot || !rack_can_target(static_cast<module_type_t>(r.slot[i].type)) || !rack_is_modulator(static_cast<module_type_t>(r.slot[i].type))) continue;
        char nm[16];
        rack_slot_name(&r, i, nm, sizeof nm);
        std::snprintf(lab, sizeof lab, "%s %s", nm, rack_type_name(static_cast<module_type_t>(r.slot[i].type)));
        if (wg_menu_item(&c, m, lab, "", rack_mod_can(&r, i, k.slot, nullptr, 0)) && rack_mod_connect(&r, i, rack_find(&r, target_id), p)) changed();
    }
    for (module_type_t nt : {MOD_LFO, MOD_ENV}) {
        std::snprintf(lab, sizeof lab, "A new %s", rack_type_name(nt));
        if (wg_menu_item(&c, m, lab, "", r.count < RACK_MAX)) {
            const int row = r.slot[k.slot].row;
            const int pos = insert_pos(row, 1 << 20, false);
            if (rack_insert_row(&r, pos, row, nt)) {
                const int mk = pos, tk = rack_find(&r, target_id);
                rack_mod_connect(&r, mk, tk, p);
                select_only(r.slot[mk].id);
                changed();
                message("A new %s modulates %s: its values below", rack_type_name(nt), rack_param_long(tt, p));
            }
        }
    }
}

// A line of text, with the y advanced.
void line(wg_ctx_t &c, gui_rect_t R, int &y, const char *s, uint16_t col) {
    if (y + 10 <= R.y + R.h) wg_text_small(&c, R.x + 6, y + 8, s, col);
    y += 10;
}

void draw_cables_of(wg_ctx_t &c, gui_rect_t R, int &y, int slot) {
    const wg_theme_t &t = c.theme;
    rack_t &r = RK();
    const int id = r.slot[slot].id;
    const module_type_t type = static_cast<module_type_t>(r.slot[slot].type);
    int row_i = 0;
    if (rack_can_target(type)) {                                // its first target: two steppers
        const int tk = slot_of(r.slot[slot].tgt_id);
        char tn[24] = "none", pn[24] = "--";
        if (tk != RACK_NONE) { rack_slot_name(&r, tk, tn, sizeof tn); std::snprintf(pn, sizeof pn, "%s", rack_param_long(static_cast<module_type_t>(r.slot[tk].type), r.slot[slot].tgt_param)); }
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
    for (int k = 0; k < r.n_cables; k++) {                      // its cables out: a level or a depth each, x removes
        const rack_cable_t &cb = r.cable[k];
        if (cb.from != id) continue;
        const int tk = slot_of(cb.to);
        if (tk == RACK_NONE) continue;
        if (y + 13 > R.y + R.h) { y += 14; continue; }
        char tn[16], lab[40], val[24];
        rack_slot_name(&r, tk, tn, sizeof tn);
        const module_type_t tt = static_cast<module_type_t>(r.slot[tk].type);
        if (cb.kind == CABLE_AUDIO) std::snprintf(lab, sizeof lab, "audio > %s", tn);
        else std::snprintf(lab, sizeof lab, "mod > %s %s", tn, rack_param_name(tt, cb.param));
        wg_text_small(&c, R.x + 6, y + 9, lab, cb.kind == CABLE_AUDIO ? t.text : CANVAS_HEX(0xC79BFF));
        rack_cable_format(&r, k, val, sizeof val);
        float v;
        const depth_unit_t *u = cb.kind == CABLE_MOD ? rack_depth_unit(tt, cb.param) : nullptr;
        if (u) v = (cb.amt - u->min) / std::max(1e-6f, u->max - u->min); else v = cb.amt;
        const float def = u ? (u->def - u->min) / std::max(1e-6f, u->max - u->min) : 1.f;
        if (wg_slider(&c, WG_ID(F_RM_INSP, 10 + row_i), gui_rect(R.x + 110, y, R.w - 140, 12), &v, def, val, 0)) {
            float a = u ? u->min + v * (u->max - u->min) : v;
            if (u && u->step > 0) a = u->min + std::round((a - u->min) / u->step) * u->step;
            r.cable[k].amt = u ? a : std::round(a * 100.f) / 100.f;
            changed();
        }
        if (wg_button(&c, WG_ID(F_RM_INSP, 50 + row_i), gui_rect(R.x + R.w - 26, y, 18, 12), "x", false)) { rack_cable_remove(&r, k); changed(); return; }
        row_i++;
        y += 14;
    }
    if (rack_is_audio(type) && !r.slot[slot].loose && y + 13 <= R.y + R.h) {   // its chain cable
        const int to = rack_chain_to(&r, slot);
        char tn[24] = "", lab[40];
        if (to >= 0) rack_slot_name(&r, to, tn, sizeof tn);
        std::snprintf(lab, sizeof lab, "chain > %s", r.slot[slot].cut ? "cut" : to >= 0 ? tn : (r.slot[slot].row == ROW_M ? "OUT" : "AMP"));
        wg_text_small(&c, R.x + 6, y + 9, lab, t.dim);
        float v = rack_chain_level(&r, slot);
        char val[16];
        std::snprintf(val, sizeof val, "%d%%", ctl_pct(v));
        if (!r.slot[slot].cut && wg_slider(&c, WG_ID(F_RM_INSP, 90), gui_rect(R.x + 110, y, R.w - 164, 12), &v, 1.f, val, 0)) { rack_set_chain_level(&r, slot, std::round(v * 100.f) / 100.f); changed(); }
        if (wg_button(&c, WG_ID(F_RM_INSP, 91), gui_rect(R.x + R.w - 50, y, 42, 12), r.slot[slot].cut ? "Join" : "Cut", r.slot[slot].cut)) {
            r.slot[slot].cut = r.slot[slot].cut ? 0 : 1;
            changed();
        }
        if (c.hot == WG_ID(F_RM_INSP, 91)) wg_set_hint(&c, "Its chain cable to the next module (or the AMP / the output): cut, the module then only feeds its cables");
        y += 14;
    }
}

void draw_inspector(wg_ctx_t &c, gui_rect_t R) {
    const wg_theme_t &t = c.theme;
    rack_t &r = RK();
    g.insp = R;
    wg_fill(&c, R, t.panel);
    int y = R.y + 4;
    std::vector<KnobSpec> ks;
    if (g.primary == kAmp) {
        wg_text(&c, R.x + 6, y + 9, "AMP  the amplitude envelope (rows 1 and 2)", t.accent);
        y += 14;
        for (param_id_t p : {P_AMP_A, P_AMP_D, P_AMP_S, P_AMP_R, P_AMP_HOLD, P_AMP_ACV, P_AMP_DCV, P_AMP_RCV}) ks.push_back(global_knob(p));
        knob_rows(c, R, y, ks, 0);
        return;
    }
    if (g.primary == kMix) {
        wg_text(&c, R.x + 6, y + 9, "MIX  the branches into row M", t.accent);
        y += 14;
        for (int b = 0; b < RACK_BRANCHES; b++) { ks.push_back(mix_knob(b, false)); ks.push_back(mix_knob(b, true)); }
        knob_rows(c, R, y, ks, 0);
        return;
    }
    const int k = slot_of(g.primary);
    if (k == RACK_NONE) {
        static const char *const help[] = {
            "Nothing selected. Drag a module from the list onto a row (or double click",
            "it), then click it: its values show here.",
            "",
            "MOUSE  click: select (Ctrl adds, Shift a range); drag: move (Ctrl / Alt at",
            "the drop: a copy); the square on a module's edge: drag a cable; right",
            "click: a menu (modules, rows, knobs, macros); wheel: turn a knob, scroll.",
            "KEYS   arrows: walk the modules; Alt+arrows: move them; Delete;",
            "Ctrl+C / X / V / D / A; Ctrl+Z / Y: undo / redo; Ctrl+R: random values",
            "(Ctrl+Shift+R: a variation); Ctrl+S / Ctrl+Shift+S: save / save as;",
            "Ctrl+N: new; Esc: nothing selected.",
            "MACROS drag the handle under a macro onto a value's knob, then the ring.",
        };
        for (const char *h : help) line(c, R, y, h, t.dim);
        char info[96];
        std::snprintf(info, sizeof info, "%d of %d modules, %d cables; the engine plays %d voice(s) now.", r.count, RACK_MAX, r.n_cables, rm::active_voices());
        y += 4;
        line(c, R, y, info, t.text);
        return;
    }
    const rack_slot_t &s = r.slot[k];
    const module_type_t type = static_cast<module_type_t>(s.type);
    char nm[16], head[64];
    rack_slot_name(&r, k, nm, sizeof nm);
    std::snprintf(head, sizeof head, "%s  %s", nm, rack_type_name(type));
    wg_text(&c, R.x + 6, y + 9, head, tile_color(t, type));
    int x = R.x + 12 + wg_text_w(&c, head, false);
    for (int row = 0; row < RACK_ROWS; row++) {                 // its row: three buttons
        const char *lab[3] = {"1", "2", "M"};
        if (wg_button(&c, WG_ID(F_RM_INSP, 100 + row), gui_rect(x, y, 16, 12), lab[row], s.row == row) && s.row != row) {
            if (rack_set_row(&r, k, row)) changed(); else message("%s cannot go to %s (its rules)", nm, row_name(row));
        }
        if (c.hot == WG_ID(F_RM_INSP, 100 + row)) wg_set_hint(&c, "Its row (Alt+Up / Down): 1 and 2 the branches, M the chain on their sum");
        x += 18;
    }
    x += 6;
    if (rack_can_para(&r, k)) {
        if (wg_button(&c, WG_ID(F_RM_INSP, 110), gui_rect(x, y, 36, 12), "Para", s.para)) {
            if (rack_set_para(&r, k, !s.para)) changed(); else message("Para refused: a per-voice module follows it in %s", row_name(s.row));
        }
        if (c.hot == WG_ID(F_RM_INSP, 110)) wg_set_hint(&c, "Para: from here on its row runs once, on the sum of the voices (paraphonic)");
        x += 40;
    }
    wg_text_small(&c, x + 2, y + 9, rack_slot_is_shared(&r, k) ? "runs once (shared)" : "runs per voice", t.dim);
    y += 16;
    for (int i = 0; i < rack_mparam_count(type); i++) if (rm::module_value_shown(r, k, i)) ks.push_back(module_knob(k, i));
    y = knob_rows(c, R, y, ks, 0);
    y += 2;
    draw_cables_of(c, R, y, k);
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
    if (wg_menu_item(&c, m, "To 50 %", "", true)) { rm::macro_turn(S(), g.macro_sel, 0.5f); changed(); }
    for (int j = 0; j < SYNTH_UI_MACROS; j++) {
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
    for (int m = 0; m < SYNTH_UI_MACROS; m++) {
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
        if (res & WG_CHANGED) { rm::macro_turn(S(), m, pos); changed(); }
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
    int y = R.y + 26 + 4 * 64 - 6;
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

void walk(int dx, int dy) {
    int row = 0, at = -1;
    for (int r0 = 0; r0 < RACK_ROWS; r0++) {
        const std::vector<int> ids = row_ids(r0);
        for (size_t i = 0; i < ids.size(); i++) if (ids[i] == g.primary) { row = r0; at = static_cast<int>(i); }
    }
    if (at < 0) {                                           // nothing: the first module there is
        for (int r0 = 0; r0 < RACK_ROWS; r0++) { const std::vector<int> ids = row_ids(r0); if (!ids.empty()) { select_only(ids[0]); return; } }
        return;
    }
    if (dy) {
        for (int r0 = row + dy; r0 >= 0 && r0 < RACK_ROWS; r0 += dy) {
            const std::vector<int> ids = row_ids(r0);
            if (ids.empty()) continue;
            select_only(ids[static_cast<size_t>(std::min(at, static_cast<int>(ids.size()) - 1))]);
            return;
        }
        return;
    }
    const std::vector<int> ids = row_ids(row);
    const int n = at + dx;
    if (n >= 0 && n < static_cast<int>(ids.size())) select_only(ids[static_cast<size_t>(n)]);
}

void nudge(int dx, int dy) {                                // Alt + arrows: the selection one place along its row, or to the next row
    const int k = slot_of(g.primary);
    if (k == RACK_NONE) return;
    const int row = RK().slot[k].row;
    if (dy) {
        const int to = row + dy;
        if (to < 0 || to >= RACK_ROWS) return;
        if (move_sel(to, 0)) message("Moved to %s", row_name(to));
        return;
    }
    const std::vector<int> ids = row_ids(row);
    const int at = static_cast<int>(std::find(ids.begin(), ids.end(), g.primary) - ids.begin());
    int before;
    if (dx < 0) { if (at == 0) return; before = ids[static_cast<size_t>(at - 1)]; }
    else { if (at + 1 >= static_cast<int>(ids.size())) return; before = at + 2 < static_cast<int>(ids.size()) ? ids[static_cast<size_t>(at + 2)] : 0; }
    move_sel(row, before);
}

void keys(wg_ctx_t &c) {
    const wg_input_t &in = *c.in;
    if (st.editing || c.focus != 0) return;
    const bool ctrl = in.mods & WG_MOD_CTRL, alt = in.mods & WG_MOD_ALT, shift = in.mods & WG_MOD_SHIFT;
    if (ctrl && !g.over_knob) {
        if (wg_key_pressed(&in, 'c')) copy_sel();
        if (wg_key_pressed(&in, 'x')) { copy_sel(); delete_sel(); }
        if (wg_key_pressed(&in, 'v')) paste_here();
        if (wg_key_pressed(&in, 'd')) { copy_sel(); paste_here(); }
    }
    if (ctrl && wg_key_pressed(&in, 'a')) select_all();
    if (ctrl && wg_key_pressed(&in, 'r')) {
        rm::randomize(RK(), sel_slots(), shift ? 0.15f : 1.f, g.seed++ * 2654435761u);
        changed();
        message(shift ? "A variation of %s (Ctrl+Z: back)" : "Random values for %s (Ctrl+Z: back)", sel_slots().empty() ? "every module" : "the selection");
    }
    if (wg_key_pressed(&in, WG_KEY_DELETE) || wg_key_pressed(&in, WG_KEY_BACKSPACE)) delete_sel();
    if (wg_key_pressed(&in, WG_KEY_ESC)) select_none();
    const int dx = wg_key_pressed(&in, WG_KEY_RIGHT) - wg_key_pressed(&in, WG_KEY_LEFT);
    const int dy = wg_key_pressed(&in, WG_KEY_DOWN) - wg_key_pressed(&in, WG_KEY_UP);
    if (dx || dy) { if (alt) nudge(dx, dy); else walk(dx, dy); }
    if (wg_key_pressed(&in, WG_KEY_HOME)) { g.scroll = 0; }
}
}  // namespace

/* ---------------- the commands ---------------- */

void ritual_new() {
    rm::init_sound(rm::sound());
    std::snprintf(rm::preset_name, sizeof rm::preset_name, "Init");
    rm::preset_dirty = true;
    select_none();
    rm::reload();
    message("A new sound: one oscillator into a filter (Ctrl+Z: back)");
}

void ritual_save() {
    std::string where;
    message(rm::save(rm::preset_name, where) ? "Saved %s" : "Could not save: %s", where.c_str());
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
    case 2: return index >= 0 && index < SYNTH_UI_MACROS ? g.handle_r[index] : gui_rect(0, 0, 0, 0);
    case 3: return index >= 0 && index < MOD_TYPE_COUNT ? g.pal_r[index] : gui_rect(0, 0, 0, 0);
    case 4: return index >= 0 && index < RACK_ROWS ? g.lane[index] : gui_rect(0, 0, 0, 0);
    case 5: return index == kAmp ? g.amp : g.mix;
    default: return gui_rect(0, 0, 0, 0);
    }
}
const std::vector<int> &ritual_selection() { return g.sel; }
int ritual_macro_selected() { return g.macro_sel; }

void draw_ritual(wg_ctx_t &c, gui_rect_t area) {
    tidy_sel();
    g.over_knob = false;
    g.knob_r.clear();
    for (gui_rect_t &r : g.pal_r) r = gui_rect(0, 0, 0, 0);
    const gui_rect_t left = gui_rect(area.x, area.y, kLeftW, area.h);
    const gui_rect_t right = gui_rect(area.x + area.w - kMacW, area.y, kMacW, area.h);
    const gui_rect_t mid = gui_rect(left.x + left.w + 2, area.y, area.w - kLeftW - kMacW - 4, area.h);
    wg_fill(&c, left, c.theme.panel);
    draw_general(c, gui_rect(mid.x, mid.y, mid.w, kGenH));
    draw_rack(c, gui_rect(mid.x, mid.y + kGenH + 2, mid.w, RACK_ROWS * kLaneH));
    const int iy = mid.y + kGenH + 4 + RACK_ROWS * kLaneH;
    draw_inspector(c, gui_rect(mid.x, iy, mid.w, mid.y + mid.h - iy));
    draw_palette(c, gui_rect(left.x, left.y, left.w, left.h - kFileH));
    draw_file(c, left);
    draw_macros(c, right);
    keys(c);
    tile_menu(c);
    lane_menu(c);
    connect_menu(c);
    knob_menu(c);
    macro_menu(c);
}

}  // namespace studio
