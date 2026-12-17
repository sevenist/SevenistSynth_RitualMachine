#ifdef PLATFORM_SIM
// The Ritual Machine in the studio (rm_host.h).
#include "rm_host.h"
#include "scope.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <random>
#include "boards/desktop/sim_card.h"
#include "control/param.h"
#include "core/card_layout.h"
#include "core/curves.h"
#include "platform/engine/engine_synth.h"

extern "C" {
int sim_samples_init(void);                         // the Ritual Machine's sample_sim.cpp
void sim_samples_shutdown(void);
void sim_samples_pump(void);
}

namespace studio::rm {

namespace fs = std::filesystem;

namespace {
Sound g_sound;
void *g_fast = nullptr, *g_bulk = nullptr;
std::atomic<bool> g_ready{false};
uint32_t g_sent_hash = 0;
bool g_sent = false;
std::string g_card;                                 // the simulator's card: .../sdcard/
bool g_held[128];
constexpr size_t kFastBytes = 6u << 20, kBulkBytes = 6u << 20;   // (as the Ritual Machine's simulator: audio_sim.c)

bool read_file(const fs::path &p, std::string &out) {
    FILE *f = std::fopen(p.string().c_str(), "rb");
    if (!f) return false;
    char buf[4096];
    size_t n;
    out.clear();
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    std::fclose(f);
    return true;
}

bool write_file(const fs::path &p, const std::string &text) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    FILE *f = std::fopen(p.string().c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    return std::fclose(f) == 0 && ok;
}

bool module_continuous(const rack_slot_t &s, int i) {           // as the board's knobs drive it (ui_input.c module_continuous)
    const module_type_t t = static_cast<module_type_t>(s.type);
    return rack_mparam_is_continuous(t, i) && i != rack_depth_index(t) && !(t == MOD_SAMPLER && i == MP_SM_SLICE);
}
bool is_depth(const rack_slot_t &s, int i) { return i == rack_depth_index(static_cast<module_type_t>(s.type)); }
const depth_unit_t *depth_unit(const rack_t &r, const rack_slot_t &s) {
    const int t = s.tgt_id ? rack_target(&r, s.tgt_id) : RACK_NONE;
    return t == RACK_NONE ? nullptr : t == RACK_VOICE ? rack_target_unit(&r, s.tgt_id, s.tgt_param) : rack_depth_unit(static_cast<module_type_t>(r.slot[t].type), s.tgt_param);
}
}  // namespace

Sound &sound() { return g_sound; }
char preset_name[PRESET_NAME_MAX] = "Init";
bool preset_dirty = false;
std::string card_drive;

/* ---------------- the engine ---------------- */

bool init(const std::string &rm_dir) {
    g_card = fs::path(rm_dir + "sdcard/").lexically_normal().generic_string();
    sim_card_set_root(g_card.c_str());
    card_layout_apply();                            // the card's folders (system/samples ...), before anything looks at the card
    init_sound(g_sound);
    g_fast = std::malloc(kFastBytes);
    g_bulk = std::malloc(kBulkBytes);
    if (!g_fast || !g_bulk || engine_synth_init(g_fast, kFastBytes, g_bulk, kBulkBytes) != 0) return false;
    sim_samples_init();
    g_ready = true;
    reload();
    return true;
}

void shutdown() {
    if (!g_ready) return;
    g_ready = false;
    sim_samples_shutdown();
    engine_synth_shutdown();
    std::free(g_fast);
    std::free(g_bulk);
    g_fast = g_bulk = nullptr;
}

bool ready() { return g_ready; }

void render(int16_t *stereo, int frames) {
    if (g_ready) engine_synth_render(stereo, frames);
    else std::memset(stereo, 0, sizeof(int16_t) * 2 * static_cast<size_t>(frames));
    scope::push(stereo, frames);                            // (the RITUAL tab's oscilloscope and waveform viewer)
}

void update() {
    if (!g_ready) return;
    const uint32_t h = patch_hash(&g_sound.rack, &g_sound.params, &g_sound.ui);
    if (!g_sent || h != g_sent_hash) {
        engine_synth_set_params(&g_sound.rack, &g_sound.params);
        g_sent = true;
        g_sent_hash = h;
    }
    engine_synth_housekeeping();
}

// (as on the board: the motion sequencers follow the step sequencer, here an empty pattern of 16 steps of a 16th)
void run_clock() {
    static seq_t q;
    seq_init(&q);
    for (seq_step_t &s : q.step) seq_step_clear(&s);
    q.running = true;
    engine_synth_seq_set(&q);
    engine_synth_set_clock(110, 1);
}

void pump_samples() { if (g_ready) sim_samples_pump(); }

void reload() {
    if (!g_ready) return;
    engine_synth_build_patch(&g_sound.rack, &g_sound.params);
    g_sent = true;
    g_sent_hash = patch_hash(&g_sound.rack, &g_sound.params, &g_sound.ui);
}

void note_on(int note) {
    if (!g_ready || note < 0 || note > 127) return;
    if (g_held[note]) engine_synth_note_off(note);
    engine_synth_note_on(note);
    g_held[note] = true;
}

void note_off(int note) {
    if (!g_ready || note < 0 || note > 127 || !g_held[note]) return;
    engine_synth_note_off(note);
    g_held[note] = false;
}

void all_notes_off() { for (int n = 0; n < 128; n++) note_off(n); }
int active_voices() { return g_ready ? engine_synth_active_voices() : 0; }

/* ---------------- the sound as text ---------------- */

std::string to_text(const Sound &s) {
    static char buf[16384];                         // (the board's settings buffer is 4 KB: a preset that long would not fit there)
    const int n = patch_to_text(&s.rack, &s.params, &s.ui, false, nullptr, false, buf, sizeof buf);
    return n < 0 ? std::string() : std::string(buf, static_cast<size_t>(n));
}

bool from_text(Sound &s, const char *text) {
    static Sound tmp;                               // (read into a copy: a text that is not a preset changes nothing)
    tmp = s;
    std::string t = text;                           // (patch_from_text reads a text it may cut into lines)
    if (!patch_from_text(&tmp.rack, &tmp.params, &tmp.ui, nullptr, nullptr, t.data())) return false;
    s = tmp;
    return true;
}

void init_sound(Sound &s, int type) {
    const synth_config_t keep = s.rack.cfg;
    const bool had = s.rack.cfg.voices != 0;
    if (type != SYNTH_MODULAR) rack_init_engine(&s.rack, static_cast<synth_type_t>(type));
    else {
        rack_clear(&s.rack);
        rack_add(&s.rack, MOD_OSC);                             // one oscillator into a filter, the amp (a Gain an envelope opens), OUT
        rack_append(&s.rack, MOD_FILTER);
        rack_append_amp(&s.rack);
    }
    s.rack.cfg.voices = 6;                                      // (Strings has a count of its own)
    if (had) s.rack.cfg.volume = keep.volume;                   // (the machine's setting, not the sound's)
    s.rack.cfg.mono = 0;                                        // (the machine's too: it starts in mono for its one speaker; here the pans are heard)
    synth_params_default(&s.params);
    std::memset(static_cast<void *>(&s.ui), 0, sizeof s.ui);   // (the board's UI state: zero is its start)
    for (int k = 0; k < SYNTH_UI_MACROS; k++) { s.ui.macro[k].color = synth_ui_macro_default_color(k); s.ui.macro[k].pos = 0.5f; }
}

void set_type(int type) {
    struct Kept { bool has, dirty; char name[PRESET_NAME_MAX]; Sound s; };
    static Kept kept[SYNTH_TYPE_COUNT];
    const int now = g_sound.rack.cfg.type;
    if (type == now || type < 0 || type >= SYNTH_TYPE_COUNT) return;
    Kept &from = kept[now], &to = kept[type];
    from.has = true;
    from.dirty = preset_dirty;
    std::snprintf(from.name, sizeof from.name, "%s", preset_name);
    from.s = g_sound;
    if (to.has) {
        to.s.rack.cfg.volume = g_sound.rack.cfg.volume;         // (the machine's setting)
        g_sound = to.s;
        std::snprintf(preset_name, sizeof preset_name, "%s", to.name);
        preset_dirty = to.dirty;
    } else {
        init_sound(g_sound, type);
        std::snprintf(preset_name, sizeof preset_name, "Init");
        preset_dirty = true;
    }
    reload();
}

/* ---------------- presets ---------------- */

std::string sim_card_dir() { return g_card; }

// The tab asks for the drives and the presets every frame: they are read again every 2 s, the presets also after a save or another card.
namespace {
using Clock = std::chrono::steady_clock;
bool stale(Clock::time_point &at) {
    const Clock::time_point now = Clock::now();
    if (at != Clock::time_point{} && now - at < std::chrono::seconds(2)) return false;
    at = now;
    return true;
}
Clock::time_point g_drives_at, g_presets_at;
}  // namespace

std::vector<std::string> card_drives() {
    static std::vector<std::string> out;
    if (!stale(g_drives_at)) return out;
    out.clear();
    for (char d = 'D'; d <= 'Z'; d++) {
        const std::string root = std::string(1, d) + ":/";
        std::error_code ec;
        if (fs::is_directory(root + "system/config", ec)) out.push_back(root);
    }
    return out;
}

namespace {
void list_presets(const fs::path &dir, std::vector<std::string> &out) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return;
    for (fs::recursive_directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec) || it->path().extension() != PRESET_EXT) continue;
        std::string rel = it->path().lexically_relative(dir).generic_string();      // (fs::relative asks the disk about every folder on the way)
        rel.resize(rel.size() - std::strlen(PRESET_EXT));
        if (rel.size() < PRESET_NAME_MAX) out.push_back(rel);
    }
}
fs::path preset_path(const std::string &card_root, const char *name) { return fs::path(card_root) / "presets" / (std::string(name) + PRESET_EXT); }
bool less_nocase(const std::string &a, const std::string &b) {
    return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) { return std::tolower(static_cast<unsigned char>(x)) < std::tolower(static_cast<unsigned char>(y)); });
}
}  // namespace

