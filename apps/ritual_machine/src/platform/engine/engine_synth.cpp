#if defined(PLATFORM_SIM) || defined(ARDUINO_ARCH_ESP32)
#include "platform/engine/engine_synth.h"
#include "platform/engine/rack_cost.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
#if defined(ARDUINO_ARCH_ESP32)
#include <esp_heap_caps.h>
#endif
#include <thread>
#include "engine/core/host.h"
#include "engine/modules/builtin.h"
#include "engine/modules/dx7_voice.h"
#include "engine/modules/fx_modules.h"
#include "engine/modules/fx2_modules.h"
#include "engine/modules/motion_seq.h"
#include <cmath>
#include "engine/modules/mi_osc.h"
#include "engine/modules/osc_engines.h"
#include "engine/modules/sampler_modules.h"
#include "engine/modules/para_modules.h"
#include "engine/modules/strings_modules.h"
#include "engine/sampler/sample_bank.h"
#include "engine/modules/synth_modules.h"
#include "platform/engine/rack_graph.h"
#include "platform/engine/sample_catalog.h"
extern "C" {
#include "core/keyboard.h"
}

using namespace sc;

namespace {

// One T made where the control data goes: PSRAM on the ESP32 (internal RAM if there is none), the heap elsewhere; never freed. For what the
// audio thread reads at a note-on at most, not block by block: the sample bank's bookkeeping (21.5 KB) and the catalog (6.4 KB) leave
// internal RAM to the audio's fast heap (2026-11-19). Made at their first use (Synth::bank, cat), not with s_synth: the Arduino core adds
// the PSRAM to the heap after the static constructors (made there, they landed in internal RAM: measured).
template <typename T> T &made_outside() {
#if defined(ARDUINO_ARCH_ESP32)
    void *p = heap_caps_aligned_alloc(alignof(T), sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = heap_caps_aligned_alloc(alignof(T), sizeof(T), MALLOC_CAP_8BIT);
#else
    void *p = std::malloc(sizeof(T));
#endif
    if (!p) std::abort();
    return *new (p) T();
}

struct Catalog { audio_sample_info_t at[AUDIO_SAMPLES_MAX]; };

struct Synth {
    EngineHost host;                          // the heaps, the engine, the hand-out of its blocks (engine/core/host.h)
    Engine &eng = host.engine;
    RackGraph *last = nullptr, *cur = nullptr;   // the graph loaded and the one being built: control data, 6.4 KB each, in the bulk heap (engine_synth_init)
    bool have_last = false;
    bool pads_have_last = false;              // `last` holds the pads graph (the Pads section; have_last stays false: the synth's is gone)
    bool (*importer)(int) = nullptr;
    SampleBank &bank() { static SampleBank &b = made_outside<SampleBank>(); return b; }
    bool bank_on = false;
    audio_sample_info_t *cat() { static audio_sample_info_t *const c = made_outside<Catalog>().at; return c; }
    int cat_n = 0;
    int16_t slot_of[AUDIO_SAMPLES_MAX];       // catalog index -> bank slot (-1 = not loaded; samples stay loaded once used)
    std::mutex mx;                            // control calls (build, params, catalog) vs the loader thread; never taken by the audio thread
    int clk_bpm = 110, clk_run = 0;           // the machine clock as last set
    SeqSetup seq_setup;                       // the step sequencer as the engine has it (seq_sent: all of it was sent once)
    SeqStep seq_step[kSeqSteps];
    bool seq_sent = false;
    uint32_t seq_taken_seen = 0;              // Engine::seq_taken() as last looked at
    SeqSetup sseq_setup;                      // the sample sequencer as the engine has it
    SeqStep sseq_step[kSeqSteps];
    bool sseq_sent = false;
    bool pseq_sent = false;                   // the pads' sequencer: the pattern (its hash) and the run state the engine has
    uint32_t pseq_hash = 0, pseq_taken_seen = 0;
    uint64_t pads_flip = 0;                   // ... and the hand's turns of the song's mutes the pads player has
    int pseq_run = 0;
    bool click = false;                       // the metronome (the transport's click)
    NoteFxSetup last_nfx;                     // the note stage as the engine has it (nfx_sent: it was sent once since the graph was loaded)
    bool nfx_sent = false;
    int last_nv = 0, last_glide = 0, last_legato = 0;      // voice count / note handling of the loaded graph (a different count is a rebuild)
    bool last_mono = false;
    int last_copies = 1;
    bool pads_mode = false;                   // the pads player is loaded instead of the synth (engine_synth_pads_build)
    uint16_t pads_punch = 0;                  // the FX modules switched out (engine_synth_pads_punch)
    int32_t pad_events = 0;                   // the counter of the pad events (sampler_modules.h: (n << 8) | pad)
    RackTrack track{};                        // the backtrack (engine_synth_track)
    size_t resident_bytes = 0;                // pad samples kept whole in memory (kPadResidentBudget)
    bool retire[AUDIO_SAMPLES_MAX] = {};      // the entry was removed while its sample was loaded: retire_samples unloads it
    uint32_t retire_blk[AUDIO_SAMPLES_MAX] = {};   // ... the engine block it was removed in
    int retire_n = 0;
    bool gc_due = false;                      // a graph was loaded: free the old one once the audio thread has switched
};

Synth s_synth;
bool ready() { return s_synth.host.ready(); }      // the engine runs: from engine_synth_init on, until engine_synth_shutdown

// Converts the pending .wav / .mp3 files the rack uses (outside the lock: the importer updates the catalog through engine_synth_catalog_set).
void prepare_samples(const rack_t &rack) {
    Synth &s = s_synth;
    if (!s.importer) return;
    for (int i = 0; i < rack.count; i++) {
        if (rack.slot[i].type != MOD_SAMPLER) continue;
        const int f = static_cast<int>(rack.slot[i].v[MP_SM_FILE]) - 1;
        bool pending = false;
        {
            std::lock_guard<std::mutex> lk(s.mx);
            pending = f >= 0 && f < s.cat_n && s.cat()[f].pending;
        }
        if (pending) s.importer(f);
    }
}

// Makes sure every sample the rack uses is being loaded; fills slot_of for the mapper.
void resolve_samples(const rack_t &rack) {
    Synth &s = s_synth;
    if (!s.bank_on) return;
    const int tf = s.track.file;                          // the backtrack's sample too
    if (tf >= 0 && tf < s.cat_n && s.slot_of[tf] < 0 && !s.cat()[tf].pending) {
        char path[AUDIO_NAME_MAX + 8];
        std::snprintf(path, sizeof path, "%s.smp", s.cat()[tf].name);
        s.slot_of[tf] = static_cast<int16_t>(s.bank().load(path, 150));
    }
    for (int i = 0; i < rack.count; i++) {
        if (rack.slot[i].type != MOD_SAMPLER) continue;
        const int f = static_cast<int>(rack.slot[i].v[MP_SM_FILE]) - 1;
        if (f < 0 || f >= s.cat_n || s.slot_of[f] >= 0 || s.cat()[f].pending) continue;
        char path[AUDIO_NAME_MAX + 8];
        std::snprintf(path, sizeof path, "%s.smp", s.cat()[f].name);
        s.slot_of[f] = static_cast<int16_t>(s.bank().load(path, 150));
    }
}

// Same nodes and cables; cable depths may differ (they are applied live, see engine_synth_set_params).
bool same_structure(const GraphDesc &a, const GraphDesc &b) {
    if (a.n_nodes != b.n_nodes || a.n_edges != b.n_edges) return false;
    for (int i = 0; i < a.n_nodes; i++) if (a.node[i].id != b.node[i].id || a.node[i].type != b.node[i].type) return false;
    for (int i = 0; i < a.n_edges; i++) {
        const EdgeDesc &x = a.edge[i], &y = b.edge[i];
        if (x.src_id != y.src_id || x.src_port != y.src_port || x.dst_id != y.dst_id || x.dst_port != y.dst_port ||
            x.dst_kind != y.dst_kind || x.delayed != y.delayed) return false;
    }
    return true;
}

// The play mode of the sound and the keyboard's scale as the engine's note stage takes them (ADR-075). The Input type plays no notes.
NoteFxSetup note_fx_of(const rack_t &rack) {
    NoteFxSetup n;
    if (synth_type_is_input(rack.cfg.type)) return n;
    const play_cfg_t &p = rack.cfg.play;
    const scl_keys_t *k = keyboard();
    n.mode = p.mode; n.seq = p.seq; n.snap = p.snap;
    n.root = k->root;
    n.scale = k->scale ? scl_scale(k->scale)->notes : 0xFFF;
    n.rate = p.rate; n.gate = p.gate;
    n.pattern = p.order; n.octaves = p.octaves; n.swing = p.swing; n.latch = p.latch;
    n.chord = p.chord; n.inversion = p.inv;
    n.h1 = p.add1; n.h2 = p.add2; n.h_key = p.unit;
    n.repeats = p.echoes; n.decay = p.decay;
    return n;
}

// Sent when it differs from what the engine has (cheap enough to look at on every set_params).
void send_note_fx(const rack_t &rack) {
    Synth &s = s_synth;
    const NoteFxSetup n = note_fx_of(rack);
    if (s.nfx_sent && std::memcmp(&n, &s.last_nfx, sizeof n) == 0) return;
    if (s.eng.set_note_fx(n)) { s.last_nfx = n; s.nfx_sent = true; }
}

// Note handling of the synth type: Mono (one voice, last-note priority, legato, glide) or Poly. Posted like a note; cheap enough to resend.
void send_voice_mode(const rack_t &rack) {
    Synth &s = s_synth;
    const bool mono = synth_config_is_mono(&rack.cfg);
    const int glide = synth_config_glide_ms(&rack.cfg);
    const int legato = mono && rack.cfg.legato ? 1 : 0;
    const int copies = s.cur && s.cur->str ? s.cur->copies.n : 1;          // Strings: the voices a key starts
    s.eng.set_voice_mode(mono ? VoiceMode::Mono : VoiceMode::Poly, legato != 0, glide, 0, copies);
    s.last_mono = mono; s.last_glide = glide; s.last_legato = legato; s.last_copies = copies;
}

// The impulse response of Convolver k: computed here (control thread; only when its IR or length changed) and sent in chunks; the module
// switches when the last one arrives.
void send_conv(const RackGraph &r, int k) {
    ConvBlob b[(kConvMaxTaps + kConvChunk - 1) / kConvChunk];
    const int len = r.conv_len[k] < 16 ? 16 : (r.conv_len[k] > kConvMaxTaps ? kConvMaxTaps : r.conv_len[k]);
    int16_t taps[kConvMaxTaps];
    conv_builtin_ir(r.conv_ir[k], len, taps);
    const int n = conv_blobs(taps, len, b);
    for (int i = 0; i < n; i++) s_synth.eng.set_blob(r.conv_node[k], &b[i], sizeof(ConvBlob));
}

void send_blob(const RackGraph &r) {
    if (r.fm) s_synth.eng.set_blob(r.dx7_node, &r.fm_patch, sizeof r.fm_patch);
    if (r.str) { s_synth.eng.set_blob(RN_STR, &r.copies, sizeof r.copies); s_synth.eng.set_blob(RN_VOICE_OUT, &r.pans, sizeof r.pans); }
    for (int i = 0; i < r.ms_count; i++) s_synth.eng.set_blob(r.ms_node[i], &r.ms_blob[i], sizeof(MotionBlob));
    for (int k = 0; k < r.conv_count; k++) send_conv(r, k);
}

/* ---- the engine's big heap, lent ---- */

}  // namespace

extern "C" void *engine_synth_borrow(size_t bytes, size_t spare) {
    if (!ready()) return nullptr;
    std::lock_guard<std::mutex> lk(s_synth.mx);                               // (the heap is the builds' and the loader's: one at a time)
    Heap &h = s_synth.host.bulk_heap();
    return h.largest_free() >= bytes + spare ? h.alloc(bytes) : nullptr;
}

extern "C" void engine_synth_give_back(void *block) {
    if (!block) return;
    std::lock_guard<std::mutex> lk(s_synth.mx);
    s_synth.host.bulk_heap().free(block);
}

namespace {

/* ---- the Pads section ---- */

constexpr size_t kPadResidentMax = 192 * 1024;         // a pad sample up to this size is kept whole in memory (no card reads while it plays) ...
constexpr size_t kPadResidentBudget = 768 * 1024;      // ... while they stay under this in total; longer ones stream (a 150 ms head)

int catalog_find(const char *name) {                    // [lock held]
    if (!name || !name[0]) return -1;
    for (int i = 0; i < s_synth.cat_n; i++) if (!std::strcmp(s_synth.cat()[i].name, name)) return i;
    return -1;
}

// Converts a pending .wav / .mp3 a pad uses (outside the lock, like prepare_samples).
void pad_prepare(const pad_t &p) {
    Synth &s = s_synth;
    if (!s.importer || !p.file[0]) return;
    int f;
    bool pending;
    {
        std::lock_guard<std::mutex> lk(s.mx);
        f = catalog_find(p.file);
        pending = f >= 0 && s.cat()[f].pending;
    }
    if (pending) s.importer(f);
}

// The engine's form of a pad [lock held]: its sample loaded (or loading), the trim in frames, the gains and the filter.
PadBlob pad_blob(int idx, const pad_t &p) {
    Synth &s = s_synth;
    PadBlob b;
    b.pad = static_cast<uint8_t>(idx);
    const int f = catalog_find(p.file);
    if (f >= 0 && s.bank_on && !s.cat()[f].pending) {
        if (s.slot_of[f] < 0) {
            const size_t bytes = static_cast<size_t>(s.cat()[f].frames) * sizeof(q15);
            const bool whole = bytes <= kPadResidentMax && s.resident_bytes + bytes <= kPadResidentBudget;
            char path[AUDIO_NAME_MAX + 8];
            std::snprintf(path, sizeof path, "%s.smp", s.cat()[f].name);
            s.slot_of[f] = static_cast<int16_t>(s.bank().load(path, whole ? 0 : 150));
            if (whole && s.slot_of[f] >= 0) s.resident_bytes += bytes;
        }
        b.slot = s.slot_of[f];
        const audio_sample_info_t &in = s.cat()[f];
        const uint32_t frames = in.frames, end = pad_end(&p, frames);
        b.start = static_cast<int32_t>(p.start + 2 <= frames ? p.start : (frames > 2 ? frames - 2 : 0));
        b.end = end >= frames ? 0 : static_cast<int32_t>(end);
        const bool file_loop = in.loop_mode != 0 && in.loop_end > in.loop_start + 1;
        b.lstart = static_cast<int32_t>(p.loop == PAD_LOOP_FILE && file_loop ? in.loop_start : pad_lstart(&p, frames));
        b.xfade = static_cast<int32_t>(static_cast<uint64_t>(p.xfade_ms) * in.rate / 1000);
    }
    b.bus = static_cast<uint8_t>(p.bus < PAD_BUSES ? p.bus : 0);
    b.mode = p.mode == PAD_GATE ? PADM_GATE : p.mode == PAD_TOGGLE ? PADM_TOGGLE : PADM_ONESHOT;
    b.loop = p.loop == PAD_LOOP_FILE ? 2 : p.loop == PAD_LOOP_TRIM ? 1 : 0;
    b.choke = p.choke;
    b.poly = p.poly;
    b.repeat = static_cast<uint8_t>(pad_repeat_div(p.repeat));
    b.grid = static_cast<uint8_t>(pad_grid_beats(p.grid));
    if (f >= 0 && s.bank_on && !s.cat()[f].pending && p.sync && p.loop != PAD_LOOP_OFF && b.lstart > b.start) {
        b.sync = 1;                                                             // the anchor: the loop start, reached after the pre-roll
        const double ratio = std::pow(2.0, (p.tune * 100 + p.fine) / 1200.0) * s.cat()[f].rate / kSampleRate;
        b.preroll = p.from ? 0 : static_cast<int32_t>((b.lstart - b.start) / ratio);
    }
    if (p.next) {                                                               // a neighbour on the bank's 4 x 4 grid (none past an edge)
        const int bank = idx / PADS_PER_BANK * PADS_PER_BANK, k = idx % PADS_PER_BANK, r = k / 4, c = k % 4;
        const int nr = r + (p.next == PAD_NEXT_DOWN) - (p.next == PAD_NEXT_UP), nc = c + (p.next == PAD_NEXT_RIGHT) - (p.next == PAD_NEXT_LEFT);
        if (nr >= 0 && nr < 4 && nc >= 0 && nc < 4) b.next = static_cast<int8_t>(bank + nr * 4 + nc);
    }
    b.from = p.from;
    b.xpost = p.xpost;
    b.mute = p.mute ? 1 : 0;
    b.tune = (static_cast<int32_t>(p.tune) * 100 + p.fine) * 256 / 100;
    b.tail = static_cast<int32_t>(p.tail_ms) * kSampleRate / 1000;
    const float lvl = p.level / 100.0f, pan = p.pan / 50.0f;                   // a balance: the far side goes down, the near side stays
    b.gain_l = static_cast<q15>(std::lround(32767.0f * lvl * (pan > 0.0f ? 1.0f - pan : 1.0f)));
    b.gain_r = static_cast<q15>(std::lround(32767.0f * lvl * (pan < 0.0f ? 1.0f + pan : 1.0f)));
    const float hz = pad_cut_hz(&p);
    if (hz > 0.0f) {                                                            // a 12 dB low-pass (TPT SVF), resonance 0..100 -> Q 0.7..12
        const float fc = std::fmin(hz, 0.45f * kSampleRate);
        const float g = std::tan(3.14159265f * fc / kSampleRate), k = 1.0f / (0.7071f + p.res * 0.113f);
        b.filter = 1;
        b.a1 = 1.0f / (1.0f + g * (g + k)); b.a2 = g * b.a1; b.a3 = g * b.a2; b.k = k;
    }
    return b;
}

void pads_master(const rack_t &rack) {                  // the master output of the pads graph follows the rack's volume and limiter (as rack_graph does)
    const synth_config_t &cfg = rack.cfg;
    const bool boost = cfg.volume > 1.0f;
    s_synth.eng.set_param(RP_MASTER, MO_LEVEL, static_cast<int32_t>(std::lround(32767.0f * (boost ? cfg.volume * 0.5f : cfg.volume))));
    s_synth.eng.set_param(RP_MASTER, MO_BOOST, boost ? 1 : 0);
    s_synth.eng.set_param(RP_MASTER, MO_MONO, cfg.mono);
    s_synth.eng.set_param(RP_MASTER, MO_LIMIT, master_limit_db(cfg));
}

// A section switch (the synth <-> the Pads section): the new graph has no module of the old one, and the old one's modules hold the
// fast heap while they play, so the new one would be built in the slower bulk heap (measured: the pads graph all in PSRAM). Called
// with the new graph built in `cur`, the lock held: an empty graph replaces the old one at the audio thread's next block (waited for,
// 20 ms at most), then gc() frees its modules. With no audio thread running (the host tests) the wait ends and the new graph is
// loaded over the pending empty one, as before.
// The last graph that failed to load (what, the engine's error, the heaps then; "" = none since the start): a failed load leaves the
// previous graph playing, which after a section switch is the empty one (silence). Read by engine_synth_load_error.
char s_load_err[160] = "";
unsigned s_load_fails = 0;

bool load_graph(Synth &s, const GraphDesc &g, int nv, const char *what) {
    const Err e = s.eng.load(g, nv);
    if (e == Err::Ok) return true;
    s_load_fails++;
    std::snprintf(s_load_err, sizeof s_load_err, "%s: %s (fast %u/%u largest free %u, bulk %u/%u largest free %u)", what, err_name(e),
                  static_cast<unsigned>(s.host.fast_heap().used()), static_cast<unsigned>(s.host.fast_heap().capacity()),
                  static_cast<unsigned>(s.host.fast_heap().largest_free()), static_cast<unsigned>(s.host.bulk_heap().used()),
                  static_cast<unsigned>(s.host.bulk_heap().capacity()), static_cast<unsigned>(s.host.bulk_heap().largest_free()));
    return false;
}

void (*s_wait)(void) = nullptr;                          // engine_synth_set_wait
void wait_audio() {
    if (s_wait) s_wait();
    else std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

void free_old_graph(Synth &s) {
    s.last->g.n_nodes = 0;                                  // (`last` is the old graph's copy: replaced by the new one after the load)
    s.last->g.n_edges = 0;
    if (!load_graph(s, s.last->g, 1, "empty")) return;
    // (200 ms at most, 2026-11-16: with 20 a late audio task left both graphs in memory, and on the board the new one may then not fit;
    // a section switch is a pause in the music anyway. gc() also gives up while the audio thread is in the middle of a swap: tried again.)
    for (int i = 0; i < 200 && s.eng.switching(); i++) wait_audio();
    for (int i = 0; i < 5 && !s.eng.switching() && !s.eng.gc(); i++) wait_audio();
}

void build(const rack_t *rack, const synth_params_t *params, bool patch);
void midi_reset();                                        // (the MIDI section, further down)
void midi_seq_note(void *, int note, int velocity127, bool on);

}  // namespace

extern "C" {

int engine_synth_init(void *fast, size_t fast_bytes, void *bulk, size_t bulk_bytes) {
    Synth &s = s_synth;
    s.host.init_memory(fast, fast_bytes, bulk, bulk_bytes, &s.bank());  // (a full fast heap falls back to the big one instead of failing to create a module)
    s.last = s.host.bulk_heap().make<RackGraph>();
    s.cur = s.host.bulk_heap().make<RackGraph>();
    if (!s.last || !s.cur) return -1;
    if (!s.host.start(SYNTH_MAX_VOICES)) return -1;
    s.bank_on = false; s.cat_n = 0;
    for (auto &v : s.slot_of) v = -1;
    register_sampler_modules(s.eng.registry());
    register_synth_modules(s.eng.registry());
    register_fx_modules(s.eng.registry());
    register_fx2_modules(s.eng.registry());
    register_strings_modules(s.eng.registry());
    register_para_modules(s.eng.registry());
    register_dx7_module(s.eng.registry());
    register_motion_module(s.eng.registry());
    register_osc_engines(s.eng.registry());
    register_mi_osc(s.eng.registry());
    midi_reset();
    s.eng.set_seq_note_sink(&midi_seq_note, nullptr);
    s.have_last = false;
    s.click = false;
    s.resident_bytes = 0;
    s.clk_bpm = 110; s.clk_run = 0;                         // a new engine: set_clock compares with these
    s.seq_sent = false;                                     // ... and has no pattern yet
    s.seq_taken_seen = 0;
    s.pseq_sent = false; s.pseq_taken_seen = 0;
    s.eng.set_transport(s.clk_bpm, false, false);          // the machine clock: stopped, at the default tempo
    s.track = RackTrack{};
    s.pads_punch = 0;
    return 0;
}

void engine_synth_shutdown(void) {
    if (!ready()) return;
    std::lock_guard<std::mutex> lk(s_synth.mx);
    s_synth.host.shutdown();          // (the platform stops its audio callback before calling this)
    if (s_synth.bank_on) s_synth.bank().shutdown();
    s_synth.bank_on = false;
}

unsigned s_builds = 0;
char s_reason[48] = "first";

const char *engine_synth_build_reason(void) { return s_reason; }

const char *engine_synth_load_error(unsigned *fails) { if (fails) *fails = s_load_fails; return s_load_err; }

unsigned engine_synth_build_count(void) { return s_builds; }
int engine_synth_active_voices(void) { return s_synth.eng.active_voices(); }
int engine_synth_voice_notes(uint8_t *note, int max) {
    int n = 0;
    for (int v = 0; v < kMaxVoices && n < max; v++) {
        const VoiceState &s = s_synth.eng.voice(v);
        if (s.active && s.gate) note[n++] = static_cast<uint8_t>(s.note);
    }
    return n;
}

// The samples whose catalog entry was removed (engine_synth_catalog_remove) are unloaded once nothing can read them: every command
// sent before the removal has reached the audio thread (4 blocks later: a pad pushed on its old settings has started its voice by
// then, and its stream shows it), and the loader and the streams are off the sample (SampleBank::can_unload).
static void retire_samples() {
    Synth &s = s_synth;
    std::lock_guard<std::mutex> lk(s.mx);
    const uint32_t now = static_cast<uint32_t>(s.eng.blocks());
    for (int i = 0; i < AUDIO_SAMPLES_MAX; i++) {
        if (!s.retire[i] || now - s.retire_blk[i] < 4) continue;
        const int slot = s.slot_of[i];
        if (slot >= 0 && !s.bank().can_unload(slot)) continue;
        if (slot >= 0) {
            const SampleSlot *sl = s.bank().slot(slot);
            if (sl && sl->state != SLOT_FREE && sl->head_ms == 0) {             // it was counted as a whole pad sample (pad_blob)
                const size_t bytes = static_cast<size_t>(s.cat()[i].frames) * sizeof(q15);
                s.resident_bytes -= bytes < s.resident_bytes ? bytes : s.resident_bytes;
            }
            s.bank().unload(slot);
            s.slot_of[i] = -1;
        }
        s.retire[i] = false;
        s.retire_n--;
    }
}

int engine_synth_switching(void) { return ready() && s_synth.eng.switching() ? 1 : 0; }

void engine_synth_housekeeping(void) {
    Synth &s = s_synth;
    if (!ready()) return;
    if (s.retire_n > 0) retire_samples();
    if (!s.gc_due || s.eng.switching()) return;
    std::lock_guard<std::mutex> lk(s.mx);                                       // (a freed Sampler leaves the loader's stream list)
    s.eng.gc();
    s.gc_due = s.eng.switching();
}

void engine_synth_heap_stats(size_t *fast_used, size_t *fast_cap, size_t *fast_high, size_t *bulk_used, size_t *spilled) {
    if (spilled) *spilled = s_synth.host.fast_heap().spilled();
    if (fast_used) *fast_used = s_synth.host.fast_heap().used();
    if (fast_cap) *fast_cap = s_synth.host.fast_heap().capacity();
    if (fast_high) *fast_high = s_synth.host.fast_heap().high_water();
    if (bulk_used) *bulk_used = s_synth.host.bulk_heap().used();
}

void engine_synth_set_osc_engine(int index, int engine) {
    if (!ready()) return;
    Synth &s = s_synth;
    if (!s.have_last) return;
    int k = 0;
    for (int i = 0; i < s.last->g.n_nodes; i++) {
        if (s.last->g.node[i].type != T_OSCX) continue;
        if (k++ == index) { s.eng.set_param(s.last->g.node[i].id, OSCX_ENGINE, engine); return; }
    }
}

int engine_synth_tap_osc(int index) {
    if (!ready()) return -1;
    Synth &s = s_synth;
    int id = -1;
    if (index >= 0 && s.have_last) {
        int k = 0;
        for (int i = 0; i < s.last->g.n_nodes && id < 0; i++) {
            const int t = s.last->g.node[i].type;
            if ((t == T_OSCX || t == T_OSC || t == T_MIOSC) && k++ == index) id = s.last->g.node[i].id;
        }
    }
    s.eng.set_tap(id);
    return id;
}


uint32_t engine_synth_scope(int rack_id, int16_t *out, int n) {
    if (!ready()) return 0;
    static int tapped = -1;                                 // the node tapped (a module's node id stays the same across rebuilds)
    const int node = rack_id >= 0 ? rack_module_node(rack_id) : -1;
    if (node != tapped) { tapped = node; s_synth.eng.set_tap(node); }
    return node >= 0 ? s_synth.eng.tap_read(out, n) : 0;
}

void engine_synth_build(const rack_t *rack, const synth_params_t *params) { build(rack, params, false); }
void engine_synth_build_patch(const rack_t *rack, const synth_params_t *params) { build(rack, params, true); }

}  // extern "C"

namespace {
// patch: a sound loaded whole (a preset, the card's sound at the start). With the fast heap apart from the bulk one (internal RAM on the
// board) the old graph is freed first, so the new one is built in the fast heap instead of spilling into PSRAM behind the old one's
// modules (HWV2, 2026-11-19: 3 696 of 26 592 bytes in use, 54 994 spilled after the start's two builds); the price is silence while it is
// built. A rack edit (patch = false) keeps the old graph playing and the state of the modules it keeps (tails), as before (the user's choice).
void build(const rack_t *rack, const synth_params_t *params, bool patch) {
    if (!ready()) return;
    s_builds++;
    Synth &s = s_synth;
    const bool from_pads = s.pads_mode;
    const bool fresh = patch && s.have_last && &s.host.fast_heap() != &s.host.bulk_heap();
    s.pads_mode = false;                                    // an explicit build brings the synth back (from the Pads section)
    s.pads_have_last = false;
    prepare_samples(*rack);
    std::lock_guard<std::mutex> lk(s.mx);
    resolve_samples(*rack);
    if (!rack_graph_build(*rack, *params, s.eng.registry(), *s.cur, s.slot_of, s.cat_n, &s.track)) return;
    const int nv = synth_config_voices(&rack->cfg);
    if (from_pads || fresh) free_old_graph(s);
    if (!load_graph(s, s.cur->g, nv, "synth")) return;
    s.gc_due = true;
    s.last_nv = nv;
    send_voice_mode(*rack);
    s.nfx_sent = false;                                      // (a new graph: the stage is told again)
    send_note_fx(*rack);
    send_blob(*s.cur);
    *s.last = *s.cur;
    s.have_last = true;
    s.eng.gc();
}
}  // namespace

extern "C" {

void engine_synth_set_params(const rack_t *rack, const synth_params_t *params) {
    if (!ready()) return;
    Synth &s = s_synth;
    if (s.pads_mode) { pads_master(*rack); return; }       // the Pads section: only the master volume is the synth's
    if (!s.have_last) { engine_synth_build(rack, params); return; }
    prepare_samples(*rack);
    {
        std::lock_guard<std::mutex> lk(s.mx);
        resolve_samples(*rack);
        if (!rack_graph_build(*rack, *params, s.eng.registry(), *s.cur, s.slot_of, s.cat_n, &s.track)) return;
    }
    if (synth_config_voices(&rack->cfg) != s.last_nv) {                  // another voice count: the voice modules are created anew
        std::snprintf(s_reason, sizeof s_reason, "voices %d -> %d", s.last_nv, synth_config_voices(&rack->cfg));
        engine_synth_build(rack, params); return;
    }
    if (!same_structure(s.last->g, s.cur->g) || s.last->fm != s.cur->fm) {
        std::snprintf(s_reason, sizeof s_reason, "structure n%d/%d e%d/%d fm%d/%d", s.last->g.n_nodes, s.cur->g.n_nodes, s.last->g.n_edges, s.cur->g.n_edges, s.last->fm, s.cur->fm);
        engine_synth_build(rack, params); return;
    }
    for (int k = 0; k < s.cur->g.n_edges; k++)                         // modulation amounts: a gain write, not a rebuild (unless a cable is, or becomes, exactly unity)
        if (s.cur->g.edge[k].depth != s.last->g.edge[k].depth && !s.eng.set_edge_depth(k, s.cur->g.edge[k].depth)) {
            std::snprintf(s_reason, sizeof s_reason, "edge %d depth %d -> %d", k, s.last->g.edge[k].depth, s.cur->g.edge[k].depth);
            engine_synth_build(rack, params); return;
        }
    for (int i = 0; i < s.cur->g.n_nodes; i++) {                       // same graph: only values moved
        const NodeDesc &n = s.cur->g.node[i], &o = s.last->g.node[i];
        for (int p = 0; p < kMaxParams; p++)
            if (n.param[p] != o.param[p]) s.eng.set_param(n.id, p, n.param[p]);
    }
    if (s.cur->fm && std::memcmp(&s.cur->fm_patch, &s.last->fm_patch, sizeof(Dx7Patch)) != 0) send_blob(*s.cur);
    if (s.cur->str && std::memcmp(&s.cur->copies, &s.last->copies, sizeof(StrCopies)) != 0) s.eng.set_blob(RN_STR, &s.cur->copies, sizeof(StrCopies));
    if (s.cur->str && std::memcmp(&s.cur->pans, &s.last->pans, sizeof(VoicePans)) != 0) s.eng.set_blob(RN_VOICE_OUT, &s.cur->pans, sizeof(VoicePans));
    if (synth_config_is_mono(&rack->cfg) != s.last_mono || synth_config_glide_ms(&rack->cfg) != s.last_glide ||
        (s.last_mono && (rack->cfg.legato ? 1 : 0) != s.last_legato) || (s.cur->str ? s.cur->copies.n : 1) != s.last_copies) send_voice_mode(*rack);
    send_note_fx(*rack);
    for (int i = 0; i < s.cur->ms_count; i++)
        if (std::memcmp(&s.cur->ms_blob[i], &s.last->ms_blob[i], sizeof(MotionBlob)) != 0) s.eng.set_blob(s.cur->ms_node[i], &s.cur->ms_blob[i], sizeof(MotionBlob));
    for (int k = 0; k < s.cur->conv_count; k++)                         // (same graph: the same Convolver nodes in the same order)
        if (s.cur->conv_ir[k] != s.last->conv_ir[k] || s.cur->conv_len[k] != s.last->conv_len[k]) send_conv(*s.cur, k);
    *s.last = *s.cur;
}

// The master volume alone: MasterOut's volume, mono and limiter (computed as rack_graph_build does, so the next set_params finds nothing to send),
// without building the rack's graph again (6.4 KB written and copied in the bulk heap at every step of the knob).
void engine_synth_set_master(const rack_t *rack) {
    if (!ready()) return;
    Synth &s = s_synth;
    if (s.pads_mode) { pads_master(*rack); return; }
    if (!s.have_last) return;                                          // no synth graph yet: its build takes the volume
    const synth_config_t &cfg = rack->cfg;
    const bool boost = cfg.volume > 1.0f;
    const double lvl = static_cast<double>(boost ? cfg.volume * 0.5f : cfg.volume);
    constexpr int kN = 4;
    constexpr int kParam[kN] = {MO_LEVEL, MO_BOOST, MO_MONO, MO_LIMIT};
    const int32_t v[kN] = {static_cast<int32_t>(std::lround(std::fmax(-1.0, std::fmin(1.0, lvl)) * 32767.0)), boost ? 1 : 0, cfg.mono, master_limit_db(cfg)};
    std::lock_guard<std::mutex> lk(s.mx);
    for (int i = 0; i < s.last->g.n_nodes; i++) {
        NodeDesc &n = s.last->g.node[i];
        if (n.id != RN_MASTER) continue;
        for (int k = 0; k < kN; k++)
            if (n.param[kParam[k]] != v[k]) { s.eng.set_param(RN_MASTER, kParam[k], v[k]); n.param[kParam[k]] = v[k]; }
        return;
    }
}

void engine_synth_set_clock(int bpm, int running) {
    if (!ready()) return;
    Synth &s = s_synth;
    const int run = running ? 1 : 0;
    if (bpm == s.clk_bpm && run == s.clk_run) return;                           // called every UI step
    s.clk_bpm = bpm; s.clk_run = run;
    s.eng.set_transport(bpm, running != 0, s.click);
}

namespace {
uint8_t seq_clamp(int v, int lo, int hi) { return static_cast<uint8_t>(v < lo ? lo : (v > hi ? hi : v)); }

void seq_steps_of(const seq_step_t *from, SeqStep *to, int n, bool classic) {   // the application's steps as the engine's
    for (int i = 0; i < n; i++) {
        const seq_step_t &u = from[i];
        for (int k = 0; k < kSeqChord; k++) to[i].note[k] = u.note[k] > 127 ? 0 : u.note[k];
        to[i].len = seq_clamp(u.len, 1, kSeqSteps);
        to[i].vel = seq_clamp(u.vel, 1, 127);
        to[i].prob = seq_clamp(u.prob, 0, 100);
        to[i].ratchet = seq_clamp(u.ratchet, 1, kSeqRatchet);
        to[i].gate = u.gate;
        to[i].every = seq_clamp(u.every, 0, SEQ_EVERY_COUNT - 1);
        to[i].nudge = seq_clamp(u.nudge, 0, kSeqNudgeMax);
        to[i].slide = 0;
        if (!classic) continue;                             // Classic (ADR-069): one note, half a step, the accent's velocity, the slide
        for (int k = 1; k < kSeqChord; k++) to[i].note[k] = 0;
        to[i].len = 1;
        to[i].gate = 2;
        to[i].ratchet = 1;
        to[i].vel = u.flags & SEQ_ACCENT ? SEQ_VEL_ACCENT : SEQ_VEL_DEFAULT;
        to[i].slide = u.flags & SEQ_SLIDE ? 1 : 0;
    }
}

SeqSetup seq_setup_of(int run, int steps, int rate, int dir, int swing, int transpose) {
    SeqSetup su;
    su.run = run ? 1 : 0;
    su.steps = seq_clamp(steps, 1, kSeqSteps);
    su.rate = seq_clamp(rate, 0, SEQ_RATES - 1);
    su.dir = seq_clamp(dir, 0, SEQ_DIRS - 1);
    su.swing = seq_clamp(swing, 0, 75);
    su.transpose = static_cast<int8_t>(transpose < -48 ? -48 : (transpose > 48 ? 48 : transpose));
    return su;
}

void seq_mode_of(const seq_mode_t &h, SeqSetup &su) {       // after seq_setup_of: Euclid's steps are its notes, its hits their own
    const bool tree = h.mode == SEQ_MODE_TREE;
    const seq_pulse_t &p = tree ? h.beat : h.euclid;
    su.mode = h.mode < SEQ_MODES ? h.mode : static_cast<uint8_t>(SEQ_MODE_LIST);
    su.way = h.way;
    su.cross = h.cross; su.angle = h.angle;
    su.pulse = seq_clamp(p.len, 1, kSeqSteps); su.hits = tree ? p.hits : static_cast<uint8_t>(seq_euclid_hits(&h, su.steps)); su.rot = p.rot;
    su.bars = static_cast<uint8_t>(seq_bars(p.bars));
    if (tree) { su.life = h.life; std::memcpy(su.node, h.node, sizeof su.node); }
    if (h.mode == SEQ_MODE_BOUNCE) { su.bars = static_cast<uint8_t>(seq_bars(h.loop)); std::memcpy(su.wall, h.wall, sizeof su.wall); }
}
}  // namespace

// The pattern goes over in chunks of kSeqChunk steps, the settings after it (a run then starts on the steps it was given). What the
// command queue did not take is sent again at the next call.
void engine_synth_seq_set(const seq_t *q) {
    if (!ready()) return;
    Synth &s = s_synth;
    bool all = true;
    for (int first = 0; first < kSeqSteps; first += kSeqChunk) {
        SeqStep st[kSeqChunk];
        seq_steps_of(&q->step[first], st, kSeqChunk, q->how.mode == SEQ_MODE_CLASSIC);
        if (s.seq_sent && !std::memcmp(st, &s.seq_step[first], sizeof st)) continue;
        if (s.eng.seq_steps(first, kSeqChunk, st)) std::memcpy(&s.seq_step[first], st, sizeof st); else all = false;
    }
    s.eng.set_fill(q->fill != 0);
    SeqSetup su = seq_setup_of(q->running, q->steps, q->rate, q->dir, q->swing, q->transpose);
    seq_mode_of(q->how, su);
    su.id = q->id;
    if (!s.seq_sent || std::memcmp(&su, &s.seq_setup, sizeof su)) {
        if (all && s.eng.seq_setup(su)) s.seq_setup = su; else all = false;
    }
    if (all) s.seq_sent = true;
}

// The sample sequencer (core/seq.h, samples = 1): the same pattern model, played by a Sequencer of its own whose notes are pads (engine.h).
// The first pad (seq_t.transpose there) goes over as the engine's transpose so that a note arrives as pad + 1.
void engine_synth_sseq_set(const seq_t *q) {
    if (!ready()) return;
    Synth &s = s_synth;
    bool all = true;
    for (int first = 0; first < kSeqSteps; first += kSeqChunk) {
        SeqStep st[kSeqChunk];
        seq_steps_of(&q->step[first], st, kSeqChunk, false);
        if (s.sseq_sent && !std::memcmp(st, &s.sseq_step[first], sizeof st)) continue;
        if (s.eng.sseq_steps(first, kSeqChunk, st)) std::memcpy(&s.sseq_step[first], st, sizeof st); else all = false;
    }
    SeqSetup su = seq_setup_of(q->running, q->steps, q->rate, q->dir, q->swing, q->transpose + 1 - SEQ_NOTE_MIN);
    seq_mode_of(q->how, su);
    if (!s.sseq_sent || std::memcmp(&su, &s.sseq_setup, sizeof su)) {
        if (all && s.eng.sseq_setup(su)) s.sseq_setup = su; else all = false;
    }
    if (all) s.sseq_sent = true;
}
int engine_synth_sseq_pos(void) { return ready() ? s_synth.eng.sseq_step() : -1; }
uint32_t engine_synth_sseq_nodes(void) { return ready() ? s_synth.eng.sseq_nodes() : 0; }
int engine_synth_sseq_where(int *step, int *frac, uint32_t *count) { return ready() && s_synth.eng.sseq_where(step, frac, count) ? 1 : 0; }

int engine_synth_seq_record(int skip, int stop) { return ready() && s_synth.eng.seq_record(skip, stop != 0) ? 1 : 0; }
uint32_t engine_synth_seq_halts(void) { return ready() ? s_synth.eng.seq_halts() : 0; }

int engine_synth_seq_queue(const seq_pattern_t *p, int id) {
    if (!ready()) return 0;
    Synth &s = s_synth;
    SeqSetup su;
    if (!p) { su.queue = SEQ_UNQUEUE; return s.eng.seq_setup(su) ? 1 : 0; }
    for (int first = 0; first < kSeqSteps; first += kSeqChunk) {
        SeqStep st[kSeqChunk];
        seq_steps_of(&p->step[first], st, kSeqChunk, p->how.mode == SEQ_MODE_CLASSIC);
        if (!s.eng.seq_steps(first, kSeqChunk, st, true)) return 0;
    }
    su = seq_setup_of(1, p->steps, p->rate, p->dir, p->swing, p->transpose);
    seq_mode_of(p->how, su);
    su.queue = SEQ_QUEUE;
    su.id = static_cast<uint8_t>(id);
    return s.eng.seq_setup(su) ? 1 : 0;
}

// The audio thread went on to the queued pattern: what seq_set believes the engine holds is no longer true, so it sends everything
// again (the application hands it that pattern from now on: the engine ends up with exactly what the application shows).
int engine_synth_seq_taken(void) {
    if (!ready()) return -1;
    Synth &s = s_synth;
    const uint32_t t = s.eng.seq_taken();
    if (t == s.seq_taken_seen) return -1;
    s.seq_taken_seen = t;
    s.seq_sent = false;
    return static_cast<int>(t & 0xFF);
}

/* ---- the Pads section's sequencer ---- */

namespace {
bool send_pad_pattern(const pseq_pattern_t *p, uint64_t mutes, bool queue) {   // its hits, kPadSeqChunk per command
    const int n = p->n > kPadSeqHits ? kPadSeqHits : p->n;
    int first = 0;
    do {
        PadHit h[kPadSeqChunk];
        const int count = n - first < kPadSeqChunk ? n - first : kPadSeqChunk;
        for (int i = 0; i < count; i++) {
            const pseq_hit_t &u = p->hit[first + i];
            h[i].pad = u.pad; h[i].step = u.step; h[i].level = u.level; h[i].prob = u.prob; h[i].ratchet = u.ratchet; h[i].len = u.len;
            h[i].pitch = u.pitch; h[i].nudge = u.nudge;
        }
        if (!s_synth.eng.pseq_hits(first, count, h, n, queue, mutes)) return false;
        first += count;
    } while (first < n);
    uint8_t lane[kPadSeqPads];                                                  // the lanes' own lengths (0: the pattern's)
    for (int k = 0; k < kPadSeqPads; k++) lane[k] = pseq_lane_len(p, k) == p->steps ? 0 : static_cast<uint8_t>(pseq_lane_len(p, k));
    return s_synth.eng.pseq_lanes(lane, queue);
}
}  // namespace

void engine_synth_pseq_set(const pseq_pattern_t *p, uint64_t mutes, int run) {
    if (!ready()) return;
    Synth &s = s_synth;
    const uint32_t h = (pseq_hash(p) ^ static_cast<uint32_t>(mutes)) * 16777619u ^ static_cast<uint32_t>(mutes >> 32);
    run = run ? 1 : 0;
    if (s.pseq_sent && h == s.pseq_hash && run == s.pseq_run) return;         // called every UI step
    if ((!s.pseq_sent || h != s.pseq_hash) && !send_pad_pattern(p, mutes, false)) { s.pseq_sent = false; return; }
    if (!s.eng.pseq_setup(seq_setup_of(run, p->steps, p->rate, p->dir, p->swing, 0), RP_PADS)) { s.pseq_sent = false; return; }
    s.pseq_sent = true; s.pseq_hash = h; s.pseq_run = run;
}

int engine_synth_pseq_queue(const pseq_pattern_t *p, uint64_t mutes, int id) {
    if (!ready()) return 0;
    Synth &s = s_synth;
    SeqSetup su;
    if (!p && id < 0) { su.queue = SEQ_UNQUEUE; return s.eng.pseq_setup(su, RP_PADS) ? 1 : 0; }
    if (p) {
        if (!send_pad_pattern(p, mutes, true)) return 0;
        su = seq_setup_of(1, p->steps, p->rate, p->dir, p->swing, 0);
    } else {                                                                  // the song's end: an empty pattern
        if (!s.eng.pseq_hits(0, 0, nullptr, 0, true, 0)) return 0;
        su = seq_setup_of(1, 16, SEQ_RATE_16, 0, 0, 0);
    }
    su.queue = SEQ_QUEUE;
    su.id = static_cast<uint8_t>(id);
    return s.eng.pseq_setup(su, RP_PADS) ? 1 : 0;
}

// What the backtrack is (rack_graph.h RackTrack): kept for the builds that follow; the graph takes it at the next set_params.
void engine_synth_track(int file, int ticks, int level, uint32_t start, uint32_t end) {
    Synth &s = s_synth;
    s.track.file = file;
    s.track.ticks = ticks;
    s.track.level = level;
    s.track.start = start;
    s.track.end = end;
}

void engine_synth_track_from(int file, int level, int at_start, uint32_t start, uint32_t end) {
    Synth &s = s_synth;
    s.track.from = file;
    s.track.from_level = level;
    s.track.at_start = at_start != 0;
    s.track.from_start = start;
    s.track.from_end = end;
}

void engine_synth_pads_flip(uint64_t flips) {
    if (!ready() || !s_synth.pads_mode || flips == s_synth.pads_flip) return;
    for (int b = 0; b < 8; b++) {
        const PadSeqEvent e{static_cast<uint8_t>(b), static_cast<uint8_t>(flips >> (8 * b)), PADSEQ_FLIPS, 0};
        if (!s_synth.eng.set_blob(RP_PADS, &e, sizeof e)) return;              // (the queue is full: the next call sends them all)
    }
    s_synth.pads_flip = flips;
}

int engine_synth_pseq_taken(void) {
    if (!ready()) return -1;
    Synth &s = s_synth;
    const uint32_t t = s.eng.pseq_taken();
    if (t == s.pseq_taken_seen) return -1;
    s.pseq_taken_seen = t;
    s.pseq_sent = false;                                                      // (what the engine holds is the queued pattern now: the next set sends again)
    return static_cast<int>(t & 0xFF);
}

int engine_synth_pseq_pos(void) { return ready() ? s_synth.eng.pseq_step() : -1; }
int engine_synth_pseq_where(int *step, int *frac, uint32_t *count) { return ready() && s_synth.eng.pseq_where(step, frac, count) ? 1 : 0; }

int engine_synth_seq_pos(void) { return ready() ? s_synth.eng.seq_step() : -1; }
uint32_t engine_synth_seq_nodes(void) { return ready() ? s_synth.eng.seq_nodes() : 0; }
int engine_synth_seq_where(int *step, int *frac, uint32_t *count) { return ready() && s_synth.eng.seq_where(step, frac, count) ? 1 : 0; }

void engine_synth_set_metronome(int on) {
    if (!ready() || (on != 0) == s_synth.click) return;
    s_synth.click = on != 0;
    s_synth.eng.set_transport(s_synth.clk_bpm, s_synth.clk_run != 0, s_synth.click);
}

int engine_synth_transport(int *bar, int *beat, int *frac) {
    const uint64_t b = ready() ? s_synth.eng.transport_beat() : 0;
    const uint64_t whole = b >> 32;
    if (bar) *bar = static_cast<int>(whole / 4) + 1;
    if (beat) *beat = static_cast<int>(whole % 4) + 1;
    if (frac) *frac = static_cast<int>((b >> 24) & 0xFF);
    return ready() && s_synth.eng.transport_running() ? 1 : 0;
}

void engine_synth_note_on(int note)  { if (ready()) s_synth.eng.note_on(note, 100); }
void engine_synth_note_off(int note) { if (ready()) s_synth.eng.note_off(note); }

void engine_synth_pads_build(const pads_t *pads, const rack_t *rack) {
    if (!ready()) return;
    Synth &s = s_synth;
    s_builds++;
    std::snprintf(s_reason, sizeof s_reason, "pads");
    for (int i = 0; i < PAD_COUNT; i++) pad_prepare(pads->pad[i]);
    std::lock_guard<std::mutex> lk(s.mx);
    if (!pads_graph_build(pads->fx, rack->cfg, s.eng.registry(), *s.cur, s.pads_punch)) return;   // the player, its FX chains, the output
    if (!s.pads_mode) free_old_graph(s);
    if (!load_graph(s, s.cur->g, 1, "pads")) return;
    s.gc_due = true;
    s.pads_mode = true;
    s.pads_flip = ~0ull;                                    // (the next engine_synth_pads_flip sends them)
    if (s.eng.set_note_fx(NoteFxSetup{})) { s.last_nfx = NoteFxSetup{}; s.nfx_sent = true; }   // (the pads play no notes: the stage is off, what it holds let go)
    s.have_last = false;                                    // the synth's graph is gone: the next set_params is a build
    s.last_nv = 1;
    for (int k = 0; k < s.cur->conv_count; k++) send_conv(*s.cur, k);
    *s.last = *s.cur;
    s.pads_have_last = true;
    for (int i = 0; i < PAD_COUNT; i++) {
        const PadBlob b = pad_blob(i, pads->pad[i]);
        s.eng.set_blob(RP_PADS, &b, sizeof b);
    }
    pads_master(*rack);
    s.eng.gc();
}

// The FX chains changed (a module added, removed or moved, the routing, a value). The same shape: only the values that moved are sent
// (no stall); another shape: the graph is loaded again (the player and the untouched effects keep their state, engine.h).
void engine_synth_pads_fx(const pads_t *pads, const rack_t *rack) {
    if (!ready() || !s_synth.pads_mode) return;
    Synth &s = s_synth;
    std::lock_guard<std::mutex> lk(s.mx);
    if (!pads_graph_build(pads->fx, rack->cfg, s.eng.registry(), *s.cur, s.pads_punch)) return;
    if (!s.pads_have_last || !same_structure(s.last->g, s.cur->g)) {
        s_builds++;
        std::snprintf(s_reason, sizeof s_reason, "pads fx n%d/%d e%d/%d", s.last->g.n_nodes, s.cur->g.n_nodes, s.last->g.n_edges, s.cur->g.n_edges);
        if (!load_graph(s, s.cur->g, 1, "pads fx")) return;
        s.gc_due = true;
        for (int k = 0; k < s.cur->conv_count; k++) send_conv(*s.cur, k);
        *s.last = *s.cur;
        s.pads_have_last = true;
        s.eng.gc();
        return;
    }
    for (int i = 0; i < s.cur->g.n_nodes; i++) {
        const NodeDesc &n = s.cur->g.node[i], &o = s.last->g.node[i];
        if (n.id == RP_PADS) continue;                                          // (its parameters are the pads' events)
        for (int p = 0; p < kMaxParams; p++)
            if (n.param[p] != o.param[p]) s.eng.set_param(n.id, p, n.param[p]);
    }
    for (int k = 0; k < s.cur->conv_count; k++)
        if (s.cur->conv_ir[k] != s.last->conv_ir[k] || s.cur->conv_len[k] != s.last->conv_len[k]) send_conv(*s.cur, k);
    *s.last = *s.cur;
}

// The punch keys: modules switched out and in. The graph has a switch behind every module (RP_PUNCH), so nothing is loaded again.
void engine_synth_pads_punch(uint16_t off) {
    if (!ready()) return;
    Synth &s = s_synth;
    std::lock_guard<std::mutex> lk(s.mx);
    s.pads_punch = off;
    if (!s.pads_mode || !s.pads_have_last) return;                       // (the next build takes it)
    for (int i = 0; i < s.last->g.n_nodes; i++) {
        NodeDesc &n = s.last->g.node[i];
        if (n.id < RP_PUNCH || n.id >= RP_MODULES) continue;
        const int on = off >> (n.id - RP_PUNCH) & 1 ? 0 : 1;
        if (n.param[PUNCH_ON] != on) { s.eng.set_param(n.id, PUNCH_ON, on); n.param[PUNCH_ON] = on; }
    }
}

void engine_synth_pad_set(int pad, const pad_t *p) {
    if (!ready() || !s_synth.pads_mode || pad < 0 || pad >= PAD_COUNT) return;
    pad_prepare(*p);
    std::lock_guard<std::mutex> lk(s_synth.mx);
    const PadBlob b = pad_blob(pad, *p);
    s_synth.eng.set_blob(RP_PADS, &b, sizeof b);
}

static void pad_event(int idx, int pad) {
    if (!ready() || !s_synth.pads_mode) return;
    s_synth.pad_events = (s_synth.pad_events + 1) & 0x7FFFFF;
    if (!s_synth.pad_events) s_synth.pad_events = 1;
    s_synth.eng.set_param(RP_PADS, idx, (s_synth.pad_events << 8) | (pad & 0xFF));
}

void engine_synth_pad_push(int pad)    { if (pad >= 0 && pad < PAD_COUNT) pad_event(PADS_PUSH, pad); }
void engine_synth_pad_release(int pad) { if (pad >= 0 && pad < PAD_COUNT) pad_event(PADS_RELEASE, pad); }
void engine_synth_pads_stop(void)      { pad_event(PADS_STOP, 0); }

// A note played across keys (chromatic mode): the pad `semitones` over its tune, or that note let go.
void engine_synth_pad_note(int pad, int semitones, bool on) {
    if (!ready() || !s_synth.pads_mode || pad < 0 || pad >= PAD_COUNT) return;
    const PadSeqEvent e{static_cast<uint8_t>(pad), 15, static_cast<uint8_t>(on ? PADSEQ_NOTE : PADSEQ_NOTE_OFF),
                        static_cast<int8_t>(semitones < -127 ? -127 : semitones > 127 ? 127 : semitones)};
    std::lock_guard<std::mutex> lk(s_synth.mx);
    s_synth.eng.set_blob(RP_PADS, &e, sizeof e);
}

// The sample browser's preview: the catalog's sample `index` once, on its own (Engine::preview: after the master, in either section);
// its bank slot loaded first if it has none (its head, the rest streams). index < 0: stop.
void engine_synth_preview(int index) {
    if (!ready()) return;
    Synth &s = s_synth;
    std::lock_guard<std::mutex> lk(s.mx);
    int slot = -1;
    if (index >= 0) {
        if (index >= s.cat_n || !s.bank_on || s.cat()[index].pending) return;
        if (s.slot_of[index] < 0) {
            char path[AUDIO_NAME_MAX + 8];
            std::snprintf(path, sizeof path, "%s.smp", s.cat()[index].name);
            s.slot_of[index] = static_cast<int16_t>(s.bank().load(path, 150));
        }
        slot = s.slot_of[index];
        if (slot < 0) return;
    }
    s.eng.preview(slot);
}
uint32_t engine_synth_looper_state(void) { return ready() ? looper_state() : 0; }
uint64_t engine_synth_pads_playing(void) { return ready() && s_synth.pads_mode ? pads_playing() : 0; }
int32_t engine_synth_pad_position(int pad) { return ready() && s_synth.pads_mode ? pads_position(pad) : -1; }

int64_t engine_synth_sample_zero(int index, uint32_t frame, int dir) {
    if (!ready()) return -1;
    std::lock_guard<std::mutex> lk(s_synth.mx);
    if (index < 0 || index >= s_synth.cat_n || s_synth.slot_of[index] < 0) return -1;
    return s_synth.bank().zero_near(s_synth.slot_of[index], frame, dir);
}

int engine_synth_sample_onsets(int index, uint32_t *frames, uint16_t *strength, int max) {
    if (!ready()) return 0;
    Synth &s = s_synth;
    std::lock_guard<std::mutex> lk(s.mx);
    if (!s.bank_on || index < 0 || index >= s.cat_n || s.cat()[index].pending) return 0;
    if (s.slot_of[index] < 0) {                                                 // not loaded yet: load it (a head) to scan it
        char path[AUDIO_NAME_MAX + 8];
        std::snprintf(path, sizeof path, "%s.smp", s.cat()[index].name);
        s.slot_of[index] = static_cast<int16_t>(s.bank().load(path, 150));
        if (s.slot_of[index] < 0) return 0;
    }
    const int slot = s.slot_of[index];
    Onset o[kMaxOnsets];
    const int n = s.bank().onsets(slot, o, max < kMaxOnsets ? max : kMaxOnsets);
    if (n < 0) { s.bank().scan(slot); return -1; }
    for (int i = 0; i < n; i++) { frames[i] = o[i].frame; strength[i] = o[i].strength; }
    return n;
}

/* ---------------- MIDI (ADR-070) ---------------- */

}  // extern "C"
namespace {

constexpr int kMidiPadNote = 36;               // pad A1; the pads go up from it, on channel 10
constexpr int kMidiPadCh = 9;
constexpr int kMidiOffs = 16;

// One writer, one reader (the audio thread and the control thread): full: the message is dropped.
struct MidiRing {
    static constexpr uint32_t N = 64;
    midi_msg_t m[N];
    std::atomic<uint32_t> head{0}, tail{0};
    void push(const midi_msg_t &x) {
        const uint32_t h = head.load(std::memory_order_relaxed);
        if (h - tail.load(std::memory_order_acquire) >= N) return;
        m[h % N] = x;
        head.store(h + 1, std::memory_order_release);
    }
    bool pop(midi_msg_t &x) {
        const uint32_t t = tail.load(std::memory_order_relaxed);
        if (t == head.load(std::memory_order_acquire)) return false;
        x = m[t % N];
        tail.store(t + 1, std::memory_order_release);
        return true;
    }
};

struct Midi {
    void (*write)(const uint8_t *, int) = nullptr;
    midi_parser_t parser = {};                  // audio thread, as the follower and the clock's state
    midi_follow_t follow = {};
    uint32_t frames = 0;                        // rendered: the received clock's time
    bool clock_run = false;                     // Start was sent
    uint64_t ticks_sent = 0;
    struct { uint8_t note; uint32_t at; bool on; } off[kMidiOffs] = {};      // the pads' notes to end
    std::atomic<bool> ext{false};
    std::atomic<int> mbpm{0};
    std::atomic<uint64_t> quiet{0};
    MidiRing in, out;
};
Midi s_midi;

void midi_reset() {
    Midi &m = s_midi;
    m.parser = {}; m.follow = {}; m.frames = 0; m.clock_run = false; m.ticks_sent = 0;
    for (auto &o : m.off) o.on = false;
    m.ext.store(false); m.mbpm.store(0); m.quiet.store(0);
    m.in.tail.store(m.in.head.load()); m.out.tail.store(m.out.head.load());
}

void midi_write3(uint8_t status, uint8_t d1, uint8_t d2) {
    const uint8_t b[3] = {status, d1, d2};
    if (s_midi.write) s_midi.write(b, status >= 0xF8 ? 1 : 3);
}

void midi_seq_note(void *, int note, int velocity127, bool on) {
    if (note >= 0 && note <= 127) midi_write3(on ? MIDI_NOTE_ON : MIDI_NOTE_OFF, static_cast<uint8_t>(note), static_cast<uint8_t>(on ? velocity127 : 0));
}

// Before a block: the outside clock's tempo to the engine, and a little faster or slower until the positions meet.
void midi_before() {
    Midi &m = s_midi;
    if (!m.ext.load(std::memory_order_relaxed)) return;
    const uint32_t rate = static_cast<uint32_t>(engine_synth_sample_rate());
    const int mbpm = midi_follow_mbpm(&m.follow, rate);
    m.mbpm.store(mbpm, std::memory_order_relaxed);
    if (!mbpm) return;
    int32_t trim = 0;
    uint64_t want = 0;
    Engine &eng = s_synth.eng;
    if (eng.transport_running() && midi_follow_beat(&m.follow, m.frames, rate, &want)) {
        const int64_t apart = static_cast<int64_t>(want - eng.transport_beat());        // beats Q32; more than a beat: not the same start
        if (apart > -(1ll << 32) && apart < (1ll << 32)) {
            const int64_t ppm = (apart >> 16) * 500000 >> 16;                           // half a percent per hundredth of a beat ...
            trim = static_cast<int32_t>(ppm > 100000 ? 100000 : ppm < -100000 ? -100000 : ppm);   // ... at most 10 %
        }
    }
    eng.sync_clock(mbpm, trim);
}

// After a block: the clock out (24 ticks a beat while running, Start and Stop around it), what the app sends, the pads' notes.
void midi_after(int frames) {
    Midi &m = s_midi;
    m.frames += static_cast<uint32_t>(frames);
    Engine &eng = s_synth.eng;
    const bool run = eng.transport_running();
    if (run) {
        const uint64_t want = ((eng.transport_beat() >> 8) * MIDI_PPQN >> 24) + 1;
        if (!m.clock_run || want + 4 < m.ticks_sent) { midi_write3(MIDI_START, 0, 0); m.ticks_sent = 0; m.clock_run = true; }   // (a new start)
        if (want > m.ticks_sent + 4) m.ticks_sent = want - 1;
        while (m.ticks_sent < want) { midi_write3(MIDI_CLOCK, 0, 0); m.ticks_sent++; }
    } else if (m.clock_run) {
        midi_write3(MIDI_STOP, 0, 0);
        m.clock_run = false;
    }
    midi_msg_t x;
    while (m.out.pop(x)) midi_write3(static_cast<uint8_t>(x.status | x.ch), x.d1, x.d2);
    for (auto &o : m.off)
        if (o.on && static_cast<int32_t>(m.frames - o.at) >= 0) { midi_write3(MIDI_NOTE_OFF | kMidiPadCh, o.note, 0); o.on = false; }
    const uint64_t started = pads_take_started();
    if (!started) return;
    const uint64_t send = started & ~m.quiet.fetch_and(~started);
    for (int pad = 0; pad < PAD_COUNT && kMidiPadNote + pad <= 127; pad++) {
        if (!(send >> pad & 1)) continue;
        const uint8_t note = static_cast<uint8_t>(kMidiPadNote + pad);
        int k = 0;
        while (k < kMidiOffs - 1 && m.off[k].on && m.off[k].note != note) k++;
        if (m.off[k].on) midi_write3(MIDI_NOTE_OFF | kMidiPadCh, m.off[k].note, 0);
        midi_write3(MIDI_NOTE_ON | kMidiPadCh, note, 100);
        m.off[k] = {note, m.frames + static_cast<uint32_t>(engine_synth_sample_rate() / 50), true};      // a trigger: 20 ms
    }
}

}  // namespace
extern "C" {

void engine_synth_midi_port(void (*write)(const uint8_t *, int)) { s_midi.write = write; }

void engine_synth_midi_byte(uint8_t byte) {
    Midi &m = s_midi;
    midi_msg_t x;
    if (!midi_parse(&m.parser, byte, &x)) return;
    const bool ext = m.ext.load(std::memory_order_relaxed);
    switch (x.status) {
        case MIDI_CLOCK:    if (ext) midi_follow_tick(&m.follow, m.frames, static_cast<uint32_t>(engine_synth_sample_rate())); return;
        case MIDI_START:    if (!ext) return; midi_follow_start(&m.follow); break;
        case MIDI_CONTINUE: if (!ext) return; midi_follow_continue(&m.follow); break;
        case MIDI_STOP:     if (!ext) return; midi_follow_stop(&m.follow); break;
        case MIDI_NOTE_ON: case MIDI_NOTE_OFF: case MIDI_CC: case MIDI_BEND: break;
        default: return;
    }
    m.in.push(x);
}

void engine_synth_midi_send(uint8_t status, uint8_t d1, uint8_t d2) {
    s_midi.out.push({static_cast<uint8_t>(status & 0xF0), static_cast<uint8_t>(status & 0x0F), d1, d2});
}
bool engine_synth_midi_take(midi_msg_t *m) { return s_midi.in.pop(*m); }
void engine_synth_midi_clock_ext(bool on) {
    s_midi.ext.store(on);
    if (!on) s_midi.mbpm.store(0);
}
int  engine_synth_midi_mbpm(void) { return s_midi.mbpm.load(std::memory_order_relaxed); }
void engine_synth_midi_quiet(int pad) { if (pad >= 0 && pad < PAD_COUNT) s_midi.quiet.fetch_or(1ull << pad); }
void engine_synth_note_vel(int note, int velocity127) { if (ready()) s_synth.eng.note_on(note, velocity127); }
void engine_synth_bend(int pitch) { if (ready()) s_synth.eng.set_bend(pitch); }
void engine_synth_pad_hit(int pad, int level, bool on) {
    if (!ready() || !s_synth.pads_mode || pad < 0 || pad >= PAD_COUNT) return;
    const PadSeqEvent e{static_cast<uint8_t>(pad), static_cast<uint8_t>(level < 0 ? 0 : level > 15 ? 15 : level),
                        static_cast<uint8_t>(on ? PADSEQ_PUSH : PADSEQ_RELEASE), 0};
    if (on) engine_synth_midi_quiet(pad);
    std::lock_guard<std::mutex> lk(s_synth.mx);
    s_synth.eng.set_blob(RP_PADS, &e, sizeof e);
}

void engine_synth_render(int16_t *stereo, int frames) {
    if (ready()) midi_before();
    s_synth.host.render(stereo, frames);
    if (ready()) midi_after(frames);
}
void engine_synth_feed_load(uint32_t used, uint32_t budget) { if (ready()) s_synth.host.engine.feed_load(used, budget); }
void engine_synth_cpu_live(audio_cpu_t *out) {
    const int permille = ready() ? s_synth.host.engine.load_permille() : 0;
    out->now_pct = static_cast<uint16_t>((permille + 5) / 10);
    out->cap = static_cast<uint8_t>(permille ? s_synth.host.engine.voice_limit() : 0);
}
void engine_synth_cpu_estimate(const rack_t *rack, const synth_params_t *params, audio_cpu_t *out) {
    std::unique_ptr<RackCost> c(new RackCost);                          // (some 2 KB: not on the UI task's stack)
    out->ok = ready() && rack_cost(*rack, *params, *c) && c->budget && c->measured;
    if (!out->ok) return;
    const int fit = rack_cost_voices_fit(*c, 0.88f);                    // (the limiter's threshold: engine.cpp kHigh)
    out->rough = c->unmeasured > 0;
    out->voices = static_cast<uint8_t>(c->voices);
    out->fit = static_cast<uint8_t>(fit > 255 ? 255 : fit);
    out->all_pct = static_cast<uint16_t>((static_cast<uint64_t>(c->total) * 100 + c->budget / 2) / c->budget);
}
int engine_synth_voice_limit(void) { return ready() ? s_synth.host.engine.voice_limit() : 0; }
unsigned engine_synth_limit_sheds(void) { return ready() ? s_synth.host.engine.limit_sheds() : 0; }
void engine_synth_set_wait(void (*fn)(void)) { s_wait = fn; }
void engine_synth_set_input(void (*reader)(int16_t *, int)) { sc::set_audio_in(reader); }
int engine_synth_input_peak(void) { return sc::audio_in_peak(); }

int engine_synth_sample_count(void) { return ready() ? s_synth.cat_n : 0; }

int engine_synth_osc_preview(int model, float timbre, float morph, float harm, int period, int16_t *out, int n) {
    if (model < 0 || model >= MI_MODELS || period < 2 || n <= 0) return 0;
    auto q = [](float v) { return static_cast<q15>(std::lround(std::fmax(0.0f, std::fmin(1.0f, v)) * 32767.0f)); };
    const double hz = static_cast<double>(kSampleRate) / period;
    const int32_t pitch = static_cast<int32_t>(std::lround((69.0 + 12.0 * std::log2(hz / 440.0)) * 256.0));
    const bool struck = mi_model_percussive(model);
    mi_render_preview(model, q(timbre), q(morph), q(harm), pitch, 8 * period, struck ? 4 : 1, out, n);   // a decay: 4x longer, peaks kept
    return struck ? 2 : 1;
}

int engine_synth_engine_preview(int engine, float timbre, float morph, int period, int16_t *out, int n, int *periods) {
    if (!ready() || engine < 0 || engine >= OSCX_ENGINES || period < 2 || n <= 0) return 0;
    auto q = [](float v) { return static_cast<q15>(std::lround(std::fmax(0.0f, std::fmin(1.0f, v)) * 32767.0f)); };
    const double hz = static_cast<double>(kSampleRate) / period;
    const int32_t pitch = static_cast<int32_t>(std::lround((69.0 + 12.0 * std::log2(hz / 440.0)) * 256.0));
    const OscxView view = oscx_preview_view(engine);
    // a wave: after 8 periods; one that changes as it plays: 32 periods into the note; a decay from the strike; the long view: 4x the time
    const int settle = view == OSCX_VIEW_DECAY ? 0 : (view == OSCX_VIEW_EVOLVING ? 32 : 8) * period;
    const int decim = view == OSCX_VIEW_DECAY || view == OSCX_VIEW_LONG ? 4 : 1;
    Synth &s = s_synth;
    // (a fresh instance each time, in the bulk heap: the UI's thread builds the graphs from it too, under the same lock)
    std::lock_guard<std::mutex> lk(s.mx);
    Memory mem{&s.host.bulk_heap(), &s.host.bulk_heap(), nullptr};
    if (!oscx_render_preview(mem, engine, q(timbre), q(morph), pitch, settle, decim, out, n)) return 0;
    if (periods) *periods = oscx_preview_periods(engine, q(timbre), q(morph));
    return view == OSCX_VIEW_DECAY ? 2 : (view == OSCX_VIEW_LONG ? 3 : 1);
}

bool engine_synth_sample_info(int index, audio_sample_info_t *out) {
    if (!ready()) return false;
    std::lock_guard<std::mutex> lk(s_synth.mx);
    if (index < 0 || index >= s_synth.cat_n) return false;
    *out = s_synth.cat()[index];
    return true;
}

bool engine_synth_io_pump(void) {
    if (!ready()) return false;
    Synth &s = s_synth;
    std::lock_guard<std::mutex> lk(s.mx);
    if (!s.bank_on) return false;
    s.bank().pump(s.eng.blocks() * static_cast<uint64_t>(kBlock) * 1000000ull / static_cast<uint64_t>(kSampleRate));
    return !s.bank().idle();
}

void engine_synth_catalog_reset(void) {
    if (!ready()) return;
    std::lock_guard<std::mutex> lk(s_synth.mx);
    s_synth.cat_n = 0;
    for (auto &v : s_synth.slot_of) v = -1;
    for (auto &v : s_synth.retire) v = false;
    s_synth.retire_n = 0;
}

void engine_synth_sampler_stats(uint32_t *underruns, uint32_t *block_reads) {
    const bool on = ready() && s_synth.bank_on;
    const SamplerStats &st = s_synth.bank().stats;
    if (underruns) *underruns = on ? st.underruns.load(std::memory_order_relaxed) : 0;
    if (block_reads) *block_reads = on ? st.block_reads.load(std::memory_order_relaxed) : 0;
}

#ifdef ENGINE_PROFILE
void engine_synth_profile(void (*cb)(const char *, uint32_t, uint32_t, void *), void *user, uint32_t *blocks) {
    Engine::ProfEntry e[Engine::kProfMax];
    const int n = ready() ? s_synth.eng.prof_take(e, Engine::kProfMax, blocks) : 0;
    if (!n) { *blocks = 0; return; }
    const uint32_t b = *blocks ? *blocks : 1;
    for (int i = 0; i < n; i++) cb(e[i].name, static_cast<uint32_t>(e[i].cycles / b), e[i].calls / b, user);
}
#endif

int engine_synth_sample_rate(void) { return kSampleRate; }

uint32_t engine_synth_millis(void) {
    return static_cast<uint32_t>(s_synth.eng.blocks() * static_cast<uint64_t>(kBlock) * 1000u / static_cast<uint64_t>(kSampleRate));
}

}  // extern "C"

EngineHost *engine_synth_host() { return &s_synth.host; }
const Registry *engine_synth_registry() { return ready() ? &s_synth.eng.registry() : nullptr; }   // (rack_cost.cpp)

bool engine_synth_attach_storage(StorageDevice *dev) {
    if (!ready() || !dev) return false;
    std::lock_guard<std::mutex> lk(s_synth.mx);
    s_synth.bank_on = s_synth.bank().init(*dev, s_synth.host.memory());
    return s_synth.bank_on;
}

void engine_synth_set_importer(bool (*convert)(int index)) {
    std::lock_guard<std::mutex> lk(s_synth.mx);
    s_synth.importer = convert;
}

void engine_synth_catalog_set(const audio_sample_info_t *infos, int n) {
    if (!ready()) return;
    std::lock_guard<std::mutex> lk(s_synth.mx);
    if (n > AUDIO_SAMPLES_MAX) n = AUDIO_SAMPLES_MAX;
    for (int i = 0; i < n; i++) s_synth.cat()[i] = infos[i];
    if (n > s_synth.cat_n) s_synth.cat_n = n;
}

int engine_synth_catalog_find(const char *name) {
    if (!ready()) return -1;
    std::lock_guard<std::mutex> lk(s_synth.mx);
    return catalog_find(name);
}

int engine_synth_catalog_add(const audio_sample_info_t *info) {
    if (!ready() || !info || !info->name[0]) return -1;
    Synth &s = s_synth;
    std::lock_guard<std::mutex> lk(s.mx);
    int i = catalog_find(info->name);
    for (int k = 0; k < s.cat_n && i < 0; k++) if (!s.cat()[k].name[0] && s.slot_of[k] < 0 && !s.retire[k]) i = k;   // a removed entry, unloaded
    if (i < 0 && s.cat_n < AUDIO_SAMPLES_MAX) i = s.cat_n++;
    if (i < 0) return -1;
    s.cat()[i] = *info;
    return i;
}

void engine_synth_catalog_remove(int index) {
    if (!ready()) return;
    Synth &s = s_synth;
    std::lock_guard<std::mutex> lk(s.mx);
    if (index < 0 || index >= s.cat_n) return;
    s.cat()[index].name[0] = 0;
    if (s.slot_of[index] >= 0 && !s.retire[index]) {
        s.retire[index] = true;
        s.retire_blk[index] = static_cast<uint32_t>(s.eng.blocks());
        s.retire_n++;
    }
}
#endif  // PLATFORM_SIM || ARDUINO_ARCH_ESP32