std::vector<PresetName> preset_names() {
    static std::vector<PresetName> out;
    static std::string of_card;
    if (of_card != card_drive) { of_card = card_drive; g_presets_at = {}; }
    if (!stale(g_presets_at)) return out;
    out.clear();
    std::vector<std::string> sim, card;
    list_presets(fs::path(g_card) / "presets", sim);
    if (!card_drive.empty()) list_presets(fs::path(card_drive) / "presets", card);
    for (const std::string &n : sim) out.push_back({n, false});
    for (const std::string &n : card) if (std::find(sim.begin(), sim.end(), n) == sim.end()) out.push_back({n, true});
    std::sort(out.begin(), out.end(), [](const PresetName &a, const PresetName &b) { return less_nocase(a.name, b.name); });
    return out;
}

bool save(const char *name, std::string &where) {
    const std::string text = to_text(g_sound);
    if (text.empty()) { where = "the preset does not fit in a file"; return false; }
    const fs::path a = preset_path(g_card, name);
    bool ok = write_file(a, text);
    g_presets_at = {};                                      // (the list: read again)
    where = a.lexically_normal().generic_string();
    if (ok && !card_drive.empty()) {
        const fs::path b = preset_path(card_drive, name);
        if (write_file(b, text)) where += " and " + b.generic_string();
        else { where += ", NOT on the card " + card_drive; ok = false; }
    }
    if (ok) { std::snprintf(preset_name, sizeof preset_name, "%s", name); preset_dirty = false; }
    return ok;
}

bool load(const char *name, std::string &where) {
    fs::path p = preset_path(g_card, name);
    std::string text;
    if (!read_file(p, text) && !(card_drive.size() && read_file(p = preset_path(card_drive, name), text))) { where = p.generic_string(); return false; }
    where = p.lexically_normal().generic_string();
    static Sound fresh;
    fresh = g_sound;
    init_sound(fresh);                              // (a line the file lacks keeps its default, not the sound before)
    if (!from_text(fresh, text.c_str())) return false;
    g_sound = fresh;
    std::snprintf(preset_name, sizeof preset_name, "%s", name);
    preset_dirty = false;
    reload();
    return true;
}

/* ---------------- values ---------------- */

bool module_value_shown(const rack_t &r, int slot, int i) {
    const rack_slot_t &s = r.slot[slot];
    if (i < 0 || i >= rack_mparam_count(static_cast<module_type_t>(s.type))) return false;
    return !((s.type == MOD_SAMPLER && i == MP_SM_FILE) || (s.type == MOD_MSEQ && i == MP_MS_POOL));
}

const char *module_label(const rack_t &r, int slot, int i) { return rack_slot_mparam_label(&r.slot[slot], i); }

int module_steps(const rack_t &r, int slot, int i) {
    const rack_slot_t &s = r.slot[slot];
    if (is_depth(s, i)) {
        const depth_unit_t *u = depth_unit(r, s);
        return u && u->step > 0 ? static_cast<int>(std::lround((u->max - u->min) / u->step)) + 1 : 0;
    }
    if (rack_mparam_is_continuous(static_cast<module_type_t>(s.type), i) && module_continuous(s, i)) return 0;
    const param_desc_t *d = rack_mparam_desc(static_cast<module_type_t>(s.type), i);
    return d ? std::max(2, static_cast<int>(std::lround(d->max - d->min)) + 1) : 0;
}

float module_norm(const rack_t &r, int slot, int i) {
    const rack_slot_t &s = r.slot[slot];
    if (is_depth(s, i)) return depth_unit(r, s) ? rack_depth_norm(&r, slot) : 0.f;
    if (module_continuous(s, i)) return rack_mparam_norm(&s, i);
    const param_desc_t *d = rack_mparam_desc(static_cast<module_type_t>(s.type), i);
    if (!d || d->max <= d->min) return 0.f;
    return std::clamp((s.v[i] - d->min) / (d->max - d->min), 0.f, 1.f);
}

bool set_module_norm(rack_t &r, int slot, int i, float n) {
    rack_slot_t &s = r.slot[slot];
    n = std::clamp(n, 0.f, 1.f);
    if (is_depth(s, i)) {
        const depth_unit_t *u = depth_unit(r, s);
        if (!u) return false;
        float v = u->min + n * (u->max - u->min);
        if (u->step > 0) v = u->min + std::round((v - u->min) / u->step) * u->step;
        if (v == s.v[i]) return false;
        s.v[i] = v;
        return true;
    }
    if (module_continuous(s, i)) return rack_mparam_set_norm(&s, i, n);
    const param_desc_t *d = rack_mparam_desc(static_cast<module_type_t>(s.type), i);
    if (!d) return false;
    const float v = d->min + std::round(n * (d->max - d->min));
    if (v == s.v[i]) return false;
    s.v[i] = v;
    return true;
}

float module_default_norm(const rack_t &r, int slot, int i) {
    static rack_t tmp;
    tmp = r;
    rack_mparam_reset(&tmp.slot[slot], i);
    if (is_depth(tmp.slot[slot], i)) {
        const depth_unit_t *u = depth_unit(tmp, tmp.slot[slot]);
        if (u) tmp.slot[slot].v[i] = u->def;
    }
    return module_norm(tmp, slot, i);
}

void module_format(const rack_t &r, int slot, int i, char *out, int n) {
    if (is_depth(r.slot[slot], i)) rack_depth_format(&r, slot, out, n);
    else rack_mparam_format(&r.slot[slot], i, out, n);
}

/* ---------------- macros ---------------- */

float target_norm(const Sound &s, const ctl_target_t &t) {
    switch (t.kind) {
    case MACRO_MODULE: { const int k = rack_find(&s.rack, t.id); return k == RACK_NONE ? -1.f : module_norm(s.rack, k, t.prm); }
    case MACRO_GLOBAL: return t.prm < P_COUNT ? param_norm(&s.params, static_cast<param_id_t>(t.prm)) : -1.f;
    case MACRO_FM: return dx7_value_valid(t.id, t.prm) ? dx7_value_get(&s.rack.cfg.fm, t.id, t.prm) : -1.f;
    case MAC_KIND_MACRO: return t.prm < SYNTH_UI_SOUND_MACROS ? s.ui.macro[t.prm].pos : -1.f;
    default: return -1.f;
    }
}

namespace {
bool dest_set(void *ctx, const ctl_target_t *t, float v) { return set_target_norm(*static_cast<Sound *>(ctx), *t, v); }
}

bool set_target_norm(Sound &s, const ctl_target_t &t, float v) {
    v = std::clamp(v, 0.f, 1.f);
    switch (t.kind) {
    case MACRO_MODULE: { const int k = rack_find(&s.rack, t.id); if (k == RACK_NONE) return false; set_module_norm(s.rack, k, t.prm, v); return true; }
    case MACRO_GLOBAL: return t.prm < P_COUNT && (param_set_norm(&s.params, static_cast<param_id_t>(t.prm), v), true);
    case MACRO_FM: return dx7_value_valid(t.id, t.prm) && (dx7_value_set(&s.rack.cfg.fm, t.id, t.prm, v), true);
    default: return false;
    }
}

int target_steps(const Sound &s, const ctl_target_t &t) {
    switch (t.kind) {
    case MACRO_MODULE: { const int k = rack_find(&s.rack, t.id); return k == RACK_NONE ? 0 : module_steps(s.rack, k, t.prm); }
    case MACRO_GLOBAL: return t.prm < P_COUNT ? param_steps(static_cast<param_id_t>(t.prm)) : 0;
    case MACRO_FM:                                              // (Fine: every 0.005; a fixed frequency: continuous)
        if (t.id < DX7_OPS && (t.prm == DXV_FINE || t.prm == DXV_FIXED)) return t.prm == DXV_FINE ? 201 : 0;
        return dx7_value_steps(t.id, t.prm) + 1;
    default: return 0;
    }
}

void target_format(const Sound &s, const ctl_target_t &t, char *out, int n) {
    const int k = t.kind == MACRO_MODULE ? rack_find(&s.rack, t.id) : RACK_NONE;
    if (k != RACK_NONE) module_format(s.rack, k, t.prm, out, n);
    else if (t.kind == MACRO_GLOBAL && t.prm < P_COUNT) param_format(&s.params, static_cast<param_id_t>(t.prm), out, static_cast<size_t>(n));
    else if (t.kind == MACRO_FM) dx7_value_format(&s.rack.cfg.fm, t.id, t.prm, out, static_cast<size_t>(n));
    else std::snprintf(out, static_cast<size_t>(n), "--");
}

const char *target_label(const Sound &s, const ctl_target_t &t) {
    const int k = t.kind == MACRO_MODULE ? rack_find(&s.rack, t.id) : RACK_NONE;
    if (k != RACK_NONE) return module_label(s.rack, k, t.prm);
    return t.kind == MACRO_GLOBAL && t.prm < P_COUNT ? param_label(static_cast<param_id_t>(t.prm)) : t.kind == MACRO_FM ? dx7_value_label(t.id, t.prm) : "--";
}

void macro_turn(Sound &s, int k, float pos) {
    if (k < 0 || k >= SYNTH_UI_SOUND_MACROS) return;
    mac_apply(s.ui.macro, curves_bank(), k, std::clamp(pos, 0.f, 1.f), dest_set, &s);
    s.ui.macro[k].pos = std::clamp(pos, 0.f, 1.f);
}

void target_name(const Sound &s, const ctl_target_t &t, char *out, int n) {
    switch (t.kind) {
    case MACRO_MODULE: {
        const int k = rack_find(&s.rack, t.id);
        if (k == RACK_NONE) { std::snprintf(out, static_cast<size_t>(n), "(module %d gone)", t.id); return; }
        char nm[16];
        rack_slot_name(&s.rack, k, nm, sizeof nm);
        std::snprintf(out, static_cast<size_t>(n), "%s %s", nm, rack_slot_mparam_label(&s.rack.slot[k], t.prm));
        return;
    }
    case MACRO_GLOBAL: std::snprintf(out, static_cast<size_t>(n), "%s", param_label(static_cast<param_id_t>(t.prm))); return;
    case MAC_KIND_MACRO: std::snprintf(out, static_cast<size_t>(n), "> M%d", t.prm + 1); return;
    case MACRO_SEQ: std::snprintf(out, static_cast<size_t>(n), "SEQ %d (board)", t.prm); return;
    case MACRO_CFG: std::snprintf(out, static_cast<size_t>(n), "%s (board)", synth_config_label(static_cast<cfg_param_id_t>(t.prm))); return;
    case MACRO_FM:
        if (t.id == DX7_GLOBAL_OP) std::snprintf(out, static_cast<size_t>(n), "FM %s", dx7_value_label(t.id, t.prm));
        else std::snprintf(out, static_cast<size_t>(n), "OP%d %s", t.id + 1, dx7_value_label(t.id, t.prm));
        return;
    default: std::snprintf(out, static_cast<size_t>(n), "--"); return;
    }
}

/* ---------------- randomize ---------------- */

void randomize(rack_t &r, const std::vector<int> &slots, float amount, uint32_t seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> u(0.f, 1.f);
    std::vector<int> all = slots;
    if (all.empty()) for (int i = 0; i < r.count; i++) all.push_back(i);
    for (int slot : all) {
        if (slot < 0 || slot >= r.count) continue;
        const rack_slot_t &s = r.slot[slot];
        for (int i = 0; i < rack_mparam_count(static_cast<module_type_t>(s.type)); i++) {
            if (!module_value_shown(r, slot, i)) continue;
            if (s.type == MOD_OSC && i == MP_OC_MUTE) continue;            // (a silent oscillator is no sound to try)
            if (is_depth(s, i) && !depth_unit(r, s)) continue;
            const float now = module_norm(r, slot, i);
            const float n = amount >= 1.f ? u(rng) : now + (u(rng) * 2.f - 1.f) * amount;
            set_module_norm(r, slot, i, n);
        }
    }
}

}  // namespace studio::rm
#endif  // PLATFORM_SIM
